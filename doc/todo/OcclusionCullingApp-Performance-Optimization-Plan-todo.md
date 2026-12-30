# `26-OcclusionCullingApp` 卡顿原因分析与性能优化方案

> **登记日期**：2026-12-04
>
> **修订记录**：
> - 2026-12-14：结合代码 review 修订。Stage 0 / Stage 1 已随 `1f21f924` 等提交完成，第 1 节改为迁移前的历史分析并订正其中的错误；新增第 2 节「迁移后现状」（新路径命令构成、帧耗时模型、待复测基线）；Stage 2 补充 `ObjectTracer` 先判开关再加锁、`setVertexBuffers` 拷贝、命令内智能指针、GL4 UBO revision 失效等遗漏项，并写明状态缓存的落点；新增 Stage 3（背面剔除、合批 / 实例化）；验收指标改用新的 GPU 分组名，并要求分线程统计耗时；更新代码行号。
> - 2026-12-14（续）：完成 `S0-2` 迁移后基线实测（D3D11 / GL4 Debug/Release、默认与 `--check-culling`，并新增 `--no-gpu-profiling` 开关测量 Release 无 Profiling 开销），回填 §2.4 实测表与 Stage 0 状态。
> - 2026-12-15：完成 **Stage 2（`S2-0` ~ `S2-6`）与 Stage 3（`S3-1`、`S3-2`）** 全部实施与双后端（D3D11 / GL4）Debug / Release、1,080 m `--check-culling` 零穿帮、`T3D_OBJECT_TRACER=1` 0 泄漏及 6 个 Sample + `03-IntersectionApp` 全量回归，回填实测数据。
>
> **状态**：✅ 已完成（Stage 0、Stage 1、Stage 2 `S2-0` ~ `S2-6`、Stage 3 `S3-1` ~ `S3-2` 全部完成并验收通过）
>
> **前置依赖**（✅ 均已完成，实施结果分别见两份文档的第 4 节、第 6 节）：
> - **[`FrustumCulling-And-Bound-Sync-Design-todo.md`](FrustumCulling-And-Bound-Sync-Design-todo.md)**（任务 `E-08`、`E-01`：版本号惰性更新、`Bound` 开关统一与标准视锥剔除同步）
> - **[`Pipeline-OcclusionCulling-Design-todo.md`](Pipeline-OcclusionCulling-Design-todo.md)**（任务 `E-09`、`E-02 ~ E-04`：将三阶段遮挡剔除及 G-13 环形常量缓冲沉淀进 `OcclusionCuller` / `ForwardRenderPipeline`）
>
> **定位**：记录 `26-OcclusionCullingApp` 从 **4.6 ~ 6.0 FPS**（迁移前，D3D11 Debug）出发的根因分析与分阶段优化路径。Sample 迁移到标准场景树与管线三阶段 OC 之后，剩余工作集中在 RHI 提交层（Stage 2）与 GPU / DrawCall 数量（Stage 3）。
>
> **相关文件**：
> - Sample：`source/Samples/26-OcclusionCullingApp/OcclusionCullingApp.cpp`、`OcclusionCullingBehaviour.h/.cpp`、`OcclusionCullingShaders.cpp`
> - 管线：`source/Core/Source/Render/T3DForwardRenderPipeline.cpp`、`source/Core/Include/Render/T3DOcclusionCuller.h`、`source/Core/Source/Render/T3DOcclusionCuller.cpp`
> - 引擎核心与 RHI：`source/Core/Source/Kernel/T3DAgent.cpp`、`source/Core/Include/RHI/T3DRHIThread.h`、`source/Core/Source/RHI/T3DRHIThread.cpp`、`source/Core/Include/RHI/T3DRHICommand.h`、`source/Core/Include/RHI/T3DRHIContext.h`、`source/Core/Source/RHI/T3DRHIContext.cpp`
> - 对象跟踪：`source/System/Include/Object/T3DObjectTracer.h`、`source/System/Source/Object/T3DObject.cpp`
> - 后端上下文：`source/Plugins/Renderer/Direct3D11/Window/Source/T3DD3D11Context.cpp`、`source/Plugins/Renderer/OpenGL4/Window/Source/T3DGL4Context.cpp`

---

## 1. 迁移前的历史分析（已过时，仅供对照）

> 本节描述的是 `1f21f924` 之前 Sample 自己在 `onPostRender()` 里手画全城的旧实现。其中的 `mCheckCulling`、`mCompareThisFrame`、`bindObjectCB()`、GPU 分组 `City Objects` / `Culling Check` 等均已删除，数据不能再作为当前基线使用。根因 2、3、4 涉及的 RHI 提交层问题仍然存在，由 Stage 2 处理。

### 1.1 迁移前实测基线（D3D11 Debug）

直接运行 `source/bin/Windows/Debug/26-OcclusionCullingApp.exe`（`Tiny3D.cfg` 配置：`Direct3D11`、1280×720、`MSAA 16` → D3D11 落到 `4× MSAA`、`vsync: false`），2 秒统计周期实测输出如下：

| 指标 | 实测数值 | 说明 |
|---|---|---|
| 场景物件总数 | `1,521` 个 | 226 栋楼、768 盏路灯、186 辆车、240 段电线、101 块指示牌（364,752 顶点） |
| 每帧实际可见物件 | `~118` 个 | 约 7.8% 实际可见，其余 ~1,403 个位于视锥外或被高楼遮挡 |
| **CPU 帧耗时** | **`167 ~ 217 ms`** | 对应 **~4.6 ~ 6.0 FPS**（主线程 `Time::deltaTime()` 统计，见 §2.3 帧耗时模型） |
| **GPU 整帧耗时** | **`45 ~ 60 ms`** | 即使消除 CPU 瓶颈，单独受 GPU 限制也只有 **~17 ~ 22 FPS** |
| ├─ `City Ground` | `0.016 ~ 0.017 ms` | 地面绘制 |
| ├─ `City Objects` | `25.68 ~ 31.88 ms` | 1,521 个物件同帧包围盒代理查询 + 紧跟条件渲染本体 |
| └─ `Culling Check` | `18.39 ~ 30.66 ms` | 穿帮自动化校验 Pass（每帧无剔除重绘全部 1,521 个本体 + `kOcclusion` 查询） |
| G-13 `CB submit`（1,521 物件） | `offset 22.5 ~ 33.6 ms` vs `legacy 46.3 ~ 53.3 ms` | 仅主线程 `bindObjectCB + render`（4,563 条 RHI 命令）入队耗时，约 **`4.9 µs/条`** |

