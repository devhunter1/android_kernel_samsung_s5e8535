#include <linux/errno.h>
#include <linux/types.h>
#include <linux/kernel.h>
#include <linux/list_sort.h>
#include <linux/iommu.h>
#include <linux/dma-buf.h>
#include <linux/dma-resv.h>
#include <linux/dma-heap.h>
#include <linux/scatterlist.h>
#include <linux/vmalloc.h>
#include <linux/samsung/samsung-dma-mapping.h>
#include <soc/samsung/exynos/exynos-soc.h>
#include "npu-memory-manual.h"
#include "include/npu-memory.h"
#include "include/npu-config.h"
#include "npu-log.h"
#include "npu-system.h"
#include "dsp-dhcp.h"

static bool g_iova_36bit;
static struct npu_memory_manual_info g_npu_memory_manual_info;

inline void default_set_iova_36bit(void)
{
    if (IS_ENABLED(CONFIG_SOC_S5E9965) && exynos_soc_info.main_rev == 0)
        g_iova_36bit = false;
    else
        g_iova_36bit = true;
}

inline void set_iova_36bit(bool iova_36bit)
{
	g_iova_36bit = iova_36bit;
}

inline bool get_iova_36bit(void)
{
	return g_iova_36bit;
}

static void npu_memory_manual_info_set(void)
{
	struct npu_memory_manual_info* manual_info = &g_npu_memory_manual_info;
	manual_info->iova_36bit = get_iova_36bit();
	manual_info->region_map.heap = MAP_HEAP;
	manual_info->region_map.dva = MAP_DVA;
	manual_info->region_map.imb = MAP_IMB;
	manual_info->region_map.debug_heap = MAP_DEBUG_HEAP;

	if (manual_info->iova_36bit) {
		manual_info->region_map.dva_expanded = MAP_DVA_EXPANDED;
		manual_info->num_regions = NUM_REGIONS_EXPANDED;

		manual_info->region_info[MAP_HEAP][0] = HEAP_EXPANDED_START;
		manual_info->region_info[MAP_HEAP][1] = HEAP_EXPANDED_END;
		manual_info->region_info[MAP_DVA][0] = DVA_NORMAL_START;
		manual_info->region_info[MAP_DVA][1] = DVA_NORMAL_END;
		manual_info->region_info[MAP_DEBUG_HEAP][0] = DEBUG_HEAP_EXPANDED_START;
		manual_info->region_info[MAP_DEBUG_HEAP][1] = DEBUG_HEAP_EXPANDED_END;
		manual_info->region_info[MAP_IMB][0] = IMB_EXPANDED_START;
		manual_info->region_info[MAP_IMB][1] = IMB_EXPANDED_END;
		manual_info->region_info[MAP_DVA_EXPANDED][0] = DVA_EXPANDED_START;
		manual_info->region_info[MAP_DVA_EXPANDED][1] = DVA_EXPANDED_END;

		manual_info->region_search[MAP_HEAP] = first_fit_search;
		manual_info->region_search[MAP_DVA] = first_fit_search;
		manual_info->region_search[MAP_DEBUG_HEAP] = first_fit_search;
		manual_info->region_search[MAP_IMB] = first_fit_search;
		manual_info->region_search[MAP_DVA_EXPANDED] = first_fit_search;
	} else {
		manual_info->region_map.dva_expanded = MAP_DVA;
		manual_info->num_regions = NUM_REGIONS;

		manual_info->region_info[MAP_HEAP][0] = HEAP_START;
		manual_info->region_info[MAP_HEAP][1] = HEAP_END;
		manual_info->region_info[MAP_IMB][0] = IMB_START;
		manual_info->region_info[MAP_IMB][1] = IMB_END;
		manual_info->region_info[MAP_DVA][0] = DVA_START;
		manual_info->region_info[MAP_DVA][1] = DVA_END;
		manual_info->region_info[MAP_DEBUG_HEAP][0] = DEBUG_HEAP_START;
		manual_info->region_info[MAP_DEBUG_HEAP][1] = DEBUG_HEAP_END;

		manual_info->region_search[MAP_HEAP] = first_fit_search;
		manual_info->region_search[MAP_IMB] = first_fit_search;
		manual_info->region_search[MAP_DVA] = first_fit_search;
		manual_info->region_search[MAP_DEBUG_HEAP] = first_fit_search;
	}
}

inline struct npu_memory_manual_info *npu_memory_manual_info_get(void)
{
	return &g_npu_memory_manual_info;
}

void npu_memory_manual_info_noti(struct npu_memory_manual_info* manual_info,
	struct npu_system* system)
{
	dsp_dhcp_update_imb(system,
		manual_info->region_info[MAP_IMB][0],
		manual_info->region_info[MAP_IMB][1]
		 - manual_info->region_info[MAP_IMB][0]);
}

