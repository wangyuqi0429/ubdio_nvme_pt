/* SPDX-License-Identifier: GPL-2.0 */
#ifndef UBDIO_UBMEM_HPA_H
#define UBDIO_UBMEM_HPA_H

#include "ubdio_mem_ubmem.h"
struct p2p_page_table;
void ubdio_hpa_init(void);
void ubdio_hpa_exit(void);
int ubdio_hpa_drop(struct p2p_page_table **slot);
int ubdio_hpa_query(struct p2p_page_table **slot, u64 addr, u64 size,
		    void (*invalidate)(void *), void *tag, u64 offset, u64 bytes,
		    struct ubdio_ubmem_span *out);
#endif