### 1.2 迁移前 CPU 侧根因

#### 根因 1（已由 Stage 0 / Stage 1 消除）：未走视锥剔除 + 常驻调试校验，每帧入队 ~2.6 万条 RHI 命令
- 旧 `onPostRender()` 绕开场景树与 `FrustumBound`，1,521 个物件每帧全量排序并提交。
- 主循环每物件 12 条 RHI 命令（`set{VS,PS}ConstantBuffers`、两组深度/混合状态切换、`beginQuery`/`render(box)`/`endQuery`、两次 `setPredication`、`render(mesh)`），共 `18,252` 条/帧。
- 常驻 `Culling Check` 每物件再加 5 条，共 `7,605` 条/帧；`logStats()` 每 2 秒触发一次 legacy 路径重绘，额外 ~46 ~ 53 ms 尖峰。
- 合计 ~25,857 条/帧，按 `~4.9 µs/条` 估算仅入队就 ~125 ms+。

#### 根因 2（仍存在 → Stage 2）：每条 RHI 命令都伴随堆分配与 `ObjectTracer` 加锁 + 红黑树操作
- 工程默认开启 `T3D_ENABLE_RHI_THREAD=1`（`Core/Runtime/CMakeLists.txt:31`），RHI 调用经 `ENQUEUE_UNIQUE_COMMAND` 构造命令并推入双缓冲队列：
  1. **双重堆分配**：`T3D_NEW RHICommandT<...>(...)` 分配命令对象，再 `push_back` 到 `TList<RHICommandPtr>`（`std::list`）分配链表节点。
  2. **`ObjectTracer` 加锁 + 红黑树**：`RHICommand` 继承自 `Object`（`T3DRHICommand.h:39`），`Agent::initObjectTracer()`（`T3DAgent.cpp:1319`）硬编码 `ObjectTracer(true)`，每个 `Object` 构造 / 析构都会进入 `ObjectTracer::addObject()` / `removeObject()`，加 `mMutex` 后对 `std::set<Object*>` 增删。
- **订正**：原文称之为"全局锁争用"并不准确。命令构造发生在主线程入队时，析构发生在主线程 `Agent::beginFrame()` → `RHIThread::resume()` → `exchange()` → `clear()` 中，RHI 线程执行命令时不访问 `ObjectTracer`，因此不存在线程间争用。真正的开销是无争用的加解锁、红黑树节点增删与小块堆分配，并且**上一帧全部命令的析构在主线程 `beginFrame` 里串行完成**，直接计入主线程帧耗时。

#### 根因 3（仍存在 → Stage 2）：`set*ConstantBuffers` 高频分配临时数组
- 主线程每次调用都按值把 `ConstantBuffers`、`ConstantBufferRanges` 两个 `std::vector` 拷入 `RHICommandT`。
- RHI 线程执行 `D3D11Context::setConstantBuffers()`（`T3DD3D11Context.cpp:7267-7270`）时，每次再堆分配 4 个 `TArray`（`cbuffers`、`firstConstants`、`numConstants`、`hasOffset`）。

#### 根因 4（仍存在，测量时需注意）：Debug 构建与 D3D11 Debug Layer 放大效应
- `T3D_DEBUG` 下 `D3D11Context::init()` 开启 `D3D11_CREATE_DEVICE_DEBUG`（`T3DD3D11Context.cpp:157`）。Debug CRT 堆校验、未内联的 STL 迭代器检查以及 Debug Layer 的逐调用验证，把单条命令成本放大了数倍。

### 1.3 迁移前 GPU 侧根因

1. **常驻 `Culling Check` 吃掉近半 GPU 时间（18.39 ~ 30.66 ms）**：每帧无剔除重绘 1,521 个真实网格并执行 1,521 次样本数查询。→ 已改为 `--check-culling` 显式开启，且新校验 Pass 只覆盖 H 类物体。
2. **同帧「刚测完包围盒立刻条件渲染本体」引起 GPU 串行气泡（25.68 ~ 31.88 ms）**：每个物件顺序发出 `beginQuery → render(proxy) → endQuery → setPredication(query) → render(mesh)`，GPU 必须等前一个代理的深度测试完成才能决定是否跳过本体，1,521 个物件串联出上千次流水线停顿，导致顶点负载并不重的场景也接近 30 ms。→ 已由管线三阶段 OC 消除（代理查询集中在 Pass 2 批量发出，先 H 后 U/V）。
3. **4× MSAA 放大片元与深度采样负载（仍存在）**：`Tiny3D.cfg` 配置 `"MSAA": 16`，D3D11 落到 `4× MSAA (offscreen + resolve)`。城市着色器还关闭了背面剔除（见 §3 S3-1），进一步放大了光栅化负载。

---

## 2. 迁移后现状

### 2.1 已完成项与代码证据

