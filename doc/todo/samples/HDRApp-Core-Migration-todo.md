# `23-HDRApp` 回归引擎接口整改方案

> **登记日期**：2026-12-22
>
> **状态**：✅ 已完成（2026-12-24：阶段一能力查询清理与阶段二 Core Compute Stage / `TextureSubresource` / UAV / `T3D_GRAPHICS.dispatchCompute` 门面补齐及 `23-HDRApp` 迁移全部落地，D3D11 + OpenGL 4 双后端实机验收通过）
>
> **整改优先级**：
> - **阶段一（清理能力查询直调）**：P0，可立即实施（零 Core 改动）；
> - **阶段二（Compute Bloom 去 RHI 化）**：P2，依赖 [`../T3-3-Material-Pass-ComputeStage-Plan-todo.md`](../T3-3-Material-Pass-ComputeStage-Plan-todo.md) 落地并补充 `TextureSubresource` / UAV 调度门面。
>
> **定位**：`23-HDRApp`（G-01 HDR 格式能力查询与 ACES 色调映射 + G-05 Compute 逐级 Mip 写 Bloom 链）的场景渲染与像素着色器降级 Bloom 链已经完全由 `ForwardRenderPipeline` + `Material` + `CameraEffectBehaviour` + `drawFullscreen` 驱动，但存在两类 RHI 直调：
> 1. `HDRApp.cpp` 与 `HDRBloomTonemapBehaviour.cpp` 中 3 处仍通过 `T3D_AGENT.getActiveRHIContext()->getCapabilities()` 查询能力；
> 2. `HDRBloomTonemapBehaviour::dispatchKernel` / `runComputeChain` 直接使用 `RHIContext` 绑定 Compute Shader、逐 Mip 的 SRV/UAV、派发 `ctx->dispatch` 与 `ctx->uavBarrier`。
>
> 本文档分两阶段指导将 `23-HDRApp` 彻底迁回引擎接口。
>
> **关联文件**：
> - Sample：`source/Samples/23-HDRApp/HDRApp.cpp`、`HDRBloomTonemapBehaviour.h/.cpp`、`HDRBloomComputeSources.h/.cpp`
> - Core（阶段二）：`source/Core/Include/Material/T3DPass.h/.cpp`、`T3DPassInstance.h/.cpp`、`T3DShaderVariantInstance.h/.cpp`、`source/Core/Include/Resource/T3DMaterial.h/.cpp`
> - 关联文档：[`../T3-3-Material-Pass-ComputeStage-Plan-todo.md`](../T3-3-Material-Pass-ComputeStage-Plan-todo.md)、[`../RHI-D3D11-Modern-Engine-Gaps-todo.md`](../RHI-D3D11-Modern-Engine-Gaps-todo.md)（G-01、G-05）

---

## 1. 现状盘点（绕开引擎接口的具体位置）

| 编号 | 位置 | 当前写法 | 归类与根因 |
|---|---|---|---|
| **H1** | `HDRApp.cpp:31, 1024` | `#include "RHI/T3DRHIContext.h"`<br>`const RHICapabilities &caps = T3D_AGENT.getActiveRHIContext()->getCapabilities();` | 历史遗留：未改用既有门面 `T3D_AGENT.getRenderCapabilities()` |
| **H2** | `HDRBloomTonemapBehaviour.cpp:42, 179, 250-251` | `#include "RHI/T3DRHIContext.h"`<br>`T3D_AGENT.getActiveRHIContext()->getCapabilities()`（2 处） | 同上，可立即替换 |
| **H3** | `HDRBloomTonemapBehaviour.cpp:396-470` | `dispatchKernel()` 与 `runComputeChain()` 直接调用：<br>`ctx->setComputeShader`、`ctx->setCSPixelBuffers(0, srvs, srvSubs)`、`ctx->setCSUnorderedAccessBuffers(0, uavs, ..., uavSubs)`、`ctx->dispatch(...)`、`ctx->uavBarrier(uavs)` 以及手工清零 CS SRV/UAV/Shader 槽位 | 引擎 Core 层尚未落地 `Material` / `Pass` 的 Compute Stage 绑定与带子资源的 SRV/UAV 派发门面（见 `T3-3`） |
| **H4** | `HDRBloomComputeSources.cpp` | 通过 dummy `Shader` 构造孤立 `ShaderVariantPtr` | `Pass::addShaderVariant` 当前对 `SHADER_STAGE::kCompute` 返回 `T3D_ERR_NOT_IMPLEMENT`（`T3DPass.cpp:372`） |

---

## 2. 阶段一：清理能力查询直调（立即可落地，零 Core 改动）

