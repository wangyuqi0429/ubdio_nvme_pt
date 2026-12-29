from setuptools import setup, Extension

file_ubdio_module = Extension(
    "file_ubdio",
    sources=["file_ubdio_api.c", "py_file_ubdio_api.c", "ubdio_common.c"],
    depends=["file_ubdio_api.h", "ubdio_dev_uapi.h", "../ubdio_dev_uapi.h",
             "ubdio_common.h"],
    extra_compile_args=["-Wall", "-Wextra"],
)

ubdio_module = Extension(
    "ubdio",
    sources=["ubdio_api.c", "ubdio_write_fb.c", "ubdio_acl.c", "py_ubdio_api.c", "ubdio_common.c"],
    depends=["ubdio_api.h", "ubdio_api_internal.h", "ubdio_write_fb.h", "ubdio_acl.h",
             "ubdio_dev_uapi.h", "../ubdio_dev_uapi.h", "ubdio_common.h"],
    extra_compile_args=["-Wall", "-Wextra", "-pthread"],
    extra_link_args=["-pthread", "-ldl"],
)

setup(
    name="ubdio",
    version="1.0",
    ext_modules=[file_ubdio_module, ubdio_module],
)