| 原任务 | 状态 | 提交 | 代码证据 |
|---|---|---|---|
| S0-1 关闭默认 `Culling Check` | ✅ | `1f21f924` | `OcclusionCullingApp.cpp:586-601`：`--check-culling` 默认 `false`，交给管线 `enableOcclusionCullingValidation()` |
| S0-1 去掉每 2 秒 legacy 对比尖峰 | ✅（直接删除） | `1f21f924` | `mCompareThisFrame` 与逐对象 CB 旧路径已移除，`logStats()` 只打印统计 |
| S0-2 Release 基线 & `--no-gpu-profiling` | ✅ | 本次实测 | `OcclusionCullingApp.cpp:587-616` 新增 `--no-gpu-profiling`；D3D11 / GL4 Debug & Release 基线已填回 §2.4 |
| `E-08` / `E-01` 版本号同步与视锥同步 | ✅ | `46bfad15`、`40d2f67b`、`ab34f3d1` | `ForwardRenderPipeline::cull()`（`T3DForwardRenderPipeline.cpp:319`，第 351 行取相机 `FrustumBound` 同步） |
| `E-09` 逐物体常量缓冲整理 | ✅ | `8d1caf57` | `ShaderVariantInstance` 脏标记、`updateConstantBuffersExcluding()`；城市着色器 `Tiny3DPerDraw` 只含两个矩阵 |
| `E-02` / `E-03` `OcclusionCuller` + 三阶段 OC + G-13 环形 CB | ✅ | `a337ccb1`、`bb4889ab` | `OcclusionCuller::issueProxyQueries()`（先 H 后 U/V）、`prepareRingConstantBuffer()`；`ForwardRenderPipeline::flushOcclusionPasses()` Pass 3 按材质分组谓词渲染 |
| `E-04` Sample 迁移 | ✅ | `1f21f924` | 1,521 个物件改为 `GameObject + Geometry + AabbBound`，相机挂 `FrustumBound` 并 `setOcclusionCullingEnabled(true)` |
| S1-3 去掉 PS 槽位 1 逐物件 CB | ✅（换了实现方式） | `1f21f924` | 染色在建网格时烘进顶点色（`spawnCityObject`），PS 只绑相机参数与材质级 `CityParams` |

> **订正**：原文称"`E-09` 拆分 `Tiny3DPerDraw` 后环形 CB 每物体只需写 256 字节，否则整块约 13 KB"。实际上 `Tiny3DPerDraw` 本来就只含物体矩阵，约 13 KB 的是 `Tiny3DPerFrame` 中的骨骼矩阵；`E-09` 做的是把骨骼矩阵移到 `Tiny3DSkinning` 并给常量缓冲加脏标记。环形 CB 的槽位步长为 `max(256, constantBufferOffsetAlignment)` 字节。

### 2.2 新路径的每物件 RHI 命令构成

| 场景 | 命令 | 条数 | 代码位置 |
|---|---|---|---|
| 普通绘制（N/U/V 类、Pass 1） | `setVSConstantBuffers`（环形 CB 偏移）+ `setPrimitiveType` + `setVertexDeclaration` + `setVertexBuffers` + `setIndexBuffer` + `render` | 6 | `submitRenderable()`（`T3DForwardRenderPipeline.cpp:2764-2795`）、`setupWorldMatrix()`（2110-2131） |
| 代理查询（Pass 2） | `setVSConstantBuffers` + `beginQuery` + `render(proxy)` + `endQuery` | 4 | `OcclusionCuller::issueProxyQueries()`（`T3DOcclusionCuller.cpp:1121-1178`） |
| H 类补画（Pass 3） | `setPredication(query)` + 普通绘制 6 条 | 7 | `flushOcclusionPasses()`（`T3DForwardRenderPipeline.cpp:1468-1474`） |
| 校验（`--check-culling`，仅 H 类） | `beginQuery` + 普通绘制 6 条 + `endQuery` | 8 | `flushOcclusionPasses()`（1552-1560） |

其中 `setPrimitiveType` 与 `setVertexDeclaration` 在同材质分组内对每个物件重复设置相同的值，属于纯冗余命令（见 S2-4）。

### 2.3 帧耗时模型

- `Agent::beginFrame()`（`T3DAgent.cpp:891-904`）调用 `RHIThread::resume()`：先在**主线程**清空上一批已执行的命令表（逐条析构），再交换双缓冲并唤醒 RHI 线程执行本帧之前录制的那批命令。
- `Agent::endFrame()`（`T3DAgent.cpp:952`）调用 `waitRHIBatch()` 等待这批命令执行完毕。
- 因此帧耗时 ≈ max(**主线程**：命令析构 + 场景更新 + 剔除 + 录制入队，**RHI 线程**：逐条执行命令 + 驱动 / Debug Layer 开销)。原文把 CPU 帧耗时全部归因到主线程入队，忽略了 RHI 线程一侧同样可能成为瓶颈。
- Stage 2 开始前，需要在 `RHIThread::run()` 内统计每批命令的执行耗时，并在主线程分别统计 `beginFrame` 析构耗时与录制耗时，确定真正的瓶颈线程。

### 2.4 迁移后基线（2026-12-14 实测，1280×720，4× MSAA，vsync=false）

2026-12-14 在 `OcclusionCullingApp.cpp:587-616` 新增 `--no-gpu-profiling` 命令行开关后，按要求完成 D3D11 / GL4 双后端 Debug / Release 各 15 秒起始路段（及 D3D11 Release 170 秒 1,080 m 全程 `--check-culling`）实测：

