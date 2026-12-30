# `Graphics` 渲染门面单例与 `CameraEffectBehaviour` 管线解耦设计方案

> **登记日期**：2026-12-22
>
> **状态**：✅ 已完成（2026-12-22：`T3DGraphics` 单例直接基于 `RHIContext` 实现 `blit` 与 `copyTexture`（与 `RenderPipeline` 平行同级解耦），`CameraEffectBehaviour::onRenderImage` 签名收敛落地；`T3DCore` / `T3DCoreEditor` / `TinyEditor` / `24-SRGBApp` / `19-PostProcessingApp` / `23-HDRApp` 全量编译通过；D3D11 + GL4 双后端实机与读回验收通过）
>
> **整改优先级**：P1（Core 引擎分层基础能力建设；落地后全仓库后处理 Sample 彻底脱离 `ForwardRenderPipeline` 与 `RHIContext`）
>
> **背景与动机**：
> 在完成 [`SRGBApp-Core-Migration-todo.md`](samples/SRGBApp-Core-Migration-todo.md) 清理 `T3D_AGENT.getActiveRHIContext()` 直调后，代码复盘发现全仓库所有基于 `CameraEffectBehaviour` 的后处理与全屏测试 Sample（`24-SRGBApp`、`19-PostProcessingApp`、`23-HDRApp`）仍存在两处违背引擎分层设计原则的耦合：
> 1. **向下强转具体管线子类**：应用层普遍 `#include "Render/T3DForwardRenderPipeline.h"` 并执行 `static_cast<ForwardRenderPipeline &>(T3D_RENDER_PIPELINE).drawFullscreen(ctx, mat, src, dst)`；
> 2. **向应用层回调泄露底层 `RHIContext *`**：`CameraEffectBehaviour::onRenderImage(RHIContext *ctx, RenderTexture *src, RenderTexture *dst, RenderTexture *depth)` 将 RHI 上下文暴露给应用层脚本签名，而应用层本质上并不应接触 `RHIContext`。
>
> 对标 Unity Built-in（`Graphics.Blit(src, dst, mat)` + `OnRenderImage(RenderTexture src, RenderTexture dst)`）与 URP（`Blitter` / `CommandBuffer`）的分层思想，并严格遵循 Tiny3D 全引擎统一的子系统架构规范（`Object` + `Singleton<T>`，由 `Agent` 在引擎启动时创建、关闭时销毁，生命周期与引擎共生死）：**应用层只通过 `T3D_GRAPHICS`（`Graphics` 单例门面）发起管线无关的高层图形操作，绝不依赖具体管线实现类，也不透传底层 RHI 上下文**。本文档给出完整的 Core 层设计与全仓库迁移落地指南。
>
> **关联文件**：
> - Core（新增）：`source/Core/Include/Render/T3DGraphics.h`、`source/Core/Source/Render/T3DGraphics.cpp`（直接驱动 `RHIContext`，持有独立全屏三角形 VB 与顶点声明，不依赖 `RenderPipeline`）
> - Core（修改）：
>   - `source/Core/Include/Kernel/T3DAgent.h`、`source/Core/Source/Kernel/T3DAgent.cpp`（托管 `mGraphics` 生命周期、切换渲染器时清理 `mGraphics` 资源 + 帧录制窗口状态守卫）
>   - `source/Core/Include/Render/T3DForwardRenderPipeline.h`、`source/Core/Source/Render/T3DForwardRenderPipeline.cpp`（移除原 `drawFullscreen` 公有方法与 `mPostProcessVertexDecl`；`runCameraPostprocessing` 改为调用无 `ctx` 的 `effect->onRenderImage` 并在回调后 `invalidateRHIStateCache()`）
>   - `source/Core/Include/Behaviour/T3DCameraEffectBehaviour.h`、`source/Core/Source/Behaviour/T3DCameraEffectBehaviour.cpp`
>   - `source/Core/Include/T3DPrerequisites.h`、`source/Core/Include/T3DTypedef.h`、`source/Core/Include/Tiny3D.h`
> - Sample（迁移）：
>   - `source/Samples/24-SRGBApp/SRGBTestBehaviour.h/.cpp`
>   - `source/Samples/19-PostProcessingApp/{Copy,Grayscale,Tint,Invert}EffectBehaviour.h/.cpp`
>   - `source/Samples/23-HDRApp/HDRBloomTonemapBehaviour.h/.cpp`
> - 关联文档：
>   - [`Camera-PostProcess-Design-todo.md`](Camera-PostProcess-Design-todo.md)
>   - [`Texture-Update-Core-And-Sample-Design-todo.md`](Texture-Update-Core-And-Sample-Design-todo.md)
>   - [`RHI-D3D11-Modern-Engine-Gaps-todo.md`](RHI-D3D11-Modern-Engine-Gaps-todo.md)（§7.1 第 11 条）
>   - [`samples/SRGBApp-Core-Migration-todo.md`](samples/SRGBApp-Core-Migration-todo.md)、[`samples/HDRApp-Core-Migration-todo.md`](samples/HDRApp-Core-Migration-todo.md)

---

## 1. 现状盘点与架构问题

### 1.1 全仓库耦合点扫描

截至 2026-12-22，全仓库共有 **6 个 Sample 文件**直接依赖 `ForwardRenderPipeline::drawFullscreen` 或 `CameraEffectBehaviour::onRenderImage(RHIContext *, ...)`：

