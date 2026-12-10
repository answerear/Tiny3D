# 引擎渲染管线能力沉淀方案：顺序无关透明（PPLL OIT）

> **登记日期**：2026-12-04
>
> **修订记录**：
> - 2026-12-07：结合代码 review 修订。修正 OIT 特殊混合子队列前后顺序错误等问题，并补充 OIT 原理章节。
> - 2026-12-09：将顺序无关透明（OIT）与遮挡剔除（OC）拆分为两份独立文档，OC 部分移至 [`Pipeline-OcclusionCulling-Design-todo.md`](Pipeline-OcclusionCulling-Design-todo.md)。
>
> **状态**：📋 待实施（架构设计完成，可与遮挡剔除独立并行推进）
>
> **定位**：此前 `OITApp`（G-10/G-11/G-12）是作为 RHI 原语验证 Sample 实现的，核心渲染逻辑写在 `OITBehaviour::onPostRender()` 中，直接手写裸 `RHIContext` 调用并绕开了引擎场景树与 `ForwardRenderPipeline`。本文档旨在将这些本属于引擎的能力正式沉淀回核心渲染管线：
> 1. **逐像素链表顺序无关透明（PPLL OIT）**：纳入 `ForwardRenderPipeline`、`Camera` 与 `ShaderLab`；
> 2. **MSAA 兼容与能力回退**：提供与现有 MSAA 中间 RT 机制兼容的降采样/单采样策略，以及不支持 PS UAV 后端的安全回退；
> 3. **Sample 迁移**：`OITApp` 改回使用标准 `GameObject` / `Geometry` / `Material` 体系，删除 `onPostRender()` 中的裸绘制与自建 RT 代码。
>
> **相关文件**：
> - 管线与相机：`source/Core/Include/Render/T3DForwardRenderPipeline.h`、`source/Core/Source/Render/T3DForwardRenderPipeline.cpp`、`source/Core/Include/Render/T3DRenderConstant.h`、`source/Core/Include/Component/T3DCamera.h`、`source/Core/Source/Component/T3DCamera.cpp`
> - 材质与关键字：`source/Core/Include/Material/T3DShaderKeyword.h`、`source/Core/Include/Material/T3DPassInstance.h`
> - RHI：`source/Core/Include/RHI/T3DRHIContext.h`（`clearUnorderedAccess`、`setPSUnorderedAccessBuffers`、`uavBarrier`）、`source/Core/Include/RHI/T3DRHICapabilities.h`
> - Sample：`source/Samples/OITApp/*`
> - 关联文档：`doc/todo/RHI-D3D11-Modern-Engine-Gaps-todo.md`（G-10、G-11、G-12）、[`Pipeline-OcclusionCulling-Design-todo.md`](Pipeline-OcclusionCulling-Design-todo.md)

---

## 1. 现状问题：验证型 Sample 绕开了引擎体系

目前仓库中，`ForwardRenderPipeline` 对透明队列仅支持按物体中心距离从后往前排序并执行传统 Alpha 混合，PPLL OIT 仍停留在“Sample 自管”状态：

| Sample | 当前实现方式 | 存在的问题 |
|---|---|---|
| `OITApp` | 房间、彩色玻璃窗、展柜玻璃、旋转托盘与杯具全部自建 VB 在 `OITBehaviour::onPostRender()` 中手写绘制，手工维护 `mOITHeads` / `mOITNodes` 与三阶段 Clear/Build/Resolve | 1. 业务场景启用 `ForwardRenderPipeline` 时仍只有距离排序 Alpha 混合，没有内置 OIT 能力；<br/>2. 多采样（MSAA）、UAV 槽位规则与不支持 PS UAV 时的回退逻辑分散在 Sample 中，无法复用。 |

本方案的核心目标就是：**让业务层只需通过标准场景对象、`Material` 关键字变体与 `Camera` 透明模式开关，即可直接获得引擎原生支持的 PPLL OIT 能力。**

---

## 2. 引擎原生顺序无关透明（PPLL OIT）

将 `OITApp` 中的 **逐像素链表顺序无关透明（Per-Pixel Linked List, PPLL）** 沉淀为 `ForwardRenderPipeline` 原生透明渲染模式。

### 2.1 顺序无关透明原理

#### 2.1.1 为什么 Alpha 混合依赖绘制顺序
标准透明混合使用 over 运算：把颜色为 \(C_s\)、不透明度为 \(\alpha_s\) 的片元叠加到已有颜色 \(C_d\) 上，

