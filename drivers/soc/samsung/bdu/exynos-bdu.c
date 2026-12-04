/*
 * Copyright (c) 2025 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

/*
 * Kernel version > = KERNEL_VERSION(5, 15, 0)
 * Trace format
 * Trace data file: /d/bdu/bdudump
 * Trace File Format:  ABDUSTAT / Trace
 */

/*
 * Sysfs:
 *
 * bdu_hrtimer_duration			: Timer duration in ms for periodic dump (default 4ms)
 * bdu_dump_addr_mask				: u64 filter mask  u64x4
 * bdu_dump_addr_value				: u64 filter value u64x4
 * bdu_dump_filter_en				: enable or disable filters (Filter in DCBA pattern) Default: Disabled
 * bdu_dump_tracepoint				: Trace source (default: CPU)
 * bdu_trex_node					: Set trace node for TREX source Check UM for mapping between Node and sel_node
 * bdu_trex_mode					: Set mode for TREX sources // 0: Transaction 1: ID and Routing 
 * bdu_dump_trace					: Start dumping the trace to DRAM ((W only) 0 : Stop 1: Start)
 * bdu_dump_circular_buffer		: Memory overwrite (0: No 1(Default): Yes )
 * peek							: Peek to address
 * poke							: poke value to given address
 *
 */

/** @dump trace
 *
 * maximim Trace size Maximum allocation can be 100MB (0x06400000 Bytes)
 * When max trace size is full
 * if (overwrite) => overwrite the oldest trace.
 * if (No overwrite) => Stop trace collection. File will be saved at the time of stopping the trace.
 */

/* @bus ports
* Port 0: BUS :		NOCL0
* Port 1: BUS 1 :	NOCL1A
* Port 2: BUS 2 :	CPU GLUE
* port 3: BUS 3 :	NOCL1B
* Port 4: BUS 4 :	TREX_P_NOCL0
*/

/* @bdu_dump_filter_en :
 * 0  : All Pass. No filtering
 * Manual mode: Values has to be populated from custom_bdu_addr_value and custom_bdu_addr_mask
 * custom_bdu_filter_option enables filters in DCBA pattern:
 * Example: 0x0001 enables Filter A with value and mask.
 * Example: 0x0011 enables Filter B and Filter A with values and masks. (store value through bdu_dump_addr_mask and bdu_dump_addr_value)
 */

 /* bdu_dump_addr_mask and bdu_dump_addr_mask
  *	Must be in <filter> <value> format:
  * Example echo "B 0xffffffffffffffff" > bdu_dump_addr_mask   <- filter B mask value 0xffffffffffffffff
  * Only upper case A/B/C/D allowed in <filter>
  */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/platform_device.h>
#include <linux/of_platform.h>
#include <linux/of_reserved_mem.h>
#include <linux/slab.h>
#include <linux/syscalls.h>
#include <linux/vmalloc.h>
#include <linux/sched/clock.h>
#include <linux/mm.h>
#include "exynos-bdu.h"
#include <linux/panic_notifier.h>
#include <linux/dma-mapping.h>
#include <linux/delay.h>
#include <linux/uaccess.h>
#include <linux/debugfs.h>
#if IS_ENABLED(CONFIG_DEBUG_SNAPSHOT)
#include <soc/samsung/exynos/debug-snapshot.h>
#endif

static struct exynos_bdu_data *bdu_data;

struct exynos_bdu_filter_ip bdu_ip_addr_arr[MAX_IP_IDS];

static void __iomem *exynos_bdu_remap(unsigned long addr, unsigned int size)
{
	int i;
	unsigned int num_pages = (size >> PAGE_SHIFT);
	pgprot_t prot = pgprot_writecombine(PAGE_KERNEL);
	struct page **pages = NULL;
	void __iomem *v_addr = NULL;

	if (!addr)
		return 0;

	pages = kmalloc_array(num_pages, sizeof(struct page *), GFP_ATOMIC);
	if (!pages)
		return 0;

	for (i = 0; i < num_pages; i++) {
		pages[i] = phys_to_page(addr);
		addr += PAGE_SIZE;
	}

	v_addr = vmap(pages, num_pages, VM_MAP, prot);
	kfree(pages);

	return v_addr;
}

