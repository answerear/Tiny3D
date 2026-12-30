# 引擎渲染管线能力沉淀方案：三阶段遮挡剔除（OC）与 G-13 环形常量缓冲

> **登记日期**：2026-12-04
>
> **修订记录**：
> - 2026-12-07：模块一改为版本号惰性更新（C 方案），新增任务 `E-08`。
> - 2026-12-07：结合代码 review 修订。修正 `FrustumBound::isEnabled()` 默认关闭导致视锥同步失效、`TreeNode::removeChild(key)` 回调实参错误、OC 历史谓词会延迟一帧漏画等问题。拆分 `Tiny3DPerDraw` 常量缓冲（新增任务 `E-09`），并补充遮挡剔除原理章节。
> - 2026-12-08：版本号命名调整（`mWorldTRSVersion`、`mProjMVersion`、`mCachedDirtyVersion`）；`Bound` 启用开关统一合并至基类 `Component::mEnabled`（默认 `true`、`supportsEnabled() == true`，不考虑旧场景兼容），`cull()` / `frustumCulling()` / OC 同步检查 `isEnabled()` 并在回退时取第一个启用的 `Bound`。
> - 2026-12-08：将视锥剔除与变换/包围体同步修正（`E-08`、`E-01`）独立沉淀为前置文档 [`FrustumCulling-And-Bound-Sync-Design-todo.md`](FrustumCulling-And-Bound-Sync-Design-todo.md)。
> - 2026-12-09：将遮挡剔除（OC）与顺序无关透明（OIT）拆分为两份独立文档，OIT 部分移至 [`Pipeline-OIT-Design-todo.md`](Pipeline-OIT-Design-todo.md)。
> - 2026-12-09：结合代码 review 修订。`E-09` 按常量缓冲现状重新定范围（`Tiny3DPerDraw` 已只含物体矩阵，保留原名；骨骼矩阵移出 `Tiny3DPerFrame`；`updateConstantBuffers()` 加脏标记）；OC 状态表改为按帧龄淘汰（`removeRenderable()` 无调用方）；明确 `mFrameIndex` 定义；修正 `lastFrustumVisibleFrame` 先写后读导致全部归入 U 类的问题；补充深度桶与动态合批的互斥规则、近平面阈值公式、Pass 2 先发 H 类、校验容限、编辑器线框模式关闭 OC、`supportsConstantBufferNoOverwrite` 能力位、代理常量格式、Pass 3 按材质分组、参与队列范围与 `kQueryRing` 取值约束；更新代码行号。
> - 2026-12-09：将与着色模型无关的三阶段遮挡剔除与 G-13 环形 CB 逻辑抽离为独立的 `OcclusionCuller`（`T3DOcclusionCuller.h/.cpp`），使 `ForwardRenderPipeline` 与后续延迟渲染管线共用一套剔除状态、代理查询与环形缓冲基础设施；同步补充 MRT 全槽位禁写等延迟管线兼容要求。
> - 2026-12-14：结合代码核对，`E-09`、`E-02`、`E-03`、`E-04` 已全部落地（`8d1caf57`、`a337ccb1`、`bb4889ab`、`1f21f924`）。新增第 6 节「实施结果与设计偏差」，记录实际接口与本文设计的对应关系、未实现项与验收情况；第 1 节、§3.1.3 标注为迁移前现状；更新代码行号与验收指标中的 GPU 分组名。
> - 2026-12-14（续）：补齐 `OcclusionCuller::kMaxHistoryAge = 8` 历史时效判定；完成 D3D11 / GL4 双后端 Debug/Release 实测、1,080 m 全程 `--check-culling`（27,448 帧 0 坏帧）及主要 Sample 回归，实测结果记入第 6 节。
>
> **状态**：✅ 已完成（核心任务与 `kMaxHistoryAge` 历史时效判定均已实现；核心验收实测已完成，可选扩展未做，待人工目视确认项见 §6.4）
>
> **前置依赖**：**[`FrustumCulling-And-Bound-Sync-Design-todo.md`](FrustumCulling-And-Bound-Sync-Design-todo.md)**（任务 `E-08`、`E-01`：负责版本号惰性同步、`Bound` 开关统一及零滞后视锥剔除基座；✅ 已完成）
>
> **定位**：此前 `26-OcclusionCullingApp`（G-07/G-08/G-13）是作为 RHI 原语验证 Sample 实现的，核心渲染逻辑写在 `OcclusionCullingBehaviour::onPostRender()` 中，直接手写裸 `RHIContext` 调用并绕开了引擎场景树与 `ForwardRenderPipeline`。本文档旨在将这些本属于引擎的能力正式沉淀回核心渲染管线：
> 1. **独立的 `OcclusionCuller`（三阶段 OC + G-13 环形常量缓冲）**：沉淀状态管理、分类排序、代理查询、校验工具与 `Tiny3DPerDraw` 环形 CB，由 `ForwardRenderPipeline` 率先接入并支持后续延迟渲染管线直接复用（依赖前置文档提供的零滞后世界包围体、视锥剔除与有效 `Bound` 解析规则）；
> 2. **逐物体常量缓冲整理（`E-09`）**：把 `tiny3d_BoneMatrices` 从 `Tiny3DPerFrame` 移到独立的 `Tiny3DSkinning`，`setupWorldMatrix()` 只更新 `Tiny3DPerDraw`，其余常量缓冲按脏标记上传，支撑逐物体环形 CB 偏移绑定；
> 3. **Sample 迁移**：`26-OcclusionCullingApp` 改回使用标准 `GameObject` / `Geometry` / `Material` / `AabbBound` 体系，删除 `onPostRender()` 中的裸绘制循环。
>
> **下游依赖文档**：[`OcclusionCullingApp-Performance-Optimization-Plan-todo.md`](OcclusionCullingApp-Performance-Optimization-Plan-todo.md)（卡顿分析与 RHI/提交层性能落地依赖本文的管线化架构）
>
> **相关文件**：
> - 遮挡剔除器：`source/Core/Include/Render/T3DOcclusionCuller.h`、`source/Core/Source/Render/T3DOcclusionCuller.cpp`
> - 管线与相机：`source/Core/Include/Render/T3DForwardRenderPipeline.h`、`source/Core/Source/Render/T3DForwardRenderPipeline.cpp`、`source/Core/Include/Render/T3DRenderPipeline.h`、`source/Core/Include/Component/T3DCamera.h`、`source/Core/Source/Component/T3DCamera.cpp`
> - 着色器公共变量：`assets/editor/builtin/shaders/Tiny3DShaderVariables.cginc`、`assets/samples/meshes/Tiny3DShaderVariables.cginc`
> - 材质与可渲染对象：`source/Core/Include/Component/T3DRenderable.h`、`source/Core/Include/Material/T3DMaterial.h`、`source/Core/Source/Material/T3DShaderVariantInstance.cpp`（`updateConstantBuffers()`）
> - RHI：`source/Core/Include/RHI/T3DRHIContext.h`（`beginQuery` / `endQuery` / `resolveQuery` / `setPredication`）、`source/Core/Include/RHI/T3DRHICapabilities.h`
> - Sample：`source/Samples/26-OcclusionCullingApp/*`
> - 关联文档：`doc/todo/RHI-D3D11-Modern-Engine-Gaps-todo.md`（G-07、G-08、G-09、G-13）、[`Pipeline-OIT-Design-todo.md`](Pipeline-OIT-Design-todo.md)

---

## 1. 现状问题：验证型 Sample 绕开了引擎体系

