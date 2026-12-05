// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) Cvitek Co., Ltd. 2019-2020. All rights reserved.
 *
 * File Name: cvitek_ion.c
 * Description: platform glue of the ION carve-out heaps
 *
 * Out-of-tree carry of the Sophgo/Cvitek 5.10 version. Differences:
 *
 *  - The 5.10 code claimed the reserved region at early boot with
 *    RESERVEDMEM_OF_DECLARE("ion-region"), which a module cannot do. The
 *    region is now looked up at probe time through the heap node's
 *    "memory-region" phandle; the reserved-memory node needs no compatible.
 *    The device tree layout is otherwise the vendor's:
 *
 *	reserved-memory {
 *		ion_reserved: ion@8a000000 {
 *			reg = <0x8a000000 0x05000000>;	(or size/alloc-ranges)
 *		};					NOT "no-map", see below
 *	};
 *	cvitek-ion {
 *		compatible = "cvitek,cvitek-ion";
 *		heap_carveout@0 {
 *			compatible = "cvitek,carveout";
 *			memory-region = <&ion_reserved>;
 *		};
 *	};
 *
 *    The region must stay in the kernel linear mapping (no "no-map"), as it
 *    was in the vendor tree: the cache maintenance below and several
 *    drivers (vi uses phys_to_virt() on ISP statistics buffers taken from
 *    ION) reach the memory through its linear address. A "no-map" region
 *    is refused.
 *
 *  - Only carve-out heaps are created (the CMA, chunk and system heaps are
 *    not carried).
 *
 *  - Cache maintenance: __dma_map_area(), __flush_cache_user_range(),
 *    __inval_dcache_area() and arch_sync_dma_for_device() are not exported
 *    to modules. The operations go through dma_sync_single_for_device()
 *    (clean to the point of coherency) and dma_sync_single_for_cpu()
 *    (invalidate) on this platform device, which is direct mapped and not
 *    DMA coherent; probe checks both. No dma_map call precedes them, so
 *    CONFIG_DMA_API_DEBUG will complain. The same two operations are
 *    exported to the other modules as cvi_cache_flush_phys() and
 *    cvi_cache_invalidate_phys().
 *
 *  - The two ioctls that take a user virtual range translate it page by
 *    page (the vendor code walked the page table by hand for the first
 *    page only and assumed the rest contiguous, and used
 *    __flush_cache_user_range(), which only cleaned to the point of
 *    unification).
 */

#define pr_fmt(fmt) "Ion: " fmt

#include <linux/dma-map-ops.h>
#include <linux/dma-mapping.h>
#include <linux/err.h>
#include <linux/init.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/of_reserved_mem.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/uaccess.h>

#include "../ion.h"
#include "../uapi/ion_cvitek.h"
#include "cvitek_ion_alloc.h"

struct ion_of_heap {
	const char *compat;
	int type;
	const char *name;
};

struct cvi_ion_dev {
	struct ion_heap	**heaps;
	struct ion_platform_heap *pl_heaps;
	int nr;
	struct ion_device *idev;
};

/* The vendor table also listed CMA and system-contig heaps, never created. */
static const struct ion_of_heap cvi_ion_heap_list[] = {
	{ "cvitek,carveout_vpp", ION_HEAP_TYPE_CARVEOUT, "vpp" },
	{ "cvitek,carveout_npu", ION_HEAP_TYPE_CARVEOUT, "npu" },
	{ "cvitek,carveout", ION_HEAP_TYPE_CARVEOUT, "carveout" },
	{}
};

/* The device the cache maintenance is done through, set by probe. */
static struct device *cvi_cache_dev;

static bool cvi_cache_range_ok(phys_addr_t paddr, size_t size)
{
	if (!size)
		return false;
	if (WARN_ONCE(!cvi_cache_dev, "ion: cache maintenance before the cvitek-ion device was probed\n"))
		return false;
	/* reached through the linear mapping: must be normal memory */
	if (paddr + size - 1 < paddr ||
	    !pfn_valid(PHYS_PFN(paddr)) ||
	    !pfn_valid(PHYS_PFN(paddr + size - 1))) {
		pr_err_ratelimited("cache maintenance on a range that is not memory: %pa + %zu\n",
				   &paddr, size);
		return false;
	}
	return true;
}