static int bdu_panic_handler(struct notifier_block *nb, unsigned long l, void *buf)
{
	if (bdu_data->context.gdump_enable) {
		bdu_data->context.is_panic = 1;
		BDU_INFO("Panic while bdu is active. Flushing data to DRAM...");
		bdu_stop_capture(bdu_data->dev);
	}
	return 0;
}

static struct notifier_block nb_bdu_panic = {
	.notifier_call = bdu_panic_handler,
	.priority = INT_MAX - 1,
};

static ssize_t exynos_bdu_parse_dt(struct device_node *np, struct exynos_bdu_data *data)
{
	struct exynos_bdu_filter_ip *dt_data;
	struct device_node *child_np = NULL;
	int i = 0;
	int rc = 0;
	struct reserved_mem *rmem;
	struct device_node *rmem_np;

	BDU_DBG("Parsing data");
	if (!np) {
		BDU_ERR("Not probed");
		return -1;
	}
	dt_data = kzalloc(sizeof(*dt_data), GFP_KERNEL);
	if (!dt_data) {
		BDU_ERR("no alloc");
		return -1;
	}

	rmem_np = of_parse_phandle(data->dev->of_node, "memory-region", 0);
	if (!rmem_np) {
		BDU_ERR("%s: failed get reserved memory-region for bdu rmem_np\n", __func__);
		return -ENODEV;
	}

	rmem = of_reserved_mem_lookup(rmem_np);
	if (!rmem) {
		BDU_ERR("%s: failed get reserved memory-region for bdu\n", __func__);
		return -EINVAL;
	}

	data->dump_addr.p_addr = rmem->base;
	data->dump_addr.p_size = rmem->size;
	data->dump_addr.buff_size = rmem->size;
	if (!data->dump_addr.p_addr || !data->dump_addr.p_size) {
		BDU_ERR("%s: failed get dump address\n", __func__);
		return -ENOMEM;
	}
	for_each_available_child_of_node(np, child_np) {
		BDU_DBG("parsing %s", child_np->name);
		rc = of_property_read_u32(child_np, "ip_name", &dt_data->ip_name);
		if (rc) {
			BDU_ERR("Failed to read address property for %s", child_np->name);
			continue;
		}
		rc = of_property_read_u32(child_np, "ip_id", &dt_data->ip_id);
		if (rc) {
			BDU_ERR("Failed to read address property for %s", child_np->name);
			continue;
		}
		bdu_ip_addr_arr[i].ip_name = dt_data->ip_name;
		bdu_ip_addr_arr[i].ip_id = dt_data->ip_name;
	}
	return 0;
}

static u32 sci_peek(struct exynos_bdu_data *data, u32 base)
{
	return __raw_readl(data->dump_addr.sci_base + base);
}

static void sci_poke(struct exynos_bdu_data *data, u32 value, u32 base)
{
	__raw_writel(value, data->dump_addr.sci_base + base);
}

/******************** Sysfs functions ********************/


static ssize_t store_bdu_dump_tracepoint(struct device *dev,
					 struct device_attribute *attr,
				const char *buf, size_t count)
{
	struct platform_device *pdev = container_of(dev,
					struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);

	u32 port;
	int ret;

	if (data->dump_enable)
		return -EINVAL; // cannot change when dump is running

	ret = sscanf(buf, "%d", &port);
	if (ret != 1)
		return -EINVAL;

	data->context.bdu_dump_port = port;

	return count;
}

static ssize_t show_bdu_dump_tracepoint(struct device *dev,
					struct device_attribute *attr, char *buf)
{
	struct platform_device *pdev = container_of(dev,
				struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);
	ssize_t count = 0;

	count = snprintf(buf, PAGE_SIZE, "%d\n", data->context.bdu_dump_port);
	return count;
}

static ssize_t store_bdu_trex_node(struct device *dev,
				   struct device_attribute *attr,
				const char *buf, size_t count)
{
	struct platform_device *pdev = container_of(dev,
					struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);

	u32 lower;
	u32 higher;
	int ret;

	if (data->dump_enable)
		return -EINVAL; // cannot change when dump is running

	ret = sscanf(buf, "%d %d", &lower, &higher);
	if (ret != 2)
		return -EINVAL;

	data->context.trex_node_low = lower;
	data->context.trex_node_high = higher;

	return count;
}

static ssize_t show_bdu_trex_node(struct device *dev,
				  struct device_attribute *attr, char *buf)
{
	struct platform_device *pdev = container_of(dev,
				struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);
	ssize_t count = 0;

