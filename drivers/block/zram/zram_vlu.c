#include <linux/device.h>
#include <linux/blkdev.h>
#include <linux/fs.h>
#include <linux/file.h>
#include <linux/sec_mm.h>
#include <linux/string.h>
#include <vlu.h>

#include "zram_drv.h"

extern const struct vlu_operations vlu_ops;

bool zram_vlu_is_configured(struct zram *zram)
{
	return zram->vlu_ctl != NULL;
}

#ifdef CONFIG_ZRAM_VLU_DISCARD
#include <linux/notifier.h>
#include <linux/freezer.h>
#include <linux/kthread.h>

#define DISCARD_SIZE ((NR_ZWBS) * (PAGE_SIZE >> 9))
#define DISCARD_INTERVAL (60 * HZ)

static int zram_discard_block(struct zram *zram, unsigned long chunk_idx)
{
	unsigned long blk_idx = chunk_to_blk_idx(chunk_idx);
	unsigned long flags;
	sector_t sector;

	/* stop on untouched block */
	if (!test_bit(blk_idx / NR_FALLOC_PAGES, zram->falloc_bitmap))
		return -EINVAL;

	spin_lock_irqsave(&zram->refcount_lock, flags);
	if (test_bit(chunk_idx, zram->chunk_bitmap) ||
			!test_bit(chunk_idx, zram->discard_bitmap)) {
		spin_unlock_irqrestore(&zram->refcount_lock, flags);
		return 0;
	}

	/* mark chunk inuse to block allocation temporary */
	set_bit(chunk_idx, zram->chunk_bitmap);
	spin_unlock_irqrestore(&zram->refcount_lock, flags);

	/* issue discard */
	sector = blk_idx * (PAGE_SIZE >> 9);
	if (blkdev_issue_discard(zram->bdev, sector, DISCARD_SIZE,
				GFP_KERNEL) < 0)
		atomic64_inc(&zram->nr_failed_discard);
	atomic64_dec(&zram->nr_to_discard);

	/* clear discard bit for chunk */
	spin_lock_irqsave(&zram->refcount_lock, flags);
	clear_bit(chunk_idx, zram->discard_bitmap);
	clear_bit(chunk_idx, zram->chunk_bitmap);
	spin_unlock_irqrestore(&zram->refcount_lock, flags);

	return 1;
}

static int zram_discard_blocks(void *data)
{
	struct zram *zram = data;
	unsigned long chunk_idx = 0;
	unsigned long max_idx = blk_to_chunk_idx(zram->nr_pages);
	long nr_discarded = 0;
	int ret;

	set_freezable();

	while (!kthread_should_stop()) {
		wait_event_freezable(zram->discard_wait,
				zram->should_run_discard ||
				kthread_should_stop());

		for (chunk_idx = 0; chunk_idx < max_idx; chunk_idx++) {
			if (kthread_should_stop() || am_app_launch)
				break;

			if (atomic64_read(&zram->nr_io_request))
				break;

			ret = zram_discard_block(zram, chunk_idx);
			if (ret < 0)
				break;

			nr_discarded += ret;
			if (!atomic64_read(&zram->nr_to_discard))
				break;
		}

		zram->should_run_discard = false;
		zram->nr_discarded += nr_discarded;
		pr_info("%s discarded %lu chunks\n", __func__, nr_discarded);
	}
	return 0;
}

static void try_wakeup_discard_kthread(struct zram *zram)
{
	static unsigned long time_stamp;

	if (am_app_launch || atomic64_read(&zram->nr_io_request))
		return;

	if (atomic64_read(&zram->nr_to_discard) <= DISCARD_THRESHOLD)
		return;

	if (!spin_trylock(&zram->discard_lock))
		return;

	if (time_is_after_jiffies(time_stamp))
		goto out;

	if (!waitqueue_active(&zram->discard_wait))
		goto out;

	time_stamp = jiffies + DISCARD_INTERVAL;
	zram->should_run_discard = true;
	wake_up(&zram->discard_wait);
out:
	spin_unlock(&zram->discard_lock);
}

