# `33-ReversedZApp` 回归引擎接口整改方案

> **登记日期**：2026-12-22
>
> **状态**：✅ 已完成（2026-12-22，方案 A 零 Core 改动，D3D11 + GL4 双后端 9/9 PASS）
>
> **整改优先级**：P0（引擎能力已完备，改动极小、风险最低）
>
> **定位**：`33-ReversedZApp`（G-18 Reversed-Z 对比可视化 Sample）主渲染路径已经通过 `Camera::setUseReversedZ()` + `ForwardRenderPipeline` + `RenderTarget` + `RenderTexture` + `Skybox` + `DirectionalLight` 驱动，但代码审查发现其仍保留了 **2 处 `T3D_AGENT.getActiveRHIContext()` 直调**、**1 处未使用的后端分支死变量**，且 **C06 视锥平面自检绕过了引擎的 `FrustumBound` 组件**。本文档指导将其彻底收敛至纯引擎 Core 接口。
>
> **关联文件**：
> - Sample：`source/Samples/33-ReversedZApp/ReversedZApp.h`、`source/Samples/33-ReversedZApp/ReversedZApp.cpp`、`source/Samples/33-ReversedZApp/ReversedZBehaviour.h`
> - Core（可选只读门面）：`source/Core/Include/RHI/T3DRHICapabilities.h`、`source/Core/Include/Component/T3DCamera.h`、`source/Core/Include/Bound/T3DFrustumBound.h`、`source/Core/Source/Bound/T3DFrustumBound.cpp`
> - 关联文档：[`../RHI-D3D11-Modern-Engine-Gaps-todo.md`](../RHI-D3D11-Modern-Engine-Gaps-todo.md)（G-18、§7.1）

---

## 1. 现状盘点（绕开引擎接口的具体位置）

| 编号 | 位置 | 当前写法 | 问题说明 |
|---|---|---|---|
| **R1** | `ReversedZApp.cpp:872, 877` | `RHIContextPtr ctx = T3D_AGENT.getActiveRHIContext();`<br>`const bool zeroToOne = (ctx != nullptr && ctx->usesZeroToOneDepth());` | 在 `runSelfChecks()` 的 `C01_RHI_Capabilities` 中直接获取 `RHIContext` 并调用底层方法，与 `ReversedZBehaviour.h:40` 及设计文档宣称的「零直调 `RHIContext`」矛盾 |
| **R2** | `ReversedZApp.cpp:1170, 1180` | `RHIContextPtr ctx = T3D_AGENT.getActiveRHIContext();`<br>`(ctx != nullptr && ctx->usesZeroToOneDepth())` | 在 `applicationDidFinishLaunching()` 的启动日志中再次直调 `RHIContext` |
| **R3** | `ReversedZApp.h:112`<br>`ReversedZApp.cpp:1171-1174` | `RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();`<br>`mIsGLBackend = (renderer != nullptr && ...);` | 查询 RHI 渲染器名称写入成员 `mIsGLBackend`，但全 Sample 没有任何读取点（历史残留死代码） |
| **R4** | `ReversedZApp.cpp:983-1051` | `C06_FrustumPlanes_Consistency` 中手写 lambda `extractPlanes` 计算 6 个裁剪平面 | 虽在相机上挂载了 `FrustumBound` 组件，但自检逻辑完全没有调用 `FrustumBound` 验证 `T3DFrustumBound.cpp` 的真实实现，而是自己在 Sample 中重写了一套 Gribb-Hartmann 公式 |

> **注**：`ReversedZShaders.cpp:34, 755` 引入 `RHI/T3DRHIRenderer.h` 查询后端语言以选择内嵌 HLSL/GLSL 源码，属于全仓库内嵌 Shader Sample 的共性折中（不涉及绘制期 `RHIContext` 调用），不在本次单 Sample 强制剥离范围。

---

## 2. Core 引擎层前置检查（极小改动或零改动）

### 2.1 `usesZeroToOneDepth` 能力查询收敛

引擎层已有以下两个门面：
- `T3D_AGENT.getRenderCapabilities().supportsReversedZ`（`T3DRHICapabilities.h`）
- `Camera::isProjectionDepthZeroToOne()` / `Camera::isReversedZActive()`（`T3DCamera.h:250-254`）

整改时二选一即可：
- **方案 A（零 Core 改动，推荐）**：
  - `C01_RHI_Capabilities` 改为校验 `T3D_AGENT.getRenderCapabilities().supportsReversedZ` 以及 `mMainCamera->isProjectionDepthZeroToOne()`、`mMainCamera->isReversedZActive()`（这直接验证了「后端能力位 → `Camera` 投影深度契约」的真实链路）；
  - 启动日志改为仅输出 `supportsReversedZ` 与 `mMainCamera->isReversedZActive()`，彻底移除 `T3D_AGENT.getActiveRHIContext()`。
