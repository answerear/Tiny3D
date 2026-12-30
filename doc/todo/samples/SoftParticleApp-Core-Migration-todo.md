# `27-SoftParticleApp` 回归引擎接口整改方案

> **登记日期**：2026-12-22
>
> **状态**：✅ 已完成（2026-12-23，Core 动态顶点门面补齐 + 路线 A 三相机架构，D3D11 + OpenGL 4 双后端 Standard-Z / Reversed-Z / 硬粒子回退全部验收通过）
>
> **整改优先级**：P2（需在 Core 层补齐「动态顶点网格更新门面」，随后即可通过多相机 + 既有 `RenderTarget::setDepthStencilReadOnly(kReadOnlyDepthStencil)` 彻底去 RHI 化；长期可演进至单相机 `_CameraDepthTexture` 管线阶段）
>
> **定位**：`27-SoftParticleApp`（G-06 只读深度视图软粒子可视化验证 Sample，并在 G-18 中增加了 Reversed-Z 深度线性化兼容）目前完全是 **100% RHI 裸绘**：营地与粒子都不进引擎 `Scene`，全部在 `SoftParticleBehaviour::onPostRender(RHIContext *ctx)` 中手工绑定状态、写动态 VB、绘制并 `ctx->blit`。本文档给出分层次、可立即落地的 Core 补齐与 Sample 迁移方案。
>
> **关联文件**：
> - Sample：`source/Samples/27-SoftParticleApp/SoftParticleApp.h/.cpp`、`SoftParticleBehaviour.h/.cpp`、`SoftParticleShaders.h/.cpp`
> - Core：`source/Core/Include/Resource/T3DMesh.h`、`source/Core/Source/Resource/T3DMesh.cpp`、`source/Core/Include/Render/T3DRenderTarget.h`、`source/Core/Source/Render/T3DForwardRenderPipeline.cpp`
> - 关联文档：[`../RHI-D3D11-Modern-Engine-Gaps-todo.md`](../RHI-D3D11-Modern-Engine-Gaps-todo.md)（G-06、G-18、§7.1 第 8 条）

---

## 1. 现状盘点（绕开引擎接口的具体位置）

| 编号 | 位置 | 当前 RHI 直调内容 | 根因 |
|---|---|---|---|
| **SP1** | `SoftParticleBehaviour.cpp:30-32, 176` | `#include "RHI/T3DRHIContext.h"`、`ctx->getCapabilities()` | 能力查询未走 `T3D_AGENT.getRenderCapabilities()` |
| **SP2** | `SoftParticleBehaviour.cpp:243-285` | 直接调用 `T3D_RENDER_BUFFER_MGR.addVertexDeclaration / loadVertexBuffer / loadConstantBuffer` 创建 `mCampVB`、`mParticleVB`、`mSceneCB`、`mParticleCB` | 1) 静态营地未建为引擎 `Mesh`；<br>2) 粒子 billboard 每帧在 CPU 排序并重算顶点，而 `Mesh` 尚未暴露安全易用的动态顶点更新门面 |
| **SP3** | `SoftParticleBehaviour.cpp:287-328` | 直接调用 `T3D_RENDER_STATE_MGR.loadRasterizerState / loadDepthStencilState / loadBlendState / loadSamplerState`，甚至在 Sample 中自己手动 `reverseCompareFunction(...)` 适配 Reversed-Z | 未走 `Pass::setRenderState()`（`ForwardRenderPipeline` 已自动处理 Reversed-Z 深度比较函数翻转！） |
| **SP4** | `SoftParticleBehaviour.cpp:760-813` | `renderOpaque(RHIContext *ctx)`：手工 `ctx->setRenderTarget(mOpaqueTarget)`、`ctx->setViewProjectionTransform`、`uploadCb`、`ctx->clearColor/clearDepthStencil`、`ctx->beginPass/endPass/reset`、`ctx->render` | 营地未由标准 `Camera` + `ForwardRenderPipeline` 渲染 |
| **SP5** | `SoftParticleBehaviour.cpp:817-900` | `renderParticles(RHIContext *ctx)`：手工 `mParticleVB->writeData(...)`、`ctx->setRenderTarget(mParticleTarget)`（带 `kReadOnlyDepthStencil`）、手工绑定 `mDepthTex->getPixelBuffer()` 到 PS SRV 并绘制烟雾（Alpha 混合）与火焰（Additive 混合），再手工解绑 SRV | 未通过标准 `Camera` + `Material` 驱动只读深度粒子 Pass |
| **SP6** | `SoftParticleBehaviour.cpp:904-929` | `onPostRender(RHIContext *ctx)` 末尾 `ctx->blit(mOpaqueTarget.get(), dst)` | 绕过引擎相机输出链路 |