| 配置与模式 | 主线程 | RHI 线程 | CPU 帧耗时（均值） | GPU 帧耗时（均值） | DrawCalls | FPS（区间 / 均值） |
|---|---|---|---|---|---|---|
| D3D11 Debug（默认，GPU Prof ON） | 待 `S2-0` | 待 `S2-0` | `80.16 ~ 121.59 ms`（`93.72 ms`） | `9.952 ~ 12.895 ms`（`11.168 ms`） | `488 ~ 758` | `~8.2 ~ 12.5`（`~10.7`） |
| D3D11 Debug（`--check-culling`） | 待 `S2-0` | 待 `S2-0` | `106.32 ~ 163.31 ms`（`129.00 ms`） | `15.576 ~ 21.913 ms`（`18.837 ms`） | `988 ~ 1,407` | `~6.1 ~ 9.4`（`~7.8`） |
| D3D11 Release（默认，GPU Prof ON） | 待 `S2-0` | 待 `S2-0` | `6.73 ~ 13.51 ms`（`9.46 ms`） | `1.297 ~ 2.479 ms`（`1.683 ms`） | `438 ~ 756` | `~74.0 ~ 148.6`（`~105.7`） |
| D3D11 Release（`--no-gpu-profiling`） | 待 `S2-0` | 待 `S2-0` | `6.57 ~ 13.73 ms`（`9.25 ms`） | —（关闭） | `438 ~ 756` | `74.7 ~ 160.5`（均值 `117.8`） |
| D3D11 Release（1,080 m 全程 `--check-culling`） | 待 `S2-0` | 待 `S2-0` | `1.94 ~ 21.25 ms`（`9.47 ms`） | `0.142 ~ 4.133 ms`（`1.606 ms`） | `50 ~ 1,734` | `45.7 ~ 564.6`（均值 `163.4`） |
| GL4 Debug（默认，GPU Prof ON） | 待 `S2-0` | 待 `S2-0` | `70.41 ~ 115.67 ms`（`86.91 ms`） | `2.380 ~ 8.788 ms`（`5.706 ms`） | `488 ~ 758` | `7.7 ~ 14.7`（均值 `12.2`） |
| GL4 Debug（`--check-culling`） | 待 `S2-0` | 待 `S2-0` | `103.30 ~ 160.31 ms`（`129.35 ms`） | `10.816 ~ 16.266 ms`（`13.746 ms`） | `974 ~ 1,407` | `6.2 ~ 10.0`（均值 `8.4`） |
| GL4 Release（默认，GPU Prof ON） | 待 `S2-0` | 待 `S2-0` | `7.11 ~ 14.40 ms`（`9.81 ms`） | `0.728 ~ 2.270 ms`（`1.546 ms`） | `438 ~ 756` | `75.6 ~ 144.4`（均值 `109.2`） |
| GL4 Release（`--no-gpu-profiling`） | 待 `S2-0` | 待 `S2-0` | `7.06 ~ 14.23 ms`（`9.84 ms`） | —（关闭） | `438 ~ 756` | `76.8 ~ 146.9`（均值 `110.3`） |

**GPU 子分组与核心观察**：
- **D3D11 Release（默认 15s）**：`OC visible 105.1 ~ 119.6 / tested 456.8 ~ 742.1`；`Opaque 1.265 ~ 2.448 ms`（avg `1.650 ms`）、`OC Proxy Queries 0.181 ~ 0.331 ms`（avg `0.257 ms`）、`OC Pass3 H-Class 0.446 ~ 0.832 ms`（avg `0.636 ms`），顶层误差 `<= 0.001 ms`，`dropped 0`。
- **D3D11 Release（1,080 m 全程 `--check-culling`）**：`OC visible 25.8 ~ 132.9 / tested 45.0 ~ 926.2`；`Opaque` avg `1.568 ms`、`OC Proxy Queries` avg `0.253 ms`、`OC Pass3 H-Class` avg `0.558 ms`、`OC Validation Check` avg `0.106 ms`；全程 **27,448 帧坏帧为 0**。
- **GL4 Release（默认 15s）**：`Opaque 0.605 ~ 2.153 ms`（avg `1.415 ms`）、`OC Proxy Queries 0.355 ~ 2.105 ms`（avg `1.020 ms`）、`OC Pass3 H-Class 0.000 ~ 0.955 ms`（avg `0.349 ms`），顶层误差 `<= 0.025 ms`，`dropped 0`。
- **GPU Profiling 开关影响**：关闭 GPU Profiling 后 D3D11 Release CPU 均值从 `9.46 ms` 降至 `9.25 ms`（仅 `~0.2 ms` 差异），GL4 Release `9.81 ms` vs `9.84 ms` 基本持平；主要 CPU 瓶颈仍在 RHI 命令提交/执行链路。
- **核心结论**：Stage 1 后 **GPU 整帧已降到 Release `~1.5 ~ 1.7 ms`**（已远低于 Stage 3 目标 `< 5 ms`，仅 GL4 `OC Proxy Queries` 受 UBO 全量重绑影响偏高）；但 **CPU 帧耗时在 Release 仍高达 `~9.5 ~ 9.8 ms`（Debug `~87 ~ 94 ms`）**，距离 `< 2 ms` 目标仍有约 `5×` 差距，明确验证了 **Stage 2（RHI 命令无锁线性分配、CB/VB 零拷贝、冗余状态过滤、GL4 UBO 快速路径）才是当前最高优先级瓶颈**。下一步进入 `S2-0` 先埋点拆出主线程 vs RHI 线程各自占比。

---

## 3. 分阶段优化方案

本方案分四个阶段推进：**Stage 0** 剥离调试噪音建立真实基线；**Stage 1** 依赖前置文档完成引擎管线化以砍掉场景 / GPU 侧的无效负载；**Stage 2** 改造 RHI 提交层，消除单条命令的 CPU 固定开销；**Stage 3** 从 GPU 光栅化负载与 DrawCall 数量入手进一步降本。

---

### Stage 0：调试开销剥离与 Release 基线采集（✅ 已完成）

1. ✅ **默认关闭调试性 Pass 与周期对比尖峰**：`--check-culling` 默认关闭；legacy 对比路径已删除（见 §2.1）。
2. ✅ **编跑 Release 基线与增加 `--no-gpu-profiling`**：已完成 D3D11 / GL4 双后端 Debug/Release 实测并填入 §2.4。

---

### Stage 1：接入引擎管线化剔除（✅ 已完成）

> 架构与实现细节见前置文档：**[`FrustumCulling-And-Bound-Sync-Design-todo.md`](FrustumCulling-And-Bound-Sync-Design-todo.md)**（`E-08`、`E-01`）与 **[`Pipeline-OcclusionCulling-Design-todo.md`](Pipeline-OcclusionCulling-Design-todo.md)**（§3、§4）。

