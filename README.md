# UBDIO

UBDIO provides a kernel module and userspace library to implement direct storage transfer between an NVMe SSD and an NPU.

The current NVMe memory backend uses CANN's P2P page-table interfaces and the
storage path uses the Linux NVMe driver. An optional UBMEM Host-kernel resource
service obtains UBA, EID/token and opaque resource handles through real
ubdevshm interfaces. It does not map a CPU VA or supply NVMe DMA addresses.
See [the UBMEM resource API](doc/ubdio_ubmem_api.md).
Optional [HPA queries](doc/ubdio_ubmem_decoder_mapping.md) use the existing
HAL page-table interface on UB-connected 950DT devices.
They do not change the NVMe DMA submission path.

## Naming and entry points

Project-owned code, APIs, build targets, test configuration and documentation
use `UBDIO` / `ubdio`. CANN's `hal_kernel_p2p_*` symbols and their page-table
ABI types retain their vendor names. P2P in technical descriptions still
means peer-to-peer access.

| Component | Name |
| --- | --- |
| Driver module | `ubdio.ko` |
| Character device | `/dev/ubdio_device` |
| Debugfs directory | `/sys/kernel/debug/ubdio_device/` |
| C library and public header | `libubdio.so`, `file_ubdio/ubdio_api.h` |
| High-level Python module | `ubdio` |
| Raw-extent Python module | `file_ubdio` |
| C API prefix | `ubdio_` |
| Kernel ioctl payload types | `ubdio_uapi_` |
| Test and library environment variables | `UBDIO_*`, `UBDIO_LIB_ENV_*` |

The source tree is organized around `ubdio_dev.c`, `ubdio_mem.c`,
`ubdio_topo.c`, `ubdio_debugfs.c`, `ubdio_compat*.h` and `file_ubdio/`.
Use the renamed headers, imports, symbols, environment variables and device
paths together, and rebuild callers and Python extensions after updating.
The ioctl numbers, payload layouts and UAPI version remain unchanged.

See [the API guide](doc/ubdio_api.md),
[deployment constraints](doc/ubdio_constraints.md) and
[test instructions](test/README.md).

# build

## `ubdio.ko`

```
$ make mod
$ ls ubdio.ko
ubdio.ko
```

If the kernel source is not located at `/lib/modules/$(shell uname -r)/build`, use KSRC to specify its location:

```
$ make KSRC=/home/begin/code/oe_knl mod
```

## `libubdio.so`

```
$ make lib
$ ls file_ubdio/libubdio.so file_ubdio/libubdio.so.0.1
```

## UBDIO Python binding

Currently it is built in-place.

```
$ make binding
$ ls file_ubdio/ubdio.cpython*.so
```
