/*
 * Copyright (C) 2016 Google, Inc.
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

#include <linux/module.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/slab.h>
#include <linux/iio/iio.h>
#include <linux/firmware.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/uaccess.h>
#include <linux/delay.h>
#include <linux/of_gpio.h>
#include <linux/of_irq.h>
#include <linux/interrupt.h>
#include <linux/poll.h>
#include <linux/list.h>
#include <linux/vmalloc.h>
#include <linux/spinlock.h>
#include <linux/semaphore.h>
#include <linux/sched.h>
#include <linux/sched/rt.h>
#include <linux/sched/prio.h>
#include <linux/sched/signal.h>
#include <linux/time64.h>
#include <linux/kthread.h>
#include <uapi/linux/sched/types.h>

#include "main.h"
#include "chub.h"
#include "comms.h"
#include "mailbox.h"
#include "mailbox_chub.h"
#include "nanohub.h"
#include "log.h"

#define READ_QUEUE_DEPTH		10
#define APP_FROM_HOST_EVENTID	0x000000F8
#define FIRST_SENSOR_EVENTID	0x00000200
#define LAST_SENSOR_EVENTID		0x000002FF
#define APP_TO_HOST_EVENTID		0x00000401
#define OS_LOG_EVENTID			0x3B474F4C
#define WAKEUP_INTERRUPT		1
#define WAKEUP_TIMEOUT_MS		1000
#define SUSPEND_TIMEOUT_MS		100
#define ERR_RESET_COUNT			10
#define ERR_WARNING_COUNT		5

static int nanohub_open(struct inode *, struct file *);
static ssize_t nanohub_read(struct file *, char *, size_t, loff_t *);
static ssize_t nanohub_write(struct file *, const char *, size_t, loff_t *);
static unsigned int nanohub_poll(struct file *, poll_table *);
static int nanohub_release(struct inode *, struct file *);

static int chub_dev_open(struct inode *, struct file *);
static ssize_t chub_dev_write(struct file *, const char *, size_t, loff_t *);

static struct class *sensor_class;
static int major, chub_dev_major;

static const struct iio_info nanohub_iio_info;

static const struct file_operations nanohub_fileops = {
	.owner = THIS_MODULE,
	.open = nanohub_open,
	.read = nanohub_read,
	.write = nanohub_write,
	.poll = nanohub_poll,
	.release = nanohub_release,
};

static const struct file_operations chub_dev_fileops = {
	.owner = THIS_MODULE,
	.open = chub_dev_open,
	.write = chub_dev_write,
};

enum {
	ST_IDLE,
	ST_ERROR,
	ST_RUNNING
};

static inline bool nanohub_has_priority_lock_locked(struct nanohub_data *data)
{
	return	atomic_read(&data->wakeup_lock_cnt) >
		atomic_read(&data->wakeup_cnt);
}

static inline void nanohub_notify_thread(struct nanohub_data *data)
{
	atomic_set(&data->kthread_run, 1);
	/* wake_up implementation works as memory barrier */
	wake_up_interruptible_sync(&data->kthread_wait);
}

static inline void nanohub_io_init(struct nanohub_io *io,
				   struct nanohub_data *data,
				   struct device *dev)
{
	init_waitqueue_head(&io->buf_wait);
	INIT_LIST_HEAD(&io->buf_list);
	io->data = data;
	io->dev = dev;
}

static inline bool nanohub_io_has_buf(struct nanohub_io *io)
{
	return !list_empty(&io->buf_list);
}

static struct nanohub_buf *nanohub_io_get_buf(struct nanohub_io *io,
						  bool wait)
{
	struct nanohub_buf *buf = NULL;
	int ret;

	spin_lock(&io->buf_wait.lock);
	if (wait) {
		ret = wait_event_interruptible_locked(io->buf_wait,
							  nanohub_io_has_buf(io));
		if (ret < 0) {
			spin_unlock(&io->buf_wait.lock);
			return ERR_PTR(ret);
		}
	}

	if (nanohub_io_has_buf(io)) {
		buf = list_first_entry(&io->buf_list, struct nanohub_buf, list);
		list_del(&buf->list);
	}
	spin_unlock(&io->buf_wait.lock);

	return buf;
}

static void nanohub_io_put_buf(struct nanohub_io *io,
				   struct nanohub_buf *buf)
{
	bool was_empty;

	spin_lock(&io->buf_wait.lock);
	was_empty = !nanohub_io_has_buf(io);
	list_add_tail(&buf->list, &io->buf_list);
	spin_unlock(&io->buf_wait.lock);

