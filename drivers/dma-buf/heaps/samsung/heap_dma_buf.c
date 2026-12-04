// SPDX-License-Identifier: GPL-2.0
/*
 * DMABUF Heap Allocator - dmabuf interface
 *
 * Copyright (C) 2011 Google, Inc.
 * Copyright (C) 2019, 2020 Linaro Ltd.
 * Copyright (C) 2021 Samsung Electronics Co., Ltd.
 *
 * Portions based off of Andrew Davis' SRAM heap:
 * Copyright (C) 2019 Texas Instruments Incorporated - http://www.ti.com/
 *	Andrew F. Davis <afd@ti.com>
 */

#include <linux/debugfs.h>
#include <linux/dma-buf.h>
#include <linux/dma-direct.h>
#include <linux/dma-heap.h>
#include <linux/dma-map-ops.h>
#include <linux/err.h>
#include <linux/highmem.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/ratelimit.h>
#include <linux/samsung/samsung-dma-mapping.h>
#include <linux/scatterlist.h>
#include <linux/slab.h>
#include <linux/vmalloc.h>
#include <uapi/linux/dma-buf.h>

#include "secure_buffer.h"
#include "heap_private.h"

static void show_dmabuf_status(struct device *dev)
{
	static DEFINE_RATELIMIT_STATE(show_dmabuf_ratelimit, HZ * 10, 1);

	if (!__ratelimit(&show_dmabuf_ratelimit))
		return;

	show_dmabuf_trace_info();
	show_dmabuf_dva(dev);
}

int dma_iova_copy(struct samsung_dma_buffer *buffer, struct dma_iovm_map *iovm_map)
{
	struct sg_table *table = &buffer->sg_table;
	struct scatterlist *sg, *new_sg;
	int i;

	if (sg_alloc_table(&iovm_map->table, table->orig_nents, GFP_KERNEL))
		return -ENOMEM;

	new_sg = iovm_map->table.sgl;
	for_each_sgtable_sg(table, sg, i) {
		sg_set_page(new_sg, sg_page(sg), sg->length, sg->offset);
		new_sg = sg_next(new_sg);
	}

	return 0;
}

static struct dma_iovm_map *dma_iova_create(struct dma_buf_attachment *a,
					    enum dma_data_direction direction)
{
	struct samsung_dma_buffer *buffer = a->dmabuf->priv;
	struct dma_iovm_map *iovm_map;
	int ret;

	dma_heap_event_begin();

	iovm_map = kzalloc(sizeof(*iovm_map), GFP_KERNEL);
	if (!iovm_map)
		return NULL;

	if (dma_iova_copy(buffer, iovm_map)) {
		kfree(iovm_map);
		return NULL;
	}

	iovm_map->dev = a->dev;
	iovm_map->attrs = a->dma_map_attrs;
	iovm_map->domain = iommu_get_domain_for_dev(a->dev);

	if (dma_heap_secure_sysmmu_buffer(iovm_map->dev, buffer->flags)) {
		struct buffer_prot_info *info = buffer->priv;

		sg_dma_address(iovm_map->table.sgl) = info->dma_addr;
		sg_dma_len(iovm_map->table.sgl) = info->chunk_count * info->chunk_size;

		iovm_map->table.nents = 1;
	} else {
		ret = dma_map_sgtable(iovm_map->dev, &iovm_map->table, direction,
				      iovm_map->attrs | DMA_ATTR_SKIP_CPU_SYNC);
		if (ret) {
			show_dmabuf_status(iovm_map->dev);
			sg_free_table(&iovm_map->table);
			kfree(iovm_map);

			return NULL;
		}
	}

	dma_heap_event_record(DMA_HEAP_EVENT_IOVA_ALLOC, a->dmabuf, begin);

	return iovm_map;
}