1. ✅ **标准 `FrustumBound` 视锥剔除（`E-01`、`E-04`）**：城市物件迁为标准 `GameObject + Geometry + AabbBound`，相机挂 `FrustumBound` 并在 `ForwardRenderPipeline::cull()` 前同步。原预估每帧参与排序、代理查询与绘制的物件从 `1,521` 降至 `~350 ~ 550` 个，实测为 `45.0 ~ 926.2`（默认 15s 起始段 `456.8 ~ 748.8`）。
2. ✅ **管线三阶段 OC（`E-02`、`E-03`）**：Pass 1 无条件绘制近平面物体（N）、无有效历史物体（U）与已知可见物体（V）；Pass 2 在不透明深度就绪后批量发代理查询（先 H 后 U/V）；Pass 3 对上帧被遮挡物体（H）以本帧查询为谓词补画。代理状态每帧只切换一次。
3. ✅ **去掉 PS 逐物件 CB**：染色烘进顶点色，`CityPS` 不再依赖逐物件常量缓冲。

---

### Stage 2：RHI 与引擎提交层基础设施优化（✅ 已完成）

即使 Stage 1 已把每帧参与绘制的物件降到数百个，每条 RHI 命令仍有堆分配、加锁、红黑树和 vector 拷贝等固定开销，高 DrawCall 场景在标准 `ForwardRenderPipeline` 下仍会遇到 CPU 瓶颈。Stage 2 针对 Core / D3D11 / GL4 公共提交链路做底层优化。

> **S2-0 分线程耗时拆解与实测基线（✅ 已完成）**：
> - 在 `RHIThread`、`Agent::FrameTimingStats` 与 `OcclusionCullingBehaviour::logStats()` 增加 `CPU (clear, update, record, waitRHI)` 与 `RHI exec (cmds)` 统计。
> - S2-0 基线拆解：D3D11 Release `CPU 15.39~15.93 ms`（`clear 4.09~4.21`, `update 3.88~4.36`, `record 6.92~7.21`, `waitRHI 0.001~0.293`）、`RHI exec 1.85~2.68 ms`；GL4 Release `CPU 10.54~11.82 ms`（`clear 3.27~3.65`, `update 2.24~2.50`, `record 5.02~5.57`）、`RHI exec 3.41~3.99 ms`。主线程为主要瓶颈，完成 S2-1+S2-2 后主线程降到 `~2.1~3.5 ms`，GL4 的 `RHI exec 3.01~3.33 ms` 随后成为次级瓶颈并由 S2-3 / S2-5 / S2-6 + GL4 热路径优化解决。

#### S2-1 `RHICommand` 脱离 `ObjectTracer`，并支持按需开启追踪（✅ 已完成）
- **目标文件**：`source/Core/Include/RHI/T3DRHICommand.h`、`source/Core/Include/T3DTypedef.h`、`source/Core/Source/Kernel/T3DAgent.cpp`、`source/System/Include/Object/T3DObjectTracer.h` / `.cpp`
- **实施结果**：
  1. `RHICommand` 脱离 `Object`（移除 `T3D_DECLARE_SMART_PTR(RHICommand)`），不再触发引用计数与 `ObjectTracer`。
  2. `ObjectTracer::mIsEnabled` 改为 `std::atomic<bool>`，`addObject()`/`removeObject()` 在加锁前判开关。
  3. `Agent::initObjectTracer()` 默认关闭，支持编译宏 `T3D_ENABLE_OBJECT_TRACER` 或环境变量 `T3D_OBJECT_TRACER=1`（`Environment::has`/`get`）按需开启做 0 泄漏验证。

#### S2-2 `RHIThread` 命令队列改为双缓冲帧级线性分配器（Frame Arena）（✅ 已完成）
- **目标文件**：`source/Core/Include/RHI/T3DRHIThread.h`、`source/Core/Source/RHI/T3DRHIThread.cpp`
- **实施结果**：
  1. 双缓冲 `CommandArena`（默认 512 KB/块按需追加、按 `alignof(T)` 对齐）+ `TArray<RHICommand*> mCommandLists[2]`（`reserve(4096)`）替代 `T3D_NEW` + `TList<RHICommandPtr>`；通过带 `T3D_ENGINE_API` 的 `RHIThread::allocateCommandMemory()` 供跨 DLL `enqueue_unique_command` placement new 构造。
  2. `exchange()` 顺序析构 `cmd->~RHICommand()` 后 O(1) 复位 Arena 游标；`clear` 从 `~4.1 ms` 降至 **`0.02 ~ 0.04 ms`**（~100× 加速）。

#### S2-3 消除 `set*ConstantBuffers` 堆分配（✅ 已完成）
- **目标文件**：`source/Core/Include/RHI/T3DRHICapabilities.h/.cpp`、`T3DRHIContext.h/.cpp`、`source/Core/Include/Material/T3DShaderVariantInstance.h/.cpp`、`T3DForwardRenderPipeline.cpp`、`T3DOcclusionCuller.cpp`、`T3DD3D11Context.h/.cpp`
- **实施结果**：
  1. `RHIContext` 新增 `setVS/PS/HS/DS/GS/CSConstantBuffer(...)` 单槽位接口（`RHICapabilities::checkConstantBufferRange` 复用单缓冲校验）；`ShaderVariantInstance` 新增 `hasDirtyConstantBuffersExcluding()`。
  2. `ForwardRenderPipeline`（`setupWorldMatrix`、`bindIdentityWorldMatrix`）与 `OcclusionCuller::issueProxyQueries` 逐物体只走单槽位 `ctx->setVSConstantBuffer(...)`。
  3. `D3D11Context::setConstantBuffers` 4 个 `TArray` 改为栈定长数组，并实现零堆分配的单槽位 `setConstantBuffer` 重载。