	if (was_empty) {
		if (&io->data->free_pool == io)
			nanohub_notify_thread(io->data);
		else
			wake_up_interruptible(&io->buf_wait);
	}
}

static inline void mcu_wakeup_gpio_set_value(struct nanohub_data *data, int val)
{
	if (data->wakeup_gpio == val)
		return;

	data->wakeup_gpio = val;

	if (val) {
		pr_debug("mcu_wakeup_gpio_set_value: mailboxSetInterrupt IPC_INT_A2C_WAKE_CLR\n");
		mailboxSetInterrupt(MAILBOX_CHUB, 1 << IPC_INT_A2C_WAKE_CLR);
	} else {
		pr_debug("mcu_wakeup_gpio_set_value: mailboxSetInterrupt IPC_INT_A2C_WAKE\n");
		mailboxSetInterrupt(MAILBOX_CHUB, 1 << IPC_INT_A2C_WAKE);
	}
}

static inline void mcu_wakeup_gpio_get_locked(struct nanohub_data *data,
						  int priority_lock)
{
	atomic_inc(&data->wakeup_lock_cnt);
	if (!priority_lock && atomic_inc_return(&data->wakeup_cnt) == 1 &&
		!nanohub_has_priority_lock_locked(data))
		mcu_wakeup_gpio_set_value(data, 0);
}

static inline bool mcu_wakeup_gpio_put_locked(struct nanohub_data *data,
						  int priority_lock)
{
	bool gpio_done = priority_lock ?
			 atomic_read(&data->wakeup_cnt) == 0 :
			 atomic_dec_and_test(&data->wakeup_cnt);
	bool done = atomic_dec_and_test(&data->wakeup_lock_cnt);

	if (!nanohub_has_priority_lock_locked(data))
		mcu_wakeup_gpio_set_value(data, gpio_done ? 1 : 0);

	return done;
}

static inline bool mcu_wakeup_gpio_is_locked(struct nanohub_data *data)
{
	return atomic_read(&data->wakeup_lock_cnt) != 0;
}

void nanohub_handle_irq1(struct nanohub_data *data)
{
	bool locked;

	spin_lock(&data->wakeup_wait.lock);
	locked = mcu_wakeup_gpio_is_locked(data);
	spin_unlock(&data->wakeup_wait.lock);
	if (!locked)
		nanohub_notify_thread(data);
	else
		wake_up_interruptible_sync(&data->wakeup_wait);
}

static inline void nanohub_handle_irq2(struct nanohub_data *data)
{
	nanohub_notify_thread(data);
}

static inline bool mcu_wakeup_try_lock(struct nanohub_data *data, int key)
{
	/* implementation contains memory barrier */
	return atomic_cmpxchg(&data->wakeup_acquired, 0, key) == 0;
}

static inline void mcu_wakeup_unlock(struct nanohub_data *data, int key)
{
	WARN(atomic_cmpxchg(&data->wakeup_acquired, key, 0) != key,
		 "%s: failed to unlock with key %d; current state: %d",
		 __func__, key, atomic_read(&data->wakeup_acquired));
}

static inline void nanohub_set_state(struct nanohub_data *data, int state)
{
	atomic_set(&data->thread_state, state);
	smp_mb__after_atomic(); /* updated thread state is now visible */
}

static inline int nanohub_get_state(struct nanohub_data *data)
{
	smp_mb__before_atomic(); /* wait for all updates to finish */
	return atomic_read(&data->thread_state);
}

void nanohub_irq1_init(void)
{
	mailboxSetSharedReg(MAILBOX_CHUB, SR_IRQ, 1);
}

static inline int nanohub_irq1_fired(struct nanohub_data *data)
{
	//return !atomic_read(&data->irq1_gpio);
	return !mailboxGetSharedReg(MAILBOX_CHUB, SR_IRQ);
}

int request_wakeup_ex(struct nanohub_data *data, long timeout_ms,
			  int key, int lock_mode)
{
	long timeout;
	bool priority_lock = lock_mode > LOCK_MODE_NORMAL;
	unsigned long flag;

	spin_lock_irqsave(&data->wakeup_wait.lock, flag);
	mcu_wakeup_gpio_get_locked(data, priority_lock);
	timeout = (timeout_ms != MAX_SCHEDULE_TIMEOUT) ?
		   msecs_to_jiffies(timeout_ms) :
		   MAX_SCHEDULE_TIMEOUT;

	timeout = wait_event_interruptible_timeout_locked(
			data->wakeup_wait,
			((priority_lock || nanohub_irq1_fired(data)) &&
			 mcu_wakeup_try_lock(data, key)),
			timeout
		  );

	if (timeout <= 0) {
		mcu_wakeup_gpio_put_locked(data, priority_lock);

		if (timeout == 0)
			timeout = -ETIME;
	} else {
		timeout = 0;
	}
	spin_unlock_irqrestore(&data->wakeup_wait.lock, flag);

	return timeout;
}

