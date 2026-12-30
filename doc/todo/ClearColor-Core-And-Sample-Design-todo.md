# G-16 按附件清除颜色能力下沉 Core 与 `28-OITApp` 去 RHI 化设计方案

> **登记日期**：2026-12-17
>
> **状态**：✅ 阶段一全部完成（`G16-C1`、`G16-C2`、`G16-C3` 与 `G16-C4` 均已落地并通过 D3D11 / GL4 双后端截图与读回实测；阶段二 `G16-C5` 待配合 `Pipeline-OIT-Design-todo.md` 推进）
>
> **定位**：在实现 G-16（`clearColor` 支持 `ColorRGBA`、按颜色附件清除与可选矩形清除）时，`source/Samples/28-OITApp/OITApp.cpp` 直接调用了 `T3D_AGENT.getActiveRHIContext()`、`T3D_RENDER_STATE_MGR` 以及一系列 `ctx->setRenderTarget / clearColor / clearColorRect / setBlendState / setScissorRect / map / unmap` 原语。同时，历史遗留的 `OITBehaviour.cpp`（G-10 / G-11 / G-12）也仍直接手写裸 `RHIContext` 渲染。
>
> 按照引擎分层原则（**Sample 只通过引擎 Core 能力驱动，不主动调用 `RHIContext` API**）以及 [`RHI-D3D11-Modern-Engine-Gaps-todo.md`](RHI-D3D11-Modern-Engine-Gaps-todo.md) §7.1「用真实场景效果直观验证、数据校验只作补充」的要求，本文档给出系统性的下沉与重构方案：
> 1. **阶段一（G-16 能力下沉 Core + 契约归位 + 可视化验证，独立可落地）**：
>    - `Camera` 升级 `ColorRGBA` 清屏色并新增按附件清屏色配置，`ForwardRenderPipeline` 完整承接按附件与带 Alpha 清屏；
>    - `RenderTarget` 新增引擎级清屏门面（`clearColor` / `clearColorRect` / `clearDepthStencil`），收敛 `RHIContext` 转发；
>    - 将 `OITApp.cpp` 中纯 RHI 状态交互与负向契约测试归位至 `20-ComputeApp`（新增 `K38`）；
>    - 清理 `OITApp.cpp` 的全部 `RHIContext` 直调，改走 `RenderTarget::clearColor*`、`RenderTexture::map/unmap` 与 `T3D_AGENT.getRenderCapabilities()`，并引入肉眼可见的双附件 MRT 清屏效果（如酒柜彩色酒瓶 WBOIT）。
> 2. **阶段二（彻底消除 `OITBehaviour` 历史 RHI 直调，衔接 [`Pipeline-OIT-Design-todo.md`](Pipeline-OIT-Design-todo.md)）**：
>    - 在 `Material` / `RenderState` 补齐 `BlendConstant` 支持，并与 `E-05 ~ E-07`（PPLL OIT 管线化）协同，将 `OITBehaviour.cpp` 全部迁回标准 `GameObject` + `Geometry` + `Material` + `ForwardRenderPipeline`，最终实现整个 `28-OITApp` **零 `RHIContext` 直调**。
>
> **关联文件**：
> - 相机与管线：`source/Core/Include/Component/T3DCamera.h`、`source/Core/Source/Component/T3DCamera.cpp`、`source/Core/Source/Render/T3DForwardRenderPipeline.cpp`
> - 渲染目标与状态：`source/Core/Include/Render/T3DRenderTarget.h`、`source/Core/Source/Render/T3DRenderTarget.cpp`、`source/Core/Include/Render/T3DRenderState.h`
> - 现有 Sample：`source/Samples/28-OITApp/*`、`source/Samples/20-ComputeApp/ComputeCases.cpp`
> - 关联文档：[`RHI-D3D11-Modern-Engine-Gaps-todo.md`](RHI-D3D11-Modern-Engine-Gaps-todo.md)（G-10～G-12、G-16、§7.1）、[`Texture-Update-Core-And-Sample-Design-todo.md`](Texture-Update-Core-And-Sample-Design-todo.md)（同类上收范例）、[`Pipeline-OIT-Design-todo.md`](Pipeline-OIT-Design-todo.md)（`E-05 ~ E-07`）

---

## 1. 现状问题与架构边界拆解

`28-OITApp` 中当前直接调用 `RHIContext` 的代码由**两块不同来源、不同粒度的逻辑**组成，不能混为一谈：