#### S2-4 冗余状态命令过滤（✅ 已完成 — 方案 A）
- **目标文件**：`source/Core/Include/Render/T3DForwardRenderPipeline.h`、`source/Core/Source/Render/T3DForwardRenderPipeline.cpp`
- **实施结果**：采用**方案 A（管线层缓存）**，在 `ForwardRenderPipeline` 中缓存并过滤 `BlendState`、`DepthStencilState`、`RasterizerState`、`PrimitiveType`、`VertexDeclaration`（及 S3-2 补充的 `VertexBuffer` 绑定），在 `beginPass`、`endPass`、`reset`、代理查询后、`beginValidationChecks` 内外及 `renderSkybox`/`blitPostProcess` 处调用 `invalidateRHIStateCache()`。已满足全后端 `< 2 ms` 目标，未强行改动所有后端实现方案 B。

#### S2-5 GL4 逐物件 UBO 绑定快速路径与热路径优化（✅ 已完成）
- **目标文件**：`source/Plugins/Renderer/OpenGL4/Window/Include/T3DGL4Context.h`、`source/Plugins/Renderer/OpenGL4/Window/Source/T3DGL4Context.cpp`、`T3DGL4RenderBuffer.h`
- **实施结果**：
  1. `mPendingUBOs` 由 `TMap` 改为预分配 16 槽位 `TArray<PendingUBO>`，新增按阶段槽位脏掩码 `mUBODirtyMask` 与 `mBoundProgramBlocks` 来源缓存，同 program 下仅对脏槽位调用 `glBindBufferBase/Range`。
  2. 同步消除 GL4 热路径三大额外开销：`GL4Context::render(indexed)` 中的 `glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING)` 限为 `#if defined(T3D_DEBUG)`；缓存 `mActiveGLProgram`、`mTexturesDirty`/`mLastTextureBoundProgram`、`mSSBODirty`/`mLastSSBOBoundProgram` 跳过冗余 `glUseProgram`/纹理/SSBO 重绑；`applyVertexLayout` 为同 signature 声明提供免 `glDisableVertexAttribArray` 与免语义查找的快速路径。GL4 `RHI exec` 从 `~3.4 ~ 4.0 ms` 降至 **`1.53 ~ 1.73 ms`**（`waitRHI ~0.07 ms`）。

#### S2-6 命令参数拷贝瘦身（✅ 已完成 — 单流 VB + 评估保留智能指针）
- **目标文件**：`source/Core/Include/RHI/T3DRHIContext.h/.cpp`、`T3DForwardRenderPipeline.cpp`、`T3DOcclusionCuller.cpp`、`T3DD3D11Context.h/.cpp`、`T3DGL4Context.h/.cpp`
- **实施结果**：
  1. 新增单流 `RHIContext::setVertexBuffer(uint32_t slot, VertexBuffer *buffer, uint32_t stride, uint32_t offset)`，并在 `ForwardRenderPipeline`、`OcclusionCuller`、`D3D11Context`（含 `setVertexBuffers` 栈定长数组化）与 `GL4Context`（仅在绑定变化时递增 `mVertexBufferRevision`）落地。
  2. 经排查 `ResourceManager::unloadUnused()` 与 `D3D11RenderBuffer`/`GL4RenderBuffer` 销毁路径，部分资源释放不经帧末 `postFrameEndTask`，强行裸指针化存在悬空风险；且 S2-1 开启后命令析构总耗时已降至 `0.02~0.04 ms`（全帧），保留 `Ptr` 捕获保证安全性。

---

### Stage 3：GPU 负载与 DrawCall 数量优化（✅ 已完成）

#### S3-1 城市着色器开启背面剔除（✅ 已完成）
- **目标文件**：`source/Samples/26-OcclusionCullingApp/OcclusionCullingShaders.cpp`、`source/Samples/26-OcclusionCullingApp/OcclusionCullingApp.cpp`
- **实施结果**：排查绕序后发现 `CityGround` 沥青面与 `addBeam()` 为顺时针正面（Tiny3D 左手系默认 `FrontAnticlockwise == false`），而 `addBox()` 此前按逆时针（CCW）生成三角形，依赖 `CullingMode::kNone` 才得以显示。将 `addBox()` 索引顺序统一为 `{ q.a, q.cc, q.b, q.a, q.d, q.cc }`（CW 朝外）后，把 `OcclusionCullingShaders.cpp:294` 改为 `CullingMode::kBack`，双后端 `--check-culling` 全程验证零异常、零穿帮。

#### S3-2 非索引绘制与共享顶点缓冲合批（✅ 已完成）
- **目标文件**：`source/Core/Include/Resource/T3DSubMesh.h` / `.cpp`、`source/Core/Include/Component/T3DRenderable.h`、`source/Core/Include/Component/T3DGeometry.h` / `.cpp`、`source/Core/Include/Render/T3DForwardRenderPipeline.h` / `.cpp`、`source/Samples/26-OcclusionCullingApp/OcclusionCullingApp.cpp`
- **实施结果**：
  1. **非索引绘制**：`SubMesh` 支持空索引缓冲（跳过创建 `mIB`）并记录 `mVertexStart` / `mVertexCount`；`Renderable`/`Geometry` 暴露 `getVertexStart()` / `getVertexCount()`，`ForwardRenderPipeline::submitRenderable()` 在 `ib == nullptr` 时直接调用 `ctx->render(vertexCount, startVertex)`。
  2. **共享单一城市顶点缓冲 + 管线 VB 绑定缓存**：`26-OcclusionCullingApp` 将 `CityGround` 与 1,521 个城市物件全部打包进单一非索引 `CityAtlas` `Mesh`（1 个 `VertexBuffer`、0 个 `IndexBuffer`），`ForwardRenderPipeline` 新增 `setCachedVertexBuffer()` 过滤相同 VB 切换，单帧命令数再降 ~1,500+ 条（`6,900` → `2,600 ~ 5,370` cmds）。
  3. **Pass 1 N/V 类实例化评估**：场景 H 类占比 ~84%（需逐物体谓词）且建筑/车辆尺寸颜色各异，Pass 1 同几何占比极小，若强行改为 CPU `DynamicBatch` 反而增加 CPU 顶点变换开销；GPU 帧耗时已稳定在 `~1.2 ~ 1.7 ms`（远低于 `< 5 ms` 目标），故保留标准 `Tiny3DPerDraw` 路径（后续若拓展同构植被/路灯万级实例再按需引入实例化变体或 Indirect Draw）。