void release_wakeup_ex(struct nanohub_data *data, int key, int lock_mode)
{
	bool done;
	bool priority_lock = lock_mode > LOCK_MODE_NORMAL;
	unsigned long flag;

	spin_lock_irqsave(&data->wakeup_wait.lock, flag);
	done = mcu_wakeup_gpio_put_locked(data, priority_lock);
	mcu_wakeup_unlock(data, key);
	spin_unlock_irqrestore(&data->wakeup_wait.lock, flag);

	if (!done)
		wake_up_interruptible_sync(&data->wakeup_wait);
	else if (nanohub_irq1_fired(data) || nanohub_irq2_fired(data))
		nanohub_notify_thread(data);
}

int nanohub_wait_for_interrupt(struct nanohub_data *data)
{
	int ret = -EFAULT;

	/* release the wakeup line, and wait for nanohub to send
	 * us an interrupt indicating the transaction completed.
	 */
	spin_lock(&data->wakeup_wait.lock);
	if (mcu_wakeup_gpio_is_locked(data)) {
		mcu_wakeup_gpio_set_value(data, 1);
		ret = wait_event_interruptible_locked(data->wakeup_wait,
							  nanohub_irq1_fired(data));
		mcu_wakeup_gpio_set_value(data, 0);
	}
	spin_unlock(&data->wakeup_wait.lock);

	return ret;
}

int nanohub_wakeup_eom(struct nanohub_data *data, bool repeat)
{
	int ret = -EFAULT;
	unsigned long flag;

	spin_lock_irqsave(&data->wakeup_wait.lock, flag);
	if (mcu_wakeup_gpio_is_locked(data)) {
		mcu_wakeup_gpio_set_value(data, 1);
		if (repeat)
			mcu_wakeup_gpio_set_value(data, 0);
		ret = 0;
	}
	spin_unlock_irqrestore(&data->wakeup_wait.lock, flag);

	return ret;
}

static void __nanohub_interrupt_cfg(struct nanohub_data *data,
					u8 interrupt, bool mask)
{
	int ret;
	uint8_t mask_ret;
	int cnt = 10;
	struct device *dev = data->io[ID_NANOHUB_SENSOR].dev;
	int cmd = mask ? CMD_COMMS_MASK_INTR : CMD_COMMS_UNMASK_INTR;

	do {
		ret = request_wakeup_timeout(data, WAKEUP_TIMEOUT_MS);
		if (ret) {
			dev_err(dev,
				"%s: interrupt %d %smask failed: ret=%d\n",
				__func__, interrupt, mask ? "" : "un", ret);
			return;
		}

		ret =
			nanohub_comms_tx_rx_retrans(data, cmd,
						&interrupt, sizeof(interrupt),
						&mask_ret, sizeof(mask_ret),
						false, 3, 0);
		release_wakeup(data);
		dev_dbg(dev,
			"%smasking interrupt %d, ret=%d, mask_ret=%d\n",
			mask ? "" : "un",
			interrupt, ret, mask_ret);
	} while ((ret != 1 || mask_ret != 1) && --cnt > 0);
}

static inline void nanohub_mask_interrupt(struct nanohub_data *data,
					  u8 interrupt)
{
	__nanohub_interrupt_cfg(data, interrupt, true);
}

static inline void nanohub_unmask_interrupt(struct nanohub_data *data,
						u8 interrupt)
{
	__nanohub_interrupt_cfg(data, interrupt, false);
}

int nanohub_wakeup_lock(struct nanohub_data *data, int mode)
{
	int ret;

	if (data->irq2)
		disable_irq(data->irq2);
	else
		nanohub_mask_interrupt(data, 2);

	ret = request_wakeup_ex(data,
				mode == LOCK_MODE_SUSPEND_RESUME ?
				SUSPEND_TIMEOUT_MS : WAKEUP_TIMEOUT_MS,
				KEY_WAKEUP_LOCK, mode);
	if (ret < 0) {
		if (data->irq2)
			enable_irq(data->irq2);
		else
			nanohub_unmask_interrupt(data, 2);
		return ret;
	}

	if (mode != LOCK_MODE_SUSPEND_RESUME)
		disable_irq(data->irq1);

	atomic_set(&data->lock_mode, mode);
	mcu_wakeup_gpio_set_value(data, mode != LOCK_MODE_IO_BL);

	return 0;
}