void cvi_cache_flush_phys(phys_addr_t paddr, size_t size)
{
	if (!cvi_cache_range_ok(paddr, size))
		return;
	dma_sync_single_for_device(cvi_cache_dev, (dma_addr_t)paddr, size,
				   DMA_TO_DEVICE);
}
EXPORT_SYMBOL_GPL(cvi_cache_flush_phys);

void cvi_cache_invalidate_phys(phys_addr_t paddr, size_t size)
{
	if (!cvi_cache_range_ok(paddr, size))
		return;
	dma_sync_single_for_cpu(cvi_cache_dev, (dma_addr_t)paddr, size,
				DMA_FROM_DEVICE);
}
EXPORT_SYMBOL_GPL(cvi_cache_invalidate_phys);

/*
 * One page of a user range: find the physical page and run the operation
 * on it. ION buffers are mapped with remap_pfn_range(), ordinary user
 * memory is pinned for the duration.
 */
static int cvi_ion_user_page_cache_op(unsigned long addr, size_t len, bool inval)
{
	struct mm_struct *mm = current->mm;
	struct vm_area_struct *vma;
	struct page *page;
	phys_addr_t pa = 0;
	bool pfnmap = false;
	int ret = 0;

	mmap_read_lock(mm);
	vma = vma_lookup(mm, addr);
	if (!vma) {
		ret = -EFAULT;
	} else if (vma->vm_flags & (VM_IO | VM_PFNMAP)) {
		struct follow_pfnmap_args args = { .vma = vma, .address = addr };

		pfnmap = true;
		ret = follow_pfnmap_start(&args);
		if (!ret) {
			pa = PFN_PHYS(args.pfn) + offset_in_page(addr);
			follow_pfnmap_end(&args);
		}
	}
	mmap_read_unlock(mm);
	if (ret)
		return ret;

	if (!pfnmap) {
		if (get_user_pages_fast(addr, 1, 0, &page) != 1)
			return -EFAULT;
		pa = page_to_phys(page) + offset_in_page(addr);
	}

	if (inval)
		cvi_cache_invalidate_phys(pa, len);
	else
		cvi_cache_flush_phys(pa, len);

	if (!pfnmap)
		put_page(page);

	return 0;
}

static int cvi_ion_user_cache_op(unsigned long start, size_t size, bool inval)
{
	unsigned long addr = start;
	unsigned long end = start + size;
	int ret;

	if (end < start || !access_ok((void __user *)start, size))
		return -EFAULT;

	while (addr < end) {
		size_t len = min_t(unsigned long, end - addr,
				   PAGE_SIZE - offset_in_page(addr));

		ret = cvi_ion_user_page_cache_op(addr, len, inval);
		if (ret)
			return ret;
		addr += len;
	}

	return 0;
}

static int cvitek_get_heap_info(struct ion_device *dev, struct cvitek_heap_info *info)
{
	struct ion_heap *heap;
	int ret = -1;

	if (info->id >= dev->heap_cnt)
		return -EFAULT;

	info->total_size = 0;
	info->avail_size = 0;

	down_read(&dev->lock);
	list_for_each_entry(heap, &dev->heaps, node) {
		if (heap->id == info->id) {
			/* only carve-out heaps exist here */
			info->total_size = heap->total_size;
			info->avail_size =
				heap->total_size - heap->num_of_alloc_bytes;
			ret = 0;
			break;
		}
	}
	up_read(&dev->lock);

	return ret;
}

