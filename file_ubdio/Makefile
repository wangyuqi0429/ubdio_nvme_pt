CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -Werror -g -ggdb -fno-omit-frame-pointer
CPPFLAGS += -I. -I..

# Read the canonical header: the local header only forwards C includes.
UBDIO_UAPI_HEADER := ../ubdio_dev_uapi.h
UBDIO_UAPI_MAJOR := $(shell awk '$$2 == "UBDIO_UAPI_VERSION_MAJOR" { print $$3 + 0 }' $(UBDIO_UAPI_HEADER))
UBDIO_UAPI_MINOR := $(shell awk '$$2 == "UBDIO_UAPI_VERSION_MINOR" { print $$3 + 0 }' $(UBDIO_UAPI_HEADER))
ifeq ($(strip $(UBDIO_UAPI_MAJOR)),)
$(error Cannot read UBDIO_UAPI_VERSION_MAJOR from $(UBDIO_UAPI_HEADER))
endif
ifeq ($(strip $(UBDIO_UAPI_MINOR)),)
$(error Cannot read UBDIO_UAPI_VERSION_MINOR from $(UBDIO_UAPI_HEADER))
endif
UBDIO_VERSION := $(UBDIO_UAPI_MAJOR).$(UBDIO_UAPI_MINOR)
UBDIO_LIB := libubdio.so.$(UBDIO_VERSION)
UBDIO_SONAME := libubdio.so.$(UBDIO_VERSION)

UBDIO_SRCS := ubdio_api.c ubdio_write_fb.c ubdio_acl.c ubdio_common.c
UBDIO_OBJS := $(UBDIO_SRCS:.c=.o)
UBDIO_DEPS := $(addprefix .,$(UBDIO_OBJS:.o=.d))

.PHONY: all binding clean

all: $(UBDIO_LIB)

binding:
	python3 setup.py build_ext --inplace

$(UBDIO_LIB): $(UBDIO_OBJS)
	$(CC) -shared -Wl,-soname,$(UBDIO_SONAME) -o $@ $(UBDIO_OBJS) -lpthread -ldl
	ln -sf libubdio.so.$(UBDIO_VERSION) libubdio.so

%.o: %.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -MMD -MP -MT $@ -MF .$*.d -c -o $@ $<

-include $(UBDIO_DEPS)

clean:
	rm -f libubdio.so libubdio.so.* $(UBDIO_OBJS) $(UBDIO_DEPS)
