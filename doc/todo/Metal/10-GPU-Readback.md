# 10 — GPU 异步读回（`map` / `unmap` 与 Staging 池）

> **所属总纲**：[Metal-Renderer-Backend-todo.md](./Metal-Renderer-Backend-todo.md)
> **最低前置**：[07 — 纹理子资源与 Mip](./07-Array-Cube-Mip-RT-Subresource-And-Mips.md)
> **任务**：`P1-14` · **状态**：实施计划，未实施 · **粗估**：3～5 人天（不含待批准项）

## 1. 目标与现状

`MetalContext` 的两种 `map` 和 `unmap` 目前均返回不支持。按 `T3DRHIContext.h` 实现帧内录制、帧后消费，支持线性缓冲和非深度纹理；实际链路可用后才置 `supportsReadback = true`。结构化缓冲在 12 接入并复测，不是本篇前置。

## 2. 改动范围

- `source/Plugins/Renderer/Metal/Source/T3DMetalContext.mm`：`Impl`、`fillCapabilities`、帧提交/销毁、读回接口。仅在 `Metal/Tests/` 扩展 01 计划新增的 macOS `MetalRHIProbe.app`，新增独立 RHI 用例 `readback`。
- E-5b 只允许在 `source/Samples/32-HiZOcclusionApp/HiZOcclusionShaders.cpp` 补 Metal 选择与 MSL 源码。该 App 虽有 `MACOSX_BUNDLE` 目标，仍缺 macOS 运行时打包；补打包或改样例逻辑属 E-10，待确认。不改 Core、其他后端或工具链。

## 3. 实现与错误处理

### 3.1 票据和录制

按 `T3DRenderConstant.h` 的 `ReadbackHandle` 建请求表：以 `index` 定位、`generation` 防旧票据误领，保留无效下标 `0xFFFFFFFFu`。每项强持有源资源当前版本、Shared staging 与所属 `MTLCommandBuffer`，记录提交/完成状态、错误、偏移、紧凑和对齐步距、总字节数。按容量分桶缓存空闲 staging，限制缓存总量。

两个重载仅在 `beginRender` 与 `endRender` 之间接受请求。校验 `src`、RHI/原生对象、类型及 `getCPUAccessMode() & kCPURead`；校验或分配失败记录原因并返回 `ReadbackHandle::invalid()`。先落实待清除、结束前一 encoder，再在当前命令缓冲用 Blit 录制快照，结束 Blit；不等待、不自行提交。录制失败撤销票据，已被 GPU 引用的资源延迟回收。

### 3.2 `ReadbackHandle map(RenderBuffer *src, size_t offset, size_t size)`

VB、IB、CB 按逻辑字节范围读取，动态缓冲还要加当前版本的物理基址，不能读到相邻帧。先验 `offset < length`，`size == 0` 取 `length - offset`，否则要求 `size <= length - offset`。按 Metal 要求对齐拷贝范围；必要时使用有边界保护的填充存储并记录首字节偏移，不能越界或把补齐字节交给调用方。

### 3.3 `ReadbackHandle map(RenderBuffer *src, const ReadbackRegion &region)`

- 按 `mipLevel` 计算实际尺寸；`arraySlice` 每次选一层或一个 Cube 面（`cubeIndex * 6 + face`），3D 要求层号 0，沿 Z 取体切片。`offset`、`size` 是纹素坐标，拒绝非有限、负数、非整数和越界；尺寸为 0 的分量取该轴剩余范围。校验 1D/2D 未使用的轴。
- 支持前置阶段已开放的 1D、2D、数组、3D、Cube/CubeArray。BC 按设备格式支持和块边界校验，覆盖末端小 mip；用 `PixelFormatUtil::getRowPitch/getRowCount` 算紧凑行距与行数。按 Metal 的 `destinationBytesPerRow`、`destinationBytesPerImage` 规则安排拷贝，检查对齐、乘加溢出及分配上限。
- MSAA 颜色先确保本次写入已 Resolve，再从有效的单采样结果拷贝；无可用结果则拒绝，不依赖已丢弃的样本。深度/模板读回是可选扩展，本期拒绝；不能将实际映射的 `Depth32Float_Stencil8` 按 D24S8 直接拷出。

### 3.4 `TResult unmap(ReadbackHandle handle, Buffer &dst)`

先 `dst.release()`，失败也保持为空。无效、过期、重复消费返回 `T3D_ERR_INVALID_PARAM`；不支持返回 `T3D_ERR_NOT_IMPLEMENT`。有效票据只消费一次；`endRender` 后才等待对应已提交命令完成。未录制、未提交或提前消费返回 `T3D_ERR_FAIL`，不得等待未提交命令或拆帧。GPU 错误记录 `status/error` 并走现有设备丢失处理，禁止返回旧数据。

成功时按紧凑总量分配 `dst.Data`、设置 `DataSize`；线性按指定范围拷出，纹理逐 Z、逐行去掉填充，调用方最终 `release()`。分配失败返回错误。成功、失败都移除已消费请求；只有 GPU 结束使用且数据不再待领才可归池。异常退帧和销毁时收束未提交/在途命令、废弃遗留票据并释放池，不能按帧号盲目复用。

## 4. 验收命令与判据

实施后，在仓库根沿用总纲 §2 同一 Bash 会话及 Metal Validation 设置：

```bash
metal_build MetalRenderer MetalRHIProbe
metal_run MetalRHIProbe readback
```

1. **构建/启动**：两个目标成功，确认 Probe 实际加载 macOS Metal、成功提交帧。
2. **功能命中**：VB/IB/CB 非零偏移与读到末尾；非对齐行、局部 mip、数组层、Cube 面、3D 多切片、MSAA Resolve，以及设备支持的 BC。对同一 RT 清两次、各录一次，帧后逆序消费；跨帧复用槽，验证无权限、越界、提前消费、重复/过期票据和失败清空 `dst`。
3. **结果**：逐项记录执行数、实际字节数及首个差异，与已知图案/CPU 参考值核对。输出 `CASE readback PASS`（退出 0）或 `CASE readback FAIL`（非零）。必测项零执行、回退、SKIP、数据不符或 Validation 报错均不得 PASS。

样例具备 MSL 和运行包后独立复测，缺条件记阻塞，不能代替 Probe：

```bash
metal_build TextureUpdateApp ReflectionProbeApp &&
metal_run TextureUpdateApp &&
metal_run ReflectionProbeApp
```

以下三项分别按条件运行：ReversedZ 和 HiZ 须各自完成 E-10 打包，ClearColorMRT 须完成 E-9 的 HUD 依赖。一个样例受阻不应挡住其他样例。

```bash
metal_build ReversedZApp && metal_run ReversedZApp
metal_build ClearColorMRTApp && metal_run ClearColorMRTApp
metal_build HiZOcclusionApp && metal_run HiZOcclusionApp
```

核对真实读回日志：纹理更新、Cube 缩放/跨格式、Reversed-Z 与常规 Z 的两张**颜色 RT**、MRT 各附件，以及 HiZ 的 `copyTexture`。`supportsSamplerMinMax = false` 时软件归约不能证明硬件 Min/Max。只启动或只有负例通过不算读回成功。

## 5. 任务清单

- [ ] `P1-14`：实现两种 `map`、票据世代、Staging 池和帧后 `unmap`。
- [ ] 验证布局、Resolve、失败清理及并发在途请求，按实际支持开启能力。
- [ ] 新增并运行 `readback`；分列样例复测结果和 E-9、E-10 阻塞。
