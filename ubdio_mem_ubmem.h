/* SPDX-License-Identifier: GPL-2.0 */
#ifndef UBDIO_MEM_UBMEM_H_
#define UBDIO_MEM_UBMEM_H_

#include <linux/types.h>

struct ubdio_ubmem;

/* Host-kernel resource description, NOT a CPU pointer or NVMe DMA address. */
struct ubdio_ubmem_desc {
	/* Original provider VA. Neither field is a Decoder or SGL address. */
	union {
		u64 provider_uba;
		u64 uba; /* Original resource API spelling. */
	};
	u64 size;
	u32 eid;
	u32 token_id;
	bool readable;
	bool writeable;
	bool executable;
	bool token_required;
};

enum ubdio_ubmem_state {
	UBDIO_UBMEM_ACTIVE,
	UBDIO_UBMEM_REVOKING,
	UBDIO_UBMEM_REVOKED,
};

/* Diagnostic snapshot for a UB-connected 950DT, never an NVMe IOVA. */
struct ubdio_ubmem_span {
	u64 hpa;
	u64 size;
	u32 page_size;
};

/*
 * These operations sleep. Acquire runs in the HBM owner's process context,
 * after its Ascend provider registered the range. Each successful acquire
 * owns one reference, including duplicate requests for the same range.
 *
 * Query returns a snapshot, not a memory-validity guarantee for DMA. This
 * interface intentionally cannot be used to submit I/O or map a CPU VA.
 * Release must run in the acquiring TGID, including after revocation. On error the
 * caller retains its reference and must retry in the correct context.
 * Provider invalidation rejects queries with -ESTALE. The owner must release
 * all handle references to retire the HAL mapping and any pending UBA record.
 *
 * Clients must serialize final release with freeing the underlying HBM and
 * with provider teardown. In particular they must not unload this service
 * concurrently with provider callback dispatch. Forced unload is unsupported.
 */
int ubdio_ubmem_acquire(u64 addr, u64 size, struct ubdio_ubmem **out);
int ubdio_ubmem_query(struct ubdio_ubmem *mem, struct ubdio_ubmem_desc *out);
int ubdio_ubmem_release(struct ubdio_ubmem *mem);
/*
 * Optional two-phase teardown for the segment owner: with one reference,
 * release provider access and reject queries, but retain the HAL mapping.
 * Caller can then unregister its segment before the final release unmaps.
 * The service never unregisters another provider's segment itself.
 */
int ubdio_ubmem_begin_release(struct ubdio_ubmem *mem);

/*
 * Query the registered device VA range through the existing HAL in the owner
 * TGID. Offset is relative to the allocation. Each call replaces the previous
 * page table. Do not retain spans across calls or use them for DMA.
 */
int ubdio_ubmem_get_span(struct ubdio_ubmem *mem, u64 offset, u64 size,
			struct ubdio_ubmem_span *out);

#endif
