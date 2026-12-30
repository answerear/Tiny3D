# 11 — GPU 查询（Occlusion / BinaryOcclusion / Timestamp）

> **所属总纲**：[Metal-Renderer-Backend-todo.md](./Metal-Renderer-Backend-todo.md)
> **最低前置**：[05 — Blit 与拷贝](./05-Blit-CopyTexture-And-CopyBuffer.md)
> **任务**：`P1-15` · **状态**：实施计划，未实施 · **粗估**：4～6 人天（不含待批准项）

## 1. 目标与现状

Metal 目前未重写查询创建与录制接口。计划按 `T3DRHIQuery.h`、`T3DRHIContext.h` 实现样本计数、二值遮挡与有硬件支持的 GPU 时间戳（G-07），各自报告能力。`supportsPipelineStatisticsQuery = false`、`supportsPredication = false`；二值查询不等于 GPU 条件渲染。查询结果经 `publish` 发布，不依赖 10 的读回。

## 2. 改动范围

- `source/Plugins/Renderer/Metal/`：新增 `Include/T3DMetalQuery.h`、`Source/T3DMetalQuery.cpp`（`MetalQuery : RHIQuery`，实现 `getNativeObject`），核对 Runtime 源文件收录。`Include/T3DMetalContext.h`、`Source/T3DMetalContext.mm` 接入查询、`fillCapabilities`、`ensureEncoder` 及帧完成处理。
- 仅在 `Metal/Tests/` 给 01 计划新增的 macOS `MetalRHIProbe.app` 增加独立 RHI 用例 `queries`。E-5b 仅可给 `source/Samples/26-OcclusionCullingApp/OcclusionCullingShaders.cpp` 补 Metal 选择和 MSL 源码；Core 遮挡改造（E-7）、样例逻辑或打包（E-10）均待确认，不作为实施前提。

## 3. 实现与错误处理

### 3.1 发起、发布与非阻塞读取

1. `createQuery(QueryType)` 调 `checkQueryType`，不支持或创建失败返回 `nullptr`。`beginQuery/endQuery(RHIQuery *)` 仅在帧内使用；空对象、错误配对、嵌套遮挡、时间戳调用 begin 返回 `T3D_ERR_INVALID_PARAM`。预检资源和槽位，耗尽则报错，不覆盖在途槽。
2. 非时间戳先 `markBegin(tag)`；所有类型在结束命令前 `markEnd(tag, serial)`。每次成功发起单独保留强引用、序号、命令缓冲和采样槽，不能只在对象里保留最后一个槽。未闭合查询跨帧时结束活动态并将该次作废。
3. 提交前注册完成回调；GPU 完成后解析本次结果，把完成记录交给串行发布路径，按发起顺序处理，过滤旧序号，调用 `query->publish(serial, status, result)`。避免回调与 `markEnd/resolve` 并发改写；复用前一帧槽位前先取走数据。取消提交、编码失败或 GPU 错误使已发起序号发布 `kInvalid`；销毁时排空或安全取消，防悬挂和永久 Pending。
4. `QueryStatus resolveQuery(RHIQuery *query, QueryResult &result)` 可复用基类；若须派发已完成记录，只做非阻塞处理，再转 `query->resolve(result)`。空对象或尚无成功 `markEnd` 为 `kInvalid`，最新序号未发布为 `kPending`，计时中断为 `kDisjoint`；**只有 `kReady` 改写输出**。没有 `wait` 参数，不提交、不等 GPU、不把轮询状态当 `TResult`。

### 3.2 遮挡查询

按设备和实际实现分别开启 `supportsOcclusionQuery`（Counting）和 `supportsBinaryOcclusionQuery`（Boolean）。每个在途帧独占 Shared `visibilityResultBuffer`（如 1024 个 8 字节槽，复用前清零），在创建 Render encoder **之前**挂到 pass descriptor。

begin 分配 8 字节对齐偏移，调用 `setVisibilityResultMode:offset:`；end 禁用。若中途重建 encoder，每段用新槽恢复模式，完成后计数求和、布尔取或；无法延续则明确使本次失败，不能漏算。按 `uint64_t` 读取，写入 `QueryResult::samplesPassed`，二值仅为 0/1。

### 3.3 时间戳

- 单点 `endQuery(kTimestamp 类型的对象)`。检查 API 可用性、`counterSets` 中的 `MTLCommonCounterSetTimestamp` 与 timestamp 计数器、`MTLCounterSampleBuffer` 创建和可用采样路径。macOS 11+ 用 `supportsCounterSampling:` 探测；无法保证调用位置的真实 GPU 采样则保持 `supportsTimestampQuery = false`。
- Render、Blit 以及后续接入的 Compute 分别要求 `AtDrawBoundary`、`AtBlitBoundary`、`AtDispatchBoundary`，对应 encoder 才能显式 `sampleCountersInBuffer:atSampleIndex:withBarrier:`。只有 `AtStageBoundary` 时须预配 pass 的 `sampleBufferAttachments` 并按调用位置切分、保留附件内容；未实现该路径不能据此开启能力。不得用 CPU 时钟或整帧时长冒充单点。
- 完成后 `resolveCounterRange:`，检查返回长度及 `MTLCounterErrorValue`；解析 `MTLCounterResultTimestamp` 到 `QueryResult::timestamp`，记录单位。若转纳秒，用有效的两组 CPU/GPU 同步样本及 CPU 时基校准，不假定 GPU tick 即纳秒。解析失败报 `kInvalid`，时间基不连续报 `kDisjoint`。

## 4. 验收命令与判据

实施后，在仓库根沿用总纲 §2 同一 Bash 会话及 Metal Validation 设置：

```bash
metal_build MetalRenderer MetalRHIProbe
metal_run MetalRHIProbe queries
```

1. **构建/启动**：目标成功，Probe 加载 Metal；打印设备、能力位、采样点与启用路径。
2. **功能命中**：固定单采样深度场景分别测可见/完全遮挡，计数应为预期正值/0，二值为 1/0。验证提交前 Pending、提交后限时轮询至 Ready、跨帧重发与迟到结果、非法配对、非 Ready 时输出哨兵不变。时间戳用两个对象夹住足够长的 GPU 工作，验证有效正差和单位。
3. **结果**：不支持时间戳的设备须验证能力关闭和创建被拒，另在支持设备补正例后才能签收时间戳。记录各类型执行数、序号、状态、结果；输出 `CASE queries PASS`（退出 0）或 `CASE queries FAIL`（非零）。必测项零执行、回退、SKIP、超时或 Validation 报错均不得 PASS。

样例具备源码和运行包后只做回退回归：

```bash
metal_build OcclusionCullingApp
metal_run OcclusionCullingApp
```

`T3DOcclusionCuller.cpp` 要求 `supportsBinaryOcclusionQuery && supportsPredication`，且内置代理着色器仅有 D3D11、GL4、GLES3。Metal 即使补齐样例 MSL 仍会退回普通绘制；该画面不能证明查询命中，也不能据此启用 Predication。

## 5. 任务清单

- [ ] `P1-15`：接入查询对象、序号发布、非阻塞读取和错误回收。
- [ ] 分别验证 Counting、Boolean、时间戳采样点与设备能力降级。
- [ ] 新增并运行 `queries`；单列样例回退及 E-7/E-10 阻塞。