- **方案 B（若希望在能力表层面保留 `[0, 1]` 裁剪深度只读字段）**：
  - 在 `RHICapabilities`（`T3DRHICapabilities.h`）新增 `bool usesZeroToOneClipDepth {false};`，在各后端 `fillCapabilities()` 中同步置位；
  - Sample 通过 `T3D_AGENT.getRenderCapabilities().usesZeroToOneClipDepth` 读取，无需触碰 `RHIContext`。

### 2.2 `FrustumBound` 现有引擎接口核对（零 Core 改动）

`T3DFrustumBound.h:70-76` 已提供完整只读与同步接口：
- `void FrustumBound::syncFromCamera()`：强制从宿主 `Camera` 与 `Transform3D` 同步 6 个裁剪平面；
- `const Frustum &FrustumBound::getFrustum() const`：惰性更新并返回 `Frustum`；
- `bool Bound::test(const Bound *other) const`（配合临时 `AabbBound` 或直接使用 `Frustum::getFace(Face)` 对测试点/微小球体做 `IntrFrustumSphere` / `Plane::distanceToPoint` 判定）。

**结论**：Core 层**无需**为 `C06` 新增任何接口。

---

## 3. Sample 侧具体重构步骤

### Step 1：清除 `ReversedZApp.h` 与 `ReversedZApp.cpp` 中的 `RHIContext` 直调与死代码

1. 删除 `ReversedZApp.h:112` 的死成员 `bool mIsGLBackend {false};`。
2. 在 `ReversedZApp.cpp:1170-1180`（`applicationDidFinishLaunching`）：
   - 删除 `RHIContextPtr ctx = T3D_AGENT.getActiveRHIContext();` 与 `mIsGLBackend` 赋值；
   - 启动日志仅通过 `T3D_AGENT.getRenderCapabilities().supportsReversedZ` 输出（若需打印渲染器名，可保留只读信息或交给引擎自身启动日志）。
3. 在 `ReversedZApp.cpp:872-882`（`C01_RHI_Capabilities`）：
   - 删除 `RHIContextPtr ctx = T3D_AGENT.getActiveRHIContext();`；
   - 改用 `const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();` 与 `mMainCamera->isProjectionDepthZeroToOne()` / `mMainCamera->isReversedZActive()` 完成能力位与相机深度契约校验。

### Step 2：将 `C06_FrustumPlanes_Consistency` 迁移到真实引擎 `FrustumBound` 组件

1. 在 `ReversedZApp.cpp:983-1051` 中，删除局部手写的 `makePlane` 与 `extractPlanes` lambda。
2. 从 `mVerifyRevCam->getGameObject()` 和 `mVerifyStdCam->getGameObject()` 分别取出真实挂载的 `FrustumBound` 组件：
   ```cpp
   FrustumBound *revBound = mVerifyRevCam->getGameObject()->getComponent<FrustumBound>();
   FrustumBound *stdBound = mVerifyStdCam->getGameObject()->getComponent<FrustumBound>();
   ```
3. 调用 `revBound->syncFromCamera()` 与 `stdBound->syncFromCamera()`，再读取 `revBound->getFrustum()` 与 `stdBound->getFrustum()` 的 6 个平面（或对每个测试点构造极小半径 `Sphere(s.pt, Real(1e-3f))` / `Aabb` 并用 `IntrFrustumSphere` / `Frustum` 判定），验证：
   - 7 个测试点（近处 `-1m`、中距 `-3500m`、极远 `-49000m`、近平面外 `-0.01m`、远平面外 `-55000m`、左右视锥外 `±500m`）在 Reversed-Z 与 Standard-Z 两个真实 `FrustumBound` 组件上返回与期望完全一致的可见性结果。

### Step 3：确认头文件与注释一致性

- 确认 `ReversedZApp.h`、`ReversedZApp.cpp`、`ReversedZBehaviour.h`、`ReversedZBehaviour.cpp` 中均无 `#include "RHI/T3DRHIContext.h"` 及 `getActiveRHIContext`。

---

## 4. 验收清单

1. **静态检查**：
   - 在 `source/Samples/33-ReversedZApp/` 下全局搜索 `T3DRHIContext`、`getActiveRHIContext`、`T3D_RENDER_STATE_MGR`、`mIsGLBackend`，匹配数均为 `0`。
2. **功能与日志验收（D3D11 + GL4 双后端）**：
   - 全部 9 项自检 `C01`～`C09` 均输出 `PASS`（`FAIL=0, SKIP=0`）；
   - 故意破坏 `T3DFrustumBound.cpp` 的 Reversed-Z 近/远平面分支时，`C06_FrustumPlanes_Consistency` 必须能立刻抓出 `FAIL`（证明测试真实覆盖了引擎代码而非自测 lambda）。
3. **视觉验收**：
   - 观测站左屏（Standard-Z D24）3.5 km 空港跑道与摩天大楼幕墙明显 Z-fighting，右屏（Reversed-Z D32F）稳定无闪烁；主场景高空漫游、大气天空盒与太阳方向光阴影正常。