	count = snprintf(buf, PAGE_SIZE, "LSB Node: %d MSB node: %d\n", data->context.trex_node_low, data->context.trex_node_high);
	return count;
}

static ssize_t store_bdu_trex_mode(struct device *dev,
				   struct device_attribute *attr,
				const char *buf, size_t count)
{
	struct platform_device *pdev = container_of(dev,
					struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);

	int ret;
	if (data->dump_enable)
		return -EINVAL; // cannot change when dump is running

	ret = sscanf(buf, "%d", &data->context.trex_mode);
	if (ret != 1)
		return -EINVAL;

	return count;
}

static ssize_t show_bdu_trex_mode(struct device *dev,
				  struct device_attribute *attr, char *buf)
{
	struct platform_device *pdev = container_of(dev,
				struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);
	ssize_t count = 0;

	count = snprintf(buf, PAGE_SIZE, "Trex Mode: %d", data->context.trex_mode);
	return count;
}

static ssize_t store_bdu_dump_addr_mask(struct device *dev,
					struct device_attribute *attr,
				const char *buf, size_t count)
{
	int ret;
	struct platform_device *pdev = container_of(dev,
					struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);

	char filter = 0;
	int filter_num = 0;
	u64 value;
	if (data->dump_enable == 1) {
		BDU_ERR("Dump Already Running");
		return -EINVAL;
	}

	ret = sscanf(buf, "%c %llx",&filter, &value);
	if (ret != 2)
		return -EINVAL;
	if (filter < 'A' | filter > 'D')
		return -EINVAL;
	filter_num = (int)filter - 'A';

	data->context.custom_bdu_addr_mask[filter_num] = value;
	BDU_DBG("filter %c selected: value updated to %llx",filter,data->context.custom_bdu_addr_mask[filter_num]);
	return count;
}

static ssize_t show_bdu_dump_addr_mask(struct device *dev,
				       struct device_attribute *attr, char *buf)
{
	struct platform_device *pdev = container_of(dev,
				struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);
	ssize_t count = 0;

	count = snprintf(buf, PAGE_SIZE, "Filter A Mask: %llx\nFilter B Mask: %llx\nFilter C Mask: %llx\nFilter D Mask: %llx\n",
		data->context.custom_bdu_addr_mask[0],
		data->context.custom_bdu_addr_mask[1],
		data->context.custom_bdu_addr_mask[2],
		data->context.custom_bdu_addr_mask[3]
	);
	return count;
}

static ssize_t store_bdu_dump_addr_value(struct device *dev,
					 struct device_attribute *attr,
				const char *buf, size_t count)
{
	int ret;
	struct platform_device *pdev = container_of(dev,
					struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);
	char filter = 0;
	int filter_num = 0;
	u64 value;

	if (data->dump_enable == 1) {
		BDU_ERR("Dump Already Running");
		return -EINVAL;
	}

	ret = sscanf(buf, "%c %llx",&filter, &value);
	if (ret != 2)
		return -EINVAL;
	if (filter < 'A' | filter > 'D')
		return -EINVAL;
	filter_num = (int)filter - 'A';
	data->context.custom_bdu_addr_value[filter_num] = value;
	BDU_DBG("filter %c selected: value updated to %llx",filter,data->context.custom_bdu_addr_value[filter_num]);

	return count;
}

static ssize_t show_bdu_dump_addr_value(struct device *dev,
					struct device_attribute *attr, char *buf)
{
	struct platform_device *pdev = container_of(dev,
				struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);
	ssize_t count = 0;

	count = snprintf(buf, PAGE_SIZE, "Filter A value: %llx\nFilter B value: %llx\nFilter C value: %llx\nFilter D value: %llx\n",
		data->context.custom_bdu_addr_value[0],
		data->context.custom_bdu_addr_value[1],
		data->context.custom_bdu_addr_value[2],
		data->context.custom_bdu_addr_value[3]
	);
	return count;
}

static ssize_t show_bdu_dump_filter_en(struct device *dev,
				       struct device_attribute *attr, char *buf)
{
	struct platform_device *pdev = container_of(dev,
					struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);
	ssize_t count = 0;

	count = snprintf(buf, PAGE_SIZE, "%x\n", data->context.custom_bdu_filter_option);
	return count;
}

