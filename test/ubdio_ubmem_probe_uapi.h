/* SPDX-License-Identifier: GPL-2.0 WITH Linux-syscall-note */
#ifndef UBDIO_UBMEM_PROBE_UAPI_H
#define UBDIO_UBMEM_PROBE_UAPI_H
#include <linux/ioctl.h>
#include <linux/types.h>

/* Test-only ABI; no kernel pointer or provider handle crosses into userspace. */
struct ubdio_ubmem_probe_result {
	__u64 addr;
	__u64 size;
	union {
		__u64 provider_uba;
		__u64 uba;
	};
	__u64 resource_size;
	__u32 eid;
	__u32 token_id;
	__u32 permissions; /* bits 0..3: read/write/execute/token-required */
	__u32 reserved;
};
#define UBDIO_UBMEM_PROBE _IOWR('U', 0xe0, struct ubdio_ubmem_probe_result)

struct ubdio_ubmem_mapping_probe {
	__u64 addr;
	__u64 size;
	__u64 offset;
	__u64 bytes;
	__u64 provider_uba;
	__u64 hpa;
	__u64 span_bytes;
	__u32 page_size;
	__u32 eid;
	__u32 token_id;
	__u32 permissions;
	__u32 reserved[2];
};
#define UBDIO_UBMEM_MAPPING_PROBE _IOWR('U', 0xe1, struct ubdio_ubmem_mapping_probe)
#endif
