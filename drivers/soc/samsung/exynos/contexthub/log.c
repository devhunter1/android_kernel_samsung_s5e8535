/*
 * Copyright (C) 2025 Samsung Electronics Co., Ltd.
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 */

#include <linux/delay.h>
#include <linux/kthread.h>
#include <linux/iio/iio.h>
#include <linux/platform_device.h>
#include <linux/spinlock.h>
#include <linux/vmalloc.h>
#include <linux/debugfs.h>
#include <linux/uaccess.h>

#include "chub.h"
#include "log.h"

#if IS_ENABLED(CONFIG_EXYNOS_MEMORY_LOGGER)
static struct memlogs *memlog;
#endif

#define LOG_DEBUG 0

#define RT_LOGBUF_SIZE (2 * 1024 * 1024)
struct chub_rt_log {
	char *logbuf;
	size_t write_pos;
	bool wrapped;
	spinlock_t lock;
	wait_queue_head_t wq;
	bool updated;
};
static struct chub_rt_log rt_log;

static struct dentry *dir, *file;
struct rtlog_reader {
	struct chub_rt_log *log;
	size_t pos;
};

static int log_file_open(struct inode *inode, struct file *file);
static int log_file_release(struct inode *inode, struct file *file);
static ssize_t log_file_read(struct file *file, char __user *buf, size_t count,loff_t *ppos);
static unsigned int log_file_poll(struct file *file, poll_table *wait);

static const struct file_operations log_fops = {
	.open = log_file_open,
	.release = log_file_release,
	.read = log_file_read,
	.poll = log_file_poll,
	.llseek = generic_file_llseek,
	.owner = THIS_MODULE,
};

void rt_log_init(void)
{
	rt_log.logbuf = vzalloc(RT_LOGBUF_SIZE);
	if (!rt_log.logbuf) {
		rt_log.logbuf = NULL;
		nanohub_err("rt_logbuf alloc fail\n");
		return;
	}

	spin_lock_init(&rt_log.lock);
	init_waitqueue_head(&rt_log.wq);
	rt_log.write_pos = 0;
	rt_log.wrapped = false;

	dir = debugfs_create_dir("contexthub", NULL);
	if (IS_ERR_OR_NULL(dir))
		nanohub_err("debugfs dir create failed: %ld\n", PTR_ERR(dir));
	file = debugfs_create_file("log", 0660, dir, &rt_log, &log_fops);
	if (IS_ERR_OR_NULL(dir))
		nanohub_err("debugfs file create failed: %ld\n", PTR_ERR(file));

	nanohub_info("rt_logbuf init done\n");
}

ssize_t rt_logbuf_read(char *buf, size_t size, loff_t offset)
{
	unsigned long flags;
	ssize_t copied;
	ssize_t len;

	if (!rt_log.logbuf)
		return 0;

	spin_lock_irqsave(&rt_log.lock, flags);

	if (!rt_log.wrapped) {
		len = min(rt_log.write_pos - offset, size);
		memcpy(buf, rt_log.logbuf + offset, len);
		copied = len;
	} else {
		len = min((size_t)(RT_LOGBUF_SIZE - offset), size);
		ssize_t start_pos = (rt_log.write_pos + offset) % RT_LOGBUF_SIZE;
		if (start_pos + len < RT_LOGBUF_SIZE) {
			memcpy(buf, rt_log.logbuf + start_pos, len);
		} else {
			size_t first_len = RT_LOGBUF_SIZE - start_pos;
			memcpy(buf, rt_log.logbuf + start_pos, first_len);
			memcpy(buf + first_len, rt_log.logbuf, len - first_len);
		}
		copied = len;
	}

	spin_unlock_irqrestore(&rt_log.lock, flags);

	return copied;
}

static void rt_logbuf_write(const char *str)
{
	size_t len = strnlen(str, 512);
	unsigned long flags;

	if (!rt_log.logbuf)
		return;

	if (len == 0 || len >= RT_LOGBUF_SIZE)
		return;

	spin_lock_irqsave(&rt_log.lock, flags);

	if (rt_log.write_pos + len < RT_LOGBUF_SIZE) {
		memcpy(rt_log.logbuf + rt_log.write_pos, str, len);
		rt_log.write_pos += len;
	} else {
		size_t first_part = RT_LOGBUF_SIZE - rt_log.write_pos;
		memcpy(rt_log.logbuf + rt_log.write_pos, str, first_part);
		memcpy(rt_log.logbuf, str + first_part, len - first_part);
		rt_log.write_pos = (rt_log.write_pos + len) % RT_LOGBUF_SIZE;
		rt_log.wrapped = true;
	}

	spin_unlock_irqrestore(&rt_log.lock, flags);

	rt_log.updated = true;
	wake_up_interruptible(&rt_log.wq);
}