---

## 2. Core 引擎层前置能力缺口与补齐设计

### 2.1 缺口 C1：`Mesh` 缺少上层动态顶点更新门面（必补，通用性强）

查看 `source/Core/Source/Resource/T3DMesh.cpp:315-340`：
- 当前 `Mesh::isDynamicVertices()` 是 protected 虚函数且固定返回 `false`；
- 即使派生类覆写为 `true`，也仅对包含 `POSITION` 或 `NORMAL` 的顶点流创建 `Usage::kDynamic | kCPUWrite`，且 `Mesh` 对外**未提供 `updateVertices(...)` 接口**，也未提供安全更新动态有效顶点数/索引数的手段。

**建议补齐方案**（`T3DMesh.h/.cpp`、`T3DSubMesh.h/.cpp`）：
1. 在 `Mesh` 上新增动态标志与更新门面：
   ```cpp
   /// 在 generateRenderResource 前调用，声明指定或全部顶点流采用 Usage::kDynamic | kCPUWrite 创建
   void setDynamicVertices(bool dynamic) { mDynamicVertices = dynamic; }
   bool isDynamicVertices() const override { return mDynamicVertices; }

   /// 更新指定 stream 槽的动态顶点数据（内部转发 mVBuffers[slot]->writeData(offset, buf, discard)）
   /// 若未开启 dynamic 或越界则打 error 并返回错误码
   TResult updateVertexData(uint32_t slot, const void *data, size_t byteSize,
       size_t byteOffset = 0, bool discard = true);
   ```
   - `T3D_MESH_MGR.createMesh(...)` 末尾追加可选默认参数 `bool dynamicVertices = false`（零破坏兼容）；
   - `generateRenderResource` 当 `mDynamicVertices == true` 时，为对应 VB 创建 `Usage::kDynamic, CPUAccessMode::kCPUWrite, MemoryType::kBoth`。
2. 在 `SubMesh` 上支持动态有效绘制范围（用于粒子数量随模拟帧变化，避免画出未初始化尾部顶点）：
   - 对非索引或索引 `SubMesh` 新增 `setActiveVertexCount(uint32_t count)` / `setActiveIndexCount(uint32_t count)`（默认 `0` 表示沿用全部顶点/索引），`ForwardRenderPipeline` 绘制该 `SubMesh` 时优先取有效计数（为 `0` 时跳过本次 draw，避免空绘制）。
   - 或者烟雾与火焰分别持有一个固定最大容量的动态 `Mesh`（`SmokeMesh` 与 `FireMesh`），每帧更新其有效顶点计数与顶点数据，并各自使用对应的 `SmokeMaterial`（Alpha Blend）与 `FireMaterial`（Additive Blend）！

### 2.2 只读深度视图（G-06 核心）：短期多相机方案 vs 长期单相机管线方案

#### 路线 A（推荐近期落地：多相机 + 既有 `RenderTarget::setDepthStencilReadOnly`，几乎零管线改动）