| 来源 | 文件 | 直调内容 | 根因归类 |
|---|---|---|---|
| **块 A（本次 G-16 新增）** | `OITApp.h/.cpp` | `getActiveRHIContext()`、`T3D_RENDER_STATE_MGR`、`ctx->setRenderTarget`、`ctx->clearColor*`、`ctx->clearColorRect`、`ctx->setBlendState`、`ctx->setScissorRect`、`ctx->map` / `ctx->unmap`、`ctx->reset` | 1) Core 层缺少 `Camera` 多附件/带 Alpha 清屏与 `RenderTarget` 清屏门面；<br/>2) 未复用已有的 `RenderTexture::map/unmap` 与 `Agent::getRenderCapabilities()`；<br/>3) 纯 RHI 状态隔离/负向契约测试错放在可视化 Sample 中 |
| **块 B（历史遗留）** | `OITBehaviour.h/.cpp` | 自建 VB/CB/State/StructuredBuffer，在 `onPostRender(RHIContext *)` 中裸写酒吧绘制、双源混合玻璃窗、`setBlendConstant` 展柜淡出与 PS UAV PPLL OIT | 引擎 `ForwardRenderPipeline` 尚未落地 `Pipeline-OIT-Design-todo.md`（`E-05 ~ E-07`），且 `RenderState` / `Material` 尚未暴露 `BlendConstant` |

### 1.1 Core 层针对 G-16 的能力缺口

对照 `Texture-Update-Core-And-Sample-Design-todo.md` §1.1 的方法，当前 Core 层在清屏能力上存在 4 个具体缺口：

| 编号 | 现状缺口 | 位置 | 导致的绕行行为 |
|---|---|---|---|
| **C1** | `Camera::mClearColor` 为单个 `ColorRGB`，无 Alpha，也无按附件清屏色配置 | `T3DCamera.h:194-198, 405`；`T3DForwardRenderPipeline.cpp:678` | 使用标准 `Camera` + `ForwardRenderPipeline` 渲染多附件 MRT（如 WBOIT / G-Buffer）或透明合成目标（`alpha = 0`）时，无法由管线按附件清屏，只能绕开管线手写 RHI |
| **C2** | `RenderTarget` 为纯数据容器，缺少引擎级清屏门面 | `T3DRenderTarget.h/.cpp` | 对比 `Texture::update/blitTo/map/unmap` 与 `RenderTexture::generateMips/resize`，上层对离屏 `RenderTarget` 做离屏清除或局部 `ClearRect` 清除时只能直接拿 `RHIContext` |
| **C3** | `OITApp.cpp` 绕过了 Core 既有门面 | `OITApp.cpp:356, 428-615` | `RenderTexture` 继承自 `Texture`，已具备 `map()` / `unmap()`；`Agent` 已具备 `getRenderCapabilities()`，但自检代码仍直接调 `ctx->map` / `ctx->unmap` / `ctx->getCapabilities()` |
| **C4** | 纯 RHI 底层状态交互与负向契约未归位至 `20-ComputeApp` | `OITApp.cpp:440-515` | 「`IndependentBlend` `ColorMask=0` + 激活 `scissor` 时 `clearColor` 必须穿透生效」以及越界/负起点/depth-only RT 等纯 RHI 契约断言需要直接构造 RHI 底层状态，不应滞留在渲染 Sample 中 |

### 1.2 验证形式缺口

当前 `OITApp.cpp` 对 G-16 的验证完全发生在隐藏的 `16×16` 临时 MRT 读回中，**在主窗口画面上完全看不到 G-16 的效果**，不符合 [`RHI-D3D11-Modern-Engine-Gaps-todo.md`](RHI-D3D11-Modern-Engine-Gaps-todo.md) §7.1 第 2、6、7 条原则（「用真实场景效果直观判读对错，读回只作补充」）。

---

## 2. 阶段一：Core 层清屏能力下沉设计（可立即独立落地）

目标：**让业务层与 Sample 仅通过 `Camera`、`ForwardRenderPipeline`、`RenderTarget`、`RenderTexture` 与 `T3D_AGENT` 即可完整使用 G-16 全部能力（带 Alpha 清屏、按附件不同颜色清屏、局部 `ClearRect` 清除与读回校验），零接触 `RHIContext`。**

### 2.1 `Camera` 升级 `ColorRGBA` 并支持按附件清屏色

