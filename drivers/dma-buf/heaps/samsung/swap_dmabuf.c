// SPDX-License-Identifier: GPL-2.0
/*
 * Dmabuf Swap out/in implementation
 *
 * Copyright (C) 2025 Samsung Electronics Co., Ltd.
 * Author: <hyesoo.yu@samsung.com> for Samsung
 */

#include <linux/debugfs.h>
#include <linux/dma-buf.h>
#include <linux/dma-heap.h>
#include <linux/err.h>
#include <linux/highmem.h>
#include <linux/ktime.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/scatterlist.h>
#include <linux/seq_file.h>
#include <linux/slab.h>
#include <linux/samsung-dma-heap.h>
#include <linux/rwlock.h>
#include <linux/shmem_fs.h>

#include <trace/hooks/mm.h>

#include "heap_private.h"
#include "deferred-free-helper.h"

static atomic_long_t dmabuf_swap_pages = ATOMIC_INIT(0);
unsigned long dmabuf_get_nr_swap_pages(void)
{
	return atomic_long_read(&dmabuf_swap_pages);
}

static void vma_unmap_swap_out(struct samsung_dma_buffer *buffer)
{
	struct tracked_vma *tvma;

	mutex_lock(&buffer->vma_lock);
	list_for_each_entry(tvma, &buffer->vma_list, node) {
		struct vm_area_struct *vma = tvma->vma;

		mmap_write_lock(vma->vm_mm);
		down_read(&buffer->swap_lock);

		zap_vma_ptes(vma, vma->vm_start, vma->vm_end - vma->vm_start);

		up_read(&buffer->swap_lock);
		mmap_write_unlock(vma->vm_mm);
	}
	mutex_unlock(&buffer->vma_lock);
}

static int vma_remap_swap_in(struct samsung_dma_buffer *buffer)
{
	struct tracked_vma *tvma;
	int ret = 0;

	mutex_lock(&buffer->vma_lock);
	list_for_each_entry(tvma, &buffer->vma_list, node) {
		struct vm_area_struct *vma = tvma->vma;

		mmap_write_lock(vma->vm_mm);
		down_read(&buffer->swap_lock);

		if (block_on_swapped_buffer(buffer)) {
			up_read(&buffer->swap_lock);
			mmap_write_unlock(vma->vm_mm);
			ret = -EBUSY;
			break;
		}

		vma_map_buffer(buffer, vma);

		up_read(&buffer->swap_lock);
		mmap_write_unlock(vma->vm_mm);
	}
	mutex_unlock(&buffer->vma_lock);

	return ret;
}

static int dma_iova_swap_out(struct dma_buf *dmabuf)
{
	struct samsung_dma_buffer *buffer = dmabuf->priv;
	struct dma_iovm_map *iovm_map, *tmp;
	int ret = 0;

	dma_heap_event_begin();

	mutex_lock(&buffer->map_lock);

	list_for_each_entry(iovm_map, &buffer->attachments, list) {
		if (iovm_map->mapcnt && !iovm_map->domain) {
			perrfn("Do not allow swap-out for mapped buffer without IOMMU domain %s",
			       dev_name(iovm_map->dev));
			mutex_unlock(&buffer->map_lock);
			return -EPERM;
		}
	}
	list_for_each_entry_safe(iovm_map, tmp, &buffer->attachments, list) {
		/*
		 * We don't save or restore the IOVM domain under conditions,
		 * as there is no benefit. In this case, we simply destroy it.
		 * A new IOVM map will be created later if the user requests
		 * a new mapping.
		 */
		if (!iovm_map->mapcnt && !iovm_map->domain) {
			list_del(&iovm_map->list);
			dma_iova_remove(buffer, iovm_map);
			continue;
		}
		iovm_map->daddr = sg_dma_address(iovm_map->table.sgl);
		iommu_unmap(iovm_map->domain, iovm_map->daddr, buffer->len);
	}

	mutex_unlock(&buffer->map_lock);

	dma_heap_event_record(DMA_HEAP_EVENT_IOVA_SWAPOUT, dmabuf, begin);

	return ret;
}