static int zram_app_launch_notifier(struct notifier_block *nb,
		unsigned long app_launch, void *data)
{
	struct zram *zram = container_of(nb, struct zram, nb);

	if (!app_launch && zram)
		try_wakeup_discard_kthread(zram);

	return 0;
}

/* zram.refcount_lock must be held */
void zram_vlu_free_chunk_locked(struct zram *zram, unsigned long chunk_idx)
{
	if (!zram_vlu_is_configured(zram))
		return;

	if (!zram->discard_bitmap ||
			test_and_set_bit(chunk_idx, zram->discard_bitmap))
		return;

	atomic64_inc(&zram->nr_to_discard);
	try_wakeup_discard_kthread(zram);
}
#endif

int zram_vlu_is_expandable(struct zram *zram, unsigned long long limit)
{
	int ret;

	ret = vlu_ops.is_expandable(zram->vlu_ctl, limit);
	if (ret)
		pr_info_ratelimited("%s: limit=%llu ret=%d\n",
				__func__, limit, ret);

	return ret == 0;
}

int zram_vlu_expand(struct zram *zram, unsigned long blk_idx)
{
	struct block_device *bdev = zram->bdev;
	int ret = 0;
	unsigned long chunk_idx = blk_idx / NR_FALLOC_PAGES;

	if (!bdev)
		return -ENODEV;

	mutex_lock(&zram->falloc_lock);
	/* check 4MB block bitmap. if unset, fallocate 4MB block at once */
	if (!test_bit(chunk_idx, zram->falloc_bitmap)) {
		ret = vlu_ops.expand_region_length(zram->vlu_ctl,
				1, 1);
		if (ret == 0)
			set_bit(chunk_idx, zram->falloc_bitmap);
		else
			pr_err("%s: blk_idx=%lu chunk_idx=%lu ret=%d\n",
					__func__, blk_idx, chunk_idx, ret);
	}
	mutex_unlock(&zram->falloc_lock);

	return ret;
}

int enable_zram_vlu_locked(struct zram *zram, char *bdev_path)
{
	int ret;
	unsigned int region_boundary;

	ret = vlu_ops.set_device(zram->vlu_ctl, bdev_path);
	if (ret < 0) {
		pr_err("%s: failed to set_device %s: %d\n", __func__,
				bdev_path, ret);
		return ret;
	}

	ret = vlu_ops.get_region_boundary(zram->vlu_ctl,
			&region_boundary);
	if (ret < 0) {
		pr_err("%s: failed to get_region_boundary: %d\n", __func__,
				ret);
		return ret;
	}

	if (region_boundary) {
		region_boundary = 0;
		ret = vlu_ops.set_region_boundary(zram->vlu_ctl,
				region_boundary);
		if (ret < 0) {
			pr_err("%s: failed to set_region_boundary 0: %d\n",
					__func__, ret);
			return ret;
		}
	}

	ret = vlu_ops.enable_device(zram->vlu_ctl);
	if (ret < 0) {
		pr_err("%s: failed to enable_device: %d\n", __func__, ret);
		return ret;
	}

	return ret;
}

static void clear_vlu_ctl(struct zram *zram)
{
	if (zram->vlu_ctl) {
		fput(zram->vlu_ctl);
		zram->vlu_ctl = NULL;
	}
}

static ssize_t vlu_init_store(struct device *dev, struct device_attribute *attr,
		const char *buf, size_t len)
{
	int ret;
	int fd;
	struct zram *zram = dev_to_zram(dev);
	char *sptr;
	char *ptr;
	char *token;

	ptr = sptr = kstrdup(buf, GFP_KERNEL);
	if (!sptr)
		return -ENOMEM;

	token = strsep(&ptr, ":");
	if (!token || !ptr) {
		ret = -EINVAL;
		goto out_free;
	}

	ret = kstrtoint(token, 10, &fd);
	if (ret)
		goto out_free;

	down_write(&zram->init_lock);
	if (zram_vlu_is_configured(zram)) {
		ret = -EBUSY;
		goto out_unlock;
	}

	zram->vlu_ctl = fget(fd);
	if (!zram->vlu_ctl)
		ret = -EBADF;

	ret = enable_zram_vlu_locked(zram, ptr);
	if (ret)
		clear_vlu_ctl(zram);
out_unlock:
	up_write(&zram->init_lock);
out_free:
	kfree(sptr);
	return ret ?: len;
}