inline struct npu_memory_region* npu_memory_region_get_heap(struct npu_memory_manual* manual)
{
	struct npu_memory_manual_info* manual_info = npu_memory_manual_info_get();
    return &manual->region[manual_info->region_map.heap];
}
inline struct npu_memory_region* npu_memory_region_get_dva(struct npu_memory_manual* manual)
{
	struct npu_memory_manual_info* manual_info = npu_memory_manual_info_get();
    return &manual->region[manual_info->region_map.dva];
}
inline struct npu_memory_region* npu_memory_region_get_imb(struct npu_memory_manual* manual)
{
	struct npu_memory_manual_info* manual_info = npu_memory_manual_info_get();
    return &manual->region[manual_info->region_map.imb];
}
inline struct npu_memory_region* npu_memory_region_get_debug_heap(struct npu_memory_manual* manual)
{
	struct npu_memory_manual_info* manual_info = npu_memory_manual_info_get();
    return &manual->region[manual_info->region_map.debug_heap];
}
inline struct npu_memory_region* npu_memory_region_get_dva_expanded(struct npu_memory_manual* manual)
{
	struct npu_memory_manual_info* manual_info = npu_memory_manual_info_get();
    return &manual->region[manual_info->region_map.dva_expanded];
}

int npu_memory_manual_init(struct npu_memory_manual* manual,
	struct npu_memory_manual_info* manual_info,	struct device* dev)
{
	if (!manual_info) {
		probe_err("no npu_memory_manual_info\n");
		return -EINVAL;
	}

	manual->dev = dev;

	manual->num_regions = manual_info->num_regions;
	for (int i = 0; i < manual_info->num_regions; i++) {
		npu_memory_region_init(&manual->region[i],
			dev,
			manual,
			manual_info->region_info[i][0],
			manual_info->region_info[i][1],
			manual_info->region_search[i]
		);

		probe_info("region[%d] (0x%llx 0x%llx)\n", i,
			manual->region[i].iova_start, manual->region[i].iova_end);
	}

	return 0;
}

int npu_memory_manual_switch(struct npu_system* system, struct device* dev)
{
	struct npu_memory_manual* manual, *prev_manual = system->manual;
	struct npu_memory_manual_info* manual_info = npu_memory_manual_info_get();

	struct npu_memory_region* prev_heap = npu_memory_region_get_heap(prev_manual);
	struct npu_memory_region* prev_dva = npu_memory_region_get_dva(prev_manual);

	manual = kzalloc(sizeof(*manual), GFP_KERNEL);
	if (!manual) {
		npu_err("failed in npu_memory_manual allocation\n");
		return -ENOMEM;
	}

	npu_memory_manual_info_set();

	npu_memory_manual_init(manual, manual_info, dev);

	npu_memory_region_replace(prev_heap,
		npu_memory_region_get_heap(manual));

	npu_memory_region_replace(prev_dva,
		npu_memory_region_get_dva(manual));

	npu_memory_manual_deinit(prev_manual);
	system->manual = manual;

	system->imb_alloc_data.chunk_imb = get_chunk_imb_io_area(system);

	return 0;
}

int npu_memory_manual_probe(struct npu_system* system, struct device* dev)
{
	struct npu_memory_manual* manual;
	struct npu_memory_manual_info* manual_info = npu_memory_manual_info_get();

	manual = kzalloc(sizeof(*manual), GFP_KERNEL);
	if (!manual) {
		probe_err("failed in npu_memory_manual allocation\n");
		return -ENOMEM;
	}

	default_set_iova_36bit();
	npu_memory_manual_info_set();

	npu_memory_manual_init(manual, manual_info, dev);
	system->manual = manual;

	return 0;
}

void npu_memory_manual_deinit(struct npu_memory_manual* manual)
{
	int num_regions = manual->num_regions;
	for (int i = 0; i < num_regions; i++)
		npu_memory_region_deinit(&manual->region[i]);
	kfree(manual);
}

void npu_memory_manual_release(struct npu_system* system)
{
	npu_memory_manual_deinit(system->manual);
	system->manual = NULL;
}

void npu_memory_manual_dump(struct npu_memory_manual* manual)
{
	int num_regions = manual->num_regions;
	for (int i = 0; i < num_regions; i++)
		npu_memory_region_dump(&manual->region[i]);
}

void npu_memory_manual_health(struct npu_memory_manual* manual)
{
	int num_regions = manual->num_regions;
	for (int i = 0; i < num_regions; i++){
		npu_memory_region_health(&manual->region[i]);
	}
}

u64 first_fit_search(struct npu_memory_region* region,
	size_t size)
{
	u64 curr_start = ALIGNED(region->iova_start, false);
	struct npu_memory_buffer *buffer;

	if (list_empty(&region->region_list)) {
		if (curr_start + size <= region->iova_end)
			return curr_start;
		return ERR_ADDR;
	}

	list_for_each_entry(buffer, &region->region_list, list) {
		if (curr_start < buffer->dma.daddr) {
			if (curr_start + size <= buffer->dma.daddr)
				return curr_start;

			curr_start = ALIGNED(buffer->dma.daddr + buffer_size(buffer),
				buffer->dma.aligned_1MB);
		}

		if (curr_start < buffer->dma.daddr + buffer_size(buffer))
			curr_start = ALIGNED(buffer->dma.daddr + buffer_size(buffer),
				buffer->dma.aligned_1MB);

		if (curr_start >= region->iova_end)
			return ERR_ADDR;
	}

	if (curr_start + size <= region->iova_end)
		return curr_start;

    return ERR_ADDR;
}