---

## 4. 预期性能与验收指标

### 4.1 分阶段性能预期

> 原表以迁移前 `167 ~ 217 ms` 为起点估算各阶段收益。迁移后基线尚未复测（§2.4），Stage 2 / Stage 3 的数值预期需在复测后重新估算，此处只保留定性目标。

| 阶段 | 核心动作 | 状态 | 目标 |
|---|---|---|---|
| **迁移前** | Sample 手画全城（Debug，D3D11） | 历史 | CPU `167 ~ 217 ms`，GPU `45 ~ 60 ms`，~5 FPS |
| **Stage 0** | 关默认 `Culling Check`、去周期对比 & Release 新基线 | ✅ | 去掉 ~7,600 条/帧校验命令与每 2 秒 ~50 ms 尖峰；完成 D3D11/GL4 基线采集 |
| **Stage 1** | 管线 `FrustumBound` + 三阶段 OC + 去 PS 逐物件 CB | ✅ | D3D11 Release CPU `9.46 ms`、GPU `1.68 ms`（~106 FPS）；GL4 Release CPU `9.81 ms`、GPU `1.55 ms`（~109 FPS）；消除 GPU 串行气泡 |
| **Stage 2** | `RHICommand` 去 `ObjectTracer` + Frame Arena + CB / VB 零堆分配 + 冗余状态过滤 + GL4 UBO/布局快速路径 | ✅ | Release 主线程与 RHI 线程耗时均 `< 2 ms`（D3D11 CPU `1.40~1.89 ms` / RHI `0.38~0.84 ms`；GL4 CPU `1.93~2.05 ms` / RHI `1.60~1.85 ms`） |
| **Stage 3** | 背面剔除（修正 `addBox` CW 绕序）+ 非索引绘制 + 共享单一 `CityAtlas` VB + 管线 VB 缓存 | ✅ | D3D11 Release CPU **`1.22 ~ 1.50 ms`**、RHI **`0.33 ~ 0.85 ms`**、GPU **`1.21 ~ 1.49 ms`**；GL4 Release CPU **`1.78 ~ 1.82 ms`**、RHI **`1.53 ~ 1.73 ms`**、GPU **`0.85 ~ 1.70 ms`** |

### 4.3 实测验收结果（2026-12-15 全量验证）

| 验收项 | D3D11 实测结果 | GL4 实测结果 | 达标 |
|---|---|---|---|
| **Release 无 Profiling（`--no-gpu-profiling`）** | CPU **`1.22 ~ 1.50 ms`**（clear `0.020~0.036`, update `0.71~0.78`, record `0.48~0.78`, waitRHI `0.001`），RHI exec **`0.33 ~ 0.92 ms`**（2,596~5,365 cmds） | CPU **`1.78 ~ 1.91 ms`**（clear `0.027~0.031`, update `0.93~0.98`, record `0.69~0.79`, waitRHI `0.074~0.107`），RHI exec **`1.53 ~ 1.73 ms`**（4,425~5,376 cmds） | ✅ 双线程 `< 2 ms` |
| **Release（GPU Profiling ON）** | CPU `1.36 ms`，RHI `0.55 ms`，GPU **`1.21 ~ 1.49 ms`**（`Opaque 1.18`, `OC Proxy 0.67`, `OC Pass3 0.49`），顶层误差 `0.000 ms`，`dropped 0` | CPU `1.62 ms`，RHI `1.37 ms`，GPU **`0.85 ~ 1.70 ms`**（`Opaque 0.71`, `OC Proxy 0.68`），顶层误差 `<= 0.013 ms`，`dropped 0` | ✅ GPU `< 5 ms` |
| **Release 1,080 m 全程 `--check-culling`** | 绕行 6 个转角回起点，`since start 0 / 100,218+ frames bad`，CPU `0.98~1.77 ms`，GPU `0.10~2.36 ms` | 绕行 6 个转角回起点，`since start 0 / 80,926+ frames bad`，CPU `1.01~2.91 ms`，GPU `0.16~2.17 ms` | ✅ 零穿帮 |
| **Debug + `T3D_OBJECT_TRACER=1` 泄漏与校验层** | CPU `24.66~25.23 ms`（原 `93.72 ms`），RHI `2.71~3.00 ms`，Debug Layer 无 error/warning，**`Total leak objects 0`** | CPU `24.61~25.73 ms`（原 `86.91 ms`），RHI `3.56~3.91 ms`，GL Debug 无 error/warning，**`Total leak objects 0`** | ✅ 0 泄漏 |
| **Sample 与单元测试回归** | `22-DynamicBatchApp`、`12-ShadowApp`、`16-SkyboxApp`、`19-PostProcessingApp`、`13-SkeletalAnimationApp`（仅用例预期 `NonExistentClip`）、`03-IntersectionApp`（`E-01`/`E-08` `failures=0`）全通过 | 同左（D3D11 / GL4 双后端全部正常退出，无渲染/状态异常） | ✅ 无回归 |

### 4.2 性能与回归验收清单（D3D11 & GL4 双后端）

