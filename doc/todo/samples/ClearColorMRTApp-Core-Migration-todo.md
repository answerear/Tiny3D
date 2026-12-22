# `ClearColorMRTApp` 回归引擎接口整改方案

> **登记日期**：2026-12-22
>
> **状态**：📋 待整改
>
> **整改优先级**：P1（引擎大部分能力已完备，仅需补充 `Camera::ClearFlags::kColorOnly` 或采用 `onPreRender` Core 门面清屏 + 标准多相机编排即可 100% 去 RHI 化）
>
> **定位**：`ClearColorMRTApp`（从旧版 `OITApp` 拆分出的 G-16 双附件 MRT WBOIT 清屏对照与 GPU 读回自检 Sample）目前处于「**半去 RHI 化**」状态：`ClearColorMRTApp.cpp` 中的 23 项第 2 帧读回自检已全部通过 Core 门面实现，但主画面渲染本体 `ClearColorMRTBehaviour.cpp` 仍保留着旧版纯 RHI 裸绘实现。对比同一套酒吧场景的 `OITApp`（已在提交 `aeefa8d2` 彻底迁移至纯引擎场景树），本文档给出将 `ClearColorMRTApp` 完全迁回标准引擎渲染管线的方案。
>
> **关联文件**：
> - Sample：`source/Samples/ClearColorMRTApp/ClearColorMRTApp.h/.cpp`、`ClearColorMRTBehaviour.h/.cpp`、`ClearColorMRTShaders.h/.cpp`、`source/Samples/Common/BarSceneGeometry.h`
> - 参考范例：`source/Samples/OITApp/OITApp.cpp`、`OITBehaviour.cpp`、`OITShaders.cpp`
> - Core：`source/Core/Include/Component/T3DCamera.h`、`source/Core/Source/Render/T3DForwardRenderPipeline.cpp`、`source/Core/Include/Render/T3DRenderTarget.h`
> - 关联文档：[`../ClearColor-Core-And-Sample-Design-todo.md`](../ClearColor-Core-And-Sample-Design-todo.md)、[`../RHI-D3D11-Modern-Engine-Gaps-todo.md`](../RHI-D3D11-Modern-Engine-Gaps-todo.md)（G-16）

---

## 1. 现状盘点（绕开引擎接口的具体位置）

| 编号 | 位置 | 当前写法 | 问题说明 |
|---|---|---|---|
| **M1** | `ClearColorMRTBehaviour.cpp:31-33, 198` | `#include "RHI/T3DRHIContext.h"`、`ctx->getCapabilities()` | 能力查询未走 `T3D_AGENT.getRenderCapabilities()` |
| **M2** | `ClearColorMRTBehaviour.cpp:250-405` | 手工调用 `T3D_RENDER_BUFFER_MGR` 自建 `mOpaqueVB` / `mBottleVB` / `mWindowVB` / `mCaseGlassVB` / `mFullscreenVB` / `mSceneCB`，手工调用 `T3D_RENDER_STATE_MGR` 创建 7 个底层状态 | 酒吧场景与 WBOIT 物体完全未入引擎 `Scene` 与 `Material` 体系 |
| **M3** | `ClearColorMRTBehaviour.cpp:585-705` | `render(RHIContext *ctx)`：手工 `packMatrix`、`uploadCb`、`ctx->setRenderTarget`、`ctx->clearColor`、`ctx->clearDepthStencil`、`ctx->beginPass/endPass/reset`、`ctx->setBlendConstant`、`ctx->render` | 绕过 `ForwardRenderPipeline`（引擎已完整支持 DualSource、`Material::setBlendConstant()` 与场景灯光/透明排序） |
| **M4** | `ClearColorMRTBehaviour.cpp:716-784` | `renderBottlesWboit(RHIContext *ctx, ...)`：仅清屏走了 `mWboitTarget->clearColor*` / `clearColorRect`，随后的 2-RT 酒瓶绘制与回到主 RT 的 WBOIT Resolve 仍全为 `RHIContext` 裸调 | 未用独立 MRT `Camera` + `ForwardRenderPipeline` 驱动 WBOIT Accum 与 Resolve |
| **M5** | `ClearColorMRTBehaviour.cpp:788-812` | `onPostRender(RHIContext *ctx)` 最后 `ctx->blit(mTarget.get(), dst)` | 绕过主相机自身渲染输出链路 |

