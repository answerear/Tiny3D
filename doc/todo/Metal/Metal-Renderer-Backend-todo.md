# macOS Metal 渲染后端现状审计与对齐 D3D11 缺口方案

> **最近全面审计日期**：2026-12-21（基于当前主干真实代码逐项核验，替代 2026-08 初版基线）
>
> 本文档以当前 **Direct3D 11 后端**（已落地全部 RHI 接口及 G-01～G-13、G-15～G-17 现代引擎能力）为对照标杆，逐一审计 `MetalContext` 及其配套工具链、构建脚本与资产现状，给出 macOS Metal 后端追平 D3D11 的完整缺口清单与分阶段实施方案。
>
> - **RHI 接口与能力定义**：`source/Core/Include/RHI/T3DRHIContext.h`、`source/Core/Include/RHI/T3DRHICapabilities.h`
> - **D3D11 标杆参考**：`source/Plugins/Renderer/Direct3D11/Base/Source/T3DD3D11ContextBase.cpp`、`source/Plugins/Renderer/Direct3D11/Window/Include/T3DD3D11Context.h`、`source/Plugins/Renderer/Direct3D11/Window/Source/T3DD3D11Context.cpp`
> - **Metal 实现目录**：`source/Plugins/Renderer/Metal/`（核心在 `Include/T3DMetalContext.h`、`Source/T3DMetalContext.mm`、`Source/T3DMetalWindow.mm`、`Source/T3DMetalMapping.mm`）
> - **跨编译工具链**：`source/Tools/HLSLCross/Source/T3DSpirvCrossDriver.cpp`、`source/Tools/ShaderCrossCompiler/Source/T3DShaderCompiler.cpp`、`source/Tools/ShaderCrossCompiler/Source/T3DShaderCrossApp.cpp`
>
> 本文所有 `T3DMetalContext.mm:NNN` 形式的行号，均指 **2026-12-21** 代码快照中的准确位置。

---

## 0. 现状基线与 2026-12 审计总览

### 0.1 量化对齐度结论（对照 D3D11 标杆）

当前 `RHIContext` 含 **100+ 虚接口**（其中纯虚接口约 80 个，带默认实现的虚接口含热路径重载、resize、PS UAV、UAV 清除、调试标注、GPU 查询、条件渲染、`clearColorRect`、设备丢失检测等）。D3D11 后端已实现除按设计为空的 7 个接口外的全部能力（含 Compute / UAV / StructuredBuffer / Indirect / Readback / Query / 多线程 RHI）。

**macOS Metal 后端当前综合完成度约为 30%～35%（缺口约 65%～70%）**：

| 能力域 | D3D11 现状 | macOS Metal 现状 | 缺口等级 |
|---|---|---|---|
| **基础图形管线（出图/材质/阴影/Blit）** | ✅ 完整可用 | ⚡ 骨架存在但有 **9 类 P0 阻塞缺陷（含 ARC 必崩 Bug）**，无法正常跑通材质与阴影 | **P0 阻塞** |
| **纹理完整上传 / Mip / 子资源视图 / Resize** | ✅ 全维度+数组+Cube+Mip+Resize | ❌ 1D/3D/Cube 不传数据；拒数组/Cube/多Mip RT；`generateMips` / `resizeRender*` / SRV 子资源均缺失 | **P1 核心** |
| **只读深度模板（软粒子/贴花）** | ✅ `supportsReadOnlyDepthStencil` | ❌ 能力位 `false`，`setRenderTarget` 直接拒绝 | **P1 核心** |
| **Compute + UAV + StructuredBuffer + Indirect** | ✅ CS/PS UAV、3类SB、Counter、Indirect、ClearUAV | ❌ **15 个接口全部为 `T3D_RHI_UNSUPPORTED` 或未重写** | **P1 现代能力** |
| **GPU 读回（`map` / `unmap`）** | ✅ 缓冲+全维度纹理+Staging池 | ❌ 全部 `T3D_RHI_UNSUPPORTED` | **P1 现代能力** |
| **GPU 查询与条件渲染（G-07）** | ✅ 4 类 Query + `setPredication` | ❌ 全部能力位 `false`，未重写 | **P1/P2** |
| **多线程 RHI 异步命令队列** | ✅ 97 处 `ENQUEUE_UNIQUE_COMMAND` | ❌ **0 处**，全部在调用线程同步直调 | **P1 架构差异** |
| **离线编译、反射、Editor/Console、资产** | ✅ D3DCompile/Reflect + Editor + Console | ❌ 无运行时反射、无 Console、Editor CMake 损坏、无 MSL Sample/内置变体 | **P0/P1 工程** |
| **API 固有差异（GS / Tessellation / ClearRect）** | ✅ 全支持 | 🔇 Metal **无 GS**；HS/DS 模型不同；无原生 `ClearView` | **架构边界** |

### 0.2 相对 2026-08 初版文档的关键变更与纠偏

本次按真实源码复核，识别出三类必须显式登记的变化：

1. **近期已顺带补进 Metal 骨架的能力（不再是初版所述的空白）**：
   - 像素格式映射与 `GetMetalFormatSupport` 能力表（浮点、R/RG、整数、sRGB、macOS BC1–BC7 均已接入，对应 G-01 / G-02）；
   - 基础 MRT 绑定与独立混合（`currentColors[T3D_MAX_RENDER_TARGET]`、`setRenderTarget`、`ensureEncoder`、`bindCurrentPipeline` 已改为多附件循环）；
   - `clearColor(ColorRGBA)` / `clearColor(attachmentIndex, ColorRGBA)` / `clearColor(ColorArray)` / `clearStencil`（对应 G-16）；
   - `setBlendConstant` 与双源混合因子映射（`supportsDualSourceBlend = true`，对应 G-10）；
   - 硬件实例化绘制 `renderIndexedInstanced` / `renderInstanced` + `MTLVertexStepFunctionPerInstance`（`supportsInstancing = supportsBaseInstance = true`）；
   - `set{VS,PS}ConstantBuffers` 的偏移绑定参数校验与 `offset` 透传（`supportsConstantBufferOffset = true`，对齐 256，对应 G-13）；
   - `updateTexture`（1D/2D/3D `replaceRegion`，已接入 `checkUpdateTexture`，对应 G-15）；
   - 调试标注（`beginDebugGroup` / `endDebugGroup` / `setDebugMarker` / `setDebugName`，对应 G-08）；
   - 设备丢失异步检测上报（`MTLCommandBufferStatusError` 的 `addCompletedHandler` + `CallbackGuard`，对应 G-17）；
   - `ShaderCrossCompiler` 已改用自研 `HLSLCross`（DXC + SPIRV-Cross），且 `T3DShaderCompiler.cpp:690-693` 已修复裸 `msl` 静默回落 HLSL 的问题（原 P0-14 已解决）。
2. **新发现的致命缺陷（旧文档未记录）**：
   - **ARC 悬垂指针 Use-After-Free（P0-0）**：`Metal/Runtime/CMakeLists.txt:66` 开启了 `-fobjc-arc`，而 `createMTLBuffer`（`T3DMetalContext.mm:449-469`）与 `compileMSLFunction`（`:849-904`）把局部 `id<MTLBuffer>` / `id<MTLFunction>` 以 `(__bridge void *)` 跨函数返回，函数返回瞬间 ARC 即释放对象，调用方再 `CFRetain` 必然崩溃。
   - **HLSLCross MSL 绑定号连续重排**：`source/Tools/HLSLCross/Source/T3DSpirvCrossDriver.cpp:289-304` 在生成 MSL 时会把 `separate_images` 和 `separate_samplers` 从 0 开始连续重写 `DecorationBinding`，未必等于 HLSL 原始 `t#`/`s#` 寄存器号。
   - **多线程 RHI 缺失**：D3D11/GL4/GLES3 均通过 `ENQUEUE_UNIQUE_COMMAND` 走 `RHIThread`，而 Metal 为 0 处。
3. **对旧文档错误结论的纠偏**：
   - **原 P0-6（override `getDepthRemapMatrix()`）是错误的**：`T3DMetalContext.mm:421-433` 与 `T3DD3D11ContextBase.cpp:49-60` 完全同构，都在 `setViewProjectionTransform` 中将投影矩阵乘以 `conversionMat`（把 Z 从 `[-1, 1]` 映射到 `[0, 1]`）。`T3DForwardRenderPipeline.cpp:810-813` 明确约定：投影矩阵已内含 Z remap 时，`getDepthRemapMatrix()` **必须返回单位矩阵**（只有保持原生 `[-1, 1]` 的 GL4/GLES3 才 override）。若在 Metal 上 override，会导致光空间 Z 被 remap 两次，阴影彻底错乱。

### 0.3 Metal 插件文件清单（2026-12-21，共 23 文件 / 5309 行）

| 文件 | 行数 | 说明 |
|---|---:|---|
| `Include/T3DMetalPrerequisites.h` | 94 | 导出宏、前向声明、智能指针 typedef |
| `Include/T3DMetalContext.h` | 669 | `MetalContext : RHIContext`，声明全部纯虚与部分可选 override |
| `Include/T3DMetalRenderer.h` | 60 | `MetalRenderer : RHIRenderer, Singleton<MetalRenderer>` |
| `Include/T3DMetalPlugin.h` | 59 | `MetalPlugin : Plugin`，持有 `RHIRendererPtr` |
| `Include/T3DMetalWindow.h` | 73 | `MetalWindow : RHIRenderWindow`，`CAMetalLayer` / drawable |
| `Include/T3DMetalRenderBuffer.h` | 185 | VB / IB / CB / PixelBuffer1D-2D-3D-Cubemap 包装（缺 StructuredBuffer） |
| `Include/T3DMetalRenderState.h` | 117 | Blend / Rasterizer / DepthStencil / Sampler 包装 |
| `Include/T3DMetalShader.h` | 106 | VS / PS / HS / DS / GS / CS 子类 |
| `Include/T3DMetalMapping.h` | 61 | 引擎枚举到 Metal 枚举的映射声明 |
| `Include/T3DMetalNative.h` | 63 | `CFRetain` / `CFRelease` 生命周期辅助 |
| `Include/T3DMetalError.h` | 48 | `T3D_ERR_METAL_*` 错误码 |
| `Source/T3DMetalContext.mm` | 2495 | **核心**：设备、队列、encoder、PSO、draw、blit、debug、device lost |
| `Source/T3DMetalWindow.mm` | 207 | `CAMetalLayer` 挂载、`nextDrawable`、`resize` |
| `Source/T3DMetalMapping.mm` | 274 | 像素格式（含浮点/sRGB/BC）/ 顶点 / 状态 / 混合映射 |
| `Source/T3DMetalRenderBuffer.cpp` | 209 | RHI 缓冲/纹理对象封装与 `CFRelease` |
| `Source/T3DMetalRenderState.cpp` | 99 | 状态对象；Blend / Rasterizer 只存 desc |
| `Source/T3DMetalShader.cpp` | 71 | RHIShader 工厂 |
| `Source/T3DMetalRenderer.cpp` | 96 | 创建 `MetalContext`；`destroy` / `getEditorInfo` 空实现 |
| `Source/T3DMetalPlugin.cpp` | 110 | install / uninstall 注册 `RHIRenderer` |
| `Source/T3DMetalPluginDLL.cpp` | 50 | `dllStartPlugin` / `dllStopPlugin` |
| `CMakeLists.txt` | 8 | 仅 `add_subdirectory(Runtime)`，未挂接 `Editor` |
| `Runtime/CMakeLists.txt` | 82 | 编译 `.cpp` + `.mm`，链接 Metal / Cocoa，开启 `-fobjc-arc` |
| `Editor/CMakeLists.txt` | 73 | **存在但未接入父 CMake，且漏 `.mm` 源、缺 Cocoa 与 `-fobjc-arc`** |

### 0.4 架构与帧循环

```mermaid
flowchart TD
    BR["beginRender<br/>T3DMetalContext.mm:2245"] --> ACQ["window->acquireDrawable<br/>nextDrawable"]
    ACQ --> CMD["queue commandBuffer"]
    CMD --> CLR["clearColor / clearDepth / clearStencil<br/>记录 pending 标志并 endEncoder"]
    CLR --> BP["beginPass -> ensureEncoder<br/>T3DMetalContext.mm:525"]
    BP --> RPD["组装 MTLRenderPassDescriptor<br/>loadAction 由 pending 标志决定"]
    RPD --> ENC["renderCommandEncoderWithDescriptor"]
    ENC --> DRAW["render* -> bindCurrentPipeline<br/>PSO 缓存 + 绑定 VB"]
    DRAW --> EP["endPass -> endEncoder"]
    EP --> ER["endRender<br/>presentDrawable + DeviceLost handler + commit"]
```