1. **`HDRApp.cpp`**：
   - 删除第 31 行 `#include "RHI/T3DRHIContext.h"`；
   - 第 1024 行改为 `const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();`。
2. **`HDRBloomTonemapBehaviour.cpp`**：
   - 第 179 行改为 `const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();`；
   - 第 250~251 行删除 `RHIContext *ctx = T3D_AGENT.getActiveRHIContext();`，直接改为 `const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();`。
   - （注：`#include "RHI/T3DRHIContext.h"` 在阶段二完成前暂需保留以供 `dispatchKernel` 使用。）

---

## 3. 阶段二：Compute Bloom 回归引擎门面（Core 能力补齐 + Sample 迁移）

### 3.1 在 `T3-3` 基础上补齐 Compute 子资源与 UAV 门面

仅有 [`T3-3-Material-Pass-ComputeStage-Plan-todo.md`](../T3-3-Material-Pass-ComputeStage-Plan-todo.md) 规划的基础 `Pass::mComputeShaders` 与 `PassInstance::setTexture` 还不足以承接 G-05 的逐级 Mip 降/升采样 Bloom，因为 `HDRBloomTonemapBehaviour` 的核心需求是：**对同一张 6 级 Mip 纹理同时以 `mip(i-1)` 绑定为 CS SRV、以 `mip(i)` 绑定为 CS UAV，并在每次 `dispatch` 后执行 `uavBarrier` 与自动解绑，防止 D3D11 SRV/UAV 绑定冲突**。

因此在落地 `T3-3` 时，建议在 Core 同步补齐以下 4 项引擎级能力：

1. **`Pass` / `PassInstance` 支持 `SHADER_STAGE::kCompute`（按 `T3-3` 实施）**：
   - `Pass::addShaderVariant`、`compile`、`reflect`、`removeShaderVariant`、`onPostLoad` 全面支持 `mComputeShaders`；
   - `PassInstance` 新增 `mCurrentCS`、`getCurrentComputeShader()` 及参数转发。
2. **`ShaderVariantInstance` / `Material` 支持带 `TextureSubresource` 的只读纹理（SRV）绑定**：
   - 新增重载：
     ```cpp
     void Material::setTexture(const String &name, const UUID &texUUID, const TextureSubresource &subresource);
     void Material::setTexture(const String &name, Texture *texture, const TextureSubresource &subresource);
     ```
   - `ShaderVariantInstance` 并行维护 `TextureSubresources mPixelBufferSubresources`，在 `PassInstance::bind` 下发 `set*PixelBuffers` 时透传给 RHI（未指定子资源时保持默认 `TextureSubresource()`，100% 向后兼容现有调用）。
3. **`ShaderVariantInstance` / `Material` 支持可写纹理/缓冲（UAV）绑定**：
   - 依据 Compute Shader 反射出的 UAV 参数槽位（`u0`, `u1`, ...），在 `Material` / `PassInstance` / `ShaderVariantInstance` 新增：
     ```cpp
     void Material::setRWTexture(const String &name, Texture *texture,
         const TextureSubresource &subresource = TextureSubresource());
     void Material::setRWBuffer(const String &name, RenderBuffer *buffer, uint32_t initialCount = UINT32_MAX);
     ```
4. **新增引擎级 Compute 派发门面（归属 `ForwardRenderPipeline` 或 `Material` / `ComputeDispatcher`）**：
   - 对标 `ForwardRenderPipeline::drawFullscreen(ctx, material, src, dst)`，提供：
     ```cpp
     /// 按材质当前 Technique 的 Compute Pass 绑定 CB/SRV/Sampler/UAV 并派发线程组；
     /// 若 dispatchByPixels 为 true，内部自动读取 kernel->getThreadGroupSize(gx, gy, gz) 计算 ceil(w/gx, h/gy, d/gz)；
     /// 派发完成后自动执行 uavBarrier 并解绑本次占用的 CS UAV / SRV / Shader，彻底规避跨 Pass 读写冲突。
     TResult ForwardRenderPipeline::dispatchCompute(RHIContext *ctx, Material *material,
         uint32_t widthOrGroupsX, uint32_t heightOrGroupsY, uint32_t depthOrGroupsZ = 1,
         bool sizeInPixels = true);
     ```
   - 这样上层既无需手动算 `(w + gx - 1) / gx`，也无需手写 `uavBarrier` 和易漏的解绑样板代码！

### 3.2 `23-HDRApp` Sample 侧迁移步骤