涉及文件：`source/Core/Include/Component/T3DCamera.h`、`source/Core/Source/Component/T3DCamera.cpp`

1. **主清屏色 `mClearColor` 由 `ColorRGB` 升级为 `ColorRGBA`**：
   - 成员：`ColorRGBA mClearColor {ColorRGBA::BLACK};`（`ColorRGBA::BLACK` 默认 `alpha = 1.0f`，默认行为与之前完全一致）。
   - 接口：
     ```cpp
     TPROPERTY(RTTRFuncName="ClearColor", RTTRFuncType="getter")
     const ColorRGBA &getClearColor() const { return mClearColor; }

     TPROPERTY(RTTRFuncName="ClearColor", RTTRFuncType="setter")
     void setClearColor(const ColorRGBA &color) { mClearColor = color; }
     ```
   - **源码与工具链兼容性**：
     - `ColorRGBA` 已提供隐式转换构造 `ColorRGBA(const ColorRGB &)`（`T3DColorRGBA.h:88`，默认 `alpha = 1.0f`），因此仓库中全部几十处既有 `camera->setClearColor(ColorRGB(...))` **零改动编译通过**；
     - `ColorRGBA` 已是 `TSTRUCT` 且带完整 `TPROPERTY`（`T3DColorRGBA.h:39`）；
     - 编辑器 `ImPropertyDrawer` 已原生支持 `drawColorRGBA`（`ImPropertyDrawer.cpp:779, 1600`），Inspector 将自动升级为带 Alpha 通道的颜色选择器；
     - 仓库 `assets/` 下目前无任何 `.tscene` 序列化 `ClearColor`，无历史资产反序列化冲突。
2. **新增按颜色附件分别配置清屏色的接口**（默认不启用，仅 MRT 场景按需设置）：
   ```cpp
   /// 是否启用了按颜色附件分别清屏
   bool hasAttachmentClearColors() const { return !mAttachmentClearColors.empty(); }

   /// 返回按附件配置的清屏色数组（为空表示使用统一的 mClearColor）
   const ColorArray &getAttachmentClearColors() const { return mAttachmentClearColors; }

   /// 一次性设置多附件清屏色数组；传入空数组等价于 clearAttachmentClearColors()
   void setAttachmentClearColors(const ColorArray &colors) { mAttachmentClearColors = colors; }

   /// 设置单个颜色附件的清屏色；若数组长度不足则按 mClearColor 自动填充前置槽位，
   /// attachmentIndex >= T3D_MAX_RENDER_TARGET 时打错误日志并忽略
   void setAttachmentClearColor(uint32_t attachmentIndex, const ColorRGBA &color);

   /// 清除按附件配置，恢复所有颜色附件统一使用 mClearColor
   void clearAttachmentClearColors() { mAttachmentClearColors.clear(); }
   ```
   - `Camera::cloneProperties()` 中同步拷贝 `mClearColor` 与 `mAttachmentClearColors`。
   - 设计考量：`mAttachmentClearColors` 为可选覆盖表，单 RT 相机默认为空数组，零内存与零行为回归；当 MRT 相机（如 2 附件 WBOIT 或 4 附件 G-Buffer）调用 `camera->setAttachmentClearColors({ColorRGBA(0,0,0,0), ColorRGBA(1,1,1,1)})` 后，即交由渲染管线自动驱动。

### 2.2 `ForwardRenderPipeline` 承接按附件与带 Alpha 清屏

涉及文件：`source/Core/Source/Render/T3DForwardRenderPipeline.cpp`

在 `ForwardRenderPipeline::renderForward()`（原第 674～679 行）更新清屏分支：

```cpp
if (clearFlags == Camera::ClearFlags::kSkybox
    || clearFlags == Camera::ClearFlags::kSolidColor)
{
    if (camera->hasAttachmentClearColors())
    {
        const ColorArray &attachColors = camera->getAttachmentClearColors();
        const uint32_t colorCount = RHICapabilities::getColorOutputCount(rt);
        if (attachColors.size() <= colorCount)
        {
            ctx->clearColor(attachColors);
        }
        else if (colorCount > 0)
        {
            T3D_LOG_WARNING(LOG_TAG_ENGINE,
                "ForwardRenderPipeline : camera attachment clear color count (%zu) exceeds render target color attachment count (%u), clamping !",
                attachColors.size(), colorCount);
            ColorArray clamped(attachColors.begin(), attachColors.begin() + colorCount);
            ctx->clearColor(clamped);
        }
    }
    else
    {
        ctx->clearColor(camera->getClearColor());
    }
}
```