static ssize_t store_bdu_dump_filter_en(struct device *dev,
					struct device_attribute *attr,
				const char *buf, size_t count)
{
	int ret;
	struct platform_device *pdev = container_of(dev,
					struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);

	if (data->dump_enable == 1) {
		BDU_ERR("Dump Already Running");
		return -EINVAL;
	}

	ret = sscanf(buf, "%x", &data->context.custom_bdu_filter_option);
	if (ret != 1)
		return -EINVAL;

	return count;
}

static ssize_t store_bdu_dump_trace(struct device *dev,
				    struct device_attribute *attr,
				const char *buf, size_t count)
{
	struct platform_device *pdev = container_of(dev,
					struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);
	unsigned int dumpsize;
	int ret;

	ret = sscanf(buf, "%u",	&dumpsize);
	if (ret != 1)
		return -EINVAL;

	// 0 to disable, nonzero to enable
	// return error if enabling something already enabled
	// or disabling something already disabled
	if (((dumpsize > 0) ? 1 : 0) == data->dump_enable) {
		BDU_ERR("Dump already Enabled / Disabled");
		return -EINVAL;
	}
	if (dumpsize > 0) {
		data->context.gdump_enable = 1;
		ssize_t ret = bdu_start_capture(dev);

		if (ret != 0)
			return ret;
	} else {
		data->context.gdump_enable = 0;
		ssize_t ret = bdu_stop_capture(dev);

		if (ret != 0)
			return ret;
	}
	data->dump_enable = (dumpsize > 0) ? 1 : 0;
	return count;
}

static ssize_t store_bdu_dump_buffer_hold(struct device *dev,
					  struct device_attribute *attr,
			const char *buf, size_t count)
{
	struct platform_device *pdev = container_of(dev,
					struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);

	if (data->dump_enable == 1) {
		BDU_ERR("Dump Already Running");
		return -EINVAL;
	}

	ssize_t ret = sscanf(buf, "%i", &data->context.bdu_hold_memory);

	if (ret != 1)
		return -EINVAL;

	return count;
}

static ssize_t show_bdu_dump_buffer_hold(struct device *dev,
					 struct device_attribute *attr, char *buf)
{
		struct platform_device *pdev = container_of(dev,
				struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);
	ssize_t count = snprintf(buf, PAGE_SIZE, "%d\n", data->context.bdu_hold_memory);
	return count;
}

static u32 peekaddr;
static ssize_t store_peek(struct device *dev,
			  struct device_attribute *attr,
			const char *buf, size_t count)
{
	ssize_t ret = sscanf(buf, "%i", &peekaddr);

	if (ret != 1)
		return -EINVAL;

	return count;
}

static ssize_t show_peek(struct device *dev,
			 struct device_attribute *attr, char *buf)
{
	struct platform_device *pdev = container_of(dev,
					struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);
	ssize_t count = 0;
	void *p = __translate(peekaddr, data);
	u32 value;

	// SCI : we need to do IPC call
	if (peekaddr >= SCI_BASE && peekaddr < SCI_BASE + SZ_4K)
		value = sci_peek(data, peekaddr - SCI_BASE);
	else if (p)
		value = __raw_readl(p);
	else
		return -EINVAL;

	count = snprintf(buf, PAGE_SIZE, "%08x\n", value);

	return count;
}

static ssize_t store_poke(struct device *dev,
			  struct device_attribute *attr,
			const char *buf, size_t count)
{
	struct platform_device *pdev = container_of(dev,
					struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);
	u32 pokeaddr, pokedata;
	ssize_t ret = sscanf(buf, "%i %i", &pokeaddr, &pokedata);
	void *p;

	if (ret != 2)
		return -EINVAL;

	p = __translate(pokeaddr, data);

	if (pokeaddr >= SCI_BASE && pokeaddr < SCI_BASE + SZ_4K)
		sci_poke(data, pokedata, pokeaddr - SCI_BASE);
	else if (p)
		__raw_writel(pokedata, p);
	else
		return -EINVAL;
	return count;
}

static ssize_t show_hrtimer_duration(struct device *dev,
				     struct device_attribute *attr, char *buf)
{
	struct platform_device *pdev = container_of(dev,
					struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);
	ssize_t count = 0;
	unsigned int enable = data->context.hrtimer_duration;