void dma_iova_remove(struct samsung_dma_buffer *buffer, struct dma_iovm_map *iovm_map)
{
	if (!dma_heap_secure_sysmmu_buffer(iovm_map->dev, buffer->flags))
		dma_unmap_sgtable(iovm_map->dev, &iovm_map->table, DMA_TO_DEVICE,
				  DMA_ATTR_SKIP_CPU_SYNC);

	sg_free_table(&iovm_map->table);
	kfree(iovm_map);
}

static void dma_iova_release(struct samsung_dma_buffer *buffer)
{
	struct dma_iovm_map *iovm_map, *tmp;

	dma_heap_event_begin();

	mutex_lock(&buffer->map_lock);

	list_for_each_entry_safe(iovm_map, tmp, &buffer->attachments, list) {
		if (iovm_map->mapcnt)
			WARN(1, "iova_map refcount leak found for %s\n",
			     dev_name(iovm_map->dev));

		list_del(&iovm_map->list);
		dma_iova_remove(buffer, iovm_map);
	}

	mutex_unlock(&buffer->map_lock);

	__dma_heap_event_record(DMA_HEAP_EVENT_IOVA_RELEASE, buffer->heap->name, buffer->len,
				begin, buffer->i_node);
}

#define DMA_MAP_ATTRS_MASK	DMA_ATTR_PRIVILEGED
#define DMA_MAP_ATTRS(attrs)	((attrs) & DMA_MAP_ATTRS_MASK)

/* this function should only be called while buffer->map_lock is held */
static struct dma_iovm_map *dma_find_iovm_map(struct dma_buf_attachment *a)
{
	struct samsung_dma_buffer *buffer = a->dmabuf->priv;
	struct dma_iovm_map *iovm_map;
	unsigned long attrs;

	if (dma_heap_flags_uncached(buffer->flags)) {
		/*
		 * If the device of sharable domain would access non-cachable
		 * memory with sharable mapping, device could access prefetched clean
		 * cache data which is not coherent with memory, so we need to map
		 * non-sharable for non-cached. To support non-sharable mapping,
		 * DMA_ATTR_PRIVILEGED is set because samsung sysmmu driver clear
		 * the sharable bit when DMA_ATTR_PRIVILEGED (i.e. IOMMU_PRIV) is set.
		 */
		a->dma_map_attrs |= (DMA_ATTR_PRIVILEGED | DMA_ATTR_SKIP_CPU_SYNC);
	}
	attrs = DMA_MAP_ATTRS(a->dma_map_attrs);

	list_for_each_entry(iovm_map, &buffer->attachments, list) {
		/*
		 * Condition to re-use iovm_map:
		 *
		 * The same iommu domain.
		 * The same dma mask.
		 * The same attribute, which is related to dma buffer.
		 * The same device coherency if cached buffer
		 */
		if (iovm_map->domain != iommu_get_domain_for_dev(a->dev))
			continue;

		if (dma_get_mask(iovm_map->dev) != dma_get_mask(a->dev))
			continue;

		if (DMA_MAP_ATTRS(iovm_map->attrs) != attrs)
			continue;

		if (!dma_heap_flags_uncached(buffer->flags) &&
		    (dev_is_dma_coherent(iovm_map->dev) != dev_is_dma_coherent(a->dev)))
			continue;

		return iovm_map;
	}
	return NULL;
}

static struct dma_iovm_map *dma_put_iovm_map(struct dma_buf_attachment *a)
{
	struct samsung_dma_buffer *buffer = a->dmabuf->priv;
	struct dma_iovm_map *iovm_map;

	dma_heap_event_begin();

	mutex_lock(&buffer->map_lock);
	iovm_map = dma_find_iovm_map(a);
	if (iovm_map) {
		iovm_map->mapcnt--;

		if (!iovm_map->mapcnt && (a->dma_map_attrs & DMA_ATTR_SKIP_LAZY_UNMAP)) {
			list_del(&iovm_map->list);
			dma_iova_remove(buffer, iovm_map);
			iovm_map = NULL;
		}
	}
	mutex_unlock(&buffer->map_lock);