| 类别 | 文件 | 当前写法 | 存在问题 |
|---|---|---|---|
| **后处理 / 全屏测试 Sample** | `source/Samples/24-SRGBApp/SRGBTestBehaviour.h/.cpp` | `#include "Render/T3DForwardRenderPipeline.h"`<br>`static_cast<ForwardRenderPipeline &>(T3D_RENDER_PIPELINE).drawFullscreen(ctx, ...)` | 向下强转具体管线子类；被迫把离屏校验 RT 绘制塞进 `onRenderImage` 蹭 `ctx` |
| **后处理 Sample** | `source/Samples/19-PostProcessingApp/GrayscaleEffectBehaviour.h/.cpp`<br>`TintEffectBehaviour.h/.cpp`<br>`InvertEffectBehaviour.h/.cpp` | `#include "Render/T3DForwardRenderPipeline.h"`<br>`static_cast<ForwardRenderPipeline &>(T3D_RENDER_PIPELINE).drawFullscreen(ctx, mMaterial.get(), src, dst)` | 3 个效果类各自复制同样的强转模板代码 |
| **后处理 Sample** | `source/Samples/19-PostProcessingApp/CopyEffectBehaviour.h/.cpp` | `onRenderImage(RHIContext *ctx, ...)` 内调用 `blitCopy(ctx, src, dst)` | 签名暴露 `RHIContext *` |
| **HDR Sample** | `source/Samples/23-HDRApp/HDRBloomTonemapBehaviour.h/.cpp` | `#include "Render/T3DForwardRenderPipeline.h"`<br>`static_cast<ForwardRenderPipeline &>(T3D_RENDER_PIPELINE).drawFullscreen(ctx, ...)`<br>（以及阶段二待迁移的 `runComputeChain(ctx)`） | 全屏 Pass 强耦合 `ForwardRenderPipeline`；Compute 链在 `T3-3` 落地前暂需过渡方案（见 §3.5） |

> **说明（范围外登记）**：`source/Samples/26-OcclusionCullingApp/OcclusionCullingBehaviour.cpp:29, 192` 引入 `T3DForwardRenderPipeline.h` 是为了 `dynamic_cast<ForwardRenderPipeline *>` 查询 `getOcclusionStats(camera)`，属于管线统计接口上移至 `RenderPipeline` 基类的独立议题，不混入本文档改动，可另行单列清理。

### 1.2 暴露出的 4 个 Core 层设计缺陷

1. **将管线无关的即刻全屏绘制错误绑定在 `ForwardRenderPipeline` 上**：原实现把全屏三角形绘制方法 `drawFullscreen` 放在 `ForwardRenderPipeline` 子类，迫使应用层 `static_cast<ForwardRenderPipeline &>(T3D_RENDER_PIPELINE)`。全屏 Blit 与场景渲染管线策略（Forward / Deferred / Custom）完全无关，不应耦合到任何 `RenderPipeline` 子类甚至 `RenderPipeline` 基类。
2. **`CameraEffectBehaviour` 门面不对称且泄露 `RHIContext *`**：基类只封装了无材质的 `blitCopy(ctx, src, dst)`，未提供带材质全屏绘制能力，倒逼所有派生类直接引用 `ForwardRenderPipeline`；同时回调签名强行透传 `RHIContext *ctx`，诱导应用层直接操作 RHI 状态。
3. **缺少管线无关的高层图形门面单例**：Tiny3D 所有核心子系统（`T3D_AGENT`、`T3D_ASSET_MGR`、`T3D_TEXTURE_MGR`、`T3D_SCENE_MGR`、`T3D_RENDER_PIPELINE` 等）均以 `Singleton<T>` 形式由 `Agent` 统一托管生命周期；当前缺少对应的 `T3D_GRAPHICS`（`Graphics` 单例）承接全屏 Blit、纹理拷贝及后续临时 RT / Compute 派发等高层图形能力。
4. **旧 `drawFullscreen` 的隐蔽采样器覆写副作用**：`T3DForwardRenderPipeline.cpp:4003` 无条件将 `src->setSamplerDesc` 强制覆写为 `Point + Clamp + MipNone`，导致上层（如 `HDRBloomTonemapBehaviour.cpp:189` 注释所述）无法直接让 `_MainTex` 使用双线性过滤，且会意外篡改调用方已配置的采样器状态。

---

## 2. 总体架构与职责边界

### 2.1 分层调用关系

```text
应用层 / Sample（24-SRGBApp / 19-PostProcessingApp / 23-HDRApp / 未来业务脚本）
  │  （零 #include "Render/T3DForwardRenderPipeline.h"、零 RHIContext * 依赖）
  ├── CameraEffectBehaviour::onRenderImage(RenderTexture *src, RenderTexture *dst, RenderTexture *depth)
  ├── Application::onRender() / 其他帧录制窗口回调
  ▼
引擎高层即刻图形门面单例：Tiny3D::Graphics（T3D_GRAPHICS，继承 Object + Singleton<Graphics>）
  │  （与 RenderPipeline 平行同级，由 Agent::initManagers() 创建、Agent::~Agent() / setActiveRHIRenderer() 销毁资源）
  ├── T3D_GRAPHICS.blit(Texture *src, RenderTexture *dst, Material *material = nullptr)
  ├── T3D_GRAPHICS.copyTexture(Texture *src, Texture *dst, ...)
  ▼
底层图形抽象层：RHIContext + Material / PassInstance / RenderState + Texture / RenderTexture
  └── 直接在活跃 RHIContext 上执行 ctx->blit 或全屏三角形 Pass（完全独立于 Forward/Deferred RenderPipeline）
```