---

## 2. Core 引擎层前置能力检查与小幅补齐

### 2.1 引擎已具备的核心能力
1. **酒吧场景与特殊混合**：`Material::setBlendConstant(const ColorRGBA &)`、DualSource 混合（`kSrc1Color`）、`ForwardRenderPipeline` 透明队列排序与实例级 `BlendConstant` 缓存下发均已完备（已在 `OITApp` 实机验证）。
2. **多附件清屏门面**：
   - `Camera::setAttachmentClearColors(const ColorArray &)` + `ForwardRenderPipeline::renderForward`（`T3DForwardRenderPipeline.cpp:1056-1081`）已原生支持按附件清屏；
   - `RenderTarget::clearColor(const ColorRGBA &)` / `clearColor(index, color)` / `clearColor(ColorArray)` / `clearColorRect(index, color, rect)`（`T3DRenderTarget.h:176-205`）已原生支持在 Pass 外按附件或按矩形清除颜色。

### 2.2 唯一需要明确的管线细节：共享深度 RT 的「清颜色但不清深度」

查看 `T3DForwardRenderPipeline.cpp:1056-1087`：
- 当 `Camera::ClearFlags::kSolidColor` 时，管线**既清颜色又清深度**；
- 当 `Camera::ClearFlags::kNothing` 时，管线**颜色与深度都不清**。

而 WBOIT 2-RT Pass 的物理需求是：**共享主场景不透明 Pass 写入的深度缓冲（不能清深度！）**，同时只清除 `RT0 (Accum)` 和 `RT1 (Reveal)` 两个颜色附件。

提供两条零冲突的落地路径：
- **方案 A（推荐，小幅扩展 Core，语义最完整）**：
  - 在 `Camera::ClearFlags`（`T3DCamera.h:70-81`）新增枚举项 `kColorOnly`（仅清颜色附件，不清深度/模板，与现有 `kDepthOnly` 对称）；
  - 在 `T3DForwardRenderPipeline.cpp:1056-1087` 中：
    - 颜色清除条件追加 `|| clearFlags == Camera::ClearFlags::kColorOnly`；
    - 深度清除条件改为 `if (clearFlags != Camera::ClearFlags::kNothing && clearFlags != Camera::ClearFlags::kColorOnly)`。
  - 这样在模式 `[1]`（正常 MRT）、`[2]`（Alpha=1 故障对照）、`[3]`（统一清 0 故障对照）下，**直接用 `WboitCamera->setClearFlags(kColorOnly)` + `WboitCamera->setAttachmentClearColors(...)` / `setClearColor(...)` 就能让 `ForwardRenderPipeline` 原生驱动 G-16 清屏**！
  - 仅在模式 `[4]`（`clearColorRect` 局部擦除窗）下，切为 `ClearFlags::kNothing`，并在 `WboitCamera` 的 `onPreRender` 回调中调 Core 门面 `mWboitTarget->clearColor(haze)` + `mWboitTarget->clearColorRect(0/1, ..., rect)`（因为此时在 `beginPass()` 之前，见 `T3DForwardRenderPipeline.cpp:1034`）。
- **方案 B（零 Core 改动备选）**：
  - `WboitCamera` 始终设为 `ClearFlags::kNothing`，4 种模式全部在 `WboitCamera` 的 `onPreRender` 回调中调用 `mWboitTarget->clearColor*` / `mWboitTarget->clearColorRect`（零 `RHIContext` 直调）。
  - 相比方案 A 的不足：模式 `[1]~[3]` 未经过 `Camera::setAttachmentClearColors()` → `ForwardRenderPipeline` 的主渲染热路径，因此**优先推荐方案 A**。

---

## 3. 目标引擎架构设计（多相机标准管线编排）

### 3.1 场景树与图层掩码（LayerMask）

复用 `source/Samples/Common/BarSceneGeometry.h`（与 `OITApp` 同源，无需重复建模代码）：

