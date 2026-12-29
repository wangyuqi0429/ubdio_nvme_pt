/* SPDX-License-Identifier: GPL-2.0 WITH Linux-syscall-note */
#ifndef UBDIO_UBMEM_PROBE_UAPI_H
#define UBDIO_UBMEM_PROBE_UAPI_H
#include <linux/ioctl.h>
#include <linux/types.h>

/* Test-only ABI; no kernel pointer or provider handle crosses into userspace. */
struct ubdio_ubmem_probe_result {
	__u64 addr;
	__u64 size;
	__u64 uba;
	__u64 resource_size;
	__u32 eid;
	__u32 token_id;
	__u32 permissions; /* bits 0..3: read/write/execute/token-required */
	__u32 reserved;
};
#define UBDIO_UBMEM_PROBE _IOWR('U', 0xe0, struct ubdio_ubmem_probe_result)
#endif
