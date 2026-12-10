# `OcclusionCullingApp` 卡顿原因分析与性能优化方案

> **登记日期**：2026-12-04
>
> **状态**：📋 待实施（已完成定量性能剖析，按 Stage 0 → Stage 1 → Stage 2 推进）
>
> **前置依赖**：
> - **[`FrustumCulling-And-Bound-Sync-Design-todo.md`](FrustumCulling-And-Bound-Sync-Design-todo.md)**（任务 `E-08`、`E-01`：版本号惰性更新、`Bound` 开关统一与标准视锥剔除同步）
> - **[`Pipeline-OcclusionCulling-Design-todo.md`](Pipeline-OcclusionCulling-Design-todo.md)**（任务 `E-09`、`E-02 ~ E-04`：将三阶段遮挡剔除及 G-13 环形常量缓冲正式沉淀进 `ForwardRenderPipeline`）
> （若不配合本方案第 2.3 节的 RHI/提交层优化，1,521 个物件回归标准管线后依然会受制于底层 RHI 命令成本。）
>
> **定位**：定量解释为什么当前 `OcclusionCullingApp` 的帧率只有 **4.6 ~ 6.0 FPS**（CPU `167 ~ 217 ms`，GPU `45 ~ 60 ms`），并给出与引擎管线化改造协同的完整性能优化路径。
>
> **相关文件**：
> - Sample：`source/Samples/OcclusionCullingApp/OcclusionCullingBehaviour.h`、`OcclusionCullingBehaviour.cpp`、`OcclusionCullingShaders.cpp`
> - 引擎核心与 RHI：`source/Core/Source/Kernel/T3DAgent.cpp`、`source/Core/Include/RHI/T3DRHIThread.h`、`source/Core/Source/RHI/T3DRHIThread.cpp`、`source/Core/Include/RHI/T3DRHICommand.h`、`source/Core/Include/RHI/T3DRHIContext.h`
> - 对象跟踪：`source/System/Include/Object/T3DObjectTracer.h`、`source/System/Source/Object/T3DObject.cpp`
> - 后端上下文：`source/Plugins/Renderer/Direct3D11/Window/Source/T3DD3D11Context.cpp`、`source/Plugins/Renderer/OpenGL4/Window/Source/T3DGL4Context.cpp`

---

## 1. 实测基线与卡顿根因拆解

### 1.1 实测性能基线（D3D11 Debug）

直接运行 `source/bin/Windows/Debug/OcclusionCullingApp.exe`（`Tiny3D.cfg` 配置：`Direct3D11`、1280×720、`MSAA 16` → D3D11 落到 `4× MSAA`、`vsync: false`），2 秒统计周期实测输出如下：

| 指标 | 实测数值 | 说明 |
|---|---|---|
| 场景物件总数 | `1,521` 个 | 226 栋楼、768 盏路灯、186 辆车、240 段电线、101 块指示牌（364,752 顶点） |
| 每帧实际可见物件 | `~118` 个 | 约 7.8% 实际可见，其余 ~1,403 个位于视锥外或被高楼遮挡 |
| **CPU 帧耗时** | **`167 ~ 217 ms`** | 对应 **~4.6 ~ 6.0 FPS**（主线程 `Time::deltaTime()` 统计，是当前第一瓶颈） |
| **GPU 整帧耗时** | **`45 ~ 60 ms`** | 即使消除 CPU 瓶颈，单独受 GPU 限制也只有 **~17 ~ 22 FPS** |
| ├─ `City Ground` | `0.016 ~ 0.017 ms` | 地面绘制 |
| ├─ `City Objects` | `25.68 ~ 31.88 ms` | 1,521 个物件同帧包围盒代理查询 + 紧跟条件渲染本体 |
| └─ `Culling Check` | `18.39 ~ 30.66 ms` | 穿帮自动化校验 Pass（每帧无剔除重绘全部 1,521 个本体 + `kOcclusion` 查询） |
| G-13 `CB submit`（1,521 物件） | `offset 22.5 ~ 33.6 ms` vs `legacy 46.3 ~ 53.3 ms` | 仅主线程 `bindObjectCB + render`（4,563 条 RHI 命令）入队耗时，约 **`4.9 µs/条`** |