> **为什么 `Graphics` 与 `RenderPipeline` 平行同级、直接调用 `RHIContext`，而不是绕道 `RenderPipeline`？**
> 1. **天然管线无关**：全屏 Blit 只涉及「3 顶点 NDC 全屏三角形 + 材质 Pass + 目标 RenderTarget」，与前向光照、延迟 G-Buffer、阴影级联、合批队列等管线策略毫无关系。直接落地在 `Graphics` 中后，未来新增 `DeferredRenderPipeline` 或自定义管线均零重复代码即可原生支持 `T3D_GRAPHICS.blit`。
> 2. **避免场景管线状态污染**：`ForwardRenderPipeline::setupRenderState` 内部夹带场景相机的 `mActiveCameraReversedZ` 深度比较翻转与编辑器 `Wireframe` 线框覆写。由 `Graphics` 直接按材质自身的 `RenderState` 下发到 `RHIContext`，可确保后处理/全屏 Blit 永远纯净、不受场景相机状态干扰。
> 3. **与 Unity 架构一致**：Unity 的 `Graphics.Blit` 属于引擎即刻图形命令层，与 SRP/Built-in 场景渲染管线平行，并不要求每个管线重复实现一套 Blit。
> 4. **与 `ForwardRenderPipeline` 缓存安全协作**：`ForwardRenderPipeline::runCameraPostprocessing` 在用户回调执行完毕后显式调用 `invalidateRHIStateCache()`，彻底杜绝外部通过 `T3D_GRAPHICS.blit` 修改 `RHIContext` 后管线命中脏状态缓存的风险。

### 2.2 为什么 `Graphics` 设计为 `Singleton<Graphics>` 而非纯静态工具类

1. **与 Tiny3D 全引擎架构风格严格一致**：引擎中所有核心门面（`Agent`、`AssetManager`、`RenderPipeline`、`TextureManager`、`SceneManager`、`ShaderManager`、`MaterialManager` 等）全部继承自 `Object` 与 `Singleton<T>`，并通过 `T3D_*` 宏访问。
2. **明确的 GPU 资源生命周期边界（与引擎及 RHI 渲染器共生死）**：`Graphics` 内部惰性持有 `mFullscreenVB`（3 顶点全屏三角形顶点缓冲）与 `mBlitVertexDecl`（全屏顶点声明）。通过 `Agent` 在引擎启动时创建、在 `~Agent()` 与 `setActiveRHIRenderer()` 时确定性调用 `mGraphics->destroy()` 释放 GPU 资源，彻底规避静态析构顺序不确定（SIOF）与切换后端后旧设备资源残留问题。
3. **支持后续有状态扩展**：`Graphics` 单例未来天然可承接全屏默认拷贝材质、通用临时 RT 缓存、统计计数、Compute 派发默认状态等需要跟随引擎生命周期管理的能力，无需推翻接口设计。

### 2.3 三个图像搬运/绘制门面的职责边界

为避免与既有的 `Texture::blitTo` / `Texture::copyTo` 语义重叠，明确三者分工：

| 接口 | 所属层次 | 核心语义 | 是否支持材质 Shader | 底层实现 | 典型场景 |
|---|---|---|---|---|---|
| **`T3D_GRAPHICS.blit(src, dst, mat)`** | 高层即刻图形门面单例 | 全屏渲染/后处理 Blit（`mat == nullptr` 时为 RT 纯拷贝；`mat != nullptr` 且允许 `src == nullptr` 时执行全屏三角形 Pass） | **支持**（`Material` + `ForwardBase` Pass） | 直调 `RHIContext`（`ctx->blit` 或全屏三角形 + `PassInstance::bind` + `ctx->reset()`） | 相机后处理链、Tone Mapping、Bloom 降/升采样、测试图/LUT 离屏生成 |
| **`Texture::blitTo(dst, ...)`** | 纹理资源门面 | 纹理到纹理的 GPU 硬件缩放/跨格式/指定子资源拷贝（含 Cubemap 6 面或单面、局部矩形） | 不支持 | 直转 `ctx->blit` | `31-ReflectionProbeApp` 环境图缩放、`29-TextureUpdateApp` 动态纹理回拷 |
| **`Texture::copyTo(dst, ...)`** / **`T3D_GRAPHICS.copyTexture(...)`** | 纹理资源 / 图形门面 | 同格式同采样数精确子资源/三维盒拷贝（含 BC 压缩格式、无缩放） | 不支持 | 直转 `ctx->copyTexture` | `32-HiZOcclusionApp` 深度拷入 mip0、压缩块搬运 |

---

## 3. Core 层详细设计

### 3.1 `Graphics` 单例门面（`T3DGraphics.h/.cpp`）

新增文件：
- `source/Core/Include/Render/T3DGraphics.h`
- `source/Core/Source/Render/T3DGraphics.cpp`

配套基础声明改动：
- `source/Core/Include/T3DPrerequisites.h`：在 `// Render` 区块增加前向声明 `class Graphics;`；
- `source/Core/Include/T3DTypedef.h`：增加智能指针声明 `T3D_DECLARE_SMART_PTR(Graphics);`；
- `source/Core/Include/Tiny3D.h`：在 `// Render` 区块增加 `#include <Render/T3DGraphics.h>`。