/* returns lock mode used to perform this lock */
int nanohub_wakeup_unlock(struct nanohub_data *data)
{
	int mode = atomic_read(&data->lock_mode);

	atomic_set(&data->lock_mode, LOCK_MODE_NONE);
	if (mode != LOCK_MODE_SUSPEND_RESUME)
		enable_irq(data->irq1);
	if (data->irq2)
		enable_irq(data->irq2);
	release_wakeup_ex(data, KEY_WAKEUP_LOCK, mode);
	if (!data->irq2)
		nanohub_unmask_interrupt(data, 2);
	nanohub_notify_thread(data);

	return mode;
}

static int __nanohub_hw_reset(struct device *dev)
{
	int ret;
	ret = contexthub_hw_reset(dev, RESET_COMMS);

	return ret;
}

/*
static int nanohub_hw_reset(struct nanohub_data *data)
{
	int ret;
	ret = nanohub_wakeup_lock(data, LOCK_MODE_RESET);

	if (!ret) {
		data->err_cnt = 0;
		__nanohub_hw_reset(data);
		nanohub_wakeup_unlock(data);
	}

	return ret;
}
*/

static ssize_t nanohub_try_hw_reset(struct device *dev,
				struct device_attribute *attr,
				const char *buf, size_t count)
{
	struct nanohub_data *data = dev_get_nanohub_data(dev);
	contexthub_hw_reset(data->iio_dev->dev.parent, RESET_USER);

	return count;
}

static ssize_t chub_reset_ctrl_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	struct nanohub_data *data = dev_get_nanohub_data(dev);
	struct nanohub_ipc_data *ipc_data = dev_get_drvdata(data->iio_dev->dev.parent);

	if (atomic_read(&ipc_data->debug.reset_ctrl))
		return sprintf(buf, "1: reset is enabled\n");
	else
		return sprintf(buf, "0: reset is disabled\n");

}

static ssize_t chub_reset_ctrl_store(struct device *dev,
			      struct device_attribute *attr,
			      const char *buf, size_t count)
{
	struct nanohub_data *data = dev_get_nanohub_data(dev);
	struct nanohub_ipc_data *ipc_data = dev_get_drvdata(data->iio_dev->dev.parent);
	int val;
	int err = kstrtoint(&buf[0], 10, &val);

	nanohub_info("%s: reset_ctrl:%d\n", __func__, val);
	if (!err) {
		if (val)
			atomic_set(&ipc_data->debug.reset_ctrl, 1);
		else
			atomic_set(&ipc_data->debug.reset_ctrl, 0);

		return count;
	}

	return 0;
}

static ssize_t chub_sensortype_store(struct device *dev,
				  struct device_attribute *attr,
				  const char *buf, size_t count)
{
	return 0;
}

static ssize_t chub_sensortype_show(struct device *dev,
				 struct device_attribute *attr, char *buf)
{
	struct nanohub_data *data = dev_get_nanohub_data(dev);

	return contexthub_get_sensortype(data->iio_dev->dev.parent, buf);
}

#define EVT_DEBUG_DUMP					 0x00007F02  /* defined on sensorhal */
void nanohub_add_dump_request(struct nanohub_data *data)
{
	struct nanohub_io *io = &data->io[ID_NANOHUB_SENSOR];
	struct nanohub_buf *buf = nanohub_io_get_buf(&data->free_pool, false);
	uint32_t *buffer;

	if (buf) {
		buffer = (uint32_t *)buf->buffer;
		*buffer = EVT_DEBUG_DUMP;
		buf->length = sizeof(EVT_DEBUG_DUMP);
		nanohub_io_put_buf(io, buf);
		wake_lock_timeout(&data->wakelock_read, msecs_to_jiffies(250));
	} else {
		nanohub_err("%s: can't get io buf\n", __func__);
	}
}

static struct device_attribute attributes[] = {
	__ATTR(reset, 0220, NULL, nanohub_try_hw_reset),
	__ATTR(reset_ctrl, 0660, chub_reset_ctrl_show, chub_reset_ctrl_store),
	__ATTR(sensortype, 0775, chub_sensortype_show, chub_sensortype_store),
};