---

### 1.2 CPU 侧为何高达 ~167 ~ 217 ms/帧（主要瓶颈）

#### 根因 1：未走视锥剔除 + 常驻调试校验，每帧入队 ~2.6 万条 RHI 命令
- **无视锥剔除（详见前置文档）**：`OcclusionCullingBehaviour::onPostRender()` 绕开引擎场景树与 `FrustumBound` 直接手画全城，1,521 个物件（包括大量位于相机背后和远处街区的路灯/车辆/电线）每帧全量排序并提交。
- **主循环（`City Objects`）每物件 12 条 RHI 命令**：
  `setVSConstantBuffers` + `setPSConstantBuffers` + `setPredication(nullptr)` + `setDepthStencilState(proxy)` + `setBlendState(proxy)` + `beginQuery` + `render(box)` + `endQuery` + `setDepthStencilState(depth)` + `setBlendState(blend)` + `setPredication(query)` + `render(mesh)`，共 `1,521 × 12 = 18,252` 条/帧。
- **常驻 `Culling Check` 校验每物件再加 5 条 RHI 命令**：
  `OcclusionCullingBehaviour.cpp:778` 将 `mCheckCulling` 默认恒设为 `mUsePredication`（`true`），每帧末尾对全部 1,521 个物件再执行 `beginQuery` + `setVSConstantBuffers` + `setPSConstantBuffers` + `render(mesh)` + `endQuery`，额外增加 `1,521 × 5 = 7,605` 条/帧。
- **周期性 G-13 旧路径重绘尖峰**：
  `logStats()`（`OcclusionCullingBehaviour.cpp:1126`）每 2 秒把 `mCompareThisFrame` 置 `true`，在当帧末尾用 legacy 逐对象 CB 路径重画 1,521 遍，额外再加 **~46 ~ 53 ms**。
- **量级测算**：每帧合计入队 **~25,857 条 RHI 命令**。按实测 `CB submit` 的单条入队成本 `~4.9 µs/条` 计算，仅主线程入队就消耗 **~125 ms+**。

#### 根因 2：每条 RHI 命令都伴随着堆分配与 `ObjectTracer` 全局锁 + 红黑树操作
- 工程默认开启 `T3D_ENABLE_RHI_THREAD=1`（`Core/Runtime/CMakeLists.txt:31`），所有 RHI 调用通过 `ENQUEUE_UNIQUE_COMMAND` 构造命令并推入双缓冲队列：
  1. **双重堆分配**：`T3D_NEW RHICommandT<...>(...)` 分配命令对象，再 `push_back` 到 `TList<RHICommandPtr>`（`std::list`）分配链表节点，每帧约 **5.2 万次** 小内存分配与释放。
  2. **`ObjectTracer` 全局锁 + 红黑树争用**：`RHICommand` 继承自 `Object`（`T3DRHICommand.h:39`），而 `Agent::initObjectTracer()`（`T3DAgent.cpp:1319`）硬编码 `T3D_NEW ObjectTracer(true)`。`ObjectTracer` 内部使用 `Mutex` + `std::set<Object*>` 红黑树：
     - **每帧 ~2.6 万条命令**在主线程入队构造时加锁插入红黑树，在下一帧 `RHIThread::exchange()` 清表析构时再次加锁从红黑树移除（共 ~5.2 万次红黑树节点增删与加锁）。

#### 根因 3：`setConstantBuffers` 高频分配临时 `std::vector`
- `bindObjectCB()` 每绑定一个物件就同时调 `setVSConstantBuffers` 和 `setPSConstantBuffers`（各构造两个临时 `std::vector`：`ConstantBuffers`、`ConstantBufferRanges`，并按值拷入 `RHICommandT`）。
- RHI 线程执行 `D3D11Context::setConstantBuffers()`（`T3DD3D11Context.cpp:7266-7272`）时，每次调用又堆分配 4 个 `TArray`（`cbuffers`、`firstConstants`、`numConstants`、`hasOffset`）。
- 每帧 ~6,084 次 `set*ConstantBuffers` 调用仅此处就触发 **~2.4 万次** 临时 `std::vector` 堆分配/释放。