### 0.5 状态与优先级图例

| 标记 | 含义 |
|---|---|
| ✅ 已完成 | 功能完整实现，与 D3D11 语义一致，无已知阻塞缺陷 |
| ⚡ 需适配 | 已有实现，但存在严重正确性缺陷（含崩溃）或未覆盖 Metal 特有约束，必须修 |
| ⚠️ 部分完成 | 主路径已存在，但边界分支或配套子能力缺失 |
| ❌ 未实现 | 空实现、直接返回错误、`T3D_RHI_UNSUPPORTED` 桩或未 override |
| 🔇 按设计为空 / API 不支持 | Metal API 无直接对应能力，或按设计不需映射 |

| 优先级 | 含义 |
|---|---|
| **P0** | 阻塞级：存在必崩 Bug、资源绑定冲突或导致常规出图/材质/阴影彻底失效 |
| **P1** | 核心与现代能力缺口：与 D3D11 差距的主体（MRT/子资源/只读深度/Compute/UAV/Readback/Query/RHIThread） |
| **P2** | 健壮性与完整度增强（窗口 MSAA/vsync/DPI、状态补全、Private 缓冲存储等） |
| **P3** | 工程化、工具链闭环与性能优化（Editor/Console/iOS/`MTLBinaryArchive`） |

---

## 1. 变换 (Transform)

### 1.1 `setViewProjectionTransform`

| 项目 | 内容 |
|---|---|
| **状态** | ✅ 已完成 |
| **实现位置** | `T3DMetalContext.mm:421` |
| **D3D11 参考** | `T3DD3D11ContextBase.cpp:49`，将 `projMat` 左乘 `conversionMat` 把 Z 从 `[-1, 1]` 重映射到 `[0, 1]` |
| **Metal 现状** | 与 D3D11 完全一致，左乘同样的 `conversionMat`；`mProjectionFlipped` 保持默认 `false`（Metal framebuffer 与纹理原点在左上，与 D3D11 同构，绝不做 GL4 式的 Y 轴翻转） |

### 1.2 `getDepthRemapMatrix`

| 项目 | 内容 |
|---|---|
| **状态** | 🔇 按设计为空（沿用基类单位矩阵） |
| **实现位置** | 基类默认实现 `T3DRHIContext.cpp:64` |
| **纠偏说明** | D3D11 与 Metal 均已在 `setViewProjectionTransform` 内含 `[-1,1] → [0,1]` Z 重映射，`ForwardRenderPipeline.cpp:810-813` 计算 `mLightSpaceMatrix = ctx->getDepthRemapMatrix() * ctx->getProjViewMatrix()` 时要求返回单位矩阵。**严禁照抄 GL4 返回 Z remap 矩阵** |

---

## 2. 渲染目标与尺寸调整 (Render Target & Resize)

### 2.1 `createRenderWindow`

| 项目 | 内容 |
|---|---|
| **状态** | ⚠️ 部分完成 |
| **实现位置** | `T3DMetalContext.mm:437` → `T3DMetalWindow.mm:78` |
| **D3D11 参考** | Flip 模型 `IDXGISwapChain` + BackBuffer RTV + 配套窗口 DepthStencil（支持 MSAA、vsync） |
| **Metal 现状** | 从 `SysWMInfo.window`（`NSWindow`）的 `contentView` 挂载 `CAMetalLayer`，设 `BGRA8Unorm`、`framebufferOnly = NO`、按 `RenderWindowDesc` 设 `drawableSize` 与 `contentsScale` |
| **缺口** | 1) 不支持窗口 MSAA（忽略 `RenderWindowDesc` 的采样描述）；2) 未对接 `RenderWindowDesc::IsVsync` 到 `CAMetalLayer.displaySyncEnabled`；3) `framebufferOnly = NO` 放弃驱动优化（待 §17 全屏 quad blit 落地后可改回 `YES`）；4) 窗口临时深度缓冲 `windowDepthTex` 硬编码 `MTLPixelFormatDepth32Float` 无 Stencil（RmlUi 窗口模板裁剪失效）；5) `MetalWindow::resize`（`T3DMetalWindow.mm:149`）未同步重算 `contentsScale` 及监听 `NSWindowDidChangeBackingPropertiesNotification`；6) 未支持 sRGB / EDR HDR 后缓冲 |
| **优先级** | P1（窗口 Stencil）、P2（MSAA / vsync / `contentsScale`）、P3（sRGB / HDR） |

### 2.2 `createRenderTexture`

| 项目 | 内容 |
|---|---|
| **状态** | ⚠️ 部分完成 |
| **实现位置** | `T3DMetalContext.mm:908` |
| **D3D11 参考** | 支持 `TT_2D` / `TT_2D_ARRAY` / `TT_CUBE` / `TT_CUBE_ARRAY`、`mipmaps > 1`、MSAA Resolve、shaderReadable 深度、UAV、GenerateMips |
| **Metal 现状** | 已接入 `mCapabilities.checkRenderTextureFormat`、`ClampSampleCount`、MSAA Resolve 纹理、深度 `shaderReadable` 标记；但 `:929-934` **显式拒绝 `desc.arraySize > 1 || desc.cubemap || desc.mipmaps > 1`**，且未处理 `kGPUUnorderedAccess`（`MTLTextureUsageShaderWrite`）与 `kGPUGenerateMips` |
| **补齐方案** | 1) 接入 `mCapabilities.checkRenderTextureLayout`；2) 按 `desc.cubemap` / `desc.arraySize` 设置 `MTLTextureType2DArray` / `MTLTextureTypeCube` / `MTLTextureTypeCubeArray` 及 `arrayLength`；3) 放开 `mipmapLevelCount`（0 展开为完整链）；4) 带 `kGPUUnorderedAccess` 时追加 `MTLTextureUsageShaderWrite`；5) 取消 MSAA 与数组/Cube/多 mip 的非法组合 |
| **优先级** | **P1**（对应 D3D11 G-03 / G-04） |

### 2.3 `resizeRenderTexture` / `resizeRenderTarget`

| 项目 | 内容 |
|---|---|
| **状态** | ❌ 未实现（未 override，沿用基类返回 `T3D_ERR_NOT_IMPLEMENT`） |
| **D3D11 参考** | `T3DD3D11Context.cpp:922` / `:958`，重建底层纹理/视图或调用 `resizeRenderWindow` |
| **影响** | `RenderTexture::resize`、编辑器视口缩放与后处理临时 RT 池缩放均不可用 |
| **补齐方案** | 抽出 `buildRenderTextureResources` 供 `createRenderTexture` 与 `resizeRenderTexture` 共用；`resizeRenderTarget` 窗口型转发 `MetalWindow::resize` 并触发 `windowDepthTex` 重建，纹理型逐个调整颜色与深度附件 |
| **优先级** | **P1** |

### 2.4 `setRenderTarget`

| 项目 | 内容 |
|---|---|
| **状态** | ⚠️ 部分完成 |
| **实现位置** | `T3DMetalContext.mm:1003` |
| **Metal 现状** | 已支持最多 `T3D_MAX_RENDER_TARGET` 个颜色附件（MRT）与 Resolve 纹理采集；已调用 `checkReadOnlyDepthStencil`（因 `supportsReadOnlyDepthStencil = false` 目前直接拒绝只读深度） |
| **缺口** | 1) 未读取附件的子资源选择（`RenderTarget::getColorSubresource(i)` / `getDepthStencilSubresource()` 的 `mipLevel` / `firstSlice`，导致无法渲染到 Cube 单面、Array 单层或指定 mip）；2) 未支持只读深度模板（G-06）；3) `setRenderTarget` 未通知 `ensureEncoder` 当前深度是否属于外挂持久纹理（见 §18.5 `storeAction` 问题） |
| **补齐方案** | 在 `Impl` 中记录每个附件的 `level` / `slice`、`depthIsTransient` 与 `depthReadOnly` 位，传给 `MTLRenderPassAttachmentDescriptor`；开启 `supportsReadOnlyDepthStencil = true` 并在只读位生效时强制关闭深度/模板写入掩码 |
| **优先级** | **P0**（`depthIsTransient` 解决深度丢失）、**P1**（子资源与只读深度） |

### 2.5 `resetRenderTarget`

| 项目 | 内容 |
|---|---|
| **状态** | ✅ 已完成 |
| **实现位置** | `T3DMetalContext.mm:1059` |
| **说明** | `endEncoder()` 后清空 `currentRT`、`currentColors[]`、`currentResolves[]`、`currentColorCount`、`currentDepth`，保留 `mImpl->window` 供后续回落呈现 |

---

## 3. 视口与裁剪 (Viewport & Scissor)

### 3.1 `setViewport`

| 项目 | 内容 |
|---|---|
| **状态** | ⚠️ 部分完成 |
| **实现位置** | `T3DMetalContext.mm:1075`（下发在 `applyEncoderState` `:681-688`） |
| **缺口** | `getCurrentTargetSize`（`:497`）始终读取 `currentColors[0].width/height`（mip 0），支持多 mip 渲染目标（§2.2/§2.4）后必须按所选附件 mip 级别尺寸计算视口；另外 `w == 0 || h == 0` 时静默 return 无日志 |
| **优先级** | P1（随 G-03 多 mip RT 一并适配） |

### 3.2 `setScissorRect`

| 项目 | 内容 |
|---|---|
| **状态** | ⚡ 需适配 |
| **实现位置** | `T3DMetalContext.mm:1087`（下发在 `:690-693`） |
| **问题** | 1) **Metal 对 scissor 超出当前渲染目标尺寸是硬校验失败（validation layer 直接 assert 崩）**，当前未 clamp 到 `[0, targetW] × [0, targetH]`；2) `hasScissor` 置 `true` 后永不复位，后续 encoder 无条件沿用旧矩形；3) 未与 `RasterizerDesc::ScissorEnable` 联动（`RHIContext` 契约要求 `ScissorEnable == true` 才生效） |
| **补齐方案** | 仅缓存原始逻辑矩形，在 `applyEncoderState` 中根据 `rasterState->getDesc().ScissorEnable` 决定是否启用；启用时按当前目标尺寸 clamp，不启用时设为全目标 `[0, 0, w, h]`；clamp 后宽或高为 0 时处理为空区域或跳过绘制；`reset()` 复位 `hasScissor` |
| **优先级** | **P0** |

---

## 4. 清除操作 (Clear)

### 4.1 `clearColor`（全部 / 单附件 / 颜色数组）

| 项目 | 内容 |
|---|---|
| **状态** | ⚠️ 部分完成 |
| **实现位置** | `T3DMetalContext.mm:1103` / `:1120` / `:1142` |
| **Metal 现状** | 已支持 RGBA（保留 Alpha）、单附件下标（含 `checkClearColorAttachment`）与 `ColorArray` 批量清除，通过 `pendingColorClears[T3D_MAX_RENDER_TARGET]` 延迟到下一个 `ensureEncoder` 翻译为 `MTLLoadActionClear` |
| **缺口** | 1) 整数格式附件（`R32_UINT` 等）未做非负截断校验注记；2) 若一帧内清完颜色后未发起任何 draw call 就直接 `endRender`（如纯清屏测试 `HelloApp`），当前 `endRender` 会跳过 `ensureEncoder`，导致清屏不会落地（必须确保有 pending clear 时至少建一次空 pass 或在 `endRender` 前 flush pending clear） |
| **优先级** | **P0**（纯清屏落地） |

### 4.2 `clearColorRect`

| 项目 | 内容 |
|---|---|
| **状态** | ❌ 未实现（未 override，基类返回 `T3D_ERR_NOT_IMPLEMENT`，`supportsClearColorRect = false`） |
| **D3D11 参考** | `ID3D11DeviceContext1::ClearView` |
| **补齐方案** | Metal 无原生矩形清屏 API。若需对齐能力，可用 `RHICapabilities::checkClearColorRect` 校验后，在当前附件上以 `MTLLoadActionLoad` + 指定 `MTLScissorRect` 绘制一个内置纯色全屏三角形 |
| **优先级** | P2 |

### 4.3 `clearDepth` / `clearDepthStencil` / `clearStencil`

| 项目 | 内容 |
|---|---|
| **状态** | ⚠️ 部分完成 |
| **实现位置** | `T3DMetalContext.mm:1178` / `:1188` / `:1200` |
| **缺口** | 1) 未调用 `RHICapabilities::filterDepthStencilClear` 过滤只读深度/模板位（接入 §2.4 只读深度后必补）；2) 与 §4.1 相同，若 clear 后无 draw call 需保证在 `endRender` / `blit` 前落地 |
| **优先级** | P1 |

---

