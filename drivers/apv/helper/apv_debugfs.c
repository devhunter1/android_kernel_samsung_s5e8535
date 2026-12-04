// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * drivers/media/platform/exynos/apv/helper/apv_debugfs.c
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com/
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <linux/debugfs.h>
#include <linux/seq_file.h>
#include <linux/vmalloc.h>

#include "apv_debugfs.h"

unsigned int *g_debug_level;
unsigned int *g_feature_option;
unsigned int *g_sbwc_disable;
unsigned int *g_perf_boost_mode;
unsigned int *g_perf_measure;
unsigned int *g_perf_option;
apv_regression *g_regression;
apv_perf *g_perf;
apv_trace *g_trace;
static apv_info *g_info;

static int __apv_info_show(struct seq_file *s, void *unused)
{
	if (g_info)
		g_info->apv_info_callback(g_info->apv_info_callback_arg, s);

	return 0;
}

static int __apv_info_open(struct inode *inode, struct file *file)
{
	return single_open(file, __apv_info_show, inode->i_private);
}

static int __apv_debug_info_show(struct seq_file *s, void *unused)
{
	seq_puts(s, ">> APV debug information\n");

	seq_puts(s, "-----SFR dump options (bit setting)\n");
	seq_puts(s, "ex) echo 0xff > /d/apv/sfr_dump (all dump mode)\n");
	seq_puts(s, "1   (1 << 0): dec SEQ_START\n");
	seq_puts(s, "4   (1 << 2): dec NAL_START\n");
	seq_puts(s, "8   (1 << 3): enc SEQ_START\n");
	seq_puts(s, "32  (1 << 5): enc NAL_START\n");
	seq_puts(s, "64  (1 << 6): ERR interrupt\n");
	seq_puts(s, "128 (1 << 7): WARN interrupt\n");

	seq_puts(s, "-----Performance boost options (bit setting)\n");
	seq_puts(s, "ex) echo 3 > /d/apv/perf_boost_mode (DVFS + CPU)\n");
	seq_puts(s, "1   (1 << 0): DVFS (INT/APV/MIF)\n");
	seq_puts(s, "2   (1 << 1): CPU frequency\n");

	seq_puts(s, "-----Feature options (bit setting)\n");
	seq_puts(s, "ex) echo 1 > /d/apv/feature_option (disable meerkat)\n");
	seq_puts(s, "1   (1 << 0): disable meerkat\n");
	seq_puts(s, "2   (1 << 1): stream copy by FW\n");
	seq_puts(s, "4   (1 << 2): stream copy by driver\n");
	seq_puts(s, "8   (1 << 3): stream copy by FW with delay\n");

	return 0;
}

static int __apv_debug_info_open(struct inode *inode, struct file *file)
{
	return single_open(file, __apv_debug_info_show, inode->i_private);
}

static int __apv_perf_result_show(struct seq_file *s, void *unused)
{
	if (*g_perf_measure)
		apv_perf_result(s);

	return 0;
}

static int __apv_perf_result_open(struct inode *inode, struct file *file)
{
	return single_open(file, __apv_perf_result_show, inode->i_private);
}

static int __apv_regression_result_show(struct seq_file *s, void *unused)
{
	apv_regression *regression = g_regression;
	int i;

	if (regression->option) {
		if (regression->val) {
			for (i = 0; i < regression->cnt; i++) {
				seq_printf(s, "%08x ", regression->val[i]);
				if (regression->val[i] == APV_DEADC0DE_VAL)
					seq_printf(s, "\n");
			}
		} else {
			seq_puts(s, "-----There is no regression result\n");
		}
	}

	return 0;
}

static int __apv_regression_result_open(struct inode *inode, struct file *file)
{
	return single_open(file, __apv_regression_result_show, inode->i_private);
}

static const struct file_operations apv_info_fops = {
	.open = __apv_info_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};

static const struct file_operations debug_info_fops = {
	.open = __apv_debug_info_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};

static const struct file_operations perf_result_fops = {
	.open = __apv_perf_result_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};

static const struct file_operations regression_result_fops = {
	.open = __apv_regression_result_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};