	dma_heap_event_record(DMA_HEAP_EVENT_IOVA_PUT, a->dmabuf, begin);

	return iovm_map;
}

static struct dma_iovm_map *dma_get_iovm_map(struct dma_buf_attachment *a,
					     enum dma_data_direction direction)
{
	struct samsung_dma_buffer *buffer = a->dmabuf->priv;
	struct dma_iovm_map *iovm_map, *dup_iovm_map;

	dma_heap_event_begin();

	mutex_lock(&buffer->map_lock);
	iovm_map = dma_find_iovm_map(a);
	if (iovm_map) {
		iovm_map->mapcnt++;
		mutex_unlock(&buffer->map_lock);
		return iovm_map;
	}
	mutex_unlock(&buffer->map_lock);

	iovm_map = dma_iova_create(a, direction);
	if (!iovm_map)
		return NULL;

	mutex_lock(&buffer->map_lock);
	dup_iovm_map = dma_find_iovm_map(a);
	if (!dup_iovm_map) {
		list_add(&iovm_map->list, &buffer->attachments);
	} else {
		dma_iova_remove(buffer, iovm_map);
		iovm_map = dup_iovm_map;
	}
	iovm_map->mapcnt++;
	mutex_unlock(&buffer->map_lock);

	dma_heap_event_record(DMA_HEAP_EVENT_IOVA_GET, a->dmabuf, begin);

	return iovm_map;
}

void samsung_dma_sync_sgtable_for_device(struct device *dev, struct dma_buf *dmabuf,
					 struct sg_table *table, enum dma_data_direction direction)
{
	dma_heap_event_begin();
	dma_sync_sgtable_for_device(dev, table, direction);
	dma_heap_event_record(DMA_HEAP_EVENT_DMA_FLUSH, dmabuf, begin);
}

void samsung_dma_sync_sgtable_for_cpu(struct device *dev, struct dma_buf *dmabuf,
				      struct sg_table *table, enum dma_data_direction direction)
{
	dma_heap_event_begin();
	dma_sync_sgtable_for_cpu(dev, table, direction);
	dma_heap_event_record(DMA_HEAP_EVENT_DMA_FLUSH, dmabuf, begin);
}

struct sg_table *samsung_heap_map_dma_buf(struct dma_buf_attachment *a,
					  enum dma_data_direction direction)
{
	struct dma_iovm_map *iovm_map;
	struct samsung_dma_buffer *buffer = a->dmabuf->priv;

	dma_heap_event_begin();

	down_read(&buffer->swap_lock);
	if (block_on_swapped_buffer(buffer)) {
		up_read(&buffer->swap_lock);
		return ERR_PTR(-EPERM);
	}

	iovm_map = dma_get_iovm_map(a, direction);
	if (!iovm_map) {
		up_read(&buffer->swap_lock);
		return ERR_PTR(-ENOMEM);
	}
	dmabuf_trace_map(a);

	dma_heap_event_record(DMA_HEAP_EVENT_MAP, a->dmabuf, begin);

	if (!dma_heap_skip_cache_ops(buffer->flags))
		samsung_dma_sync_sgtable_for_device(iovm_map->dev, a->dmabuf, &iovm_map->table, direction);

	up_read(&buffer->swap_lock);

	return &iovm_map->table;
}

void samsung_heap_unmap_dma_buf(struct dma_buf_attachment *a,
				struct sg_table *table,
				enum dma_data_direction direction)
{
	struct samsung_dma_buffer *buffer = a->dmabuf->priv;
	struct dma_iovm_map *iovm_map;

	dma_heap_event_begin();

	down_read(&buffer->swap_lock);
	if (block_on_swapped_buffer(buffer)) {
		up_read(&buffer->swap_lock);
		return;
	}