## 5. 渲染状态 (Render State)

### 5.1 `createBlendState` / `setBlendState` / `setBlendConstant`

| 项目 | 内容 |
|---|---|
| **状态** | ✅ 基本完成（依赖 §15.2 PSO key 修复） |
| **实现位置** | `T3DMetalContext.mm:1210` / `:1311` / `:1321` |
| **Metal 现状** | 已接入 `checkBlendDesc`、双源混合因子、独立混合循环（`bindCurrentPipeline:760-776`）和 `setBlendConstant`（`setBlendColorRed:green:blue:alpha:`） |
| **缺口** | `bindCurrentPipeline` 的 PSO key 仍用 `blendState.get()` 裸指针，改用内容哈希后即彻底闭环（见 §15.2） |

### 5.2 `createDepthStencilState` / `setDepthStencilState`

| 项目 | 内容 |
|---|---|
| **状态** | ✅ 已完成 |
| **实现位置** | `T3DMetalContext.mm:1228` / `:1336` |
| **说明** | 正确创建 `MTLDepthStencilState`（含前后面模板操作、读写掩码）并下发 `StencilRef`。后续开启 `supportsReadOnlyDepthStencil` 时，需为只读深度/模板派生一份关闭写掩码的 `MTLDepthStencilState` 缓存 |

### 5.3 `createRasterizerState` / `setRasterizerState`

| 项目 | 内容 |
|---|---|
| **状态** | ⚠️ 部分完成 |
| **实现位置** | `T3DMetalContext.mm:1271` / `:1350`（下发在 `applyEncoderState:695-702`） |
| **缺口** | 1) `RasterizerDesc::DepthClipEnable` 未映射到 `[encoder setDepthClipMode:]`（`MTLDepthClipModeClip` / `Clamp`）；2) `RasterizerDesc::ScissorEnable` 未联动 §3.2 |
| **优先级** | P0（`ScissorEnable`）、P2（`DepthClipEnable`） |

### 5.4 `createSamplerState`

| 项目 | 内容 |
|---|---|
| **状态** | ⚠️ 部分完成 |
| **实现位置** | `T3DMetalContext.mm:1283` |
| **缺口** | `SamplerDesc::BorderColor` 未映射到 `MTLSamplerDescriptor.borderColor`（透明黑 / 不透明黑 / 不透明白）；`MTLSamplerAddressModeClampToBorderColor` 在部分旧 GPU 上需要 capability 检查并降级 |
| **优先级** | P2 |

---

## 6. 顶点输入 (Vertex Input)

### 6.1 `createVertexDeclaration` / `setVertexDeclaration`

| 项目 | 内容 |
|---|---|
| **状态** | ✅ 已完成 |
| **实现位置** | `T3DMetalContext.mm:1364` / `:1376` |

### 6.2 `MTLVertexDescriptor` 组装（`bindCurrentPipeline` 内）

| 项目 | 内容 |
|---|---|
| **状态** | ⚡ 需适配 |
| **实现位置** | `T3DMetalContext.mm:778-819` |
| **现状** | 已支持 `MTLVertexStepFunctionPerInstance` 与 `stepRate` |
| **问题 1（P0 阻塞）** | `vd.attributes[i].bufferIndex = slot` 直接使用 0..7，与常量缓冲的 `[[buffer(0..)]]` 发生槽位冲突（详见 §22.3） |
| **问题 2（P1）** | `vd.layouts[slot].stride` 仅由属性 `offset + size` 推导，完全忽略了 `setVertexBuffers` 传入的 `mImpl->vb[slot].stride`；存在尾部 padding 或交错布局时步长错误 |
| **补齐方案** | 1) `bufferIndex` 与 `layouts` 索引统一加上 `kMetalVertexBufferIndexBase`（23）；2) `stride` 优先取 `mImpl->vb[slot].stride`，为 0 时再回落到属性推导，并将实际使用的 `strides[8]` 纳入 PSO cache key |
| **优先级** | **P0**（索引偏移）、**P1**（stride） |

---

## 7. 缓冲区与纹理创建 (Buffer & Texture Creation)

### 7.1 `createVertexBuffer` / `createIndexBuffer` / `createConstantBuffer`

| 项目 | 内容 |
|---|---|
| **状态** | ⚡ 需适配（存在必崩 Bug） |
| **实现位置** | `T3DMetalContext.mm:1386` / `:1434` / `:1465`，统一委托 `createMTLBuffer`（`:449-469`） |
| **问题 1（P0 必崩）** | **`createMTLBuffer` 在 `-fobjc-arc` 下返回 `(__bridge void *)buffer`**。函数返回瞬间局部 `id<MTLBuffer>` 被 ARC 释放，调用方收到悬垂指针并调用 `setNativeObject` 执行 `CFRetain`，必然 Use-After-Free 崩溃！ |
| **问题 2（P1）** | 未校验 `buffer->getBufferSize() == 0` / 非法 `Usage`，未根据 `kGPUUnorderedAccess` / `kGPUShaderResource` / `kGPUIndirectArgs` 记录用途信息 |
| **问题 3（P2）** | 一律使用 `MTLResourceStorageModeShared`；在 Intel 独显 Mac 上静态大缓冲应按 `!device.hasUnifiedMemory && Usage::kStatic` 走 `StorageModePrivate` + staging blit 上传 |
| **补齐方案** | 立刻修复 `createMTLBuffer` 改为返回 `id<MTLBuffer>`（文件内 ObjC++ helper 直接返回强引用对象）或 `(__bridge_retained void *)` + `CFBridgingRelease`；为动态常量/顶点缓冲配套多帧版本化存储（见 §17.6） |
| **优先级** | **P0**（ARC 崩溃）、P2（Private 存储） |

### 7.2 `setVertexBuffers` / `setVertexBuffer`

| 项目 | 内容 |
|---|---|
| **状态** | ⚡ 需适配 |
| **实现位置** | `T3DMetalContext.mm:1406`（单槽 `setVertexBuffer` 未 override） |
| **问题** | 1) `atIndex:slot` 与 cbuffer 冲突（见 §22.3）；2) `buffers[i] == nullptr` 时直接 `continue` 未清空 `mImpl->vb[slot]`，导致无法解绑旧 VB；3) `slot >= 8` 静默跳过无警告 |
| **补齐方案** | 索引加 `kMetalVertexBufferIndexBase`；`nullptr` 正确清空 `mImpl->vb[slot]`；override 单槽热路径 `setVertexBuffer` |
| **优先级** | **P0** |

### 7.3 `setIndexBuffer`

| 项目 | 内容 |
|---|---|
| **状态** | ✅ 已完成 |
| **实现位置** | `T3DMetalContext.mm:1455` |

### 7.4 `createStructuredBuffer`

| 项目 | 内容 |
|---|---|
| **状态** | ❌ 未实现（`T3D_RHI_UNSUPPORTED_PTR(supportsStructuredBuffer)`） |
| **实现位置** | `T3DMetalContext.mm:1844` |
| **D3D11 参考** | 支持 `kStructured` / `kRaw` (`ByteAddressBuffer`) / `kTyped` + SRV + UAV + `hasCounter` / `isAppendConsume` |
| **补齐方案** | 新增 `MetalStructuredBuffer : RHIStructuredBuffer`（在 `T3DMetalRenderBuffer.h/.cpp`），底层持有 `id<MTLBuffer>`（大小 = `elementSize * elementCount`）；若 `hasCounter || isAppendConsume`，额外创建 4 字节 `id<MTLBuffer> counterBuffer` 供原子计数与 `copyStructureCount` 使用；对于 `kTyped`，可基于 `MTLBuffer` 的 `newTextureWithDescriptor:offset:bytesPerRow:` 创建 Texture Buffer 或在 MSL 中以 typed `device T*` 缓冲读取 |
| **优先级** | **P1**（M3 Compute 阶段） |

### 7.5 `createPixelBuffer1D` / `createPixelBuffer2D` / `createPixelBuffer3D` / `createPixelBufferCubemap`

| 项目 | 内容 |
|---|---|
| **状态** | ⚠️ 部分完成（1D / 3D / Cubemap 均未上传数据！） |
| **实现位置** | `T3DMetalContext.mm:1517` / `:1538` / `:1580` / `:1602` |
| **现状与缺口** | 1) **1D (`:1517`)、3D (`:1580`)、Cubemap (`:1602`) 完全没有上传 CPU 初始数据**，未设 `storageMode = MTLStorageModeShared`，无 `tex == nil` 检查与日志；<br/>2) **2D (`:1538`)**：`uploadTexture2D`（`:1485`）已改用 `PixelFormatUtil::getRowPitch` / `getSliceSize`（支持块压缩），但只循环了单个 slice 的 mip 链，**不支持 `arraySize > 1` 的 2D 纹理数组**，也未根据 `kGPUUnorderedAccess` 追加 `MTLTextureUsageShaderWrite`；<br/>3) **Cubemap (`:1602`)**：未处理 `arraySize > 6` 的 Cubemap Array（`MTLTextureTypeCubeArray`），未按 6 面 × mipLevels 循环调用 `replaceRegion:... slice:`，且需实测校验引擎 6 面顺序与 Metal slice 顺序（`+X, -X, +Y, -Y, +Z, -Z`）是否一致；<br/>4) **1D / 3D**：1D 未处理 `arraySize > 1`（`MTLTextureType1DArray`），3D 写死 `mipmapped:NO` |
| **补齐方案** | 抽出统一的 `uploadTextureSubresources`（按 `[arraySlice][mipLevel]` 循环，调用 `PixelFormatUtil::getRowPitch` / `getSliceSize`，与 D3D11 `buildSubresourceData` 口径一致），全量补齐 1D / 2D / 3D / Cubemap 及 Array 变体的创建校验、UAV usage 与初始上传 |
| **优先级** | **P1**（Cubemap 上传直接阻塞 `SkyboxApp`） |

---

## 8 & 9. 顶点与像素着色器 (VS & PS)

### 8.1 `createVertexShader` / `createPixelShader` / `compileMSLFunction`

| 项目 | 内容 |
|---|---|
| **状态** | ⚡ 需适配（存在必崩 Bug + 入口名缺失） |
| **实现位置** | `T3DMetalContext.mm:1628` / `:1764` / `:849` |
| **问题 1（P0 必崩）** | **`compileMSLFunction` 在 `-fobjc-arc` 下返回 `(__bridge void *)function`**，跨函数返回瞬间局部 `id<MTLFunction>`（及 `id<MTLLibrary>`）被 ARC 释放，调用方拿到野指针再 `CFRetain` 必然崩溃！ |
| **问题 2（P0）** | 候选入口名数组 `{ "main", "vertex_main", "fragment_main", "vs_main", "ps_main" }`（`:881`）缺少 SPIRV-Cross 生成的默认入口名 **`main0`**，导致每次都落入 `fnNames.firstObject` 兜底；多函数 library 必然取错 |
| **问题 3（P2）** | 无 `MTLLibrary` 缓存（同一 `ShaderVariant` 被 `compileShader` 和 `create*Shader` 编译两次）；未校验 `function.functionType` 与 `ShaderVariant::getShaderStage()` 是否匹配；编译失败日志缺少源码上下文 |
| **补齐方案** | 修复 ARC 所有权返回；`main0` 置首并校验 `MTLFunctionType`；在 `Impl` 增加 `MTLLibrary` 缓存；失败日志附加错误描述与源码前若干行 |
| **优先级** | **P0** |

### 8.2 `setVertexShader` / `setPixelShader`

| 项目 | 内容 |
|---|---|
| **状态** | ✅ 已完成（均支持 `nullptr` 解绑） |
| **实现位置** | `T3DMetalContext.mm:1642` / `:1776` |

### 8.3 `set{VS,PS}ConstantBuffers` / `set{VS,PS}PixelBuffers` / `set{VS,PS}Samplers`

| 项目 | 内容 |
|---|---|
| **状态** | ⚡ 需适配 |
| **实现位置** | `T3DMetalContext.mm:1740-1804`（静态 helper 在 `:1652-1738`） |
| **问题 1（P0 阻塞）** | `mImpl->encoder == nil` 时静默 `return` 丢弃绑定；`endEncoder()` 后新建 encoder 不重绑，先前设置全部失效 |
| **问题 2（P0 阻塞）** | `buffers[i] == nullptr` 时 `continue` 未解绑旧槽位；且 VS ConstantBuffer 与 VB 共享 `buffer(0..)` 产生冲突 |
| **问题 3（P1）** | `set{VS,PS}PixelBuffers` 完全忽略 `const TextureSubresources &subresources` 参数（`supportsTextureSubresourceViews = false`），无法只采样指定 mip 或 array slice |
| **问题 4（P2）** | 未 override 单槽热路径 `setVSConstantBuffer` / `setPSConstantBuffer` |
| **补齐方案** | 1) 在 `Impl` 建立 per-stage Pending 绑定表（Buffer+Offset、Texture、Sampler）与 dirty mask；`ensureEncoder` 后全量标脏，`bindCurrentPipeline` 前统一下发；2) 为 `MetalPixelBuffer*` 增加按 `TextureSubresource::key()` 懒创建并缓存 `newTextureViewWithPixelFormat:textureType:levels:slices:` 的子资源视图缓存，开启 `supportsTextureSubresourceViews = true` |
| **优先级** | **P0**（Pending 绑定表）、**P1**（子资源视图） |