1. **改造 `HDRBloomComputeSources.h/.cpp`**：
   - 删除 dummy `Shader` 绕行写法；
   - 改为构造标准 `Shader -> Technique -> Pass`（内含 `SHADER_STAGE::kCompute` 的 `ShaderVariant`），返回 `ShaderPtr`；
   - 若未来打通 `scc` `#pragma compute`（`T3-3 §2.3`），可直接将 `assets/samples/shaders/HDRBloom{Downsample,Upsample}.cshader` 编入嵌入表或 `.tshader` 资产，实现多后端（含 Vulkan SPIR-V）支持。
2. **改造 `HDRBloomTonemapBehaviour.h/.cpp`**：
   - 用 `mDownsampleComputeMat` 与 `mUpsampleComputeMat`（标准 `MaterialPtr`）替代 `mDownsampleKernel` / `mUpsampleKernel` 与 `mKernelShaders[2]`；
   - 删除 `dispatchKernel(RHIContext *ctx, ...)` 函数和 `#include "RHI/T3DRHIContext.h"`；
   - `runComputeChain(RHIContext *ctx)` 简化为纯引擎门面调用：
     ```cpp
     ForwardRenderPipeline &pipeline = static_cast<ForwardRenderPipeline &>(T3D_RENDER_PIPELINE);
     for (uint32_t i = 1; i < mLevelCount; ++i)
     {
         const uint32_t w = TextureSubresource::getMipSize(mDownChain->getWidth(), i);
         const uint32_t h = TextureSubresource::getMipSize(mDownChain->getHeight(), i);
         mDownsampleComputeMat->setTexture("_SrcTex", mDownChain, TextureSubresource::mip(i - 1));
         mDownsampleComputeMat->setRWTexture("_DstTex", mDownChain, TextureSubresource::mip(i));
         pipeline.dispatchCompute(ctx, mDownsampleComputeMat, w, h, 1, /*sizeInPixels=*/true);
     }
     for (int32_t i = static_cast<int32_t>(mLevelCount) - 2; i >= 0; --i)
     {
         const uint32_t w = TextureSubresource::getMipSize(mUpChain->getWidth(), i);
         const uint32_t h = TextureSubresource::getMipSize(mUpChain->getHeight(), i);
         const bool coarsest = (i == static_cast<int32_t>(mLevelCount) - 2);
         mUpsampleComputeMat->setTexture("_SrcTex", mDownChain, TextureSubresource::mip(i));
         mUpsampleComputeMat->setTexture("_CoarseTex", coarsest ? mDownChain : mUpChain, TextureSubresource::mip(i + 1));
         mUpsampleComputeMat->setRWTexture("_DstTex", mUpChain, TextureSubresource::mip(i));
         pipeline.dispatchCompute(ctx, mUpsampleComputeMat, w, h, 1, /*sizeInPixels=*/true);
     }
     ```
   - 保留当 `!caps.supportsCompute` / `!caps.supportsTextureSubresourceViews` / 格式不支持 UAV 时的自动回退到像素着色器 Bloom 链逻辑。

---

## 4. 验收清单

1. **阶段一验收**：
   - [x] `source/Samples/23-HDRApp/` 中 `getActiveRHIContext` 匹配数为 `0`；
   - [x] `HDRApp.cpp` 不再包含 `RHI/T3DRHIContext.h`。
2. **阶段二验收**：
   - [x] `source/Samples/23-HDRApp/` 下全局搜索 `T3DRHIContext`、`getActiveRHIContext`、`setComputeShader`、`setCSUnorderedAccessBuffers`、`uavBarrier`、`->dispatch(`，匹配数均为 `0`；
   - [x] Compute 派发门面落地为 `Graphics::dispatchCompute(Material *, widthOrGroupsX, heightOrGroupsY, depthOrGroupsZ, sizeInPixels)`（经 `T3D_GRAPHICS.dispatchCompute` 调用，底层委托 `PassInstance::dispatch`），与既有 `T3D_GRAPHICS.blit` 风格完全一致；
   - [x] `T3DCore`、`T3DCoreEditor`、`23-HDRApp`、`ShaderCrossCompiler`、`BundleBuilder` 全部 Debug x64 编译通过，RTTR `Pass::ComputeShaders` 反射代码已生成；
   - [x] D3D11 与 OpenGL 4 双后端实机运行验证通过：均打印 `HDRBloomTonemap : 6 bloom mips in E_PF_R16G16B16A16_FLOAT for a 1280x720 source, downsample / upsample run as compute.`，霓虹灯光晕与 ACES 色调映射画面一致，无 D3D11 Debug Layer SRV/UAV Hazard 警告、无 Compute/UAV GL 错误、退出无泄漏；
   - [x] 保留不支持 Compute / Subresource View / 格式不支持 UAV 时向像素着色器 Bloom 链（`T3D_GRAPHICS.blit`）的自动回退路径。
