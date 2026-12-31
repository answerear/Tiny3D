# 12 — `MetalStructuredBuffer`、Compute Pipeline / Encoder 与 CS UAV

> **所属总纲**：[Metal-Renderer-Backend-todo.md](./Metal-Renderer-Backend-todo.md)
> **最低前置**：[10 — GPU 异步读回](./10-GPU-Readback.md)
> **任务**：`P1-11a`、`P1-12` · **状态**：后端已实施并验收；样例集成部分完成，E-3/E-4/E-10 仍阻塞 · **粗估**：7～10 人天（不含待批准项）

## 1. 目标与现状

`MetalContext::createComputeShader` 目前只尝试编译函数，失败仍可能返回空壳；CS 绑定、结构化缓冲、派发、屏障及计数拷贝均不支持，ClearUAV 沿用基类。计划用显式 MSL 和 RHI 读回验证从资源创建到计算结果的完整路径。PS UAV 和间接绘制留给 13。

## 2. 改动范围

- `source/Plugins/Renderer/Metal/`：在 `T3DMetalRenderBuffer.h/.cpp`、`T3DMetalShader.h/.cpp` 增加资源和 PSO 所有权；`T3DMetalContext.h/.mm` 接入创建、绑定、派发、同步、清除及能力探测；扩展 03 计划的 Metal 反射。仅在 `Metal/Tests/` 给 01 计划新增的 macOS `MetalRHIProbe.app` 加独立 RHI 用例 `compute-uav`。
- E-5b 只允许补 `20-ComputeApp` 和 `23-HDRApp` 对应的 MSL 选择与源码。跨编译规则（E-4）、样例掩码、执行逻辑或打包（E-10）均待确认；不改 Core、其他后端，独立验收不依赖这些审批。

## 3. 实现与错误处理

### 3.1 入口、绑定和组内尺寸

- 为每个 `kernel` 明确入口、逻辑 `b/t/s/u`、真实 `[[buffer/texture/sampler(N)]]`、读写类型、数组长度及计数器关联。按 03 的映射绑定 `device` 指针及 `access::write/read_write` 纹理，Debug 用 `MTLComputePipelineReflection` 核对。CB、SRV/UAV buffer 和隐藏计数器不得互撞或占用预留 VB 槽 `23..30`。同一阶段的纹理索引也要去重。缺映射、冲突、越限或编译/PSO 创建失败时记录入口和原因，返回错误或 `nullptr`。
- `numthreads` 是每组线程数。优先使用可信的 `ShaderVariant::getThreadGroupSize`，手写测试内核用与入口配对的显式元数据，经现有 `setThreadGroupSize` 传入；离线产物须保留 HLSL `numthreads` 或已解析的 SPIR-V `LocalSize`。不能从普通 MSL 文本、`threadExecutionWidth` 或 PSO 最大线程数猜测。缺失、为零或冲突时拒绝派发。
- SC（`ShaderCrossCompiler` / `scc`）与 HLSLCross 的集成另验。`T3DSpirvCrossDriver.cpp` 的 MSL 分支目前只显式重排 `separate_images`、`separate_samplers`；不能假设计数器一定是 `atomic_counters`，或 `storage_buffers/images` 与 HLSL 槽号天然一致。若须调整工具链，记录最小冲突样本，待 E-4 确认；Probe 使用自带明确映射的 MSL。

### 3.2 缓冲与绑定（`P1-11a`）

1. 新增 `MetalStructuredBuffer : RHIStructuredBuffer`，实现 `getNativeObject()`。按 `StructuredBufferDesc` 校验 `kStructured`（步长为 4 的正倍数）、`kByteAddress`（4 字节单元）和 `kTyped`（格式与元素字节数匹配，具备 `kFormatSupportTypedBuffer`）。检查 `elementSize * elementCount` 溢出和设备上限，用 `getBuffer()` 取初始数据，不能读已清空的 `desc.buffer`。支持动态写、`copyBuffer`、`kCPURead` 读回及 `setDebugName`。
2. `hasUAVCounter()` 为真时为结构化 UAV 增设独立的 4 字节原子计数器，初值 0；Append/Consume 与显式 Counter 分开验证。`set{VS,PS,CS}StructuredBuffers` 接受 SB 及有 `kGPUShaderResource` 的 VB/IB，按阶段与纹理 SRV 协调逻辑槽。CS 缓存 shader、CB/范围、纹理/子资源、sampler、SRV、UAV；切换 encoder 重新绑定，`nullptr` 解绑，`reset` 清空。
3. `setCSUnorderedAccessBuffers` 先整批校验，再变更状态。非空资源须有有效 RHI 对象、`Usage::kStatic` 和 `kGPUUnorderedAccess`。`initialCounts`、`subresources` 各为空或与资源数相同；非纹理用默认子资源，纹理 `mipCount` 只能为 0/1，按单 mip 和合法层范围建可写视图。拒绝不兼容的重叠读写，允许不同 mip。空计数数组或 `kKeepUAVCounter` 保留原值，显式初值在绑定时按命令顺序用 staging + Blit 写入一次，重绑不得重置。
4. `copyStructureCount(RenderBuffer *dstBuffer, size_t dstOffset, RenderBuffer *srcBuffer)` **目标在前**。检查源为带隐藏计数器的 SB、目标为可写线性缓冲、偏移 4 字节对齐且至少剩 4 字节。结束写入 encoder 后 Blit 复制计数器的 4 字节，保留相邻数据，不回 CPU。