\[
C' = \alpha_s C_s + (1 - \alpha_s)\, C_d
\]

这个运算不满足交换律：先画红色玻璃再画蓝色玻璃，与先画蓝再画红，结果不同。只有从远到近依次叠加才是物理上正确的结果。若某像素上从远到近有 \(n\) 层透明片元（第 \(n\) 层最近），背景颜色为 \(C_{bg}\)，正确结果是

\[
C = \sum_{i=1}^{n} \alpha_i C_i \prod_{j=i+1}^{n} (1 - \alpha_j) \;+\; C_{bg} \prod_{j=1}^{n} (1 - \alpha_j)
\]

#### 2.1.2 按物体排序为什么不够
`ForwardRenderPipeline` 当前对透明队列按物体中心到相机的距离从远到近排序再绘制。这在以下情况会出错：
- **物体互相穿插**：例如酒液插在酒杯里，两个物体的中心远近关系无法代表每个像素上的前后关系；
- **单个物体自身重叠**：酒杯的前壁和后壁属于同一个网格，同一次绘制内三角形的先后由索引顺序决定，不随视角变化；
- **大物体与小物体交错**：大块玻璃中心可能比小物体更近，但它的某些部分其实在小物体后面。

逐三角形排序可以缓解，但 CPU 成本高，而且对穿插的三角形仍然无解。根本办法是**在像素级别上排序**，这就是顺序无关透明（OIT）。

#### 2.1.3 常见 OIT 方案对比
| 方案 | 原理 | 优点 | 缺点 |
|---|---|---|---|
| 深度剥离（Depth Peeling） | 多遍渲染，每遍剥出“下一层最近”的片元 | 结果精确，不需要 UAV | 层数多时遍数多，几何要提交 N 次 |
| 加权混合 OIT（WBOIT） | 按深度给片元加权求和再归一化，不排序 | 单遍、开销固定、不需要 UAV | 近似结果，高不透明度层叠时颜色偏差明显 |
| **逐像素链表（PPLL）** | 单遍把所有透明片元存进每像素链表，再全屏排序合成 | 结果精确（层数上限内），几何只提交一遍 | 需要 PS UAV 与原子操作，显存随片元数增长 |
| 多层 Alpha 混合（MLAB / k-buffer） | 每像素固定 k 个槽，超出时合并 | 显存固定 | 需要像素着色器有序访问（ROV），超出层数时近似 |

本引擎 D3D11 与 GL4 已具备 PS UAV、结构化缓冲计数器和 UAV 清除能力（G-10～G-12），`OITApp` 也已验证 PPLL，因此选择 PPLL。

#### 2.1.4 PPLL 的两个阶段
**数据结构**：
- `OITHeads`：与屏幕同尺寸的 `R32_UINT` 纹理，每个像素存该像素链表头节点的下标，空链表为哨兵值 `0xFFFFFFFF`；
- `OITNodes`：带隐藏计数器的结构化缓冲，每个节点 16 字节：`uint color`（RGBA8 打包）、`float depth`、`uint next`（下一个节点下标）、`uint pad`。

**构建阶段（Build）**：透明物体按任意顺序绘制，像素着色器不输出颜色，而是把片元写进链表：
1. `idx = gOITNodes.IncrementCounter()`：原子地申请一个新节点；若 `idx` 超出容量则丢弃该片元；
2. 写入 `gOITNodes[idx] = {color, depth, ?}`；
3. `InterlockedExchange(gOITHeads[xy], idx, prev)`：原子地把本节点设为新的链表头，并取回旧的头；
4. `gOITNodes[idx].next = prev`：把旧链表接在自己后面（头插法）。

多个片元同时写同一个像素时，原子交换保证每个节点都被正确地串进链表，只是链表内的顺序是随机的，这正是“顺序无关”的含义：绘制时不需要排序。

构建阶段开启深度测试（与不透明深度比较，`kLessEqual`）、关闭深度写入，并在像素着色器上声明 `[earlydepthstencil]`。这样被不透明物体挡住的透明片元在执行像素着色器之前就被丢弃，不会进入链表。

**解析阶段（Resolve）**：绘制一个全屏三角形，每个像素：
1. 从 `gOITHeads[xy]` 开始沿 `next` 遍历链表，把节点拷进局部数组（最多 `kOITMaxLayers` 层，`OITApp` 中为 16）；
2. 按深度对局部数组做插入排序（层数小，插入排序最快）；
3. 从远到近依次做 over 运算，得到累积颜色 \(A\) 与总透射率 \(T\)：