u64 best_fit_search(struct npu_memory_region* region, size_t size)
{
	u64 best_start = 0;
	u64 best_gap = ~0UL;
	u64 curr_start = ALIGNED(region->iova_start, false);
	struct npu_memory_buffer *buffer;

	if (list_empty(&region->region_list)) {
		if (curr_start + size <= region->iova_end)
			return curr_start;
		return ERR_ADDR;
	}

	list_for_each_entry(buffer, &region->region_list, list) {
		if (curr_start < buffer->dma.daddr) {
			u64 gap_size = buffer->dma.daddr - curr_start;

			if (gap_size >= size && gap_size < best_gap) {
				best_gap = gap_size;
				best_start = curr_start;
			}
		}

		if (curr_start < buffer->dma.daddr + buffer_size(buffer))
			curr_start = ALIGNED(buffer->dma.daddr + buffer_size(buffer),
				buffer->dma.aligned_1MB);

		if (curr_start >= region->iova_end)
			break;
	}

	if (curr_start < region->iova_end) {
		u64 gap_size = buffer->dma.daddr - curr_start;

		if (gap_size >= size && gap_size < best_gap) {
			best_gap = gap_size;
			best_start = curr_start;
		}
	}

	return best_start;
}

u64 backward_first_fit_search(struct npu_memory_region* region, size_t size)
{
    u64 curr_start = ALIGNED(region->iova_end, false);
    struct npu_memory_buffer *buffer;

    if (list_empty(&region->region_list)) {
        if (curr_start - size >= region->iova_start)
            return curr_start - size;
        return ERR_ADDR;
    }

    list_for_each_entry_reverse(buffer, &region->region_list, list) {
        u64 buffer_end = ALIGNED(buffer->dma.daddr + buffer_size(buffer),
				buffer->dma.aligned_1MB);

        if (curr_start > buffer_end) {
            if (curr_start - size >= buffer_end)
                return curr_start - size;

            curr_start = buffer_end;
        }

        if (curr_start > buffer->dma.daddr) {
            curr_start = buffer->dma.daddr;
        }

        if (curr_start <= region->iova_start)
            return ERR_ADDR;
    }

    if (curr_start - size >= region->iova_start)
        return curr_start - size;

    return ERR_ADDR;
}

static int cmp(void *priv, const struct list_head *a, const struct list_head *b)
{
	struct npu_memory_buffer* a_buf = container_of(a, struct npu_memory_buffer, list);
	struct npu_memory_buffer* b_buf = container_of(b, struct npu_memory_buffer, list);
	long long diff = a_buf->dma.daddr - b_buf->dma.daddr;
	if (diff < 0)
		return -1;
	else if (diff > 0)
		return 1;
	else
		return 0;
}

u64 npu_memory_region_search_and_insert(struct npu_memory_region* region,
	struct npu_memory_buffer *buffer, size_t size, u32 uid)
{
	u64 daddr;
	unsigned long flags;

	spin_lock_irqsave(&region->region_lock, flags);
	list_sort(NULL, &region->region_list, cmp);
	daddr = region->search(region, size);
	if (daddr == ERR_ADDR) {
		spin_unlock_irqrestore(&region->region_lock, flags);
		npu_err_with_uid("failed region->search\n", uid);
		return ERR_ADDR;
	}

	buffer->dma.daddr = daddr;

	list_add_tail(&buffer->list, &region->region_list);
	region->region_count++;
	spin_unlock_irqrestore(&region->region_lock, flags);

	return daddr;
}

void npu_memory_region_insert(struct npu_memory_region* region,
	struct npu_memory_buffer *buffer, dma_addr_t daddr, size_t size, u32 uid)
{
	unsigned long flags;
	npu_dbg_with_uid("insert daddr: 0x%llx size: 0x%zx\n", uid, daddr, size);

	spin_lock_irqsave(&region->region_lock, flags);
	buffer->dma.daddr = daddr;

	list_add_tail(&buffer->list, &region->region_list);
	region->region_count++;
	spin_unlock_irqrestore(&region->region_lock, flags);
}

void npu_memory_region_remove(struct npu_memory_region* region,
	struct npu_memory_buffer *buffer, u32 uid)
{
	unsigned long flags;

	spin_lock_irqsave(&region->region_lock, flags);
	if (likely(!list_empty(&buffer->list))) {
		list_del(&buffer->list);
		INIT_LIST_HEAD(&buffer->list);
		region->region_count--;
	} else
		npu_info_with_uid("buffer[0x%pK] is not linked to region_lock. Skipping remove.\n", uid, buffer);

