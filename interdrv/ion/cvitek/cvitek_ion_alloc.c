/*
 * Copyright (C) Cvitek Co., Ltd. 2019-2020. All rights reserved.
 *
 * File Name: cvitek_ion.c
 * Description:
 */

#include <linux/vmalloc.h>
#include <linux/mm.h>
#include <linux/uaccess.h>
#include <linux/export.h>
#include <linux/math64.h>

#include "../ion.h"
#include "cvitek_ion_alloc.h"

struct cvi_ion_alloc_info {
	size_t len;
	unsigned int heap_id_mask;
	unsigned int flags;
	struct ion_buffer *buf;
};

/*
 * The vendor code asked ion_query_heaps() for the heap list under
 * set_fs(KERNEL_DS) and took the first heap of the wanted type. set_fs()
 * is gone; the heap list is walked directly. When no heap of that type
 * exists this now fails with -ENODEV instead of allocating with a mask
 * that matches nothing.
 */
static int _cvi_ion_alloc(enum ion_heap_type type, size_t len, bool mmap_cache,
			  struct cvi_ion_alloc_info *ion_alloc_info)
{
	int heap_id;

	pr_debug("%s: len %zu looking for type %d and mmap it as %s\n",
		 __func__, len, type,
		 (mmap_cache) ? "cacheable" : "un-cacheable");

	heap_id = ion_heap_id_by_type(type);
	if (heap_id < 0)
		return heap_id;

	ion_alloc_info->len = len;
	ion_alloc_info->heap_id_mask = 1 << heap_id;
	ion_alloc_info->flags = ((mmap_cache) ? 1 : 0);

	return 0;
}

struct ion_buffer *
cvi_ion_alloc_nofd(enum ion_heap_type type, size_t len, bool mmap_cache)
{
	int ret;
	struct cvi_ion_alloc_info ion_alloc_info;

	ret = _cvi_ion_alloc(type, len, mmap_cache, &ion_alloc_info);
	if (ret)
		return ERR_PTR(ret);

	return ion_alloc_nofd(ion_alloc_info.len, ion_alloc_info.heap_id_mask,
			      ion_alloc_info.flags);
}
EXPORT_SYMBOL(cvi_ion_alloc_nofd);

int cvi_ion_alloc(enum ion_heap_type type, size_t len, bool mmap_cache)
{
	int ret;
	struct cvi_ion_alloc_info ion_alloc_info;

	ret = _cvi_ion_alloc(type, len, mmap_cache, &ion_alloc_info);
	if (ret)
		return ret;

	return ion_alloc(ion_alloc_info.len, ion_alloc_info.heap_id_mask,
			 ion_alloc_info.flags, &ion_alloc_info.buf);
}
EXPORT_SYMBOL(cvi_ion_alloc);

void cvi_ion_free(pid_t fd_pid, int fd)
{
	ion_free(fd_pid, fd);
}
EXPORT_SYMBOL(cvi_ion_free);

void cvi_ion_free_nofd(struct ion_buffer *buffer)
{
	ion_free_nofd(buffer);
}
EXPORT_SYMBOL(cvi_ion_free_nofd);

int cvi_ion_get_memory_state(uint64_t *total_size,
	uint64_t *free_size, uint64_t *max_avail_size)
{
	return ion_get_memory_state(total_size, free_size, max_avail_size);
}
EXPORT_SYMBOL(cvi_ion_get_memory_state);

void cvi_ion_dump(struct ion_heap *heap)
{
	struct ion_device *dev = heap->dev;
	struct ion_buffer *pos, *n;
	size_t total_size = heap->total_size;
	size_t alloc_size;
	u64 alloc_bytes_wm;
	int usage_rate = 0;
	int rem;
	u64 tmp;

	spin_lock(&heap->stat_lock);
	alloc_size = heap->num_of_alloc_bytes;
	alloc_bytes_wm = heap->alloc_bytes_wm;
	spin_unlock(&heap->stat_lock);

	pr_err("Summary:\n");

	tmp = (uint64_t)alloc_size * 100;
	rem = do_div(tmp, total_size);
	usage_rate = tmp;
	if (rem)
		usage_rate += 1;

	pr_err("[%d] %s heap size:%zu bytes, used:%zu bytes\n",
	       heap->id, heap->name, total_size, alloc_size);

	pr_err("usage rate:%d%%, memory usage peak %llu bytes\n",
	       usage_rate, alloc_bytes_wm);

	pr_err("\nDetails:\n%16s %16s %16s %16s %16s\n", "heap_id",
	       "alloc_buf_size", "phy_addr", "kmap_cnt", "buffer name");
	mutex_lock(&dev->buffer_lock);
	rbtree_postorder_for_each_entry_safe(pos, n, &dev->buffers, node) {
		/* only heap id matches will show buffer info */
		if (heap->id == pos->heap->id)
			pr_err("%16d %16zu %16llx %16d %16s\n",
			       pos->heap->id, pos->size, (u64)pos->paddr,
			       pos->kmap_cnt, pos->name ? pos->name : "");
	}
	mutex_unlock(&dev->buffer_lock);
	pr_err("\n");
}

