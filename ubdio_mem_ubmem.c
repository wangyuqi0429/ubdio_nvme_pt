// SPDX-License-Identifier: GPL-2.0
#define pr_fmt(fmt) "ubdio_ubmem: " fmt

#include <linux/errno.h>
#include <linux/limits.h>
#include <linux/list.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/overflow.h>
#include <linux/pid.h>
#include <linux/sched/signal.h>
#include <linux/slab.h>
#include <ub/ubdevshm/ubdevshm.h>

#include "ubdio_mem_ubmem.h"

/*
 * Host resource service for the inspected 950DT provider. It is deliberately
 * separate from ubdio_mem_ops, whose spans currently feed raw NVMe SGLs.
 */
struct ubdio_ubmem {
	struct list_head node;
	struct pid *owner;
	u64 addr;
	u64 size;
	u64 tag;
	unsigned int users;
	bool invalidated;
	bool acquired;
	struct mem_uba resource;
};

static DEFINE_MUTEX(resource_lock);
static LIST_HEAD(resources);
/* Never reuse a tag: late callbacks must not select a newer resource. */
static u64 next_tag;

static typeof(ubdevshm_is_inited) *shm_is_inited;
static typeof(ubdevshm_check_version) *shm_check_version;
static typeof(ubdevshm_acquire_uba) *shm_acquire;
static typeof(ubdevshm_release_uba) *shm_release;

static int release_resource(struct ubdio_ubmem *mem)
{
	int err;

	if (!mem->acquired)
		return 0;
	err = shm_release(NULL, &mem->resource);
	if (!err)
		mem->acquired = false;
	return err;
}

static int resource_invalidated(u64 tag)
{
	struct ubdio_ubmem *mem;
	int err = 0;

	/* The inspected provider calls this outside its acquired-segment lock. */
	mutex_lock(&resource_lock);
	list_for_each_entry(mem, &resources, node) {
		if (mem->tag != tag)
			continue;
		mem->invalidated = true;
		/* No DMA users exist in this resource-only service. */
		err = release_resource(mem);
		if (err)
			pr_err("invalidate tag %llu release failed: %d\n", tag, err);
		break;
	}
	mutex_unlock(&resource_lock);
	return err;
}

int ubdio_ubmem_acquire(u64 addr, u64 size, struct ubdio_ubmem **out)
{
	union acquire_attr attr = { .value = 0 };
	struct mem_uva va = { .va = addr, .size = size };
	struct ubdio_ubmem *mem;
	u64 end;
	int err;

	if (!out)
		return -EINVAL;
	*out = NULL;
	if (!size)
		return -EINVAL;
	if (check_add_overflow(addr, size, &end))
		return -EOVERFLOW;
	if (!current->mm)
		return -EXDEV;

	mutex_lock(&resource_lock);
	list_for_each_entry(mem, &resources, node) {
		if (mem->owner != task_tgid(current) || mem->addr != addr || mem->size != size)
			continue;
		if (mem->invalidated) {
			err = -ESTALE;
			goto unlock;
		}
		if (mem->users == UINT_MAX) {
			err = -EOVERFLOW;
			goto unlock;
		}
		mem->users++;
		*out = mem;
		err = 0;
		goto unlock;
	}
	if (next_tag == U64_MAX) {
		err = -EOVERFLOW;
		goto unlock;
	}
	mem = kzalloc(sizeof(*mem), GFP_KERNEL);
	if (!mem) {
		err = -ENOMEM;
		goto unlock;
	}
	if (!try_module_get(THIS_MODULE)) {
		err = -ENODEV;
		goto free_mem;
	}
	mem->owner = get_pid(task_tgid(current));
	mem->addr = addr;
	mem->size = size;
	mem->tag = ++next_tag;
	mem->users = 1;
	va.invalidate_tag = mem->tag;
	attr.bs.require_pin = 0;
	attr.bs.require_invalidate = 1;
	/*
	 * This provider does not invoke invalidate inline from acquire. A racing
	 * recycle callback waits on resource_lock until the record is published.
	 */
	err = shm_acquire(NULL, &va, &attr, resource_invalidated, &mem->resource);
	if (err)
		goto put_owner;
	mem->acquired = true;
	list_add_tail(&mem->node, &resources);
	*out = mem;
	mutex_unlock(&resource_lock);
	return 0;

put_owner:
	put_pid(mem->owner);
	module_put(THIS_MODULE);
free_mem:
	kfree(mem);
unlock:
	mutex_unlock(&resource_lock);
	return err;
}
EXPORT_SYMBOL_GPL(ubdio_ubmem_acquire);