头文件接口设计（严格对齐 `AssetManager` / `RenderPipeline` 的 `Object + Singleton<T>` 风格）：

```cpp
#ifndef __T3D_GRAPHICS_H__
#define __T3D_GRAPHICS_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include "Render/T3DRenderConstant.h"


namespace Tiny3D
{
    /**
     * \brief 管线无关的高层即刻图形绘制与纹理操作门面单例（对标 Unity Graphics）
     * \remarks 由 Agent 在引擎启动（initManagers）时创建、引擎关闭（~Agent）及切换渲染器时销毁资源，
     *          生命周期与引擎共生死。与 RenderPipeline 平行同级，直接坐落在 RHIContext 与 Material/Texture 之上，
     *          使应用层与 Sample 彻底隔离具体管线子类（如 ForwardRenderPipeline）及底层 RHIContext。
     */
    class T3D_ENGINE_API Graphics
        : public Object
        , public Singleton<Graphics>
    {
    public:
        static GraphicsPtr create();
        ~Graphics() override;

        /// 释放持有的全屏顶点缓冲与顶点声明等 GPU 资源（幂等，下次 blit 时惰性重建）
        void destroy();

        /// 将 src 拷贝或经 material 全屏 Pass 绘制到 dst（必须在有效帧录制窗口内调用）
        TResult blit(Texture *src, RenderTexture *dst, Material *material = nullptr);

        /// GPU 侧同格式精确纹理拷贝（转发至 src->copyTo(dst, ...)）
        TResult copyTexture(Texture *src, Texture *dst,
            const TextureSubresource &srcSubresource = TextureSubresource(),
            const TextureSubresource &dstSubresource = TextureSubresource(),
            const TextureBox &srcBox = TextureBox(),
            uint32_t dstX = 0, uint32_t dstY = 0, uint32_t dstZ = 0);

    protected:
        Graphics() = default;
        TResult ensureFullscreenVB();
        TResult drawFullscreen(RHIContext *ctx, Material *material, Texture *src, RenderTexture *dst);

    protected:
        VertexBufferPtr         mFullscreenVB {nullptr};
        VertexDeclarationPtr    mBlitVertexDecl {nullptr};
        ShaderVariant          *mBlitVertexDeclShader {nullptr};
    };

    #define T3D_GRAPHICS    (Graphics::getInstance())

    T3D_EXTERN_SINGLETON(Graphics)
}


#endif  /*__T3D_GRAPHICS_H__*/
```

`T3DGraphics.cpp` 实现要点：
- 文件顶部实例化单例：`T3D_INSTANTIATE_SINGLETON(Graphics)`；
- `Graphics::create()`：`return T3D_NEW Graphics();`；
- `Graphics::~Graphics()`：调用 `destroy()` 兜底；
- `Graphics::destroy()`：释放 `mFullscreenVB = nullptr; mBlitVertexDecl = nullptr; mBlitVertexDeclShader = nullptr;`（幂等，支持切换渲染器后下次 `blit()` 自动惰性重建）；
- `Graphics::blit(Texture *src, RenderTexture *dst, Material *material)` 直接驱动 `RHIContext`：
  1. **帧录制窗口守卫**：检查 `T3D_AGENT.isInRenderFrame()`，非帧录制窗口打 `ERROR` 返回 `T3D_ERR_FAIL`；
  2. **获取活跃 RHI 上下文**：通过 `RHIContext *ctx = T3D_AGENT.getActiveRHIContext().get();` 获取主线程录制上下文（无论单线程还是 `T3D_ENABLE_RHI_THREAD=1`，该 `ctx` 均与 `mRenderPipeline->render(ctx)` 为同一命令录制上下文，在 `onRenderImage` 和 `Application::onRender` 中调用均保证严格命令顺序）；
  3. **`material == nullptr` 分支（纯拷贝）**：校验 `src != nullptr && dst != nullptr`，创建 `RenderTargetPtr rt = RenderTarget::create(dst)`，执行 `ctx->blit(src, rt.get())` 并 `ctx->reset()`；
  4. **`material != nullptr` 分支（`drawFullscreen` 全屏三角形 Pass）**：
     - `ensureFullscreenVB()` 惰性创建 3 顶点全屏三角形 VB：`(-1,-1,1), (3,-1,1), (-1,3,1)`；
     - 校验 `material->getCurrentTechnique()`、`ForwardBase` Pass 与顶点着色器 `ShaderVariantInstance`，按需创建/复用 `mBlitVertexDecl`；
     - **支持 `src == nullptr` 且修复采样器无条件覆写**：当 `src != nullptr` 时，若尚未设置采样器则补建 `Point + Clamp + MipNone` 缺省采样器；若已有采样器且 `getTextureMipmapCount(src) <= 1 && MipFilter != kNone`，则**仅修正 `MipFilter = kNone`**，完整保留调用方的 `MinFilter` / `MagFilter` / `AddressU/V/W`，再调用 `material->setTexture("_MainTex", src->getUUID())`；
     - 创建 `RenderTargetPtr rt = RenderTarget::create(dst)`，依次设置 `ctx->setRenderTarget(rt)`、默认 `Viewport`、`ctx->clearColor(ColorRGB::BLACK)`；
     - **纯净渲染状态**：取 `pass->getPass()->getRenderState()`（为空回退至 `tech->getTechnique()->getRenderState()`），直接向 `ctx` 下发 `BlendState`、`DepthStencilState`、`RasterizerState` 以及 `ctx->setBlendConstant(material->getBlendConstant())`，不受场景相机的 `mActiveCameraReversedZ` 或线框覆写污染；
     - 执行 `pass->bind(ctx, material)`、`ctx->beginPass()`、`setPrimitiveType(kTriangleList)`、`setVertexDeclaration(mBlitVertexDecl)`、`setVertexBuffer(0, mFullscreenVB.get(), sizeof(Vector3), 0)`、`ctx->render(3, 0)`、`ctx->endPass()`、`ctx->reset()`。
