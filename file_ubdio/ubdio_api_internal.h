#ifndef UBDIO_API_INTERNAL_H_
#define UBDIO_API_INTERNAL_H_

#include <pthread.h>
#include <stdatomic.h>

#include "ubdio_api.h"

struct ubdio_wfb;
struct ubdio_wfb_config;

/* Private layout shared by the library bindings and white-box tests. */
struct ubdio_io_ctx {
	int ubdio_fd;
	_Atomic int64_t kern_inflight;
	const struct ubdio_wfb_config *config;
	struct ubdio_wfb *_Atomic wfb;
	pthread_mutex_t wfb_init_lock;
};

#endif