1. **帧率与耗时目标**：Release 下主线程与 RHI 线程耗时均 `< 2 ms`，GPU 帧耗时 `< 5 ms`，全路线行驶无周期性掉帧尖峰。
2. **分线程统计**：按 §2.3 输出主线程（`beginFrame` 命令析构、录制入队）与 RHI 线程（命令执行）的分项耗时，作为每个 Stage 2 子任务的前后对比依据。
3. **零穿帮校验不退化**：显式打开 `--check-culling`（管线 `enableOcclusionCullingValidation(true)`）跑完 1,080 m 全部 6 个转角，`logStats()` 输出的 `since start` 坏帧数为 **0**。
4. **剔除与统计真实性**：`OC visible / tested`、`DrawCalls` 随视野动态变化；GPU 分组 `Opaque`、`OC Proxy Queries`、`OC Pass3 H-Class`、`OC Validation Check` 中不再出现 25+ ms 的串行气泡；`GPUProfiler` 顶层分组之和与整帧时间误差 `< 0.05 ms`，`dropped == 0`。
5. **G-08 / G-09 / G-13 兼容**：Debug Layer / GL Debug Context 无 error / warning，退出 0 内存泄漏（`ObjectTracer` 打开单独验证一次）。
6. **S2-4 方案 B / S2-6 第 2 点的额外回归**：全部 Sample 在 D3D11 / GL4 下画面无差异，资源销毁路径无悬空访问。

---

## 5. 实施顺序与依赖关系

```
[Stage 0] 关默认校验 & 复测迁移后基线（§2.4）✅
    │
    ▼
[Stage 1] 前置文档 E-08、E-01、E-09、E-02 ~ E-04 ✅
    │
    ▼
[分线程测量] 确认瓶颈在主线程还是 RHI 线程（§2.3，S2-0）✅
    │
    ▼
[Stage 2] S2-1 → S2-2 → S2-3 / S2-5 / S2-6 → S2-4（方案 A）✅
    │
    ▼
[Stage 3] S3-1 背面剔除 → S3-2 非索引绘制与共享 VB ✅
    │
    ▼
[全量回归] D3D11 & GL4 Debug/Release 帧率、0 穿帮、0 内存泄漏验收 ✅
```

| 序号 | 任务项 | 状态 | 依赖 | 涉及主要文件 |
|---|---|---|---|---|
| 1 | **S0-1**：`--check-culling` 默认关闭，删除周期 legacy 对比 | ✅ `1f21f924` | 无 | `OcclusionCullingApp.cpp`、`OcclusionCullingBehaviour.h/.cpp` |
| 2 | **S0-2**：复测迁移后 Debug / Release 基线，增加关闭 GPU Profiling 的开关 | ✅ 本次完成 | 无 | `OcclusionCullingApp.cpp`、本文 §2.4 |
| 3 | **S1**（前置 `E-08`、`E-01`、`E-09`、`E-02 ~ E-04`）：视锥剔除、三阶段 OC、G-13 环形 CB、Sample 迁移 | ✅ `46bfad15` `40d2f67b` `ab34f3d1` `8d1caf57` `a337ccb1` `bb4889ab` `1f21f924` | 前置文档 | 见 [`FrustumCulling-And-Bound-Sync-Design-todo.md`](FrustumCulling-And-Bound-Sync-Design-todo.md) 与 [`Pipeline-OcclusionCulling-Design-todo.md`](Pipeline-OcclusionCulling-Design-todo.md) |
| 4 | **S2-0**：主线程 / RHI 线程分项耗时统计 | ✅ | 无 | `T3DRHIThread.h/.cpp`、`T3DAgent.h/.cpp`、`OcclusionCullingBehaviour.h/.cpp` |
| 5 | **S2-1**：`ObjectTracer` 先判开关再加锁；`RHICommand` 脱离 `Object`；`initObjectTracer()` 按需开启 | ✅ | 无（可独立并行） | `T3DObjectTracer.h/.cpp`、`T3DRHICommand.h`、`T3DTypedef.h`、`T3DAgent.cpp` |
| 6 | **S2-2**：`RHIThread` 双缓冲 Frame Arena 替换 `T3D_NEW` + `std::list` | ✅ | S2-1 第 1 点 | `T3DRHIThread.h`、`T3DRHIThread.cpp` |
| 7 | **S2-3**：D3D11 `setConstantBuffers` 栈数组化、单槽位 CB 接口、管线改用单槽位更新、GL4 固定槽位 | ✅ | 无 | `T3DRHIContext.h/.cpp`、`T3DRHICapabilities.h/.cpp`、`T3DD3D11Context.h/.cpp`、`T3DGL4Context.h/.cpp`、`T3DForwardRenderPipeline.cpp`、`T3DOcclusionCuller.cpp` |
| 8 | **S2-4**：冗余状态过滤（方案 A 管线层） | ✅ | 无 | `T3DForwardRenderPipeline.h/.cpp` |
| 9 | **S2-5**：GL4 逐槽位脏标记与 UBO 绑定快速路径 + 布局/纹理/SSBO/Program 热路径优化 | ✅ | S2-3 第 4 点 | `T3DGL4Context.h/.cpp`、`T3DGL4RenderBuffer.h` |
| 10 | **S2-6**：单流 `setVertexBuffer` 接口与执行侧栈数组（智能指针经评估保留保证销毁安全） | ✅ | S2-2 | `T3DRHIContext.h/.cpp`、`T3DD3D11Context.h/.cpp`、`T3DGL4Context.h/.cpp`、`T3DForwardRenderPipeline.cpp`、`T3DOcclusionCuller.cpp` |
| 11 | **S3-1**：城市着色器开启背面剔除（同步修正 `addBox` 绕序为 CW） | ✅ | 无 | `OcclusionCullingShaders.cpp`、`OcclusionCullingApp.cpp` |
| 12 | **S3-2**：非索引绘制 + `CityAtlas` 共享单一 VB + 管线 VB 缓存 | ✅ | 无 | `T3DSubMesh.h/.cpp`、`T3DRenderable.h`、`T3DGeometry.h/.cpp`、`T3DForwardRenderPipeline.h/.cpp`、`OcclusionCullingApp.cpp` |