### 8.4 `set{VS,PS}StructuredBuffers` / `setPSUnorderedAccessBuffers`

| 项目 | 内容 |
|---|---|
| **状态** | ❌ 未实现（`set{VS,PS}StructuredBuffers` 为 `T3D_RHI_UNSUPPORTED`；`setPSUnorderedAccessBuffers` 未 override） |
| **实现位置** | `T3DMetalContext.mm:1845-1846` |
| **D3D11 参考** | VS/PS 可读 StructuredBuffer / Raw Buffer（SRV）；PS 支持可读写 UAV（支撑 `OITApp` PPLL） |
| **补齐方案** | 接入 Pending buffer/texture 绑定表：VS/PS StructuredBuffer 绑定为只读 `device const T*` `MTLBuffer`（槽位来自 MSL 反射，且 `< kMetalVertexBufferIndexBase`）；PS UAV 绑定为 `device T*` `MTLBuffer` 或 `access::read_write` `MTLTexture`（需检查 `[device readWriteTextureSupport]`，并确保槽位映射与 HLSLCross MSL 一致），支持后开启 `supportsPixelShaderUnorderedAccess` |
| **优先级** | **P1**（M3 阶段） |

---

## 10, 11, 12. Hull / Domain / Geometry 着色器

| 阶段 | D3D11 | Metal 现状（`:1808-1824`） | API 能力与处置方案 |
|---|---|---|---|
| **Hull (HS)** | ✅ 完整 | 🔇 空桩（`create` 返回空对象，其余 `return T3D_OK`） | Metal 无独立 HS，采用 Compute 生成 `MTLTessellationFactorsHalf` buffer + `drawPatches:`；短期维持不支持（`nullptr` 返回 `T3D_OK`，非空报错/警告） |
| **Domain (DS)** | ✅ 完整 | 🔇 空桩 | 对应 Metal `[[patch(...)]]` post-tessellation VS，同 HS 短期维持不支持 |
| **Geometry (GS)** | ✅ 完整 | 🔇 API 不支持 | **Metal 完全没有几何着色器**（`T3DSpirvCrossDriver.cpp:223` 明确报错 `"MSL doesn't have GS."`）。若需分层渲染（如 CSM/Cube 一次画多层），Metal 2+ 支持在 **Vertex Shader** 输出 `[[render_target_array_index]]`（配合 Instancing），届时可开启 `supportsLayeredRendering` |

---

## 13. 计算着色器、UAV 与间接派发 (Compute / UAV / Indirect)

| 接口 | 实现位置 | 当前状态 | D3D11 能力 | Metal 补齐方案 | 优先级 |
|---|---|---|---|---|---|
| `createComputeShader` | `:1826` | ⚡ 仅拿 `MTLFunction`（且受 ARC 崩溃影响） | `CreateComputeShader` | 修复 ARC；顺带创建 `id<MTLComputePipelineState>` 并存到 `MetalComputeShader`；记录反射出的 `numthreads(x,y,z)` | **P1** |
| `setComputeShader` | `:1839` | ❌ `T3D_RHI_UNSUPPORTED` | `CSSetShader` | 缓存当前 `MetalComputeShaderPtr` | **P1** |
| `setCSConstantBuffers` / `PixelBuffers` / `Samplers` / `StructuredBuffers` | `:1840-1847` | ❌ `T3D_RHI_UNSUPPORTED` | 全支持（含偏移与子资源） | 写入 CS Pending 绑定表，在 `dispatch*` 前通过 `MTLComputeCommandEncoder` 下发 | **P1** |
| `setCSUnorderedAccessBuffers` | `:1848` | ❌ `T3D_RHI_UNSUPPORTED` | 支持 Buffer/Texture UAV、Counter 初始值、子资源 | 写入 CS UAV Pending 表；Texture UAV 通过子资源单 mip `newTextureView` 绑定；带 `initialCounts` 非 `kKeepUAVCounter` 时用 Blit/CPU 写 4 字节到 `counterBuffer` | **P1** |
| `dispatch` | `:1849` | ❌ `T3D_RHI_UNSUPPORTED` | `Dispatch` + 组数校验 | `endEncoder()` → 建 `MTLComputeCommandEncoder` → 绑 PSO & CS Pending 表 → `dispatchThreadgroups:threadsPerThreadgroup:` → `endEncoding` | **P1** |
| `dispatchIndirect` | `:1850` | ❌ `T3D_RHI_UNSUPPORTED` | `DispatchIndirect` | 校验 `kGPUIndirectArgs` 与 4 字节对齐 → `dispatchThreadgroupsWithIndirectBuffer:indirectBufferOffset:threadsPerThreadgroup:`（布局 `uint32_t x,y,z` 与 `MTLDispatchThreadgroupsIndirectArguments` 完全一致） | **P1** |
| `uavBarrier` | `:1851` | ❌ `T3D_RHI_UNSUPPORTED` | 解绑重绑刷缓存 | 在活跃 compute encoder 内调用 `[computeEnc memoryBarrierWithScope:MTLBarrierScopeBuffers | MTLBarrierScopeTextures]`（或跨 encoder 依赖 Metal 自动 hazard tracking / `MTLFence`） | **P1** |
| `clearUnorderedAccess(uint/float)` | 未重写 | ❌ 基类返回未实现 | `ClearUnorderedAccessViewUint/Float` | 内置极简 MSL Compute Clear Kernel（支持 16 字节模式填充 Buffer 及 1D/2D/3D Texture 写入），支持后开启 `supportsUnorderedAccessClear` | **P1** |
| `copyStructureCount` | `:1852` | ❌ `T3D_RHI_UNSUPPORTED` | `CopyStructureCount` | 用 `MTLBlitCommandEncoder::copyFromBuffer:` 从源 `MetalStructuredBuffer` 的 `counterBuffer`（offset 0）拷贝 4 字节到 `dstBuffer` 的 `dstOffset` | **P1** |

---

## 14. Shader 编译与反射 (Compilation & Reflection)

### 14.1 `compileShader`

| 项目 | 内容 |
|---|---|
| **状态** | ⚡ 需适配 |
| **实现位置** | `T3DMetalContext.mm:1858` |
| **问题** | 1) 调用了存在 ARC 崩溃的 `compileMSLFunction`；2) `:1866-1871` 执行 `getBytesCode` 后自我 `setBytesCode(code, length)`，把 MSL 文本伪装成已编译字节码且存在自赋值 UB 风险；3) 编译出的 `MTLLibrary` 被直接丢弃 |
| **补齐方案** | 删掉自我 `setBytesCode`（参考 Vulkan 只校验不改字节码）；改为编译并缓存 `MTLLibrary` + `MTLFunction` 供 `create*Shader` 复用，同时触发反射提取 |
| **优先级** | **P0** |

### 14.2 `reflectShaderAllBindings` / `reflectSamplerBindings`

| 项目 | 内容 |
|---|---|
| **状态** | ❌ 未实现（空桩 `return T3D_OK`） |
| **实现位置** | `T3DMetalContext.mm:1875` / `:1880` |
| **影响** | 1) 材质系统的 `ShaderVariantInstance` 依赖反射出的 `BindingPoint` / `DataOffset` / `DataSize` / `TexBinding` / `SamplerBinding` 组装 cbuffer 与采样器表；2) 如 §0.2 与 §23.2 所述，`HLSLCross`（`T3DSpirvCrossDriver.cpp:289-304`）会对 MSL 的 `texture(N)` 和 `sampler(N)` 重新从 0 编号，未必等于 HLSL 原始槽号，空桩会直接导致多贴图材质绑错槽；3) Compute Shader 还需要反射回写 `numthreads(x,y,z)` 与 SRV/UAV 槽位 |
| **补齐方案** | 详见 §23.3：实现纯 C++ 的 `T3DMetalMSLReflect` 解析器（不依赖 `MTLDevice`，可复用给 `MetalRendererConsole`），并在 Debug 下用 `MTLPipelineOptionArgumentInfo` 的 `MTLRenderPipelineReflection` / `MTLComputePipelineReflection` 做权威交叉校验 |
| **优先级** | **P0** |

---

## 15. 图元与绘制 (Primitive & Draw)

### 15.1 `setPrimitiveType`

| 项目 | 内容 |
|---|---|
| **状态** | ✅ 基本完成 |
| **实现位置** | `T3DMetalContext.mm:1887`（映射在 `T3DMetalMapping.mm:144`） |
| **缺口** | 未知或不支持的图元类型（如 TriangleFan）应打 warning 而非静默降级为 Triangle |
| **优先级** | P2 |

### 15.2 `render` / `renderIndexedInstanced` / `renderInstanced` 与 `bindCurrentPipeline`

| 项目 | 内容 |
|---|---|
| **状态** | ⚡ 需适配（3 项 P0 缺陷均在 `bindCurrentPipeline`） |
| **实现位置** | `T3DMetalContext.mm:1893-1960`、`bindCurrentPipeline` 在 `:719-845` |
| **现状** | 四个直接绘制重载均已实现并正确处理索引偏移、`baseVertex`、`instanceCount`、`baseInstance` |
| **问题 1（P0）** | `:721` 强制 `mImpl->ps != nullptr`，导致 ShadowMap depth-only Pass 必败。应允许 `ps == nullptr`（`desc.fragmentFunction = nil`，颜色附件格式置 `MTLPixelFormatInvalid`） |
| **问题 2（P0）** | 未设置 `desc.rasterSampleCount`（应从活跃颜色附件或深度附件的 `sampleCount` 读取），MSAA 渲染必败 |
| **问题 3（P0）** | `psoCache` 使用裸指针异或拼 `uint64_t`（`:732-739`），漏掉 `sampleCount` 与顶点步长，存在碰撞与地址复用风险。必须替换为值语义 POD 结构体 `MetalPSOKey`（含 `vsFn`, `psFn`, `colorFormats[8]`, `colorCount`, `depthFormat`, `stencilFormat`, `sampleCount`, `blendHash`, `vertexLayoutHash`）+ `operator==` + `std::hash` |
| **问题 4（P1）** | `instanceCount == 0` 时应直接返回 `T3D_OK`（与 D3D11 一致，避免 Metal validation 报错） |
| **优先级** | **P0** |

### 15.3 `renderIndexedIndirect` / `renderIndirect`

| 项目 | 内容 |
|---|---|
| **状态** | ❌ 未实现（`T3D_RHI_UNSUPPORTED(supportsIndirectDraw)`） |
| **实现位置** | `T3DMetalContext.mm:1853-1854` |
| **补齐方案** | 校验 `kGPUIndirectArgs`、4 字节对齐与区间范围（索引版 20 字节、非索引版 16 字节），`ensureEncoder()` + `bindCurrentPipeline()` 后分别调用 `drawIndexedPrimitives:indexType:indexBuffer:indexBufferOffset:indirectBuffer:indirectBufferOffset:` 与 `drawPrimitives:indirectBuffer:indirectBufferOffset:` |
| **优先级** | **P1**（M3 阶段） |

---

## 16. 状态重置 (Reset)

### 16.1 `reset`

| 项目 | 内容 |
|---|---|
| **状态** | ⚠️ 部分完成 |
| **实现位置** | `T3DMetalContext.mm:1962` |
| **缺口** | 仅清空了状态指针、shader、ib 与 `vb[8]`；**未调用 `endEncoder()`，未调用 `resetRenderTarget()`（违反接口注释），未清 Pending 资源绑定表，未复位 `hasScissor` 与 pending clear 标志** |
| **补齐方案** | 依次调用 `endEncoder()`、`resetRenderTarget()`，清空全部 Pending 绑定表（VS/PS/CS）、`vb[8]`、shader/状态指针、`hasScissor = false` 及 pending clear 标志（注意：`blendConstant` 按 RHI 契约不重置） |
| **优先级** | **P1** |

---

## 17. 数据传输、纹理更新与 GPU 读回 (Blit / Copy / Mip / Write / Update / Readback)

### 17.1 `blit`（4 个重载）