	spin_unlock_irqrestore(&region->region_lock, flags);
}

void npu_memory_buffer_replace(struct npu_memory_region* region,
	struct npu_memory_buffer *src, struct npu_memory_buffer *dst, u32 uid)
{
	unsigned long flags = 0;
	npu_info_with_uid("npu_memory_buffer_replace : daddr(0x%llx) size(%zu)\n",
			uid, src->dma.daddr, src->dma.dma_buf->size);
	INIT_LIST_HEAD(&dst->list);

	spin_lock_irqsave(&region->region_lock, flags);
	list_replace_init(&src->list, &dst->list);
	spin_unlock_irqrestore(&region->region_lock, flags);
}

void npu_memory_region_replace(struct npu_memory_region* src_region,
	struct npu_memory_region* dst_region)
{
	unsigned long flags;

	spin_lock_irqsave(&src_region->region_lock, flags);
	spin_lock_irqsave(&dst_region->region_lock, flags);

	list_splice_tail_init(&src_region->region_list, &dst_region->region_list);

	spin_unlock_irqrestore(&dst_region->region_lock, flags);
	spin_unlock_irqrestore(&src_region->region_lock, flags);

	spin_lock_irqsave(&src_region->info_lock, flags);
	spin_lock_irqsave(&dst_region->info_lock, flags);

	list_splice_tail_init(&src_region->info_list, &dst_region->info_list);

	spin_unlock_irqrestore(&dst_region->info_lock, flags);
	spin_unlock_irqrestore(&src_region->info_lock, flags);
}

void npu_memory_region_init(struct npu_memory_region *region,
	struct device *dev,	struct npu_memory_manual *manual,
	dma_addr_t iova_start, dma_addr_t iova_end,
	u64 (*search)(struct npu_memory_region*, size_t))
{
	region->dev = dev;
	region->manual = manual;
	region->iova_start = iova_start;
	region->iova_end = iova_end;
	region->search = search;

	spin_lock_init(&region->region_lock);
	INIT_LIST_HEAD(&region->region_list);
	region->region_count = 0;

	spin_lock_init(&region->info_lock);
	INIT_LIST_HEAD(&region->info_list);
	region->info_count = 0;
}

void npu_memory_region_deinit(struct npu_memory_region *region)
{
	unsigned long flags;
	struct npu_memory_buffer *buffer, *temp_buffer;
	struct npu_memory_debug_info *info, *temp_info;

	if (!region) {
		npu_info("npu_memory_region is NULL, skip this func.\n");
		return;
	}

	spin_lock_irqsave(&region->region_lock, flags);
	if (!list_empty(&region->region_list)) {
		list_for_each_entry_safe(buffer, temp_buffer, &region->region_list, list) {
			list_del(&buffer->list);
		}
	}
	spin_unlock_irqrestore(&region->region_lock, flags);

	spin_lock_irqsave(&region->info_lock, flags);
	if (!list_empty(&region->info_list)) {
		list_for_each_entry_safe(info, temp_info, &region->info_list, list) {
			list_del(&info->list);
		}
	}
	spin_unlock_irqrestore(&region->info_lock, flags);
}

struct dma_buf *npu_memory_get_dma_buf(int fd, size_t size, const char *heap_name, u32 uid)
{
	struct dma_buf *dma_buf = NULL;
	struct dma_heap *dma_heap;

	if (fd)
		return dma_buf_get(fd);

	if(!heap_name) {
		npu_err_with_uid("Missing dma fd and heap name is null\n", uid);
		return dma_buf;
	}

	dma_heap = dma_heap_find(heap_name);
	if (dma_heap) {
		dma_buf = dma_heap_buffer_alloc(dma_heap, size, 0, 0);
		dma_heap_put(dma_heap);
	} else {
		npu_info_with_uid("dma_heap is not exist\n", uid);
	}

	return dma_buf;
}

static int __npu_memory_region_iommu_map(struct npu_memory_region* region,
	struct npu_memory_buffer *buffer, bool is_cacheable, int prot, u32 uid)
{
	int ret = 0;
	ssize_t map_size = 0;
	int iommu_attributes = 0;
	struct device *dev;
	dma_addr_t daddr;
	struct iommu_domain *domain;

	if (is_cacheable)
		dev = region->dev;
	else
		dev = get_non_share_dev();

	domain = iommu_get_domain_for_dev(dev);
	buffer->domain_dev = dev;

	daddr = npu_memory_region_search_and_insert(region, buffer,
		buffer->dma.dma_buf->size, uid);
	if (daddr == ERR_ADDR) {
		ret = -EADDRNOTAVAIL;
		npu_err_with_uid("fail(%d) in npu_memory_region_search_and_insert\n", uid, ret);
		return ret;
	}

	npu_info_with_uid("npu_memory_region_search_and_insert : daddr(0x%llx) size(%zu) region(0x%p)\n",
		uid, daddr, buffer->dma.dma_buf->size, region);