static inline int nanohub_create_sensor(struct nanohub_data *data)
{
	int i, ret;
	struct device *sensor_dev = data->io[ID_NANOHUB_SENSOR].dev;

	for (i = 0, ret = 0; i < ARRAY_SIZE(attributes); i++) {
		ret = device_create_file(sensor_dev, &attributes[i]);
		if (ret) {
			dev_err(sensor_dev,
				"create sysfs attr %d [%s] failed; err=%d\n",
				i, attributes[i].attr.name, ret);
			goto fail_attr;
		}
	}

	ret = sysfs_create_link(&sensor_dev->kobj,
				&data->iio_dev->dev.kobj, "iio");
	if (ret) {
		dev_err(sensor_dev,
			"sysfs_create_link failed; err=%d\n", ret);
		goto fail_attr;
	}
	goto done;

fail_attr:
	for (i--; i >= 0; i--)
		device_remove_file(sensor_dev, &attributes[i]);
done:
	return ret;
}

static int nanohub_create_devices(struct nanohub_data *data)
{
	int i, ret;
	static const char *names[ID_NANOHUB_MAX] = {
			"nanohub", "nanohub_comms"
	};
	struct device *chub_dev;

	for (i = 0; i < ID_NANOHUB_MAX; ++i) {
		struct nanohub_io *io = &data->io[i];

		nanohub_io_init(io, data, device_create(sensor_class, NULL,
							MKDEV(major, i),
							io, names[i]));
		if (IS_ERR(io->dev)) {
			ret = PTR_ERR(io->dev);
			nanohub_err("nanohub_create_devices: device_create failed for %s; err=%d\n",
				   names[i], ret);
			goto fail_dev;
		}
	}

	chub_dev = device_create(sensor_class, NULL, MKDEV(chub_dev_major, 0), NULL, "chub_dev");
	if(chub_dev == NULL)
		nanohub_err("device_create failed for chub_dev!\n");

	ret = nanohub_create_sensor(data);
	if (!ret)
		goto done;

fail_dev:
	for (--i; i >= 0; --i)
		device_destroy(sensor_class, MKDEV(major, i));
	device_destroy(sensor_class, MKDEV(chub_dev_major, 0));
done:
	return ret;
}

static int nanohub_match_devt(struct device *dev, const void *data)
{
	const dev_t *devt = data;

	return dev->devt == *devt;
}

static int nanohub_open(struct inode *inode, struct file *file)
{
	dev_t devt = inode->i_rdev;
	struct device *dev;
	struct nanohub_io *io;
	struct nanohub_data *data;

	dev = class_find_device(sensor_class, NULL, &devt, nanohub_match_devt);
	if (dev) {
		file->private_data = dev_get_drvdata(dev);
		nonseekable_open(inode, file);

		nanohub_info("nanohub_open!!!!!\n");

		io = file->private_data;
		data = io->data;
		return contexthub_poweron(data->iio_dev->dev.parent);
	}

	return -ENODEV;
}

static ssize_t nanohub_read(struct file *file, char *buffer, size_t length,
				loff_t *offset)
{
	struct nanohub_io *io = file->private_data;
	struct nanohub_data *data = io->data;
	struct nanohub_buf *buf;
	int ret;

	if (!nanohub_io_has_buf(io) && (file->f_flags & O_NONBLOCK))
		return -EAGAIN;

	buf = nanohub_io_get_buf(io, true);
	if (IS_ERR_OR_NULL(buf))
		return PTR_ERR(buf);

	ret = copy_to_user(buffer, buf->buffer, buf->length);
	if (ret != 0)
		ret = -EFAULT;
	else
		ret = buf->length;

	nanohub_io_put_buf(&data->free_pool, buf);

	return ret;
}

static ssize_t nanohub_write(struct file *file, const char *buffer,
				 size_t length, loff_t *offset)
{
	struct nanohub_io *io = file->private_data;
	struct nanohub_data *data = io->data;
	int ret;

	ret = request_wakeup_timeout(data, WAKEUP_TIMEOUT_MS);
	if (ret)
		return ret;

	ret = nanohub_comms_write(data, buffer, length);

	release_wakeup(data);

	return ret;
}

static unsigned int nanohub_poll(struct file *file, poll_table *wait)
{
	struct nanohub_io *io = file->private_data;
	unsigned int mask = POLLOUT | POLLWRNORM;

	poll_wait(file, &io->buf_wait, wait);

	if (nanohub_io_has_buf(io))
		mask |= POLLIN | POLLRDNORM;

	return mask;
}

static int nanohub_release(struct inode *inode, struct file *file)
{
	file->private_data = NULL;

	return 0;
}