- `Graphics::copyTexture(...)`：校验 `src != nullptr && dst != nullptr`，直接转发 `src->copyTo(dst, srcSubresource, dstSubresource, srcBox, dstX, dstY, dstZ)`。

> **二期预留扩展（本期不实现，依托 `Singleton<Graphics>` 生命周期自然演进）**：
> - `T3D_GRAPHICS.blit(Texture *src, RenderTexture *dst, Material *material, const String &passName)`（支持多 Pass 后处理材质）；
> - `T3D_GRAPHICS.dispatchCompute(Material *material, uint32_t groupsX, uint32_t groupsY, uint32_t groupsZ)`（衔接 [`T3-3-Material-Pass-ComputeStage-Plan-todo.md`](T3-3-Material-Pass-ComputeStage-Plan-todo.md) 与 `23-HDRApp` 阶段二）；
> - `T3D_GRAPHICS.getTemporaryRT(...)` / `releaseTemporaryRT(...)`（将临时 RT 池统一收口为引擎级临时 RT 门面）。

### 3.2 `Agent` 托管 `Graphics` 生命周期与帧录制守卫（`T3DAgent.h/.cpp`）

1. **成员与访问器（`T3DAgent.h`）**：
   - 新增成员 `GraphicsPtr mGraphics {nullptr};`、访问器 `Graphics *getGraphics() const;` 及帧录制查询 `bool isInRenderFrame() const;`（对应 `bool mIsInRenderFrame {false};`）。
2. **创建时机（`Agent::initManagers()`）**：
   - 紧跟在 `mRenderPipeline = ForwardRenderPipeline::create();` 之后创建 `mGraphics = Graphics::create();`，确保早于 `applicationDidFinishLaunching`，整个应用运行期间 `T3D_GRAPHICS` 始终有效。
3. **销毁与切换渲染器时机（`Agent::~Agent()` & `Agent::setActiveRHIRenderer()`）**：
   - 在 `Agent::~Agent()` 中于 `mRenderPipeline->destroy()` 之前、`mRenderBufferMgr = nullptr` 之前执行 `mGraphics->destroy(); mGraphics = nullptr;`；
   - 在 `Agent::setActiveRHIRenderer()` 切换后端销毁旧 `mActiveRHIRenderer` 之前，同样先执行 `if (mGraphics != nullptr) mGraphics->destroy();`，确保旧设备的 `mFullscreenVB` / `mBlitVertexDecl` 被干净释放并在新后端首次 `blit` 时自动重建。
4. **帧录制窗口守卫（`Agent::renderOneFrame`）**：
   - 在 `ctx->beginRender();` 之后通过局部 RAII `RenderFrameGuard` 将 `mIsInRenderFrame` 置 `true`，在 `ctx->endRender();` 之前自动复位为 `false`。
   - 防止应用层误在 `onAwake()` / `onUpdate()` 中调用 `T3D_GRAPHICS.blit(...)`（Vulkan 下无活跃 CommandBuffer 会触发崩溃）。

### 3.3 `RenderPipeline` 与 `ForwardRenderPipeline` 清理（`T3DForwardRenderPipeline.h/.cpp`）

- **`RenderPipeline` 基类保持纯净**：无需向 `RenderPipeline` 添加任何 `blit` 虚函数，场景渲染管线专注于场景裁剪、排序、光照、阴影与后处理链编排。
- **`ForwardRenderPipeline` 清理**：
  - 移除原公有方法 `drawFullscreen(...)` 以及仅服务于它的 `mPostProcessVertexDecl` / `mPostProcessVertexDeclShader`（含 `destroy()` 中对应清理）；
  - 保留 `mSkyboxVB` 与 `ensureFullscreenVB()`（仍被天空盒与 OIT Resolve Pass 使用）；
  - 在 `runCameraPostprocessing(...)` 循环结束后显式调用 `invalidateRHIStateCache()`，避免用户回调通过 `T3D_GRAPHICS.blit` 直接操作 `RHIContext` 后导致管线后续渲染命中过期的状态缓存。

### 3.4 `CameraEffectBehaviour` 签名收敛（`T3DCameraEffectBehaviour.h/.cpp`）

1. **移除回调签名中的 `RHIContext *ctx`**，完全对齐 Unity `OnRenderImage` 模型：
   ```cpp
   virtual void onRenderImage(RenderTexture *src,
                              RenderTexture *dst,
                              RenderTexture *depth) = 0;
   ```
2. **清理基类 `protected` 辅助方法与 RHI 依赖**：
   - 从 `T3DCameraEffectBehaviour.cpp` 中彻底删除 `#include "RHI/T3DRHIContext.h"`；
   - 移除旧 `blitCopy(RHIContext *ctx, RenderTexture *src, RenderTexture *dst)`，所有派生类统一调用 `T3D_GRAPHICS.blit(src, dst)`（纯拷贝）与 `T3D_GRAPHICS.blit(src, dst, mat)`（带材质全屏绘制），避免维护两套语义重叠的入口。
