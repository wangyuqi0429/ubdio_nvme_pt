/* SPDX-License-Identifier: GPL-2.0 */
#ifndef UBDIO_MEM_UBMEM_H_
#define UBDIO_MEM_UBMEM_H_

#include <linux/types.h>

struct ubdio_ubmem;

/* Host-kernel resource description, NOT a CPU pointer or NVMe DMA address. */
struct ubdio_ubmem_desc {
	u64 uba;
	u64 size;
	u32 eid;
	u32 token_id;
	bool readable;
	bool writeable;
	bool executable;
	bool token_required;
};

/*
 * These operations sleep. Acquire runs in the HBM owner's process context,
 * after its Ascend provider registered the range. Each successful acquire
 * owns one reference, including duplicate requests for the same range.
 *
 * Query returns a snapshot, not a memory-validity guarantee for DMA. This
 * interface intentionally cannot be used to submit I/O or map a CPU VA.
 * Release of a live resource must run in the acquiring TGID. On error the
 * caller retains its reference and must retry in the correct context.
 * Provider invalidation retires the underlying UBA; query then returns
 * -ESTALE, but callers must still release their handle references.
 *
 * Clients must serialize final release with freeing the underlying HBM and
 * with provider teardown. In particular they must not unload this service
 * concurrently with provider callback dispatch. Forced unload is unsupported.
 */
int ubdio_ubmem_acquire(u64 addr, u64 size, struct ubdio_ubmem **out);
int ubdio_ubmem_query(struct ubdio_ubmem *mem, struct ubdio_ubmem_desc *out);
int ubdio_ubmem_release(struct ubdio_ubmem *mem);

#endif