static int dma_iova_swap_in(struct dma_buf *dmabuf)
{
	struct samsung_dma_buffer *buffer = dmabuf->priv;
	struct sg_table *table = &buffer->sg_table;
	struct dma_iovm_map *iovm_map;
	int ret;

	dma_heap_event_begin();

	mutex_lock(&buffer->map_lock);

	list_for_each_entry(iovm_map, &buffer->attachments, list) {
		sg_free_table(&iovm_map->table);

		if (dma_iova_copy(buffer, iovm_map)) {
			ret = -ENOMEM;
			break;
		}

		ret = iommu_map_sg(iovm_map->domain, iovm_map->daddr,
				   iovm_map->table.sgl, table->orig_nents,
				   iovm_map->attrs | DMA_ATTR_SKIP_CPU_SYNC, GFP_KERNEL);

		if (ret < 0)
			goto err_map;

		sg_dma_address(iovm_map->table.sgl) = iovm_map->daddr;
		sg_dma_len(iovm_map->table.sgl) = buffer->len;
		iovm_map->daddr = 0;
	}

	mutex_unlock(&buffer->map_lock);

	dma_heap_event_record(DMA_HEAP_EVENT_IOVA_SWAPIN, dmabuf, begin);

	return 0;

err_map:
	list_for_each_entry(iovm_map, &buffer->attachments, list) {
		if (iovm_map->daddr)
			break;

		iovm_map->daddr = sg_dma_address(iovm_map->table.sgl);
		iommu_unmap(iovm_map->domain, iovm_map->daddr, buffer->len);
	}

	mutex_unlock(&buffer->map_lock);

	perrfn("swap-in failed due to iovmm map error %d", ret);

	return ret;
}

int trigger_swap_out(struct dma_buf *dmabuf)
{
	struct samsung_dma_buffer *buffer = dmabuf->priv;
	struct address_space *swap_space;
	gfp_t gfp_flags = GFP_KERNEL;
	struct sg_page_iter piter;
	struct file *swap_storage;
	struct page *from_page;
	struct page *to_page;
	char name[32];
	int i = 0, ret = 0;

	dma_heap_event_begin();

	if (dma_heap_flags_protected(buffer->flags)) {
		perrfn("Swapout is denied for protected buffer");
		return -EACCES;
	}

	snprintf(name, sizeof(name), "swap-%lu", buffer->i_node);
	swap_storage = shmem_file_setup(name, buffer->len, 0);
	if (IS_ERR(swap_storage)) {
		perrfn("Failed allocating swap storage");
		return PTR_ERR(swap_storage);
	}

	swap_space = swap_storage->f_mapping;
	gfp_flags &= mapping_gfp_mask(swap_space);

	/*
	 * Clears swap-related data: buffer->sg_table, vma, and map.
	 * After a swap operation, this data must not be used.
	 * The swapped flags must be examined for proper handling.
	 */
	down_write(&buffer->swap_lock);
	if (buffer->swapped) {
		perrfn("Duplicated swap out request for current buffer");
		ret = -EINVAL;
		goto err_swapout;
	}

	mutex_lock(&buffer->vmap_lock);
	if (buffer->vmap_cnt) {
		perrfn("Kernel mapping (vmap) exists; swap out denied");
		ret = -EPERM;
		goto err_swapout;
	}
	mutex_unlock(&buffer->vmap_lock);

	for_each_sgtable_page(&buffer->sg_table, &piter, 0) {
		from_page = sg_page_iter_page(&piter);
		to_page = shmem_read_mapping_page_gfp(swap_space, i++, gfp_flags);
		if (IS_ERR(to_page)) {
			ret = PTR_ERR(to_page);
			perrfn("Failed to read shmem %d (buffer limit %lu) ret %d",
			       i, buffer->len >> PAGE_SHIFT, ret);
			goto err_swapout;
		}
		copy_highpage(to_page, from_page);
		set_page_dirty(to_page);
		mark_page_accessed(to_page);
		put_page(to_page);
	}

	if (dma_iova_swap_out(dmabuf))
		goto err_swapout;

	/*
	 * Flushing dirty LLC cache lines and hit by non-cached CPU writes.
	 */
	if (dma_heap_flags_uncached(buffer->flags) && !dma_heap_flags_protected(buffer->flags))
		heap_cache_flush(buffer);

	buffer->heap->ops->release(buffer, FREE_UNDER_PRESSURE);
	buffer->swapped = true;
	buffer->swap_storage = swap_storage;

	up_write(&buffer->swap_lock);

	vma_unmap_swap_out(buffer);

	ret = reclaim_shmem_address_space(swap_space);
	if (ret < 0)
		perrfn("Failed to reclaim bounce shm: %ld bytes (err %d)", buffer->len, ret);

	atomic_long_add(buffer->len >> PAGE_SHIFT, &dmabuf_swap_pages);
	dma_heap_event_record(DMA_HEAP_EVENT_SWAPOUT, dmabuf, begin);

	return 0;

err_swapout:
	up_write(&buffer->swap_lock);
	fput(swap_storage);

	return ret;
}
EXPORT_SYMBOL_GPL(trigger_swap_out);