	if (!dma_heap_skip_cache_ops(buffer->flags))
		samsung_dma_sync_sgtable_for_cpu(a->dev, a->dmabuf, table, direction);

	iovm_map = dma_put_iovm_map(a);
	dmabuf_trace_unmap(a);

	up_read(&buffer->swap_lock);

	dma_heap_event_record(DMA_HEAP_EVENT_UNMAP, a->dmabuf, begin);
}

int samsung_heap_dma_buf_begin_cpu_access(struct dma_buf *dmabuf,
					  enum dma_data_direction direction)
{
	struct samsung_dma_buffer *buffer = dmabuf->priv;
	struct dma_iovm_map *iovm_map;

	dma_heap_event_begin();

	if (dma_heap_skip_cache_ops(buffer->flags))
		return 0;

	down_read(&buffer->swap_lock);
	if (block_on_swapped_buffer(buffer)) {
		up_read(&buffer->swap_lock);
		return -EPERM;
	}

	mutex_lock(&buffer->map_lock);
	list_for_each_entry(iovm_map, &buffer->attachments, list) {
		if (iovm_map->mapcnt && !dev_is_dma_coherent(iovm_map->dev)) {
			samsung_dma_sync_sgtable_for_cpu(iovm_map->dev, dmabuf,
							 &iovm_map->table, direction);
			break;
		}
	}
	mutex_unlock(&buffer->map_lock);

	up_read(&buffer->swap_lock);

	dma_heap_event_record(DMA_HEAP_EVENT_CPU_BEGIN, dmabuf, begin);

	return 0;
}

int samsung_heap_dma_buf_end_cpu_access(struct dma_buf *dmabuf,
					enum dma_data_direction direction)
{
	struct samsung_dma_buffer *buffer = dmabuf->priv;
	struct dma_iovm_map *iovm_map;

	dma_heap_event_begin();

	if (dma_heap_skip_cache_ops(buffer->flags))
		return 0;

	down_read(&buffer->swap_lock);
	if (block_on_swapped_buffer(buffer)) {
		up_read(&buffer->swap_lock);
		return -EPERM;
	}

	mutex_lock(&buffer->map_lock);
	list_for_each_entry(iovm_map, &buffer->attachments, list) {
		if (iovm_map->mapcnt && !dev_is_dma_coherent(iovm_map->dev)) {
			samsung_dma_sync_sgtable_for_device(iovm_map->dev, dmabuf,
							    &iovm_map->table, direction);
			break;
		}
	}
	mutex_unlock(&buffer->map_lock);

	up_read(&buffer->swap_lock);

	dma_heap_event_record(DMA_HEAP_EVENT_CPU_END, dmabuf, begin);

	return 0;
}

static void dma_sync_sg_partial(struct dma_buf *dmabuf, enum dma_data_direction direction,
				unsigned int offset, unsigned int len, unsigned long flag)
{
	struct samsung_dma_buffer *buffer = dmabuf->priv;
	struct device *dev = dma_heap_get_dev(buffer->heap->dma_heap);
	struct dma_iovm_map *iovm_map;
	struct sg_table *sgt = NULL;
	struct scatterlist *sg;
	int i;
	unsigned int size;

	dma_heap_event_begin();

	if (dma_heap_skip_cache_ops(buffer->flags))
		return;

	down_read(&buffer->swap_lock);
	if (block_on_swapped_buffer(buffer)) {
		up_read(&buffer->swap_lock);
		return;
	}

	mutex_lock(&buffer->map_lock);
	list_for_each_entry(iovm_map, &buffer->attachments, list) {
		if (iovm_map->mapcnt && !dev_is_dma_coherent(iovm_map->dev)) {
			sgt = &iovm_map->table;
			break;
		}
	}
	mutex_unlock(&buffer->map_lock);

	if (!sgt) {
		up_read(&buffer->swap_lock);
		return;
	}

	for_each_sgtable_sg(sgt, sg, i) {
		dma_addr_t dma_addr;

		if (offset >= sg->length) {
			offset -= sg->length;
			continue;
		}

		size = min_t(unsigned int, len, sg->length - offset);
		len -= size;

		dma_addr = phys_to_dma(dev, sg_phys(sg));

		if (flag & DMA_BUF_SYNC_END)
			dma_sync_single_range_for_device(dev, dma_addr, offset, size, direction);
		else
			dma_sync_single_range_for_cpu(dev, dma_addr, offset, size, direction);

		offset = 0;

		if (!len)
			break;
	}

	up_read(&buffer->swap_lock);

	dma_heap_event_record((direction == DMA_BUF_SYNC_START) ?
			      DMA_HEAP_EVENT_CPU_PARTIAL_BEGIN : DMA_HEAP_EVENT_CPU_PARTIAL_END,
			      dmabuf, begin);
}