### 3.3 派发与设备上限（`P1-12`）

- `MetalComputeShader` 持有有效 `MTLFunction`、`MTLComputePipelineState` 及组内尺寸。`dispatch(gx, gy, gz)` 的参数是**组数**，各轴须在 `1..maxDispatchGroupCount[i]`，按设备网格约束设置保守上限并检查组数乘组内尺寸。`maxThreadsPerThreadgroup` 对应 **`maxComputeGroupSize[3]`**，组内乘积另受 PSO 的 `maxTotalThreadsPerThreadgroup` 限制；静态加动态共享内存不超 `maxComputeSharedMemory`（`maxThreadgroupMemoryLength`）。
- 先落实待清除并结束冲突 encoder，再开 Compute encoder，绑定 PSO 与资源，调用 `dispatchThreadgroups:threadsPerThreadgroup:`。`dispatchIndirect` 要求线性 `kGPUIndirectArgs`、4 字节对齐、剩余至少 12 字节；核验 `DispatchIndirectArgs` 与 `MTLDispatchThreadgroupsIndirectArguments` 的三项 `uint32_t` 组数布局。同步 GPU 参数生产者后调用 `dispatchThreadgroupsWithIndirectBuffer:indirectBufferOffset:threadsPerThreadgroup:`，由生产者保证组数有效。
- `fillCapabilities` 分别核实 `supportsCompute`、`supportsStructuredBuffer`、`supportsUnorderedAccess`、`supportsAppendConsumeBuffer`、`supportsIndirectDispatch` 和 `supportsUnorderedAccessClear`。结合设备限制与绑定预算设置 `maxUnorderedAccessSlots`（总区间）、`maxImageUnorderedAccessSlots`（纹理/Typed）、`maxCounterUnorderedAccessSlots`（带计数器），逐槽检查，不能仅看资源个数。
- 在 `GetMetalFormatSupport` 按实测读写类型、设备 tier 和视图能力逐格式设置 `kFormatSupportUnorderedAccess`、`kFormatSupportTypedBuffer`，相应总开关关闭时清位。纹理创建补 `MTLTextureUsageShaderWrite`，需要时加读和视图用途；拒绝 MSAA、深度、压缩 UAV。不能把可采样等同于可写。

### 3.4 同步、清除和错误

- `uavBarrier(buffers)` 同步指定资源，空表覆盖当前所有 CS **和 PS** UAV，含计数器。支持时在 encoder 内用资源/作用域屏障；否则结束写入 encoder，基于同队列受跟踪资源建立可见性，未跟踪资源须显式同步。确保后续 SRV、Blit、Indirect、读回看见写入，保留 PS 绑定；13 补测 PS 写入。
- 重写 `clearUnorderedAccess(RenderBuffer *, const uint32_t[4])` 与 `const float[4]` 重载，先调 `checkClearUnorderedAccess`。按 `UAVClearTarget` 缓存 Metal 清除内核：无类型的结构化、原始、VB/IB 只接受整数，按 16 字节模式重复并处理 4 字节倍数的尾部；Typed/纹理按实际通道，整数用整数重载，浮点、UNORM、SNORM 用浮点并按格式转换。纹理只清默认 UAV（mip 0 全部层/深度），不改其他 mip 和隐藏计数器，不污染用户 CS 状态。
- 能力关闭返回 `T3D_ERR_NOT_IMPLEMENT` 或 `nullptr`。间接参数/计数拷贝缺对象返回 `T3D_ERR_INVALID_POINTER`，区间越界返回 `T3D_ERR_OUT_OF_BOUND`；标志、对齐、绑定、清除类型和组数非法返回 `T3D_ERR_INVALID_PARAM`。编码或分配失败撤销临时资源并上报，不能返回假成功。