> 本节描述的是迁移前（`1f21f924` 之前）的现状，问题已由 `E-02 ~ E-04` 解决，见第 6 节。

目前仓库中，引擎其实已经具备较完整的基础框架（`GameObject` 场景树、`Geometry`、`AabbBound` / `FrustumBound`、`ForwardRenderPipeline` 动态合批等），但遮挡剔除与环形 Per-Object 常量缓冲仍停留在“Sample 自管”状态：

| Sample | 当前实现方式 | 存在的问题 |
|---|---|---|
| `26-OcclusionCullingApp` | 1,521 个城市物件全部打包在一个 `mObjectVB` 中，在 `OcclusionCullingBehaviour::onPostRender()` 手写排序、代理查询、条件渲染和环形 CB | 1. 相机未挂 `FrustumBound`，物件未进场景树，引擎内置视锥剔除完全不起作用；<br/>2. 其他正常场景无法使用遮挡剔除（OC）与 G-13 环形常量缓冲；<br/>3. 同帧“画代理紧接着条件渲染本体”产生严重 GPU 串行气泡。 |

本方案的核心目标就是：**让业务层只需通过标准组件（`FrustumBound`、`Geometry`、`AabbBound`）和相机开关，即可直接获得引擎原生支持的视锥剔除与零穿帮遮挡剔除能力。**

---

## 2. 前置基础：视锥剔除与变换/包围体同步（已独立）

> 详细问题分析、C 方案设计与 `E-08` / `E-01` 实施细节见独立前置文档：**[`FrustumCulling-And-Bound-Sync-Design-todo.md`](FrustumCulling-And-Bound-Sync-Design-todo.md)**。

本管线方案直接依赖该前置文档完成的以下契约：
1. **版本号惰性同步**：`Transform3D::mWorldTRSVersion`、`Camera::mProjMVersion` 与 `Bound` 家族的惰性 `ensureUpdated()`，保证 `cull()` 与渲染阶段读取到的相机视图矩阵、`FrustumBound` 及各物体世界包围体当帧零滞后，同时静态物体无每帧空转。
2. **`Bound` 开关统一与有效包围体解析**：`Bound` 复用 `Component::mEnabled`（默认 `true`、`supportsEnabled() == true`），`ForwardRenderPipeline::cull()`（`T3DForwardRenderPipeline.cpp:354, 396` 调用 `syncFromCamera()`）与 `GameObject::frustumCulling()` 均检查 `isEnabled()`；物体有效 `Bound` 按“`renderable->getRenderBound()` 优先，为 `nullptr` 时取 `go->getComponents<Bound>()` 中第一个 `isEnabled()` 为 `true` 的 `Bound`”解析。
3. **帧内时序约定**：相机位姿仅在 `onUpdate()` / `onLateUpdate()` 中修改，`onPreRender()` 不改位姿。

---

## 3. 引擎原生遮挡剔除（OC）与 G-13 环形常量缓冲

### 3.1 遮挡剔除原理

#### 3.1.1 为什么视锥剔除之后还需要遮挡剔除
视锥剔除只能去掉“不在相机视野范围内”的物体。在城市、室内这类深度复杂的场景里，视锥内的大部分物体其实被近处的建筑或墙体完全挡住。以 `26-OcclusionCullingApp` 实测为例：沿街行驶时视锥内约有 350～550 个物件，但真正能看到的只有约 118 个。被挡住的物体仍然要经过顶点处理、光栅化和深度测试，只是像素最终被深度测试丢弃，CPU 提交成本和 GPU 前端成本都白白付出。

遮挡剔除的目标是：在提交绘制之前，判断一个物体是否会被已有的深度完全挡住，挡住就不画。

#### 3.1.2 硬件遮挡查询与代理包围盒
GPU 提供“遮挡查询”：在 `beginQuery` 与 `endQuery` 之间发出的绘制，GPU 统计有多少个样本通过了深度测试。
- `QueryType::kOcclusion` 返回通过的样本数；
- `QueryType::kBinaryOcclusion` 只返回“是否有任意样本通过”（0 或 1），可以提前终止统计，开销更小，也是条件渲染要求的类型。

用物体本身的网格做查询，成本和直接画它差不多，没有意义。所以用一个**代理几何体**代替：物体世界 AABB 对应的 12 个三角形（36 顶点立方体）。代理绘制时：
- 开启深度测试（`kLessEqual`），**关闭深度写入**，避免代理把深度缓冲弄脏；
- 颜色写入掩码设为 `kWriteMaskNone`，不输出颜色；
- 着色器只做位置变换。

因为 AABB 完全包住物体，“包围盒的所有像素都被挡住”可以推出“物体一定被挡住”。反过来，包围盒可见时物体不一定可见，只会多画，不会漏画。这个性质叫**保守性**：遮挡剔除允许误判为可见（浪费一些性能），但绝不允许误判为不可见（画面上物体突然消失，即“穿帮”）。

保守性有一个例外：**包围盒与相机近平面相交时**，盒子靠近相机的那几个面会被近平面裁掉，剩下的面可能全部被挡住，查询结果为 0，但相机其实就站在物体里面或紧贴着它。所以离相机很近（相机到 AABB 最近点距离小于近平面安全阈值）的物体必须跳过查询、无条件绘制。

近平面安全阈值不能直接取近平面距离 \(d_{near}\)。近平面矩形四个角到相机的距离是
\[
d_{corner} = d_{near}\sqrt{1+\tan^2\!\left(\tfrac{fov_y}{2}\right)\left(1+aspect^2\right)}
\]
AABB 只要进入以相机为球心、\(d_{corner}\) 为半径的球内就可能被近平面裁掉，因此阈值取 \(k \cdot d_{corner}\)（建议 \(k = 2\)，并且不小于 0.5 m）。作为参考，现有 `26-OcclusionCullingApp` 的近平面为 0.3，使用的阈值是最近点距离平方大于 1.0（即 1 m）。

#### 3.1.3 查询结果怎么用：三种方式及其代价
| 方式 | 做法 | 问题 |
|---|---|---|
| CPU 阻塞读回 | 发完查询后立刻在 CPU 上等结果，再决定是否提交绘制 | CPU 要等 GPU 执行完这条查询，CPU 与 GPU 完全串行，帧时间暴涨，不可用 |
| CPU 非阻塞延迟读回 | 用 `resolveQuery()` 非阻塞读取，结果通常要 1～3 帧后才就绪（开启 RHI 线程时更晚），用旧结果决定本帧是否绘制 | 没有等待，但结果是旧的：物体在这几帧里刚从遮挡后露出来时会被漏画几帧 |
| GPU 条件渲染（Predication） | `setPredication(query)` 后提交绘制，由 GPU 根据查询结果决定执行还是跳过（本引擎 D3D11 对应 `SetPredication(query, FALSE)`，GL4 对应 `glBeginConditionalRender(..., GL_QUERY_WAIT)`） | CPU 不用等，但 GPU 执行到这条绘制时必须等这条查询完成 |

迁移前的 `26-OcclusionCullingApp` 用的是第三种，而且是逐物体“发代理查询 → 立刻对它做条件渲染”。GPU 是流水线结构，正常情况下前一个绘制还在光栅化时下一个绘制已经开始处理顶点。但条件渲染的绘制必须等紧挨着的那个代理查询**彻底走完**深度测试才能决定执行与否，流水线被迫排空。1,521 个物体就有 1,521 次排空，这就是 `City Objects` 区段在顶点量很小的情况下仍耗时 26～32 ms 的原因。