- 当 `attachColors.size() < colorCount` 时，保持与 RHI `clearColor(ColorArray)` 一致的**局部长度语义**（仅清除前 `attachColors.size()` 个附件，尾部附件保留原值）；
- 当 `attachColors.size() > colorCount` 时（例如多相机共用配置或 RT 动态降级），安全截断并打 `WARNING`，不导致整帧清屏失败。

### 2.3 `RenderTarget` 新增引擎级清屏门面

涉及文件：`source/Core/Include/Render/T3DRenderTarget.h`、`source/Core/Source/Render/T3DRenderTarget.cpp`

对标 `Texture::update()`、`Texture::blitTo()`、`Texture::map/unmap()` 与 `RenderTexture::generateMips()`，在 `RenderTarget` 上新增引擎级清屏方法，把 `RHIContext` 调用收敛在 Core 内部：

```cpp
/**
 * \brief 用同一 RGBA 颜色清除本渲染目标的全部颜色附件
 * \param [in] color : 带 Alpha 的清除色（ColorRGB 可隐式转换，alpha 默认 1.0f）
 * \return 成功返回 T3D_OK；无活动 RHI 上下文时返回 T3D_ERR_INVALID_POINTER
 * \remarks 必须在 Render Pass 之外调用（如 Application::onRender 或自定义 Pass 间隙）。
 *          内部通过 RHIContext 绑定本目标并执行清除，完成后调用 ctx->reset() 解除绑定，
 *          避免残留 RTV 占用导致后续采样触发 RTV/SRV 冲突。
 */
TResult clearColor(const ColorRGBA &color);

/**
 * \brief 按下标清除单个颜色附件
 * \param [in] attachmentIndex : 颜色附件下标（0 起）；越界返回 T3D_ERR_OUT_OF_BOUND
 */
TResult clearColor(uint32_t attachmentIndex, const ColorRGBA &color);

/**
 * \brief 按颜色数组批量清除前 colors.size() 个颜色附件
 * \param [in] colors : 颜色数组；长度超过附件数返回 T3D_ERR_OUT_OF_BOUND
 */
TResult clearColor(const ColorArray &colors);

/**
 * \brief 按像素矩形清除单个颜色附件（左上角原点、Y 轴向下）
 * \remarks 依赖 T3D_AGENT.getRenderCapabilities().supportsClearColorRect；
 *          不支持的后端返回 T3D_ERR_RHI_UNSUPPORTED；负起点返回 T3D_ERR_INVALID_PARAM；
 *          空矩形或完全出界时作为空操作返回 T3D_OK。
 */
TResult clearColorRect(uint32_t attachmentIndex, const ColorRGBA &color, const ClearRect &rect);

/**
 * \brief 清除深度与模板附件
 */
TResult clearDepthStencil(Real depth = 1.0f, uint8_t stencil = 0);
```

#### 关键实现细节与跨后端约束（务必遵守）

1. **为什么清除后统一调用 `ctx->reset()` 而非 `ctx->setRenderTarget(nullptr)`**：
   - 核查当前后端实现，`D3D11Context::setRenderTarget(RenderTarget *)`（`T3DD3D11Context.cpp:1973`）未对 `nullptr` 判空；而 `ctx->reset()` 在全部后端（D3D11 / GL4 / GLES3 / Vulkan / Metal / Null）均已实现，能安全解除 OM/FBO 绑定，彻底杜绝「清屏后紧接 SRV 采样或读回时 RTV 仍绑定在输出槽」引起的 D3D11 Debug Layer warning。
   - **副作用提醒**：`ctx->reset()` 会清空当前上下文绑定状态，因此明确规定 `RenderTarget::clear*` **只能在 Render Pass 之外**调用（例如 `Application::onRender()`、`CameraBehaviour::onPreRender()` 或两个 Pass 之间），禁止在活跃绘制 Pass 中调用。