核对引擎现状：
- `RenderTarget::setDepthStencilReadOnly(kReadOnlyDepthStencil)` 已经在 `T3DRenderTarget.h:148` 暴露给上层；
- `ForwardRenderPipeline::renderForward` 对 `Camera::ClearFlags::kNothing` 的相机**不会清颜色、也不会清深度**，且在 `renderForward` 结束时会自动调用 `ctx->reset()`（`T3DForwardRenderPipeline.cpp:1214`）——**自动解绑所有 PS SRV（包括 `mDepthTex`）**，完美保证下一帧 `OpaqueCamera` 写入 `mDepthTex` 时不会发生 D3D11 RTV/DSV 与 SRV 的绑定冲突！
- **唯一需要核对的细节**：确认 `ForwardRenderPipeline::drawCameraQueue` 渲染 `ParticleCamera` 时：
  1. `ParticleCamera` 使用 `mParticleTarget`（`mParticleTarget->setDepthStencilReadOnly(kReadOnlyDepthStencil)`）；
  2. 粒子材质在 `DepthStencilDesc` 中配置 `DepthTestEnable = true, DepthWriteEnable = false, DepthFunc = CompareFunction::kLessEqual`（若相机开启 Reversed-Z，`ForwardRenderPipeline` 会**自动**将 `kLessEqual` 翻转为 `kGreaterEqual`，Sample 不再需要手调 `reverseCompareFunction`！）；
  3. 粒子材质绑定 `mDepthTex`（`material->setTexture("gSceneDepth", mDepthTex->getUUID())`，且 `mDepthTex->setSamplerDesc(pointClampDesc)`）；
  4. **重要校验**：`T3DTexture.cpp` / `RenderTexture` 的 `PixelBuffer2D` 在格式为 `E_PF_D24_UNORM_S8_UINT` 且 `shaderReadable = true` 时，通过 `Material::setTexture` 绑到 PS SRV 需确认 `ShaderVariantInstance::setTexture` 与 `Texture::getPixelBuffer()` 正常透传（不拦截深度格式）。

#### 路线 B（长期引擎演进规划，可另立专项 todo）
- 在 `ForwardRenderPipeline` 的单相机前向渲染内部，于不透明队列之后、透明队列之前，按需将当前相机深度附件切换为 `kReadOnlyDepthStencil` 并自动把深度纹理注入全局内置纹理 `_CameraDepthTexture`，让普通单相机场景中的软粒子/水体/贴花材质开箱即用。
- 路线 A 在当前就能把 `27-SoftParticleApp` 100% 去 RHI 化，且未来路线 B 落地后可平滑将 3 台相机收敛为 1 台。

---

## 3. 目标引擎架构设计（路线 A）

### 3.1 场景树与三台标准 `Camera` 编排

创建与窗口同尺寸（1x 非 MSAA）的共享纹理 `mColorTex`（`RGBA8`）与 `mDepthTex`（`D24_UNORM_S8_UINT`, `shaderReadable = true`, Point+Clamp 采样器），以及两个共享纹理的 `RenderTarget`：
- `mOpaqueTarget = RenderTarget::create(mColorTex, mDepthTex)`（深度可写）；
- `mParticleTarget = RenderTarget::create(mColorTex, mDepthTex)`，当 `T3D_AGENT.getRenderCapabilities().supportsReadOnlyDepthStencil` 为 `true` 时调用 `mParticleTarget->setDepthStencilReadOnly(kReadOnlyDepthStencil)`。

| Camera | `order` | `cullingMask` | `RenderTarget` | `ClearFlags` | 职责 |
|---|---|---|---|---|---|
| **`OpaqueCamera`** | `10` | `kCampLayerMask` | `mOpaqueTarget` | `kSolidColor` (`kSkyColor`) | 渲染静态夜间营地（地面、帐篷、松树、篝火石圈与木柴）并写入 `mDepthTex` |
| **`ParticleCamera`** | `20` | `kParticleLayerMask` | `mParticleTarget`（只读深度） | `kNothing` | 渲染烟雾动态网格（`SmokeMaterial`，`Queue = Transparent`）与火焰动态网格（`FireMaterial`，`Queue = Transparent + 1`），深度测试开启、深度写入关闭、PS 采样 `mDepthTex` 实现软边缘淡出 |
| **`PresentCamera`** | `30` | `kPresentQuadLayerMask` | `WindowRT` | `kSolidColor` | 画全屏显示 `mColorTex` 到主窗口 |

### 3.2 Shader 与 Material 重构（`SoftParticleShaders.h/.cpp`）