解决排空的关键是**拉开查询与消费之间的距离**：先把一批查询全部发出去，再统一消费。等 GPU 执行到第一个条件绘制时，排在前面的查询早已完成，几乎不用等待。

#### 3.1.4 时间相干性与“延迟一帧漏画”问题
相邻两帧的相机和物体变化很小，上一帧被挡住的物体，这一帧大概率仍被挡住，这叫**时间相干性**。常见的简化做法是“用上一帧的查询结果作为本帧的谓词”，这样查询与消费天然隔了一帧，没有排空。

但这种做法**不满足保守性**：如果一个物体上一帧被挡住、这一帧刚从遮挡物后面露出来（例如转过街角，后面的楼本来就在视锥内，只是被前面的楼挡住了），上一帧的结果是“不可见”，本帧会被跳过，画面上这栋楼要晚一帧才出现。仅靠“刚进入视锥的物体无条件绘制”只能覆盖“从视锥外进入”的情况，覆盖不了“视锥内从遮挡后露出”的情况。这一帧的穿帮正是 `Culling Check` 校验要抓的坏帧，无法满足 §5.1 “坏帧为 0”的验收标准。

#### 3.1.5 本方案：延迟分类 + 当前帧深度批量复测 + 条件补画
本方案借鉴 CHC++（Coherent Hierarchical Culling）与 GPU 驱动管线中“两阶段 Hi-Z 剔除”的思路，用硬件查询实现。核心思想是：**上一帧可见的物体先直接画，用它们构建本帧深度；其余物体用本帧深度重新测试，测试通过的在本帧补画。**

1. **分类（CPU，基于非阻塞读回的旧结果）**：每帧开始时用 `resolveQuery()` 非阻塞收取已经就绪的查询结果，把视锥内的每个参与 OC 的物体分成四类：

   | 类别 | 判定条件 | Pass 1 本体 | Pass 2 代理查询 | Pass 3 条件补画 |
   |---|---|---|---|---|
   | **N：近平面** | 相机到 AABB 最近点距离 ≤ 近平面安全阈值 | 无条件绘制 | 不发（结果不可靠） | — |
   | **U：无有效历史** | 刚进入视锥、刚创建、刚开启 OC、相机瞬移/切镜头，或尚无任何已就绪的结果 | 无条件绘制 | 发 | — |
   | **V：已知可见** | 最近一次已就绪的结果为可见 | 无条件绘制 | 发 | — |
   | **H：已知遮挡** | 最近一次已就绪的结果为遮挡 | **不画** | 发 | 以本帧查询为谓词绘制 |

   U 类与 V 类在三个 Pass 中的处理完全相同，区分二者只是为了统计（例如观察瞬移或切镜头后 U 类数量的变化），实现时可以共用同一条路径。

2. **Pass 1**：按由近到远的顺序绘制 N、U、V 三类物体，全部**不挂谓词**。它们写入的深度构成本帧的遮挡体。
3. **Pass 2**：在全部不透明本体画完之后，一次性切换到代理状态，为 U、V、H 三类物体批量发出 `kBinaryOcclusion` 代理查询，测试对象是**本帧**的深度。发出顺序是**先 H 类，再 U、V 类**，让 Pass 3 要消费的查询离消费点尽量远。
4. **Pass 3**：对 H 类物体逐个 `setPredication(本帧它自己的查询)` 后提交本体绘制。被挡住的由 GPU 跳过，从遮挡后露出来的在本帧就被画出来。

**为什么这样保证零穿帮**：视锥内的每个物体，要么在 Pass 1 被无条件画出，要么在 Pass 2 用本帧深度测试过并在 Pass 3 按本帧结果绘制。Pass 2 用的深度只包含 Pass 1 画出的物体，比完整深度“挡得更少”，查询只会更倾向于判为可见，依然保守。分类依据的旧结果再旧，也只影响效率（V 类多画、H 类多一次补画提交），不影响正确性。

**为什么没有逐物体排空**：
- Pass 1 完全不用谓词；
- Pass 3 的谓词引用的是 Pass 2 中全部发完的那批查询。由于 H 类查询在 Pass 2 中最先发出，后面还跟着全部 U、V 类代理，GPU 执行到第一个补画时，它的查询早已完成。如果 U、V 类很少，可在 Pass 2 与 Pass 3 之间安排其他不依赖谓词的工作来拉开距离；
- 代理查询全部集中在 Pass 2，整个阶段只切换一次深度/混合/着色器状态。

**为什么 Pass 3 不会重复绘制**：Pass 3 只处理 H 类，而 H 类在 Pass 1 中没有画过。这避免了“同一物体画两次”带来的像素重复着色，以及 ForwardAdd 叠加光照被加两遍的问题（ForwardAdd 使用 `kLessEqual` 深度测试与 `One + One` 混合，见 `ForwardRenderPipeline::setupForwardAddRenderState()`，`T3DForwardRenderPipeline.cpp:2049`，同一表面画两次会让叠加光照翻倍）。

**仍然存在的性能代价**：V 类物体即使本帧变成被遮挡，也要等查询结果读回 CPU 后才会转入 H 类，期间会多画几帧。这是安全的方向（多画不漏画）。可选的优化是对 V 类降低查询频率（例如每 2～4 帧查询一次，并按物体错开帧），减少 Pass 2 的代理数量。

### 3.2 入口开关与能力协商
1. **`Camera` 开关**（`source/Core/Include/Component/T3DCamera.h/.cpp`）：
   - 新增可序列化属性：`setOcclusionCullingEnabled(bool enabled)` / `isOcclusionCullingEnabled() const`（默认 `false`）。
   - `RenderSettings`（`T3DSettings.h`）可选增加全局开关字段，便于整项目统一控制。
2. **能力协商与降级**：
   - 管线检测 `caps.supportsBinaryOcclusionQuery && caps.supportsPredication`。目前 D3D11 与 GL4 两者均为 `true`；GLES3 与 Vulkan 的 `supportsPredication` 为 `false`；Metal 两者均为 `false`；
   - 不支持时不分配查询资源、跳过 Pass 2 与 Pass 3，所有视锥内物体按常规路径绘制，并只打一次 warning，保证跨后端正常出图；
   - 后续可选扩展：不支持条件渲染的后端退化为“仅用 CPU 延迟读回结果”的模式，H 类直接跳过（接受几帧的延迟漏画），供对穿帮不敏感的场景使用。
   - **编辑器线框模式关闭 OC**：`drawCameraQueue()` 的 `rasterizerOverride != RasterizerOverride::kNone` 时（编辑器 `kWireframe` 与 `kShadedWireframe` 叠加层），本次绘制不做分类，所有物体按常规路径绘制，也不发查询。原因：线框几乎不写深度，遮挡关系不成立；`kShadedWireframe` 的第二次 `drawCameraQueue()` 若照常绘制会把 Pass 3 跳过的 H 类物体也画出来，与着色结果不一致。
3. **调试校验开关（`Culling Check` 回归工具）**：
   - 在 `RenderPipeline` 提供 `enableOcclusionCullingValidation(bool)`（默认 `false`）；
   - 开启时，在 Pass 3 之后对每个 H 类物体用其**真实网格**（深度 `kLess`、不写深度、不写颜色）发一次 `kOcclusion` 样本数查询并延迟读回。被 Pass 3 画出的物体对比的是自己写入的深度，严格小于测试处处不通过，样本数为 0；只有被跳过且本应可见的物体才会有样本通过，因此只需判断“样本数大于容限”，不需要再读回二值查询结果。N / U / V 类在 Pass 1 无条件绘制，不需要校验。
   - 判定使用样本容限（与现有 `OcclusionCullingBehaviour` 的 `kCheckSampleTolerance = 16` 一致），容限内的命中只计入精度统计、不算坏帧；校验着色器的位置变换必须与正式绘制完全一致（同样的矩阵与乘法顺序），否则物体会因浮点差异与自己的深度相互穿插而误报。
   - 供自动化校验与 CI 使用，日常运行不开启。

