KSRC ?= /lib/modules/$(shell uname -r)/build

# Kernel flavor that selects ubdio_compat.h: vanilla (default), velinux, ubuntu,
# openeuler or kylin. The flavor also applies to recursive module builds, so
# pass it on the command line or through the environment.
KERNEL_FLAVOR ?= vanilla
export KERNEL_FLAVOR

UBDIO_CORE ?= $(if $(filter mod_ubmem,$(MAKECMDGOALS)),0,1)
export UBDIO_CORE
ifeq ($(UBDIO_CORE),1)
obj-m += ubdio.o
else ifneq ($(UBDIO_CORE),0)
$(error UBDIO_CORE must be 0 or 1)
endif

# Optional Host-kernel UBMEM resource service. Requires the target kernel's
# <ub/ubdevshm/ubdevshm.h>; does not change the NVMe memory backend.
UBDIO_UBMEM ?= $(if $(filter mod_ubmem,$(MAKECMDGOALS)),1,0)
export UBDIO_UBMEM
ifeq ($(UBDIO_UBMEM),1)
obj-m += ubdio_ubmem.o
ubdio_ubmem-objs := ubdio_mem_ubmem.o ubdio_ubmem_hpa.o
else ifneq ($(UBDIO_UBMEM),0)
$(error UBDIO_UBMEM must be 0 or 1)
endif

# Test-only real-provider probe, invoked in the HBM owner's process.
UBDIO_UBMEM_PROBE ?= 0
export UBDIO_UBMEM_PROBE
ifeq ($(UBDIO_UBMEM_PROBE),1)
ifneq ($(UBDIO_UBMEM),1)
$(error UBDIO_UBMEM_PROBE=1 requires UBDIO_UBMEM=1)
endif
obj-m += ubdio_ubmem_probe.o
ubdio_ubmem_probe-objs := test/ubdio_ubmem_probe_kmod.o
else ifneq ($(UBDIO_UBMEM_PROBE),0)
$(error UBDIO_UBMEM_PROBE must be 0 or 1)
endif

ifeq ($(KERNEL_FLAVOR),vanilla)
# Vanilla default: no compat flavor macro.
else ifeq ($(KERNEL_FLAVOR),velinux)
ccflags-y += -DUBDIO_COMPAT_VELINUX
else ifeq ($(KERNEL_FLAVOR),ubuntu)
ccflags-y += -DUBDIO_COMPAT_UBUNTU
else ifeq ($(KERNEL_FLAVOR),openeuler)
ccflags-y += -DUBDIO_COMPAT_OPENEULER
else ifeq ($(KERNEL_FLAVOR),kylin)
ccflags-y += -DUBDIO_COMPAT_KYLIN
else
$(error unknown KERNEL_FLAVOR "$(KERNEL_FLAVOR)", expected vanilla, velinux, ubuntu, openeuler or kylin)
endif

.PHONY: all mod mod_ubmem mod_vanilla mod_velinux mod_ubuntu mod_openeuler mod_kylin lib binding clean test

all: mod lib

mod:
	$(MAKE) M=$(shell pwd) -C $(KSRC) modules

# Build the Host resource layer independently of the patched NVMe core.
mod_ubmem:
	$(MAKE) M=$(shell pwd) -C $(KSRC) UBDIO_CORE=0 UBDIO_UBMEM=1 modules

mod_vanilla:
	$(MAKE) mod KERNEL_FLAVOR=vanilla

mod_velinux:
	$(MAKE) mod KERNEL_FLAVOR=velinux

mod_ubuntu:
	$(MAKE) mod KERNEL_FLAVOR=ubuntu

mod_openeuler:
	$(MAKE) mod KERNEL_FLAVOR=openeuler

mod_kylin:
	$(MAKE) mod KERNEL_FLAVOR=kylin

lib:
	$(MAKE) -C file_ubdio

binding:
	$(MAKE) -C file_ubdio binding

ubdio-objs := ubdio_dev.o ubdio_topo.o ubdio_debugfs.o ubdio_mem.o ubdio_mem_cann.o

test:
	$(MAKE) -C test

clean:
	rm -rf *.o *.ko *.mod.c *.mod.o *.mod modules.* Module.* .*.ko.cmd .*.mod.o.cmd .*.o.cmd
	rm -rf .*.mod.cmd .tmp_versions/
	$(MAKE) -C file_ubdio clean
	$(MAKE) -C test clean