	count += snprintf(buf + count, PAGE_SIZE, "hrtimer_duration (ms) : %d\n", enable);

	return count;
}

static ssize_t store_hrtimer_duration(struct device *dev,
				      struct device_attribute *attr,
				const char *buf, size_t count)
{
	unsigned int enable;
	int ret;
	struct platform_device *pdev = container_of(dev,
					struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);

	ret = sscanf(buf, "%u",	&enable);
	if (ret != 1)
		return -EINVAL;

	data->context.hrtimer_duration = enable;

	return count;
}

static ssize_t bdu_dump_show(struct file *file, char __user *user_buf,
			     size_t count, loff_t *ppos)
{
	struct exynos_bdu_data *data = bdu_data;
	size_t ret;
	ssize_t trans_count;
	loff_t pos = ppos[0];
	char *base_addr;
	u64 additional_buff[3];

	additional_buff[0] = (u64)BDU_RAM_SIGN2 << 32;
	additional_buff[0] |= (u64)data->context.bdu_dump_timestamp;
	additional_buff[1] = (u64)data->dump_addr.dram_address;
	additional_buff[2] = (u64)data->dump_addr.bdu_buf_size;
	additional_buff[2] |= (u64)data->context.bdu_dump_port << 32;

	ret = copy_to_user(user_buf, additional_buff, sizeof(additional_buff));
	trans_count = sizeof(additional_buff);
	*ppos += trans_count;

	if (pos >= (long long)data->dump_addr.bdu_buf_size)
		return 0;
	if (!!((data->dump_addr.bdu_buf_size - pos) / count))
		trans_count = count;
	else
		trans_count = (data->dump_addr.bdu_buf_size - pos);

	base_addr = (char *)data->dump_addr.dram_address + (u64)pos;

	ret = copy_to_user(user_buf, (void *)base_addr, trans_count);
	trans_count -= ret;
	*ppos = pos + trans_count;

	return trans_count;
}

/******************** Sysfs Nodes ********************/
static DEVICE_ATTR(bdu_hrtimer_duration, 0640, show_hrtimer_duration, store_hrtimer_duration);
static DEVICE_ATTR(bdu_dump_addr_mask, 0640, show_bdu_dump_addr_mask, store_bdu_dump_addr_mask);
static DEVICE_ATTR(bdu_dump_addr_value, 0640, show_bdu_dump_addr_value, store_bdu_dump_addr_value);
static DEVICE_ATTR(bdu_dump_filter_en, 0640, show_bdu_dump_filter_en, store_bdu_dump_filter_en);
static DEVICE_ATTR(bdu_dump_tracepoint, 0640, show_bdu_dump_tracepoint, store_bdu_dump_tracepoint);
static DEVICE_ATTR(bdu_trex_node, 0640, show_bdu_trex_node, store_bdu_trex_node);
static DEVICE_ATTR(bdu_trex_mode, 0640, show_bdu_trex_mode, store_bdu_trex_mode);
static DEVICE_ATTR(bdu_dump_trace, 0640, NULL, store_bdu_dump_trace);
static DEVICE_ATTR(peek, 0640, show_peek, store_peek);
static DEVICE_ATTR(poke, 0640, NULL, store_poke);
static DEVICE_ATTR(bdu_dump_circular_buffer, 0640, show_bdu_dump_buffer_hold, store_bdu_dump_buffer_hold);

static struct attribute *exynos_bdu_sysfs_entries[] = {
	&dev_attr_bdu_hrtimer_duration.attr,
	&dev_attr_bdu_dump_tracepoint.attr,
	&dev_attr_bdu_dump_addr_mask.attr,
	&dev_attr_bdu_dump_addr_value.attr,
	&dev_attr_bdu_dump_filter_en.attr,
	&dev_attr_bdu_dump_trace.attr,
	&dev_attr_bdu_dump_circular_buffer.attr,
	&dev_attr_bdu_trex_node.attr,
	&dev_attr_bdu_trex_mode.attr,
	&dev_attr_peek.attr,
	&dev_attr_poke.attr,
	NULL,
};

static struct attribute_group exynos_bdu_attr_group = {
	.name	= "bdu_attr",
	.attrs	= exynos_bdu_sysfs_entries,
};

static const struct file_operations bdu_dump_fops = {
	.open = simple_open,
	.read = bdu_dump_show,
	.llseek = default_llseek,
};