### 3.3 逐物体常量缓冲整理、G-13 环形 CB 与 `DynamicBatch` 协同

#### 3.3.1 前置：逐物体常量缓冲整理（任务 `E-09`）
- **现状**：两份 `Tiny3DShaderVariables.cginc:11-24` 已经拆成两块：
  - `cbuffer Tiny3DPerDraw`：只有 `tiny3d_ObjectToWorld`、`tiny3d_WorldToObject`，共 128 字节，本身就是逐物体常量缓冲；
  - `cbuffer Tiny3DPerFrame`：`tiny3d_MatrixV/P/VP`、`tiny3d_MatrixLightSpaceVP` 以及 `tiny3d_BoneMatrices[kMaxBoneMatrices]`（`kMaxBoneMatrices = 200`）。
  
  着色器交叉编译时会裁掉未使用的成员（例如 `source/Samples/Common/SampleShaders_hlsl.h` 中阴影着色器的 `Tiny3DPerFrame` 只剩 `tiny3d_MatrixLightSpaceVP`），所以只有蒙皮着色器的 `Tiny3DPerFrame` 才会带上约 13 KB 的骨骼矩阵。
- **真正的问题（改造前，行号为改造前）**：`ShaderVariantInstance::updateConstantBuffers()`（`T3DShaderVariantInstance.cpp:290-305`）没有脏标记，每次调用都把顶点着色器的全部常量缓冲重新 `writeData` 一遍。`ForwardRenderPipeline::setupWorldMatrix()`（`T3DForwardRenderPipeline.cpp:1508-1531`）每画一个物体都会调用它，于是 `Tiny3DPerFrame`、灯光参数等块也逐物体重传；蒙皮着色器还要每物体重传 13 KB 骨骼矩阵。
- **改造内容**：
  1. **保留 `Tiny3DPerDraw` 原名**作为逐物体常量缓冲，不改名为 `Tiny3DPerObject`。改名需要同步修改 `SampleShaders_hlsl.h`、`SampleShaders_gl4.h` 以及所有已编译的 `.tshader` 资源（含 RmlUi 的 Android assets），收益只是命名；
  2. 把 `tiny3d_BoneMatrices` 从 `Tiny3DPerFrame` 移到独立的 `cbuffer Tiny3DSkinning`，只对蒙皮物体更新。`Tiny3DPerFrame` 的内容实际是每相机、每 Pass（阴影与前向的 V/P 不同）更新一次，名字可保持不变；
  3. `ShaderVariantInstance` 为每块常量缓冲记录脏标记，`setXxx()` 写入时置脏，`updateConstantBuffers()` 只上传脏块；`setupWorldMatrix()` 只更新并重新绑定 `Tiny3DPerDraw`；
  4. 两份 `Tiny3DShaderVariables.cginc` 同步修改，重新编译受影响的着色器资源。`tiny3d_MatrixMVP` 等派生矩阵仍在着色器内由 `Tiny3DPerDraw` 与 `Tiny3DPerFrame` 拼出，业务着色器源码无需改动。

#### 3.3.2 环形动态常量缓冲（G-13）
- 该能力由 `OcclusionCuller`（或独立的逐物体 CB 环形缓冲辅助类，放在 `T3DOcclusionCuller.h/.cpp` 中）统一托管，既服务于启用 OC 后的大量逐物体提交及 Pass 2 代理绘制，也可直接用于未开启 OC 的常规逐物体绘制和未来延迟管线：
- 当 `caps.supportsConstantBufferOffset` 成立时，把每个逐物体提交的 `Tiny3DPerDraw` 数据按 `max(256, caps.constantBufferOffsetAlignment)` 对齐连续写入环形动态 CB，绘制时只通过 `ConstantBufferRange{offset, stride}` 绑定 `Tiny3DPerDraw` 槽位，不再重新上传材质常量；
- 环形帧数取决于 `caps.supportsConstantBufferNoOverwrite`（D3D11 对应 `MapNoOverwriteOnDynamicConstantBuffer`，GL4、GLES3、Vulkan、Metal 为 `true`）：
  - 支持时使用 `kObjectCBRingFrames = 4` 帧轮换，按帧槽 `NO_OVERWRITE` 写入；
  - 不支持时退回 1 帧，每帧整体丢弃旧内容后重写（与现有 `OcclusionCullingBehaviour` 一致）；
- 帧内槽位不足时按几何倍数新建更大的缓冲。本帧已提交的绘制仍引用旧缓冲（由引用计数保活），新缓冲从下一次绑定开始使用；
- `caps.supportsConstantBufferOffset` 为 `false`（例如 D3D11 没有 `ID3D11DeviceContext1`）时回退为现有的逐物体更新路径。

#### 3.3.3 与 `DynamicBatch` 的协同
- 被 `DynamicBatch` 合并进同一个动态 VB 的物体无法按单个 `Renderable` 做条件渲染，因此：
  1. **逐物体 OC 模式（基础）**：当相机开启 OC 且物体参与遮挡剔除（`Renderable` 新增 `setOcclusionCullable(bool)`，默认 `true`）时，该物体不参与合批，走逐物体提交路径，配合上面的环形 CB 控制每物体成本。现有 `canDynamicBatch(const Renderable *)` 没有相机参数，这一判断放在 `setupBatch()` 的相机循环里（`camPair.first->isOcclusionCullingEnabled()`），或给 `canDynamicBatch()` 增加 `Camera *` 参数；
  2. **合批组包围盒 OC（进阶扩展）**：对仍走 `DynamicBatch` 的静态零碎小物体批次，可为每个 `DynamicBatchDrawItem` 计算合并世界 AABB，以批次为单位挂接一个遮挡查询，分类与三个 Pass 的规则与单个物体相同。
- **深度桶与合批批次互斥**：`submitRenderGroup()` 按 `(camera, queue, material)` 查找 `mPreparedGroups`，并把合好的批次整体提交。§3.4 第 5 步改为“深度桶 × 材质”两层循环后，同一材质会在多个桶中出现，若每次都调用 `submitRenderGroup()`，合批批次会被重复绘制。规则：合批批次只在该材质**第一次出现的桶**中提交一次，之后的桶只提交 `unbatched` 中属于本桶的物体。

### 3.4 独立的 `OcclusionCuller` 与管线集成流程

与着色模型无关的三阶段遮挡剔除与 G-13 环形 CB 基础设施抽离为独立的 **`OcclusionCuller`**（`source/Core/Include/Render/T3DOcclusionCuller.h`、`.cpp`），由具体管线按自己的 Pass 结构调用。

#### 3.4.1 `OcclusionCuller` 模块职责与数据结构