static void nanohub_destroy_devices(struct nanohub_data *data)
{
	int i;
	struct device *sensor_dev = data->io[ID_NANOHUB_SENSOR].dev;

	sysfs_remove_link(&sensor_dev->kobj, "iio");
	for (i = 0; i < ARRAY_SIZE(attributes); i++)
		device_remove_file(sensor_dev, &attributes[i]);
	for (i = 0; i < ID_NANOHUB_MAX; ++i)
		device_destroy(sensor_class, MKDEV(major, i));
	device_destroy(sensor_class, MKDEV(chub_dev_major, 0));
}

static int chub_dev_open(struct inode *inode, struct file *file)
{
	nanohub_info("chub_dev_open!!!!!\n");
	return 0;
}


static ssize_t chub_dev_write(struct file *file, const char *buffer,
								size_t length, loff_t *offset)
{
	int8_t num_os;
	int ret;

	ret = copy_from_user(&num_os, buffer, sizeof(num_os));

	if (num_os > 0 && num_os < SENSOR_VARIATION) {
		contexthub_set_os_num((uint8_t)num_os);
		nanohub_info("%s saved os number: %d\n", __func__, num_os);
	} else {
		nanohub_err("%s num_os is invalid %d\n", __func__, num_os);
	}

	return 0;
}

static bool nanohub_os_log(char *buffer, int len)
{
	if (le32_to_cpu((((uint32_t *)buffer)[0]) & 0x7FFFFFFF) ==
		OS_LOG_EVENTID) {
		char *mtype, *mdata = &buffer[5];

		buffer[len] = 0x00;

		switch (buffer[4]) {
		case 'E':
			mtype = KERN_ERR;
			break;
		case 'W':
			mtype = KERN_WARNING;
			break;
		case 'I':
			mtype = KERN_INFO;
			break;
		case 'D':
			mtype = KERN_DEBUG;
			break;
		default:
			mtype = KERN_DEFAULT;
			mdata--;
			break;
		}
		printk("%snanohub: %s", mtype, mdata);
		return true;
	} else {
		return false;
	}
}

static void nanohub_process_buffer(struct nanohub_data *data,
				   struct nanohub_buf **buf,
				   int ret)
{
	uint32_t event_id;
	uint8_t interrupt;
	bool wakeup = false;
	struct nanohub_io *io = &data->io[ID_NANOHUB_SENSOR];

	data->err_cnt = 0;
	if (ret < 4 || nanohub_os_log((*buf)->buffer, ret)) {
		release_wakeup(data);
		return;
	}

	(*buf)->length = ret;

	event_id = le32_to_cpu((((uint32_t *)(*buf)->buffer)[0]) & 0x7FFFFFFF);
	if (ret >= sizeof(uint32_t) + sizeof(uint64_t) + sizeof(uint32_t) &&
		event_id > FIRST_SENSOR_EVENTID &&
		event_id <= LAST_SENSOR_EVENTID) {
		interrupt = (*buf)->buffer[sizeof(uint32_t) +
					   sizeof(uint64_t) + 3];
		if (interrupt == WAKEUP_INTERRUPT)
			wakeup = true;
	}
	if (event_id == APP_TO_HOST_EVENTID) {
		wakeup = true;
		io = &data->io[ID_NANOHUB_COMMS];
	}

	nanohub_io_put_buf(io, *buf);

	*buf = NULL;
	/* (for wakeup interrupts): hold a wake lock for 250ms so the sensor hal
	 * has time to grab its own wake lock */
	if (wakeup)
		wake_lock_timeout(&data->wakelock_read, msecs_to_jiffies(250));
	release_wakeup(data);
}

