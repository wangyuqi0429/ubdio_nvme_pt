/* SPDX-License-Identifier: GPL-2.0 */
#ifndef UBDIO_WRITE_FB_H_
#define UBDIO_WRITE_FB_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ubdio_api_internal.h"

#define UBDIO_WRITE_FB_UAPI_VERSION 0x0001

struct ubdio_wfb_config {
	size_t buf_size;
	uint32_t chunk_size;
	uint32_t poll_us;
	bool host;
};

/* Keep these helpers private in libubdio and the Python module. */
#pragma GCC visibility push(hidden)
int ubdio_wfb_configure(struct ubdio_wfb_config *config);
int ubdio_wfb_submit(struct ubdio_io_ctx *ctx, const struct ubdio_io_cb *cb, uint64_t len);
bool ubdio_wfb_busy(const struct ubdio_wfb *wfb);
int ubdio_wfb_getevents(struct ubdio_wfb *wfb, int min_nr, int nr,
		      struct ubdio_io_event *events, const struct timespec *deadline);
int ubdio_wfb_stop(struct ubdio_wfb *wfb);
int ubdio_wfb_free(struct ubdio_wfb *wfb);

#pragma GCC visibility pop

#endif