static long cvitek_ion_ioctl(struct ion_device *dev, unsigned int cmd, unsigned long arg)
{
	long ret = 0;

	switch (cmd) {
	case ION_IOC_CVITEK_FLUSH_RANGE:
	case ION_IOC_CVITEK_INVALIDATE_RANGE:
	{
		struct cvitek_cache_range data;
		int err;

		if (copy_from_user(&data, (void __user *)arg, sizeof(data)))
			return -EFAULT;

		if (IS_ERR(data.start)) {
			pr_err("fault addr %p, size %u!\n", data.start, data.size);
			return -EFAULT;
		}

		pr_debug("%s addr %p, size %u\n",
			 cmd == ION_IOC_CVITEK_FLUSH_RANGE ? "flush" : "invalidate",
			 data.start, data.size);

		/*
		 * As in the vendor code a range that cannot be resolved is
		 * reported in the log and not to the caller.
		 */
		err = cvi_ion_user_cache_op((unsigned long)data.start, data.size,
					    cmd == ION_IOC_CVITEK_INVALIDATE_RANGE);
		if (err)
			pr_err_ratelimited("cache op %u on user range %p + %u failed: %d\n",
					   cmd, data.start, data.size, err);
		break;
	}
	case ION_IOC_CVITEK_GET_HEAP_INFO:
	{
		struct cvitek_heap_info data;

		if (copy_from_user(&data, (void __user *)arg, sizeof(data)))
			return -EFAULT;

		if (cvitek_get_heap_info(dev, &data) == 0) {
			if (copy_to_user((void __user *)arg, &data, sizeof(data)))
				return -EFAULT;
		} else {
			return -EINVAL;
		}
		break;
	}
	case ION_IOC_CVITEK_FLUSH_PHY_RANGE:
	{
		struct cvitek_cache_range data;

		if (copy_from_user(&data, (void __user *)arg, sizeof(data)))
			return -EFAULT;

		pr_debug("flush addr %#llx, size %u\n", data.paddr, data.size);
		cvi_cache_flush_phys(data.paddr, data.size);
		break;
	}
	case ION_IOC_CVITEK_INVALIDATE_PHY_RANGE:
	{
		struct cvitek_cache_range data;

		if (copy_from_user(&data, (void __user *)arg, sizeof(data)))
			return -EFAULT;

		pr_debug("invalidate addr %#llx, size %u\n", data.paddr, data.size);
		cvi_cache_invalidate_phys(data.paddr, data.size);
		break;
	}
	default:
		pr_debug("cvitek_ion_ioctl fail cmd=%x\n", cmd);
		return -ENOTTY;
	}

	return ret;
}

static const struct ion_of_heap *cvi_ion_match_heap(struct device_node *np)
{
	int i;

	for (i = 0; cvi_ion_heap_list[i].name; i++)
		if (of_device_is_compatible(np, cvi_ion_heap_list[i].compat))
			return &cvi_ion_heap_list[i];

	return NULL;
}

/* Resolve the heap node's memory-region into base and size. */
static int cvi_ion_heap_region(struct device *dev, struct device_node *heap_np,
			       struct ion_platform_heap *heap)
{
	struct device_node *rnp;
	struct reserved_mem *rmem;
	struct resource res;
	int ret = 0;

	rnp = of_parse_phandle(heap_np, "memory-region", 0);
	if (!rnp) {
		dev_err(dev, "%pOF: no memory-region\n", heap_np);
		return -ENODEV;
	}

	if (of_property_read_bool(rnp, "no-map")) {
		dev_err(dev, "%pOF is no-map: the ION region must be in the linear mapping\n",
			rnp);
		ret = -EINVAL;
		goto out;
	}
	if (of_property_read_bool(rnp, "reusable") ||
	    of_device_is_compatible(rnp, "shared-dma-pool")) {
		dev_err(dev, "%pOF is a CMA/DMA pool, not a plain reserved region\n",
			rnp);
		ret = -EINVAL;
		goto out;
	}

	rmem = of_reserved_mem_lookup(rnp);
	if (rmem) {
		heap->base = rmem->base;
		heap->size = rmem->size;
	} else {
		/* a static region the kernel did not record: take its reg */
		ret = of_address_to_resource(rnp, 0, &res);
		if (ret) {
			dev_err(dev, "%pOF: reserved region not found\n", rnp);
			goto out;
		}
		heap->base = res.start;
		heap->size = resource_size(&res);
	}

