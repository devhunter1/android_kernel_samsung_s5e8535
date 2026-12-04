/*
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <soc/samsung/exynos/ecu.h>
#include <soc/samsung/exynos-s2i.h>

static LIST_HEAD(ecu_dev_list);
static DEFINE_MUTEX(ecu_global_lock);
static u32 profile_en[ECU_TYPE__MAX];

static void ecu_start(struct ecu_info *e)
{
	mutex_lock(&e->lock);

	if (e->hw_started) {
		mutex_unlock(&e->lock);
		return;
	}

	if (e->init && e->len_init) {
		for (int i = 0; i < e->len_init; i++)
			ecuhw_do_seq(e, &e->init[i]);
	}

	ecuhw_start(e);

	e->hw_started = true;

	mutex_unlock(&e->lock);
}

static void ecu_stop(struct ecu_info *e)
{
	mutex_lock(&e->lock);

	if (!e->hw_started) {
		mutex_unlock(&e->lock);
		return;
	}

	ecuhw_stop(e);

	if (e->deinit && e->len_deinit) {
		for (int i = 0; i < e->len_deinit; i++)
			ecuhw_do_seq(e, &e->deinit[i]);
	}

	ecu_update_profile(e);

	e->hw_started = false;

	mutex_unlock(&e->lock);
}

static ssize_t profile_en_show(struct device *dev,
				struct device_attribute *attr,
				char *buf)
{
	int ret = 0;
	struct ecu_info *e = dev_get_drvdata(dev);

	if (e->profile_en)
		return scnprintf(buf, PAGE_SIZE, "Profile is ongoing\n\n");

	ret += scnprintf(buf + ret, PAGE_SIZE - ret,
			"%s> ======= total profile time: %lld[us] =======\n",
			dev_name(e->dev),
			ktime_to_us(ktime_sub(e->end_time, e->start_time)));

	if (e->ovfed) {
		ret += scnprintf(buf + ret, PAGE_SIZE - ret,
				"ecu overflowed! try short.\n\n");
		return ret;
	}

	for (int i = 0; i < e->nr_events; i++) {
		ret += scnprintf(buf + ret, PAGE_SIZE - ret,
				"%-20s: %3llu%% (cnt: %10u, refcnt: %10u)\n",
				e->events[i].name,
				(u64)e->events[i].cnt * 100 / e->refcnt,
				e->events[i].cnt, e->refcnt);
	}

	return ret;
}

static ssize_t profile_en_store(struct device *dev,
				struct device_attribute *attr,
				const char *buf, size_t count)
{
	int input, ret;
	struct ecu_info *e = dev_get_drvdata(dev);

	if (!sscanf(buf, "%d", &input))
		return -EINVAL;

	input = !!input;
	if (e->profile_en == input)
		return count;

	if (input) {
		mutex_lock(&ecu_global_lock);
		profile_en[e->type] |= (1 << e->idx);
		mutex_unlock(&ecu_global_lock);

		mutex_lock(&e->lock);
		e->profile_en = true;
		ecu_clear_profile(e);
		mutex_unlock(&e->lock);

		if (e->type == ECU_TYPE__BLK) {
			ret = pm_runtime_get_sync(e->dev);
			if (ret) {
				pr_err("%s: get_sync failed\n", __func__);
				return ret;
			}
		}

		ecu_start(e);
		e->start_time = ktime_get();

		if (e->type == ECU_TYPE__BLK) {
			ret = pm_runtime_put_sync(e->dev);
			if (ret) {
				pr_err("%s: put_sync failed\n", __func__);
				return ret;
			}
		}
	} else {
		if (e->type == ECU_TYPE__BLK) {
			ret = pm_runtime_get_sync(e->dev);
			if (ret) {
				pr_err("%s: get_sync failed\n", __func__);
				return ret;
			}
		}

		e->end_time = ktime_get();
		ecu_stop(e);

		if (e->type == ECU_TYPE__BLK) {
			ret = pm_runtime_put_sync(e->dev);
			if (ret) {
				pr_err("%s: put_sync failed\n", __func__);
				return ret;
			}
		}

		mutex_lock(&e->lock);
		e->profile_en = false;
		mutex_unlock(&e->lock);

		mutex_lock(&ecu_global_lock);
		profile_en[e->type] &= ~(1 << e->idx);
		mutex_unlock(&ecu_global_lock);
	}

	return count;
}

static DEVICE_ATTR_RW(profile_en);
static struct attribute *exynos_ecu_attrs[] = {
	&dev_attr_profile_en.attr,
	NULL,
};

static struct attribute_group exynos_ecu_group = {
	.name = "ecu_dev",
	.attrs = exynos_ecu_attrs,
};

static int ecu_pd_handler(struct notifier_block *nb,
				unsigned long event, void *arg)
{
	struct ecu_info *e;

	if (event != EXYPD__OFF_PRE && event != EXYPD__ON_POST)
		goto skip;

	mutex_lock(&ecu_global_lock);

	if (profile_en[ECU_TYPE__BLK] == 0)
		goto unlock;

	list_for_each_entry(e, &ecu_dev_list, entry) {
		struct generic_pm_domain *gpd;
		struct exynos_pm_domain *epd;

		if (e->type != ECU_TYPE__BLK || !e->profile_en)
			continue;

		if (!e->dev || !e->dev->pm_domain)
			continue;

		gpd = pd_to_genpd(e->dev->pm_domain);
		if (!gpd)
			continue;
		
		epd = container_of(gpd, struct exynos_pm_domain, genpd);
		if (!epd)
			continue;

		if (epd != (struct exynos_pm_domain *)arg)
			continue;
		
		switch (event) {
			case EXYPD__OFF_PRE:
				ecu_stop(e);
				break;
			case EXYPD__ON_POST:
				ecu_start(e);
				break;
			default:
				break;
		}
	}

unlock:
	mutex_unlock(&ecu_global_lock);
skip:
	return NOTIFY_OK;
}

static struct notifier_block ecu_pd_nb = {
	.notifier_call = ecu_pd_handler,
};

static int ecu_cpupm_notifier(struct notifier_block *self,
				unsigned long cmd, void *v)
{
	struct ecu_info *e;

	if (profile_en[ECU_TYPE__SYS] == 0)
		return NOTIFY_DONE;

	list_for_each_entry_reverse(e, &ecu_dev_list, entry) {
		if (e->type != ECU_TYPE__SYS || !e->profile_en)
			continue;

		switch (cmd) {
			case SICD_ENTER:
				ecu_stop(e);
				break;
			case SICD_EXIT:
				ecu_start(e);
				break;
			default:
				break;
		}
	}

	return NOTIFY_DONE;
}

static struct notifier_block ecu_cpupm_nb = {
	.notifier_call = ecu_cpupm_notifier,
};

static int ecu_syscore_suspend(void)
{
	struct ecu_info *e;

	if (profile_en[ECU_TYPE__SYS] == 0)
		return 0;

	list_for_each_entry_reverse(e, &ecu_dev_list, entry) {
		if (e->type != ECU_TYPE__SYS || !e->profile_en)
			continue;
		ecu_stop(e);
	}

	return 0;
}

static void ecu_syscore_resume(void)
{
	struct ecu_info *e;

	if (profile_en[ECU_TYPE__SYS] == 0)
		return ;

	list_for_each_entry_reverse(e, &ecu_dev_list, entry) {
		if (e->type != ECU_TYPE__SYS || !e->profile_en)
			continue;
		ecu_start(e);
	}

	return ;
}


static struct exynos_s2i_ops ecu_s2i_ops = {
	.suspend	= ecu_syscore_suspend,
	.resume		= ecu_syscore_resume,
};

static int ecu_dt_parse(struct platform_device *pdev)
{
	struct ecu_info *e;
	struct device_node *np = pdev->dev.of_node, *_np;
	struct device *dev = &pdev->dev;
	int i = 0, ret, sz, err_line;
	int j = 0, bit_pos = 0;

	e = devm_kzalloc(dev, sizeof(struct ecu_info), GFP_KERNEL);
	if (!e) {
		err_line = __LINE__;
		ret = -ENOMEM;
		goto err_ret;
	}

	dev_set_drvdata(dev, e);
	e->dev = dev;

	ret = of_property_read_u32(np, "type", &e->type);
	if (ret || e->type >= ECU_TYPE__MAX) {
		err_line = __LINE__;
		ret = -ENODEV;
		goto err_ret;
	}

	/* base address */
	while (of_get_address(np, i++, NULL, NULL))
		e->nr_bases++;

	if (e->nr_bases == 0) {
		err_line = __LINE__;
		ret = -EINVAL;
		goto err_ret;
	}

	e->bases = devm_kcalloc(dev, e->nr_bases, sizeof(void __iomem *), GFP_KERNEL);
	if (!e->bases) {
		err_line = __LINE__;
		ret = -ENOMEM;
		goto err_ret;
	}

	e->sz_bases = devm_kcalloc(dev, e->nr_bases, sizeof(int), GFP_KERNEL);
	if (!e->sz_bases) {
		err_line = __LINE__;
		ret = -ENOMEM;
		goto err_ret;
	}

	for (i = 0; i < e->nr_bases; i++) {
		struct resource res;

		ret = of_address_to_resource(np, i, &res);
		if (ret) {
			err_line = __LINE__;
			ret = -EINVAL;
			goto err_ret;
		}
		e->sz_bases[i] = resource_size(&res);
		e->bases[i] = devm_ioremap(dev, res.start, e->sz_bases[i]);
		if (ret || e->sz_bases[i] == 0 || !e->bases[i]) {
			err_line = __LINE__;
			ret = -ENODEV;
			goto err_ret;
		}
	}

	/* init */
	ret = of_property_count_elems_of_size(np, "seq_init", sizeof(struct ecu_seq));
	if (ret > 0) {
		e->len_init = ret;
		e->init = devm_kcalloc(dev, e->len_init, sizeof(struct ecu_seq), GFP_KERNEL);
		if (!e->init) {
			err_line = __LINE__;
			ret = -ENOMEM;
			goto err_ret;
		}

		sz = e->len_init * sizeof(struct ecu_seq) / sizeof(u32);
		ret = of_property_read_variable_u32_array(np, "seq_init",
							(u32 *)e->init,
							sz, sz);
		if (ret < 0) {
			err_line = __LINE__;
			ret = -EINVAL;
			goto err_ret;
		}

		for (i = 0; i < e->len_init; i++) {
			if (e->init[i].base_idx >= e->nr_bases ||
				e->init[i].offset > e->sz_bases[e->init[i].base_idx]) {
				err_line = __LINE__;
				ret = -EINVAL;
				goto err_ret;
			}
		}
	}

	/* deinit */
	ret = of_property_count_elems_of_size(np, "seq_deinit",	sizeof(struct ecu_seq));
	if (ret > 0) {
		e->len_deinit = ret;
		e->deinit = devm_kcalloc(dev, e->len_deinit, sizeof(struct ecu_seq), GFP_KERNEL);
		if (!e->deinit) {
			err_line = __LINE__;
			ret = -ENOMEM;
			goto err_ret;
		}

		sz = e->len_deinit * sizeof(struct ecu_seq) / sizeof(u32);
		ret = of_property_read_variable_u32_array(np, "seq_deinit",
							(u32 *)e->deinit,
							sz, sz);
		if (ret < 0) {
			err_line = __LINE__;
			ret = -EINVAL;
			goto err_ret;
		}

		for (i = 0; i < e->len_deinit; i++) {
			if (e->deinit[i].base_idx >= e->nr_bases ||
				e->deinit[i].offset > e->sz_bases[e->deinit[i].base_idx]) {
				err_line = __LINE__;
				ret = -EINVAL;
				goto err_ret;
			}
		}
	}

	/* Events */
	np = of_find_node_by_name(np, "events");
	if (!np) {
		err_line = __LINE__;
		ret = -ENODEV;
		goto err_ret;
	}

	e->nr_events = of_get_child_count(np);
	if (e->nr_events == 0) {
		err_line = __LINE__;
		ret = -ENODEV;
		goto err_ret;
	}
	e->events = devm_kcalloc(dev, e->nr_events, sizeof(struct ecu_event), GFP_KERNEL);
	if (!e->events) {
		err_line = __LINE__;
		ret = -ENOMEM;
		goto err_ret;
	}

	e->bitmap = devm_kcalloc(dev, sizeof(u32), sizeof(struct ecu_bitmap), GFP_KERNEL);
	if (!e->bitmap) {
		err_line = __LINE__;
		ret = -ENOMEM;
		goto err_ret;
	}

	i = 0,j = 0,bit_pos = 0;
	for_each_child_of_node(np, _np) {
		if (of_property_read_string(_np, "evtname", &e->events[i].name)) continue;
		if (of_property_read_u32(_np, "bit", &e->events[i].bit)) continue;
		if (of_property_read_u32(_np, "mode", &e->events[i].mode)) continue;
		if (of_property_read_u32(_np, "polarity", &e->events[i].polarity)) continue;

		if (e->events[i].bit < 32) {
			e->events[i].offset_cnt = OFFSET_COUNTER(e->events[i].bit);
			j = GET_EVENT_GRP(e->events[i].bit);
			bit_pos = (GET_EVENT_BIT(e->events[i].bit));
			e->bitmap[j].bitmap_en |= (1 << bit_pos);
			e->bitmap[j].bitmap_mode |= (e->events[i].mode << bit_pos);
			e->bitmap[j].bitmap_polarity |= (e->events[i].polarity << bit_pos);
		}
		i++;
	}

	e->nr_event_grp = j;
	return 0;

