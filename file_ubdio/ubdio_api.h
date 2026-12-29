#ifndef __UBDIO_API_H__
#define __UBDIO_API_H__

#include <stdint.h>
#include <sys/types.h>
#include <time.h>	/* struct timespec for ubdio_io_getevents */

/*
 * UBDIO — userspace API for NPU HBM ↔ NVMe P2P I/O (GDS-like, async).
 *
 * Typical usage:
 *
 *   1. Initialize UBDIO, then register each filesystem topology as it becomes
 *      available:
 *        struct ubdio_init_param ip = { 0 };
 *        int fds[] = { topo_fd };
 *        struct ubdio_fs_desc fs = {
 *            .fs_fd = fds,
 *            .fs_fd_cnt = 1,
 *        };
 *        ubdio_init(&ip);  // ip.version is the driver UAPI version
 *        ubdio_register_fs(&fs);
 *      Call ubdio_register_fs() again to add filesystems after initialization.
 *
 *   2. (Optional) Register HBM / CMB windows once:
 *        struct ubdio_mem_desc mem = { .ranges = ranges, .nr = nr };
 *        ubdio_register_mem(&mem);
 *      Later I/Os that use those VAs set UBDIO_IO_F_REGISTERED_MEM; the library
 *      passes its internal memory-table fd to the driver automatically.
 *
 *   3. Create an I/O context and submit work (Linux-AIO style):
 *        struct ubdio_io_ctx *ctx;
 *        ubdio_io_new_ctx(&(struct ubdio_io_ctx_param){ .max_io_cnt = N }, &ctx);
 *        struct ubdio_io_vec iov = {
 *            .buf_addr = ...,
 *            .buf_len  = ...,
 *        };
 *
 *        struct ubdio_io_cb cb = {
 *            .opcode   = UBDIO_IO_OP_PREAD,
 *            .obj      = { .fd = file_fd },
 *            .offset   = ...,
 *            .iov      = &iov,
 *            .iov_cnt  = 1,
 *            .rw_flags = 0,          // or UBDIO_IO_F_REGISTERED_MEM
 *            .host_pid = 0,          // must be 0 with REGISTERED_MEM
 *            .user_data = cookie,    // echoed in completion events
 *        };
 *        ubdio_io_submit(ctx, 1, &cb);
 *        ubdio_io_getevents(ctx, 1, 1, events, NULL);
 *
 *   4. Tear down: destroy ctx → unregister mem → ubdio_exit().
 *
 * Conventions:
 *   - All functions return 0 / positive count on success, or -errno on failure.
 *   - I/O is async only (no synchronous pread/pwrite helpers).
 *   - Targets are open file or block-device FDs. Paths are not accepted.
 *   - Offsets / lengths / buffer addresses must be sector-aligned (512 B).
 *   - reserved fields must be zero.
 */

#define UBDIO_IO_MAX_IO_CNT 1024u
#define UBDIO_IO_MAX_IOV 65536u

#define UBDIO_MEM_MAX_RANGES 8192u

struct ubdio_io_ctx;

struct ubdio_init_param {
	uint32_t flags;			/* must be 0 */
	uint32_t reserved1;		/* must be 0 */
	uint32_t version;		/* output: driver UAPI version (major << 8 | minor) */
	uint32_t reserved2;		/* must be 0 */
	uint64_t reserved3[4];		/* must be zero when unused */
};

/*
 * Filesystem topology registration descriptor.
 * v1: fs_fd_cnt must be at least 1. Every entry is a regular-file or
 * block-device fd whose underlying block device is registered via add_topo
 * for the process. Additional descriptors may be registered after ubdio_init.
 * Discovery uses the fd device ID and sysfs; no target /dev node is needed.
 * dm-linear discovery also requires access to /dev/mapper/control.
 */
struct ubdio_fs_desc {
	int32_t *fs_fd;
	uint32_t fs_fd_cnt;
	uint32_t reserved;
};

struct ubdio_mem_range {
	uint64_t addr;
	uint64_t size;
};

struct ubdio_mem_desc {
	const struct ubdio_mem_range *ranges;
	uint32_t nr;
	uint32_t flags;			/* must be 0 */
	uint64_t reserved[4];		/* must be zero */
};

/* max_io_cnt: v1 accepts 1..UBDIO_IO_MAX_IO_CNT as a queue-size hint but does
 * not enforce an outstanding-I/O budget in the library. flags and reserved
 * must be zero. */
struct ubdio_io_ctx_param {
	uint32_t max_io_cnt;
	uint32_t flags;
	uint64_t reserved;
};

/* I/O target. v1 supports only an open file or block-device fd. */
struct ubdio_io_obj {
	uint64_t reserved;          /* must be zero */
	union {
		uint64_t _data;
		int32_t fd;		/* open file / block-device fd */
	};
};

#define UBDIO_IO_OP_PREAD  0u	/* read one or more buffers */
#define UBDIO_IO_OP_PWRITE 1u /* write one or more buffers */

/* Buffer was previously registered with ubdio_register_mem(). */
#define UBDIO_IO_F_REGISTERED_MEM (1u << 0)
#define UBDIO_IO_F_MASK           UBDIO_IO_F_REGISTERED_MEM

struct ubdio_io_vec {
	uint64_t buf_addr;
	uint32_t buf_len;
	uint32_t reserved;		/* must be zero; layout matches ubdio_uapi_iov */
};

