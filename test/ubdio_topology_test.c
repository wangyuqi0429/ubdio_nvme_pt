#define _GNU_SOURCE

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "ubdio_api.h"
#include "ubdio_dev_uapi.h"

int main(int argc, char **argv)
{
	struct ubdio_init_param init = { 0 };
	struct ubdio_fs_desc desc = { 0 };
	int32_t topology_fd;
	int fd = -1;
	int ret;

	if (argc != 2) {
		fprintf(stderr, "Usage: %s <topology-device>\n", argv[0]);
		return EXIT_FAILURE;
	}

	fd = open(argv[1], O_RDONLY | O_DIRECT);
	if (fd < 0) {
		fprintf(stderr, "open %s failed: %s\n", argv[1],
			strerror(errno));
		return EXIT_FAILURE;
	}

	ret = ubdio_init(&init);
	if (ret) {
		fprintf(stderr, "ubdio_init failed: %s (%d)\n", strerror(-ret), ret);
		goto out;
	}
	if (init.version != UBDIO_UAPI_VERSION) {
		fprintf(stderr, "unexpected driver UAPI version: %u\n", init.version);
		ret = -EPROTO;
		goto out_ubdio;
	}

	topology_fd = fd;
	desc.fs_fd = &topology_fd;
	desc.fs_fd_cnt = 1;
	ret = ubdio_register_fs(&desc);
	if (ret) {
		fprintf(stderr, "ubdio_register_fs failed: %s (%d)\n",
			strerror(-ret), ret);
		goto out_ubdio;
	}

	ret = ubdio_unregister_fs(&desc);
	if (ret)
		fprintf(stderr, "ubdio_unregister_fs failed: %s (%d)\n",
			strerror(-ret), ret);
	else
		printf("UBDIO topology registration passed for %s\n", argv[1]);

out_ubdio:
	ubdio_exit();
out:
	close(fd);
	return ret ? EXIT_FAILURE : EXIT_SUCCESS;
}
