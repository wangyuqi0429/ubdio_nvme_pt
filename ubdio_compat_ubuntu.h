/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Ubuntu 5.15 flavor (Ubuntu 22.04, e.g. 5.15.0-x-generic).
 * Selected with -DUBDIO_COMPAT_UBUNTU.
 *
 * Ubuntu 5.15 follows the mainline 5.15 NVMe stack:
 * - nvme_init_request() is static in drivers/nvme/host/core.c, so an
 *   external module cannot call it.
 * - The exported nvme_alloc_request() takes three arguments and copies the
 *   command into request-owned PDU storage. Completion frees only the request.
 * - struct nvme_request through status and the void end-io callback match the
 *   6.6 layout, so NVMe error and cancel states stay observable.
 * Kernels from 5.18 on export nvme_init_request(); from 6.1 on the end-io
 * callback returns enum rq_end_io_ret. This file covers both ranges.
 */
#ifndef UBDIO_COMPAT_UBUNTU_H_
#define UBDIO_COMPAT_UBUNTU_H_

#include <linux/blk-mq.h>
#include <linux/blkdev.h>
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/module.h>
#include <linux/nvme.h>
#include <linux/slab.h>
#include <linux/version.h>

#include "ubdio_dev.h"

#if UBDIO_VERSION_LT(5, 15, 0)

#define UBDIO_NVME_QID_ANY (-1)

/*
 * The NVMe request PDU stores the passthrough command as its first member.
 * Only the legacy completion path needs that pointer to free its owned copy.
 */
struct ubdio_nvme_request {
	struct nvme_command *cmd;
};

struct request *nvme_alloc_request(struct request_queue *q,
				   struct nvme_command *cmd,
				   blk_mq_req_flags_t flags, int qid);

static inline struct request *ubdio_alloc_nvme_request(struct request_queue *queue,
						     struct nvme_command *cmd)
{
	struct nvme_command *owned_cmd;
	struct request *req;

	owned_cmd = kmemdup(cmd, sizeof(*cmd), GFP_KERNEL);
	if (!owned_cmd)
		return ERR_PTR(-ENOMEM);

	req = nvme_alloc_request(queue, owned_cmd, 0, UBDIO_NVME_QID_ANY);
	if (IS_ERR(req))
		kfree(owned_cmd);
	return req;
}

static inline void ubdio_end_io(struct request *req, blk_status_t status)
{
	struct ubdio_nvme_request *nvme_req = blk_mq_rq_to_pdu(req);
	struct nvme_command *cmd = nvme_req->cmd;

	ubdio_complete_io(req, status);
	kfree(cmd);
	blk_mq_free_request(req);
}

#elif UBDIO_VERSION_LT(5, 18, 0)

/*
 * Private prefix of Ubuntu 5.15's struct nvme_request through status.
 * Keep the field layout in sync with drivers/nvme/host/nvme.h.
 */
struct ubdio_nvme_request {
	struct nvme_command *cmd;
	union nvme_result result;
	u8 genctr;
	u8 retries;
	u8 flags;
	u16 status;
};

#define UBDIO_NVME_REQ_CANCELLED (1 << 0)

struct request *nvme_alloc_request(struct request_queue *q,
				  struct nvme_command *cmd,
				  blk_mq_req_flags_t flags);

static inline struct request *ubdio_alloc_nvme_request(struct request_queue *queue,
						     struct nvme_command *cmd)
{
	/* nvme_alloc_request() copies cmd into request-owned storage. */
	return nvme_alloc_request(queue, cmd, 0);
}

static inline blk_status_t ubdio_nvme_passthrough_status(struct request *req, blk_status_t status)
{
	struct ubdio_nvme_request *nr = blk_mq_rq_to_pdu(req);

	/* Batched passthrough completion reports block success even on NVMe errors. */
	if (status == BLK_STS_OK && ((nr->flags & UBDIO_NVME_REQ_CANCELLED) || nr->status))
		return BLK_STS_IOERR;
	return status;
}

static inline void ubdio_end_io(struct request *req, blk_status_t status)
{
	ubdio_complete_io(req, ubdio_nvme_passthrough_status(req, status));

	blk_mq_free_request(req);
}

#else

/*
 * Private prefix of Linux 5.18+ struct nvme_request through status.
 * Keep the field layout in sync with drivers/nvme/host/nvme.h.
 */
