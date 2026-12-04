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

#include <linux/module.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/poll.h>
#include <linux/uaccess.h>
#include <linux/list.h>
#include <linux/wait.h>
#include <linux/spinlock.h>
#include <linux/errno.h>
#include <linux/pm_wakeup.h>
#include <linux/ioctl.h>
#ifdef CONFIG_COMPAT
#include <linux/compat.h>
#endif

#include "ipc.h"
#include "log.h"
#include "soc/samsung/exynos/nanohub.h"

#define MAX_CHRE_DATA_SIZE (5 * 1024)
#define EXYNOS_IOC_MAGIC 'e'
#define EXYNOS_CHRE_IOC_GET_STAT _IOR(EXYNOS_IOC_MAGIC, 1, unsigned int)

struct chre_pkt {
	struct list_head node;
	uint32_t len;
	u8 *data;
};

struct chre_dev {
	struct list_head q;
	wait_queue_head_t wq;
	spinlock_t lock;
	struct wakeup_source *ws;
	atomic_t state_flag;
};

static struct chre_dev g_chre;

static struct contexthub_notifier_block chre_nb;

static void chre_ipc_rx_cb(void *priv, void *data, uint32_t len)
{
	struct chre_pkt *pkt;
	unsigned long flags;

	if (!len) return;

	pkt = kmalloc(sizeof(*pkt), GFP_ATOMIC);
	if (!pkt) return;

	pkt->data = kvmalloc(len, GFP_ATOMIC | __GFP_NOWARN);
	if (!pkt->data) {
		kfree(pkt);
		return;
	}

	memcpy(pkt->data, data, len);
	pkt->len = len;

	spin_lock_irqsave(&g_chre.lock, flags);
	list_add_tail(&pkt->node, &g_chre.q);
	spin_unlock_irqrestore(&g_chre.lock, flags);

	wake_up_interruptible(&g_chre.wq);

	if (g_chre.ws)
		__pm_wakeup_event(g_chre.ws, 250);
}

static int chre_notifier(struct contexthub_notifier_block *nb)
{
	atomic_set(&g_chre.state_flag, 1);
	wake_up_interruptible(&g_chre.wq);
	return 0;
}

static ssize_t chre_read(struct file *file, char __user  *ubuf,
                         size_t len, loff_t *ppos)
{
	struct chre_pkt *pkt = NULL;
	unsigned long flags;

	ssize_t ret;

	if (!len) return 0;

	if (list_empty(&g_chre.q)) {
		if (file->f_flags & O_NONBLOCK) return -EAGAIN;
		if (wait_event_interruptible(g_chre.wq, !list_empty(&g_chre.q)))
			return -ERESTARTSYS;
	}

	spin_lock_irqsave(&g_chre.lock, flags);
	if (!list_empty(&g_chre.q)) {
		pkt = list_first_entry(&g_chre.q, struct chre_pkt, node);
		list_del(&pkt->node);
	}
	spin_unlock_irqrestore(&g_chre.lock, flags);

	if (!pkt) {
		return -EAGAIN;
	}

	if (len < pkt->len) {
		spin_lock_irqsave(&g_chre.lock, flags);
		list_add(&pkt->node, &g_chre.q);
		spin_unlock_irqrestore(&g_chre.lock, flags);
		return -EMSGSIZE;
	}

	if (copy_to_user(ubuf, pkt->data, pkt->len)) {
		ret = -EFAULT;
	} else {
		ret = pkt->len;
	}

	kvfree(pkt->data);
	kfree(pkt);

	if (g_chre.ws) {
		bool empty;
		spin_lock_irqsave(&g_chre.lock, flags);
		empty = list_empty(&g_chre.q);
		spin_unlock_irqrestore(&g_chre.lock, flags);
		if (empty) __pm_relax(g_chre.ws);
	}

	return ret;
}

static __poll_t chre_poll(struct file *file, poll_table *wait)
{
	__poll_t mask = 0;

	poll_wait(file, &g_chre.wq, wait);
	if (!list_empty(&g_chre.q))
		mask |= POLLIN | POLLRDNORM;
	return mask;
}