/*
 * One async I/O request. Fill an array of these and pass to ubdio_io_submit().
 *
 * iov / iov_cnt describe the HBM (or CMB) VA windows for this transfer.
 * With UBDIO_IO_F_REGISTERED_MEM, every vector must fit within a single
 * registered range (-ERANGE otherwise, -ENOENT if no ranges are registered).
 * Otherwise buffers are one-shot.
 *
 * Regular writes preallocate before FIEMAP, even if later submission fails.
 * File I/O accesses raw extents, including unwritten extents, without cache
 * coherence or unwritten conversion. Only successfully UBDIO-written ranges
 * are valid for raw readback; normal file reads may still return zeros.
 * Callers must exclusively manage files and keep mappings stable through I/O.
 */
struct ubdio_io_cb {
	uint32_t opcode;		/* UBDIO_IO_OP_* */
	uint32_t rw_flags;		/* UBDIO_IO_F_* bitmask */
	struct ubdio_io_obj obj;
	uint64_t offset;		/* byte offset in the target object */
	uint64_t user_data;		/* opaque cookie, returned in events */
	const struct ubdio_io_vec *iov;
	uint32_t iov_cnt;
	/*
	 * Owner of one-shot HBM VAs. Only 0/current process is supported.
	 * Must be 0 when UBDIO_IO_F_REGISTERED_MEM is set.
	 */
	int32_t host_pid;
	uint64_t reserved[2];		/* must be zero */
};

/* One completion. Layout matches kernel struct ubdio_uapi_io_event (48B).
 * res is the transferred byte count or -errno; reserved must be zero. */
struct ubdio_io_event {
	uint64_t user_data;
	int64_t res;
	uint64_t reserved[4];
};

/*
 * Process-wide initialization and teardown.
 * ubdio_init opens separate private UBDIO device fds for filesystem topology
 * ownership and memory-registration bookkeeping. It is not thread-safe or
 * re-entrant; call it once from one thread. Do not call ubdio_exit concurrently
 * with ubdio_register_fs() or any other UBDIO operation.
 */
int ubdio_init(struct ubdio_init_param *param);
int ubdio_exit(void);

/*
 * Register filesystem topologies after ubdio_init(). Call ubdio_register_fs()
 * once for the initial filesystem set and again whenever more filesystems
 * become available. Concurrent ubdio_register_fs() calls are thread-safe.
 *
 * ubdio_unregister_fs() removes the topology identified by each descriptor
 * from UBDIO's topology fd. A topology remains active if another registration
 * still pins the same top device.
 */
int ubdio_register_fs(const struct ubdio_fs_desc *desc);
int ubdio_unregister_fs(const struct ubdio_fs_desc *desc);

/*
 * Pin / unpin one or more separately allocated VA ranges (for example,
 * KV-cache blocks) into the process's registered-memory VA table.
 *
 * Ranges may be registered in one batch or incrementally across multiple
 * ubdio_register_mem() calls. One UBDIO_IO_F_REGISTERED_MEM iocb may scatter
 * across any registered ranges (each vector must fit within a single
 * registered range; -ERANGE otherwise). Any subset of registered ranges may
 * be unregistered in any order by exact (addr, size) match (-ENOENT if
 * missing, -EINVAL on size mismatch).
 *
 * desc->nr must be 1..UBDIO_MEM_MAX_RANGES. flags and reserved must be zero.
 */
int ubdio_register_mem(const struct ubdio_mem_desc *desc);
int ubdio_unregister_mem(const struct ubdio_mem_desc *desc);

/* Create / destroy a per-queue I/O context. Destroy drains outstanding I/O
 * and frees @ctx. The caller owns the pointer until destroy; double destroy
 * (or any use after destroy) is undefined behavior.
 * Do not call ubdio_io_getevents concurrently with destroy on the same ctx:
 * destroy holds the kernel harvest lock until all I/O completes. */
int ubdio_io_new_ctx(const struct ubdio_io_ctx_param *param,
		   struct ubdio_io_ctx **ctx);
int ubdio_io_destroy_ctx(struct ubdio_io_ctx *ctx);

/*
 * Submit nr control blocks. Returns the number accepted, or -errno.
 *
 * Each iocb is one logical I/O: its iov[] is scatter-gather on a single
 * obj.fd / offset and completes as one event (user_data). Different iocbs
 * may target different files; the library submits the valid prefix as
 * independent UBDIO_IOCTL_SUBMIT_IO items without cross-iocb merging.
 *
 * Fail-stop like Linux io_submit: on a mid-batch failure return the count
 * of iocbs already accepted (positive); the failed iocb's errno is not
 * returned. If nothing was accepted, return -errno. Accepted I/Os are not
 * rolled back — reap them with ubdio_io_getevents().
 */
int ubdio_io_submit(struct ubdio_io_ctx *ctx, int nr,
		  const struct ubdio_io_cb *iocb);

/*
 * Wait for at least min_nr completions, up to nr.
 * timeout NULL = wait forever; {0,0} = non-blocking.
 * On success returns the number of events filled (>= 0); on failure -errno.
 * When no I/Os are outstanding, returns 0 immediately even if min_nr > 0
 * (does not block until timeout like Linux AIO on an empty ctx).
 * Must not run concurrently with ubdio_io_destroy_ctx on the same ctx.
 */
int ubdio_io_getevents(struct ubdio_io_ctx *ctx, int min_nr,
		     int nr, struct ubdio_io_event *events,
		     struct timespec *timeout);

#endif