struct ubdio_nvme_request {
	struct nvme_command *cmd;
	union nvme_result result;
	u8 genctr;
	u8 retries;
	u8 flags;
	u16 status;
};

#define UBDIO_NVME_REQ_CANCELLED (1 << 0)

extern void nvme_init_request(struct request *req, struct nvme_command *cmd);

static inline struct request *ubdio_alloc_nvme_request(struct request_queue *queue,
						     struct nvme_command *cmd)
{
	struct request *req;

	req = blk_mq_alloc_request(queue,
				   nvme_is_write(cmd) ? REQ_OP_DRV_OUT : REQ_OP_DRV_IN, 0);
	if (!IS_ERR(req))
		nvme_init_request(req, cmd);
	return req;
}

static inline blk_status_t ubdio_nvme_passthrough_status(struct request *req, blk_status_t status)
{
	struct ubdio_nvme_request *nr = blk_mq_rq_to_pdu(req);

	/* Batched passthrough completion reports block success even on NVMe errors. */
	if (status == BLK_STS_OK && ((nr->flags & UBDIO_NVME_REQ_CANCELLED) || nr->status))
		return BLK_STS_IOERR;
	return status;
}

#if UBDIO_VERSION_LT(6, 1, 0)

static inline void ubdio_end_io(struct request *req, blk_status_t status)
{
	ubdio_complete_io(req, ubdio_nvme_passthrough_status(req, status));

	blk_mq_free_request(req);
}

#else

static inline enum rq_end_io_ret ubdio_end_io(struct request *req, blk_status_t status)
{
	ubdio_complete_io(req, ubdio_nvme_passthrough_status(req, status));

	return RQ_END_IO_FREE;
}

#endif

#endif

#if UBDIO_VERSION_LT(6, 0, 0)

#define ubdio_bdev_handle struct block_device

#define UBDIO_BDEV_READ_MODE FMODE_READ

static inline ubdio_bdev_handle *ubdio_bdev_open_by_dev(dev_t dev)
{
	return blkdev_get_by_dev(dev, FMODE_READ, NULL);
}

static inline void ubdio_bdev_release(ubdio_bdev_handle *handle)
{
	blkdev_put(handle, FMODE_READ);
}

static inline struct block_device *ubdio_handle_to_bdev(ubdio_bdev_handle *handle)
{
	return handle;
}

static inline struct block_device *ubdio_bdev_whole(struct block_device *bdev)
{
#if UBDIO_VERSION_LT(5, 15, 0)
	return bdev->bd_contains;
#else
	return bdev_whole(bdev);
#endif
}

static inline sector_t ubdio_bdev_nr_sectors(struct block_device *bdev)
{
	return i_size_read(bdev->bd_inode) >> SECTOR_SHIFT;
}

static inline void ubdio_execute_rq_nowait(struct request *req, struct gendisk *disk)
{
#if UBDIO_VERSION_LT(5, 15, 0)
	blk_execute_rq_nowait(req->q, disk, req, true, req->end_io);
#else
	blk_execute_rq_nowait(disk, req, true, req->end_io);
#endif
}

static inline struct class *ubdio_class_create(const char *name)
{
	return class_create(THIS_MODULE, name);
}

#else

#define ubdio_bdev_handle struct bdev_handle

#define UBDIO_BDEV_READ_MODE BLK_OPEN_READ

static inline ubdio_bdev_handle *ubdio_bdev_open_by_dev(dev_t dev)
{
	return bdev_open_by_dev(dev, BLK_OPEN_READ, NULL, NULL);
}

static inline void ubdio_bdev_release(ubdio_bdev_handle *handle)
{
	bdev_release(handle);
}

static inline struct block_device *ubdio_handle_to_bdev(ubdio_bdev_handle *handle)
{
	return handle->bdev;
}

static inline struct block_device *ubdio_bdev_whole(struct block_device *bdev)
{
	return bdev_whole(bdev);
}

static inline sector_t ubdio_bdev_nr_sectors(struct block_device *bdev)
{
	return bdev_nr_sectors(bdev);
}

static inline void ubdio_execute_rq_nowait(struct request *req, struct gendisk *disk)
{
	blk_execute_rq_nowait(req, true);
}

static inline struct class *ubdio_class_create(const char *name)
{
	return class_create(name);
}

#endif

#endif