## 4. 验收命令与判据

实施后，在仓库根沿用总纲 §2 同一 Bash 会话及 Metal Validation 设置：

```bash
metal_build MetalRenderer MetalRHIProbe
metal_run MetalRHIProbe compute-uav
```

1. **构建/启动**：两目标成功；Probe 确认 Metal 设备、能力、三种槽位上限、格式位、实际 PSO 及组内尺寸。
2. **功能命中**：验证 VS/PS/CS SRV、三种 SB、纹理单 mip UAV、直接/间接派发、跨派发屏障、Append/Consume 与 Counter 保留/重置、非零偏移计数拷贝、两种 ClearUAV 和未触及区域。负例覆盖错类型、槽位越界、组数与组内尺寸越限、缺元数据、参数缓冲过短。
3. **结果**：帧内 `map`、帧后 `unmap`，整数逐字节、无序追加按集合、浮点按预设误差比对 CPU 参考。记录执行数和差异，输出 `CASE compute-uav PASS`（退出 0）或 `CASE compute-uav FAIL`（非零）。必测项零执行、SKIP、回退、读回不符或 Validation 报错均不得 PASS。

样例条件满足后单列集成复测：

```bash
metal_build ComputeApp HDRApp
metal_run ComputeApp
metal_run HDRApp
```

- `ComputeShaderSource` 在 `ComputeKernel.h`，`ComputeShaderSources.cpp::make` 填源码，`ComputeKernel.cpp::pickSource` 当前在 macOS 返回空。补 MSL 选择后仍有独立阻塞：`ComputeCases.cpp::currentBackendBit()` 将 Metal 归为 `kBackendOther`，`ComputeCases.h::kBackendAll` 不含该位，还有逐例 D3D11/GL4 白名单。`isCaseRunnable` 先查掩码，可能全 SKIP；新增 Metal 位、逐例放行或改执行逻辑须 E-10 确认。核查每项实际执行和 passed/failed/skipped，不能仅看 failed=0。
- 延后复测 05 的 HDR Compute Bloom：`HDRBloomComputeSources.cpp` 当前只选 D3D11/GL4。补 MSL 后要求至少两级、Compute/UAV、子资源视图及 HDR 格式 UAV 位，核实 `HDRBloomTonemapBehaviour` 的 `downsample / upsample run as compute` 日志、上下采样实际派发及输出；像素路径回退只算图形回归。

## 5. 任务清单

- [x] `P1-11a`：实现三种 SB、阶段绑定、计数、拷贝、读回和同步。
- [x] `P1-12`：实现 PSO、元数据检查、直接/间接派发、ClearUAV 与分项能力探测。
- [x] 新增并运行 `compute-uav`；复测 HDR Bloom，单列 SC 和样例 E-4/E-10 阻塞。

## 6. 验收记录

设备：Apple M1 Pro，macOS 26.7.3，Debug，Metal Validation 开启。构建目录 `source/xcode-metal-review`。

| 项 | 命令 | 结果 |
|---|---|---|
| 后端探针 | `MetalRHIProbe compute-uav` | `CASE compute-uav PASS`，退出 0，无泄漏。能力 compute/sb/uav/append/indirect/clear 均为 1；槽位 uav/image/counter=23；派发 6、间接 1、清除 1、计数拷贝 1、屏障 6。 |
| HDR Bloom | `23-HDRApp --frames=24` | `6 bloom mips in E_PF_R16G16B16A16_FLOAT`，`downsample / upsample run as compute`；`computeFrames=25, computeDispatches=250, pixelFallbackFrames=0`，退出 0。 |
| ComputeApp | `20-ComputeApp` | `0 passed, 0 failed, 42 skipped`。全部因 `backend not in case's backendMask` 跳过。粒子可视轨 MSL 已编译：`ComputeParticleUpdate/Cull` 组内尺寸 `(256,1,1)`，`ready=1 cpuFallback=0 cullReady=1`。 |

阻塞：

- **E-10**：`ComputeCases.cpp::currentBackendBit()` 将 Metal 归为 `kBackendOther`，`kBackendAll` 不含该位；未改掩码与执行逻辑。`failed=0` 不能当作样例功能通过。
- **E-3**：`scc -t msl_macos` 启动失败，缺少 `libFileSystemArchiveEditor.dylib`。
- **E-4**：跨编译 MSL 槽位、计数器与 `numthreads` 映射未验收。Probe 与样例使用手写 MSL。
- **13**：`supportsIndirectDraw=0`，PS UAV 与间接绘制留给下一章。
