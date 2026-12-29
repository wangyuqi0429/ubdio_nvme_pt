// SPDX-License-Identifier: GPL-2.0
#include <linux/errno.h>
#include <linux/overflow.h>

#include "ubdio_mem_backend.h"

/* Stage one retains the existing backend; there is no runtime switching. */
static const struct ubdio_mem_ops *const backend = &ubdio_cann_mem_ops;
static bool backend_ready;

int ubdio_mem_init(void)
{
	int err = backend->init();

	if (!err)
		backend_ready = true;
	return err;
}

void ubdio_mem_exit(void)
{
	if (backend_ready) {
		backend->exit();
		backend_ready = false;
	}
}

int ubdio_mem_pin(u64 addr, u64 size, struct ubdio_mem **mem_out)
{
	struct ubdio_mem *mem;
	u64 end;
	int err;

	if (!mem_out)
		return -EINVAL;
	*mem_out = NULL;
	if (!size)
		return -EINVAL;
	if (check_add_overflow(addr, size, &end))
		return -EOVERFLOW;
	if (!backend_ready)
		return -ENODEV;
	err = backend->pin(addr, size, &mem);
	if (err)
		return err;
	mem->ops = backend;
	mem->size = size;
	*mem_out = mem;
	return 0;
}

int ubdio_mem_unpin(struct ubdio_mem *mem)
{
	return mem ? mem->ops->unpin(mem) : 0;
}

static int ubdio_mem_check_range(const struct ubdio_mem *mem, u64 offset, u64 size)
{
	if (!mem || !size)
		return -EINVAL;
	if (offset >= mem->size || size > mem->size - offset)
		return -ERANGE;
	return 0;
}

int ubdio_mem_get_span(const struct ubdio_mem *mem, u64 offset, u64 size,
		       u64 *addr_out, u64 *size_out)
{
	u64 addr, length, end;
	int err;

	if (!addr_out || !size_out)
		return -EINVAL;
	err = ubdio_mem_check_range(mem, offset, size);
	if (err)
		return err;
	err = mem->ops->get_span(mem, offset, size, &addr, &length);
	if (err)
		return err;
	if (!length || length > size)
		return -EINVAL;
	if (check_add_overflow(addr, length, &end))
		return -EOVERFLOW;
	*addr_out = addr;
	*size_out = length;
	return 0;
}

int ubdio_mem_max_spans(const struct ubdio_mem *mem, u64 offset, u64 size,
			u32 *count_out)
{
	u32 count;
	int err;

	if (!count_out)
		return -EINVAL;
	err = ubdio_mem_check_range(mem, offset, size);
	if (err)
		return err;
	err = mem->ops->max_spans(mem, offset, size, &count);
	if (err)
		return err;
	if (!count)
		return -EINVAL;
	*count_out = count;
	return 0;
}

int ubdio_mem_get_info(const struct ubdio_mem *mem, struct ubdio_mem_info *info)
{
	if (!mem || !info)
		return -EINVAL;
	mem->ops->get_info(mem, info);
	return 0;
}