- `kOpaqueLayerMask`：酒吧房间、庭院、吧台、吧凳、吊灯、展柜木底座（`Queue = Geometry`）；
- `kBottleLayerMask`：51 只彩色玻璃酒瓶（`Material` 为 WBOIT Accum 双 MRT 材质，输出 `SV_Target0` 累积 + `SV_Target1` 透射率，关闭深度写入、`DepthFunc = kLessEqual`，独立混合：`RT0 = (One, One)`、`RT1 = (Zero, OneMinusSrcColor)`）；
- `kResolveLayerMask`：1 个全屏四边形网格（`Material` 为 WBOIT Resolve 材质，采样 `mWboitAccum` 与 `mWboitReveal`，无深度测试、混合 `(OneMinusSrcAlpha, SrcAlpha)` 叠加到主颜色缓冲）；
- `kGlassLayerMask`：彩色玻璃窗（DualSource 材质，无能力时降级）与 5 面展柜玻璃（`Material::setBlendConstant()` 动态淡出，复用 `OITApp` 成熟实现）。

### 3.2 四阶段标准 `Camera` 编排（全部共享同一巡游位姿）

所有离屏中间目标采用与窗口同尺寸的 `mSceneColorTex` + `mSceneDepthTex`，以及 `mWboitAccum (RGBA16F)` + `mWboitReveal (RGBA8)`：

| Camera | `order` | `cullingMask` | `RenderTarget` | `ClearFlags` | 职责 |
|---|---|---|---|---|---|
| **`OpaqueCamera`** | `10` | `kOpaqueLayerMask` | `mSceneTarget(mSceneColorTex, mSceneDepthTex)` | `kSolidColor` (`kClearColor`) | 渲染酒吧不透明场景并写入共享深度 `mSceneDepthTex` |
| **`WboitCamera`** | `20` | `kBottleLayerMask` | `mWboitTarget({mWboitAccum, mWboitReveal}, mSceneDepthTex)` | 模式 1~3：`kColorOnly`（走 `Camera::setAttachmentClearColors`）；<br>模式 4：`kNothing`（`onPreRender` 调 `mWboitTarget->clearColor` + `clearColorRect`） | 以共享深度做深度测试，向双附件 MRT 写入 51 只彩色酒瓶 WBOIT 数据 |
| **`GlassAndResolveCamera`** | `30` | `kResolveLayerMask \| kGlassLayerMask` | `mSceneTarget(mSceneColorTex, mSceneDepthTex)` | `kNothing` | 1) Queue=`Geometry` 画全屏 WBOIT Resolve 四边形叠加酒瓶到 `mSceneColorTex`；<br>2) Queue=`Transparent` 按距离排序画彩色玻璃窗（DualSource）与展柜玻璃（`BlendConstant`） |
| **`PresentCamera`（主窗口相机）** | `40` | `kPresentQuadLayerMask` | `WindowRT`（同时挂载 `RmlCanvas` HUD） | `kSolidColor` | 画全屏显示 `mSceneColorTex`（或将 `OpaqueCamera` 改为直接利用主窗口相机的 `mSrcRenderTarget`？见下方注意事项） |

> **关键注意事项（为什么推荐显式 `mSceneColorTex` + `mSceneDepthTex` + `PresentCamera`）**：
> - `Camera::setupRenderTexture()` 为窗口相机自建的 `mSrcRenderTarget` 默认可能开启 4x MSAA（`T3DAgent.h:162` 窗口默认 MSAA 4x），而 WBOIT 2-RT 目标为 1x 单采样，不同采样数的颜色附件与深度附件不能拼入同一个 `RenderTarget`！
> - 因此显式创建 1x `mSceneColorTex`、`mSceneDepthTex`、`mWboitAccum`、`mWboitReveal`，能确保 `mSceneTarget` 与 `mWboitTarget` 的采样数、分辨率严格一致，并完全规避窗口 MSAA 与自定义 MRT 深度共享的冲突；窗口 Resize 时在 `Application::onWindowResized`（或每帧检测窗口宽高变化）同步重建这 4 张纹理即可。
> - `RmlCanvas` HUD 挂在 `PresentCamera`（`order = 40`，`RenderTarget = WindowRT`）上，继续由引擎 UI Overlay 阶段自动绘制到窗口。

### 3.3 相机位姿同步与 `clearColorRect` 投影