3. **同步修改管线调用点**：
   - `source/Core/Source/Render/T3DForwardRenderPipeline.cpp:3785`：
     ```cpp
     effect->onRenderImage(cur, dst, depth);
     ```
4. **关于 `HDRBloomTonemapBehaviour` 的 Compute 链过渡策略（重要）**：
   - `HDRBloomTonemapBehaviour::onRenderImage` 在 `mUseCompute == true` 时仍依赖 `runComputeChain(ctx)`（属 [`HDRApp-Core-Migration-todo.md`](samples/HDRApp-Core-Migration-todo.md) 阶段二，前置依赖 `T3-3` Material Compute Stage）。
   - 为避免本方案被 `T3-3` 长期阻塞，采用**干净的过渡策略**：
     - `HDRBloomTonemapBehaviour` 立即切换为新签名 `onRenderImage(RenderTexture *src, RenderTexture *dst, RenderTexture *depth)`，移除 `#include "Render/T3DForwardRenderPipeline.h"` 与全部 `static_cast<ForwardRenderPipeline &>`，所有全屏 Pass（Prefilter、PS 降/升采样链、Tonemap、Fallback 拷贝）统一改用 `T3D_GRAPHICS.blit(...)`；
     - 仅在 `runComputeChain()` 内部临时通过 `RHIContext *ctx = T3D_AGENT.getActiveRHIContext();` 获取上下文（加注释指向 `HDRApp-Core-Migration-todo.md` 阶段二），待 `T3-3` + `T3D_GRAPHICS.dispatchCompute` 落地后彻底消除。
5. **关于 `CameraBehaviour::onPreRender(RHIContext *)` / `onPostRender(RHIContext *)` 的边界说明**：
   - 目前 `27-SoftParticleApp`、`30-ClearColorMRTApp` 等尚未完成 P1/P2 整改的 Sample 仍在 `CameraBehaviour::onPostRender(RHIContext *ctx)` 中直接使用 `ctx`，故**本期不改动 `CameraBehaviour` 签名**，避免扩大破坏面；待其余 Sample 迁回 Core 后再单独移除 `CameraBehaviour` 的 `RHIContext *` 参数。

---

## 4. 受影响 Sample 迁移清单

### 4.1 `24-SRGBApp`（`source/Samples/24-SRGBApp/SRGBTestBehaviour.h/.cpp`）

1. 移除 `#include "Render/T3DForwardRenderPipeline.h"`，引入 `#include "Render/T3DGraphics.h"`（或经 `<Tiny3D.h>` 间接引入）。
2. 修改 `SRGBTestBehaviour::onRenderImage` 签名与实现：
   ```cpp
   void SRGBTestBehaviour::onRenderImage(RenderTexture *src,
                                         RenderTexture *dst,
                                         RenderTexture * /*depth*/)
   {
       if (!mReady)
       {
           T3D_GRAPHICS.blit(src, dst);
           return;
       }

       for (uint32_t i = 0; i < 2; ++i)
       {
           T3D_GRAPHICS.blit(nullptr, mStoreTargets[i], mStoreMaterials[i]);
       }

       for (Check &check : mChecks)
       {
           if (check.material != nullptr)
           {
               T3D_GRAPHICS.blit(nullptr, static_cast<RenderTexture *>(check.target.get()), check.material);
           }
       }

       T3D_GRAPHICS.blit(nullptr, dst, mCompositeMaterial);
       ++mFramesRendered;
   }
   ```
   > **收益**：`24-SRGBApp` 的 Pattern / Composite 着色器全部采样自显式绑定的 `_SrcTex` / `_Atlas*` / `_Store*` / `_Checker*`，并不读 `_MainTex`。支持 `src == nullptr` 后，不再需要无意义地把相机空画面 `src` 绑进 `_MainTex` 并修改其采样器。
3. **可选加分优化**：由于 `T3D_GRAPHICS.blit` 同样支持在 `Application::onRender()` 内调用，`24-SRGBApp` 后续可将静态的 `mChecks` 离屏绘制移出每帧 `onRenderImage`，改为在第 3 帧 `onRender()` 中按「`T3D_GRAPHICS.blit` 填充校验 RT -> `Texture::map` 读回」顺序一次性执行，减少非必要每帧重绘（本期实现可先保持 `onRenderImage` 行为 100% 等价，再视需要优化）。

### 4.2 `19-PostProcessingApp`（4 个 EffectBehaviour）

涉及文件：
- `source/Samples/19-PostProcessingApp/CopyEffectBehaviour.h/.cpp`
- `source/Samples/19-PostProcessingApp/GrayscaleEffectBehaviour.h/.cpp`
- `source/Samples/19-PostProcessingApp/TintEffectBehaviour.h/.cpp`
- `source/Samples/19-PostProcessingApp/InvertEffectBehaviour.h/.cpp`

改动统一且极简：
1. 删除 3 个材质效果 `.cpp` 中的 `#include "Render/T3DForwardRenderPipeline.h"`；
2. 4 个类的 `onRenderImage` 均去掉 `RHIContext *ctx` 参数；
3. `CopyEffectBehaviour` 改为 `T3D_GRAPHICS.blit(src, dst);`；
4. `Grayscale` / `Tint` / `Invert` 改为：
   ```cpp
   if (mMaterial == nullptr)
   {
       T3D_LOG_WARNING(LOG_TAG_RENDER, "...: no material, blit copy this=%p", this);
       T3D_GRAPHICS.blit(src, dst);
       return;
   }
   T3D_GRAPHICS.blit(src, dst, mMaterial.get());
   ```
