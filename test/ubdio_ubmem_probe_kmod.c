// SPDX-License-Identifier: GPL-2.0
/* One real-provider round trip, invoked by the process owning registered HBM. */
#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/uaccess.h>

#include "../ubdio_mem_ubmem.h"
#include "ubdio_ubmem_probe_uapi.h"

static long mapping_probe(void __user *user)
{
	struct ubdio_ubmem_mapping_probe result;
	struct ubdio_ubmem *mem;
	struct ubdio_ubmem_desc provider;
	struct ubdio_ubmem_span span;
	int err, release_err;

	if (copy_from_user(&result, user, sizeof(result)))
		return -EFAULT;
	if (result.reserved[0] || result.reserved[1])
		return -EINVAL;
	err = ubdio_ubmem_acquire(result.addr, result.size, &mem);
	if (err)
		return err;
	err = ubdio_ubmem_query(mem, &provider);
	if (err)
		goto release;
	err = ubdio_ubmem_get_span(mem, result.offset, result.bytes, &span);
	if (err)
		goto release;
	result.provider_uba = provider.provider_uba;
	result.hpa = span.hpa;
	result.span_bytes = span.size;
	result.page_size = span.page_size;
	result.eid = provider.eid;
	result.token_id = provider.token_id;
	result.permissions = provider.readable | (provider.writeable << 1) |
		(provider.executable << 2) | (provider.token_required << 3);
release:
	release_err = ubdio_ubmem_release(mem);
	if (release_err) {
		pr_err("ubdio_ubmem_probe: mapping release retained reference: %d\n", release_err);
		return release_err;
	}
	if (err)
		return err;
	/* Diagnostic snapshot only: the mapping has already been released. */
	return copy_to_user(user, &result, sizeof(result)) ? -EFAULT : 0;
}

static long probe_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	struct ubdio_ubmem_probe_result result;
	struct ubdio_ubmem *first = NULL, *second = NULL;
	struct ubdio_ubmem_desc desc, duplicate;
	void __user *user = (void __user *)arg;
	int err, release_err;

	if (cmd == UBDIO_UBMEM_MAPPING_PROBE)
		return mapping_probe(user);
	if (cmd != UBDIO_UBMEM_PROBE)
		return -ENOTTY;
	if (copy_from_user(&result, user, sizeof(result)))
		return -EFAULT;
	if (result.reserved)
		return -EINVAL;
	err = ubdio_ubmem_acquire(result.addr, result.size, &first);
	if (err)
		return err;
	err = ubdio_ubmem_acquire(result.addr, result.size, &second);
	if (err)
		goto release;
	if (first != second) {
		err = -EIO;
		goto release;
	}
	err = ubdio_ubmem_query(first, &desc);
	if (err)
		goto release;
	err = ubdio_ubmem_query(second, &duplicate);
	if (err)
		goto release;
	if (desc.provider_uba != duplicate.provider_uba || desc.size != duplicate.size ||
	    desc.eid != duplicate.eid || desc.token_id != duplicate.token_id ||
	    desc.size != result.size) {
		err = -EIO;
		goto release;
	}
	err = ubdio_ubmem_release(second);
	if (err)
		goto release;
	second = NULL;
	/* Dropping a duplicate reference must not retire the shared UBA. */
	err = ubdio_ubmem_query(first, &duplicate);
	if (err)
		goto release;
	result.provider_uba = desc.provider_uba;
	result.resource_size = desc.size;
	result.eid = desc.eid;
	result.token_id = desc.token_id;
	result.permissions = desc.readable | (desc.writeable << 1) |
		(desc.executable << 2) | (desc.token_required << 3);
release:
	release_err = ubdio_ubmem_release(second);
	if (release_err)
		err = release_err;
	release_err = ubdio_ubmem_release(first);
	if (release_err)
		err = release_err;
	if (release_err)
		pr_err("ubdio_ubmem_probe: release failed; resource reference retained: %d\n",
		       release_err);
	if (err)
		return err;
	return copy_to_user(user, &result, sizeof(result)) ? -EFAULT : 0;
}

static const struct file_operations probe_fops = {
	.owner = THIS_MODULE,
	.unlocked_ioctl = probe_ioctl,
	.llseek = no_llseek,
};

static struct miscdevice probe_device = {
	.minor = MISC_DYNAMIC_MINOR,
	.name = "ubdio_ubmem_probe",
	.fops = &probe_fops,
	.mode = 0600,
};

static int __init probe_init(void)
{
	return misc_register(&probe_device);
}

static void __exit probe_exit(void)
{
	misc_deregister(&probe_device);
}

module_init(probe_init);
module_exit(probe_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("UBDIO real UBMEM acquire/query/duplicate/release probe");