1. **核心状态与生命周期**：
   - **帧号**：维护 `uint64_t mFrameIndex`，每帧在管线 `cull()` 开头调用 `beginFrame()` 递增（从 1 开始，0 保留表示“从未”），同一帧内所有相机共用同一个帧号；
   - **以 `(Camera*, Renderable*)` 为键的状态表**：
     ```cpp
     enum class OcclusionVisibility : uint8_t
     {
         kUnknown = 0,   ///< 没有已就绪的查询结果
         kVisible,       ///< 最近一次已就绪的结果为可见
         kOccluded,      ///< 最近一次已就绪的结果为遮挡
     };

     enum class OcclusionClass : uint8_t
     {
         kNear = 0,      ///< N：近平面安全阈值内，无条件直画，不发查询
         kUnknown,       ///< U：无有效历史（新入视锥、过期、瞬移等），直画并重测
         kVisible,       ///< V：已知可见，直画并重测
         kOccluded,      ///< H：已知遮挡，Pass 1 跳过，Pass 2 复测，Pass 3 条件补画
     };

     struct OcclusionObjectState
     {
         RHIQueryPtr queries[kQueryRing];        ///< kBinaryOcclusion，按帧槽轮换
         uint64_t    issuedFrame[kQueryRing];    ///< 各槽位发出查询时的帧号，0 表示未发出
         uint64_t    lastFrustumVisibleFrame;    ///< 最近一次通过视锥剔除的帧号，在 cull 阶段写入
         uint64_t    prevFrustumVisibleFrame;    ///< 写入 lastFrustumVisibleFrame 之前的旧值，供分类判断“是否刚进入视锥”
         uint64_t    visibilityFrame;            ///< visibility 对应的查询发出帧号
         OcclusionVisibility visibility;         ///< CPU 侧分类依据
     };
     ```
   - **`kQueryRing` 取值**：必须大于“查询发出到结果发布”的最大帧延迟。结果在 `endRender` 入队的命令里发布，开启 RHI 线程时延迟更大；若延迟超过 `kQueryRing`，每个槽位都会在结果就绪前被覆盖，物体永远停在 U 类，画面正确但 OC 不生效。默认 4，开启 RHI 线程时取“RHI 线程最大排队帧数 + 3”；
   - **清理（按帧龄淘汰）**：`removeRenderable()` 当前没有任何调用方（`cull()` 每帧开头 `mRenderQueue.clear()` 后重建队列），`Camera` 销毁也不会通知管线，因此不依赖销毁回调。每帧 `cull()` 结束后调用 `pruneStaleStates()`，扫描并删除 `lastFrustumVisibleFrame + kQueryRing * 2 < mFrameIndex` 的表项（其查询早已不再被 GPU 引用），`destroy()` 时清空整表与 GPU 资源。指针被新对象复用时最多继承一份旧的可见性，H 类仍会以本帧查询复测，不影响正确性；
   - **相机瞬移历史**：每台相机记录 `lastCameraWorldPos` 与上一帧视图方向；位置变化超过阈值或视图方向夹角超过阈值时，把该相机所有物体的历史视为无效。
2. **核心职责与对外接口**：
   - **`markFrustumVisible(Camera*, Renderable*)`**：在管线视锥剔除入队时调用。先保存 `prevFrustumVisibleFrame = lastFrustumVisibleFrame`，再写入 `lastFrustumVisibleFrame = mFrameIndex`。在 cull 阶段而不是 Pass 2 中更新，保证近平面跳过查询的物体也有正确的视锥历史；分类发生在写入之后，因此分类阶段必须读 `prevFrustumVisibleFrame`，否则读到的恒为 `mFrameIndex`，所有物体都会被判为刚进入视锥；
   - **`resolvePendingQueries(RHIContext*, Camera*)`**：渲染该相机前非阻塞收取结果。对每个状态中 `issuedFrame > visibilityFrame` 的槽位，从新到旧调用 `ctx->resolveQuery()`，取第一个返回 `QueryStatus::kReady` 的结果更新 `visibility` 与 `visibilityFrame`，不等待未就绪查询；槽位按 `mFrameIndex % kQueryRing` 轮换，发出新查询前若该槽位仍未读回则直接丢弃旧结果；
   - **`classifyAndBucket(...)`**：
     - 给定参与 OC 的物体列表，按前置文档 [`FrustumCulling-And-Bound-Sync-Design-todo.md`](FrustumCulling-And-Bound-Sync-Design-todo.md) §2.2 第 5 条同一规则解析有效世界 AABB（优先 `renderable->getRenderBound()`，为 `nullptr` 时取 `go->getComponents<Bound>()` 中第一个 `isEnabled()` 的 `Bound`，与现有 `computeRenderableWorldCenter()` 一致）；无可用且启用的 `Bound` 时归入无条件直画（不在 Pass 2 发代理）；
     - 其余物体计算相机到 AABB 最近点的距离平方，结合 §3.1.2 近平面安全阈值公式与历史状态（`prevFrustumVisibleFrame != mFrameIndex - 1`、`visibility == kUnknown`、`visibilityFrame < mFrameIndex - kMaxHistoryAge` 建议 8 帧、相机瞬移）分为 N / U / V / H 四类；
     - 按距离平方将物体分入由近到远的深度桶（建议 8～16 个），在桶内按材质分组产出 Pass 1 提交列表，并同时汇总本帧 H 类列表与 U/V 重测列表；
   - **`issueProxyQueries(RHIContext*, Camera*, ...)`（Pass 2）**：
     - 全程只切换一次管线状态：`ctx->setPredication(nullptr)`；代理深度状态（`DepthTestEnable = true`、`DepthWriteEnable = false`、`DepthFunc = kLessEqual`）；代理混合状态（**遍历全部 `kMaxRenderTarget` 槽位将 `ColorMask` 设为 `kWriteMaskNone`**，以兼容前向单 RT 与延迟渲染 MRT）；绑定共享的 36 顶点单位立方体 VB、只做位置变换的代理着色器及关闭背面剔除的光栅化状态（保证 AABB 前表面被近平面部分裁掉时背面仍能参与测试）；
     - **不切换 `RenderTarget` 与 RenderPass**，在当前 Pass 内直接借用已有深度缓冲写入代理查询，避免 Vulkan 与移动端上的深度 Load/Store 额外开销；
     - **代理常量格式**：代理着色器直接复用 `Tiny3DPerDraw` 与 `Tiny3DPerFrame`。每个代理把“平移到 AABB 中心 × 按半长缩放”的矩阵作为 `tiny3d_ObjectToWorld` 写入环形 CB 槽位（不支持常量缓冲偏移的后端回退为逐个更新 `Tiny3DPerDraw`）；
     - **发出顺序**：先遍历 H 类，再遍历 U、V 类；逐物体执行 `beginQuery(queries[curSlot])` → `render(36, 0)` → `endQuery(queries[curSlot])`，记录 `issuedFrame[curSlot] = mFrameIndex`；
     - 结束前把深度/混合/光栅化状态恢复为调用前状态（或交由调用管线按下一 Pass 重绑）；
   - **`getCurrentSlotQuery(Camera*, Renderable*)`**：供 Pass 3（以及带 Z-Prepass 的延迟管线 G-Buffer Pass）获取本帧 `queries[curSlot]` 作为 `ctx->setPredication(...)` 的谓词；
   - **G-13 环形 CB 管理**：提供 `bindPerDrawConstants(RHIContext*, const Matrix4 &worldMat, ...)` 供 Pass 2 代理与各管线逐物体提交共用；
   - **`renderValidationChecks(RHIContext*, Camera*, ...)`**：调试校验开启时，对 H 类物体以 `kLess` 深度测试、全部 `kMaxRenderTarget` 槽位 `ColorMask = kWriteMaskNone` 发出真实网格的 `kOcclusion` 样本数查询并延迟读回统计坏帧（详见 §3.2 第 3 条）。