#### 根因 4：Debug 构建与 D3D11 Debug Layer 放大效应
- 当前测试为 `Debug` 版本，且 `T3D_DEBUG` 下 `D3D11Context::init()` 开启 `D3D11_CREATE_DEVICE_DEBUG`（`T3DD3D11Context.cpp:157`）。Debug CRT 堆调试校验、未内联 STL 迭代器安全检查以及 D3D11 Debug Layer 对 ~2.6 万条命令的同步验证，把上述单条命令成本放大了数倍。

---

### 1.3 GPU 侧为何高达 ~45 ~ 60 ms/帧

1. **常驻 `Culling Check` 校验 Pass 吃掉近半 GPU 时间（18.39 ~ 30.66 ms）**：
   - 该 Pass 本质上是防止转角穿帮的自动化回归检查工具，但在日常运行中默认开启，无任何剔除地重绘 1,521 个物件的真实网格并执行 1,521 次样本数查询（`kOcclusion`）。
2. **同帧「刚测完包围盒立刻条件渲染本体」引起 GPU 串行气泡（25.68 ~ 31.88 ms）**：
   - 当前循环对每个物件顺序发出 `beginQuery → render(proxy) → endQuery → setPredication(query) → render(mesh)`。
   - 当 GPU 遇到紧跟 `endQuery` 的 `SetPredication`（或 GL4 的 `glBeginConditionalRender(..., GL_QUERY_WAIT)`）时，必须等待前一个包围盒光栅化与深度测试全部完成，才能决定是否跳过本体 DrawCall。1,521 个物件串联出上千次流水线停顿气泡，导致仅 8.8 万顶点的场景耗时接近 30 ms。
3. **4× MSAA 放大片元与深度采样负载**：
   - `Tiny3D.cfg` 配置 `"MSAA": 16`，D3D11 落到 `4× MSAA (offscreen + resolve)`，包围盒代理、`City Objects` 与 `Culling Check` 的深度测试均按 4× 样本量执行。

---

## 2. 分阶段优化方案

本方案分三个阶段推进：**Stage 0** 先剥离调试噪音建立真实基线；**Stage 1** 依赖前置文档完成引擎管线化以砍掉场景/GPU 侧的无效负载；**Stage 2** 改造 RHI 提交层基础设施，彻底消除单条命令的 CPU 固定开销。

---

### Stage 0：调试开销剥离与 Release 基线采集（立竿见影）

1. **默认关闭调试性 Pass 与周期对比尖峰**：
   - `OcclusionCullingBehaviour` 中的 `mCheckCulling` 改为显式命令行/热键开关（如 `--check-culling`），**默认 `false`**，保留自动化转角穿帮检查能力但日常运行不再每帧双倍重绘；
   - `mCompareThisFrame` 改为仅在启动首轮（或显式开关触发）对比一次，取消 `logStats()` 每 2 秒触发一次的 ~50 ms legacy 对比尖峰。
2. **编跑 Release 基线**：
   - 构建 `OcclusionCullingApp` 的 **Release** 版本（关闭 Debug CRT 与 `D3D11_CREATE_DEVICE_DEBUG`），记录关闭/开启 `--check-culling` 下的真实 CPU 与 GPU 耗时作为基准线。

---

### Stage 1：接入引擎管线化剔除（依赖前置文档）

> 本阶段所有架构改动与实现细节见前置文档：**[`FrustumCulling-And-Bound-Sync-Design-todo.md`](FrustumCulling-And-Bound-Sync-Design-todo.md)**（`E-08`、`E-01`）与 **[`Pipeline-OcclusionCulling-Design-todo.md`](Pipeline-OcclusionCulling-Design-todo.md)**（§3、§4）。

通过完成前置文档的任务 `E-08`、`E-01`、`E-09`、`E-02 ~ E-04`，从根本上削减进入 RHI 与 GPU 的工作量：

