#ifndef UBDIO_MEM_H_
#define UBDIO_MEM_H_

#include "ubdio_cann_abi.h"

int ubdio_mem_get_pages(u64 addr, u64 size, void (*free_callback)(void *data), void *data,
		      struct p2p_page_table **page_table);
int ubdio_mem_put_pages(struct p2p_page_table *page_table);

int ubdio_mem_init(void);
void ubdio_mem_exit(void);

#endif