void chub_printf(struct device *dev, int level, int fw_idx, const char *fmt, ...)
{
	va_list args;
	char temp[512];
	int len;

	va_start(args, fmt);
	len = vsnprintf(temp, sizeof(temp), fmt, args);
	va_end(args);

	if (len <= 0)
		return;

	switch (level) {
	case 'W':
		if (dev)
			dev_warn(dev, "%s", temp);
		else
			pr_warn("nanohub: %s", temp);
		break;
	case 'E':
		if (dev)
			dev_err(dev, "%s", temp);
		else
			pr_err("nanohub: %s", temp);
		break;
	case 'D':
		/* kernel log case */
		if (fw_idx == 0) {
			if (dev)
				dev_dbg(dev, "%s", temp);
			else
				pr_debug("nanohub: %s", temp);
#if LOG_DEBUG
			break;
#else
			return;
#endif
		/* firmware log case */
		} else {
			if (dev)
				dev_info(dev, "%s", temp);
			else
				pr_info("nanohub: %s", temp);
			break;
		}
	default:
		if (dev)
			dev_info(dev, "%s", temp);
		else
			pr_info("nanohub: %s", temp);
		break;
	}

#if IS_ENABLED(CONFIG_EXYNOS_MEMORY_LOGGER)
	if (memlog && memlog->memlog_printf_chub) {
		if (dev)
			memlog_write_printf(memlog->memlog_printf_chub,
								MEMLOG_LEVEL_ERR, "%s: %s",
								dev_driver_string(dev), temp);
		else
			memlog_write_printf(memlog->memlog_printf_chub,
								MEMLOG_LEVEL_ERR, "%s", temp);
	}
#endif

	rt_logbuf_write(temp);
}


#define LOGOUT_LOOP_CNT	100

static int ipc_logbuf_outprint(struct nanohub_ipc_data *ipc_data)
{
	struct logbuf_content *log;
	struct ipc_logbuf *logbuf = ipc_data->log.logbuf;
	struct platform_device *pdev = ipc_data->device;
	u32 eq;
	u32 len;
	u32 loop = LOGOUT_LOOP_CNT;

retry:
	eq = logbuf->eq;
	if (eq >= LOGBUF_NUM || logbuf->dq >= LOGBUF_NUM) {
		nanohub_err("%s: index  eq:%d, dq:%d\n", __func__, eq, logbuf->dq);
		logbuf->eq = 0;
		logbuf->dq = 0;

		if (logbuf->eq != 0 || logbuf->dq != 0) {
			__raw_writel(0, &logbuf->eq);
			__raw_writel(0, &logbuf->dq);
			nanohub_err("%s: index after: eq:%d, dq:%d\n",
					__func__, __raw_readl(&logbuf->eq),
					__raw_readl(&logbuf->dq));
		}
		return -1;
	}

	if (logbuf->full) {
		logbuf->full = 0;
		logbuf->dq = (eq + 1) % LOGBUF_NUM;
	}

	while (eq != logbuf->dq) {
		log = &logbuf->log[logbuf->dq];
		len = strlen((char *)log);

		if (len > 0 && len <= LOGBUF_DATA_SIZE) {
			char buf[120];

			memset(buf, 0, 120);
			if (log->timestamp) {
				chub_printf(&pdev->dev, log->level, log->size,
						"[%6llu.%06llu]%c %s",
						(log->timestamp) / 1000000,
						(log->timestamp) % 1000000,
						log->level, (char *)log->buf);
			} else {
				chub_printf(&pdev->dev, log->level, log->size,
							"               %c  %s",
							log->level, (char *)log->buf);
			}
		} else if (len > LOGBUF_DATA_SIZE) {
			nanohub_err("%s: size err:%d, eq:%d, dq:%d\n",
					__func__, len, eq,
					logbuf->dq);
		}
		logbuf->dq = (logbuf->dq + 1) % LOGBUF_NUM;
	}
	msleep(20);
	if ((eq != logbuf->eq) && loop) {
		loop--;
		goto retry;
	}

	if (logbuf->flush_req)
		logbuf->flush_req = 0;

	return 0;
}

static int log_kthread(void *arg)
{
	struct nanohub_ipc_data *ipc_data = (struct nanohub_ipc_data *)arg;

	while (!kthread_should_stop()) {
		wait_event_interruptible(ipc_data->log.kthread_wait,
					atomic_read(&ipc_data->log.kthread_run));

		ipc_logbuf_outprint(ipc_data);
		atomic_set(&ipc_data->log.kthread_run, 0);
	}

	return 0;
}

void log_notify_thread(void *data)
{
	struct nanohub_ipc_data *ipc_data = data;

	if (atomic_read(&ipc_data->chub_alive.flag)) {
		atomic_set(&ipc_data->log.kthread_run, 1);
		wake_up_interruptible_sync(&ipc_data->log.kthread_wait);
	}
}

int log_suspend(void *data)
{

	struct nanohub_ipc_data *ipc_data = data;
	int cnt;
	const int max_cnt = 100;

	for (cnt = 0; cnt < max_cnt; ++cnt) {
		if(!atomic_read(&ipc_data->log.kthread_run))
			break;
		usleep_range(1000,1500);
	}

	if (cnt < max_cnt) {
		return 0;
	}

	nanohub_err("nanohub: %s: failed to suspend: log kthread is running\n", __func__);
	return -EBUSY;
}