	if (!heap->size || !PAGE_ALIGNED(heap->base) || !PAGE_ALIGNED(heap->size) ||
	    !pfn_valid(PHYS_PFN(heap->base)) ||
	    !pfn_valid(PHYS_PFN(heap->base + heap->size - 1))) {
		dev_err(dev, "%pOF: region %pa + %zx is not page aligned system memory\n",
			rnp, &heap->base, heap->size);
		ret = -EINVAL;
	}
out:
	of_node_put(rnp);
	return ret;
}

static int cvitek_ion_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct cvi_ion_dev *ipdev;
	struct device_node *node;
	int num_heaps, i = 0, er_count = 0;

	if (get_dma_ops(dev) || dev->dma_range_map || dev_is_dma_coherent(dev)) {
		dev_err(dev, "device is not direct mapped and non-coherent: no cache maintenance possible\n");
		return -EINVAL;
	}

	num_heaps = of_get_available_child_count(dev->of_node);
	if (!num_heaps)
		return -EINVAL;

	ipdev = devm_kzalloc(dev, sizeof(*ipdev), GFP_KERNEL);
	if (!ipdev)
		return -ENOMEM;

	ipdev->pl_heaps = devm_kcalloc(dev, num_heaps, sizeof(*ipdev->pl_heaps),
				       GFP_KERNEL);
	ipdev->heaps = devm_kcalloc(dev, num_heaps, sizeof(*ipdev->heaps),
				    GFP_KERNEL);
	if (!ipdev->pl_heaps || !ipdev->heaps)
		return -ENOMEM;

	cvi_cache_dev = dev;

	for_each_available_child_of_node(dev->of_node, node) {
		const struct ion_of_heap *match = cvi_ion_match_heap(node);
		struct ion_platform_heap *pl_heap = &ipdev->pl_heaps[i];
		struct ion_heap *heap;

		if (!match)
			continue;

		pl_heap->type = match->type;
		pl_heap->name = match->name;
		pl_heap->align = PAGE_SIZE;

		if (cvi_ion_heap_region(dev, node, pl_heap)) {
			er_count++;
			continue;
		}

		heap = ion_carveout_heap_create(pl_heap);
		if (IS_ERR(heap)) {
			er_count++;
			dev_err(dev, "ion %s create fail\n", pl_heap->name);
			continue;
		}

		ion_device_add_heap(heap);
		if (!ipdev->idev) {
			ipdev->idev = heap->dev;
			ipdev->idev->custom_ioctl = cvitek_ion_ioctl;
		}
		dev_info(dev, "[ion] add heap id %d, type %d, base %pa, size 0x%zx\n",
			 heap->id, heap->type, &pl_heap->base, pl_heap->size);
		ipdev->heaps[i++] = heap;
	}
	ipdev->nr = i;

	/* all heaps are created fail */
	if (!i) {
		cvi_cache_dev = NULL;
		return er_count ? -ENODEV : -EINVAL;
	}

	platform_set_drvdata(pdev, ipdev);
	return 0;
}

static const struct of_device_id cvitek_ion_match_table[] = {
	{.compatible = "cvitek,cvitek-ion"},
	{},
};
MODULE_DEVICE_TABLE(of, cvitek_ion_match_table);

/*
 * There is no remove: heaps cannot be taken back while buffers and other
 * modules use them (the 5.10 driver was built in). Unbinding is disabled
 * and the module has no exit function, so it cannot be unloaded.
 */
static struct platform_driver cvitek_ion_driver = {
	.probe = cvitek_ion_probe,
	.driver = {
		.name = "ion-cvitek",
		.of_match_table = cvitek_ion_match_table,
		.suppress_bind_attrs = true,
	},
};

static int __init cvitek_ion_module_init(void)
{
	int ret;

	ret = ion_device_create();
	if (ret)
		return ret;

	ret = platform_driver_register(&cvitek_ion_driver);
	if (ret)
		ion_device_destroy();

	return ret;
}
module_init(cvitek_ion_module_init);

MODULE_DESCRIPTION("ION allocator with carve-out heaps for Cvitek/Sophgo SoCs");
MODULE_LICENSE("GPL");
MODULE_IMPORT_NS("DMA_BUF");