| 重载 | 实现位置 | 状态 | 现状与缺口 | 优先级 |
|---|---|---|---|---|
| `blit(RT → RT)` | `:1980` | ⚠️ 部分完成 | 仅支持纹理型源（转发到 Tex→RT）；源为 Window 时取不到纹理报错 | P2 |
| `blit(Tex → RT)` | `:1999` | ⚡ 需适配 | 仅用 `MTLBlitCommandEncoder::copyFromTexture:`，**硬要求格式与尺寸完全一致**。离屏 RT（`RGBA8` / `RGBA16F`）→ 窗口（`BGRA8`）直接失败！ | **P0** |
| `blit(RT → Tex)` | `:2103` | ❌ 未实现 | 空实现 `return T3D_OK` | **P1** |
| `blit(Tex → Tex)` | `:2108` | ❌ 未实现 | 空实现 `return T3D_OK` | **P1** |

**统一补齐方案**：抽出内部核心 `blitTexture(id<MTLTexture> src, id<MTLTexture> dst, ...)`，四个重载统一解析端点后复用：
1. **快路**：格式相同、尺寸相同、非 MSAA → 现有 `copyFromTexture`；
2. **通路**：格式不同或需要缩放 → 使用启动时编译并按 `dst.pixelFormat` 缓存 PSO 的内置 MSL 全屏三角形 shader 绘制到 `dst`（按 `srcOffset / size` 计算 UV，按 `dstOffset / dstSize` 设 viewport）。落地后 `CAMetalLayer.framebufferOnly` 可在不需要窗口作源时恢复为 `YES`。

### 17.2 `copyBuffer`

| 项目 | 内容 |
|---|---|
| **状态** | ⚠️ 部分完成 |
| **实现位置** | `T3DMetalContext.mm:2122` |
| **问题** | 在 CPU 侧直接 `memcpy([dstBuf contents], [srcBuf contents], ...)`：1) 不与 GPU 命令流同步；2) 不兼容 `StorageModePrivate`；3) 未拒绝 `Usage::kImmutable` 目标或非线性纹理缓冲、未校验同源重叠 |
| **补齐方案** | 补全参数校验（对齐 D3D11 规则），改为 `endEncoder()` 后使用 `MTLBlitCommandEncoder::copyFromBuffer:sourceOffset:toBuffer:destinationOffset:size:` 录制到当前 command buffer |
| **优先级** | **P1** |

### 17.3 `generateMips`

| 项目 | 内容 |
|---|---|
| **状态** | ❌ 未实现（直接返回 `T3D_ERR_INVALID_PARAM`） |
| **实现位置** | `T3DMetalContext.mm:2113` |
| **补齐方案** | 配合 §2.2 放开多 mip 渲染纹理后，调 `mCapabilities.checkGenerateMips` 校验，再 `endEncoder()` → `MTLBlitCommandEncoder::generateMipmapsForTexture:` |
| **优先级** | **P1** |

### 17.4 `writeBuffer`

| 项目 | 内容 |
|---|---|
| **状态** | ⚡ 需适配 |
| **实现位置** | `T3DMetalContext.mm:2163` |
| **现状** | 已拒绝纹理类型（提示改用 `updateTexture`）并校验 `discardWholeBuffer && dstOffset != 0` 与越界；但底层仍是直接 `memcpy([mtlBuffer contents] + dstOffset, ...)` |
| **问题（P0 阻塞）** | **无任何多帧 GPU 同步**：`discardWholeBuffer == true` 被忽略，CPU 会直接覆写上一帧 GPU 仍在读取的常量/动态顶点缓冲，造成随机闪烁或几何撕裂 |
| **补齐方案** | 引入 N=3 帧轮转机制：对动态缓冲在 `Metal*Buffer` 内部维护 N 份 `id<MTLBuffer>`（或全局每帧 Ring Buffer 分配器），配合 `beginRender` 的 in-flight `dispatch_semaphore_t`（初值 3）与 `addCompletedHandler` signal；`discardWholeBuffer == true` 时切换到当前帧槽位写入并更新绑定 |
| **优先级** | **P0** |

### 17.5 `updateTexture`

| 项目 | 内容 |
|---|---|
| **状态** | ⚠️ 部分完成 |
| **实现位置** | `T3DMetalContext.mm:2202` |
| **现状** | 已接入 `mCapabilities.checkUpdateTexture` 并支持 1D / 2D / 3D 的 `replaceRegion`（含子区域与自定义 `srcRowPitch` / `srcDepthPitch`） |
| **缺口** | 1) 直接在 `id<MTLTexture>` 上调用 `replaceRegion`，仅对 `StorageModeShared`/`Managed` 有效，若纹理是 `StorageModePrivate`（如 RenderTexture 或静态独显纹理）会直接失败；2) 2D 纹理的 `slice` 对 Cubemap 需验证；3) 直接 `replaceRegion` 未与正在执行的 command buffer 同步（若同一帧内先 draw 再 update 再 draw，需走 staging buffer + `MTLBlitCommandEncoder::copyFromBuffer:toTexture:` 保证命令流保序） |
| **优先级** | P1 |

### 17.6 GPU 读回 `map` / `unmap`

| 项目 | 内容 |
|---|---|
| **状态** | ❌ 未实现（全部 `T3D_RHI_UNSUPPORTED`，`supportsReadback = false`） |
| **实现位置** | `T3DMetalContext.mm:2148-2161` |
| **D3D11 参考** | `T3DD3D11Context.cpp:4492-4830`，支持 VB/IB/CB/StructuredBuffer 与 1D/2D/3D/Cubemap（含压缩格式与 MSAA Resolve），内部带 Staging 池 |
| **补齐方案** | 维护 `ReadbackRequest` 表 + `MTLResourceStorageModeShared` staging buffer 池；`map` 在当前 command buffer 中用 `MTLBlitCommandEncoder` 录制 `copyFromBuffer:` 或 `copyFromTexture:toBuffer:`（MSAA 源先 resolve）；`unmap` 等待对应 command buffer 完成（若未 commit 则同步/等待帧结束）后按紧凑行距拷出至 `dst` 并归还 staging |
| **优先级** | **P1**（M3 阶段，解锁 `TextureApp` / `SRGBApp` / `ComputeApp` 自动化读回校验） |

---

## 18. 帧命令、调试标注、GPU 查询与设备丢失

### 18.1 `beginRender` / `endRender` / `beginPass` / `endPass` / `ensureEncoder`

| 项目 | 内容 |
|---|---|
| **状态** | ⚡ 需适配（`ensureEncoder` 有 P0 缺陷，`beginRender` 缺限流） |
| **实现位置** | `T3DMetalContext.mm:2245-2362`、`ensureEncoder` 在 `:525-663` |
| **问题 1（P0）** | `ensureEncoder` 将 `depthAttachment.storeAction` 和 `stencilAttachment.storeAction` 硬编码为 `MTLStoreActionDontCare`（`:625, :634`），导致 ShadowMap 与外挂深度纹理内容丢失 |
| **问题 2（P0）** | 若一帧仅调用 `clear*` 而无任何 draw call，`endRender` 直接 commit 空 command buffer，导致清屏不生效 |
| **问题 3（P1）** | `beginRender` 无条件提前 `acquireDrawable()`（拉长 CPU 等待 vsync 的关键路径），且缺少 `dispatch_semaphore_t` 限制最大 in-flight 帧数（通常 2 或 3 帧） |
| **问题 4（P1）** | `windowDepthTex`（`:584`）硬编码 `MTLPixelFormatDepth32Float`，窗口不支持 Stencil，需改为 `MTLPixelFormatDepth32Float_Stencil8`（或按配置） |
| **优先级** | **P0**（问题 1、2）、**P1**（问题 3、4） |

### 18.2 调试标注（`beginDebugGroup` / `endDebugGroup` / `setDebugMarker` / `setDebugName`）

| 项目 | 内容 |
|---|---|
| **状态** | ✅ 已完成（需随新增资源补全 `setDebugName`） |
| **实现位置** | `T3DMetalContext.mm:2366-2492` |
| **说明** | 正确处理了 encoder 级与 commandBuffer 级嵌套分组的配对与延迟弹出；`setDebugName` 覆盖了 VB/IB/CB/PixelBuffer1D-3D-Cube 及 MSAA Resolve 纹理。后续新增 `MetalStructuredBuffer` 后需在 `switch` 中补上对应 case |

### 18.3 GPU 查询与条件渲染（`createQuery` / `beginQuery` / `endQuery` / `resolveQuery` / `setPredication`）

| 项目 | 内容 |
|---|---|
| **状态** | ❌ 未实现（均未 override，4 个 Query 能力位与 `supportsPredication` 全为 `false`） |
| **D3D11 参考** | `T3DD3D11Query.h/.cpp` + `T3DD3D11Context.cpp`，完整支持 Occlusion / BinaryOcclusion / Timestamp（+Disjoint）/ PipelineStatistics / `SetPredication` |
| **Metal 补齐方案** | 1) **Occlusion / BinaryOcclusion**：为 render pass 挂载持久化 `visibilityResultBuffer`（`MTLBuffer`），按槽分配 8 字节偏移，`beginQuery` / `endQuery` 分别调 `[encoder setVisibilityResultMode:MTLVisibilityResultModeCounting/Boolean offset:]` 与 `MTLVisibilityResultModeDisabled`，`endRender` completion 后回读；<br/>2) **Timestamp**：使用 macOS 10.15+ `MTLCounterSampleBuffer`（`MTLCommonCounterSetTimestamp`）与 `[device sampleTimestamps:gpuTimestamp:]` 标定换算纳秒；<br/>3) **PipelineStatistics**：Metal 不提供与 D3D11 对等的完整管线统计计数器，可保持 `supportsPipelineStatisticsQuery = false`；<br/>4) **Predication**：Metal 无直接谓词 API，保持 `supportsPredication = false`（与 Vulkan / GLES3 一致），或长期通过 Compute + Indirect Draw 模拟 |
| **优先级** | **P1**（Occlusion / BinaryOcclusion / Timestamp，M3 阶段） |

### 18.4 设备丢失检测与上报（`checkDeviceLost`）

| 项目 | 内容 |
|---|---|
| **状态** | ✅ 已完成 |
| **实现位置** | `T3DMetalContext.mm:2294-2342` |
| **说明** | `supportsDeviceLostDetection = true`，在 `endRender` 为 `MTLCommandBuffer` 挂 `addCompletedHandler` 监听 `Timeout` / `Internal` / `PageFault` / `Blacklisted` / `NotPermitted` / `OutOfMemory` 并通过 `CallbackGuard` 线程安全调用 `reportDeviceLost` |

---

## 19. 原生上下文接口与多线程 RHI 架构

### 19.1 `getNativeContext` / `restoreNativeContext`

| 项目 | 内容 |
|---|---|
| **状态** | 🔇 按设计为空 |
| **说明** | Metal 无 OpenGL 式的线程当前上下文概念，`MTLDevice` / `MTLCommandQueue` 线程安全，不 override 语义正确（与 D3D11 一致）。因此 `ImGuiImplTiny3D` 在 macOS 上默认关闭 multi-viewport（同 Windows D3D11） |

### 19.2 多线程 RHI 异步队列（`RHIThread` / `ENQUEUE_UNIQUE_COMMAND`）

| 项目 | 内容 |
|---|---|
| **状态** | ❌ 未接入（D3D11 有 97 处 `ENQUEUE_UNIQUE_COMMAND`，GL4 有 91 处，GLES3 有 85 处，Metal 为 **0 处**） |
| **影响** | Metal 目前在引擎调用线程同步直调 Metal API。一旦引擎开启多线程 RHI 或依赖 `Agent::syncRHIThread()` / `postFrameEndTask` 做帧末安全点销毁与读回同步，Metal 与其他三大后端的线程时序模型不一致 |
| **补齐方案** | 将资源创建、状态设置、命令录制、绘制、Blit、读回等全部迁移至 `ENQUEUE_UNIQUE_COMMAND` 在 `RHIThread` 执行；**关键约束**：`MetalWindow::init` / `resize` 中对 `NSWindow` / `NSView` / `CAMetalLayer` 的 AppKit 操作必须在主线程完成，其余 Metal 对象操作均可在 `RHIThread` 安全执行 |
| **优先级** | **P1**（M4 阶段） |

---

## 20. Metal 专有接口审计

