/* SPDX-License-Identifier: GPL-2.0 */
/*
 * ION Memory Allocator kernel interface header
 *
 * Copyright (C) 2011 Google, Inc.
 *
 * Carried out of the Sophgo/Cvitek 5.10 kernel tree
 * (drivers/staging/android/ion) as an out-of-tree module for current
 * kernels. The CONFIG_ION_CVITEK variant is the only one kept; the system,
 * CMA and chunk heaps, the page pool, deferred free and the shrinker are
 * dropped: the carve-out heap never used them.
 */

#ifndef _ION_H
#define _ION_H

#include <linux/device.h>
#include <linux/dma-direction.h>
#include <linux/kref.h>
#include <linux/mm_types.h>
#include <linux/mutex.h>
#include <linux/list.h>
#include <linux/rbtree.h>
#include <linux/rwsem.h>
#include <linux/sched.h>
#include <linux/types.h>
#include <linux/miscdevice.h>

#include "uapi/ion.h"

struct seq_file;
struct gen_pool;

/**
 * struct ion_platform_heap - defines a heap in the given platform
 * @type:	type of the heap from ion_heap_type enum
 * @id:		unused, the id is assigned in ion_device_add_heap()
 * @name:	used for debug purposes
 * @base:	base address of heap in physical memory if applicable
 * @size:	size of the heap in bytes if applicable
 * @priv:	private info passed from the board file
 */
struct ion_platform_heap {
	enum ion_heap_type type;
	unsigned int id;
	const char *name;
	phys_addr_t base;
	size_t size;
	phys_addr_t align;
	void *priv;
};

/**
 * struct ion_buffer - metadata for a particular buffer
 * @node:		node in the ion_device buffers tree
 * @dev:		back pointer to the ion_device
 * @heap:		back pointer to the heap the buffer came from
 * @flags:		buffer specific flags
 * @private_flags:	internal buffer specific flags
 * @size:		size of the buffer
 * @priv_virt:		private data to the buffer representable as
 *			a void *
 * @lock:		protects the buffers cnt fields
 * @kmap_cnt:		number of times the buffer is mapped to the kernel
 * @vaddr:		the kernel mapping if kmap_cnt is not zero
 * @sg_table:		the sg table for the buffer
 * @attachments:	list of devices attached to this buffer
 * @paddr:		physical address of the (contiguous) buffer
 * @name:		name given by the allocating user, vmalloc'ed, or NULL
 */
struct ion_buffer {
	union {
		struct rb_node node;
		struct list_head list;
	};
	struct ion_device *dev;
	struct ion_heap *heap;
	unsigned long flags;
	unsigned long private_flags;
	size_t size;
	void *priv_virt;
	struct mutex lock;
	int kmap_cnt;
	void *vaddr;
	struct sg_table *sg_table;
	struct list_head attachments;
	phys_addr_t paddr;
	const char *name;
};

void ion_buffer_destroy(struct ion_buffer *buffer);

/**
 * struct ion_device - the metadata of the ion device node
 * @dev:		the actual misc device
 * @buffers:		an rb tree of all the existing buffers
 * @buffer_lock:	lock protecting the tree of buffers
 * @lock:		rwsem protecting the tree of heaps and clients
 */
struct ion_device {
	struct miscdevice dev;
	struct rb_root buffers;
	struct mutex buffer_lock;
	struct rw_semaphore lock;
	struct list_head heaps;
	struct dentry *debug_root;
	int heap_cnt;
	long (*custom_ioctl)(struct ion_device *dev, unsigned int cmd,
			     unsigned long arg);
};

/**
 * struct ion_heap_ops - ops to operate on a given heap
 * @allocate:		allocate memory
 * @free:		free memory
 * @map_kernel		map memory to the kernel
 * @unmap_kernel	unmap memory to the kernel
 * @map_user		map memory to userspace
 *
 * allocate and map_user return 0 on success, -errno on error.
 * map_kernel returns a pointer on success, ERR_PTR on error.
 */
struct ion_heap_ops {
	int (*allocate)(struct ion_heap *heap,
			struct ion_buffer *buffer, unsigned long len,
			unsigned long flags);
	void (*free)(struct ion_buffer *buffer);
	void * (*map_kernel)(struct ion_heap *heap, struct ion_buffer *buffer);
	void (*unmap_kernel)(struct ion_heap *heap, struct ion_buffer *buffer);
	int (*map_user)(struct ion_heap *mapper, struct ion_buffer *buffer,
			struct vm_area_struct *vma);
};

/**
 * struct ion_heap - represents a heap in the system
 * @node:		list node to put the heap on the device's list of heaps
 * @dev:		back pointer to the ion_device
 * @type:		type of heap
 * @ops:		ops struct as above
 * @flags:		flags (none defined any more)
 * @id:			id of heap, also indicates priority of this heap when
 *			allocating
 * @name:		used for debugging
 * @num_of_buffers	the number of currently allocated buffers
 * @num_of_alloc_bytes	the number of allocated bytes
 * @alloc_bytes_wm	the number of allocated bytes watermark
 */
struct ion_heap {
	struct list_head node;
	struct ion_device *dev;
	enum ion_heap_type type;
	struct ion_heap_ops *ops;
	unsigned long flags;
	unsigned int id;
	const char *name;

	struct dentry *heap_dfs_root;
	u64 total_size;
	/* heap statistics */
	u64 num_of_buffers;
	u64 num_of_alloc_bytes;
	u64 alloc_bytes_wm;

	int (*debug_show)(struct ion_heap *heap, struct seq_file *s,
			  void *unused);

	/* protect heap statistics */
	spinlock_t stat_lock;
};

/**
 * ion_device_add_heap - adds a heap to the ion device
 * @heap:		the heap to add
 */
void ion_device_add_heap(struct ion_heap *heap);

int ion_device_create(void);
void ion_device_destroy(void);

/**
 * some helpers for common operations on buffers using the sg_table
 * and vaddr fields
 */
void *ion_heap_map_kernel(struct ion_heap *heap, struct ion_buffer *buffer);
void ion_heap_unmap_kernel(struct ion_heap *heap, struct ion_buffer *buffer);
int ion_heap_map_user(struct ion_heap *heap, struct ion_buffer *buffer,
		      struct vm_area_struct *vma);
int ion_heap_buffer_zero(struct ion_buffer *buffer);
int ion_heap_pages_zero(struct page *page, size_t size, pgprot_t pgprot);

int ion_alloc(size_t len, unsigned int heap_id_mask, unsigned int flags,
	      struct ion_buffer **buf);

struct ion_heap *ion_carveout_heap_create(struct ion_platform_heap *heap_data);
struct gen_pool *ion_carveout_get_pool(struct ion_heap *heap);

int ion_query_heaps(struct ion_heap_query *query);
int ion_heap_id_by_type(enum ion_heap_type type);

struct ion_buffer *
ion_alloc_nofd(size_t len, unsigned int heap_id_mask, unsigned int flags);
void ion_free(pid_t fd_pid, int fd);
void ion_free_nofd(struct ion_buffer *buffer);
int ion_buf_begin_cpu_access(struct ion_buffer *buffer);
int ion_buf_end_cpu_access(struct ion_buffer *buffer);
int ion_get_memory_state(uint64_t *total_size, uint64_t *free_size, uint64_t *max_avail_size);

/* cvitek glue */
void cvi_ion_create_debug_info(struct ion_heap *heap);

#endif /* _ION_H */
