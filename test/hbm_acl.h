/*
 * Optional Ascend ACL helpers for physical-machine HBM buffers.
 * Resolved at runtime via dlopen("libascendcl.so") so the benches still
 * build on VMs without the Ascend toolkit.
 */
#ifndef UBDIO_HBM_ACL_H
#define UBDIO_HBM_ACL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Match aclrtMemMallocPolicy in CANN acl_rt.h */
enum ubdio_acl_malloc_policy {
	UBDIO_ACL_MEM_MALLOC_HUGE_FIRST = 0,
	UBDIO_ACL_MEM_MALLOC_HUGE_ONLY = 1,
	UBDIO_ACL_MEM_MALLOC_NORMAL_ONLY = 2,
	UBDIO_ACL_MEM_MALLOC_HUGE_FIRST_UBDIO = 3,
	UBDIO_ACL_MEM_MALLOC_HUGE_ONLY_UBDIO = 4,
};

struct ubdio_hbm_buf {
	void *addr;
	size_t size;
	int device_id;
	bool active;
};

/*
 * A group of independently allocated device buffers on one device. Each
 * buffer is a separate aclrtMalloc() call, so the VAs are separate ranges
 * unless the allocator happens to place them next to each other.
 */
struct ubdio_hbm_set {
	void **addrs;			/* nr entries, owned by the set */
	size_t size;			/* bytes per buffer */
	unsigned int nr;		/* buffer count */
	int device_id;
	bool active;
};

/* Returns 0 on success, negative errno-style or positive ACL error. */
int ubdio_hbm_alloc(struct ubdio_hbm_buf *buf, int device_id, size_t size,
		  int malloc_policy);
/* A null or empty ACL path uses the default loader search. */
int ubdio_hbm_alloc_with_acl(struct ubdio_hbm_buf *buf, int device_id, size_t size,
			   int malloc_policy, const char *acl_path);
void ubdio_hbm_free(struct ubdio_hbm_buf *buf);

/*
 * Allocate @nr separate buffers of @size bytes each. The whole set shares one
 * ACL lifecycle, so do not mix it with ubdio_hbm_alloc() in the same process.
 * On failure the partially allocated set is released and all addresses are
 * NULL. Free with ubdio_hbm_free_set().
 */
int ubdio_hbm_alloc_set(struct ubdio_hbm_set *set, int device_id, size_t size,
		      unsigned int nr, int malloc_policy);
void ubdio_hbm_free_set(struct ubdio_hbm_set *set);

/*
 * Copy @n bytes from device HBM (@device) into host (@host).
 * Requires an active ubdio_hbm_alloc on the same device (set_device still in effect).
 */
int ubdio_hbm_memcpy_d2h(void *host, const void *device, size_t n);
int ubdio_hbm_memcpy_h2d(void *device, const void *host, size_t n);

#endif /* UBDIO_HBM_ACL_H */