int ubdio_ubmem_query(struct ubdio_ubmem *mem, struct ubdio_ubmem_desc *out)
{
	int err = 0;

	if (!mem || !out)
		return -EINVAL;
	mutex_lock(&resource_lock);
	if (mem->invalidated) {
		err = -ESTALE;
		goto unlock;
	}
	if (mem->owner != task_tgid(current)) {
		err = -EXDEV;
		goto unlock;
	}
	*out = (struct ubdio_ubmem_desc) {
		.uba = mem->resource.uba,
		.size = mem->resource.size,
		.eid = mem->resource.eid.eid,
		.token_id = mem->resource.token_id,
		.readable = mem->resource.attr.bs.readable,
		.writeable = mem->resource.attr.bs.writeable,
		.executable = mem->resource.attr.bs.executable,
		.token_required = mem->resource.attr.bs.token_value_required,
	};
unlock:
	mutex_unlock(&resource_lock);
	return err;
}
EXPORT_SYMBOL_GPL(ubdio_ubmem_query);

int ubdio_ubmem_release(struct ubdio_ubmem *mem)
{
	int err = 0;

	if (!mem)
		return 0;
	mutex_lock(&resource_lock);
	if (mem->acquired && !mem->invalidated && mem->owner != task_tgid(current)) {
		err = -EXDEV;
		goto unlock;
	}
	if (mem->users > 1) {
		mem->users--;
		goto unlock;
	}
	err = release_resource(mem);
	if (err)
		goto unlock;
	list_del(&mem->node);
	put_pid(mem->owner);
	kfree(mem);
	module_put(THIS_MODULE);
unlock:
	mutex_unlock(&resource_lock);
	return err;
}
EXPORT_SYMBOL_GPL(ubdio_ubmem_release);

static void release_symbols(void)
{
	if (shm_release)
		symbol_put(ubdevshm_release_uba);
	if (shm_acquire)
		symbol_put(ubdevshm_acquire_uba);
	if (shm_check_version)
		symbol_put(ubdevshm_check_version);
	if (shm_is_inited)
		symbol_put(ubdevshm_is_inited);
}

static int __init ubdio_ubmem_init(void)
{
	int err = -ENODEV;

	shm_is_inited = symbol_get(ubdevshm_is_inited);
	shm_check_version = symbol_get(ubdevshm_check_version);
	shm_acquire = symbol_get(ubdevshm_acquire_uba);
	shm_release = symbol_get(ubdevshm_release_uba);
	if (!shm_is_inited || !shm_check_version || !shm_acquire || !shm_release)
		goto fail;
	if (!shm_is_inited())
		goto fail;
	err = shm_check_version(UBDEVSHM_VERSION_MAJOR, UBDEVSHM_VERSION_MINOR);
	if (err)
		goto fail;
	pr_info("Host resource service ready; CPU and NVMe mapping are not provided\n");
	return 0;
fail:
	release_symbols();
	return err;
}

static void __exit ubdio_ubmem_exit(void)
{
	WARN_ON(!list_empty(&resources));
	release_symbols();
}

module_init(ubdio_ubmem_init);
module_exit(ubdio_ubmem_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("UBDIO Host-kernel UBMEM resource acquisition service");