1. 升级为标准 `Shader` / `Technique` / `Pass(LightMode="ForwardBase")`：
   - 使用引擎内置 `Tiny3DPerDraw` + `Tiny3DPerFrame` + `tiny3d_ProjectionParams`（不再手写 `packMatrix` 与手动 `uploadCb`）；
   - `CampMaterial`：`CullMode = kNone`、不透明混合、深度测试+写入开启；
   - `SmokeMaterial`：`CullMode = kNone`、`DepthTest = true, DepthWrite = false`、Alpha Blend `(SrcAlpha, OneMinusSrcAlpha)`；若 `mSoftParticles` 开启则绑定 `gSceneDepth = mDepthTex`，并传 `gSoftParams = (near, far, softMode, softness)`（`softMode` 直接由 `OpaqueCamera->isReversedZActive()` 决定）；
   - `FireMaterial`：同 `SmokeMaterial`，但混合设为 Additive `(SrcAlpha, One)`；
   - `PresentMaterial`：全屏采样 `mColorTex` 显示到窗口；
   - 无 HLSL/GLSL 源码后端安全降级为基础光照营地（满足 §7.1 第 8 条）。

---

## 4. 分步迁移清单

1. **Core 层补齐**：
   - 在 `Mesh` / `MeshManager` 新增 `setDynamicVertices(bool)` 与 `updateVertexData(...)`；
   - 在 `SubMesh` 新增 `setActiveVertexCount(uint32_t)` / `setActiveIndexCount(uint32_t)` 并在 `ForwardRenderPipeline` 绘制点生效；
   - 核验 `Material::setTexture` 绑定 `D24_UNORM_S8_UINT` `RenderTexture` 的采样器与 SRV 路径在 D3D11 / GL4 均正常（GL4 `D24S8` 深度采样需确认 `GL_TEXTURE_COMPARE_MODE = GL_NONE`）。
2. **重构 `SoftParticleShaders.h/.cpp`**：
   - 改造为标准 `Shader` 构建函数，内置 `Tiny3DPerDraw` / `Tiny3DPerFrame` 与完整 `RenderState`。
3. **重构 `SoftParticleApp.cpp` 与 `SoftParticleBehaviour.h/.cpp`**：
   - 将静态营地几何构造成标准 `Mesh` + `Geometry` + `AabbBound` 挂入 `Scene`；
   - 将烟雾与火焰粒子改为两份动态 `Mesh`（`SmokeMesh`、`FireMesh`），在 `SoftParticleBehaviour::onUpdate()` 中完成粒子物理模拟、按相机距离排序、写入顶点缓冲 `updateVertexData(...)`、更新有效顶点数，并同步 2 台场景相机位姿与材质动态参数（火光闪烁颜色、相机位置等）；
   - 彻底删除 `SoftParticleBehaviour` 中的 `#include "RHI/T3DRHIContext.h"`、`T3D_RENDER_STATE_MGR`、`T3D_RENDER_BUFFER_MGR`、`renderOpaque`、`renderParticles`、`onPostRender` 与 `ctx->blit`；`SoftParticleBehaviour` 退化为纯 `Behaviour`（连 `CameraBehaviour` 都不再需要）。

---

## 5. 验收清单

1. **静态检查**：
   - `source/Samples/27-SoftParticleApp/` 下全局搜索 `T3DRHIContext`、`getActiveRHIContext`、`T3D_RENDER_STATE_MGR`、`T3D_RENDER_BUFFER_MGR`，匹配数均为 `0`。
2. **视觉与功能验收（D3D11 + GL4 双后端）**：
   - 篝火烟雾与火焰穿插帐篷与地面时呈现平滑软边缘淡出（无硬切交线），绕行到帐篷背后时烟雾仍被帐篷正确深度遮挡；
   - 同时测试 Standard-Z（`setUseReversedZ(false)`）与 Reversed-Z（`setUseReversedZ(true)`）两种模式下软粒子深度线性化均正确；
   - 强制模拟 `supportsReadOnlyDepthStencil == false` 时，正常打一次 `WARNING` 并退回硬粒子渲染，不触发 D3D11 DSV/SRV 冲突或 GL 错误。
