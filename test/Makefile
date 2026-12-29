CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -Werror
CPPFLAGS += -I../file_ubdio -I..

.PHONY: all clean

UBDIO_SRCS := ../file_ubdio/ubdio_api.c ../file_ubdio/ubdio_write_fb.c ../file_ubdio/ubdio_acl.c
UBDIO_HDRS := ../file_ubdio/ubdio_api.h ../file_ubdio/ubdio_api_internal.h \
	../file_ubdio/ubdio_write_fb.h ../file_ubdio/ubdio_acl.h
UBDIO_LIBS := -pthread -ldl

TEST_BINS := crc32_verify c_api_test mem_registration_test direct_io_test \
	topo_test rw_api_test uapi_rw_test ubdio_api_test ubdio_example ubdio_bw_bench \
	ubdio_crc_verify coverage_errors topo_devt_test prepare_extents_test \
	file_raw_write_test ubdio_file_prepare_test ubdio_topology_test \
	ubdio_multi_range_perf ubdio_write_fb_test ubdio_write_fb_bench \
	loop_unwritten_test

UBDIO_WRITE_FB_TEST_LIBS := ubdio_write_fb_mock_acl.so ubdio_write_fb_mock_acl_scalar.so

all: $(TEST_BINS) $(UBDIO_WRITE_FB_TEST_LIBS)

# Opt-in helper for an existing real-HBM owner process; no HAL mock.
ubdio_ubmem_probe.so: ubdio_ubmem_probe.c ubdio_ubmem_probe_uapi.h
	$(CC) $(CFLAGS) -fPIC -shared -o $@ $<

topo_devt_test: topo_devt_test.c ../file_ubdio/file_ubdio_api.c \
		$(UBDIO_SRCS) ../file_ubdio/ubdio_common.c \
		../file_ubdio/file_ubdio_api.h $(UBDIO_HDRS) ../file_ubdio/ubdio_common.h \
		../ubdio_dev_uapi.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread -o $@ \
		topo_devt_test.c ../file_ubdio/file_ubdio_api.c \
		$(UBDIO_SRCS) ../file_ubdio/ubdio_common.c \
		-Wl,--wrap=stat,--wrap=fstat,--wrap=open,--wrap=openat \
		-Wl,--wrap=read,--wrap=close,--wrap=ioctl $(UBDIO_LIBS)

coverage_errors: coverage_errors.c ../ubdio_dev_uapi.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -D_GNU_SOURCE -o $@ $<

prepare_extents_test: prepare_extents_test.c ../file_ubdio/ubdio_common.c \
		../file_ubdio/ubdio_common.h ../ubdio_dev_uapi.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -D_GNU_SOURCE -o $@ \
		prepare_extents_test.c ../file_ubdio/ubdio_common.c \
		-Wl,--wrap=ioctl,--wrap=fallocate,--wrap=fcntl

file_raw_write_test: file_raw_write_test.c ../file_ubdio/file_ubdio_api.c \
		../file_ubdio/ubdio_common.c ../file_ubdio/file_ubdio_api.h \
		../file_ubdio/ubdio_common.h ../ubdio_dev_uapi.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ \
		file_raw_write_test.c ../file_ubdio/file_ubdio_api.c \
		../file_ubdio/ubdio_common.c

loop_unwritten_test: loop_unwritten_test.c ../file_ubdio/file_ubdio_api.c \
		../file_ubdio/ubdio_common.c ../file_ubdio/file_ubdio_api.h \
		../file_ubdio/ubdio_common.h ../ubdio_dev_uapi.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ \
		loop_unwritten_test.c ../file_ubdio/file_ubdio_api.c \
		../file_ubdio/ubdio_common.c

ubdio_file_prepare_test: ubdio_file_prepare_test.c \
		$(UBDIO_SRCS) ../file_ubdio/ubdio_common.c \
		$(UBDIO_HDRS) \
		../file_ubdio/ubdio_common.h ../ubdio_dev_uapi.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread -o $@ \
		ubdio_file_prepare_test.c $(UBDIO_SRCS) \
		../file_ubdio/ubdio_common.c \
		-Wl,--wrap=ioctl,--wrap=ubdio_open_dev,--wrap=ubdio_check_uapi $(UBDIO_LIBS)

ubdio_write_fb_mock_acl.so: ubdio_write_fb_mock_acl.c
	$(CC) $(CFLAGS) -fPIC -shared -o $@ $<

ubdio_write_fb_mock_acl_scalar.so: ubdio_write_fb_mock_acl.c
	$(CC) $(CFLAGS) -DUBDIO_MOCK_ACL_NO_BATCH -fPIC -shared -o $@ $<

ubdio_write_fb_test: ubdio_write_fb_test.c $(UBDIO_SRCS) $(UBDIO_HDRS) \
		../file_ubdio/ubdio_common.c ../file_ubdio/ubdio_common.h ../ubdio_dev_uapi.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(UBDIO_SRCS) \
		../file_ubdio/ubdio_common.c $(UBDIO_LIBS) \
		-Wl,--wrap=ubdio_open_dev,--wrap=fstat,--wrap=ioctl,--wrap=syscall,--wrap=fallocate64

crc32_verify: crc32_verify.c
	$(CC) $(CFLAGS) -o $@ $<