2. **Metal 后端即时清除说明**：
   - `MetalContext::clearColor*` 当前采用延迟清除（置 `pendingColorClear[i] = true`，待 `beginPass()` 启动 `MTLRenderCommandEncoder` 时以 `MTLLoadActionClear` 提交）。若只执行 `setRenderTarget` + `clearColor` + `reset` 而未 `beginPass/endPass`，Metal 上清除命令不会提交到 GPU。
   - 解决方案：`RenderTarget::clear*` 在实现或文档注释中标明该跨后端约束；后续补齐 Metal 运行验证时，在 `MetalContext` 内对「Pass 外独立清除且无绘制」或通过空 `beginPass/endPass` 刷新 encoder 即可闭环。
3. **关于 `D3D11Context::setRenderTarget(nullptr)` 的顺带防御**：
   - 实施时可顺带给 `D3D11Context::setRenderTarget(RenderTarget *)` 补上 `if (renderTarget == nullptr) { return resetRenderTarget(); }` 防御，与其他后端对齐。

### 2.4 Core 层已有能力复用清单（无需新建）

下列能力在 G-15 上收后已经存在于 Core 中，上层应直接复用而非访问 `RHIContext`：
- 能力查询：`T3D_AGENT.getRenderCapabilities().supportsReadback`、`T3D_AGENT.getRenderCapabilities().supportsClearColorRect`；
- 渲染纹理读回：`RenderTexture::map(const ReadbackRegion &)` / `RenderTexture::unmap(ReadbackHandle, Buffer &)`（继承自 `Texture`）；
- 纹理拷贝：`Texture::blitTo(...)`；
- 资源创建：`T3D_TEXTURE_MGR.createRenderTexture(...)`、`RenderTarget::create(...)`。

---

## 3. 职责拆分与 Sample / 测试重构方案

遵循与 G-15（`Texture-Update-Core-And-Sample-Design-todo.md` §5）完全一致的三层职责边界：

| 归属 | 职责边界 | 是否允许直调 `RHIContext` |
|---|---|---|
| **`20-ComputeApp`（新增 `K38`）** | 纯 RHI 层接口与底层状态隔离契约自检 | ✅ 允许（RHI 原语与契约回归测试集） |
| **`28-OITApp`（Core 引擎层验证）** | 真实场景可视化验证 + 引擎层补充读回自检 | ❌ **严禁**（阶段一消除 `OITApp.cpp` 全部直调；阶段二结合 `E-05~E-07` 消除 `OITBehaviour.cpp` 历史直调） |

### 3.1 纯 RHI 契约测试归位 `20-ComputeApp`（新增 `K38`）

涉及文件：`source/Samples/20-ComputeApp/ComputeCases.cpp`

参照 `K37 texture update RHI contract`，新增 **`K38 clearColor RHI contract`**，完整承接目前 `OITApp.cpp` 中依赖裸 RHI 状态的 22 项测试：
1. **带 Alpha 的整目标 `clearColor(ColorRGBA)`**：验证 `RGBA8` 与 `RGBA16F` 的 `alpha = 0.0f` 不被写死为 `1.0f`；
2. **单附件 `clearColor(index, ColorRGBA)`**：验证 3 附件 MRT（`RGBA8` 透明黑 + `RGBA16F` HDR 负值与 `alpha = 0.25` + `R32_UINT = 12345u`）；
3. **底层状态隔离（只能在 RHI 层构造）**：启用 `IndependentBlendEnable = true`、`ColorMask = 0 / R / 0` 且激活 `setScissorRect(0, 0, 2, 2)` 时，验证 `clearColor(ColorArray)` 完整穿透写掩码与裁剪矩形，且不破坏后续管线状态；
4. **局部长度 `ColorArray`**：传入 2 个元素，验证 RT0/RT1 更新、RT2 保留 `42u`；
5. **`clearColorRect` 精度与 Y 轴方向**：当 `caps.supportsClearColorRect == true` 时，验证 `RGBA8`、`RGBA16F`、`R32_UINT` 矩形内外逐像素精确匹配，以及 `mip 1`（`8×8`）越界裁剪（`[2,1,10,4] -> [2,1,6,4]`）；不支持时标 `SKIP`；
6. **负向契约**：越界 `attachmentIndex` 返回 `T3D_ERR_OUT_OF_BOUND`、超长 `ColorArray` 返回 `T3D_ERR_OUT_OF_BOUND`、负起点 `ClearRect` 返回 `T3D_ERR_INVALID_PARAM`、空 `ClearRect` 返回 `T3D_OK`、depth-only RT 下 `clearColor(color)` 为 `T3D_OK` 而 `clearColor(0, color)` 返回 `T3D_ERR_OUT_OF_BOUND`。