- 新增轻量 `ClearColorMRTTourBehaviour : public Behaviour`：
  - 处理键盘热键 `[1]/[2]/[3]/[4]/[G]/[P]` 与 Catmull-Rom 巡游；
  - 每帧 `onUpdate()` 中把相同的 `(mEye, mLookAt)` 同步调用 `lookAt(...)` 到 `OpaqueCamera`、`WboitCamera`、`GlassAndResolveCamera`（确保三台相机视图/投影矩阵完全一致）；
  - 每帧更新展柜玻璃 `Material::setBlendConstant(ColorRGBA(opacity, opacity, opacity, opacity))`；
  - 模式 `[1]~[3]` 时直接更新 `WboitCamera` 的 `setClearFlags(kColorOnly)` 与 `setAttachmentClearColors(...)` / `setClearColor(...)`；模式 `[4]` 时设 `kNothing` 并在 `WboitCamera` 的 `onPreRender` 回调中基于 `WboitCamera->getProjectionMatrix() * WboitCamera->getViewMatrix()` 计算 51 只酒瓶的屏幕包围盒并调用 `mWboitTarget->clearColor` / `clearColorRect`。

---

## 4. 分步迁移清单

1. **Core 侧小幅补齐（若采纳方案 A）**：
   - `T3DCamera.h`：`ClearFlags` 新增 `kColorOnly`；
   - `T3DForwardRenderPipeline.cpp:1056-1087`：支持 `kColorOnly` 清颜色不清深度。
2. **重构 `ClearColorMRTShaders.h/.cpp`**：
   - 参考 `OITShaders.cpp`，改用标准 `Shader` / `Technique` / `Pass(LightMode="ForwardBase")` 与引擎内置 `Tiny3DPerDraw` + `Tiny3DPerFrame`，彻底消除 `packMatrix` 与裸 `ShaderVariant`；
   - 为不透明酒吧、WBOIT Accum（含双 RT `IndependentBlendEnable = true`）、WBOIT Resolve（无深度、`(OneMinusSrcAlpha, SrcAlpha)`）、彩色玻璃窗（DualSource + 降级）、展柜玻璃（`BlendConstant`）、全屏 Present 分别构建标准 `Shader`。
   - 无 HLSL/GLSL 源码后端返回 `nullptr` 并安全降级（满足 §7.1 第 8 条）。
3. **重构 `ClearColorMRTApp.cpp` 与 `ClearColorMRTBehaviour.h/.cpp`**：
   - 用 `SampleBarScene::buildBarScene` 构建引擎 `Mesh` + `Geometry` + `AabbBound` 挂入场景树（可参考 `OITApp.cpp`）；
   - 建立 4 台标准 `Camera` 及 `mSceneTarget` / `mWboitTarget`；
   - 删除 `ClearColorMRTBehaviour.cpp` 中的 `#include "RHI/T3DRHIContext.h"`、`T3D_RENDER_STATE_MGR`、`T3D_RENDER_BUFFER_MGR`、`drawVB`、`render`、`renderBottlesWboit`、`onPostRender` 与 `ctx->blit`；
   - **完整保留** `ClearColorMRTApp.cpp` 中已有的 RmlUI 快捷键 HUD、CLI 启动参数（`--clear-mode` / `--pause` / `--hide-hud`）以及第 2 帧 23 项 Core 门面清屏与读回自检。

---

## 5. 验收清单

1. **静态检查**：
   - `source/Samples/ClearColorMRTApp/` 下全局搜索 `T3DRHIContext`、`getActiveRHIContext`、`T3D_RENDER_STATE_MGR`、`T3D_RENDER_BUFFER_MGR`，匹配数均为 `0`。
2. **自检验收（D3D11 + GL4 双后端）**：
   - 第 2 帧 23 项 Core 门面清屏与 GPU 读回自检维持 `23/23 PASS`（`mismatched = 0`）。
3. **视觉与交互验收（D3D11 + GL4 双后端）**：
   - 模式 `[1]`：51 只彩色酒瓶清透着色正常；
   - 模式 `[2]`（Alpha=1 故障对照）：酒瓶明显发黑，视觉对照清晰；
   - 模式 `[3]`（统一清 0 故障对照）：WBOIT Reveal=0 导致背景发黑，视觉对照清晰；
   - 模式 `[4]`（实时 `clearColorRect`）：全屏紫色雾幕中仅酒瓶投影包围矩形区域被精确擦除还原，D3D11 与 GL4 坐标方向一致无上下颠倒；
   - `[G]` / `[P]` / `[H]` 热键、RmlUI HUD 点击交互、展柜玻璃靠近淡出及彩色玻璃窗双源混合均工作正常。