static int samsung_heap_dma_buf_begin_cpu_access_partial(struct dma_buf *dmabuf,
							 enum dma_data_direction direction,
							 unsigned int offset, unsigned int len)
{
	dma_sync_sg_partial(dmabuf, direction, offset, len, DMA_BUF_SYNC_START);

	return 0;
}

static int samsung_heap_dma_buf_end_cpu_access_partial(struct dma_buf *dmabuf,
						       enum dma_data_direction direction,
						       unsigned int offset, unsigned int len)
{
	dma_sync_sg_partial(dmabuf, direction, offset, len, DMA_BUF_SYNC_END);

	return 0;
}

static void samsung_dma_buf_vma_open(struct vm_area_struct *vma)
{
	struct dma_buf *dmabuf = vma->vm_file->private_data;

	dmabuf_trace_track_buffer(dmabuf);
}

static void samsung_dma_buf_vma_close(struct vm_area_struct *vma)
{
	struct dma_buf *dmabuf = vma->vm_file->private_data;
	struct samsung_dma_buffer *buffer = dmabuf->priv;
	struct tracked_vma *tvma, *tmp;

	mutex_lock(&buffer->vma_lock);
	list_for_each_entry_safe(tvma, tmp, &buffer->vma_list, node) {
		if (tvma->vma == vma) {
			list_del(&tvma->node);
			kfree(tvma);
			break;
		}
	}
	mutex_unlock(&buffer->vma_lock);

	dmabuf_trace_untrack_buffer(dmabuf);
}

static vm_fault_t samsung_dma_buf_vma_fault(struct vm_fault *vmf)
{
	perrfn("[FAULT] vmf->address = 0x%lx\n", vmf->address);
	perrfn("[FAULT] vmf->pgoff   = 0x%lx\n", vmf->pgoff);
	perrfn("[FAULT] vma->vm_start = 0x%lx\n", vmf->vma->vm_start);
	perrfn("[FAULT] vma->vm_end   = 0x%lx\n", vmf->vma->vm_end);
	perrfn("[FAULT] vma->vm_pgoff = 0x%lx\n", vmf->vma->vm_pgoff);

	return VM_FAULT_SIGBUS;
}

const struct vm_operations_struct samsung_vm_ops = {
	.open = samsung_dma_buf_vma_open,
	.close = samsung_dma_buf_vma_close,
	.fault = samsung_dma_buf_vma_fault,
};

int vma_map_buffer(struct samsung_dma_buffer *buffer, struct vm_area_struct *vma)
{
	unsigned long addr = vma->vm_start;
	struct sg_page_iter piter;
	int ret = 0;

	for_each_sgtable_page(&buffer->sg_table, &piter, vma->vm_pgoff) {
		struct page *page = sg_page_iter_page(&piter);

		if (dma_heap_flags_direct_io(buffer->flags))
			ret = vm_insert_page(vma, addr, page);
		else
			ret = remap_pfn_range(vma, addr, page_to_pfn(page),
					      PAGE_SIZE, vma->vm_page_prot);
		if (ret) {
			perrfn("Failed to mmap for swap-in pages %d", ret);
			break;
		}

		addr += PAGE_SIZE;
		if (addr >= vma->vm_end)
			break;
	}

	return ret;
}

