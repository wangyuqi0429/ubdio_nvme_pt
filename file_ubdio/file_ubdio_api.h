#ifndef __FILE_UBDIO_API_H__
#define __FILE_UBDIO_API_H__

#include <stdint.h>

#include "ubdio_dev_uapi.h"

struct io_parameter {
	unsigned int op;
	const char *file_name;
	unsigned long file_offset;
	struct ubdio_uapi_iov *iov;
	unsigned int iov_nr;
	unsigned int flags;
	int host_pid;
	int mem_fd;
};

int new_ubdio_fd(void);
int close_ubdio_fd(int dev_fd);
int add_topo(int dev_fd, const char *dev);
int del_topo(int dev_fd, const char *dev);
int register_mem(int dev_fd, const struct ubdio_uapi_mem_register_param *param);
int unregister_mem(int dev_fd, const struct ubdio_uapi_mem_unregister_param *param);
/* Regular writes preallocate before submission. File I/O uses raw extents,
 * including unwritten extents, without filesystem coherence or conversion.
 * Keep mappings stable; only successfully UBDIO-written ranges are valid data.
 */
int rw_file(int dev_fd, const struct io_parameter *param);
int drain_io(int dev_fd);

#endif
