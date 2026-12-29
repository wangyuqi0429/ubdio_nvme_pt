KSRC ?= /lib/modules/$(shell uname -r)/build

# Kernel flavor that selects ubdio_compat.h: vanilla (default), velinux, ubuntu,
# openeuler or kylin. The flavor also applies to recursive module builds, so
# pass it on the command line or through the environment.
KERNEL_FLAVOR ?= vanilla
export KERNEL_FLAVOR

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

.PHONY: all mod mod_vanilla mod_velinux mod_ubuntu mod_openeuler mod_kylin lib binding clean test

all: mod lib

mod:
	$(MAKE) M=$(shell pwd) -C $(KSRC) modules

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

obj-m := ubdio_stub.o
obj-m += ubdio.o

ubdio-objs := ubdio_dev.o ubdio_topo.o ubdio_debugfs.o ubdio_mem.o

test:
	$(MAKE) -C test

clean:
	rm -rf *.o *.ko *.mod.c *.mod.o *.mod modules.* Module.* .*.ko.cmd .*.mod.o.cmd .*.o.cmd
	rm -rf .*.mod.cmd .tmp_versions/
	$(MAKE) -C file_ubdio clean
	$(MAKE) -C test clean
