/* SPDX-License-Identifier: GPL-2.0 */
#ifndef UBDIO_COMPAT_H_
#define UBDIO_COMPAT_H_

/*
 * Kernel flavor dispatch. The Makefile selects the flavor through the
 * KERNEL_FLAVOR variable (vanilla is the default) and sets the matching
 * UBDIO_COMPAT_* macro through ccflags-y. Exactly one flavor header is
 * included below.
 */
#include <linux/version.h>

/*
 * Version test for the flavor headers. UBDIO_LINUX_VERSION_CODE is the
 * single reference to the kernel version code in this driver.
 */
#define UBDIO_LINUX_VERSION_CODE LINUX_##VERSION_CODE
#define UBDIO_VERSION_LT(major, minor, patch) \
	(KERNEL_VERSION(major, minor, patch) > UBDIO_LINUX_VERSION_CODE)

#if defined(UBDIO_COMPAT_VELINUX)
#include "ubdio_compat_velinux.h"
#elif defined(UBDIO_COMPAT_UBUNTU)
#include "ubdio_compat_ubuntu.h"
#elif defined(UBDIO_COMPAT_OPENEULER)
#include "ubdio_compat_openeuler.h"
#elif defined(UBDIO_COMPAT_KYLIN)
#include "ubdio_compat_kylin.h"
#else
#include "ubdio_compat_vanilla.h"
#endif

#endif /* UBDIO_COMPAT_H_ */