3. **未来延迟渲染管线复用方式**：
   - **标准 G-Buffer 流程**：在 G-Buffer Pass 内部（延迟光照之前），用 `OcclusionCuller` 先画 N/U/V 到 G-Buffer，原地调用 `issueProxyQueries()`，再恢复 G-Buffer 状态用 `setPredication` 画 H 类。延迟管线没有 ForwardAdd，Pass 3 不需要像前向那样逐灯光批次反复切换状态，且节省 MRT 像素写入带宽；
   - **带 Z-Prepass 的延迟管线**：将三阶段放在 Z-Prepass 中完成（N/U/V 写深度 → `issueProxyQueries()` → H 类条件补写深度）；紧接着的 G-Buffer Pass 直接对 H 类复用 `getCurrentSlotQuery()` 挂谓词跳过，不再重复发查询。

#### 3.4.2 `ForwardRenderPipeline` 集成流程

`ForwardRenderPipeline` 持有 `OcclusionCuller` 成员，只在前向渲染的业务边界处编排：

1. **帧边界（`cull()`）**：
   - `cull()` 开头调用 `mOcclusionCuller.beginFrame()`；
   - `addRenderable()` 时（仅对开启 OC 的相机，或在内部统一登记）调用 `mOcclusionCuller.markFrustumVisible(camera, renderable)`；
   - `setupBatch()` 的相机循环中，当相机开启 OC 且物体满足本管线参与条件时，跳过动态合批；
   - `cull()` 末尾调用 `mOcclusionCuller.pruneStaleStates()` 淘汰过期状态。
2. **参与范围过滤（前向管线规则）**：
   - 仅当 `camera->isOcclusionCullingEnabled()`、硬件能力就绪、且本次绘制 `rasterizerOverride == RasterizerOverride::kNone`（编辑器 `kWireframe` 与 `kShadedWireframe` 叠加层关闭 OC）时启用；
   - 只把队列值位于 `[kBuiltinQueueGeometry, kBuiltinQueueTransparent)`（即 2000～2999，覆盖 `Geometry` 与 `AlphaTest` 及其间的自定义队列）、ForwardBase Pass 开启深度写入且 `Renderable::isOcclusionCullable()` 为 `true` 的物体交给 `OcclusionCuller`；`Background` 队列及关闭深度写入的物体按常规路径无条件绘制。
3. **主渲染阶段（`drawCameraQueue()`，现行号 `T3DForwardRenderPipeline.cpp:814` 起）**：
   - 渲染开始前调用 `mOcclusionCuller.resolvePendingQueries(ctx, camera)`；
   - **Pass 1**：对参与 OC 的每个队列调用 `mOcclusionCuller.classifyAndBucket(...)`，按“深度桶由近到远 × 桶内按材质聚合”提交 N / U / V 三类物体（含 ForwardBase 与 `mLightBatches.size() > 1` 时的 ForwardAdd），全部不挂谓词。**合批互斥**：同一材质的动态合批批次只在该材质第一次出现的桶中提交一次，之后的桶只提交 `unbatched` 中属于本桶的物体；
   - **Pass 2 & Pass 3 触发时机**：在当前相机**所有不透明队列**的 Pass 1 完成之后、天空盒之前，由 `flushOcclusionPasses()` 执行（并用标志保证每台相机只执行一次），同时覆盖两条天空盒路径——遇到第一个透明队列时（`T3DForwardRenderPipeline.cpp:880-885`）以及没有任何透明队列时在循环结束后（第 1360-1365 行）：
     - **Pass 2**：调用 `mOcclusionCuller.issueProxyQueries(ctx, camera, ...)` 批量发射 U / V / H 代理查询（先 H 后 U/V）；
     - **Pass 3**：对本相机累计的 H 类物体按材质分组提交。每个材质组内先 `setupLights()` 恢复第 0 批灯光并绑定 ForwardBase，逐个物体调用 `ctx->setPredication(mOcclusionCuller.getCurrentSlotQuery(camera, r))` 后提交 ForwardBase；再对每个 ForwardAdd 灯光批次 `applyLightBatch()` 并绑定 ForwardAdd，逐个物体用**同一个谓词**提交（避免逐物体交替 Base/Add 时 `applyLightBatch()` 改掉的灯光参数污染下一个物体的 ForwardBase）；全部完成后 `ctx->setPredication(nullptr)`；
     - 若开启了调试校验，随后调用 `mOcclusionCuller.renderValidationChecks(ctx, camera, ...)`。
4. **不受 OC 影响的部分**：
   - **阴影 Pass**：`renderShadowMap()` 遍历的是同一个 `mRenderQueue[camera]`，但被相机视角挡住的物体仍可能向可见区域投射阴影，因此 OC 状态只作用于主 Forward Pass，阴影 Pass 保持原逻辑；
   - **透明队列**：透明物体不写深度，不能作为遮挡体，也不参与本方案的查询与谓词（无论透明阶段走 `kSortedAlpha` 还是 [`Pipeline-OIT-Design-todo.md`](Pipeline-OIT-Design-todo.md) 的 PPLL OIT）。

---

## 4. `26-OcclusionCullingApp` Sample 迁移

完成上述核心能力建设后，将 `26-OcclusionCullingApp` 重构为标准引擎示范工程（保留全部原有验证场景与检查点）：
- **场景搭建**：`buildCity()` 的楼群、路灯、车辆、电线、指示牌拆分为复用的 `Mesh` / `SubMesh`（或程序化生成后注册到 `MeshManager`），每个物件创建标准 `GameObject` + `Transform3D` + `Geometry` + `AabbBound`（通过 `GameObject::seedBoundFromMesh` 自动生成或显式写入包围盒）。
- **材质**：使用标准 `.shader` / 材质（将 `gObjectColor` 放入材质参数或顶点流），与 §3.3 的 `Tiny3DPerDraw` 逐物体常量及 `OcclusionCuller` 环形 CB 对接。
- **相机与脚本**：相机节点挂 `Camera` + `FrustumBound` + `OcclusionCullingBehaviour`，开启 `camera->setOcclusionCullingEnabled(true)`。`OcclusionCullingBehaviour` 只在 `onUpdate()` 中更新巡航路径（遵守前置文档的 `onPreRender` 时序约定），并输出统计日志，**移除 `onPostRender()` 中手写城市绘制循环**。

---

## 5. 验收标准与任务清单

### 5.1 验收标准（D3D11 & GL4 双后端）
1. **变换、包围体与视锥同步（前置文档 `E-08`、`E-01`）**：
   - 满足 [`FrustumCulling-And-Bound-Sync-Design-todo.md`](FrustumCulling-And-Bound-Sync-Design-todo.md) §3.1 全部验收标准（零滞后同步、树节点摘除、`Bound` 开关统一与多 `Bound` 回退、`26-OcclusionCullingApp` 1,521 个静态物件不再每帧空转重算 `AabbBound`）。
2. **遮挡剔除（G-07）**：
   - `26-OcclusionCullingApp` 完全走 `ForwardRenderPipeline`，`onPostRender()` 不再手画城市；
   - 开启 `enableOcclusionCullingValidation(true)` 跑完 1,080 m 全部 6 个街角，`since start` 坏帧为 **0**（由 §3.1.5 的 Pass 3 保证）；
   - GPU 分组 `Opaque`、`OC Proxy Queries`、`OC Pass3 H-Class`（迁移前为 `City Objects`）不再存在逐物体串行气泡，`PipelineStatistics` 随视野正常波动；`GPUProfiler` 顶层之和与整帧 GPU 误差 `< 0.05 ms`；
   - 开启 OC 后阴影与关闭 OC 时一致；多光源场景下 ForwardAdd 叠加亮度与关闭 OC 时一致（无重复叠加）；
   - 开启动态合批与 OC 时，合批批次每帧只提交一次（`FrameStats::dynamicBatchCount` 与绘制次数不随深度桶数量增加）；
   - 编辑器 `kWireframe` / `kShadedWireframe` 模式下所有物体正常显示，不发遮挡查询。