| 接口 | 位置 | 状态 | 说明 |
|---|---|---|---|
| `create()` / `init()` | `T3DMetalContext.mm:291` / `:329` | ✅ | 创建默认 `MTLDevice`、`MTLCommandQueue`、默认 DSS，调用 `collectInformation` 与 `fillCapabilities` |
| `fillCapabilities()` | `:365` | ⚠️ | 已填格式表、Instancing、DualSource、CB Offset/NoOverwrite、DebugAnnotations、DeviceLost；需随 M2/M3 陆续打开 SubresourceViews / ReadOnlyDepth / Compute / UAV / SB / Indirect / Readback / Query 能力位及对应上限值（`maxDispatchGroupCount`、`maxComputeGroupSize`、`maxComputeSharedMemory`、`maxUnorderedAccessSlots` 等） |
| `collectInformation()` | `:409` | ⚠️ | 仅打印设备名；应补齐 `hasUnifiedMemory`、`supportsFamily:`、`maxBufferLength`、`recommendedMaxWorkingSetSize`、`readWriteTextureSupport` 等诊断日志 |
| `createMTLBuffer()` | `:449` | ⚡ | **ARC 悬垂指针必崩 Bug**（见 §7.1） |
| `compileMSLFunction()` | `:849` | ⚡ | **ARC 悬垂指针必崩 Bug** + 缺 `main0` + 缺 library cache（见 §8.1） |
| `ensureEncoder()` | `:525` | ⚡ | 深度/模板 `DontCare` 丢数据 + 窗口深度缺 stencil（见 §18.1） |
| `applyEncoderState()` | `:667` | ⚠️ | 缺 `ScissorEnable` 联动与 clamp、缺 `setDepthClipMode:` |
| `bindCurrentPipeline()` | `:719` | ⚡ | 禁 `ps == nil`、缺 `rasterSampleCount`、裸指针异或 key、VB 槽位冲突、忽略调用方 stride（见 §6.2、§15.2） |

---

## 21. 枚举映射与格式能力表审计 (`T3DMetalMapping.mm`)

| 映射函数 | 位置 | 状态 | 说明与待补 |
|---|---|---|---|
| `MetalBytesPerPixel` | `:31` | ✅ | 已委托 `PixelFormatUtil::getBytesPerPixel` |
| `MetalMapPixelFormat` | `:36` | ⚠️ | 已覆盖 RGBA/BGRA/sRGB、macOS BC1–BC7、R/RG 8/16、R10G10B10A2、R11G11B10F、F16/F32、UINT、D16/D32F/D24S8/D32FS8。**待修**：1) `default` 返回 `MTLPixelFormatBGRA8Unorm` 极其危险，必须改为 `MTLPixelFormatInvalid` 并打 error 日志；2) `E_PF_D24_UNORM_S8_UINT` 映射到 `Depth32Float_Stencil8`（Apple Silicon 不支持 D24S8）需加注释，并在 `upload` / `readback` 中注意实际 GPU 格式为 8 字节；3) iOS 分支待补 ASTC / ETC2 |
| `MetalMapVertexFormat` | `:109` | ✅ | 完整覆盖全部 `VertexAttribute::Type`（`default` 建议加 warning） |
| `MetalMapPrimitive` | `:144` | ⚠️ | 覆盖 5 种常规拓扑；`default` 静默降级为 Triangle，应打 warning |
| `MetalMapCompare` | `:157` | ✅ | 8 种比较函数完整 |
| `MetalMapFilter` / `MipFilter` | `:173` / `:178` | ✅ | 完整 |
| `MetalMapAddress` | `:187` | ⚠️ | 覆盖 5 种模式；`kBorder` 缺设备能力检查与 `borderColor` 映射 |
| `MetalMapBlendFactor` / `BlendOp` | `:200` / `:225` | ✅ | 已完整覆盖（含 `BlendConstant`、`SrcAlphaSaturate`、4 种 `Src1*` 双源因子） |
| `MetalMapStencilOp` | `:238` | ✅ | 8 种操作完整（含饱和与回绕） |
| `MetalMapCull` / `Fill` / `Winding` | `:254`–`:273` | ✅ | 完整 |

---

## 22. Metal 与 D3D11 的机制差异汇总

### 22.1 坐标系与深度范围

| 维度 | D3D11 | Metal | 对 Tiny3D 的影响 |
|---|---|---|---|
| NDC 深度范围 | `[0, 1]` | `[0, 1]` | 两者均在 `setViewProjectionTransform` 中左乘 `conversionMat`，`getDepthRemapMatrix()` **均返回单位矩阵** |
| Framebuffer / 纹理 / Viewport 原点 | 左上 | 左上 | 完全一致，`mProjectionFlipped = false`，**不可照搬 GL4 的 Y 翻转与剔除面反转** |

### 22.2 管线状态模型

Metal 将 **Shader（VS/PS）+ 顶点布局（`MTLVertexDescriptor`）+ 混合状态（含全部颜色附件）+ 附件像素格式（Color[0..7]/Depth/Stencil）+ `rasterSampleCount`** 绑定为一个不可变 `MTLRenderPipelineState`（PSO）。任何一维变化都必须命中不同的 `MetalPSOKey`；其余光栅化状态（Cull/Winding/Fill/DepthBias/DepthClip）、DepthStencil、StencilRef、BlendColor、Viewport、Scissor 为 encoder 动态状态。

### 22.3 Buffer Argument Table 冲突（核心 P0）

D3D11 中 `IASetVertexBuffers`、`**SetConstantBuffers`（`b#`）、`**SetShaderResources`（`t#`）、`**SetUnorderedAccessViews`（`u#`）拥有独立槽位空间；而 **Metal 单阶段只有一张 31 槽的 buffer argument table**，顶点缓冲、常量缓冲、只读结构化缓冲与可读写结构化缓冲全部共用 `[[buffer(0..30)]]`。

**解决方案**：
```cpp
constexpr uint32_t kMetalMaxBufferSlots        = 31;
constexpr uint32_t kMetalMaxVertexBufferSlots  = 8;
constexpr uint32_t kMetalVertexBufferIndexBase = kMetalMaxBufferSlots - kMetalMaxVertexBufferSlots; // = 23 (占 23..30)
```
- 顶点缓冲全部移至高位 `23..30`（`MTLVertexDescriptor`、`setVertexBuffers`、`bindCurrentPipeline` 三处同步偏移）；
- 常量缓冲与结构化缓冲占用低位 `0..22`，并在绑定时断言 `index < kMetalVertexBufferIndexBase`；
- 注：因已自研 `HLSLCross`（`CompilerMSL` 在本仓内），亦可评估在编译期通过 `CompilerMSL::Options` 调整资源布局，但运行时将 VB 置高位是业界通用且与手写 MSL 兼容的最佳实践。

### 22.4 命令录制、绑定作用域与同步

D3D11 驱动隐式完成了三件事：**跨 Draw 持久化资源绑定、帧排队限流、`Map(WRITE_DISCARD)` 动态缓冲版本化**。Metal 将这三件事全部交给应用层，对应本后端的 Pending 绑定表（P0-3）、in-flight 信号量（P1-10）与 `writeBuffer` 多帧 Ring（P0-7）。

---

## 23. MSL 着色器编译、反射与资产管线

### 23.1 当前工具链状态（HLSLCross 替换 ShaderConductor 之后）

- `HLSLCross`（DXC + SPIRV-Cross）已替代 `ShaderConductor`，支持 `msl_macos` 与 `msl_ios` 目标；
- `T3DShaderCompiler.cpp:690-693` 已禁止裸 `msl` 静默降级为 HLSL（原 P0-14 已修复）；
- `RHIRenderer::getShadingLanguage()` 已将 `METAL` 映射到 `SHADER_LANGUAGE::kMSL`；
- `BundleBuilder` 的 `--keep-languages msl` 已就绪。

### 23.2 HLSLCross 的 MSL 绑定号重排隐患（需重点关注）

实查 `source/Tools/HLSLCross/Source/T3DSpirvCrossDriver.cpp:277-305`：
```cpp
uint32_t textureBinding = 0;
for (const auto &image : resources.separate_images)
    msl->set_decoration(image.id, spv::DecorationBinding, textureBinding++);

uint32_t samplerBinding = 0;
for (const auto &sampler : resources.separate_samplers)
    msl->set_decoration(sampler.id, spv::DecorationBinding, samplerBinding++);
```
这意味着：
1. HLSL 中非连续的寄存器（如 `t0`, `t3`）在生成的 MSL 中会被压紧为 `[[texture(0)]]`, `[[texture(1)]]`，**绝不能假定 MSL 索引恒等于 HLSL 寄存器号**；
2. 当前该段代码尚未处理 `storage_buffers`（StructuredBuffer / RWStructuredBuffer）、`storage_images`（RWTexture2D）、`atomic_counters` 与 Compute/PS UAV 的 MSL 槽位分配规则（M3 Compute 阶段必须同步扩展 `T3DSpirvCrossDriver.cpp` 并配置 `mslOpts.enable_decoration_binding` / `buffer_size_buffer_index` 等选项）。

### 23.3 运行时反射双轨方案

- **主路径（纯 C++，无 `MTLDevice` 依赖）**：新建 `T3DMetalMSLReflect.h/.cpp`，解析 MSL 中的入口函数签名与结构体布局，提取 `[[buffer(N)]]`（区分 cbuffer 与 `device` structured buffer）、`[[texture(N)]]`、`[[sampler(N)]]` 及 Compute `numthreads`，回填 `ShaderConstantParams` / `ShaderSamplerParams` 及 SRV/UAV 绑定参数。因不依赖 Metal framework，可直接复用给 `MetalRendererConsole`。
- **校验路径（Debug 构建）**：首次创建 PSO / Compute PSO 时通过 `MTLPipelineOptionArgumentInfo` 获取 `MTLRenderPipelineReflection` / `MTLComputePipelineReflection`，与文本解析结果逐项比对，不一致时打 error 日志。

### 23.4 Sample 与内置资产缺口

1. `source/Samples/Common/SampleShaders.cpp:40` 的 `#elif defined(T3D_OS_OSX) || defined(T3D_OS_IOS)` 分支为空，**缺少 `SampleShaders_msl.h`**（已有 `hlsl` / `gl4` / `gles3` / `vk`）；
2. 内置与 Sample `.tshader` 资产需用 `scc -t hlsl,glsl,essl,spirv,msl_macos` 重新烘焙并包含 `kMSL` 变体；
3. `BuiltinGenerator`（`T3DBuiltinShaders.cpp`）及 macOS ARM64 第三方依赖（T2 批次：`DXC`、`FreeImage`、`SDL2`、`glslang` Universal 切片）需同步推进以支持在 Apple Silicon 本机原生烘焙。

---

## 24. Editor 变体 (`MetalRendererEditor`)

`source/Plugins/Renderer/Metal/Editor/CMakeLists.txt` 虽已存在，但当前完全不可构建：
1. `Metal/CMakeLists.txt` 仅含 `add_subdirectory(Runtime)`，需补 `if (TINY3D_BUILD_EDITOR) add_subdirectory(Editor) endif ()`；
2. `Metal/Editor/CMakeLists.txt` 漏了 `set_project_files(Source ${TINY3D_METALRENDERER_SOURCE_DIR}/Source/ .mm)`，且 `if (APPLE)` 块缺少 `find_library(COCOA_LIBRARY Cocoa)`、`-fobjc-arc` 与 rpath 配置；
3. `source/Plugins/Renderer/CMakeLists.txt` 的 Metal 块需补 `add_dependencies(MetalRendererEditor T3DCoreEditor T3DMath T3DLog T3DPlatform)`；
4. `MetalRenderer::getEditorInfo` 保持空实现即可（macOS 编辑器走 `ImGuiImplTiny3D` 通用 RHI 路径）。

---

## 25. Console 无头变体 (`MetalRendererConsole`)

`source/Tools/ShaderCrossCompiler/Source/T3DShaderCrossApp.cpp:142-156` 目前在 `-t msl_macos` / `-t msl_ios` 时仍落入 `else` 分支加载仅 Windows 存在的 `D3D11RendererConsole`。
- 拆分 `Metal/Base`（`MetalContextBase`：承接 `setViewProjectionTransform`、`compileShader` 与纯 C++ 的 `T3DMetalMSLReflect`）；
- 新建 `Metal/Console`（目标 `MetalRendererConsole`，不链接 `Metal.framework`，可在无 GPU CI 与非 macOS 机器运行）；
- 在 `T3DRHIRenderer.h/.cpp` 新增 `METAL_CONSOLE = "Metal Console"` 并映射到 `SHADER_LANGUAGE::kMSL`；
- 在 `T3DShaderCrossApp.cpp` 增加 `msl_macos` / `msl_ios` → `MetalRendererConsole` 分支。

---

## 26. iOS 适配预留