	if (prot)
		iommu_attributes |= ((prot) << IOMMU_PRIV_SHIFT);

	if (is_cacheable)
		iommu_attributes |= IOMMU_CACHE;

	if (likely(domain)) {
		map_size = iommu_map_sgtable(domain, daddr, buffer->dma.sgt, iommu_attributes);
	} else {
		npu_err_with_uid("fail(err %pad) in iommu_get_domain_for_dev\n", uid, domain);
		ret = -ENOMEM;
		return ret;
	}

	mb();

	if (map_size < 0) {
		npu_err_with_uid("iommu_map_sgtable return %ld, we want to map\n %lu",
			uid, map_size, buffer->usr.size);
		ret = map_size;
		return ret;
	}

	return ret;
}

int __npu_memory_region_map(struct npu_memory_region *region, struct npu_memory_buffer *buffer,
	int prot, u32 lazy_unmap, bool is_vmap_req, enum dma_data_direction dir, u32 uid)
{
	int ret = 0;

	void *vaddr;
	bool is_cacheable;
	struct dma_buf *dma_buf = buffer->dma.dma_buf;

	if (buffer->dma.dma_buf->size < buffer->usr.size) {
		npu_err_with_uid("Allocate buffer size(%zu) is smaller than expectation(%u)\n",
			uid, buffer->dma.dma_buf->size, (unsigned int)buffer->usr.size);
		ret = -EDOM;
		goto p_err;
	}

	is_cacheable = is_cacheable_dma_buf(dma_buf, uid);

	if (!get_unset_iommu_sgt(buffer, is_cacheable, prot, lazy_unmap, dir)) {
		npu_err_with_uid("get_unset_iommu_sgt is failed(%pK)\n", uid, dma_buf);
		ret = -ENOMEM;
		goto p_err;
	}

	ret = __npu_memory_region_iommu_map(region, buffer, is_cacheable, prot, uid);
	if (ret) {
		npu_err_with_uid("__npu_memory_region_iommu_map is failed(%d)\n", uid, ret);
		goto p_err;
	}

	if (is_vmap_req) {
		vaddr = npu_dma_buf_vmap(buffer->dma.dma_buf);
		if (IS_ERR(vaddr)) {
			npu_err_with_uid("Failed to get vaddr (err %pK)\n", uid, vaddr);
			ret = -EADDRNOTAVAIL;
			goto p_err;
		}
		buffer->dma.vaddr = vaddr;
	}

	npu_dbg_with_uid("buffer[0x%pK], paddr[0x%llx], vaddr[0x%pK], daddr[0x%llx], sgt[0x%pK], attach[0x%pK], size[%zu]\n",
		uid, buffer, buffer->paddr, buffer->dma.vaddr, buffer->dma.daddr, buffer->dma.sgt, buffer->dma.attachment, buffer->usr.size);

p_err:
	return ret;
}

int npu_memory_region_map(struct npu_memory_region *region, struct npu_memory_buffer *buffer,
	int prot, u32 lazy_unmap, bool is_vmap_req, u32 uid)
{
	int ret = 0;
	struct dma_buf *dma_buf;

	if (unlikely(!region)) {
		npu_err_with_uid("Failed to get npu_region\n", uid);
		return -EINVAL;
	}

	if (unlikely(!buffer)) {
		npu_err_with_uid("Failed to get npu_memory_buffer\n", uid);
		return -EINVAL;
	}

	buffer->dma.dma_buf = NULL;
	buffer->dma.attachment = NULL;
	buffer->dma.sgt = NULL;
	buffer->dma.daddr = 0;
	buffer->dma.vaddr = NULL;
	INIT_LIST_HEAD(&buffer->list);

	npu_info_with_uid("Try mapping DMABUF fd=%d size=%zu\n", uid, buffer->usr.fd, buffer->usr.size);

	dma_buf = npu_memory_get_dma_buf(buffer->usr.fd, 0, NULL, uid);
	if (IS_ERR_OR_NULL(dma_buf)) {
		npu_err_with_uid("dma_buf_get is fail(%pK)\n", uid, dma_buf);
		return -ENOBUFS;
	}
	buffer->dma.dma_buf = dma_buf;

	ret = __npu_memory_region_map(region, buffer, prot, lazy_unmap, is_vmap_req, DMA_BIDIRECTIONAL, uid);
	if (ret) {
		npu_memory_region_unmap(region, buffer, uid);
		npu_memory_manual_dump(region->manual);
		return ret;
	}

	if (buffer->usr.reserved != VS4L_MEMORY_DMABUF_DYNAMIC)
		npu_memory_region_alloc_dbg_info(region, buffer->dma.dma_buf, buffer->usr.size, uid);

	return ret;
}