5. **Android 同步核查**：`19-PostProcessingApp/Android` 复用同一套 `EffectBehaviour` 源码，修改后需确认 Android NDK 编译同步通过（无单独副本遗漏）。

### 4.3 `23-HDRApp`（`source/Samples/23-HDRApp/HDRBloomTonemapBehaviour.h/.cpp`）

1. 删除 `#include "Render/T3DForwardRenderPipeline.h"` 与 `ForwardRenderPipeline &pipeline = static_cast<ForwardRenderPipeline &>(...)`；
2. 修改 `onRenderImage(RenderTexture *src, RenderTexture *dst, RenderTexture *depth)` 签名；
3. 所有 `pipeline.drawFullscreen(ctx, mat, s, d)` 替换为 `T3D_GRAPHICS.blit(s, d, mat)`，降级路径替换为 `T3D_GRAPHICS.blit(src, dst)`；
4. `runComputeChain()` 改为无参，内部暂通过 `RHIContext *ctx = T3D_AGENT.getActiveRHIContext();` 取上下文，并在 `HDRApp-Core-Migration-todo.md` 同步更新现状表（将 H1/H2/阶段一与本文档进展对齐）；
5. **重点验证**：因 `Graphics::blit` 修复了采样器无条件覆写（不再把 `_MainTex` 强改成 Point），需确认 `HDRBloomTonemapBehaviour` 的 PS 降/升采样链中 `mLevels[i]` / `mUpsampled[i]` 原本设置的采样器（`FilterOptions::kLinear` / `kPoint`）在 D3D11 与 GL4 下画面完全正常无黑屏、无采样伪影。

---

## 5. 实施步骤

| 步骤 | 内容 | 涉及模块 |
|---|---|---|
| **Step 1** | 新增 `T3DGraphics.h/.cpp`（`Object + Singleton<Graphics>` + `T3D_GRAPHICS` 宏），直接基于 `RHIContext` 实现 `blit`（纯拷贝与全屏三角形 Pass、单 mip 采样器保护）与 `copyTexture`，并接入 `T3DPrerequisites.h`、`T3DTypedef.h`、`Tiny3D.h` | `T3DGraphics.h/.cpp`、`T3DPrerequisites.h`、`T3DTypedef.h`、`Tiny3D.h` |
| **Step 2** | 在 `Agent` 增加 `mGraphics` 托管生命周期（`initManagers` 创建、`~Agent` 与 `setActiveRHIRenderer` 销毁释放 GPU 资源）、`getGraphics()` 访问器及 `mIsInRenderFrame` RAII 守卫 | `T3DAgent.h/.cpp` |
| **Step 3** | 从 `ForwardRenderPipeline` 移除原 `drawFullscreen` 公有方法与 `mPostProcessVertexDecl`；在 `runCameraPostprocessing` 末尾调用 `invalidateRHIStateCache()` 防止外部 `Graphics::blit` 留下过期管线缓存 | `T3DForwardRenderPipeline.h/.cpp` |
| **Step 4** | 重新运行 CMake configure 使 `T3DCore` Runtime 与 Editor 工程均纳入 `T3DGraphics.h/.cpp`（`Runtime/CMakeLists.txt` 与 `Editor/CMakeLists.txt` 均通过目录通配收集 `Include/Render` 与 `Source/Render`） | CMake |
| **Step 5** | 收敛 `CameraEffectBehaviour::onRenderImage` 签名，移除 `T3DCameraEffectBehaviour.cpp` 对 `T3DRHIContext.h` 的依赖与旧 `blitCopy`，同步更新 `T3DForwardRenderPipeline.cpp:3785` 调用点 | `T3DCameraEffectBehaviour.h/.cpp`、`T3DForwardRenderPipeline.cpp` |
| **Step 6** | 迁移 `24-SRGBApp`、`19-PostProcessingApp`（4 个 EffectBehaviour）、`23-HDRApp`；检查 `ReflectionPreprocessor` 自动重新生成的 `*.generated.cpp` 无异常；完成编译与双后端实机验收 | `24-SRGBApp`、`19-PostProcessingApp`、`23-HDRApp` |
| **Step 7** | 同步更新 [`Camera-PostProcess-Design-todo.md`](Camera-PostProcess-Design-todo.md)、[`RHI-D3D11-Modern-Engine-Gaps-todo.md`](RHI-D3D11-Modern-Engine-Gaps-todo.md)（§7.1 补充「禁止 Sample 向下强转具体管线子类」条款）、[`samples/SRGBApp-Core-Migration-todo.md`](samples/SRGBApp-Core-Migration-todo.md) 与 [`samples/HDRApp-Core-Migration-todo.md`](samples/HDRApp-Core-Migration-todo.md) | `doc/todo/*` |

---

## 6. 风险点与边界防护

1. **单例生命周期与销毁顺序**：
   - `Agent::~Agent()` 中 `mGraphics->destroy(); mGraphics = nullptr;` 位于 `mRenderPipeline->destroy()` 与 `mRenderBufferMgr = nullptr` 之前；
   - `Agent::setActiveRHIRenderer()` 切换 RHI 后端前同样先调用 `mGraphics->destroy()`，确保旧设备下的 `mFullscreenVB` 与 `mBlitVertexDecl` 及时释放，无悬空或 `ObjectTracer` 泄漏。
