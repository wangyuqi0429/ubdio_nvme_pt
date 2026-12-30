// SPDX-License-Identifier: GPL-2.0
#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/log2.h>
#include <linux/module.h>
#include <linux/overflow.h>

#include "ubdio_cann_abi.h"
#include "ubdio_ubmem_hpa.h"

static typeof(hal_kernel_p2p_get_pages) *get_pages;
static typeof(hal_kernel_p2p_put_pages) *put_pages;

void ubdio_hpa_init(void)
{
	get_pages = symbol_get(hal_kernel_p2p_get_pages);
	put_pages = symbol_get(hal_kernel_p2p_put_pages);
	if (!get_pages || !put_pages) {
		ubdio_hpa_exit();
		pr_info("ubdio_ubmem: HAL page queries unavailable, provider queries only\n");
	}
}

void ubdio_hpa_exit(void)
{
	if (put_pages)
		symbol_put(hal_kernel_p2p_put_pages);
	if (get_pages)
		symbol_put(hal_kernel_p2p_get_pages);
	put_pages = NULL;
	get_pages = NULL;
}

int ubdio_hpa_drop(struct p2p_page_table **slot)
{
	int err;

	if (!*slot)
		return 0;
	err = put_pages(*slot);
	if (!err)
		*slot = NULL;
	return err;
}

/* Caller serializes queries and validates offset/bytes against the resource. */
int ubdio_hpa_query(struct p2p_page_table **slot, u64 addr, u64 size,
		    void (*invalidate)(void *), void *tag, u64 offset, u64 bytes,
		    struct ubdio_ubmem_span *out)
{
	struct p2p_page_table *table = NULL;
	u64 covered, index, in_page, hpa, length, end;
	int err;

	if (!get_pages)
		return -EOPNOTSUPP;
	/* HAL does not expose Decoder update_cnt. Never reuse a previous PA. */
	err = ubdio_hpa_drop(slot);
	if (err)
		return err;
	/* Never expand the mapping outside the provider-authorized range. */
	err = get_pages(addr, size, invalidate, tag, &table);
	if (err)
		return err;
	*slot = table;
	if (!table || !table->pages_info || table->version != P2P_GET_PAGE_VERSION ||
	    table->page_size < (4U << 10) || table->page_size > U32_MAX ||
	    !is_power_of_2(table->page_size) ||
	    check_mul_overflow(table->page_num, table->page_size, &covered) ||
	    covered != size)
		return -EINVAL;

	index = offset / table->page_size;
	in_page = offset % table->page_size;
	length = min(bytes, table->page_size - in_page);
	if (check_add_overflow(table->pages_info[index].pa, in_page, &hpa) ||
	    check_add_overflow(hpa, length, &end))
		return -EOVERFLOW;
	*out = (struct ubdio_ubmem_span) {
		.hpa = hpa, .size = length, .page_size = table->page_size,
	};
	return 0;
}