int npu_memory_region_alloc(struct npu_memory_region *region, struct npu_memory_buffer *buffer,
	int prot, u32 uid)
{
	int ret = 0;
	struct dma_buf *dma_buf;

	if (unlikely(!region)) {
		npu_err_with_uid("Failed to get npu_region\n", uid);
		return -EINVAL;
	}

	if (unlikely(!buffer)) {
		npu_err_with_uid("Failed to get npu_memory_buffer\n", uid);
		return -EINVAL;
	}

	if (!buffer->usr.size)
		return 0;

	buffer->dma.dma_buf = NULL;
	buffer->dma.attachment = NULL;
	buffer->dma.sgt = NULL;
	buffer->dma.daddr = 0;
	buffer->dma.vaddr = NULL;
	INIT_LIST_HEAD(&buffer->list);

	dma_buf = npu_memory_get_dma_buf(false, buffer->usr.size, DMA_HEAP_SYSTEM_UNCACHED, uid);
	if (IS_ERR_OR_NULL(dma_buf)) {
		npu_err_with_uid("npu_memory_ion_alloc_secure is fail(%pK) size(%zu)\n",
				uid, dma_buf, buffer->usr.size);
		return -ENOBUFS;
	}
	buffer->dma.dma_buf = dma_buf;

	ret = __npu_memory_region_map(region, buffer, prot, false, true, DMA_BIDIRECTIONAL, uid);
	if (ret) {
		npu_memory_region_free(region, buffer, uid);
		npu_memory_manual_dump(region->manual);
	}
	return ret;
}

void __npu_memory_region_unmap(struct npu_memory_region *region,
	struct npu_memory_buffer *buffer, bool mapped, u32 uid)
{
	if (!IS_ERR_OR_NULL(buffer->dma.vaddr))
		npu_dma_buf_vunmap(buffer->dma.dma_buf, buffer->dma.vaddr);
	if (buffer->dma.daddr && !IS_ERR_VALUE(buffer->dma.daddr))
		npu_memory_dma_buf_dva_unmap(buffer, true);
	if (!IS_ERR_OR_NULL(buffer->dma.sgt))
		dma_buf_unmap_attachment_unlocked(buffer->dma.attachment, buffer->dma.sgt, DMA_BIDIRECTIONAL);
	if (!IS_ERR_OR_NULL(buffer->dma.attachment) && !IS_ERR_OR_NULL(buffer->dma.dma_buf))
		dma_buf_detach(buffer->dma.dma_buf, buffer->dma.attachment);
	if (!IS_ERR_OR_NULL(buffer->dma.dma_buf)) {
		dma_buf_put(buffer->dma.dma_buf);
		if (mapped && (buffer->usr.reserved != VS4L_MEMORY_DMABUF_DYNAMIC))
			npu_memory_region_update_dbg_info(region, buffer->dma.dma_buf, uid);
	}

	npu_memory_region_remove(region, buffer, uid);
	buffer->dma.attachment = NULL;
	buffer->dma.sgt = NULL;
	buffer->dma.daddr = 0;
	buffer->dma.vaddr = NULL;
	buffer->dma.dma_buf = NULL;
}

void npu_memory_region_unmap(struct npu_memory_region *region,
	struct npu_memory_buffer *buffer, u32 uid)
{
	npu_info_with_uid("Try unmapping DMABUF fd=%d size=%zu\n", uid, buffer->usr.fd, buffer->usr.size);
	npu_trace_with_uid("buffer[0x%pK], vaddr[0x%pK], daddr[0x%llx], sgt[0x%pK], attachment[0x%pK]\n",
			uid, buffer, buffer->dma.vaddr, buffer->dma.daddr, buffer->dma.sgt, buffer->dma.attachment);

	__npu_memory_region_unmap(region, buffer, true, uid);
}

int npu_memory_region_free(struct npu_memory_region *region,
	struct npu_memory_buffer *buffer, u32 uid)
{
	if (unlikely(!region)) {
		npu_err_with_uid("Failed to get npu_memory\n", uid);
		return -EINVAL;
	}

	if (unlikely(!buffer)) {
		npu_err_with_uid("Failed to get npu_memory_buffer\n", uid);
		return -EINVAL;
	}

	if (!buffer->usr.size)
		return 0;

	__npu_memory_region_unmap(region, buffer, false, uid);
	return 0;
}

int npu_memory_region_alloc_from_heap(struct platform_device *pdev,
		struct npu_memory_buffer *buffer, dma_addr_t daddr,
		struct npu_memory_region *region, const char *heapname, int prot, u32 uid)
{
	int ret = 0;
	bool complete_suc = false;

	struct device *dev;
	phys_addr_t phys_addr;

	size_t size;
	ssize_t map_size = 0;
	int iommu_attributes = 0;

	buffer->dma.dma_buf = NULL;
	buffer->dma.attachment = NULL;
	buffer->dma.sgt = NULL;
	buffer->dma.daddr = 0;
	buffer->dma.vaddr = NULL;
	strncpy(buffer->name, heapname, strlen(heapname));
	INIT_LIST_HEAD(&buffer->list);

