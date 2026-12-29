/* SPDX-License-Identifier: GPL-2.0 */
#ifndef UBDIO_DEV_H_
#define UBDIO_DEV_H_

#include <linux/blk_types.h>

struct request;

void ubdio_complete_io(struct request *req, blk_status_t status);

#endif
