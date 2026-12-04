#ifndef _NPU_MEMORY_MANUAL_H_
#define _NPU_MEMORY_MANUAL_H_

#include <linux/platform_device.h>
#include <linux/dma-buf.h>
#include <linux/types.h>

/* SysMMU DMA Heap Names */
#define DMA_HEAP_SYSTEM "system"
#define DMA_HEAP_SYSTEM_UNCACHED "system-uncached"
#define DMA_HEAP_SECURE_DSP "secure_dsp"

/* For 32 bit dva address */
#define HEAP_START	0x11100000
#define HEAP_END	0x30000000
#define IMB_START	HEAP_END
#define IMB_END	0x70000000
#define DVA_START	IMB_END
#define DVA_END	0xFFFF0000
#define DEBUG_HEAP_START	DVA_END
#define DEBUG_HEAP_END	0x100000000

/* For 36 bit expanded dva address */
#define HEAP_EXPANDED_START	0x11100000
#define HEAP_EXPANDED_END	0x30000000
#define DVA_NORMAL_START	HEAP_EXPANDED_END
#define DVA_NORMAL_END	0xFFFF0000
#define DEBUG_HEAP_EXPANDED_START	DVA_NORMAL_END
#define DEBUG_HEAP_EXPANDED_END	0x100000000
#define IMB_EXPANDED_START	DEBUG_HEAP_END
#define IMB_EXPANDED_END	0x200000000
#define DVA_EXPANDED_START	IMB_EXPANDED_END
#define DVA_EXPANDED_END	0x1000000000

/* For 36 bit expanded region map */
enum {
	MAP_HEAP,
	MAP_DVA,
	MAP_IMB,
	MAP_DEBUG_HEAP,
	MAP_DVA_EXPANDED,
	MAP_DVA_NUM
};

#define NUM_REGIONS_EXPANDED MAP_DVA_NUM
#define NUM_REGIONS (MAP_DVA_NUM - 1)

#define ALIGNED(x, aligned_1MB) ((aligned_1MB) ? \
	ALIGN((x), SZ_1M) : ALIGN((x), PAGE_SIZE))
#define buffer_size(buffer) ((buffer->dma.dma_buf) ? \
	(buffer->dma.dma_buf->size) : (buffer->usr.size))
#define ERR_ADDR ((u64)~0ULL)

struct npu_system;
struct npu_memory_buffer;
struct npu_memory;
#if IS_ENABLED(CONFIG_NPU_MEMORY_MANAGEMENT)
struct npu_memory_region {
	struct device *dev;
	struct npu_memory_manual *manual;

	u64 iova_start;
	u64 iova_end;
	u64 (*search)(struct npu_memory_region* region, size_t size);

	spinlock_t			region_lock;
	struct list_head		region_list;
	u32				region_count;

	spinlock_t			info_lock;
	struct list_head		info_list;
	u32				info_count;
};

struct npu_memory_manual {
	struct device *dev;
	int num_regions;
	struct npu_memory_region region[MAP_DVA_NUM];
};

struct npu_memory_manual_info {
	bool iova_36bit;
	int num_regions;
	struct {
		int heap;
		int dva;
		int imb;
		int debug_heap;
		int dva_expanded;
	} region_map;
	dma_addr_t region_info[MAP_DVA_NUM][2];
	u64 (*region_search[MAP_DVA_NUM])(struct npu_memory_region*, size_t);
};
#else
#define npu_memory_region npu_memory
#define npu_memory_manual npu_memory
#define npu_memory_manual_info npu_memory
#endif /* CONFIG_NPU_MEMORY_MANAGEMENT */


#if IS_ENABLED(CONFIG_NPU_MEMORY_MANAGEMENT)
void default_set_iova_36bit(void);
void set_iova_36bit(bool iova_36bit);
bool get_iova_36bit(void);
struct npu_memory_manual_info *npu_memory_manual_info_get(void);
void npu_memory_manual_info_noti(struct npu_memory_manual_info* manual_info,
	struct npu_system* system);
struct npu_memory_region* npu_memory_region_get_heap(struct npu_memory_manual* manual);
struct npu_memory_region* npu_memory_region_get_dva(struct npu_memory_manual* manual);
struct npu_memory_region* npu_memory_region_get_imb(struct npu_memory_manual* manual);
struct npu_memory_region* npu_memory_region_get_debug_heap(struct npu_memory_manual* manual);
struct npu_memory_region* npu_memory_region_get_dva_expanded(struct npu_memory_manual* manual);
#else
#define default_set_iova_36bit() (0)
#define set_iova_36bit(iova_36bit) (0)
#define get_iova_36bit() false
#define npu_memory_manual_info_get() NULL
#define npu_memory_manual_info_noti(manual_info, system) (0)
#define npu_memory_region_get_heap(memory) memory
#define npu_memory_region_get_dva(memory) memory
#define npu_memory_region_get_imb(memory) memory
#define npu_memory_region_get_debug_heap(memory) memory
#define npu_memory_region_get_dva_expanded(memory) memory
#endif