int contexthub_memlog_init(struct nanohub_ipc_data *ipc_data)
{
	int ret = 0;
#if IS_ENABLED(CONFIG_EXYNOS_MEMORY_LOGGER)
	if (ipc_data->requirement.memlogger_dump) {

		struct platform_device *pdev = ipc_data->device;
		memlog = &ipc_data->log.mlog;

		ret = memlog_register("CHB", &pdev->dev, &memlog->memlog_chub);
		if (ret) {
			return ret;
		}

		memlog->memlog_printf_file_chub = memlog_alloc_file(memlog->memlog_chub,
															"log-fil",
															SZ_512K,
															SZ_1M,
															1000,
															3);
		if (memlog->memlog_printf_file_chub) {
			memlog_obj_set_sysfs_mode(memlog->memlog_printf_file_chub, true);
			memlog->memlog_printf_chub = memlog_alloc_printf(memlog->memlog_chub,
															SZ_512K,
															memlog->memlog_printf_file_chub,
															"log-mem",
															0);
		}

		memlog->memlog_sram_file_chub = memlog_alloc_file(memlog->memlog_chub,
															"srm-fil",
															ipc_data->iomem.sram_size,
															ipc_data->iomem.sram_size,
															1000,
															3);
		if (memlog->memlog_sram_file_chub) {
			memlog->memlog_sram_chub = memlog_alloc_dump(memlog->memlog_chub,
															ipc_data->iomem.sram_size,
															ipc_data->iomem.sram_phys,
															false,
															memlog->memlog_sram_file_chub,
															"srm-dmp");
		}
	}

#endif
	return ret;
}

static int log_file_open(struct inode *inode, struct file *file)
{
	struct chub_rt_log *log = inode->i_private;
	struct rtlog_reader *rd = kzalloc(sizeof(*rd), GFP_KERNEL);
	unsigned long flags;

	if (!rd)
		return -ENOMEM;

	rd->log = log;

	spin_lock_irqsave(&log->lock, flags);
	if (!log->wrapped) {
		rd->pos = 0;
	} else {
		rd->pos = log->write_pos + 1;
	}
	spin_unlock_irqrestore(&log->lock, flags);

	file->private_data = rd;

	return 0;
}

static int log_file_release(struct inode *inode, struct file *file)
{
	kfree(file->private_data);
	return 0;
}

static ssize_t log_file_read(struct file *file, char __user *buf, size_t count,
                             loff_t *ppos)
{
	struct rtlog_reader *rd = file->private_data;
	struct chub_rt_log *log = rd->log;
	unsigned long flags;
	char *tmp;
	size_t len = 0;

	tmp = kmalloc(PAGE_SIZE, GFP_KERNEL);
	if (!tmp)
		return -ENOMEM;

	spin_lock_irqsave(&log->lock, flags);

	while (len == 0) {
		if (rd->pos < log->write_pos) {
			len = min(log->write_pos - rd->pos - 1, count);
		} else {
			len = min(RT_LOGBUF_SIZE - rd->pos, count);
		}

		if (len == 0) {
			spin_unlock_irqrestore(&log->lock, flags);
			if (file->f_flags & O_NONBLOCK) {
				kfree(tmp);
				return -EAGAIN;
			}
			log->updated = false;
			wait_event_interruptible(log->wq, log->updated);
			spin_lock_irqsave(&log->lock, flags);
		}
	}

	len = min(len, (size_t)PAGE_SIZE);
	memcpy(tmp, log->logbuf + rd->pos, len);
	rd->pos = (rd->pos + len) % RT_LOGBUF_SIZE;

	spin_unlock_irqrestore(&log->lock, flags);

	if (copy_to_user(buf, tmp, len)) {
		kfree(tmp);
		return -EFAULT;
	}

	kfree(tmp);
	return len;
}

static unsigned int log_file_poll(struct file *file, poll_table *wait)
{
	struct rtlog_reader *rd = file->private_data;
	struct chub_rt_log *log = rd->log;

	poll_wait(file, &log->wq, wait);
	return POLLIN | POLLRDNORM;
}

int log_init(void *data)
{
	struct nanohub_ipc_data *ipc_data = data;
	void __iomem *sram;
	struct chub_bootargs *map;

	sram = ipc_data->iomem.sram;
	map = (struct chub_bootargs *)(sram + BOOTARGS_OFFSET);
	ipc_data->log.logbuf = (struct ipc_logbuf *)(sram + map->ipc_log_offset);

	nanohub_info("%s log_offset 0x%X\n", __func__, map->ipc_log_offset);

	if (!ipc_data->log.thread)
	{
#if IS_ENABLED(CONFIG_EXYNOS_MEMORY_LOGGER)
		contexthub_memlog_init(data);
#endif
		init_waitqueue_head(&ipc_data->log.kthread_wait);
		ipc_data->log.thread = kthread_run(log_kthread, ipc_data, "chub_log_kthread");
	}

	return 0;
}
