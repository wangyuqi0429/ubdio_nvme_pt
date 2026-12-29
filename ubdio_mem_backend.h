/* SPDX-License-Identifier: GPL-2.0 */
#ifndef UBDIO_MEM_BACKEND_H_
#define UBDIO_MEM_BACKEND_H_

#include "ubdio_mem.h"

/*
 * Private to the memory implementation; I/O code only sees opaque handles.
 * All operations are required. The generic layer validates query ranges.
 * Successful pin returns an embedded base; the generic layer sets ops/size.
 */
struct ubdio_mem_ops {
	int (*init)(void);
	void (*exit)(void);
	int (*pin)(u64 addr, u64 size, struct ubdio_mem **mem_out);
	int (*unpin)(struct ubdio_mem *mem);
	int (*get_span)(const struct ubdio_mem *mem, u64 offset, u64 size,
			u64 *addr_out, u64 *size_out);
	int (*max_spans)(const struct ubdio_mem *mem, u64 offset, u64 size,
			 u32 *count_out);
	void (*get_info)(const struct ubdio_mem *mem, struct ubdio_mem_info *info);
};

struct ubdio_mem {
	const struct ubdio_mem_ops *ops;
	u64 size;
};

extern const struct ubdio_mem_ops ubdio_cann_mem_ops;

#endif