u64 first_fit_search(struct npu_memory_region* region, size_t size);
u64 best_fit_search(struct npu_memory_region* region, size_t size);
u64 backward_first_fit_search(struct npu_memory_region* region, size_t size);
u64 npu_memory_region_search_and_insert(struct npu_memory_region* region,
	struct npu_memory_buffer *buffer, size_t size, u32 uid);
void npu_memory_region_insert(struct npu_memory_region* region,
	struct npu_memory_buffer *buffer, dma_addr_t daddr, size_t size, u32 uid);
void npu_memory_region_remove(struct npu_memory_region* region,
	struct npu_memory_buffer *buffer, u32 uid);
void npu_memory_buffer_replace(struct npu_memory_region* region,
	struct npu_memory_buffer *src, struct npu_memory_buffer *dest, u32 uid);
void npu_memory_region_replace(struct npu_memory_region* src_region,
	struct npu_memory_region* dst_region);
void npu_memory_region_init(struct npu_memory_region *region,
	struct device *dev,	struct npu_memory_manual *manual,
	dma_addr_t iova_start, dma_addr_t iova_end,
	u64 (*search)(struct npu_memory_region*, size_t));
void npu_memory_region_deinit(struct npu_memory_region *region);
struct dma_buf *npu_memory_get_dma_buf(int fd, size_t size, const char *cached, u32 uid);
int __npu_memory_region_map(struct npu_memory_region *region, struct npu_memory_buffer *buffer,
	int prot, u32 lazy_unmap, bool is_vmap_req, enum dma_data_direction dir, u32 uid);
void __npu_memory_region_unmap(struct npu_memory_region *region,
	struct npu_memory_buffer *buffer, bool mapped, u32 uid);

int npu_memory_manual_init(struct npu_memory_manual* manual,
	struct npu_memory_manual_info* manual_info,	struct device* dev);
void npu_memory_manual_deinit(struct npu_memory_manual* manual);
void npu_memory_manual_dump(struct npu_memory_manual* manual);

#if IS_ENABLED(CONFIG_NPU_MEMORY_MANAGEMENT)
int npu_memory_region_map(struct npu_memory_region *region, struct npu_memory_buffer *buffer,
	int prot, u32 lazy_unmap, bool is_vmap_req, u32 uid);
int npu_memory_region_alloc(struct npu_memory_region *region, struct npu_memory_buffer *buffer,
	int prot, u32 uid);
void npu_memory_region_unmap(struct npu_memory_region *region, struct npu_memory_buffer *buffer, u32 uid);
int npu_memory_region_free(struct npu_memory_region *region, struct npu_memory_buffer *buffer, u32 uid);
int npu_memory_region_alloc_from_heap(struct platform_device *pdev,
	struct npu_memory_buffer *buffer, dma_addr_t daddr,
	struct npu_memory_region *region, const char *heapname, int prot, u32 uid);
void npu_memory_region_free_from_heap(struct npu_memory_region *region,
	struct npu_memory_buffer *buffer, u32 uid);
struct npu_memory_buffer *npu_memory_region_copy(struct npu_memory_region *region,
	struct npu_memory_buffer *buffer, size_t offset, size_t size, u32 uid);

int npu_memory_manual_switch(struct npu_system* system, struct device* dev);
void npu_memory_manual_health(struct npu_memory_manual* manual);
int npu_memory_manual_probe(struct npu_system* system, struct device* dev);
void npu_memory_manual_release(struct npu_system* system);
#else
#define npu_memory_region_map npu_memory_map
#define npu_memory_region_alloc npu_memory_alloc
#define npu_memory_region_unmap npu_memory_unmap
#define npu_memory_region_free npu_memory_free
#define npu_memory_region_alloc_from_heap npu_memory_alloc_from_heap
#define npu_memory_region_free_from_heap npu_memory_free_from_heap
#define npu_memory_region_copy npu_memory_copy
#define npu_memory_manual_switch(system, dev) (0)
#define npu_memory_buffer_replace(region, src, dest, uid) (0)
#define npu_memory_manual_health npu_memory_health
#define npu_memory_manual_probe(system, dev) \
    ({ \
        (system)->manual = &(system)->memory; \
        0; \
    })
#define npu_memory_manual_release(system) \
	npu_memory_release(&(system)->memory)
#endif /* CONFIG_NPU_MEMORY_MANAGEMENT */

void npu_memory_region_alloc_dbg_info(struct npu_memory_region *region,
	struct dma_buf *dmabuf, size_t size, u32 uid);
void npu_memory_region_update_dbg_info(struct npu_memory_region *region,
	struct dma_buf *dmabuf, u32 uid);
void npu_memory_region_health(struct npu_memory_region *region);
void npu_memory_region_dump(struct npu_memory_region *region);

#endif