	size = buffer->usr.size;
	dev = get_non_share_dev();
	{
		struct iommu_domain *domain = iommu_get_domain_for_dev(dev);
		buffer->domain_dev = dev;

		ret = npu_memory_create_sgt(buffer, size);
		if (ret) {
			npu_err_with_uid("fail(err %d) in npu_memory_create_sgt\n", uid, ret);
			ret = -ENOMEM;
			goto p_err;
		}

		mb();

		npu_memory_region_insert(region, buffer, daddr, size, uid);
		npu_memory_trace_for_vh(buffer->usr.size, true);

		if (prot)
			iommu_attributes |= ((prot) << IOMMU_PRIV_SHIFT);

		if (likely(domain)) {
			map_size = iommu_map_sgtable(domain, daddr, buffer->dma.sgt, iommu_attributes);
		} else {
			npu_err_with_uid("fail(err %pad) in iommu_get_domain_for_dev\n", uid, domain);
			ret = -ENOMEM;
			goto p_err;
		}

		npu_sgt_flush(buffer->dma.sgt, dev);

		if (map_size < 0) {
			npu_err_with_uid("iommu_map_sgtable return %ld, we want to map %lu\n",
				uid, map_size, size);
			ret = map_size;
			goto p_err;
		}
		buffer->usr.size = map_size;

		ret = npu_memory_vmap(buffer, size);
		if (ret) {
			npu_err_with_uid("fail(err %d) in npu_memory_vmap\n", uid, ret);
			goto p_err;
		}
	}

	complete_suc = true;

	/* But, first phys. Not all */
	phys_addr = sg_phys(buffer->dma.sgt->sgl);
	buffer->paddr = phys_addr;
p_err:
	if (complete_suc != true) {
		npu_memory_region_free_from_heap(region, buffer, uid);
		npu_memory_manual_dump(region->manual);
	}
	return ret;
}

void npu_memory_region_free_from_heap(struct npu_memory_region *region, struct npu_memory_buffer *buffer, u32 uid)
{
	struct iommu_domain *domain = iommu_get_domain_for_dev(buffer->domain_dev);

	if (buffer->dma.vaddr)
		vunmap(buffer->dma.vaddr);
	if (buffer->dma.daddr && !IS_ERR_VALUE(buffer->dma.daddr))
		iommu_unmap(domain, buffer->dma.daddr, buffer->usr.size);
	if (buffer->dma.sgt)
		npu_memory_free_sgt(buffer->dma.sgt);

	npu_memory_trace_for_vh(buffer->usr.size, false);
	npu_memory_region_remove(region, buffer, uid);
	buffer->dma.dma_buf = NULL;
	buffer->dma.attachment = NULL;
	buffer->dma.sgt = NULL;
	buffer->dma.daddr = 0;
	buffer->dma.vaddr = NULL;
}

struct npu_memory_buffer *
npu_memory_region_copy(struct npu_memory_region *region,
	struct npu_memory_buffer *buffer, size_t offset, size_t size, u32 uid)
{
	struct npu_memory_buffer *copy_buffer;
	void *vaddr;
	int ret;

	if (!buffer->dma.dma_buf) {
		npu_err_with_uid("no dmabuf in source buffer\n", uid);
		return ERR_PTR(-EINVAL);
	}

	if (offset >= buffer->dma.dma_buf->size || offset + size > buffer->dma.dma_buf->size) {
		npu_err_with_uid("invalid size args. size=0x%lx, offset=0x%lx, src size=0x%lx\n",
			uid, size, offset, buffer->usr.size);
		return ERR_PTR(-EDOM);
	}

	copy_buffer = kzalloc(sizeof(struct npu_memory_buffer), GFP_KERNEL);
	if (!copy_buffer)
		return ERR_PTR(-ENOMEM);

	/* Copy source buffer properties. */
	memcpy(copy_buffer, buffer, sizeof(*buffer));

	copy_buffer->usr.size = size;

	/*
	 * We do memcpy from user NCP header to copy_buffer.
	 * Hence, allocate cached dma-buf heap.
	 */
	ret = npu_memory_region_alloc(region, copy_buffer, npu_get_configs(NPU_PBHA_HINT_00), uid);
	if (ret) {
		npu_err_with_uid("failed to allocate copy buffer(%d)\n", uid, ret);
		goto err_free_mem;
	}

	/* Create virtual mapping for CPU access. */
	if (!buffer->dma.vaddr) {
		vaddr = npu_dma_buf_vmap(buffer->dma.dma_buf);
		if (IS_ERR_OR_NULL(vaddr)) {
			npu_err_with_uid("failed to vmap original dmabuf(%ld)", uid, PTR_ERR(vaddr));
			ret = -EADDRNOTAVAIL;
			goto err_free_copy_buffer;
		}

		buffer->dma.vaddr = vaddr;
	}

	vaddr = buffer->dma.vaddr + offset;

	/* Begin CPU access. */
	dma_buf_begin_cpu_access(buffer->dma.dma_buf, DMA_BIDIRECTIONAL);
	dma_buf_begin_cpu_access(copy_buffer->dma.dma_buf, DMA_BIDIRECTIONAL);