2. **GL4 单 mip `RenderTexture` 采样黑屏风险**：
   - OpenGL 4 上若一张无 mip 链的 `RenderTexture` 绑定了 `MipFilter = kLinear`（对应 `GL_LINEAR_MIPMAP_LINEAR`），纹理被视为不完整（incomplete），采样恒返回 `(0, 0, 0, 1)`。
   - 防护：`Graphics::drawFullscreen` 在绑定 `src` 到 `_MainTex` 前，若尚未设置采样器则补建默认 `Point + Clamp + MipNone` 采样器；否则当 `getTextureMipmapCount(src) <= 1 && MipFilter != kNone` 时仅安全覆写 `MipFilter = FilterOptions::kNone`（保留 `MinFilter` / `MagFilter` / `Address*`）。
3. **与 `ForwardRenderPipeline` 状态缓存的一致性（GL4 / D3D11）**：
   - `Graphics::blit` 的纯拷贝路径（`material == nullptr`）与全屏 Pass 路径末尾均调用 `ctx->reset()`，不留脏绑定；同时 `ForwardRenderPipeline::runCameraPostprocessing` 在用户后处理回调链完成后调用 `invalidateRHIStateCache()`，避免后续相机或 `UISystem::kOverlay` 误用过期的管线缓存。
4. **录制窗口外误调用 `T3D_GRAPHICS.blit`（Vulkan / RHI 线程风险）**：
   - 若调用方在 `onAwake()` / `onUpdate()` 中调用 `T3D_GRAPHICS.blit`，此时尚未执行 `ctx->beginRender()`，Vulkan 下不存在活跃 CommandBuffer。
   - 防护：通过 `T3D_AGENT.isInRenderFrame()` 在入口拦停并打印明确 `ERROR` 日志，引导调用方迁至 `onRenderImage` 或 `Application::onRender`。
5. **RTTI 反射代码重新生成**：
   - `CameraEffectBehaviour` 及其派生类均带 `TCLASS()`，修改 `onRenderImage` 参数列表后确保 `ReflectionPreprocessor` 正常运行无报错（`ERROR [0]`）。
6. **编辑器与多配置构建**：
   - 除 `T3DCore` Runtime 外，需同步确认 `T3DCore` Editor（`source/Core/Editor/CMakeLists.txt`）也正确收录 `T3DGraphics.h/.cpp` 且正确导出 `T3D_EXTERN_SINGLETON(Graphics)` 符号，避免 DLL 链接报未解析外部符号。

---

## 7. 验收清单

### 7.1 静态检查

1. 在 `source/Samples/24-SRGBApp/`、`source/Samples/19-PostProcessingApp/`、`source/Samples/23-HDRApp/` 下全局搜索：
   - `T3DForwardRenderPipeline`：匹配数为 **`0`**；
   - `drawFullscreen`：匹配数为 **`0`**；
   - `onRenderImage\s*\(\s*RHIContext`：全 `source/` 目录匹配数为 **`0`**。
2. 在 `source/Core/Source/Behaviour/T3DCameraEffectBehaviour.cpp` 中搜索 `T3DRHIContext`：匹配数为 **`0`**。
3. 确认 `T3DGraphics.h/.cpp` 完整包含 `public Object, public Singleton<Graphics>`、`T3D_GRAPHICS`、`T3D_EXTERN_SINGLETON(Graphics)` / `T3D_INSTANTIATE_SINGLETON(Graphics)`，且在 `Agent::initManagers()` 创建、在 `Agent::~Agent()` 逆序销毁。

### 7.2 编译验收

- `T3DCore`、`24-SRGBApp`、`19-PostProcessingApp`、`23-HDRApp` 在 Windows（VS2019 Debug）全部零错误编译通过；`ReflectionPreprocessor` 报告 `ERROR [0]`。
- 若启用 Editor 构建目标，确认 `T3DCoreEditor` / `TinyEditor` 链接通过。

### 7.3 功能与视觉实机验收（D3D11 + GL4 双后端）

| Sample | D3D11 验收标准 | GL4 验收标准 |
|---|---|---|
| **`24-SRGBApp`** | 第 3 帧读回 `8 passed, 0 failed, 0 skipped`；四行测试图视觉与整改前一致；退出无 `ObjectTracer` 泄漏 | 第 3 帧读回 `7 passed, 0 failed, 1 skipped`（UAV 项按能力表 SKIP）；画面正常；退出无泄漏 |
| **`19-PostProcessingApp`** | 默认及各预设热键切换（原图拷贝、灰度、反相、染色、效果链叠加）画面正确，日志无 `ERROR` | 同左，重点确认单 mip 临时 RT 无黑屏 |
| **`23-HDRApp`** | Compute Bloom 路径与 PS 降级路径（如强制关闭 Compute 测试）均正常出图、色调映射与 Bloom 泛光无异常、无验证层报错 | 同左，确认采样器保护逻辑未引入黑屏或块状锯齿 |
| **生命周期与边界负向验证（可选）** | 引擎启动后 `Graphics::getInstancePtr() != nullptr`，关闭后归 `nullptr`；`T3D_GRAPHICS.blit(nullptr, dst, nullptr)` 返回 `T3D_ERR_INVALID_PARAM`；录制窗口外调用返回 `T3D_ERR_FAIL` 并打 `ERROR` | 同左 |