int samsung_heap_mmap(struct dma_buf *dmabuf, struct vm_area_struct *vma)
{
	struct samsung_dma_buffer *buffer = dmabuf->priv;
	struct tracked_vma *tvma;

	dma_heap_event_begin();

	if (dma_heap_flags_protected(buffer->flags)) {
		perr("mmap() to protected buffer is not allowed");
		return -EACCES;
	}

	if (dma_heap_flags_uncached(buffer->flags))
		vma->vm_page_prot = pgprot_writecombine(vma->vm_page_prot);

	tvma = kzalloc(sizeof(*tvma), GFP_KERNEL);
	if (!tvma) {
		perr("mmap() can not allocate the track vma");
		return -ENOMEM;
	}
	tvma->vma = vma;

	mutex_lock(&buffer->vma_lock);
	down_read(&buffer->swap_lock);
	if (block_on_swapped_buffer(buffer)) {
		up_read(&buffer->swap_lock);
		mutex_unlock(&buffer->vma_lock);

		kfree(tvma);
		return -EPERM;
	}

	vma_map_buffer(buffer, vma);
	list_add(&tvma->node, &buffer->vma_list);

	up_read(&buffer->swap_lock);
	mutex_unlock(&buffer->vma_lock);

	dmabuf_trace_track_buffer(dmabuf);
	vma->vm_ops = &samsung_vm_ops;

	dma_heap_event_record(DMA_HEAP_EVENT_MMAP, dmabuf, begin);

	return 0;
}

static void *samsung_heap_do_vmap(struct samsung_dma_buffer *buffer)
{
	struct sg_table *table = &buffer->sg_table;
	unsigned int npages = PAGE_ALIGN(buffer->len) / PAGE_SIZE;
	struct page **pages = vmalloc(sizeof(struct page *) * npages);
	struct page **tmp = pages;
	struct sg_page_iter piter;
	pgprot_t pgprot;
	void *vaddr;

	if (!pages)
		return ERR_PTR(-ENOMEM);

	if (dma_heap_flags_protected(buffer->flags)) {
		perr("vmap() to protected buffer is not allowed");
		vfree(pages);
		return ERR_PTR(-EACCES);
	}

	pgprot = dma_heap_flags_uncached(buffer->flags) ?
		pgprot_writecombine(PAGE_KERNEL) : PAGE_KERNEL;

	for_each_sgtable_page(table, &piter, 0) {
		WARN_ON(tmp - pages >= npages);
		*tmp++ = sg_page_iter_page(&piter);
	}

	vaddr = vmap(pages, npages, VM_MAP, pgprot);
	vfree(pages);

	if (!vaddr)
		return ERR_PTR(-ENOMEM);

	return vaddr;
}

int samsung_heap_vmap(struct dma_buf *dmabuf, struct iosys_map *map)
{
	struct samsung_dma_buffer *buffer = dmabuf->priv;
	void *vaddr;
	int ret = 0;

	dma_heap_event_begin();

	down_read(&buffer->swap_lock);
	if (block_on_swapped_buffer(buffer)) {
		up_read(&buffer->swap_lock);
		return -EPERM;
	}

	mutex_lock(&buffer->vmap_lock);
	if (buffer->vmap_cnt) {
		buffer->vmap_cnt++;
		map->vaddr = buffer->vaddr;
		goto out;
	}

	vaddr = samsung_heap_do_vmap(buffer);
	if (IS_ERR(vaddr)) {
		ret = PTR_ERR(vaddr);
		goto out;
	}

	map->vaddr = vaddr;
	buffer->vaddr = vaddr;
	buffer->vmap_cnt++;
out:
	mutex_unlock(&buffer->vmap_lock);

	up_read(&buffer->swap_lock);

	dma_heap_event_record(DMA_HEAP_EVENT_VMAP, dmabuf, begin);

	return ret;
}

