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
#include "ubdio_ubmem_hpa.h"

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
	enum ubdio_ubmem_state state;
	bool acquired;
	struct mem_uba resource;
	struct mutex mapping_lock;
	struct p2p_page_table *mapping;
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
		if (mem->state != UBDIO_UBMEM_ACTIVE)
			break;
		WRITE_ONCE(mem->state, UBDIO_UBMEM_REVOKING);
		/* No DMA users exist. Never impersonate the owner from a kworker. */
		if (mem->owner == task_tgid(current))
			err = release_resource(mem);
		else
			pr_warn("tag %llu revoked outside owner TGID; owner release is required\n", tag);
		if (err)
			pr_err("invalidate tag %llu release failed: %d\n", tag, err);
		/* Never wait on mapping_lock from the recycle callback stack.
		 * The owner drops the retained HAL reference on final release.
		 */
		break;
	}
	mutex_unlock(&resource_lock);
	return err;
}

static void pages_invalidated(void *tag)
{
	resource_invalidated((u64)(unsigned long)tag);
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
		if (mem->state != UBDIO_UBMEM_ACTIVE) {
			err = -ESTALE;
			goto unlock;
		}
		if (mem->users >= UINT_MAX - 1) {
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
	mem->state = UBDIO_UBMEM_ACTIVE;
	mutex_init(&mem->mapping_lock);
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
	if (mem->state != UBDIO_UBMEM_ACTIVE) {
		err = -ESTALE;
		goto unlock;
	}
	if (mem->owner != task_tgid(current)) {
		err = -EXDEV;
		goto unlock;
	}
	*out = (struct ubdio_ubmem_desc) {
		.provider_uba = mem->resource.uba,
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

static int mapping_get_ref(struct ubdio_ubmem *mem)
{
	int err = 0;

	mutex_lock(&resource_lock);
	if (mem->state != UBDIO_UBMEM_ACTIVE)
		err = -ESTALE;
	else if (mem->owner != task_tgid(current))
		err = -EXDEV;
	else if (mem->users >= UINT_MAX - 1)
		err = -EOVERFLOW;
	else
		mem->users++;
	mutex_unlock(&resource_lock);
	return err;
}

int ubdio_ubmem_get_span(struct ubdio_ubmem *mem, u64 offset, u64 size,
			struct ubdio_ubmem_span *out)
{
	struct ubdio_ubmem_span span;
	int err, release_err;

	if (!mem || !out)
		return -EINVAL;
	if (!size || offset >= mem->size || size > mem->size - offset)
		return -ERANGE;
	err = mapping_get_ref(mem);
	if (err)
		return err;
	/* Do not hold resource_lock while HAL waits on its recycle pipeline. */
	mutex_lock(&mem->mapping_lock);
	if (READ_ONCE(mem->state) != UBDIO_UBMEM_ACTIVE) {
		err = -ESTALE;
		goto unlock;
	}
	err = ubdio_hpa_query(&mem->mapping, mem->addr, mem->size,
			      pages_invalidated, (void *)(unsigned long)mem->tag,
			      offset, size, &span);
	mutex_lock(&resource_lock);
	if (mem->state != UBDIO_UBMEM_ACTIVE)
		err = -ESTALE;
	else if (!err)
		*out = span;
	mutex_unlock(&resource_lock);
unlock:
	mutex_unlock(&mem->mapping_lock);
	release_err = ubdio_ubmem_release(mem);
	return err ? err : release_err;
}
EXPORT_SYMBOL_GPL(ubdio_ubmem_get_span);

int ubdio_ubmem_begin_release(struct ubdio_ubmem *mem)
{
	int err;

	if (!mem)
		return -EINVAL;
	mutex_lock(&resource_lock);
	if (mem->owner != task_tgid(current))
		err = -EXDEV;
	else if (mem->users != 1)
		err = -EBUSY;
	else if (mem->state != UBDIO_UBMEM_ACTIVE)
		err = -ESTALE;
	else {
		WRITE_ONCE(mem->state, UBDIO_UBMEM_REVOKING);
		err = release_resource(mem);
		if (err)
			WRITE_ONCE(mem->state, UBDIO_UBMEM_ACTIVE);
	}
	mutex_unlock(&resource_lock);
	return err;
}
EXPORT_SYMBOL_GPL(ubdio_ubmem_begin_release);

int ubdio_ubmem_release(struct ubdio_ubmem *mem)
{
	int err = 0;

	if (!mem)
		return 0;
	mutex_lock(&resource_lock);
	if (mem->owner != task_tgid(current)) {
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
	/* Last reference excludes queries. Block reacquisition during put_pages. */
	WRITE_ONCE(mem->state, UBDIO_UBMEM_REVOKING);
	mutex_unlock(&resource_lock);
	err = ubdio_hpa_drop(&mem->mapping);
	if (err)
		return err;
	mutex_lock(&resource_lock);
	WRITE_ONCE(mem->state, UBDIO_UBMEM_REVOKED);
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
	ubdio_hpa_init();
	pr_info("Host resource service ready; Decoder HPA query is explicit, no DMA submission\n");
	return 0;
fail:
	release_symbols();
	return err;
}

static void __exit ubdio_ubmem_exit(void)
{
	WARN_ON(!list_empty(&resources));
	ubdio_hpa_exit();
	release_symbols();
}

module_init(ubdio_ubmem_init);
module_exit(ubdio_ubmem_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("UBDIO Host-kernel UBMEM resource acquisition service");