1. **标准 `FrustumBound` 视锥剔除（对应 `E-01`、`E-04`）**：
   - 城市 1,521 个物件迁移为标准 `GameObject` + `Geometry` + `AabbBound`，相机挂 `FrustumBound` 并在 `ForwardRenderPipeline::cull()` 前强制同步。
   - **性能效果**：沿街行驶时跳过视锥外（身后与远处两侧）物件，每帧实际参与排序、代理查询与绘制的物件预计从 `1,521` 降至 **`~350 ~ 550` 个（降幅 65%–75%）**，主循环命令数直接减少 2/3。
2. **管线三阶段 OC（对应 `E-02`、`E-03`）**：
   - Pass 1 无条件绘制近平面物体、无有效历史物体与已知可见物体；Pass 2 在不透明深度就绪后一次性批量发包围盒代理查询；Pass 3 对已知遮挡的物体以本帧查询为谓词补画，保证 0 穿帮（原理见前置文档 §3.1）。
   - **性能效果**：彻底消除 1,521 次逐物件 GPU 串行等待气泡，同时把每物件 4 次状态切换（`ProxyDepth`/`ProxyBlend` ↔ `Depth`/`Blend`）合并为 **每帧 1 次**；`City Objects` GPU 耗时预计从 `26~32 ms` 降至 **`~2~5 ms`**。
   - **前置**：`E-09` 拆分 `Tiny3DPerDraw` 常量缓冲后，环形 CB 每物体只需写 256 字节，否则整块约 13 KB 无法按物体打包。
3. **移除 PS 槽位 1 Per-Object CB 绑定**：
   - 在城市着色器（`OcclusionCullingShaders.cpp` / 标准 `.shader`）中将 `gObjectColor` 乘法或色彩属性处理移至 VS/顶点阶段，`CityPS` 不再依赖 Per-Object 常量缓冲，砍掉 **50%** 的 `setPSConstantBuffers` 调用及 GL4 `stageConstantBuffers` 的 `TMap` 查找。

---

### Stage 2：RHI 与引擎提交层基础设施优化（彻底消除 CPU 瓶颈）

即使经过 Stage 1 把每帧可见物件降到 ~400 个，若保留当前每条 RHI 命令 ~4.9 µs 的固定代价，千级 DrawCall 场景在标准 `ForwardRenderPipeline` 下仍会遇到 CPU 瓶颈。Stage 2 针对 Core / D3D11 / GL4 公共提交链路做底层优化：

#### 2.1 `RHICommand` 脱离 `ObjectTracer`，并支持按需开启追踪
- **目标文件**：`source/Core/Include/RHI/T3DRHICommand.h`、`source/Core/Source/Kernel/T3DAgent.cpp`、`source/System/Include/Object/T3DObjectTracer.h`
- **方案**：
  1. `RHICommand` 不再继承 `Object`（由 `RHIThread` 命令池/队列独占生命周期，可用轻量原子引用计数或裸指针所有权），彻底绕开 `ObjectTracer::addObject` / `removeObject` 的 `mMutex` 锁和 `std::set<Object*>` 红黑树操作。
  2. `Agent::initObjectTracer()` 中的 `ObjectTracer(true)` 改为通过配置或调试宏按需开启，常规性能测试与 Release 默认关闭（`false`）。
- **预期收益**：消除每帧数万次全局锁争用与红黑树增删。

#### 2.2 `RHIThread` 命令队列改为双缓冲帧级线性分配器（Frame Arena）
- **目标文件**：`source/Core/Include/RHI/T3DRHIThread.h`、`source/Core/Source/RHI/T3DRHIThread.cpp`
- **方案**：
  1. 为 `kMaxCommandLists = 2` 个缓冲槽各分配一块可扩展的分页线性内存区（`LinearArena`，按块 256 KB ~ 1 MB 按需追加）和一个连续的 `RHICommand*` 数组（替代 `TList<RHICommandPtr>`）。
  2. `enqueue_unique_command` 直接在当前入队槽的 Arena 上执行 **placement new** 构造 `RHICommandT`，记录指针。
  3. 下一帧 `exchange()` 清表时，顺序对命令调用 `cmd->~RHICommand()` 后，将 Arena 游标 **O(1) 复位**（复用内存块，不归还 OS/堆）。