/******************** Probe and Remove ********************/

static int __init exynos_bdu_probe(struct platform_device *pdev)
{
	int ret = 0;
	struct exynos_bdu_data *data;
	struct dentry *debugfs_root;

	data = kzalloc(sizeof(struct exynos_bdu_data), GFP_KERNEL);
	if (!data) {
		BDU_ERR("%s: failed to allocate BDU device\n", __func__);
		ret = -ENOMEM;
		goto err_data;
	}

	data->dev = &pdev->dev;
	bdu_data = data;

	data->dump_addr.bdu_buf_size = 0;

	exynos_bdu_parse_dt(data->dev->of_node, data);
	BDU_INFO("Allocating memory");
	dbg_snapshot_add_bl_item_info(BDU_DSS_NAME,
				      data->dump_addr.p_addr, data->dump_addr.p_size);
	data->dump_addr.dram_address = exynos_bdu_remap(data->dump_addr.p_addr, data->dump_addr.p_size);
	BDU_INFO("Dump size allocated is %x", (uint32_t)data->dump_addr.p_addr);
	BDU_INFO("Address allocated is %llx", (uint64_t)data->dump_addr.dram_address);

	hrtimer_init(&data->bdu_hrtimer, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
	bdu_init(data);
	platform_set_drvdata(pdev, data);

	ret = sysfs_create_group(&data->dev->kobj, &exynos_bdu_attr_group);
	if (ret) {
		BDU_ERR("%s: failed creat sysfs for Exynos BDU\n", __func__);
		goto err_ioremap;
	}

	atomic_notifier_chain_register(&panic_notifier_list, &nb_bdu_panic);

	debugfs_root = debugfs_create_dir("bdu", NULL);
	if (debugfs_root)
		debugfs_create_file("bdudump", 0644, debugfs_root, NULL, &bdu_dump_fops);

	BDU_INFO("%s: exynos BDU driver is initialized!!\n", __func__);
	return 0;

err_ioremap:
err_data:
	return ret;
}

static int bdu_suspend(struct device *dev)
{
	struct platform_device *pdev = container_of(dev,
				struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);

	BDU_INFO("BDU entering sleep");
	data->context.is_sleep = 1;
	if (data->dump_enable) {
		bdu_enter_sleep(dev);
	}
	return 0;
}

static int bdu_resume(struct device *dev)
{
	struct platform_device *pdev = container_of(dev,
				struct platform_device, dev);
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);

	BDU_INFO("BDU Resume");
	if (data->dump_enable) {
		bdu_start_capture(data->dev);
		data->context.is_sleep = 0;
	}
	return 0;
}

static struct dev_pm_ops exynos_bdu_pm_ops = {
	SET_NOIRQ_SYSTEM_SLEEP_PM_OPS(bdu_suspend, bdu_resume)
};

static void exynos_bdu_remove(struct platform_device *pdev)
{
	struct exynos_bdu_data *data = platform_get_drvdata(pdev);

	sysfs_remove_group(&data->dev->kobj, &exynos_bdu_attr_group);
	platform_set_drvdata(pdev, NULL);
	iounmap(data->dump_addr.cnt_sfr_base);
	kfree(data);
	BDU_INFO("%s: exynos BDU driver is removed!!\n", __func__);
}

static struct platform_device_id exynos_bdu_driver_ids[] = {
	{ .name = EXYNOS_BDU_MODULE_NAME, },
	{},
};
MODULE_DEVICE_TABLE(platform, exynos_bdu_driver_ids);

static const struct of_device_id exynos_bdu_match[] = {
	{ .compatible = "samsung,exynos-bdu", },
	{},
};

static struct platform_driver exynos_bdu_driver = {
	.remove = exynos_bdu_remove,
	.id_table = exynos_bdu_driver_ids,
	.driver = {
		.name = EXYNOS_BDU_MODULE_NAME,
		.owner = THIS_MODULE,
		.pm = &exynos_bdu_pm_ops,
		.of_match_table = exynos_bdu_match,
	},
};

module_platform_driver_probe(exynos_bdu_driver, exynos_bdu_probe);

MODULE_AUTHOR("Nihar Shah <himanshu.ns@samsung.com>");
MODULE_DESCRIPTION("Samsung BDU dump-to-DRAM driver");
MODULE_LICENSE("GPL");
