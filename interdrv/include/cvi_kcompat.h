/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Kernel API compatibility for the interdrv modules, force-included into
 * every source file (see Makefile.interdrv.param). The modules were written
 * for the vendor Linux 5.10; this header carries the renames needed to
 * build them against mainline 7.3.
 *
 * Macros only, and no kernel header other than version.h and types.h: the
 * sources define pr_fmt before their own includes.
 */
#ifndef __CVI_KCOMPAT_H__
#define __CVI_KCOMPAT_H__

#ifndef __ASSEMBLY__
#include <linux/version.h>
#include <linux/types.h>

/* 5.17: PDE_DATA() became pde_data() */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 17, 0)
#define PDE_DATA(inode) pde_data(inode)
#endif

/*
 * 6.1: UTS_VERSION left <generated/compile.h>. It is the kernel's version
 * string ("#1 SMP PREEMPT <build date>"), the same text the running kernel
 * reports; users must include <linux/utsname.h>.
 */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 1, 0)
#define UTS_VERSION (init_utsname()->version)
#endif

/* 5.12: MAX_USER_RT_PRIO (100) was folded into MAX_RT_PRIO (100) */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 12, 0)
#define MAX_USER_RT_PRIO MAX_RT_PRIO
#endif

/* 6.4: class_create() lost its owner argument */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 4, 0)
#define cvi_class_create(name) class_create(name)
#else
#define cvi_class_create(name) class_create(THIS_MODULE, name)
#endif

/* 6.4: class attribute callbacks take const pointers */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 4, 0)
#define cvi_class_const const
#else
#define cvi_class_const
#endif

/*
 * 5.16: the dma-buf symbols are in a namespace; 6.13: the namespace is a
 * string. One line per module that calls dma_buf_*().
 */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 13, 0)
#define CVI_IMPORT_DMA_BUF_NS MODULE_IMPORT_NS("DMA_BUF")
#elif LINUX_VERSION_CODE >= KERNEL_VERSION(5, 16, 0)
#define CVI_IMPORT_DMA_BUF_NS MODULE_IMPORT_NS(DMA_BUF)
#else
#define CVI_IMPORT_DMA_BUF_NS
#endif

/* 6.4: DEFINE_SEMAPHORE() takes the initial count; it used to be 1 */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 4, 0)
#define CVI_DEFINE_SEMAPHORE(name) DEFINE_SEMAPHORE(name, 1)
#else
#define CVI_DEFINE_SEMAPHORE(name) DEFINE_SEMAPHORE(name)
#endif

/*
 * 6.2: dma_buf_map_attachment() wants the reservation lock held; importers
 * that do not take it use the _unlocked calls.
 */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 2, 0)
#define cvi_dma_buf_map_attachment(a, dir) \
	dma_buf_map_attachment_unlocked(a, dir)
#define cvi_dma_buf_unmap_attachment(a, sgt, dir) \
	dma_buf_unmap_attachment_unlocked(a, sgt, dir)
#else
#define cvi_dma_buf_map_attachment(a, dir) dma_buf_map_attachment(a, dir)
#define cvi_dma_buf_unmap_attachment(a, sgt, dir) \
	dma_buf_unmap_attachment(a, sgt, dir)
#endif

/* 6.15/6.16: timer helpers renamed */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 16, 0)
#define from_timer(var, callback_timer, timer_fieldname) \
	timer_container_of(var, callback_timer, timer_fieldname)
#define del_timer_sync(t) timer_delete_sync(t)
#define del_timer(t) timer_delete(t)
#endif

/*
 * 5.9: sched_setscheduler() is no longer exported. sched_setattr_nocheck()
 * sets the same policy and priority; it skips the permission check against
 * the calling task, which only got in the way for kernel threads. The
 * callers include <uapi/linux/sched/types.h> for struct sched_param already.
 */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 9, 0)
#define cvi_sched_setscheduler(p, policy, param) \
	({ \
		struct sched_attr __cvi_attr = { \
			.sched_policy = (policy), \
			.sched_priority = (param)->sched_priority, \
		}; \
		sched_setattr_nocheck((p), &__cvi_attr); \
	})
#else
#define cvi_sched_setscheduler(p, policy, param) \
	sched_setscheduler(p, policy, param)
#endif

/*
 * 6.11: platform_driver.remove returns void. The remove functions are left
 * as they are and wrapped.
 */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 11, 0)
#define CVI_PLATFORM_REMOVE_WRAPPER(fn) \
	static void fn##_void(struct platform_device *pdev) { fn(pdev); }
#define CVI_PLATFORM_REMOVE(fn) fn##_void
#else
#define CVI_PLATFORM_REMOVE_WRAPPER(fn)
#define CVI_PLATFORM_REMOVE(fn) fn
#endif

/*
 * strncpy() is gone from the kernel (checked on 7.3 only). The sources use
 * it in a few hundred places with the C library meaning (pad with NULs, no
 * terminator when the source fills the buffer), so that meaning is kept.
 */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(7, 3, 0)
static inline char *cvi_strncpy(char *dst, const char *src, __kernel_size_t n)
{
	__kernel_size_t i;

	for (i = 0; i < n && src[i]; i++)
		dst[i] = src[i];
	for (; i < n; i++)
		dst[i] = '\0';
	return dst;
}
#define strncpy(dst, src, n) cvi_strncpy(dst, src, n)
#endif

#endif /* __ASSEMBLY__ */
#endif /* __CVI_KCOMPAT_H__ */
