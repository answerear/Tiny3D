# 02 — 无 Draw 清屏、裁剪、三帧同步与状态重置

> **状态**：计划，未实施、未验收。所属[总纲](./Metal-Renderer-Backend-todo.md)；前置：[01 — 首帧管线与测试探针](./01-ARC-Fix-And-Basic-Pipeline.md)。
>
> **任务**：`P0-10`、`P0-11`、`P0-12`、`P1-9`、`P1-10b`。粗估 **4～6 人天**（含探针用例与验收，不含待批准项）。
>
> **范围**：`source/Plugins/Renderer/Metal/`（下称 `Metal/`）的上下文、缓冲包装、格式映射与 `Tests/`。E-5a 仅补 `source/Samples/22-DynamicBatchApp/DynamicBatchApp.cpp` 和 `Common/SampleShaders_msl.h` 的 macOS MSL。不得为测试改 Core；RmlUi 接入 E-9、额外样例逻辑或打包 E-10 必须先确认。

## 1. 目标与依赖

即使没有 `beginPass` 和 Draw，清屏也要写到请求时的目标；同一帧内多次写动态缓冲，已编码的绘制仍要看到各自版本。复用 01 规划的 `MetalRHIProbe.app`，新增 `clear-switch`、`dynamic-write`。本篇不依赖 03 的离线资源、04 的阴影或 10 的 RHI 读回。

## 2. 关键实现与错误路径

### 2.1 按目标提交清屏（`P0-12`）

`Source/T3DMetalContext.mm` 目前把 pending 标志放在 `Impl`，`ensureEncoder()` 在创建 encoder 前就清标志；切 RT 和帧末只结束已有 encoder。`beginPass()` 自身会创建 encoder，所以“没有 Draw”不一定触发漏清路径。

1. `clearColor` 三个重载及深度、模板清除先校验目标、附件和可写部分，沿用 `checkClearColorAttachment`、`checkClearColorArray` 与 `filterDepthStencilClear`。无绑定目标不排队，非法索引或资源按契约返回错误。结束此前绘制的 encoder，按当前目标和附件分别记录清除值；未被消费前同一分量最后一次有效，不能连带覆盖其他分量。
2. `ensureEncoder()` 在正常 `beginPass` 或 Draw 时消费请求，指定分量用 `MTLLoadActionClear`，需保留的其余分量用 `Load`。创建成功后才清对应标志。新增返回 `TResult` 的 `flushPendingClears()`：无请求直接返回，否则在原目标上 `ensureEncoder()`、`endEncoder()`，不要求 PSO、shader 或 Draw。
3. `setRenderTarget` 先校验候选目标，在替换旧 RT、附件或窗口前完成旧 encoder 和 pending 清屏；解绑、`resetRenderTarget`、`reset()`、`endPass` 以及 `endRender` 的 present/commit 前共用这条路径。[05](./05-Blit-CopyTexture-And-CopyBuffer.md) 的复制也须先提交待清请求。失败时不切到新目标、不把旧标志带过去；返回原错误，无法继续的帧统一中止并回收资源，不能靠下次 `beginRender` 静默清空。
4. 跨 Pass 仍需读取的单采样颜色、深度、模板均 `Store` 后 `Load`，不能对后两者一律 `DontCare`。重开 Pass 不重复 clear。多采样保留和 resolve 由 [04](./04-Shadow-DepthOnly-And-MSAA.md) 完成。

### 2.2 窗口模板、格式和裁剪（`P1-10b`、`P0-11`）