macOS Metal 跑通后，iOS 仅需增量适配：
1. `Plugins/Renderer/CMakeLists.txt:46` 打开 iOS 的 `TINY3D_BUILD_RENDERSYSTEM_METAL`，`Runtime/CMakeLists.txt` 在 iOS 切链 `UIKit`；
2. `T3DMetalWindow.mm` 增加 `#if defined(T3D_OS_IOS)` 分支（`UIWindow` / `UIView` / `contentScaleFactor`）；
3. `T3DMetalMapping.mm` 补齐 ASTC / ETC2；
4. 独立解决 iOS 平台层缺口（`T3DiOSFactory` 的 `ZipAssetManager`、SDL2 iOS 预编译库、`assets/config/iOS/Tiny3D.cfg`）及 `SHADER_LANGUAGE` 若需同包共存 `msl_macos` / `msl_ios` 时的区分问题。

---

## 27. `RHICapabilities` 与 RHI 接口对照统计（Metal vs D3D11）

### 27.1 能力位对照（`T3DRHICapabilities.h`）

| 能力位 | D3D11 (FL11.0+) | Metal 当前 | Metal 目标 |
|---|:---:|:---:|:---:|
| `supportsInstancing` / `supportsBaseInstance` | `true` / `true` | ✅ `true` / `true` | `true` / `true` |
| `supportsDualSourceBlend` | `true` | ✅ `true` | `true` |
| `supportsConstantBufferOffset` / `NoOverwrite` | `true` / `true` | ✅ `true` / `true` (256) | `true` / `true` (256) |
| `supportsDebugAnnotations` | `true` | ✅ `true` | `true` |
| `supportsDeviceLostDetection` | `true` | ✅ `true` | `true` |
| `supportsTextureSubresourceViews` | `true` | ❌ `false` | ✅ `true` (M2) |
| `supportsReadOnlyDepthStencil` | `true` | ❌ `false` | ✅ `true` (M2) |
| `supportsLayeredRendering` | `true` | ❌ `false` | ✅ `true` (VS `[[render_target_array_index]]`, M2/M3) |
| `supportsCompute` | `true` | ❌ `false` | ✅ `true` (M3) |
| `supportsUnorderedAccess` | `true` | ❌ `false` | ✅ `true` (M3) |
| `supportsPixelShaderUnorderedAccess` | `true` | ❌ `false` | ✅ `true` (M3) |
| `supportsUnorderedAccessClear` | `true` | ❌ `false` | ✅ `true` (Compute clear kernel, M3) |
| `supportsStructuredBuffer` | `true` | ❌ `false` | ✅ `true` (M3) |
| `supportsIndirectDraw` / `supportsIndirectDispatch` | `true` / `true` | ❌ `false` / `false` | ✅ `true` / `true` (M3) |
| `supportsAppendConsumeBuffer` | `true` | ❌ `false` | ✅ `true` (counter buffer, M3) |
| `supportsReadback` | `true` | ❌ `false` | ✅ `true` (M3) |
| `supportsOcclusionQuery` / `BinaryOcclusionQuery` | `true` / `true` | ❌ `false` / `false` | ✅ `true` / `true` (M3) |
| `supportsTimestampQuery` | `true` | ❌ `false` | ✅ `true` (M3) |
| `supportsPipelineStatisticsQuery` | `true` | ❌ `false` | 🔇 `false`（API 限制） |
| `supportsPredication` | `true` | ❌ `false` | 🔇 `false`（同 VK/GLES3） |
| `supportsClearColorRect` | `true` | ❌ `false` | ⚠️ 可选 `true`（Scissor Clear Pass） |

### 27.2 RHI 接口完成度分类汇总（对照当前 100+ 虚接口）

| 状态 | 覆盖范围 |
|---|---|
| ✅ 已完成（~18 项） | `setViewProjectionTransform`、`resetRenderTarget`、`create/setDepthStencilState`、`setBlendState`、`setBlendConstant`、`create/setVertexDeclaration`、`setIndexBuffer`、`setVertexShader`、`setPixelShader`、`beginDebugGroup`/`endDebugGroup`/`setDebugMarker`/`setDebugName`、`beginPass`/`endPass`、`checkDeviceLost`（基类+异步上报） |
| ⚡ 需适配（~17 项，含必崩 Bug） | `createVertexBuffer` / `createIndexBuffer` / `createConstantBuffer`（ARC 必崩）、`createVertexShader` / `createPixelShader`（ARC 必崩 + `main0`）、`compileShader`、`setVertexBuffers`、`set{VS,PS}ConstantBuffers`/`PixelBuffers`/`Samplers`（Pending 表）、`render` × 2、`renderIndexedInstanced`/`renderInstanced`（PSO 缺陷）、`setScissorRect`、`writeBuffer`、`blit(Tex→RT)`、`ensureEncoder` |
| ⚠️ 部分完成（~16 项） | `createRenderWindow`、`createRenderTexture`、`setRenderTarget`、`setViewport`、`clearColor` × 3、`clearDepth`/`clearDepthStencil`/`clearStencil`、`createBlendState`/`createRasterizerState`/`createSamplerState`、`createPixelBuffer1D/2D/3D/Cubemap`、`createComputeShader`、`setPrimitiveType`、`reset`、`blit(RT→RT)`、`copyBuffer`、`updateTexture`、`beginRender`/`endRender` |
| ❌ 未实现（~29 项） | `reflectShaderAllBindings`/`reflectSamplerBindings`、`blit(RT→Tex)`/`blit(Tex→Tex)`、`resizeRenderTexture`/`resizeRenderTarget`、`generateMips`、`clearColorRect`、`createStructuredBuffer`、`set{VS,PS,CS}StructuredBuffers`、`setComputeShader`/`setCSConstantBuffers`/`setCSPixelBuffers`/`setCSSamplers`、`setCSUnorderedAccessBuffers`/`setPSUnorderedAccessBuffers`、`dispatch`/`dispatchIndirect`、`uavBarrier`、`clearUnorderedAccess` × 2、`copyStructureCount`、`renderIndirect`/`renderIndexedIndirect`、`map` × 2、`unmap`、`createQuery`/`beginQuery`/`endQuery`/`resolveQuery`/`setPredication` |
| 🔇 按设计为空 / API 不支持（~18 项） | `getDepthRemapMatrix`、`getNativeContext`/`restoreNativeContext`、Hull(5)、Domain(5)、Geometry(5) |

---

## 28. 待办优先级总表

### P0 — 阻塞级（不修必崩或无法出图/材质/阴影全错）

| 编号 | 项目 | 对应章节 |
|---|---|---|
| **P0-0** | 修复 `createMTLBuffer` 与 `compileMSLFunction` 的 ARC `(__bridge void *)` 跨函数悬垂指针必崩 Bug | §7.1、§8.1 |
| **P0-1** | Buffer argument table 索引偏移：VB 移至高位 `kMetalVertexBufferIndexBase = 23`（同步改 3 处） | §6.2、§7.2、§22.3 |
| **P0-2** | PSO 允许 `fragmentFunction = nil`（ShadowMap depth-only Pass） | §15.2 |
| **P0-3** | PSO 补 `desc.rasterSampleCount`（MSAA 渲染必败） | §15.2 |
| **P0-4** | PSO cache key 重构为值语义 `MetalPSOKey`（取代裸指针异或） | §15.2 |
| **P0-5** | `ensureEncoder` 深度/模板 `storeAction` 按 `depthIsTransient` 决定（外挂深度用 `Store`） | §2.4、§18.1 |
| **P0-6** | 资源绑定改 Pending 表 + dirty mask（修 encoder 为 nil 丢绑定与重建 encoder 丢绑定，补 `nullptr` 解绑） | §8.3 |
| **P0-7** | 实现 `reflectShaderAllBindings` / `reflectSamplerBindings`（纯 C++ `T3DMetalMSLReflect`，应对 HLSLCross 重排） | §14.2、§23.2–23.3 |
| **P0-8** | `compileMSLFunction` 加入 `main0` 置首、stage 校验与 `MTLLibrary` 缓存；`compileShader` 删掉自赋值 `setBytesCode` | §8.1、§14.1 |
| **P0-9** | `blit` 补全屏三角形渲染通路（解决 RGBA8/RGBA16F 离屏 RT → BGRA8 窗口格式失配） | §17.1 |
| **P0-10** | `writeBuffer` 多帧轮转 + `beginRender` in-flight 信号量限流（消费 `discardWholeBuffer`） | §17.4、§18.1 |
| **P0-11** | `setScissorRect` clamp 到目标尺寸、可复位并与 `RasterizerDesc::ScissorEnable` 联动 | §3.2、§5.3 |
| **P0-12** | 纯清屏无 draw call 时在 `endRender` 前落地 pending clear | §4.1、§18.1 |
| **P0-13** | 烘焙基础 `.tshader` 的 `msl_macos` 变体并补齐 `SampleShaders_msl.h`（`SampleShaders.cpp` macOS 分支） | §23.4 |

### P1 — 核心图形与对齐 D3D11 现代能力

| 编号 | 项目 | 对应章节 |
|---|---|---|
| **P1-1** | `blit(RT→Tex)` / `blit(Tex→Tex)` 实现（复用统一 `blitTexture`） | §17.1 |
| **P1-2** | `PixelBuffer` 1D / 2D Array / 3D / Cubemap（含 Array）完整数据上传与校验 | §7.5 |
| **P1-3** | 数组 / Cube / 多 Mip `createRenderTexture` + `setRenderTarget` 子资源挂载 + 视口按 mip 计算（G-03） | §2.2、§2.4、§3.1 |
| **P1-4** | `set{VS,PS}PixelBuffers` 子资源视图缓存（`newTextureView`），开启 `supportsTextureSubresourceViews` | §8.3 |
| **P1-5** | `generateMips` 实现（`MTLBlitCommandEncoder::generateMipmapsForTexture:`，G-04） | §17.3 |
| **P1-6** | 只读深度模板视图支持（`supportsReadOnlyDepthStencil` + `filterDepthStencilClear`，G-06） | §2.4、§4.3、§5.2 |
| **P1-7** | `resizeRenderTexture` / `resizeRenderTarget` 实现 | §2.3 |
| **P1-8** | `copyBuffer` 改用 `MTLBlitCommandEncoder::copyFromBuffer:`；`updateTexture` 支持 Private 纹理与命令保序 | §17.2、§17.5 |
| **P1-9** | `reset()` 补全 `endEncoder` / `resetRenderTarget` / Pending 绑定表 / scissor / pending clear | §16.1 |
| **P1-10** | 顶点 `stride` 优先使用 `setVertexBuffers` 传入值；窗口深度改 `Depth32Float_Stencil8`；`MetalMapPixelFormat` default 改 `Invalid` | §6.2、§18.1、§21 |
| **P1-11** | `MetalStructuredBuffer`（kStructured/kRaw/kTyped + Counter）+ VS/PS/CS SRV 与 CS/PS UAV 绑定 + `uavBarrier` + `copyStructureCount` | §7.4、§8.4、§13 |
| **P1-12** | Compute Pipeline & Encoder：`dispatch` / `dispatchIndirect` / `clearUnorderedAccess` + HLSLCross MSL Compute 规则对齐 | §13、§23.2 |
| **P1-13** | 间接绘制 `renderIndirect` / `renderIndexedIndirect` | §15.3 |
| **P1-14** | GPU 读回 `map(buffer)` / `map(region)` / `unmap` + Staging 池 | §17.6 |
| **P1-15** | GPU 查询（Occlusion / BinaryOcclusion / Timestamp） | §18.3 |
| **P1-16** | 多线程 RHI 接入（`ENQUEUE_UNIQUE_COMMAND` 迁移到 `RHIThread`，保持 `CAMetalLayer` 主线程安全） | §19.2 |

### P2 — 增强与健壮性

| 编号 | 项目 | 对应章节 |
|---|---|---|
| **P2-1** | 窗口 MSAA、`displaySyncEnabled`（vsync）、`MetalWindow::resize` 同步 `contentsScale` 与跨屏通知 | §2.1 |
| **P2-2** | `setDepthClipMode:` 映射；Sampler `borderColor` 与 `ClampToBorderColor` 能力降级 | §5.3、§5.4 |
| **P2-3** | `clearColorRect`（Scissor 清屏 pass 模拟，可选对齐 `supportsClearColorRect`） | §4.2 |
| **P2-4** | `blit(RT→RT)` 支持窗口作源；单槽热路径 `setVertexBuffer` / `set*ConstantBuffer`；`instanceCount == 0` 保护 | §7.2、§8.3、§15.2、§17.1 |
| **P2-5** | 按 `Usage` 与 `device.hasUnifiedMemory` 分派 `StorageModePrivate` + staging 上传 | §7.1 |
| **P2-6** | `collectInformation` 补全硬件能力诊断日志；枚举映射未知项加 warning | §20、§21 |