3. **G-08 / G-09 / G-13**：调试分组与资源名完整；4× MSAA 下电线与指示牌清晰平滑；`Tiny3DPerDraw` 环形 CB 绑定位置/颜色全部正确无串色，所有现有 Sample（含蒙皮动画）渲染结果不变；`setupWorldMatrix()` 每物体只上传 `Tiny3DPerDraw`，非蒙皮物体不再逐物体重传 `Tiny3DPerFrame` 与灯光常量。

### 5.2 实施任务清单

建议实施顺序：先完成前置文档 [`FrustumCulling-And-Bound-Sync-Design-todo.md`](FrustumCulling-And-Bound-Sync-Design-todo.md)（`E-08` → `E-01`），再推进本文档 `E-09` → `E-02` → `E-03` → `E-04`。

| 编号 | 状态 | 模块 | 任务内容 | 涉及主要文件 |
|---|---|---|---|---|
| **E-08 / E-01** | ✅ `c895baf9` `46bfad15` `40d2f67b` `ab34f3d1` `a56be071` | 视锥与包围体同步（前置） | 版本号惰性更新、`Bound` 开关统一、`FrustumBound::syncFromCamera()` 与 `isEnabled()` 校验（详见前置文档） | 见 [`FrustumCulling-And-Bound-Sync-Design-todo.md`](FrustumCulling-And-Bound-Sync-Design-todo.md) §3.2 |
| **E-09** | ✅ `8d1caf57` | 逐物体常量缓冲整理 | 保留 `Tiny3DPerDraw` 原名；`tiny3d_BoneMatrices` 从 `Tiny3DPerFrame` 移到 `Tiny3DSkinning`；`ShaderVariantInstance` 常量缓冲脏标记，`updateConstantBuffers()` 只传脏块；`setupWorldMatrix()` 只更新 `Tiny3DPerDraw`；两份 `.cginc` 同步并重编受影响的着色器资源，全部 Sample 回归 | `Tiny3DShaderVariables.cginc`（两份）、`T3DShaderVariantInstance.h/.cpp`、`T3DForwardRenderPipeline.cpp`、`SampleShaders_hlsl.h` / `SampleShaders_gl4.h` |
| **E-02** | ✅ `a337ccb1` + 后续补齐 `kMaxHistoryAge` | `OcclusionCuller` 与状态管理 | `Camera::setOcclusionCullingEnabled` + `RenderPipeline` 校验开关 + 独立 `OcclusionCuller` 类（`mFrameIndex`、跨帧 OC 状态表、非阻塞 `resolveQuery` 收取、cull 阶段先存 `prevFrustumVisibleFrame` 再写 `lastFrustumVisibleFrame`、历史时效 `kMaxHistoryAge = 8` 与相机瞬移判定、`kQueryRing` 与 RHI 线程延迟关联、按帧龄淘汰清理） | `T3DCamera.h/.cpp`、`T3DRenderPipeline.h`、`T3DOcclusionCuller.h/.cpp`、`T3DForwardRenderPipeline.h/.cpp` |
| **E-03** | ✅ `bb4889ab` | 三阶段 OC、G-13 与管线集成 | `OcclusionCuller` 分类与深度桶排序 + Pass 2 代理资源与先 H 后 U/V 批量查询（全部 `kMaxRenderTarget` 禁写、`Tiny3DPerDraw` 环形 CB 区分 `supportsConstantBufferNoOverwrite`）+ 校验 Pass（样本容限）；`ForwardRenderPipeline` 接入（参与范围判定、合批互斥、Pass 1/2/3 与 ForwardAdd、两条天空盒路径前插入、线框模式关闭 OC、阴影 Pass 不受影响、参与 OC 物体跳过动态合批） | `T3DOcclusionCuller.h/.cpp`、`T3DForwardRenderPipeline.h/.cpp` |
| **E-04** | ✅ `1f21f924` | `26-OcclusionCullingApp` 迁移 | 1,521 个城市物件迁回 `GameObject` + `Geometry` + `AabbBound`，相机挂 `FrustumBound` 并开启 OC | `source/Samples/26-OcclusionCullingApp/*` |

---

## 6. 实施结果与设计偏差（2026-12-14 核对）

### 6.1 `OcclusionCuller` 实际接口与 §3.4.1 设计的对应关系

实现保留了设计的语义，但接口按"整帧预先准备、管线自己分桶"重新划分，命名与设计稿不同：

| §3.4.1 设计接口 | 实际实现 | 说明 |
|---|---|---|
| `beginFrame()` / `markFrustumVisible()` / `pruneStaleStates()` | 同名 | `T3DOcclusionCuller.h:121-127` |
| `resolvePendingQueries(ctx, camera)` | 并入 `beginCamera(ctx, camera, validationEnabled)` | 一并完成瞬移检测、非阻塞 `resolveQuery()` 收取（`T3DOcclusionCuller.cpp:764、810`）、校验结果收取与代理资源准备 |
| `classifyAndBucket(...)` | `classifyRenderable()` + `computeDepthBucket()` | 分类在 `OcclusionCuller`，深度桶排序与按材质分组由 `ForwardRenderPipeline::drawCameraQueue()` 完成（默认 12 个桶，`kDefaultBucketCount`） |
| `getCurrentSlotQuery(camera, r)` | `OcclusionBucketItem::query` | Pass 2 发出查询后把指针写回分桶项，Pass 3 直接读取 |
| `bindPerDrawConstants(ctx, worldMat, ...)` | `prepareRingConstantBuffer()` + `getPerDrawRange()` / `getProxyPerDrawRange()` / `getIdentityPerDrawRange()` | `ForwardRenderPipeline::render()` 开头先收集本帧全部可能绘制的物体与代理候选，一次性写满环形 CB（一次 `writeData`），之后各 Pass 只按偏移绑定 |
| `renderValidationChecks(...)` | `beginValidationChecks()` / `beginObjectValidationQuery()` / `endObjectValidationQuery()` / `endValidationChecks()` | 由管线按材质分组驱动；不支持 `kOcclusion` 时回退为 `kBinaryOcclusion` |
| 分类枚举 `kNear` / `kUnknown` / `kVisible` / `kOccluded` | `kNearPlane` / `kUnknownDraw` / `kPrevVisibleDraw` / `kPrevOccluded`，另加 `kDirectDraw` | `kDirectDraw` 表示不参与 OC（关开关或无有效包围盒），Pass 1 无条件直画 |
| `OcclusionObjectState` 定长数组 `queries[kQueryRing]` | `ObjectState` 用 `TArray`，另有 `checkQueries` / `checkIssuedFrame` 存放校验查询 | 环大小 `mQueryRingSize` 固定为 `kDefaultQueryRing = 4`。RHI 线程是双缓冲，最多滞后 1 帧，等于设计要求的"最大排队帧数 + 3" |

### 6.2 其他与设计不同的地方

