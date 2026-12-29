# UBDIO：950DT 实机 UBMEM 接口核验与适配方案

后续范围已确认为“Host 内核取得资源描述和句柄”，对应的代码和构建结果见
[UBMEM Host 资源接口](ubdio_ubmem_api.md)。本文保留前期核验依据；其中涉及
NVMe 映射的步骤由后续工作实现。

## 核验范围

本记录来自用户指定设备 `195.161.3.51` 的只读检查。未加载/卸载模块，
未执行 HBM 分配、UBMEM acquire、NVMe I/O 或磁盘写入，也未验证数据通路。
下列结论分为实机源码事实和拟实施的设计；不表示 UBMEM 后端已经完成。

实机环境：

- openEuler 24.03 LTS-SP3，内核 `6.6.0-145.3.44.175.oe2403sp3.aarch64`。
- 内核构建目录 `/usr/src/kernels/6.6.0-145.3.44.175.oe2403sp3.aarch64`。
- `/usr/local/Ascend/cann` 和 `ascend-toolkit/latest` 均指向 `cann-9.2.1`。
- `ubdevshm`、`ubmempfd`、`ubmem_vmmu`、`ummu` 和昇腾驱动已加载。
- 已枚举的 `nvme0`～`nvme3` 的 transport 均为 `pcie`。

## 已确认的真实接口

头文件为目标内核目录下的 `include/ub/ubdevshm/ubdevshm.h`，版本 1.1。
本次检查的源码不是 `ub/ubmem.h`。
主要入口是 `ubdevshm_check_version`、`ubdevshm_is_inited`、
`ubdevshm_acquire_uba` 和 `ubdevshm_release_uba`。
已在运行内核符号中确认 acquire/release 的导出记录。

返回 `mem_uba` 包含 UBA、size、EID、token_id、权限和内部 mem_handle，
没有 PCIe 目标设备或可直接交给 NVMe 的 DMA 地址表。
后端应使用目标内核提供的头文件，避免自行复刻结构布局。

## HBM provider 的约束

以下路径以实机 `/usr/src/davinci_ascend-1.0/` 为根目录：

| 源码位置 | 已确认行为 | 对 UBDIO 的影响 |
| --- | --- | --- |
| `svm/kern/master/pma_ub/pma_ub_ubdevshm_wrapper.c:78` | 检查回调非空；只接受 require_pin=0、require_invalidate=1 | 现有“pin 后一直有效”的假设不够，必须实现撤销协议 |
| 同文件 `:122` | 设备 UBA 数值设为输入 VA，同时返回 EID/token | 不能直接把 UBA 填进现有 NVMe SGL |
| 同文件 `:134` | acquire 使用当前 TGID 查询设备和注册段 | 首版可考虑同进程 simple mode，不能把其他进程 VA 直接交给该入口 |
| 同文件 `:162` | release 也使用当前 TGID，非测试构建忽略内部释放错误 | kworker 或其他进程执行 release 可能无法正确清理，成功返回不充分 |
| 同文件 `:341` | 昇腾侧负责注册 UBMEM segment | UBDIO 是使用方，不能把自己伪装成 HBM provider |
| `svm/kern/master/pma_ub/pma_ub_acquired_seg.c:59` | 同一管理器内重复 acquire 相同 VA/size 返回 -EINVAL | 临时 IOV 和并发 I/O 需要共享底层 acquire 引用 |
| 同文件 `:132`、`:185` | 回收时同步调用 invalidate，回调返回值被忽略 | 不能依赖返回“忙”来拒绝回收，必须核对排空和确认机制 |

`ubdevshm/ubdevshm_main.c:973` 支持 `ctx=NULL` 的同进程 simple mode；
`:1033` 校验当前调用者身份。simple mode 的框架 release 可以按 mem_handle
找到记录（`:1091`），但随后仍调用上述依赖当前 TGID 的 provider release。
不能因为框架能找到记录，就假定任意线程上下文均可安全释放。
保存 task_struct 或切换 mm 不会自动改变当前 TGID。

## NVMe 地址路径尚缺的一环

本项目 `ubdio_dev.c` 的 `do_io()` 把传入地址直接写入 NVMe SGL。
实机 HBM provider 返回的是 UB 地址语义，PCIe NVMe 是否能使用该地址，
必须由对应的桥接/映射接口证明；本轮所检查的源码尚未确认该接口。

实机 `ndr/npu_peermem.c:185` 提供了另一条有用的参考：先从 CANN 页表获得
NPU PA，再在 `:217` 对特定 DMA device 调用 dma_map_resource，生成 DMA 地址。
这是 PA 到设备 DMA 的参考，不能将其输入替换为上述 UBA/VA。
该示例属于 peer-memory 路径，不能作为纯 UBMEM 已支持 PCIe NVMe 的证据。

需要继续确认的契约：UBA+EID/token 如何被目标 PCIe 控制器访问；若经过桥接，
桥接窗口或设备映射如何建立、解除，以及失效时怎样保证旧 DMA 不再访问 HBM。
在此之前，不能实现一个把 uba 当作 pa 返回的 get_span。

## 建议的代码调整顺序

1. 将“取得内存资源”和“为目标设备建立 DMA 映射”分开。
   现有 opaque 句柄仍可复用；其内部增加资源种类、owner、失效状态和引用。
   UBMEM 对象保存完整 mem_uba，不能只保留一个 u64 地址。
2. 增加受同步保护的 I/O 使用协议：begin_io/end_io 与失效状态变更协调，
   消除“检查有效后、提交前失效”的竞争。状态可采用
   ACTIVE → REVOKING → REVOKED，并单独协调关闭和只释放一次。
3. 实现真实 invalidate：禁止新提交，排空已提交 DMA，解除设备映射，
   按 provider 约定完成资源释放和回调确认。callback 的同步等待、锁顺序、
   owner 退出和模块卸载必须一起核对；仅排一个工作后立即返回不充分。
   排空应依据硬件完成，而非等待用户收割 CQ，否则释放内存时可能互相等待。
4. 取得实际映射接口后，引入 map/unmap_device 及 DMA 地址段查询。
   从 topology 得到每个实际 NVMe 成员对应的 DMA master，处理读写方向；
   同一内存在不同成员上可能有不同映射，不能先生成一份全局地址表。
5. `ubdio_mem_ubmem.c` 接入真实 acquire/release 和共享引用缓存。
   首版同进程 simple mode 有机会沿用 addr/size UAPI；若要 grant mode，
   另加明确 access_ctx 参数，不能复用 UBDIO 的 mem_fd 解释。
6. 增加明确的后端选择及查询能力。选择 UBMEM 后失败要如实返回，
   不静默回退 CANN，保证测试测到的是选中的后端。

本轮没有修改生产后端，也没有添加假 HAL、stub 或空实现占位。

## 精简验证范围

- 复用现有真实 HBM CRC 程序，在 CANN/UBMEM 下各运行临时和注册路径，
  选一个非零偏移、跨边界范围；不复制整套矩阵。
- UBMEM 特有：相同范围重复/并发使用，验证共享 acquire 和最后一次 release。
- UBMEM 特有：在途失效及 owner 退出，验证新提交被拒绝、DMA 排空后释放。
- 若存在按设备映射，补一个双 NVMe 成员用例验证映射归属与释放时机。

测试须在地址映射契约确认并实现后进行；本轮未运行这些设备测试。