### P3 — 工程化与扩展

| 编号 | 项目 | 对应章节 |
|---|---|---|
| **P3-1** | `MetalRendererEditor` CMake 挂接、补 `.mm` / Cocoa / `-fobjc-arc` / rpath | §24 |
| **P3-2** | `MetalRendererConsole`（拆 `MetalContextBase` + `METAL_CONSOLE` 注册 + `T3DShaderCrossApp` 接线） | §25 |
| **P3-3** | iOS 适配（CMake + UIKit 分支 + ASTC/ETC2 + 平台层前置项） | §26 |
| **P3-4** | `MTLBinaryArchive` PSO 磁盘缓存与离屏瞬态附件 `DontCare` 优化 | §23 |
| **P3-5** | sRGB / EDR HDR 窗口后缓冲 | §2.1 |

---

## 29. 分阶段实施路线（M1～M4，总计约 24～34 人天）

```mermaid
flowchart LR
    M1["M1: 基础图形与阴影可用<br/>(6~8 人天)<br/>修崩溃/绑定/PSO/反射/Blit/同步"] --> M2["M2: 现代图形与编辑器可用<br/>(5~7 人天)<br/>纹理数组Cube/Mip/只读深度/Resize/Editor"]
    M2 --> M3["M3: Compute/UAV/Readback/Query<br/>(8~12 人天)<br/>全量对齐 D3D11 现代 GPU 能力"]
    M3 --> M4["M4: 多线程 RHI 与工具链闭环<br/>(5~7 人天)<br/>RHIThread/Console/性能优化"]
```

### M1 — 基础图形、材质与阴影完整可用（6～8 人天）
- **覆盖项**：`P0-0`～`P0-13`、`P1-1`、`P1-10`
- **验收标杆**：开启 `MTL_DEBUG_LAYER=1`、`MTL_SHADER_VALIDATION=1`、`MTL_DEBUG_LAYER_ERROR_MODE=assert`，macOS 下 `HelloApp`、`GeometryApp`、`TextureApp`、`ResourceApp`、`ShadowApp`、`SkyboxApp`、`PostProcessingApp` 均正常出图且无任何 validation 报错。

### M2 — 现代图形特性与 TinyEditor 可用（5～7 人天）
- **覆盖项**：`P1-2`～`P1-9`、`P2-1`、`P2-2`、`P3-1`
- **验收标杆**：`HDRApp`、`SRGBApp`、`PointLightShadowApp`、`TextureUpdateApp`、`ClearColorMRTApp`、`RmlUiApp`、`TinyEditor`（主窗口 + Scene/Game 视口缩放与跨屏 DPI）全部通过。

### M3 — Compute / UAV / Indirect / Readback / Query 对齐 D3D11（8～12 人天）
- **覆盖项**：`P1-11`～`P1-15`
- **验收标杆**：`ComputeApp`（全量用例）、`OITApp`（PS UAV PPLL）、`OcclusionCullingApp`（Occlusion Query）在 macOS Metal 上通过读回自检。

### M4 — 多线程 RHI、Console 工具链与性能优化（5～7 人天）
- **覆盖项**：`P1-16`、`P2-3`～`P2-6`、`P3-2`、`P3-4`
- **验收标杆**：`RHIThread` 多线程渲染稳定无竞态；`scc -t msl_macos` 在 macOS 独立完成编译与真实反射；Xcode Metal System Trace / GPU Frame Capture 性能不劣于同机 GL4。

---

## 30. 验证策略与必检假设

### 30.1 开发期强制开启 Metal 校验环境变量

```bash
export MTL_DEBUG_LAYER=1
export MTL_SHADER_VALIDATION=1
export MTL_DEBUG_LAYER_ERROR_MODE=assert
```

### 30.2 实施 M1/M2/M3 前须实测确认的 4 个关键点
1. **HLSLCross 产出的 MSL 绑定槽规则**：用 `scc -t hlsl,msl_macos` 编译多贴图材质（如 `Tiny3DStandard.shader`）与 Compute Shader，核实 `[[buffer(N)]]` / `[[texture(N)]]` / `[[sampler(N)]]` 与 `T3DMetalMSLReflect` 解析结果完全一致。
2. **`kMetalVertexBufferIndexBase = 23` 冲突断言**：确认现有全部 shader 的 cbuffer + SRV/UAV buffer 槽位均小于 23。
3. **Cubemap 六面顺序**：用六张纯色贴图在 `SkyboxApp` 中确认 `PixelBufferCubemap` 与 Metal slice（`+X, -X, +Y, -Y, +Z, -Z`）朝向一致。
4. **`DrawIndexedIndirectArgs` 布局一致性**：验证引擎结构体字段顺序与 `MTLDrawIndexedPrimitivesIndirectArguments`（`indexCount`, `instanceCount`, `indexStart`, `baseVertex`, `baseInstance`）逐字节一致。

---

## 31. 具体改动执行清单（按阶段勾选）

### 31.1 M1 — 基础图形、材质与阴影可用
- [ ] **P0-0**：修复 `T3DMetalContext.mm` 中 `createMTLBuffer`（`:449`）与 `compileMSLFunction`（`:849`）在 `-fobjc-arc` 下跨函数返回 `(__bridge void *)` 的悬垂指针必崩 Bug。
- [ ] **P0-1**：`T3DMetalPrerequisites.h` 定义 `kMetalVertexBufferIndexBase = 23`；`bindCurrentPipeline`（`:791, :805, :839`）与 `setVertexBuffers`（`:1425`）三处同步加偏移；`setVertexBuffers` 传 `nullptr` 时正确清槽。
- [ ] **P0-6**：`Impl` 增加 VS/PS 的 Pending 绑定表（Buffer+Offset / Texture / Sampler）与 dirty mask；`set{VS,PS}*` 仅写表标脏，`ensureEncoder` 重建后全量标脏，`bindCurrentPipeline` 前统一下发。
- [ ] **P0-8**：`compileMSLFunction` 候选入口名 `main0` 置首、校验 `MTLFunctionType`、缓存 `MTLLibrary`、失败日志打印源码摘要；`compileShader`（`:1866-1871`）删除自赋值 `setBytesCode`。
- [ ] **P0-7**：新建纯 C++ `T3DMetalMSLReflect.h/.cpp`，实现 `reflectShaderAllBindings` 与 `reflectSamplerBindings`（覆盖 cbuffer、texture、sampler 索引及成员布局），Debug 下用 `MTLRenderPipelineReflection` 交叉校验。
- [ ] **P0-2 / P0-3 / P0-4**：`bindCurrentPipeline` 允许 `ps == nullptr`（depth-only PSO）；补 `desc.rasterSampleCount`；用值语义 `MetalPSOKey` 替换裸指针异或 key；`MTLVertexDescriptor` 步长优先取 `vb[slot].stride`（P1-10）。
- [ ] **P0-5 / P0-12**：`Impl` 增加 `depthIsTransient` 区分窗口临时深度（`DontCare`）与外挂深度纹理（`Store`）；`windowDepthTex` 改用 `Depth32Float_Stencil8`；`endRender` 前若有未落地 pending clear 则补建空 pass 落地。
- [ ] **P0-9 / P1-1**：抽出统一 `blitTexture`（同格式同尺寸非 MSAA 走 `copyFromTexture`，其余走内置 MSL 全屏三角形渲染通路），打通 4 个 `blit` 重载。
- [ ] **P0-10**：`Impl` 引入 `dispatch_semaphore_t`（初值 3）限流 in-flight 帧数，并在 `endRender` completion handler 中 signal；`writeBuffer` 为动态缓冲引入 3 帧轮转存储并消费 `discardWholeBuffer`。
- [ ] **P0-11**：`setScissorRect` 缓存逻辑矩形，在 `applyEncoderState` 联动 `RasterizerDesc::ScissorEnable` 并 clamp 到目标尺寸。
- [ ] **P0-13**：补齐 `source/Samples/Common/SampleShaders_msl.h` 与 `SampleShaders.cpp` macOS 分支，重烘焙核心 `.tshader` 的 `msl_macos` 变体。

### 31.2 M2 — 现代图形特性与编辑器可用
- [ ] **P1-2**：抽出 `uploadTextureSubresources`，补齐 `createPixelBuffer1D` / `2D Array` / `3D` / `Cubemap`（含 Array）初始上传、nil 检查与 `MTLTextureUsageShaderWrite`；`MetalMapPixelFormat` default 改 `MTLPixelFormatInvalid`。
- [ ] **P1-3 / P1-4 / P1-5**：`createRenderTexture` 放开数组 / Cube / 多 Mip 并接 `checkRenderTextureLayout`；`setRenderTarget` 按附件子资源设置 `level` / `slice`；`setViewport` 按所选 mip 尺寸计算；`MetalPixelBuffer*` 增加子资源 `newTextureView` 缓存并开启 `supportsTextureSubresourceViews`；实现 `generateMips`。
- [ ] **P1-6**：支持 `supportsReadOnlyDepthStencil = true`，`setRenderTarget` 记录只读位，`clearDepth*`/`clearStencil` 走 `filterDepthStencilClear`，只读时自动切关闭写掩码的 `MTLDepthStencilState`。
- [ ] **P1-7 / P1-8 / P1-9**：实现 `resizeRenderTexture` / `resizeRenderTarget`；`copyBuffer` 改走 `MTLBlitCommandEncoder`；`updateTexture` 支持 Private 纹理与命令流保序；补全 `reset()`。
- [ ] **P2-1 / P2-2**：窗口 MSAA + `displaySyncEnabled` + `MetalWindow::resize` 同步 `contentsScale`；补 `setDepthClipMode:` 与 Sampler `borderColor`。
- [ ] **P3-1**：修复 `Metal/CMakeLists.txt`、`Metal/Editor/CMakeLists.txt`（补 `.mm` / Cocoa / ARC / rpath）与 `Plugins/Renderer/CMakeLists.txt` 依赖，打通 `TinyEditor`。

### 31.3 M3 — Compute / UAV / Indirect / Readback / Query
- [ ] **P1-11 / P1-12**：新增 `MetalStructuredBuffer`（含 4 字节 `counterBuffer`）；扩展 `T3DSpirvCrossDriver.cpp` 与 `T3DMetalMSLReflect` 支持 MSL Compute / SRV / UAV / `numthreads`；实现 `MTLComputePipelineState`、`MTLComputeCommandEncoder`、CS & PS UAV、`dispatch` / `dispatchIndirect`、`uavBarrier`、`clearUnorderedAccess`（Compute kernel）、`copyStructureCount`。
- [ ] **P1-13**：实现 `renderIndirect` 与 `renderIndexedIndirect`。
- [ ] **P1-14**：实现 `map(buffer)` / `map(region)` / `unmap` 及 `StorageModeShared` Staging 池，开启 `supportsReadback = true`。
- [ ] **P1-15**：新增 `T3DMetalQuery.h/.cpp`，基于 `visibilityResultBuffer` 实现 Occlusion / BinaryOcclusion，基于 `MTLCounterSampleBuffer` 实现 Timestamp，开启对应能力位。

### 31.4 M4 — 多线程 RHI、Console 工具链与优化
- [ ] **P1-16**：将 `MetalContext` 命令执行迁移至 `ENQUEUE_UNIQUE_COMMAND`（`RHIThread`），保持 `NSWindow` / `CAMetalLayer` 创建与 resize 在主线程安全执行。
- [ ] **P3-2**：拆分 `Metal/Base`（`MetalContextBase` + `T3DMetalMSLReflect`）并新增 `Metal/Console`（`MetalRendererConsole` + `RHIRenderer::METAL_CONSOLE` + `T3DShaderCrossApp.cpp` 接线）。
- [ ] **P2-5 / P3-4**：非统一内存设备静态缓冲走 `StorageModePrivate` + staging 上传；引入 `MTLBinaryArchive` PSO 磁盘缓存与性能 profiling。

### 31.5 进度总表

| 阶段 | 对应任务项 | 预估工作量 | 状态 | 完成日期 |
|---|---|---:|---|---|
| **M1** 基础图形与阴影可用 | `P0-0`～`P0-13`, `P1-1`, `P1-10` | 6～8 人天 | 未开始 | |
| **M2** 现代图形与编辑器可用 | `P1-2`～`P1-9`, `P2-1`, `P2-2`, `P3-1` | 5～7 人天 | 未开始 | |
| **M3** Compute / UAV / Readback / Query | `P1-11`～`P1-15` | 8～12 人天 | 未开始 | |
| **M4** 多线程 RHI 与工具链闭环 | `P1-16`, `P2-3`～`P2-6`, `P3-2`, `P3-4` | 5～7 人天 | 未开始 | |