\[
A \leftarrow \alpha_i C_i + (1 - \alpha_i) A, \qquad T \leftarrow T\,(1 - \alpha_i), \qquad A_0 = 0,\; T_0 = 1
\]

4. 输出 `(A, T)`，混合状态设为 `Src = One`、`Dst = SrcAlpha`，硬件完成

\[
C_{out} = A \cdot 1 + C_{dst} \cdot T
\]

这正好等于 §2.1.1 中的正确结果：\(A\) 是所有透明层的贡献之和，\(T\) 是背景透过所有层后剩下的比例。

#### 2.1.5 代价与限制
- **显存**：节点总数按“屏幕像素数 × 平均每像素透明层数”估算。1280×720、每像素 3 层（与 `OITApp` 的 `kOITNodesPerPixel = 3` 一致）时约 44 MB；若取 8 层则约 118 MB。默认取 3～4，并允许配置；
- **溢出**：计数器超出容量的片元直接丢弃。可选地在调试模式下延迟读回计数器值，在日志中提示容量不足；
- **层数上限**：解析阶段局部数组受寄存器数量限制，超过 `kOITMaxLayers` 的层被截断，应保留最近的若干层；
- **硬件要求**：需要 `supportsPixelShaderUnorderedAccess`（像素着色器写 UAV 与原子操作），不支持时回退排序 Alpha 混合；
- **多重采样**：头指针纹理按像素组织，与多重采样颜色/深度不能直接混用（见 §2.2 第 3 条）。

### 2.2 开关、能力协商与 MSAA 兼容性
1. **枚举与相机开关**：
   - 在 `T3DRenderConstant.h` 新增：
     ```cpp
     enum class TransparentMode : uint32_t
     {
         kSortedAlpha = 0,   ///< 默认：按距离从后往前排序并 Alpha 混合
         kOITLinkedList,     ///< 逐像素链表 OIT（需要 supportsPixelShaderUnorderedAccess）
     };
     ```
   - `Camera` 新增 `setTransparentMode(TransparentMode)` / `getTransparentMode()`（默认 `kSortedAlpha`），`RenderSettings` 可选提供全局默认设置。
2. **能力检测与自动回退**：
   - 当 `!caps.supportsPixelShaderUnorderedAccess`（如 Vulkan / Metal 当前阶段）时，自动回退 `TransparentMode::kSortedAlpha` 并打一次 warning，保证跨后端正常渲染。
3. **MSAA 兼容性处理**：
   - PPLL 的头指针缓冲 `RWTexture2D<uint>` 为单采样（1×）UAV，按屏幕像素坐标读写，不能直接混用 4× MSAA 深度/颜色缓冲（存在样本覆盖不一致及 D3D11/GL 校验限制）。
   - **分两期兼容方案**：
     - **一期（最小可靠闭环）**：当窗口相机设置 `TransparentMode::kOITLinkedList` 且后端支持 PS UAV 时，`Camera::setupRenderTexture()`（`T3DCamera.cpp:467-484`，当前按窗口 `desc.MSAA` 创建中间颜色/深度 RT）改为创建 **1× 单采样** 中间 RT。`setTransparentMode()` 参照 `Camera::setAllowHDR()`（`T3DCamera.cpp:393-409`）的重建机制，在值变化时释放并重建中间纹理。
     - **二期（保留不透明 MSAA）**：不透明 + 天空盒仍在 MSAA RT 绘制，透明阶段前 Resolve 颜色并降采样深度到 1× 临时 OIT RT，完成 PPLL Build + Resolve 后再进入后处理或 Blit。

### 2.3 管线内 OIT 资源与 ShaderLab 约定
1. **管线资源（按分辨率按需创建与缓存，窗口缩放重建、`destroy()` 释放）**：
   - `OITHeads`：`RenderTexture`（`E_PF_R32_UINT`，`kGPUUnorderedAccess`），哨兵值 `0xFFFFFFFF`。
   - `OITNodes`：`StructuredBuffer`（`StructuredBufferKind::kStructured`，`hasCounter = true`，`kGPUUnorderedAccess`，元素 16 字节，容量 `width * height * kOITNodesPerPixel`，默认 `kOITNodesPerPixel = 3`，可配置）。
   - 管线内置材质/着色器：`OITClear`（仅 `!caps.supportsUnorderedAccessClear` 时作为全屏像素清除兜底）与 `OITResolve`（全屏排序合成，`kOITMaxLayers = 16`）。
