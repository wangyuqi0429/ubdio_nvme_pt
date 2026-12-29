# UBDIO 第一阶段：CANN 内存后端隔离

本阶段将内核中的 CANN 内存操作集中到一个后端。当前 NVMe 路径仍使用 CANN。
新增的独立 UBMEM Host 资源接口见 [UBMEM 资源实现](ubdio_ubmem_api.md)，
它取得 UBA/EID/token，不接入 NVMe 地址段路径。用户态 ACL/HBM 分配不属于本阶段。

950DT 实机的 UBMEM provider 与当前 pin/地址段假设存在差异，详见
[实机接口核验及适配方案](ubdio_ubmem_950dt.md)。

```text
ubdio_dev.c                     注册、IOV 转换、I/O 生命周期
    |
    v
ubdio_mem.h / ubdio_mem.c        不透明句柄、范围校验、后端调用
    |
    v
ubdio_mem_backend.h             内部 ops 和句柄基类
    |
    v
ubdio_mem_cann.c                HAL 符号、页表校验、地址翻译、释放
    |
    v
ubdio_cann_abi.h                保留供应商 ABI 类型和符号名称
```

## 如何阅读代码

1. 从 `ubdio_mem.h` 开始。`pin()` 返回拥有所有权的句柄，`unpin()` 消耗句柄。
   查询的 offset 相对于最初请求的地址，而不是对齐后的地址。
2. 看 `ubdio_mem.c` 的范围和溢出校验。当前固定选择 CANN，没有运行时切换。
3. 看 `ubdio_mem_cann.c` 的 `cann_pin()`。它取得 HAL 页表，检查版本、页大小、
   页数量和 PA 扇区对齐，然后保存后端私有数据。失败时回滚已取得的页表。
4. 看 `cann_get_span()`。它把请求范围内的 offset 转成页索引和页内偏移，
   每次返回不跨设备页边界的地址段。`max_spans()` 给出输出段数的安全上界，
   供主流程预先分配数组；相邻地址段仍可以合并。
5. 回到 `ubdio_dev.c`，跟踪 `get_pa_iov()` 和 `get_registered_pa_iov()`。
   两条路径都通过 `ubdio_mem_append_spans()` 转成 NVMe 流程使用的 PA IOV。

## 两条路径的所有权

临时内存：每个 IOV 调用一次 pin，句柄保存在 `ubdio_pinned_pa.mems`。
生成 PA IOV 失败时，释放所有已成功取得的句柄。提交后的完成路径仍将实际
unpin 留到原来的回收时机，避免在 softirq 中调用可能睡眠的后端释放函数。
连续地址只在同一个 IOV 内合并，保留原有行为。

注册内存：每个 `ubdio_mem_region` 持有一个句柄；I/O 取得内存表的
`percpu_ref`，查询时复用已有句柄。RCU、内存表引用计数和释放工作队列继续
控制释放时机。注册路径保留跨 IOV 合并连续地址的行为。
原先依赖最小页大小的数组估算，改为逐个子范围调用 `max_spans()`，然后填充。

debugfs 通过 `get_info()` 读取对齐地址和页大小，仅用于诊断；地址翻译不依赖
这些元数据。模块卸载先等待 RCU 和释放工作队列，再释放后端 HAL 符号引用。

## 边界与后续扩展

- 输出地址仍是当前 CANN 提供的 peer 地址。本次没有增加按目标 PCIe 设备执行
  的 DMA/IOMMU 映射，也不能据此推断任意设备都能访问这些地址。
- CANN 的主动失效回调沿用原来的空实现。需要支持内存撤销时，必须进一步设计
  停止新提交、排空在途 I/O 和解除映射的协调流程。
- PA 对齐校验统一提前到 pin 阶段；非法临时页表可能比原来更早返回错误。
- 后续可实现 `ubdio_mem_ubmem.c`，让其私有对象包含 `struct ubdio_mem` 并提供
  同一组 ops。需先确认 UBMEM 的地址类型、导出/导入、目标设备映射和失效契约；
  若其要求目标设备上下文，必须扩充接口，不能直接把某个 UBMEM 地址当作 PA。
- 供应商 ABI 中的 `p2p` 名称保留以匹配外部模块；项目接口使用 UBDIO 命名。

## 真实设备验证要求

本次修改尚未在目标 Linux 内核和真实 CANN/NPU 设备上验证。
后续验证需满足以下条件：

1. 使用目标设备对应的 Linux 内核构建目录编译 `ubdio.ko`，确认本地
   `ubdio_cann_abi.h` 的函数签名和结构布局与目标 CANN 官方头文件一致。
2. 由真实 CANN 驱动提供 HAL 符号，然后加载 `ubdio.ko`。
   项目内的 HAL 模拟实现及其模块构建入口已删除。
3. 通过设备支持的 ACL/CANN API 分配真实 HBM，向 UBDIO 传入其地址，
   分别验证临时内存和注册内存路径的读写数据一致性、子范围和跨页访问。
4. 验证异步完成、注销期间的在途 I/O、错误回滚以及进程退出后的资源释放；
   关闭设备和注册句柄后验证模块卸载，并与隔离前比较性能。

原有 CMB 测试流程已停用：依赖 `test/common.sh` 的脚本在工作目录初始化时
直接报错退出，不执行模块加载或设备操作；VM 总入口也直接退出。
历史测试主体保留供参考，尚未转换为真实 CANN/HBM 的验证入口。