int apv_debugfs_probe(apv_debugfs *debugfs, void *private, void __iomem *regs_base,
	struct device *d)
{
	debugfs->device = d;

	debugfs->root = debugfs_create_dir("apv", NULL);
	if (!debugfs->root) {
		return -1;
	}

	debugfs->debug_level = 0;
	debugfs->sfr_dump = 0;
	debugfs->feature_option = 0;
	debugfs->sbwc_disable = 0;
	debugfs->perf_boost_mode = 0;
	debugfs->perf_measure = 0;
	debugfs->perf_option = 0;
	debugfs->memlog_level = APV_DEFAULT_MEMLOG_LEVEL;
	debugfs->logging_option = APV_DEFAULT_LOGGING_OPTION;
	debugfs->regression.option = 0;
	atomic_set(&debugfs->trace.trace_ref, 0);

	debugfs_create_file("apv_info", 0644, debugfs->root, private, &apv_info_fops);
	debugfs_create_file("debug_info", 0644, debugfs->root, private, &debug_info_fops);
	debugfs_create_file("perf_result", 0644, debugfs->root, private, &perf_result_fops);
	debugfs_create_file("regression_result", 0644, debugfs->root, private,
				&regression_result_fops);

	debugfs_create_u32("debug", 0644, debugfs->root, &debugfs->debug_level);
	debugfs_create_u32("sfr_dump", 0644, debugfs->root, &debugfs->sfr_dump);
	debugfs_create_u32("feature_option", 0644, debugfs->root, &debugfs->feature_option);
	debugfs_create_u32("sbwc_disable", 0644, debugfs->root, &debugfs->sbwc_disable);
	debugfs_create_u32("perf_boost_mode", 0644, debugfs->root, &debugfs->perf_boost_mode);
	debugfs_create_u32("perf_measure", 0644, debugfs->root, &debugfs->perf_measure);
	debugfs_create_u32("perf_option", 0644, debugfs->root, &debugfs->perf_option);
	debugfs_create_u32("memlog_level", 0644, debugfs->root, &debugfs->memlog_level);
	debugfs_create_u32("logging_option", 0644, debugfs->root, &debugfs->logging_option);
	debugfs_create_bool("regression_option", 0644, debugfs->root, &debugfs->regression.option);

	g_debug_level = &debugfs->debug_level;
	g_feature_option = &debugfs->feature_option;
	g_sbwc_disable = &debugfs->sbwc_disable;
	g_perf_boost_mode = &debugfs->perf_boost_mode;
	g_perf_measure = &debugfs->perf_measure;
	g_perf_option = &debugfs->perf_option;
	g_regression = &debugfs->regression;
	g_perf = &debugfs->perf;
	g_trace = &debugfs->trace;
	g_info = &debugfs->info;

	apv_perf_probe(debugfs->device, regs_base);

	return 0;
}

void apv_debugfs_remove(apv_debugfs *debugfs)
{
	if (debugfs->root)
		debugfs_remove_recursive(debugfs->root);
}

void apv_debugfs_init(apv_debugfs *debugfs){
	debugfs->regression.cnt = 0;
	debugfs->regression.val = NULL;

	if (debugfs->regression.option) {
		debugfs->regression.val = vmalloc(SZ_1M);
		if (!debugfs->regression.val)
			dev_err(debugfs->device, "[APVREGRESSION] failed to allocate regression result data\n");
		else
			dev_info(debugfs->device, "[APVREGRESSION] allocated regression result data\n");
	}
}

void apv_debugfs_deinit(apv_debugfs *debugfs){
	debugfs->regression.cnt = 0;

	if (debugfs->regression.val) {
		dev_info(debugfs->device, "[APVREGRESSION] free regression result data\n");
		vfree(debugfs->regression.val);
		debugfs->regression.val = NULL;
	}
}

void apv_debugfs_set_apv_info_cb(apv_debugfs *debugfs,
	void (*apv_info_cb)(unsigned long, struct seq_file *), unsigned long apv_info_cb_arg)
{
	debugfs->info.apv_info_callback = apv_info_cb;
	debugfs->info.apv_info_callback_arg = apv_info_cb_arg;
}
