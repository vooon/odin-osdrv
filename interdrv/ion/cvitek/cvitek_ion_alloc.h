/*
 * Copyright (C) Cvitek Co., Ltd. 2019-2020. All rights reserved.
 *
 * File Name: cvitek_ion_alloc.h
 * Description:
 */

#ifndef __CVITEK_ION_ALLOC_H__
#define __CVITEK_ION_ALLOC_H__

#include <linux/types.h>
#include <linux/dma-direction.h>
#include "../uapi/ion.h"

struct ion_buffer;
struct ion_heap;

#define HEAP_QUERY_CNT	5

int cvi_ion_alloc(enum ion_heap_type type, size_t len, bool mmap_cache);
void cvi_ion_free(pid_t fd_pid, int fd);

struct ion_buffer *
cvi_ion_alloc_nofd(enum ion_heap_type type, size_t len, bool mmap_cache);
void cvi_ion_free_nofd(struct ion_buffer *buffer);
int cvi_ion_get_memory_state(uint64_t *total_size, uint64_t *free_size, uint64_t *max_avail_size);

void cvi_ion_dump(struct ion_heap *heap);

/*
 * CPU data cache maintenance on a physical range of normal (linear mapped)
 * memory, for buffers handed to or taken from a device without the DMA
 * mapping API. They replace the direct calls of arch_sync_dma_for_device()
 * and __dma_map_area(), which modules cannot reach on current kernels.
 *   cvi_cache_flush_phys:      write dirty lines back (was DMA_TO_DEVICE)
 *   cvi_cache_invalidate_phys: drop the lines (was DMA_FROM_DEVICE)
 */
void cvi_cache_flush_phys(phys_addr_t paddr, size_t size);
void cvi_cache_invalidate_phys(phys_addr_t paddr, size_t size);

#endif /* __CVITEK_ION_ALLOC_H__ */