int trigger_swap_in(struct dma_buf *dmabuf)
{
	struct samsung_dma_buffer *buffer = dmabuf->priv;
	struct address_space *swap_space;
	struct sg_page_iter piter;
	struct file *swap_storage;
	struct page *from_page;
	struct page *to_page;
	gfp_t gfp_mask;
	int i = 0, ret = 0;

	dma_heap_event_begin();

	down_write(&buffer->swap_lock);
	if (!buffer->swapped) {
		ret = -EINVAL;
		perrfn("Current buffer was not previously swapped.");
		goto err;
	}

	swap_storage = buffer->swap_storage;
	swap_space = swap_storage->f_mapping;
	gfp_mask = mapping_gfp_mask(swap_space);

	ret = buffer->heap->ops->allocate(buffer);
	if (ret)
		goto err;

	for_each_sgtable_page(&buffer->sg_table, &piter, 0) {
		to_page = sg_page_iter_page(&piter);
		from_page = shmem_read_mapping_page_gfp(swap_space, i++, gfp_mask);
		if (IS_ERR(from_page)) {
			ret = PTR_ERR(from_page);
			perrfn("Failed to read shmem %d (buffer limit %lu) ret %d",
			       i, buffer->len >> PAGE_SHIFT, ret);
			goto err_swapin;
		}
		copy_highpage(to_page, from_page);
		put_page(from_page);
	}

	ret = dma_iova_swap_in(dmabuf);
	if (ret) {
		perrfn("Failed to re-map for daddr %d", ret);
		goto err_swapin;
	}

	fput(swap_storage);
	buffer->swap_storage = NULL;
	buffer->swapped = false;
	up_write(&buffer->swap_lock);

	ret = vma_remap_swap_in(buffer);
	if (ret)
		perrfn("Failed to re-map for vma %d", ret);

	atomic_long_sub(buffer->len >> PAGE_SHIFT, &dmabuf_swap_pages);
	dma_heap_event_record(DMA_HEAP_EVENT_SWAPIN, dmabuf, begin);

	return ret;

err_swapin:
	buffer->heap->ops->release(buffer, FREE_UNDER_PRESSURE);
err:
	up_write(&buffer->swap_lock);

	return ret;
}
EXPORT_SYMBOL_GPL(trigger_swap_in);

static struct kobject *swap_kobj;
struct dmabuf_sysfs_entry {
	struct kobj_attribute attr;
	struct dma_buf *dmabuf;
};

int dmabuf_swap_init(void)
{
	swap_kobj = kobject_create_and_add("dmabuf_swap_control", kernel_kobj);
	if (!swap_kobj)
		return -ENOMEM;

	return 0;
}

static ssize_t swap_control_show(struct kobject *kobj, struct kobj_attribute *attr,
				 char *buf)
{
	struct dmabuf_sysfs_entry *entry = container_of(attr, struct dmabuf_sysfs_entry, attr);
	struct dma_buf *dmabuf = entry->dmabuf;
	struct samsung_dma_buffer *buffer = dmabuf->priv;
	ssize_t ret;

	down_read(&buffer->swap_lock);
	ret = scnprintf(buf, PAGE_SIZE, "state: %s\n", buffer->swapped ? "true" : "false");
	up_read(&buffer->swap_lock);

	return ret;
}

static ssize_t swap_control_store(struct kobject *kobj, struct kobj_attribute *attr,
				  const char *buf, size_t count)
{
	struct dmabuf_sysfs_entry *entry = container_of(attr, struct dmabuf_sysfs_entry, attr);
	struct dma_buf *dmabuf = entry->dmabuf;
	int ret = 0;

	if (sysfs_streq(buf, "1"))
		ret = trigger_swap_out(dmabuf);
	else if (sysfs_streq(buf, "2"))
		ret = trigger_swap_in(dmabuf);
	else
		perr("Unknown input value %s", buf);

	if (ret)
		perr("Failed to swap control for %s (%d)", attr->attr.name, ret);

	return count;
}

struct kobj_attribute *create_swap_sysfs_file(struct dma_buf *dmabuf)
{
	struct dmabuf_sysfs_entry *entry;
	struct kobj_attribute *attr;
	int ret;

	entry = kzalloc(sizeof(*entry), GFP_KERNEL);
	if (!entry)
		return NULL;

	attr = &entry->attr;
	sysfs_attr_init(&attr->attr);

	attr->attr.name = kasprintf(GFP_KERNEL, "%lu", file_inode(dmabuf->file)->i_ino);
	attr->attr.mode = 0660;
	attr->show = swap_control_show;
	attr->store = swap_control_store;

	entry->dmabuf = dmabuf;

	ret = sysfs_create_file(swap_kobj, &attr->attr);
	if (ret) {
		kfree(attr->attr.name);
		kfree(entry);
		return NULL;
	}

	return attr;
}

void destroy_swap_sysfs_file(struct kobj_attribute *attr)
{
	if (!attr)
		return;

	sysfs_remove_file(swap_kobj, &attr->attr);
	kfree(attr->attr.name);
	kfree(attr);
}
