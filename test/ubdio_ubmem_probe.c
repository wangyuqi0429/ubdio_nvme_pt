// SPDX-License-Identifier: GPL-2.0
/* Call from the HBM-owner process; passing another process's VA is invalid. */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "ubdio_ubmem_probe_uapi.h"

int ubdio_ubmem_probe_range(uint64_t addr, uint64_t size,
			    struct ubdio_ubmem_probe_result *out);
int ubdio_ubmem_probe_mapping_range(uint64_t addr, uint64_t size,
				   uint64_t offset, uint64_t bytes,
				   struct ubdio_ubmem_mapping_probe *out);

int ubdio_ubmem_probe_mapping_range(uint64_t addr, uint64_t size,
				   uint64_t offset, uint64_t bytes,
				   struct ubdio_ubmem_mapping_probe *out)
{
	struct ubdio_ubmem_mapping_probe result = {
		.addr = addr, .size = size, .offset = offset, .bytes = bytes,
	};
	int fd, err;

	if (!out)
		return -EINVAL;
	memset(out, 0, sizeof(*out));
	fd = open("/dev/ubdio_ubmem_probe", O_RDWR | O_CLOEXEC);
	if (fd < 0)
		return -errno;
	err = ioctl(fd, UBDIO_UBMEM_MAPPING_PROBE, &result) ? -errno : 0;
	close(fd);
	if (!err)
		*out = result;
	return err;
}

int ubdio_ubmem_probe_range(uint64_t addr, uint64_t size,
			    struct ubdio_ubmem_probe_result *out)
{
	struct ubdio_ubmem_probe_result result = { .addr = addr, .size = size };
	int err, fd;

	if (!out)
		return -EINVAL;
	memset(out, 0, sizeof(*out));
	fd = open("/dev/ubdio_ubmem_probe", O_RDWR | O_CLOEXEC);
	if (fd < 0)
		return -errno;
	err = ioctl(fd, UBDIO_UBMEM_PROBE, &result) ? -errno : 0;
	close(fd);
	if (!err)
		*out = result;
	return err;
}