static ssize_t vlu_init_show(struct device *dev, struct device_attribute *attr,
		char *buf)
{
	struct zram *zram = dev_to_disk(dev)->private_data;
	int ret;

	down_read(&zram->init_lock);
	ret = scnprintf(buf, PAGE_SIZE, "%d\n",
			(int)zram_vlu_is_configured(zram));
	up_read(&zram->init_lock);

	return ret;
}

DEVICE_ATTR_RW(vlu_init);

static void disable_zram_vlu(struct zram *zram)
{
	int ret;

	ret = vlu_ops.disable_device(zram->vlu_ctl);
	if (ret < 0)
		pr_err("zram: failed to disable vlu: %d\n", ret);
}

static void disable_and_clear_zram_vlu(struct zram *zram)
{
	disable_zram_vlu(zram);
	clear_vlu_ctl(zram);
}

static ssize_t vlu_reset_store(struct device *dev,
		struct device_attribute *attr, const char *buf, size_t len)
{
	struct zram *zram = dev_to_disk(dev)->private_data;
	bool on;

	if (kstrtobool(buf, &on))
		return -EINVAL;

	if (!on)
		return len;

	down_write(&zram->init_lock);

	if (zram_vlu_is_configured(zram))
		disable_and_clear_zram_vlu(zram);

	up_write(&zram->init_lock);

	return len;
}

DEVICE_ATTR_WO(vlu_reset);

void zram_vlu_init(struct zram *zram, size_t size)
{
	if (!zram_vlu_is_configured(zram))
		return;

#ifdef CONFIG_ZRAM_VLU_DISCARD
	zram->discard_bitmap = kvzalloc(size, GFP_KERNEL);
	if (!zram->discard_bitmap)
		return;

	atomic64_set(&zram->nr_to_discard, 0);
	atomic64_set(&zram->nr_failed_discard, 0);
	atomic64_set(&zram->nr_io_request, 0);

	init_waitqueue_head(&zram->discard_wait);
	zram->discard_kthread = kthread_run(zram_discard_blocks, zram,
			"%s_discard", zram->disk->disk_name);
	if (IS_ERR(zram->discard_kthread)) {
		kvfree(zram->discard_bitmap);
		zram->discard_bitmap = NULL;
		return;
	}

	zram->nb.notifier_call = zram_app_launch_notifier;
	atomic_notifier_chain_register(&am_app_launch_notifier, &zram->nb);
#endif
}

void zram_vlu_deinit(struct zram *zram)
{
	if (!zram_vlu_is_configured(zram))
		return;

#ifdef CONFIG_ZRAM_VLU_DISCARD
	atomic_notifier_chain_unregister(&am_app_launch_notifier, &zram->nb);

	if (!IS_ERR_OR_NULL(zram->discard_kthread)) {
		kthread_stop(zram->discard_kthread);
		zram->discard_kthread = NULL;
	}

	if (zram->discard_bitmap) {
		kvfree(zram->discard_bitmap);
		zram->discard_bitmap = NULL;
	}
#endif

	disable_and_clear_zram_vlu(zram);
}

#ifdef CONFIG_ZRAM_VLU_DISCARD
static ssize_t discard_stat_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	struct zram *zram = dev_to_zram(dev);
	ssize_t ret;

	down_read(&zram->init_lock);
	ret = scnprintf(buf, PAGE_SIZE, "%8llu %8llu %8llu\n",
			zram->nr_discarded,
			(u64) atomic64_read(&zram->nr_to_discard),
			(u64) atomic64_read(&zram->nr_io_request));
	up_read(&zram->init_lock);

	return ret;
}

DEVICE_ATTR_RO(discard_stat);
#endif