2. **`ShaderKeyword` 与槽位约定**：
   - 在 `ShaderKeyword` / `T3DRenderConstant.h` 定义内置关键字 **`T3D_OIT_PPLL`**。
   - 透明材质使用常规 `ForwardBase`（与 `ForwardAdd`）编写着色逻辑；开启 `T3D_OIT_PPLL` 变体分支时，PS 声明 `[earlydepthstencil]`，按 §2.1.4 的构建步骤写入链表。
   - **UAV 槽位严格遵循 G-11 约束**：由管线按 `startSlot = RHICapabilities::getColorOutputCount(rt)`（单颜色目标时为 **`u1`**，绝不占用 `u0`）统一绑定 `{OITHeads, OITNodes}`，初始计数器 `{kKeepUAVCounter, 0}`。
   - **ForwardAdd 与 PPLL**：多光源叠加无法在链表里逐层累加。开启 `T3D_OIT_PPLL` 时，透明材质只执行 ForwardBase 变体，额外光源在该变体内按 `LightBatch` 循环累加（或一期只支持主光与第 0 批光源），在材质文档中注明。

### 2.4 `ForwardRenderPipeline` 透明队列执行流程（开启 `kOITLinkedList` 时）
1. **Pre-Pass 清零头指针（在 `ctx->beginPass()` 之前）**：
   - 先预扫描本帧该相机的 `mRenderQueue`，判断是否有可走 PPLL 的透明物体；
   - 若有且 `caps.supportsUnorderedAccessClear` 为真，在 `renderForward()` 的 `ctx->beginPass()`（`T3DForwardRenderPipeline.cpp:642`）**之前**调用 `ctx->clearUnorderedAccess(oitHeads->getPixelBuffer(), {0xFFFFFFFFu, ...})`。这与现有 `clearColor()` / `clearDepthStencil()` 放在 `beginPass()` 之前的约定一致，所有后端统一按此执行。
2. **不透明队列 + 天空盒**：正常执行（开启深度测试与写入；若相机同时开启遮挡剔除，不透明部分按 [`Pipeline-OcclusionCulling-Design-todo.md`](Pipeline-OcclusionCulling-Design-todo.md) 的三阶段 OC 逻辑执行，两者互不冲突）。
3. **透明队列分流（`ShaderLab::kBuiltinQueueTransparent <= queue < ShaderLab::kBuiltinQueueOverlay`）**：
   - `queue >= kBuiltinQueueOverlay`（4000）的覆盖效果队列不参与 OIT，保持原有顺序绘制；
   - **分流规则**：
     - **子队列 A（特殊混合子队列）**：使用双源混合（`kSrc1*`，如彩色玻璃窗）、使用 `BlendConstant` 淡出（如展柜玻璃），或材质未声明 `T3D_OIT_PPLL` 关键字变体的透明物体；
     - **子队列 B（PPLL OIT 子队列）**：声明支持 `T3D_OIT_PPLL` 变体的普通半透明物体（如旋转托盘上的酒杯与酒液）。
   - **子队列 A 再按与 B 的前后关系拆分**：OIT Resolve 会把 B 的全部片元一次性合成到当前颜色缓冲之上，所以在 Resolve 之前画的 A 物体在画面上总是位于 B 之后。为保证前后关系正确：
     - 计算 B 中所有物体世界 AABB 在相机视线方向上的最近距离 \(d^{B}_{min}\) 与最远距离 \(d^{B}_{max}\)，以及每个 A 物体的 \(d^{A}_{min}\)、\(d^{A}_{max}\)；
     - \(d^{A}_{min} \ge d^{B}_{max}\)（完全在 B 后面）的 A 物体归入 **A-后**，在 OIT Build 之前绘制；
     - \(d^{A}_{max} \le d^{B}_{min}\)（完全在 B 前面）的 A 物体归入 **A-前**，在 OIT Resolve 之后绘制；
     - 深度范围与 B 重叠的 A 物体按中心距离与 B 的中心距离比较，归入 A-后或 A-前，并在文档与材质说明中注明这是已知限制。
     - 后续可选扩展：`BlendConstant` 淡出本质是对不透明度乘一个系数，可以在 PPLL 变体中把常量乘进 \(\alpha\) 后直接进链表；双源混合需要逐通道透射率，可把节点扩展为 32 字节存 RGB 透射率后进链表，从而彻底消除 A 子队列。
   - **A-后**：按原有 Back-to-Front 距离排序 + 对应混合状态与 `setBlendConstant` 绘制，不写深度。
   - **OIT Clear 兜底**（仅 `!caps.supportsUnorderedAccessClear` 时）：在绑定 UAV 后以 `ColorMask = 0` + 全屏三角形将 `OITHeads` 清为 `0xFFFFFFFF`，接 `ctx->uavBarrier()`。
   - **OIT Build Pass（子队列 B，无需 CPU 排序）**：
     - 绑定 PS UAV（`u1`: `OITHeads`, `u2`: `OITNodes`, counter 归零 `0`）；
     - 切换子队列 B 材质变体至 `T3D_OIT_PPLL`，强制 `DepthWrite = false`、`DepthTest = kLessEqual`、`ColorMask = 0`；
     - 按材质聚合直接绘制（省去透明物体的距离排序），绘制完调用 `ctx->uavBarrier()`。
   - **OIT Resolve Pass**：
     - 关深度测试/写入，设置混合 `(One, SrcAlpha)`；
     - 绘制全屏三角形执行 `OITResolve`，按 §2.1.4 排序并合成到颜色缓冲；
     - **立即解绑 PS UAV**（传空 UAV 列表），避免污染后续 `PostRender Behaviours`、`UI` 与 `PostProcess` 阶段。
   - **A-前**：按 Back-to-Front 距离排序 + 对应混合状态绘制，不写深度。