static ssize_t chre_write(struct file *file, const char __user *ubuf,
                          size_t len, loff_t *ppos)
{
	void *kbuf;
	int ret;

	if (len == 0)
		return 0;

	if (len > MAX_CHRE_DATA_SIZE)
		return -EMSGSIZE;

	kbuf = kvmalloc(len, GFP_KERNEL | __GFP_NOWARN);
	if (!kbuf)
		return -ENOMEM;

	if (copy_from_user(kbuf, ubuf, len)) {
		kvfree(kbuf);
		return -EFAULT;
	}

	ret = ipcTxData(kbuf, len, IPC_EVT_CHRE, true);

	kvfree(kbuf);

	if (ret)
		return -EFAULT;

	return len;
}

static long chre_ioctl(struct file *file, unsigned int cmd,
                       unsigned long arg)
{
	int ret = 0;
	uint32_t state;

	switch (cmd) {
		case EXYNOS_CHRE_IOC_GET_STAT:
			ret = wait_event_interruptible(g_chre.wq,
					atomic_read(&g_chre.state_flag));
			state = (uint32_t)chre_nb.state;
			if (copy_to_user((uint32_t __user *)arg, &state, sizeof(state)))
				ret = -EFAULT;
			atomic_set(&g_chre.state_flag, 0);
			break;

		default:
			ret = -ENOTTY;
			break;
	}

	return ret;
}

#ifdef CONFIG_COMPAT
static long chre_compat_ioctl(struct file *file, unsigned int cmd,
                              unsigned long arg)
{
	return chre_ioctl(file, cmd, (unsigned long)compat_ptr(arg));
}
#endif

static int chre_open(struct inode *inode, struct file *file)
{
	INIT_LIST_HEAD(&g_chre.q);
	spin_lock_init(&g_chre.lock);
	init_waitqueue_head(&g_chre.wq);
	ipcRegisterHandle(IPC_EVT_CHRE, chre_ipc_rx_cb, NULL);

	g_chre.ws = wakeup_source_register(NULL, "chre_ws");
	if (!g_chre.ws)
		nanohub_warn("chre: wakeup_source_register failed\n");

	chre_nb.subsystem = "CHRE";
	chre_nb.notifier_call = chre_notifier;
	contexthub_notifier_register(&chre_nb);

	nanohub_info("chre_open!!!!!\n");
	return 0;
}

static int chre_release(struct inode *inode, struct file *file)
{
	struct chre_pkt *p, *tmp;
	unsigned long flags;

	spin_lock_irqsave(&g_chre.lock, flags);
	list_for_each_entry_safe(p, tmp, &g_chre.q, node) {
		list_del(&p->node);
		kvfree(p->data);
		kfree(p);
	}
	spin_unlock_irqrestore(&g_chre.lock, flags);

	if (g_chre.ws) wakeup_source_unregister(g_chre.ws);

	return 0;
}

static const struct file_operations chre_fileops = {
	.owner = THIS_MODULE,
	.open = chre_open,
	.read = chre_read,
	.poll = chre_poll,
	.write = chre_write,
	.release = chre_release,
	.unlocked_ioctl = chre_ioctl,
#ifdef CONFIG_COMPAT
	.compat_ioctl = chre_compat_ioctl,
#endif
};

static struct miscdevice chre_misc = {
	.minor = MISC_DYNAMIC_MINOR,
	.name = "exynos_chre",
	.fops = &chre_fileops,
	.mode = 0660,
};

int chre_init(void)
{
	int ret;
	ret = misc_register(&chre_misc);
	if (ret)
		pr_err("chre: misc_register failed: %d\n", ret);

	return ret;
}

void chre_exit(void)
{
	misc_deregister(&chre_misc);
}

MODULE_LICENSE("GPL v2");
MODULE_DESCRIPTION("Exynos CHRE Driver");
MODULE_AUTHOR("Sukmin Kang <sukmin.kang@samsung.com>");