static int nanohub_kthread(void *arg)
{
	struct nanohub_data *data = (struct nanohub_data *)arg;
	struct nanohub_buf *buf = NULL;
	int ret;
	uint32_t clear_interrupts[8] = { 0x00000006 };
	struct device *sensor_dev = data->io[ID_NANOHUB_SENSOR].dev;
	static const struct sched_param param = {
		.sched_priority = (MAX_RT_PRIO/2)-1,
	};

	data->err_cnt = 0;
	sched_setscheduler(current, SCHED_FIFO, &param);
	nanohub_set_state(data, ST_IDLE);
	pr_debug("nanohub: %s: %d: ST_IDLE\n", __func__, __LINE__);

	while (!kthread_should_stop()) {
		switch (nanohub_get_state(data)) {
		case ST_IDLE:
			wait_event_interruptible(data->kthread_wait,
						 atomic_read(&data->kthread_run)
						 );
			nanohub_set_state(data, ST_RUNNING);
			pr_debug("nanohub: %s: %d: ST_RUNNING\n", __func__, __LINE__);
			break;
		case ST_ERROR:
			if (data->err_cnt > ERR_RESET_COUNT) {
				dev_info(sensor_dev, "hard reset due to consistent error\n");
				if (__nanohub_hw_reset(data->iio_dev->dev.parent)) {
					dev_info(sensor_dev,
						"%s: failed to reset nanohub: ret=%d\n",
						__func__, ret);
				}
			}
			msleep_interruptible(WAKEUP_TIMEOUT_MS);
			nanohub_set_state(data, ST_RUNNING);
			pr_debug("nanohub: %s: %d: ST_RUNNING\n", __func__, __LINE__);
			break;
		case ST_RUNNING:
			break;
		}
		atomic_set(&data->kthread_run, 0);
		if (!buf)
			buf = nanohub_io_get_buf(&data->free_pool,
						 false);
		if (buf) {
			ret = request_wakeup_timeout(data, WAKEUP_TIMEOUT_MS);
			if (ret) {
				dev_info(sensor_dev,
					 "%s: request_wakeup_timeout: ret=%d\n",
					 __func__, ret);
				data->err_cnt++;
				nanohub_set_state(data, ST_ERROR);
				continue;
			}

			ret = nanohub_comms_rx_retrans_boottime(
				data, CMD_COMMS_READ, buf->buffer,
				sizeof(buf->buffer), 3, 0);

			if (ret > 0) {
				nanohub_process_buffer(data, &buf, ret);
				if (!nanohub_irq1_fired(data) &&
					!nanohub_irq2_fired(data)) {
					nanohub_set_state(data, ST_IDLE);
					continue;
				}
			} else if (ret == 0) {
				/* queue empty, go to sleep */
				data->err_cnt = 0;
				data->interrupts[0] &= ~0x00000006;
				release_wakeup(data);
				nanohub_set_state(data, ST_IDLE);
				pr_debug("nanohub: %s: %d: ST_IDLE\n", __func__, __LINE__);
				continue;
			} else {
				release_wakeup(data);
				if (++data->err_cnt >= ERR_WARNING_COUNT) {
					dev_err(sensor_dev,
						"%s: err_cnt=%d\n",
						__func__,
						data->err_cnt);
					nanohub_set_state(data, ST_ERROR);
					pr_debug("nanohub: %s: %d: ST_ERROR\n", __func__, __LINE__);
					continue;
				}
			}
		} else {
			if (!nanohub_irq1_fired(data) &&
				!nanohub_irq2_fired(data)) {
				nanohub_set_state(data, ST_IDLE);
				continue;
			}
			/* pending interrupt, but no room to read data -
			 * clear interrupts */
			if (request_wakeup(data))
				continue;
			nanohub_comms_tx_rx_retrans(data,
							CMD_COMMS_CLR_GET_INTR,
							(uint8_t *)
							clear_interrupts,
							sizeof(clear_interrupts),
							(uint8_t *) data->
							interrupts,
							sizeof(data->interrupts),
							false, 3, 0);
			release_wakeup(data);
			nanohub_set_state(data, ST_IDLE);
			pr_debug("nanohub: %s: %d: ST_IDLE\n", __func__, __LINE__);
		}
	}

	return 0;
}

struct iio_dev *nanohub_probe(struct device *dev, struct iio_dev *iio_dev)
{
	int ret, i;
	struct nanohub_plat_data *pdata;
	struct nanohub_data *data;
	struct nanohub_buf *buf;
	bool own_iio_dev = !iio_dev;

	pdata = devm_kzalloc(dev, sizeof(*pdata), GFP_KERNEL);
	if (!pdata)
		return ERR_PTR(-ENOMEM);

	if (own_iio_dev) {
		iio_dev = iio_device_alloc(dev, sizeof(struct nanohub_data));
		if (!iio_dev)
			return ERR_PTR(-ENOMEM);
	}

	iio_dev->name = "nanohub";
	iio_dev->dev.parent = dev;
	iio_dev->info = &nanohub_iio_info;
	iio_dev->channels = NULL;
	iio_dev->num_channels = 0;

	data = iio_priv(iio_dev);
	data->iio_dev = iio_dev;
	data->pdata = pdata;
	atomic_set(&data->irq1_gpio, 1);
	data->irq2_gpio = 1;
	data->wakeup_gpio = 1;	/* gpio default high */

	init_waitqueue_head(&data->kthread_wait);

	nanohub_io_init(&data->free_pool, data, dev);

	buf = vmalloc(sizeof(*buf) * READ_QUEUE_DEPTH);
	data->vbuf = buf;
	if (!buf) {
		ret = -ENOMEM;
		goto fail_vma;
	}