- 窗口无显式深度附件时，按实际 drawable 尺寸和采样数创建或重建 `MTLPixelFormatDepth32Float_Stencil8`，沿用 `HasStencil` 分支绑定同一纹理到深度和模板，分别设置 load/store，向 PSO 提供真实格式。保留显式附件；创建失败返回 `T3D_ERR_METAL_TEXTURE`，不能悄悄去掉模板。
- `Source/T3DMetalMapping.mm` 的 `MetalMapPixelFormat` 未知格式记录错误并返回 `MTLPixelFormatInvalid`；`createRenderTexture` 和 `createPixelBuffer1D/2D/3D/Cubemap` 均须在构造描述符前检查并返回 `nullptr`，不得代用 BGRA8 或返回空壳。
- `setScissorRect` 保留有符号原点和原始宽高。`applyEncoderState` 仅在 `RasterizerDesc::ScissorEnable && hasScissor` 时，用有符号 64 位计算 `[x,x+w) × [y,y+h)` 与实际附件像素范围的交集，再转 `MTLScissorRect`。例如 `x=-3,w=5` 仅余 2 列。禁用或未设置时恢复全目标；光栅状态、目标或 encoder 改变时重算。
- 空交集设置 `scissorEmpty`，索引与非索引、实例与普通绘制均跳过原生 Draw，返回 `T3D_OK`；恢复有效区域后可再次绘制。禁止提交零面积或越界矩形，不能因裁剪而丢弃整附件清屏。

### 2.3 三帧限流和失败回收（`P0-10`）

- `Impl` 用初值 3 的 `dispatch_semaphore_t` 限制在途帧，记录可用帧槽和本帧是否持票。`beginRender` 拒绝重入，检查窗口与队列，获票后取空闲槽、drawable 和 command buffer；逐项判空。不能只凭帧号取模认定该槽已完成。
- 提交前失败（含取 drawable、建命令缓冲、清屏失败及中止）统一结束编码、整理调试组，释放已取 drawable、槽和票，清除本帧引用。`Agent::renderOneFrame` 未根据 `beginRender` 返回值短路，失败后再调用 `endRender` 必须安全报错，不能二次 signal。
- 成功提交后只由 `addCompletedHandler` 回收该槽、在途引用和票，成功与 GPU 错误都恰好归还一次。回收逻辑独立于现有设备丢失回调的条件和早退，捕获可独立存活的同步状态，不解引用已析构 `Impl`。保留 `CallbackGuard` 保护设备报错；销毁时处理未提交帧，不持锁等待回调。

### 2.4 动态 VB/IB/CB 版本（`P0-10`）

1. `writeBuffer` 当前直接 `memcpy` 到同一共享缓冲。后端也须检查资源及原生指针、非空且非零源数据、线性缓冲类型、非 `Usage::kImmutable` 和 `kCPUWrite`；`discardWholeBuffer` 要求 `dstOffset==0`。先查 `dstOffset <= capacity`，再查 `DataSize <= capacity - dstOffset`，同时核对原生长度。按情形返回 `T3D_ERR_INVALID_POINTER`、`T3D_ERR_INVALID_PARAM`、`T3D_ERR_OUT_OF_BOUND` 或 `T3D_ERR_METAL_BUFFER`；失败不改变当前版本。
2. 在 `Include/T3DMetalRenderBuffer.h`、`Source/T3DMetalRenderBuffer.cpp` 管理逻辑资源的最新版本、偏移和代次，原生对象沿用 `MetalAssign` / `MetalRelease`，ObjC 类型留在 `.mm`。可用三帧分配池加帧内追加区。每次 discard 取未被引用的新区，**同一帧的第二次 discard 也不能覆盖第一次 Draw**。空间不足另分配或明确失败，不能回绕覆盖。
3. 局部写以最新有效内容为基准。旧版本已用于本帧或在途帧时，先复制完整有效内容到新版本，再覆盖指定区间；未写字节保持原值。不能假定 Core 总有 CPU 镜像，或只在每帧首次写时复制。帧外初始化、跳帧复用、跨帧只读也要跟踪最新版本，最后一个使用者完成前不得回收。
4. 写成功后原子式切换版本，给 01 的 VB 和 VS/PS Pending 引用置脏，IB 在每次索引绘制时解析最新版本。实际地址叠加分配基址与 VB offset、IB 起始索引字节偏移或 CB range，校验范围和 CB 的 256 字节对齐。测试须覆盖绑定后再写且不重新调用 setter。

### 2.5 重置与样例边界（`P1-9`、E-5a）