c_api_test: c_api_test.c ../file_ubdio/file_ubdio_api.c ../file_ubdio/ubdio_common.c \
		../file_ubdio/file_ubdio_api.h ../file_ubdio/ubdio_common.h ../ubdio_dev_uapi.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread -o $@ \
		c_api_test.c ../file_ubdio/file_ubdio_api.c ../file_ubdio/ubdio_common.c

mem_registration_test: mem_registration_test.c ../file_ubdio/file_ubdio_api.c \
		../file_ubdio/ubdio_common.c ../file_ubdio/file_ubdio_api.h \
		../file_ubdio/ubdio_common.h ../ubdio_dev_uapi.h debugfs_test.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread -o $@ \
		mem_registration_test.c ../file_ubdio/file_ubdio_api.c \
		../file_ubdio/ubdio_common.c

direct_io_test: direct_io_test.c
	$(CC) $(CFLAGS) -o $@ $<

topo_test: topo_test.c ../file_ubdio/file_ubdio_api.c ../file_ubdio/ubdio_common.c \
		../file_ubdio/file_ubdio_api.h ../file_ubdio/ubdio_common.h \
		../ubdio_dev_uapi.h debugfs_test.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread -o $@ \
		topo_test.c ../file_ubdio/file_ubdio_api.c ../file_ubdio/ubdio_common.c

rw_api_test: rw_api_test.c ../file_ubdio/file_ubdio_api.c ../file_ubdio/ubdio_common.c \
		../file_ubdio/file_ubdio_api.h ../file_ubdio/ubdio_common.h ../ubdio_dev_uapi.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ \
		rw_api_test.c ../file_ubdio/file_ubdio_api.c ../file_ubdio/ubdio_common.c

uapi_rw_test: uapi_rw_test.c ../file_ubdio/file_ubdio_api.c ../file_ubdio/ubdio_common.c \
		../file_ubdio/file_ubdio_api.h ../file_ubdio/ubdio_common.h ../ubdio_dev_uapi.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ \
		uapi_rw_test.c ../file_ubdio/file_ubdio_api.c ../file_ubdio/ubdio_common.c

ubdio_api_test: ubdio_api_test.c $(UBDIO_SRCS) ../file_ubdio/ubdio_common.c \
		$(UBDIO_HDRS) \
		../file_ubdio/ubdio_common.h ../ubdio_dev_uapi.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread -o $@ \
		ubdio_api_test.c $(UBDIO_SRCS) ../file_ubdio/ubdio_common.c $(UBDIO_LIBS)

ubdio_topology_test: ubdio_topology_test.c $(UBDIO_SRCS) \
		../file_ubdio/ubdio_common.c $(UBDIO_HDRS) ../file_ubdio/ubdio_common.h \
		../ubdio_dev_uapi.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread -o $@ \
		ubdio_topology_test.c $(UBDIO_SRCS) ../file_ubdio/ubdio_common.c $(UBDIO_LIBS)

ubdio_example: ubdio_example.c $(UBDIO_SRCS) ../file_ubdio/ubdio_common.c \
		$(UBDIO_HDRS) \
		../file_ubdio/ubdio_common.h ../ubdio_dev_uapi.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ \
		ubdio_example.c $(UBDIO_SRCS) ../file_ubdio/ubdio_common.c $(UBDIO_LIBS)

ubdio_bw_bench: ubdio_bw_bench.c hbm_acl.c hbm_acl.h $(UBDIO_SRCS) \
		../file_ubdio/ubdio_common.c $(UBDIO_HDRS) ../file_ubdio/ubdio_common.h \
		../ubdio_dev_uapi.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ \
		ubdio_bw_bench.c hbm_acl.c $(UBDIO_SRCS) \
		../file_ubdio/ubdio_common.c $(UBDIO_LIBS)

ubdio_crc_verify: ubdio_crc_verify.c hbm_acl.c hbm_acl.h $(UBDIO_SRCS) \
		../file_ubdio/ubdio_common.c $(UBDIO_HDRS) ../file_ubdio/ubdio_common.h \
		../ubdio_dev_uapi.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ \
		ubdio_crc_verify.c hbm_acl.c $(UBDIO_SRCS) \
		../file_ubdio/ubdio_common.c $(UBDIO_LIBS)

ubdio_multi_range_perf: ubdio_multi_range_perf.c hbm_acl.c hbm_acl.h \
		$(UBDIO_SRCS) ../file_ubdio/ubdio_common.c \
		$(UBDIO_HDRS) \
		../file_ubdio/ubdio_common.h ../ubdio_dev_uapi.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ \
		ubdio_multi_range_perf.c hbm_acl.c $(UBDIO_SRCS) \
		../file_ubdio/ubdio_common.c $(UBDIO_LIBS)

ubdio_write_fb_bench: ubdio_write_fb_bench.c hbm_acl.c hbm_acl.h $(UBDIO_SRCS) \
		$(UBDIO_HDRS) ../file_ubdio/ubdio_common.c ../file_ubdio/ubdio_common.h ../ubdio_dev_uapi.h \
		Makefile
	$(CC) $(CPPFLAGS) $(CFLAGS) -g -fno-omit-frame-pointer -fno-optimize-sibling-calls \
		-o $@ $< hbm_acl.c $(UBDIO_SRCS) ../file_ubdio/ubdio_common.c $(UBDIO_LIBS) \
		-Wl,--wrap=ubdio_check_uapi,--wrap=fallocate,--wrap=fallocate64

clean:
	rm -f $(TEST_BINS) $(UBDIO_WRITE_FB_TEST_LIBS) ubdio_ubmem_probe.so