1. **G-13 环形 CB 扩容时机**：设计是"帧内槽位不足时新建更大的缓冲，旧缓冲由引用计数保活"。实现中由于整帧预先统计槽位数，扩容只发生在本帧任何绘制之前（`prepareRingConstantBuffer()`，`T3DOcclusionCuller.cpp:397-429`），不存在帧内切换缓冲的情况。环形帧数常量名为 `kRingBufferFrames = 4`（设计稿为 `kObjectCBRingFrames`）。
2. **深度桶与动态合批互斥**：参与 OC 的物体在 `setupBatch()` 中整体跳过动态合批（`T3DForwardRenderPipeline.cpp:2597`），深度桶内只有逐物体提交项，从结构上避免了合批批次在多个桶中重复提交。
3. **Sample 迁移（§4）**：
   - 城市着色器没有改用 `.shader` 资源，而是在 `OcclusionCullingShaders.cpp::createCityShader()` 中用代码构建 `ForwardBase` Pass，HLSL / GL4 / GLES3 三套源码直接对接 `Tiny3DPerDraw` / `Tiny3DPerFrame` / `tiny3d_CameraParams`；
   - `gObjectColor` 没有放进材质参数，而是在生成网格时直接乘进顶点色（`spawnCityObject`），PS 不再有逐物件常量缓冲；
   - `AabbBound` 用 `setParams()` 显式写入，没有用 `GameObject::seedBoundFromMesh`；
   - 所有物件共用一个 `CityMaterial`，并通过新增的 `Geometry::setUseSharedMaterial(true)` 避免实例材质克隆；地面 `setOcclusionCullable(false)`。

### 6.3 历史时效补充与未实现可选扩展

1. **历史时效判定（`E-02`，已补齐）**：已在 `T3DOcclusionCuller.h:110` 新增 `static constexpr uint64_t kMaxHistoryAge = 8;`，并在 `OcclusionCuller::classifyRenderable()`（`T3DOcclusionCuller.cpp:1039-1045`）补充 `state.visibilityFrame == 0 || state.visibilityFrame + kMaxHistoryAge < mFrameIndex` 判定，过期时直接归入 `OcclusionClass::kUnknownDraw` 重测。
2. **可选扩展（均未做）**：`RenderSettings` 全局 OC 开关（§3.2 第 1 条）；不支持条件渲染的后端退化为仅用 CPU 延迟读回（§3.2 第 2 条）；合批组包围盒 OC（§3.3.3 第 2 条）；V 类降低查询频率（§3.1.5 末尾）。

### 6.4 验收实测结果（2026-12-14 实测）

1. **1,080 m 全程零穿帮校验（D3D11 Release，`--check-culling`，约 170 s）**：
   - 跑完 6 个街角全程（84 个 2 秒统计周期，`eye` 从 `(-150, -155)` 行驶完整圈回到 `(25, -155)`），共校验 **`27,448` 帧**；
   - `since start 0 / 27448 frames bad`，`0` 帧漏画可见物体、`0` 次 `<= 16 samples` 轻微命中（`worst 0 samples`）；
   - `OC visible` 随街景视野在 `25.8 ~ 132.9` 间波动，`OC tested` 在 `45.0 ~ 926.2` 间波动，`DrawCalls` 在 `50 ~ 1,734` 间波动；
   - `GPUProfiler` 顶层分段与整帧误差最大 **`0.001 ms`**（`< 0.05 ms`），`dropped == 0`；全程日志 `0` 条 ERROR / WARNING。
   - 补充短时校验（15 秒）：D3D11 Debug `--check-culling` `0 / 92 frames bad`；GL4 Debug `--check-culling` `0 / 94 frames bad`（均 `0` minor hits、`0` error/warning）。
2. **D3D11 & GL4 双后端默认运行（关闭校验、开启 OC，15 秒基准）**：
   - **D3D11 Debug**：`CPU frame 80.16 ~ 121.59 ms`（均值 `93.72 ms`），`GPU frame 9.952 ~ 12.895 ms`（`Opaque 9.908 ~ 12.846 ms`、`OC Proxy Queries 0.239 ~ 0.329 ms`、`OC Pass3 H-Class 0.588 ~ 2.830 ms`），顶层分段误差 `0.000 ms`、`dropped 0`，退出 `Total leak objects 0`，0 error/warning；
   - **D3D11 Release**：`CPU frame 6.73 ~ 13.51 ms`（均值 `9.46 ms`），`GPU frame 1.297 ~ 2.479 ms`（`Opaque 1.265 ~ 2.448 ms`、`OC Proxy Queries 0.181 ~ 0.331 ms`、`OC Pass3 H-Class 0.446 ~ 0.832 ms`），顶层误差 `<= 0.001 ms`、`dropped 0`，0 error/warning；
   - **GL4 Debug**：`CPU frame 70.41 ~ 115.67 ms`（均值 `86.91 ms`），`GPU frame 2.380 ~ 8.788 ms`（`Opaque 2.042 ~ 8.156 ms`、`OC Proxy Queries 0.852 ~ 8.111 ms`、`OC Pass3 H-Class 0.000 ~ 0.798 ms`），顶层误差 `<= 0.093 ms`、`dropped 0`，退出 `Total leak objects 0`，0 error/warning；
   - **GL4 Release**：`CPU frame 7.11 ~ 14.40 ms`（均值 `9.81 ms`），`GPU frame 0.728 ~ 2.270 ms`（`Opaque 0.605 ~ 2.153 ms`、`OC Proxy Queries 0.355 ~ 2.105 ms`、`OC Pass3 H-Class 0.000 ~ 0.955 ms`），顶层误差 `<= 0.025 ms`（`< 0.05 ms`）、`dropped 0`，0 error/warning。
   - **现象记录**：GL4 Debug 下 `GPUProfiler` 顶层误差（最大 `0.093 ms`、`--check-culling` 下 `0.108 ms`）略高于 `< 0.05 ms` 目标，但 GL4 Release 下已收敛至 `<= 0.025 ms`；此外 GL4 的 `OC Proxy Queries` 耗时（Release `0.355 ~ 2.105 ms`、Debug `0.852 ~ 8.111 ms`）显著高于 D3D11（Release `0.181 ~ 0.331 ms`），与 Stage 2 提到的 GL4 逐次 draw 重复 UBO 全量重绑有关。
   - 相比迁移前（D3D11 Debug CPU `167 ~ 217 ms`、GPU `45 ~ 60 ms`、`City Objects 25.68 ~ 31.88 ms`），已彻底消除同帧代理+谓词串行气泡；其余指标对比见 [`OcclusionCullingApp-Performance-Optimization-Plan-todo.md`](OcclusionCullingApp-Performance-Optimization-Plan-todo.md) §2.4。
3. **Sample 回归（D3D11 Debug）**：
   - 重新编译并运行 `13-SkeletalAnimationApp`（FPS ~950，验证 `E-09` `Tiny3DSkinning` 拆出）、`12-ShadowApp`（~664 FPS）、`22-DynamicBatchApp`（~299 FPS）、`11-LightApp`（~819 FPS）、`09-PointLightApp`（~1522 FPS）：全部正常启动并渲染退出，均 `Total leak objects 0`（仅 `13-SkeletalAnimationApp` 存在其测试用例主动触发的 6 条 `NonExistentClip` / `T3D_GPU_SKIN` / 重复播放器既定日志）；`03-IntersectionApp`（Debug/Release）全部通过 `totalFailures=0`。
4. **未实测项（需人工或专项脚本补充）**：
   - 自动化运行未对渲染画面做像素级截帧比对：开启/关闭 OC 时的阴影与 ForwardAdd 多光源叠加亮度一致性、以及 `TinyEditor` `kWireframe` / `kShadedWireframe` 线框模式不发查询的目视/RenderDoc 核验尚未执行，留待人工抽检。