- `reset()` 先按 §2.1 落实旧目标清屏，再解除目标、附件、格式和采样状态；清空 VS/PS Pending 及 dirty mask、VB/IB、顶点声明、shader 和管线状态引用，恢复图元、视口、裁剪及 pending 标志。按 `RHIContext::setBlendConstant` 契约保留 `blendConstant`，新 encoder 重发；不提前释放在途数据，不在 reset 提交整帧。
- `DynamicBatchApp.cpp` 的 `buildShadowPass` 和 `buildForwardPass` 目前缺少 macOS 分支，新增 Shadow VS、Forward VS/PS 的声明与 MSL 源码、长度。仅 VS 的 ShadowCaster 留到 [04](./04-Shadow-DepthOnly-And-MSAA.md) 复测。HUD 经 Core `UICanvas` 接入，可独立于阴影验证。专用样例 `21-RmlUiApp` 留到 [03](./03-MSL-Reflection-And-Console-Toolchain.md) 资源就绪且 E-9 获批后；两者均非本篇验收依赖，不删 HUD、不绕过阴影来换取通过。

## 3. 四层验收

实施后，在仓库根目录沿用总纲 §2 同一 Bash 会话及验证环境。`01-HelloApp` 的启动回调只写日志，确认启动后正常退出。

```bash
metal_build MetalRenderer HelloApp MetalRHIProbe
metal_run HelloApp
metal_run MetalRHIProbe clear-switch
metal_run MetalRHIProbe dynamic-write
```

1. **构建**：目标全部成功，两个 App 均含本次 Metal 插件，探针已注册两个用例。
2. **启动**：确认 Metal 设备、窗口与 drawable。`01-HelloApp` 只作启动冒烟；即使窗口有颜色，也不能证明执行过清屏。
3. **功能命中**：探针经真实 RHI 录制，使用 01 的测试侧观测与 GPU 完成后像素比对，分项记录次数。
   - `clear-switch`：单独一帧显式绑窗口、清屏、直接 `endRender`，断言未调 `beginPass`、Draw 数为 0、清屏 Pass 数大于 0；在 present 前采集 drawable 像素并核对指定颜色。另测离屏 A 清红 → 切 B 清绿 → `resetRenderTarget`，再测清屏后直接 `reset()`，逐目标核对颜色。跨 Pass 分别验证深度和模板保留、窗口模板测试、负原点/极大范围/空交集/禁用裁剪和 reset 后无残留但混合常量保留；非法附件和未知格式必须拒绝。
   - `dynamic-write`：连续运行至少 60 秒且跨多轮三帧槽，动态 VB/IB/CB 分别在同帧执行“discard 写 A → Draw → discard 写 B → Draw → 局部改 C → Draw”，比对三个区域的几何与颜色、未改区和跨帧复用值。另测权限、偏移、越界拒绝；在 Metal 测试配置中注入取 drawable、建命令缓冲、建 encoder 失败及完成回调错误分支，核对每次获票和归还，排空后 3 槽可用，无死锁或重复释放。
4. **结果**：须有 `CASE clear-switch PASS`、`CASE dynamic-write PASS`、零退出码和逐项预期/实测记录，Metal API/Shader Validation 零错误、零断言。无 Draw、空裁剪及拒绝路径也须有正向命中证据；必测项零执行、回退、`SKIP`、超时或缺失证据均不得 PASS。

## 4. 执行清单

- [ ] `P0-12`：无 Draw、切 RT、解绑、reset 与帧末均在原目标落实清屏，跨 Pass 保留内容。
- [ ] `P1-10b`、`P0-11`：窗口模板、未知格式拒绝及裁剪开关和边界通过。
- [ ] `P0-10`：帧票与在途引用成对回收，同帧多次 discard、局部写和跨帧复用正确。
- [ ] `P1-9`：reset 清状态并保留混合常量。
- [ ] E-5a：补齐 DynamicBatch 的三段 macOS MSL，登记后续联测条件。
- [ ] 留存 `01-HelloApp` 启动和两个探针用例的四层验收证据。