void samsung_heap_vunmap(struct dma_buf *dmabuf, struct iosys_map *map)
{
	struct samsung_dma_buffer *buffer = dmabuf->priv;

	down_read(&buffer->swap_lock);
	if (block_on_swapped_buffer(buffer)) {
		up_read(&buffer->swap_lock);
		return;
	}

	mutex_lock(&buffer->vmap_lock);
	if (!--buffer->vmap_cnt) {
		vunmap(buffer->vaddr);
		buffer->vaddr = NULL;
	}
	mutex_unlock(&buffer->vmap_lock);

	up_read(&buffer->swap_lock);
}

static void __samsung_heap_dma_buf_release(struct samsung_dma_buffer *buffer,
					   enum freed_reason reason)
{
	down_read(&buffer->swap_lock);

	dma_iova_release(buffer);

	if (block_on_swapped_buffer(buffer))
		goto out_swapped;

	/*
	 * Flushing dirty LLC cache lines and hit by non-cached CPU writes.
	 */
	if (dma_heap_flags_uncached(buffer->flags) && !dma_heap_flags_protected(buffer->flags))
		heap_cache_flush(buffer);

	buffer->heap->ops->release(buffer, reason);

out_swapped:
	up_read(&buffer->swap_lock);

	samsung_dma_buffer_free(buffer);
}

void samsung_heap_deferred_free(struct deferred_freelist_item *item, enum freed_reason reason)
{
	struct samsung_dma_buffer *buffer;

	buffer = container_of(item, struct samsung_dma_buffer, deferred_free);

	__samsung_heap_dma_buf_release(buffer, reason);
}

void samsung_heap_dma_buf_release(struct dma_buf *dmabuf)
{
	struct samsung_dma_buffer *buffer = dmabuf->priv;
	int npages = PAGE_ALIGN(buffer->len) / PAGE_SIZE;
	unsigned long ino = buffer->i_node;

	dma_heap_event_begin();

	dmabuf_trace_free(dmabuf);
	atomic_long_sub(dmabuf->size, &buffer->heap->total_bytes);

	if (dma_heap_flags_deferred_free(buffer->flags)) {
		dma_heap_event_record(DMA_HEAP_EVENT_DEFERFREE, dmabuf, begin);

		deferred_free(&buffer->deferred_free, samsung_heap_deferred_free, npages);
		return;
	}

	__samsung_heap_dma_buf_release(buffer, 0);
	__dma_heap_event_record(DMA_HEAP_EVENT_FREE, dmabuf->exp_name, dmabuf->size,
				begin, ino);
}

int samsung_heap_dma_buf_get_flags(struct dma_buf *dmabuf, unsigned long *flags)
{
	struct samsung_dma_buffer *buffer = dmabuf->priv;

	*flags = buffer->flags;

	return 0;
}

const struct dma_buf_ops samsung_dma_buf_ops = {
	.map_dma_buf = samsung_heap_map_dma_buf,
	.unmap_dma_buf = samsung_heap_unmap_dma_buf,
	.begin_cpu_access = samsung_heap_dma_buf_begin_cpu_access,
	.end_cpu_access = samsung_heap_dma_buf_end_cpu_access,
	.begin_cpu_access_partial = samsung_heap_dma_buf_begin_cpu_access_partial,
	.end_cpu_access_partial = samsung_heap_dma_buf_end_cpu_access_partial,
	.mmap = samsung_heap_mmap,
	.vmap = samsung_heap_vmap,
	.vunmap = samsung_heap_vunmap,
	.release = samsung_heap_dma_buf_release,
	.get_flags = samsung_heap_dma_buf_get_flags,
};
