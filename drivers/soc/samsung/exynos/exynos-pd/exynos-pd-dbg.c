/*
 * Exynos PM domain debugfs support.
 *
 * Copyright (c) 2016 Samsung Electronics Co., Ltd.
 *              http://www.samsung.com
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/of_address.h>
#include <linux/of_platform.h>
#include <linux/sched.h>
#include <linux/fs.h>
#include <linux/uaccess.h>

#include <soc/samsung/cal-if.h>
#include <soc/samsung/exynos-pd.h>

#ifdef CONFIG_DEBUG_FS
#define INFO_SIZE	(SZ_64K)

static struct dentry *exynos_pd_dbg_root;
static bool profile_init_done;
static struct exynos_pd_profile_info *exynos_pd_profile_info;

static int exynos_pd_dbg_long_test(struct device *dev)
{
	int ret, i;

	pr_info("%s %s: test start.\n", EXYNOS_PD_DBG_PREFIX, __func__);

	if (pm_runtime_enabled(dev) && pm_runtime_active(dev)) {
		ret = pm_runtime_put_sync(dev);
		if (ret) {
			pr_err("%s %s: put sync failed.\n",
					EXYNOS_PD_DBG_PREFIX, __func__);
			return ret;
		}
	}

	for (i = 0; i < 100; i++) {
		ret = pm_runtime_get_sync(dev);
		if (ret) {
			pr_err("%s %s: get sync failed.\n",
					EXYNOS_PD_DBG_PREFIX, __func__);
			return ret;
		}
		mdelay(50);
		ret = pm_runtime_put_sync(dev);
		if (ret) {
			pr_err("%s %s: put sync failed.\n",
					EXYNOS_PD_DBG_PREFIX, __func__);
			return ret;
		}
		mdelay(50);
	}

	pr_info("%s %s: test done.\n", EXYNOS_PD_DBG_PREFIX, __func__);

	return ret;
}

static struct generic_pm_domain *exynos_pd_dbg_dev_to_genpd(struct device *dev)
{
	if (IS_ERR_OR_NULL(dev->pm_domain))
		return ERR_PTR(-EINVAL);

	return pd_to_genpd(dev->pm_domain);
}

static void exynos_pd_dbg_genpd_lock(struct generic_pm_domain *genpd)
{
	mutex_lock(&genpd->mlock);
}

static void exynos_pd_dbg_genpd_unlock(struct generic_pm_domain *genpd)
{
	mutex_unlock(&genpd->mlock);
}

static int exynos_pd_dbg_summary_show(struct generic_pm_domain *genpd, char *buf, int r)
{
	static const char * const gpd_status_lookup[] = {
		[GENPD_STATE_ON] = "on",
		[GENPD_STATE_OFF] = "off"
	};
	static const char * const rpm_status_lookup[] = {
		[RPM_ACTIVE] = "active",
		[RPM_RESUMING] = "resuming",
		[RPM_SUSPENDED] = "suspended",
		[RPM_SUSPENDING] = "suspending"
	};
	const char *p = "";
	struct pm_domain_data *pm_data;
	struct gpd_link *link;

	exynos_pd_dbg_genpd_lock(genpd);

	if (genpd->status >= ARRAY_SIZE(gpd_status_lookup)) {
		r += sprintf("%s invalid GPD_STATUS\n", EXYNOS_PD_DBG_PREFIX);
		exynos_pd_dbg_genpd_unlock(genpd);
		return r;
	}

	r += sprintf(buf + r,"[GENPD] : %-30s [GPD_STATUS] : %-15s\n", genpd->name, gpd_status_lookup[genpd->status]);

	list_for_each_entry(pm_data, &genpd->dev_list, list_node) {
		if (pm_data->dev->power.runtime_error)
			p = "error";
		else if (pm_data->dev->power.disable_depth)
			p = "unsupported";
		else if (pm_data->dev->power.runtime_status < ARRAY_SIZE(rpm_status_lookup))
			p = rpm_status_lookup[pm_data->dev->power.runtime_status];
		else
			WARN_ON(1);

		r += sprintf(buf + r,"\t[DEV] : %-30s [RPM_STATUS] : %-15s\n",
					dev_name(pm_data->dev), p);
	}

	list_for_each_entry(link, &genpd->parent_links, parent_node)
		r = exynos_pd_dbg_summary_show(link->child, buf, r);
	exynos_pd_dbg_genpd_unlock(genpd);

	return r;
}

static ssize_t exynos_pd_dbg_read(struct file *file, char __user *user_buf,
				size_t count, loff_t *ppos)
{
	struct device *dev = file->private_data;
	struct generic_pm_domain *genpd = exynos_pd_dbg_dev_to_genpd(dev);
	int r = 0;
	char* buf;

	buf = kmalloc(INFO_SIZE, GFP_KERNEL);

	r = exynos_pd_dbg_summary_show(genpd, buf, r);

	r = simple_read_from_buffer(user_buf, count, ppos, buf, r);
	kfree(buf);

	return r;
}

static ssize_t exynos_pd_dbg_write(struct file *file, const char __user *user_buf,
				size_t count, loff_t *ppos)
{
	struct device *dev = file->private_data;
	char buf[32];
	size_t buf_size;

	buf_size = min(count, (sizeof(buf)-1));
	if (copy_from_user(buf, user_buf, buf_size))
		return -EFAULT;

	switch (buf[0]) {
	case '0':
		if (pm_runtime_put_sync(dev))
			pr_err("%s %s: put sync failed.\n",
					EXYNOS_PD_DBG_PREFIX, __func__);
		break;
	case '1':
		if (pm_runtime_get_sync(dev))
			pr_err("%s %s: get sync failed.\n",
					EXYNOS_PD_DBG_PREFIX, __func__);
		break;
	case 'c':
		exynos_pd_dbg_long_test(dev);
		break;
	default:
		pr_err("%s %s: Invalid input ['0'|'1'|'c']\n",
				EXYNOS_PD_DBG_PREFIX, __func__);
		break;
	}

	return count;
}

static const struct file_operations exynos_pd_dbg_fops = {
	.open = simple_open,
	.read = exynos_pd_dbg_read,
	.write = exynos_pd_dbg_write,
	.llseek = default_llseek,
};

static ssize_t exynos_pd_profile_read(struct file *file, char __user *user_buf,
				size_t count, loff_t *ppos)
{
	int r = 0;
	char* buf;
	struct exynos_pd_profile *profile;
	u64 end_time, profile_time, idle;

	buf = kmalloc(INFO_SIZE, GFP_KERNEL);

	if (is_exynos_pd_profile_running()) {
		r += sprintf(buf + r, "profiler is running\n");
		r += sprintf(buf + r, "echo 0 > d/exynos-pd/exynos-pd-profile\n");
	} else {
		end_time = exynos_pd_profile_info->profile_end_ktime;
		profile_time = end_time - exynos_pd_profile_info->profile_start_ktime;

		r += sprintf(buf + r, "profile total time : %llu ns\n", profile_time);

		list_for_each_entry(profile, &exynos_pd_profile_info->head, list) {
			idle = profile->pd->idle_time;
			r += sprintf(buf + r, "[%10s] idle : %3llu.%02llu %% | count : %4d\n", profile->pd->name,
					(idle * 100) / profile_time, DIV_ROUND_CLOSEST(((idle * 100) % profile_time) * 100, profile_time), profile->pd->off_count);
		}
	}
	r = simple_read_from_buffer(user_buf, count, ppos, buf, r);
	kfree(buf);

	return r;
}

static ssize_t exynos_pd_profile_write(struct file *file, const char __user *user_buf,
				size_t count, loff_t *ppos)
{
	char buf[32];
	size_t buf_size;
	struct exynos_pd_profile *profile;
	u64 time = sched_clock();

	buf_size = min(count, (sizeof(buf)-1));
	if (copy_from_user(buf, user_buf, buf_size))
		return -EFAULT;

	switch (buf[0]) {
		case '0':
			if (is_exynos_pd_profile_running()) {
				exynos_pd_profile_enable(false);
				list_for_each_entry(profile, &exynos_pd_profile_info->head, list) {
					if (!cal_pd_status(profile->pd->cal_pdid) && profile->pd->off_start_ktime) {
						profile->pd->idle_time += time - profile->pd->off_start_ktime;
					}
				}
				exynos_pd_profile_info->profile_end_ktime = time;
			}
			break;
		case '1':
			if (!is_exynos_pd_profile_running()) {
				exynos_pd_profile_enable(true);
				exynos_pd_profile_info->profile_start_ktime = time;
				exynos_pd_profile_info->profile_end_ktime = 0;
				list_for_each_entry(profile, &exynos_pd_profile_info->head, list) {
					profile->pd->off_start_ktime = profile->pd->idle_time = profile->pd->off_count = 0;
					if (!cal_pd_status(profile->pd->cal_pdid)) {
						profile->pd->off_start_ktime = time;
					}
				}
			}
			break;
		default:
			pr_err("%s %s: Invalid input ['0'|'1']\n",
					EXYNOS_PD_DBG_PREFIX, __func__);
			break;
	}

	return count;
}

static const struct file_operations exynos_pd_profile_fops = {
	.open = simple_open,
	.read = exynos_pd_profile_read,
	.write = exynos_pd_profile_write,
	.llseek = default_llseek,
};
#endif

static int exynos_pd_dbg_probe(struct platform_device *pdev)
{
	int ret;
	struct exynos_pd_dbg_info *dbg_info;
	struct exynos_pm_domain *pd;
	struct exynos_pd_profile *pd_profile;
	struct generic_pm_domain *genpd;

	dbg_info = kzalloc(sizeof(struct exynos_pd_dbg_info), GFP_KERNEL);
	if (!dbg_info) {
		pr_err("%s %s: could not allocate mem for dbg_info\n",
				EXYNOS_PD_DBG_PREFIX, __func__);
		ret = -ENOMEM;
		goto err_dbg_info;
	}
	dbg_info->dev = &pdev->dev;
#ifdef CONFIG_DEBUG_FS
	if (!exynos_pd_dbg_root) {
		exynos_pd_dbg_root = debugfs_create_dir("exynos-pd", NULL);
		if (!exynos_pd_dbg_root) {
			pr_err("%s %s: could not create debugfs dir\n",
					EXYNOS_PD_DBG_PREFIX, __func__);
			ret = -ENOMEM;
			goto err_dbgfs_root;
		}
	}
	dbg_info->fops = exynos_pd_dbg_fops;
	dbg_info->d = debugfs_create_file(dev_name(&pdev->dev), 0644,
			exynos_pd_dbg_root, dbg_info->dev, &dbg_info->fops);
	if (!dbg_info->d) {
		pr_err("%s %s: could not creatd debugfs file\n",
				EXYNOS_PD_DBG_PREFIX, __func__);
		ret = -ENOMEM;
		goto err_dbgfs_pd;
	}

	if (!exynos_pd_profile_info) {
		exynos_pd_profile_info = kzalloc(sizeof(struct exynos_pd_profile_info), GFP_KERNEL);
		if (exynos_pd_profile_info) {
			exynos_pd_profile_info->fops = exynos_pd_profile_fops;
			exynos_pd_profile_info->d = debugfs_create_file("exynos-pd-profile", 0644,
					exynos_pd_dbg_root, NULL, &exynos_pd_profile_info->fops);
			INIT_LIST_HEAD(&exynos_pd_profile_info->head);
			profile_init_done = true;
		}
	}

#endif
	platform_set_drvdata(pdev, dbg_info);
	device_enable_async_suspend(&pdev->dev);

	pm_runtime_enable(&pdev->dev);

	if (profile_init_done) {
		pd_profile = kzalloc(sizeof(struct exynos_pd_profile), GFP_KERNEL);
		if (pd_profile) {
			genpd = exynos_pd_dbg_dev_to_genpd(&pdev->dev);
			pd = container_of(genpd, struct exynos_pm_domain, genpd);
			if (pd) {
			pd_profile->pd = pd;
			list_add(&pd_profile->list, &exynos_pd_profile_info->head);
			}
			else
				pr_info("[ERR] %s %d\n", __func__, __LINE__);
		}
	}

	return 0;

#ifdef CONFIG_DEBUG_FS
err_dbgfs_pd:
	debugfs_remove_recursive(exynos_pd_dbg_root);
err_dbgfs_root:
#endif
	kfree(dbg_info);
err_dbg_info:
	return ret;
}

static void exynos_pd_dbg_remove(struct platform_device *pdev)
{
	struct exynos_pd_dbg_info *dbg_info = platform_get_drvdata(pdev);
	struct device *dev = dbg_info->dev;

	if (pm_runtime_enabled(dev) && pm_runtime_active(dev))
		pm_runtime_put_sync(dev);

	pm_runtime_disable(dev);

#ifdef CONFIG_DEBUG_FS
	debugfs_remove_recursive(dbg_info->d);
	debugfs_remove_recursive(exynos_pd_dbg_root);
#endif
	kfree(dbg_info);

	platform_set_drvdata(pdev, NULL);
}

static int exynos_pd_dbg_runtime_suspend(struct device *dev)
{
	pr_info("%s %s's Runtime_Suspend\n",
			EXYNOS_PD_DBG_PREFIX, dev_name(dev));
	return 0;
}

static int exynos_pd_dbg_runtime_resume(struct device *dev)
{
	pr_info("%s %s's Runtime_Resume\n",
			EXYNOS_PD_DBG_PREFIX, dev_name(dev));
	return 0;
}

static int exynos_pd_dbg_suspend(struct device *dev)
{
	device_set_wakeup_path(dev);

	return 0;
}

static int exynos_pd_dbg_resume(struct device *dev)
{
	return 0;
}

static struct dev_pm_ops exynos_pd_dbg_pm_ops = {
	.runtime_suspend = exynos_pd_dbg_runtime_suspend,
	.runtime_resume = exynos_pd_dbg_runtime_resume,
	.suspend = exynos_pd_dbg_suspend,
	.resume = exynos_pd_dbg_resume,
};

#ifdef CONFIG_OF
static const struct of_device_id exynos_pd_dbg_match[] = {
	{
		.compatible = "samsung,exynos-pd-dbg",
	},
	{},
};
#endif

static struct platform_driver exynos_pd_dbg_drv = {
	.probe		= exynos_pd_dbg_probe,
	.remove		= exynos_pd_dbg_remove,
	.driver		= {
		.name	= "exynos_pd_dbg",
		.owner	= THIS_MODULE,
		.pm	= &exynos_pd_dbg_pm_ops,
#ifdef CONFIG_OF
		.of_match_table = exynos_pd_dbg_match,
#endif
	},
};

static int exynos_pd_dbg_init(void)
{
	return platform_driver_register(&exynos_pd_dbg_drv);
}
late_initcall(exynos_pd_dbg_init);

MODULE_LICENSE("GPL");