### 3.2 `28-OITApp` 阶段一改造：零 `RHIContext` 自检 + 画面直观验证 G-16

涉及文件：`source/Samples/28-OITApp/OITApp.h`、`source/Samples/28-OITApp/OITApp.cpp`（及可选的新增 WBOIT 场景对象/材质）

1. **彻底清除 `OITApp.h/.cpp` 的全部 RHI 直调**：
   - 删除 `#include "RHI/T3DRHIContext.h"`、`#include "Render/T3DBlendState.h"`；
   - 删除 `T3D_AGENT.getActiveRHIContext()`、`T3D_RENDER_STATE_MGR`、`maskedBlend` 及所有 `ctx->*` 调用；
   - 保留精简的**引擎层补充读回自检**（仅调用 `T3D_AGENT.getRenderCapabilities()`、`mrtTarget->clearColor(...)`、`mrtTarget->clearColorRect(...)`、`rt->map(...)` / `rt->unmap(...)`），用于验证 Core 下沉后的 `RenderTarget::clear*` 与 `Camera` 按附件清屏链路。
2. **在画面上直观呈现 G-16 效果（解决「目前只能看日志、肉眼看不出」的问题）**：
   - **推荐方案（融入现有酒吧场景，符合 §7.1）**：将文档 §7.3 中提到「目前仍是不透明」的**吧台后酒柜彩色酒瓶**（或吧台上方一组彩色吊饰/半透明酒瓶）接入**双附件 MRT 的 Weighted Blended OIT（WBOIT）**，由一台离屏 `Camera` + `ForwardRenderPipeline`（或 Core 引擎层 `RenderTarget`）驱动：
     - **RT0（Accumulation，`E_PF_R16G16B16A16_FLOAT`）**：清为 `ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f)`（其中 `alpha` 存权重和 $\sum \alpha w$，**必须为 0**）；
     - **RT1（Revealage，`E_PF_R8G8B8A8` / `E_PF_R8_UNORM`）**：清为 `ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f)`（初始透射率为 1）；
     - 相机直接调用 `wboitCamera->setAttachmentClearColors({ ColorRGBA(0,0,0,0), ColorRGBA(1,1,1,1) })`，由 `ForwardRenderPipeline` 每帧按附件分别清屏；
     - 合成到主画面时，一眼可见的肉眼检查点：
       - **正确**：酒瓶半透明晶莹通透、前后交错颜色自然混合，透过酒瓶可见后方木柜与窗外光线；
       - **按附件清屏失效**：两张 RT 同清 0 导致 Revealage=0 整屏变黑，或同清 1 导致整屏泛白发灰；
       - **Alpha 写死为 1 失效**：RT0 权重分母凭空 `+1`，酒瓶明显发暗发灰且非酒瓶区域出现脏边。
   - **可选叠加 `clearColorRect` 视觉检查点**：在支持 `supportsClearColorRect` 的后端上，对酒瓶所在屏幕投影外接矩形（或局部透明发光层）通过 `RenderTarget::clearColorRect(...)` 执行局部清屏替代整屏清屏；相机移动时若矩形坐标或 GL Y 轴翻转有误，画面会立刻出现残影或酒瓶被截断。

### 3.3 阶段二：彻底消除 `OITBehaviour.cpp` 的历史 RHI 直调（与 `Pipeline-OIT-Design-todo.md` 协同）

`OITBehaviour.cpp` 中现有的裸 `RHIContext` 渲染属于历史遗留（G-10 / G-11 / G-12），其彻底消除依赖以下引擎能力，按 [`Pipeline-OIT-Design-todo.md`](Pipeline-OIT-Design-todo.md) 统筹推进：

1. **补齐 `Material` / `RenderState` 的 `BlendConstant` 支持**（`Pipeline-OIT-Design-todo.md` 中尚未细化的缺口）：
   - `RenderState` 新增 `ColorRGBA mBlendConstant {ColorRGBA::WHITE}` + `bool mUseBlendConstant {false}`（或直接以 `BlendDesc` 是否包含 `kBlendConstant` / `kOneMinusBlendConstant` 决定是否下发）；
   - `Material` / `PassInstance` 提供 `setBlendConstant(const ColorRGBA &)` 动态参数；
   - `ForwardRenderPipeline::setupRenderState()` 在绑定混合状态前同步调用 `ctx->setBlendConstant(...)`（并纳入状态缓存过滤）。