err_ret:
	dev_err(dev, "%s: line: %d, ret: %d\n", __func__, err_line, ret);
	return ret;
}

static int ecu_probe(struct platform_device *pdev)
{
	int ret = 0;
	struct ecu_info *e;
	static bool cpupm_notifier_registered;
	static bool s2i_ops_registered;
	static u8 ecu_idx[ECU_TYPE__MAX];

	dev_info(&pdev->dev, "%s+++\n", __func__);

	ret = ecu_dt_parse(pdev);
	if (ret < 0) {
		dev_err(&pdev->dev, "DRV DT parse failed\n");
		return ret;
	}

	ret = sysfs_create_group(&pdev->dev.kobj, &exynos_ecu_group);
	if (ret) {
		dev_err(&pdev->dev, "Failed to create sysfs.\n");
		return ret;
	}

	e = dev_get_drvdata(&pdev->dev);

	mutex_init(&e->lock);

	if (e->type == ECU_TYPE__BLK) {
		pm_runtime_enable(&pdev->dev);
		ret = exynos_pd_add_notifier(&pdev->dev, &ecu_pd_nb);
		if (ret) {
			dev_err(&pdev->dev, "Failed to add pd notifier\n");
			return -EINVAL;
		}
	}

	e->idx = ecu_idx[e->type]++;
	if (e->idx >= 32) {
		dev_err(&pdev->dev, "ECU idx exceeded(32)\n");
		return -ENOMEM;
	}

	device_enable_async_suspend(&pdev->dev);

	mutex_lock(&ecu_global_lock);
	list_add(&e->entry, &ecu_dev_list);

	if (!cpupm_notifier_registered) {
		exynos_cpupm_notifier_register(&ecu_cpupm_nb);
		cpupm_notifier_registered = true;
	}
	if (!s2i_ops_registered) {
		register_exynos_s2i_ops(&ecu_s2i_ops);
		s2i_ops_registered = true;
	}
	mutex_unlock(&ecu_global_lock);

	dev_info(&pdev->dev, "%s---\n", __func__);

	return ret;
}

