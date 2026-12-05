# ION allocator (carve-out heaps only), carried out of the vendor 5.10
# kernel tree (drivers/staging/android/ion) for kernels that no longer
# have it. Build it first: every other module takes its symbols from here.
include $(PWD)/../Makefile.interdrv.param

ifneq ($(KERNELRELEASE),)
obj-m += cvi_ion.o
cvi_ion-y := ion.o ion_heap.o ion_carveout_heap.o \
	cvitek/cvitek_ion.o cvitek/cvitek_ion_alloc.o cvitek/cvitek_ion_debugfs.o

ccflags-y += -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare
else
all:
	$(MAKE) ARCH=$(ARCH) -C $(KERNEL_DIR) M=$(PWD) modules

clean:
	@rm -f *.o .*.cmd modules.order Module.symvers *.ko *.mod.c
	@rm -rf .tmp_versions
	@find . -name \*.o* -type f -delete
endif