2. **执行 `Pipeline-OIT-Design-todo.md` 的 `E-05 ~ E-07`**：
   - `E-05`：`Camera::setTransparentMode(TransparentMode::kOITLinkedList)` + MSAA 1× 兼容与能力回退；
   - `E-06`：`ForwardRenderPipeline` 内置 `OITHeads` / `OITNodes` 管理、`T3D_OIT_PPLL` 变体、透明队列分流（A-后 / PPLL B / A-前）；
   - `E-07`：将 `OITBehaviour.cpp` 全部几何与材质迁入标准 `GameObject` + `Geometry` + `Material`，移除 `onPostRender(RHIContext *)` 中的全部手写绘制。
3. **阶段二完成后**：整个 `source/Samples/28-OITApp/` 目录彻底不再包含 `#include "RHI/T3DRHIContext.h"`，与 `29-TextureUpdateApp` 保持同一架构洁净度。

---

## 4. 调用时序与分层契约

| Core API | 允许调用时机 | 内部机制与约束 |
|---|---|---|
| `Camera::setClearColor(ColorRGBA)` | 初始化 / `onUpdate` / `CameraBehaviour::onPreRender` | 由 `ForwardRenderPipeline::renderForward()` 在 `beginPass()` 前自动下发 |
| `Camera::setAttachmentClearColors(ColorArray)` | 初始化 / `onUpdate` / `CameraBehaviour::onPreRender` | 仅当 `ClearFlags` 为 `kSkybox` 或 `kSolidColor` 且非空时生效；超长自动截断并打 `WARNING` |
| `RenderTarget::clearColor*` / `clearColorRect` / `clearDepthStencil` | **Render Pass 之外**（`Application::onRender`、`CameraBehaviour::onPreRender` 或自定义 Pass 间隙） | 内部 `setRenderTarget(this)` → `clear*` → `reset()`；禁止在活跃 Pass 内调用 |
| `RenderTexture::map` / `unmap` | 必须在 `Application::onRender` / `onPostRender`（见 `GPU-Readback-onRender-Design-todo.md`） | 若紧接 `RenderTarget::clear*` 读回，二者同放 `Application::onRender` 且「先 `clear*`、后 `map`」 |
| `T3D_AGENT.getRenderCapabilities()` | 主线程任意时机（只读） | 无活动 RHI 时返回全 `false`/0 默认能力集，安全不崩溃 |

---

## 5. 分步实施计划与验收标准

### 5.1 实施任务清单

| 阶段 | 编号 | 状态 | 任务内容 | 主要涉及文件 |
|---|---|---|---|---|
| **阶段一** | **G16-C1** | ✅ 已完成 | `Camera` 升级 `ColorRGBA` 清屏色并新增 `AttachmentClearColors`；`ForwardRenderPipeline::renderForward()` 接入按附件清屏 | `T3DCamera.h/.cpp`、`T3DForwardRenderPipeline.cpp` |
| **阶段一** | **G16-C2** | ✅ 已完成 | `RenderTarget` 新增 `clearColor` / `clearColorRect` / `clearDepthStencil` 引擎级门面；顺带修补 `D3D11Context::setRenderTarget(nullptr)` 判空 | `T3DRenderTarget.h/.cpp`、`T3DD3D11Context.cpp` |
| **阶段一** | **G16-C3** | ✅ 已完成 | `20-ComputeApp` 新增 `K38 clearColor RHI contract` 承接全部 RHI 状态隔离（`ColorMask=0 + scissor`）与负向契约测试 | `source/Samples/20-ComputeApp/ComputeCases.cpp` |
| **阶段一** | **G16-C4** | ✅ 已完成 | 清理 `OITApp.h/.cpp` 的全部 `RHIContext` 直调，改用 Core 门面（23 项 Core 自检双后端全绿）；同时将酒吧 51 只彩色酒瓶升级为双附件 MRT WBOIT（`RT0=RGBA16F`、`RT1=RGBA8`、共享深度），支持热键 `1/2/3/4/G/P` 与命令行 `--clear-mode=1..4` 实时对照正常 MRT 清屏、Alpha 写死 1、单色统一清 0 与 `clearColorRect` 实时屏幕矩形追踪 | `source/Samples/28-OITApp/OITApp.h/.cpp`、`OITBehaviour.h/.cpp`、`OITShaders.h/.cpp` |
| **阶段二** | **G16-C5** | 📋 待实施 | 补齐 `Material` / `RenderState` 的 `BlendConstant` 支持并推进 `Pipeline-OIT-Design-todo.md`（`E-05 ~ E-07`），彻底清空 `OITBehaviour.cpp` 历史 RHI 直调 | `T3DRenderState.h/.cpp`、`T3DForwardRenderPipeline.cpp`、`source/Samples/28-OITApp/OITBehaviour.*` |

