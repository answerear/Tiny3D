# `24-SRGBApp` 回归引擎接口整改方案

> **登记日期**：2026-12-22
>
> **状态**：✅ 已完成（2026-12-22，零 Core 改动清理 RHI 直调 + 后续按 [`../Graphics-Blit-And-CameraEffect-Facade-Design-todo.md`](../Graphics-Blit-And-CameraEffect-Facade-Design-todo.md) 迁移至 `T3D_GRAPHICS.blit` 并彻底解耦 `ForwardRenderPipeline` 与 `RHIContext *`；静态检查 0 命中，D3D11 8/8 PASS + GL4 7 PASS / 1 SKIP / 0 FAIL）
>
> **整改优先级**：P0（引擎能力已 100% 完备，仅替换 3 处能力查询并移除 RHI 头文件）
>
> **定位**：`24-SRGBApp`（G-02 sRGB 纹理解码、RT 编码与线性空间过滤可视化验证 Sample）的绘制链路已经完全运行在 `CameraEffectBehaviour::onRenderImage` + `ForwardRenderPipeline::drawFullscreen` + `Material` + `Texture::map/unmap` 之上，但其在创建早于 `Agent::getRenderCapabilities()` 门面引入之时，导致 `SRGBTestBehaviour.cpp` 中仍保留了 **3 处 `T3D_AGENT.getActiveRHIContext()` 直调**及 `#include "RHI/T3DRHIContext.h"`。本文档指导将其清理为纯引擎 Core 门面调用。
>
> **关联文件**：
> - Sample：`source/Samples/24-SRGBApp/SRGBTestBehaviour.h`、`source/Samples/24-SRGBApp/SRGBTestBehaviour.cpp`、`source/Samples/24-SRGBApp/SRGBApp.cpp`
> - Core（既有接口）：`source/Core/Include/Kernel/T3DAgent.h`（`getRenderCapabilities()`）、`source/Core/Include/Render/T3DForwardRenderPipeline.h`（`drawFullscreen()`）
> - 关联文档：[`../RHI-D3D11-Modern-Engine-Gaps-todo.md`](../RHI-D3D11-Modern-Engine-Gaps-todo.md)（G-02、§7.1）

---

## 1. 现状盘点（绕开引擎接口的具体位置）

| 编号 | 位置 | 当前写法 | 对应既有引擎门面 |
|---|---|---|---|
| **S1** | `SRGBTestBehaviour.cpp:41` | `#include "RHI/T3DRHIContext.h"` | 移除（仅保留只读能力结构体 `#include "RHI/T3DRHICapabilities.h"` 或经 `T3DAgent.h` 间接引入） |
| **S2** | `SRGBTestBehaviour.cpp:240` | `const RHICapabilities &caps = T3D_AGENT.getActiveRHIContext()->getCapabilities();` | 替换为 `const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();`（内置空上下文判空保护，不会解引用空指针） |
| **S3** | `SRGBTestBehaviour.cpp:287` | `const RHICapabilities &caps = T3D_AGENT.getActiveRHIContext()->getCapabilities();` | 同上，替换为 `T3D_AGENT.getRenderCapabilities()` |
| **S4** | `SRGBTestBehaviour.cpp:583-584` | `RHIContext *ctx = T3D_AGENT.getActiveRHIContext();`<br>`if (ctx == nullptr \|\| !ctx->getCapabilities().supportsReadback)` | 替换为 `if (!T3D_AGENT.getRenderCapabilities().supportsReadback)` |

> **关于 `onRenderImage(RHIContext *ctx, ...)` 参数**：`CameraEffectBehaviour::onRenderImage` 虚函数签名包含 `RHIContext *ctx`，`SRGBTestBehaviour::onRenderImage` 中仅将其透传给引擎管线方法 `ForwardRenderPipeline::drawFullscreen(ctx, ...)` 与基类门面 `CameraEffectBehaviour::blitCopy(ctx, src, dst)`，未主动调用任何 `ctx->...` 方法，属于合法的引擎后处理回调用法。

---

## 2. Core 引擎层前置检查

- **Core 改动需求**：**无**。`T3D_AGENT.getRenderCapabilities()`（`T3DAgent.h:300`）、`Texture::map/unmap`、`ForwardRenderPipeline::drawFullscreen`、`CameraEffectBehaviour::blitCopy` 均已就绪。

---

## 3. Sample 侧具体重构步骤

### Step 1：替换 3 处 `getActiveRHIContext()` 调用

1. 修改 `SRGBTestBehaviour::buildTexture`（第 240 行）：
   ```cpp
   const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();
   ```
2. 修改 `SRGBTestBehaviour::buildTarget`（第 287 行）：
   ```cpp
   const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();
   ```
3. 修改 `SRGBTestBehaviour::requestReadback`（第 583~589 行）：
   ```cpp
   if (!T3D_AGENT.getRenderCapabilities().supportsReadback)
   {
       T3D_LOG_WARNING(LOG_TAG_APP, "SRGBApp : readback is not supported by this renderer, only the chart can be checked.");
       mVerified = true;
       return;
   }
   ```

### Step 2：移除冗余 RHI 头文件

1. 从 `SRGBTestBehaviour.cpp:41` 删除 `#include "RHI/T3DRHIContext.h"`。
2. 确认无任何其它文件引入 `T3DRHIContext.h` 或调用 `getActiveRHIContext()`。

### Step 3（顺带核对）：多后端安全降级一致性

- 检查 `SRGBTestBehaviour::onAwake()` 在当前渲染后端无内嵌 Shader 源码时，`mReady == false` 后 `onRenderImage()` 已走 `blitCopy(ctx, src, dst)` 安全降级并打 `WARNING`，不发生崩溃或空指针解引用。

---

## 4. 验收清单

1. **静态检查**：
   - 在 `source/Samples/24-SRGBApp/` 下搜索 `T3DRHIContext`、`getActiveRHIContext`、`T3D_RENDER_STATE_MGR`，匹配数均为 `0`。
2. **功能与读回验收（D3D11 + GL4 双后端）**：
   - D3D11：第 3 帧 8 项 sRGB 读回检查全部 `PASS`；
   - GL4：7 项 `PASS`、sRGB UAV 项按能力表正常 `SKIP`，`FAIL = 0`。
3. **视觉验收**：
   - 四行测试图（灰阶与八色条 UNORM/RGBA_SRGB/BGRA_SRGB 无缝衔接、暗部渐变平滑对比、1 像素棋盘格 sRGB 双线性平均亮度一致）与整改前完全一致。