	memcpy(copy_buffer->dma.vaddr, vaddr, size);

	/* End CPU access.. */
	dma_buf_end_cpu_access(copy_buffer->dma.dma_buf, DMA_BIDIRECTIONAL);
	dma_buf_end_cpu_access(buffer->dma.dma_buf, DMA_BIDIRECTIONAL);

	return copy_buffer;
err_free_copy_buffer:
	npu_memory_region_free(region, copy_buffer, uid);
err_free_mem:
	kfree(copy_buffer);
	return ERR_PTR(ret);
}

void npu_memory_region_alloc_dbg_info(struct npu_memory_region *region,
	struct dma_buf *dmabuf, size_t size, u32 uid)
{
	bool skip = false;
	unsigned long flags;
	struct npu_memory_debug_info *info, *dbg_info, *temp;

	if (!region) {
		npu_info_with_uid("npu_memory is NULL, skip this func.\n", uid);
		return;
	}

	spin_lock_irqsave(&region->info_lock, flags);
	list_for_each_entry_safe(info, temp, &region->info_list, list) {
		if (info->dma_buf != (u64)dmabuf)
			continue;

		atomic64_set(&info->ref_count, atomic64_read(&dmabuf->file->f_count));
		skip = true;
		break;
	}

	if (skip)
		goto done;

	dbg_info = kzalloc(sizeof(struct npu_memory_debug_info), GFP_ATOMIC);
	if (!dbg_info) {
		npu_err_with_uid("there is no memory for npu_memory_debug_info\n", uid);
		goto p_err;
	}
	dbg_info->dma_buf = (u64)dmabuf;
	dbg_info->size = size;
	dbg_info->pid = task_pid_nr(current);
	strncpy(dbg_info->comm, current->comm, TASK_COMM_LEN);
	atomic64_set(&dbg_info->ref_count, atomic64_read(&dmabuf->file->f_count));
	list_add_tail(&dbg_info->list, &region->info_list);
	region->info_count++;
done:
p_err:
	spin_unlock_irqrestore(&region->info_lock, flags);
}

void npu_memory_region_update_dbg_info(struct npu_memory_region *region,
	struct dma_buf *dmabuf, u32 uid)
{
	unsigned long flags;
	struct npu_memory_debug_info *info, *temp;

	if (!region) {
		npu_info_with_uid("npu_memory is NULL, skip this func.\n", uid);
		return;
	}

	spin_lock_irqsave(&region->info_lock, flags);
	list_for_each_entry_safe(info, temp, &region->info_list, list) {
		if (info->dma_buf != (u64)dmabuf)
			continue;

		if (atomic64_read(&dmabuf->file->f_count) > 2) {
			atomic64_set(&info->ref_count, atomic64_read(&dmabuf->file->f_count));
			continue;
		}

		region->info_count--;
		list_del(&info->list);
		kfree(info);
	}
	spin_unlock_irqrestore(&region->info_lock, flags);
}

void npu_memory_region_health(struct npu_memory_region *region)
{
	unsigned long flags;
	struct npu_memory_buffer *buffer;
	struct npu_memory_debug_info *dbg_info;
	size_t	region_size = 0;

	if (!region)
		return;

	npu_health("region (0x%llx 0x%llx)\n", region->iova_start, region->iova_end);

	spin_lock_irqsave(&region->region_lock, flags);
	npu_health("---------- NPU Memory region list ----------\n");
	list_for_each_entry(buffer, &region->region_list, list) {
		region_size += buffer->usr.size;
	}
	npu_health("npu heap memory(region) total = %lu\n", region_size);
	npu_health("------------------------------------------------\n");
	spin_unlock_irqrestore(&region->region_lock, flags);

	spin_lock_irqsave(&region->info_lock, flags);
	npu_health("---------- NPU Memory dbg info list ----------\n");
	npu_health("memory_info_count : %u\n", region->info_count);
	list_for_each_entry(dbg_info, &region->info_list, list) {
		npu_health("PID[%d] CUR[%s] SIZE[%lu] REF_CNT[%lld]\n",
			dbg_info->pid, dbg_info->comm, dbg_info->size,
			atomic64_read(&dbg_info->ref_count));
	}
	npu_health("------------------------------------------------\n");
	spin_unlock_irqrestore(&region->info_lock, flags);
}

void npu_memory_region_dump(struct npu_memory_region *region)
{
	unsigned long flags;
	struct npu_memory_buffer *buffer;

	if (!region)
		return;

	spin_lock_irqsave(&region->region_lock, flags);
	npu_dump("---------- NPU Memory dbg region list ----------\n");
	npu_dump("memory_region_count : %u\n", region->region_count);
	list_for_each_entry(buffer, &region->region_list, list) {
		npu_memory_buffer_dump(buffer);
		if (buffer->ncp)
			printk("Memory name = %s\n", buffer->name);
	}
	npu_dump("------------------------------------------------\n");
	spin_unlock_irqrestore(&region->region_lock, flags);
}
