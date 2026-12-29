// SPDX-License-Identifier: GPL-2.0
#define pr_fmt(fmt) "ubdio: " fmt

#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/log2.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/overflow.h>
#include <linux/slab.h>

#include "ubdio_cann_abi.h"
#include "ubdio_mem_backend.h"

#define UBDIO_CANN_MIN_PAGE_SIZE (4U << 10)
#define UBDIO_CANN_SECTOR_SIZE 512U

struct ubdio_cann_mem {
	struct ubdio_mem mem;
	struct p2p_page_table *page_table;
	u64 addr;
	u64 aligned_addr;
	u32 page_size;
	u32 page_shift;
};

static typeof(hal_kernel_p2p_get_pages) *get_pages;
static typeof(hal_kernel_p2p_put_pages) *put_pages;

static int cann_init(void)
{
	get_pages = symbol_get(hal_kernel_p2p_get_pages);
	if (!get_pages) {
		pr_err("required symbol hal_kernel_p2p_get_pages is unavailable\n");
		return -ENODEV;
	}
	put_pages = symbol_get(hal_kernel_p2p_put_pages);
	if (!put_pages) {
		pr_err("required symbol hal_kernel_p2p_put_pages is unavailable\n");
		symbol_put(hal_kernel_p2p_get_pages);
		get_pages = NULL;
		return -ENODEV;
	}
	return 0;
}

static void cann_exit(void)
{
	symbol_put(hal_kernel_p2p_put_pages);
	symbol_put(hal_kernel_p2p_get_pages);
	put_pages = NULL;
	get_pages = NULL;
}

static void cann_free_callback(void *data)
{
	/* Preserve the existing contract; active memory revocation is not added. */
	(void)data;
}

static int cann_pin(u64 addr, u64 size, struct ubdio_mem **mem_out)
{
	struct p2p_page_table *table = NULL;
	struct ubdio_cann_mem *mem;
	u64 get_addr, get_end, aligned_addr, aligned_end;
	u64 end = addr + size; /* Checked by the public entry point. */
	u64 page_num, i;
	int err;

	get_addr = round_down(addr, (u64)PAGE_SIZE);
	if (check_add_overflow(end, (u64)PAGE_SIZE - 1, &get_end))
		return -EOVERFLOW;
	get_end = round_down(get_end, (u64)PAGE_SIZE);
	err = get_pages(get_addr, get_end - get_addr, cann_free_callback, NULL, &table);
	if (err) {
		pr_err("get page table addr 0x%llx size 0x%llx err %d\n",
		       get_addr, get_end - get_addr, err);
		return err;
	}
	if (!table || table->version != P2P_GET_PAGE_VERSION || !table->pages_info ||
	    table->page_size < UBDIO_CANN_MIN_PAGE_SIZE || table->page_size > U32_MAX ||
	    !is_power_of_2(table->page_size)) {
		pr_err("invalid page table version %u page_size 0x%llx\n",
		       table ? table->version : 0, table ? table->page_size : 0);
		err = -EINVAL;
		goto put_table;
	}
	aligned_addr = round_down(addr, table->page_size);
	if (check_add_overflow(end, table->page_size - 1, &aligned_end)) {
		err = -EOVERFLOW;
		goto put_table;
	}
	aligned_end = round_down(aligned_end, table->page_size);
	page_num = (aligned_end - aligned_addr) / table->page_size;
	if (!page_num || page_num > U32_MAX || table->page_num != page_num) {
		pr_err("invalid page table page_num %llu expected %llu\n",
		       table->page_num, page_num);
		err = -EINVAL;
		goto put_table;
	}
	/* Validate once at pin time; registered lookups never fetch pages again. */
	for (i = 0; i < page_num; i++) {
		if (table->pages_info[i].pa & (UBDIO_CANN_SECTOR_SIZE - 1)) {
			pr_err("unaligned PA 0x%llx at page %llu for addr 0x%llx\n",
			       table->pages_info[i].pa, i, addr);
			err = -EINVAL;
			goto put_table;
		}
	}
	mem = kzalloc(sizeof(*mem), GFP_KERNEL);
	if (!mem) {
		err = -ENOMEM;
		goto put_table;
	}
	mem->page_table = table;
	mem->addr = addr;
	mem->aligned_addr = aligned_addr;
	mem->page_size = (u32)table->page_size;
	mem->page_shift = ilog2(mem->page_size);
	pr_debug("pinned VA 0x%llx+0x%llx ver %u page_num %llu page_size 0x%llx\n",
		 addr, size, table->version, page_num, table->page_size);
	*mem_out = &mem->mem;
	return 0;

put_table:
	if (table)
		put_pages(table);
	return err;
}

static int cann_unpin(struct ubdio_mem *base)
{
	struct ubdio_cann_mem *mem = container_of(base, struct ubdio_cann_mem, mem);
	int err = put_pages(mem->page_table);

	kfree(mem);
	return err;
}

static int cann_get_span(const struct ubdio_mem *base, u64 offset, u64 size,
			 u64 *addr_out, u64 *size_out)
{
	const struct ubdio_cann_mem *mem = container_of(base, struct ubdio_cann_mem, mem);
	u64 relative = mem->addr - mem->aligned_addr + offset;
	u64 page_index = relative >> mem->page_shift;
	u32 page_offset = relative & (mem->page_size - 1);
	u64 addr;

	if (check_add_overflow(mem->page_table->pages_info[page_index].pa,
			       (u64)page_offset, &addr))
		return -EOVERFLOW;
	*addr_out = addr;
	*size_out = min_t(u64, size, mem->page_size - page_offset);
	return 0;
}

static int cann_max_spans(const struct ubdio_mem *base, u64 offset, u64 size,
			  u32 *count_out)
{
	const struct ubdio_cann_mem *mem = container_of(base, struct ubdio_cann_mem, mem);
	u64 relative = mem->addr - mem->aligned_addr + offset;
	u64 first = relative >> mem->page_shift;
	u64 last = (relative + size - 1) >> mem->page_shift;

	*count_out = (u32)(last - first + 1);
	return 0;
}

static void cann_get_info(const struct ubdio_mem *base, struct ubdio_mem_info *info)
{
	const struct ubdio_cann_mem *mem = container_of(base, struct ubdio_cann_mem, mem);

	info->aligned_addr = mem->aligned_addr;
	info->page_size = mem->page_size;
}

const struct ubdio_mem_ops ubdio_cann_mem_ops = {
	.init = cann_init,
	.exit = cann_exit,
	.pin = cann_pin,
	.unpin = cann_unpin,
	.get_span = cann_get_span,
	.max_spans = cann_max_spans,
	.get_info = cann_get_info,
};