- **预期收益**：消除每帧数万次 `T3D_NEW` / `delete` 和 `std::list` 节点堆分配，同时显著改善 RHI 线程消费时的 CPU Cache 命中率。

#### 2.3 消除 `setConstantBuffers` 堆分配 & 配合管线内置 G-13 环形 CB
- **目标文件**：`source/Core/Include/RHI/T3DRHIContext.h`、`source/Plugins/Renderer/Direct3D11/Window/Source/T3DD3D11Context.cpp`、`source/Plugins/Renderer/OpenGL4/Window/Source/T3DGL4Context.cpp`
- **方案**：
  1. **D3D11 执行侧栈数组化**：将 `D3D11Context::setConstantBuffers`（`T3DD3D11Context.cpp:7266-7272`）中的 4 个 `TArray` 改为栈上定长数组（大小 `D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT`）：
     ```cpp
     constexpr uint32_t kMaxCBSlots = D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT;
     ID3D11Buffer *cbuffers[kMaxCBSlots] = {};
     UINT firstConstants[kMaxCBSlots] = {};
     UINT numConstants[kMaxCBSlots] = {};
     uint8_t hasOffset[kMaxCBSlots] = {};
     ```
  2. **RHI 单槽位无 `vector` 快捷重载**：增加 `setVSConstantBuffer(uint32_t slot, ConstantBuffer *cb, uint32_t offset = 0, uint32_t size = 0)`（以及按需 PS/CS 重载），避免高频率单个 CB 绑定在主线程构造/拷贝两个 `std::vector`。
  3. **GL4 脏状态快速路径**：检查 `GL4Context::stageConstantBuffers`（`T3DGL4Context.cpp:7188`），将 `TMap<uint32_t, PendingUBO>` 替换为固定槽位数组（避免每绑定一个偏移 CB 都做 `std::map` 查找与字符串比较）。
  4. 与前置文档 `E-03` 的 `ForwardRenderPipeline` 内置 G-13 Per-Object 环形 CB 联动，使标准管线单对象矩阵更新零散 `Map(DISCARD)` 开销归零。

#### 2.4 `RHIContext` 录制侧冗余状态缓存过滤
- **目标文件**：`source/Core/Include/RHI/T3DRHIContext.h`、`source/Core/Source/RHI/T3DRHIContext.cpp`
- **方案**：
  - 在 `RHIContext` 录制侧对 `setDepthStencilState`、`setBlendState`、`setRasterizerState`、`setPredication`、`setPrimitiveType`、`setVertexDeclaration` 缓存最近一次入队指针/状态（在 `reset()` / `endPass()` / `setRenderTarget()` 时使缓存失效），命中时直接短路返回 `T3D_OK`，避免无效 RHI 命令进入队列。

---

## 3. 分阶段预期性能与验收指标

### 3.1 分阶段性能预期（1280×720, 4× MSAA, 1,521 物件基准场景）

| 阶段 | 核心动作 | 预期 CPU 帧耗时（Debug / Release） | 预期 GPU 帧耗时 | 预期 FPS（Release） |
|---|---|---|---|---|
| **基线** | 现状（Debug，D3D11） | `167 ~ 217 ms` / 未测 | `45 ~ 60 ms` | ~5 FPS（Debug） |
| **Stage 0** | 关默认 `Culling Check` & 周期对比 + 测 Release | `110 ~ 135 ms` / `~15 ~ 25 ms` | `26 ~ 32 ms` | ~30 ~ 40 FPS（受限于 GPU 气泡） |
| **Stage 1** | 接入前置文档：管线 `FrustumBound` + 三阶段 OC + 去 PS CB | `~35 ~ 55 ms` / `~4 ~ 8 ms` | **`~2 ~ 5 ms`** | **~120 ~ 200 FPS** |
| **Stage 2** | `RHICommand` 去 `ObjectTracer` + Arena + CB 栈数组/定长槽 + 状态缓存 | `~5 ~ 12 ms` / **`< 1.5 ms`** | `~2 ~ 5 ms` | **GPU 满跑（> 250+ FPS）** |

