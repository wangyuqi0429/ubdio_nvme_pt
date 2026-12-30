# UBDIO UBMEM Host 内核资源接口

后续已增加独立的 [Decoder HPA 映射查询](ubdio_ubmem_decoder_mapping.md)。
下文描述 provider 资源接口；provider_uba 与 Decoder UBA 不可混用。

## 已实现的范围

按本次确认的范围，Host 内核取得 UBA、EID/token 和不透明资源句柄，供后续对接。
不建立 CPU 可解引用的 HBM 地址，也不生成 PCIe NVMe DMA 地址。

`ubdio_mem_ubmem.c` 构建为独立 `ubdio_ubmem.ko`。它使用目标内核的
`<ub/ubdevshm/ubdevshm.h>`，动态获取真实 ubdevshm 符号并检查版本和初始化状态。
没有本地 HAL 模拟实现。现有 CANN/NVMe 路径继续使用原来的 `ubdio_mem_ops`；
UBMEM 资源接口不接入该操作表，以免 UBA 被作为 PA 写入 SGL。

## 调用流程

内核调用方包含 `ubdio_mem_ubmem.h`，并链接/依赖该模块的导出符号。

```c
struct ubdio_ubmem *mem;
struct ubdio_ubmem_desc desc;

ret = ubdio_ubmem_acquire(hbm_addr, length, &mem);
if (ret)
    return ret;

ret = ubdio_ubmem_query(mem, &desc);
/* desc 是资源描述快照；此处不能将其 uba 作为 CPU 指针或 NVMe PA。 */

release_ret = ubdio_ubmem_release(mem);
/* release_ret 非零时句柄引用仍归调用方所有，须保留并重试。 */
```

调用前，HBM 必须已经由真实 Ascend provider 注册到 UBMEM。
仅有一个 aclrtMalloc 地址不构成已注册的证明。服务不会替内存提供者伪造注册，
缺少注册、调用者不匹配或 provider 不支持时，真实错误会返回给调用方。

查询结果包含 provider_uba、size、eid、token_id、读写/执行/token-required 权限。
provider 的原始 mem_handle 保留在私有对象内，不向用户态输出内核指针。

## 所有权与失效

- acquire 在 HBM 所属进程的上下文中执行；使用同进程 simple mode，ctx=NULL。
- 相同 TGID、addr、size 的重复 acquire 共享底层资源，每次成功增加一个调用方引用。
  每个成功 acquire 都需要一次 release；只有最后一次引用释放才调用底层 release。
- query/release 需要同一 TGID，包括失效后的 release。错误上下文返回 -EXDEV；release 失败不消耗引用。
- 采用实机 provider 要求的 require_pin=0、require_invalidate=1，注册真实失效回调。
- 失效回调将对象置为 REVOKING，之后 query 返回 -ESTALE。
  回调在 owner TGID 中时释放 UBA，否则保留并要求 owner 清理；所有引用及 HAL 映射
  释放后进入 REVOKED。没有 DMA 在途处理，因为本接口禁止提交 DMA。
- 回调 tag 不重复使用，避免旧回调命中新对象；对象与 query/release/回调用互斥锁协调。
- 对象持有 PID 引用，避免数字 PID 重用混淆身份；存在资源引用时持有模块引用。

这是针对已核验 950DT provider 的资源层。该 provider 的 acquire/release 不在
调用栈内同步回调 invalidate；回收时在 acquired-segment 锁外调用回调。
其他 provider 即使使用同版本头文件，也需要核对这些行为后才能复用。

调用方必须协调最后一次 release 与 HBM free/provider teardown，不能并发执行。
尤其不支持在 provider 尚可能分派回调时卸载服务或强制卸载。
当前 provider 在非测试构建中会吞掉内部 release 错误，因此不能绕过 owner 约束，
也不能仅凭返回 0 就推断任意线程上下文都能正确释放。

将来允许句柄参与 DMA 时，必须扩充 I/O 使用引用、失效通知及排空确认协议。
query 返回的快照不能在无此协议的情况下长期当作有效 DMA 映射使用。

## 构建

仅构建本次 Host 资源层：

```sh
make mod_ubmem KSRC=/lib/modules/$(uname -r)/build W=1
```

默认的 `make mod` 继续构建原有 UBDIO 核心。也可显式设置 UBDIO_UBMEM=1
与核心一起构建；核心仍要求它原有的 NVMe 内核集成条件。

## 一条真实设备测试

只增加一个可选 probe，验证 acquire → 重复 acquire → query → 释放重复引用
→ 再次 query → 最后 release。它调用真实 provider，不含 fake HAL/stub，
不执行 HBM 内容复制或 NVMe I/O，也不复制 CANN 的读写矩阵。

```sh
make mod_ubmem UBDIO_UBMEM_PROBE=1 KSRC=/lib/modules/$(uname -r)/build W=1
make -C test ubdio_ubmem_probe.so
```

生成资源模块和测试模块后，测试环境可按顺序加载 `ubdio_ubmem.ko`、
`ubdio_ubmem_probe.ko`。测试模块创建仅 root 可打开的 `/dev/ubdio_ubmem_probe`。

在已经持有并注册真实 HBM 的同一个进程中调用共享库函数：

```c
int ubdio_ubmem_probe_range(uint64_t addr, uint64_t size,
                          struct ubdio_ubmem_probe_result *out);
```

结果结构定义于 `test/ubdio_ubmem_probe_uapi.h`。不能另起一个进程传入其他进程
打印出来的 HBM VA。测试期间保持 HBM 有效，并串行执行；测试返回后再释放 HBM。
底层 release 异常时测试报错，资源引用保留用于排查，不报告成功或强制清理。

## 本次验证结果

在 195.161.3.51 的独立目录 `/tmp/ubdio-ubmem-build.Ej8V3S` 中：

- 使用实际运行内核的构建目录和 W=1，资源模块、probe 模块编译及 modpost 通过。
- 用户态 probe 共享库使用 -Wall -Wextra -Werror 编译通过。
- modinfo 的 vermagic 与目标内核一致，probe 对资源模块的依赖正确。
- 未加载新模块，未运行资源 acquire/query/release 用例，未进行 HBM/NVMe 操作。

另行尝试全量核心构建时，原有 `ubdio_debugfs.c` 需要目标内核提供
`linux/ubdio_debugfs.h`，当前构建目录缺少该头文件而失败。
本次资源模块独立构建不依赖这个头文件，不应将独立模块编译通过理解为核心全量构建通过。