---

## 3. `OITApp` Sample 迁移

完成上述核心能力建设后，将 `OITApp` 重构为标准引擎示范工程（保留全部原有验证场景与检查点）：
- **场景搭建**：吧台、地板、凳子、托盘（不透明），彩色玻璃窗（`DualSource` 材质），展柜玻璃（`BlendConstant` 材质），以及托盘上旋转的 6 只酒杯 + 醒酒瓶（带 `T3D_OIT_PPLL` 变体的半透明材质），全部建为标准 `GameObject` + `Geometry`。
- **相机与脚本**：相机开启 `camera->setTransparentMode(TransparentMode::kOITLinkedList)`。`OITBehaviour` 仅保留相机 Catmull-Rom 巡游、旋转托盘 `Transform3D` 驱动、展柜玻璃随距离更新透明度/混合常量，**移除 `onPostRender()` 中所有自建 RT 与手写 OIT Pass 代码**。
- **验证 §2.4 的 A 子队列拆分**：确认展柜玻璃（位于杯具前方）在 OIT Resolve 之后绘制，彩色玻璃窗（位于杯具后方）在 OIT Build 之前绘制。

---

## 4. 验收标准与任务清单

### 4.1 验收标准（D3D11 & GL4 双后端）
1. **OIT 管线化（G-10 / G-11 / G-12）**：
   - `OITApp` 完全走 `ForwardRenderPipeline`；托盘旋转时酒杯前后关系正确、无拖影；
   - 彩色玻璃窗（DualSource）与展柜淡出（BlendConstant）与 OIT 杯具的前后关系正确，并与不透明物体共存正常；
   - Overlay 队列物体不进入 OIT；
   - D3D11 Debug Layer 与 GL Debug Context 无 error / warning（含无 UAV/RTV 槽位冲突）；不支持 PS UAV 的后端自动回退 `kSortedAlpha`，画面可见不黑屏。

### 4.2 实施任务清单

本特性与 [`Pipeline-OcclusionCulling-Design-todo.md`](Pipeline-OcclusionCulling-Design-todo.md) 彼此独立，可按 `E-05` → `E-06` → `E-07` 独立推进或并行开发。

| 编号 | 模块 | 任务内容 | 涉及主要文件 |
|---|---|---|---|
| **E-05** | OIT 开关与 MSAA | `TransparentMode` 枚举、`Camera` 开关、MSAA 1× 中间 RT 兼容（一期）与能力回退 | `T3DRenderConstant.h`、`T3DCamera.h/.cpp` |
| **E-06** | 管线 OIT 实现 | `OITResources` 管理、`T3D_OIT_PPLL` 关键字、`beginPass()` 前 `clearUnorderedAccess`、透明队列 `[3000, 4000)` 分流、A 子队列按前后拆分、Build/Resolve 与 UAV 解绑 | `T3DForwardRenderPipeline.h/.cpp`、`T3DShaderKeyword.h` |
| **E-07** | `OITApp` 迁移 | 酒吧/玻璃窗/展柜/托盘杯具迁回标准场景对象，删除 `onPostRender` 裸绘制 | `source/Samples/OITApp/*` |