> 注：Stage 1 完成后在 Release 下即可突破百帧；Stage 2 完成后即使在 Debug 下也能达到流畅交互帧率，并使所有高 DrawCall 引擎场景共同受益。

### 3.2 性能与回归验收清单（D3D11 & GL4 双后端）

1. **帧率与耗时目标**：Release 下 CPU 帧耗时 `< 2 ms`，GPU 帧耗时 `< 5 ms`，全路线行驶无每 2 秒掉帧尖峰。
2. **零穿帮校验不退化**：显式打开 `--check-culling`（或管线 `enableOcclusionCullingValidation(true)`）跑完 1,080 m 全部 6 个转角，`since start` 坏帧数为 **0**。
3. **剔除与统计真实性**：`PipelineStatistics` 的 `IA vertices` 与可见物体数随视野动态变化，GPU 不再出现 25+ ms 串行气泡；`GPUProfiler` 顶层分组与整帧时间误差 `< 0.05 ms`，`dropped frames == 0`。
4. **G-08 / G-09 / G-13 兼容**：Debug Layer / GL Debug Context 无 error / warning，退出 0 内存泄漏（`ObjectTracer` 打开单独验证一次）。

---

## 4. 实施顺序与依赖关系

```
[Stage 0] 关默认校验 & 测 Release 基线
    │
    ▼
[前置文档 E-08、E-01、E-09、E-02 ~ E-04] 版本号同步 + 视锥同步 + 常量缓冲拆分 + ForwardRenderPipeline 原生 OC + G-13 + Sample 迁移
    │  (即 Stage 1：消除视锥外无效物件与 GPU 同帧串行气泡)
    ▼
[Stage 2] RHI 提交层优化 (2.1 ObjectTracer → 2.2 Frame Arena → 2.3 CB 零堆分配 → 2.4 状态缓存)
    │  (彻底压低单条 RHI 命令与标准管线高 DrawCall CPU 固定成本)
    ▼
[全量回归] D3D11 & GL4 Debug/Release 帧率、0 穿帮、0 内存泄漏验收
```

| 序号 | 任务项 | 依赖 | 涉及主要文件 |
|---|---|---|---|
| 1 | **S0-1**：`mCheckCulling` / `mCompareThisFrame` 改为显式开关并采 Release 基线 | 无 | `source/Samples/OcclusionCullingApp/OcclusionCullingBehaviour.h/.cpp`、`OcclusionCullingApp.cpp` |
| 2 | **S1（前置 `E-08`、`E-01`、`E-09`、`E-02~E-04`）**：接入引擎 `FrustumBound` 视锥剔除、管线三阶段 OC、拆分 `Tiny3DPerDraw` 并内置 G-13 环形 CB 及去除 PS 槽 1 绑定 | 前置文档 | 见 [`FrustumCulling-And-Bound-Sync-Design-todo.md`](FrustumCulling-And-Bound-Sync-Design-todo.md) 与 [`Pipeline-OcclusionCulling-Design-todo.md`](Pipeline-OcclusionCulling-Design-todo.md) |
| 3 | **S2-1**：`RHICommand` 脱离 `ObjectTracer`，`Agent::initObjectTracer()` 按需开启 | 无（可独立并行） | `T3DRHICommand.h`、`T3DAgent.cpp`、`T3DObjectTracer.h` |
| 4 | **S2-2**：`RHIThread` 双缓冲 Frame Arena 替换 `T3D_NEW` + `std::list` | S2-1 | `T3DRHIThread.h`、`T3DRHIThread.cpp` |
| 5 | **S2-3**：`D3D11Context::setConstantBuffers` 栈数组化、`GL4Context` 固定槽位、单 CB 快捷重载 | 无 | `T3DRHIContext.h`、`T3DD3D11Context.cpp`、`T3DGL4Context.cpp` |
| 6 | **S2-4**：`RHIContext` 录制侧状态缓存过滤 | 无 | `T3DRHIContext.h`、`T3DRHIContext.cpp` |