### 5.2 实测验证记录（2026-12-17）

- **编译验收**：`T3DCore`、`T3DCoreEditor`、`D3D11Renderer`、`GL4Renderer`、`VKRenderer`、`NullRenderer`、`28-OITApp`、`20-ComputeApp`、`TinyEditor`（含 `rpp` 反射重新生成 `T3DCamera.generated.cpp`）全目标 Debug 编译通过；全仓库既有 `camera->setClearColor(ColorRGB(...))` 零改动兼容。
- **架构洁净度验收**：`source/Samples/28-OITApp/OITApp.h` 与 `OITApp.cpp` 已完全移除 `T3DRHIContext.h`、`T3DBlendState.h`、`getActiveRHIContext()`、`T3D_RENDER_STATE_MGR` 及全部裸 `ctx->*` 调用。
- **D3D11 实机运行**：
  - `20-ComputeApp`：`PASS K38 clearColor RHI contract`，总计 `37 passed, 0 failed, 0 skipped`；
  - `28-OITApp`：`G-16 ClearColor Core self-check summary -> PASS=23, FAIL=0, SKIP=0`，零 D3D11 Debug Layer error/warning。
- **GL4 实机运行（RTX 5060, OpenGL 4.5.0 NVIDIA 596.49）**：
  - `20-ComputeApp`：`PASS K38 clearColor RHI contract`，总计 `37 passed, 0 failed, 0 skipped`；
  - `28-OITApp`：`G-16 ClearColor Core self-check summary -> PASS=23, FAIL=0, SKIP=0`。
- **视觉效果实机验收（2026-12-18）**：
  - 酒吧 51 只彩色酒瓶（后柜双排 45 只 + 吧台 5 只 + 展柜 1 只）已接入双附件 MRT WBOIT，通过 Core 门面 `RenderTarget::clearColor(ColorArray)` / `RenderTarget::clearColor(ColorRGBA)` / `RenderTarget::clearColorRect` 驱动；
  - D3D11 与 OpenGL 4 四模式截图像素级一致：模式 1 彩色酒瓶通透叠色、模式 2（`RT0.alpha=1`）酒瓶明显变黑、模式 3（`clearColor(0)`）背景漆黑、模式 4（`clearColorRect` 实时追踪酒瓶屏幕包围盒）上下左右边界双后端完全重合；
  - 顺带验证了一个典型跨后端陷阱：计算 `ClearRect` 逻辑屏幕坐标须使用相机原始矩阵 `mCamera->getProjectionMatrix() * mCamera->getViewMatrix()`，避免复用已被 GL4 FBO 翻转 Y 的 `ctx->getProjViewMatrix()`。

### 5.3 验收标准（D3D11 & GL4 双后端）

1. **阶段一验收**：
   - `source/Samples/28-OITApp/OITApp.h` 与 `OITApp.cpp` 不再包含 `T3DRHIContext.h` 或任何 `RHIContext` / `T3D_RENDER_STATE_MGR` 直调；
   - 全仓库已有 `camera->setClearColor(ColorRGB(...))` 零改动编译通过；编辑器 Inspector 可编辑 `Camera::ClearColor` 的 Alpha 通道；
   - `20-ComputeApp` 在 D3D11 与 GL4 上 `K38 clearColor RHI contract` 全绿（0 failed）；
   - `28-OITApp` 在 D3D11 与 GL4 上实机运行：画面上直观可见按附件不同清屏色（含 `alpha = 0`）带来的半透明合成效果，引擎层补充读回自检全绿，D3D11 Debug Layer 与 GL Debug Context 均无 error / warning，退出 0 泄漏。
2. **阶段二验收**：
   - 整个 `source/Samples/28-OITApp/` 目录 100% 零 `RHIContext` 直调，满足 [`Pipeline-OIT-Design-todo.md`](Pipeline-OIT-Design-todo.md) §4.1 全部检查点。
