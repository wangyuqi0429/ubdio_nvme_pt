# 950DT 上的 UBMEM 资源和 HPA 查询

本阶段仅在独立的 `ubdio_ubmem.ko` 中查询已登记 HBM 的地址。使用设备已有的
`ubdevshm` 和 `asdrv_svm` 导出接口，无需修改内核或厂商驱动。通用后端选择、
libubdio 注册 ioctl、IOMMU 和 NVMe 提交路径保持原样。

## 同一段 HBM 的两次查询

1. HBM 所属进程先通过真实 provider 登记 segment。使用分配时的 device VA 和
   长度调用 `ubdio_ubmem_acquire`，不能传 `halHostRegister` 的 dst。
   资源表按 TGID、device VA、长度共享引用。
2. `ubdio_ubmem_query` 返回 provider_uba、EID、token_id 和权限。
   原接口字段 uba 与 provider_uba 共用存储。原始 mem_uba 留给 ubdevshm 释放。
3. 在同一 TGID 调用 `ubdio_ubmem_get_span(mem, offset, bytes, &span)`。
   内核对原登记范围调用 `hal_kernel_p2p_get_pages`。在已确认使用 UB 连接的
   950DT 上，驱动内部执行 UBMM 映射和 Decoder 转换。UBDIO 只取
   `pages_info[offset / page_size].pa` 加页内偏移。返回长度不超过本页剩余长度。
   offset 可以在页内。原登记范围必须符合 HAL 对齐要求，模块不会向外扩大范围。
4. 检查返回值，成功后才读取 span.hpa、span.size 和 span.page_size。
   HAL 符号不可用时，HPA 查询返回 -EOPNOTSUPP，provider 查询仍可使用。
   HAL 调用错误原样返回，不自动切换后端。

HAL 页表没有连接类型、Decoder UBA、mem_id、池内偏移或 update_cnt。
部署前必须确认目标 NPU 使用 UB 连接，不能将其他拓扑的 HAL 返回值视为 Decoder HPA。
当前没有从这张页表取得同一映射的 Decoder UBA，不能用 provider_uba 替代，
也不能把 HPA 反推为 UB 地址。向 UB 侧输出 Decoder UBA 仍待接入。

## 快照和释放

每次 get_span 都先归还上一次的页表，再向 HAL 重新查询。当前页表保留到下次
查询或最终释放，仅用于维持映射引用。这样无需在内核中解析 /proc，也不会复用
上次查询的 HPA。代价是每次都要重新映射整段资源。查询过程中或返回后发生的
Decoder 更新没有原子保护，不能把多次查询拼成有一致性保证的 DMA 地址表。

失效回调使资源从 ACTIVE 进入 REVOKING，新查询返回 -ESTALE。非 owner 上下文
不代为释放。owner 必须在退出前归还引用，否则可能阻止模块卸载。
普通借用方调用 `ubdio_ubmem_release`。需要串行拆除 segment 时，所有者先归还
其他引用，再调用 `ubdio_ubmem_begin_release` 释放 UB 资源，注销自己的 segment，
最后调用 `ubdio_ubmem_release` 归还 HAL 页表，解除其他 Host 映射并释放 HBM。
释放失败保留引用，须由 owner 重试。当前没有 DMA 提交或在途 DMA 排空。

## 实机探针

```sh
make mod_ubmem UBDIO_UBMEM_PROBE=1 W=1
make -C test ubdio_ubmem_probe.so
```

加载资源模块和探针模块后，在已登记 HBM 的 owner 进程调用
`ubdio_ubmem_probe_mapping_range(addr, size, offset, bytes, &result)`。
结果结构见 `test/ubdio_ubmem_probe_uapi.h`。该探针在同一次 ioctl 内查询
provider 和 HAL，返回前已释放自己的引用。结果仅用于诊断，不能交给 NVMe。
