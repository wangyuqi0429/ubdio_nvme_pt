/* SPDX-License-Identifier: GPL-2.0 */
#ifndef UBDIO_MEM_H_
#define UBDIO_MEM_H_

#include <linux/types.h>

struct ubdio_mem;

/* Diagnostic metadata only; callers must not use it to translate addresses. */
struct ubdio_mem_info {
	u64 aligned_addr;
	u32 page_size;
};

/*
 * Pin/unpin may sleep. A successful pin returns one owned handle; unpin
 * consumes it even if the backend reports a release error. The caller keeps
 * the handle alive until all I/O and readers using it have finished.
 */
int ubdio_mem_pin(u64 addr, u64 size, struct ubdio_mem **mem_out);
int ubdio_mem_unpin(struct ubdio_mem *mem);

/*
 * Queries do not allocate, sleep or pin again. Offsets are relative to the
 * exact range passed to pin, not to the backend's aligned allocation.
 * get_span returns one nonempty contiguous peer-address span, at most size
 * bytes. These are the current backend's peer addresses, not a new mapping
 * for an arbitrary DMA device.
 */
int ubdio_mem_get_span(const struct ubdio_mem *mem, u64 offset, u64 size,
		       u64 *addr_out, u64 *size_out);
/* Upper bound on get_span calls needed to walk this exact subrange. */
int ubdio_mem_max_spans(const struct ubdio_mem *mem, u64 offset, u64 size,
			u32 *count_out);
int ubdio_mem_get_info(const struct ubdio_mem *mem, struct ubdio_mem_info *info);

int ubdio_mem_init(void);
/* All handles and deferred memory-release work must be gone before exit. */
void ubdio_mem_exit(void);

#endif