	for (i = 0; i < READ_QUEUE_DEPTH; i++)
		nanohub_io_put_buf(&data->free_pool, &buf[i]);
	atomic_set(&data->kthread_run, 0);
	wake_lock_init(&data->wakelock_read, dev,
					"nanohub_wakelock_read");

	atomic_set(&data->lock_mode, LOCK_MODE_NONE);
	atomic_set(&data->wakeup_cnt, 0);
	atomic_set(&data->wakeup_lock_cnt, 0);
	atomic_set(&data->wakeup_acquired, 0);
	init_waitqueue_head(&data->wakeup_wait);

	ret = iio_device_register(iio_dev);
	if (ret) {
		nanohub_err("iio_device_register failed\n");
		goto fail_irq;
	}

	ret = nanohub_create_devices(data);
	if (ret)
		goto fail_dev;

	data->thread = kthread_run(nanohub_kthread, data, "nanohub");

	udelay(30);

	return iio_dev;

fail_dev:
	iio_device_unregister(iio_dev);
fail_irq:
	wake_lock_destroy(&data->wakelock_read);
	vfree(buf);
fail_vma:
	if (own_iio_dev)
		iio_device_free(iio_dev);

	return ERR_PTR(ret);
}

int nanohub_reset(struct nanohub_data *data)
{
	enable_irq(data->irq1);
	if (data->irq2)
		enable_irq(data->irq2);
	else
		nanohub_unmask_interrupt(data, 2);

	return 0;
}

int nanohub_remove(struct iio_dev *iio_dev)
{
	struct nanohub_data *data = iio_priv(iio_dev);

	nanohub_notify_thread(data);
	kthread_stop(data->thread);

	nanohub_destroy_devices(data);
	iio_device_unregister(iio_dev);
	wake_lock_destroy(&data->wakelock_read);
	vfree(data->vbuf);
	iio_device_free(iio_dev);

	return 0;
}

int nanohub_suspend(struct iio_dev *iio_dev)
{
	struct nanohub_data *data = iio_priv(iio_dev);
	int ret;

	ret = nanohub_wakeup_lock(data, LOCK_MODE_SUSPEND_RESUME);
	if (!ret) {
		int cnt;
		const int max_cnt = 10;

		for (cnt = 0; cnt < max_cnt; ++cnt) {
			if (!nanohub_irq1_fired(data))
				break;
			usleep_range(10, 15);
		}
		if (cnt < max_cnt) {
			dev_dbg(&iio_dev->dev, "%s: cnt=%d\n", __func__, cnt);
			enable_irq_wake(data->irq1);
			return 0;
		}
		ret = -EBUSY;
		dev_info(&iio_dev->dev,
			 "%s: failed to suspend: IRQ1=%d, state=%d\n",
			 __func__, nanohub_irq1_fired(data),
			 nanohub_get_state(data));
		nanohub_wakeup_unlock(data);
	} else {
		dev_info(&iio_dev->dev, "%s: could not take wakeup lock\n",
			 __func__);
	}

	return ret;
}

int nanohub_resume(struct iio_dev *iio_dev)
{
	struct nanohub_data *data = iio_priv(iio_dev);

	disable_irq_wake(data->irq1);
	nanohub_wakeup_unlock(data);

	return 0;
}

int nanohub_init(void)
{
	int ret = 0;

	sensor_class = class_create("nanohub");
	if (IS_ERR(sensor_class)) {
		ret = PTR_ERR(sensor_class);
		nanohub_err("nanohub_init: class_create failed; err=%d\n", ret);
	}
	if (!ret) {
		major = __register_chrdev(0, 0, ID_NANOHUB_MAX, "nanohub",
					  &nanohub_fileops);
		chub_dev_major = __register_chrdev(0, 0, 1, "chub_dev",
					  &chub_dev_fileops);
	}
	if (major < 0) {
		ret = major;
		major = 0;
		nanohub_err("nanohub_init: can't register; err=%d\n", ret);
	}
	if (chub_dev_major < 0) {
		ret = chub_dev_major;
		chub_dev_major = 0;
		nanohub_err("nanohub_init: can't register chub_dev_major; err=%d\n", ret);
	}

	nanohub_info("loaded; ret=%d\n", ret);
	return ret;
}

void nanohub_cleanup(void)
{
	__unregister_chrdev(major, 0, ID_NANOHUB_MAX, "nanohub");
	__unregister_chrdev(chub_dev_major, 0, 1, "chub_dev");
	class_destroy(sensor_class);
	major = 0;
	sensor_class = 0;
}

MODULE_AUTHOR("Ben Fennema");
MODULE_LICENSE("GPL");