static void ecu_remove(struct platform_device *pdev)
{
	struct ecu_info *e = platform_get_drvdata(pdev);

	mutex_lock(&ecu_global_lock);
	list_del(&e->entry);
	mutex_unlock(&ecu_global_lock);

	platform_set_drvdata(pdev, NULL);
}

static int ecu_runtime_suspend(struct device *dev)
{
	return 0;
}

static int ecu_runtime_resume(struct device *dev)
{
	return 0;
}

static int ecu_suspend(struct device *dev)
{
	device_set_wakeup_path(dev);
	return 0;
}

static int ecu_resume(struct device *dev)
{
	return 0;
}

static const struct dev_pm_ops ecu_pm_ops = {
	.suspend	= ecu_suspend,
	.resume		= ecu_resume,
	.runtime_suspend = ecu_runtime_suspend,
	.runtime_resume = ecu_runtime_resume,
};

static const struct of_device_id ecu_match[] = {
	{ .compatible = "samsung,exynos-ecu" },
	{},
};
MODULE_DEVICE_TABLE(of, ecu_match);

static struct platform_driver exynos_ecu_driver = {
	.probe	= ecu_probe,
	.remove	= ecu_remove,
	.driver	= {
		.name = "exynos-ecu",
		.owner	= THIS_MODULE,
		.of_match_table	= ecu_match,
		.pm	= &ecu_pm_ops,
	},
};
module_platform_driver(exynos_ecu_driver);

MODULE_SOFTDEP("pre: exynos-pd exynos-cpupm");
MODULE_DESCRIPTION("Exynos ECU driver");
MODULE_LICENSE("GPL");
