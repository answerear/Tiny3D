# G-15 纹理更新能力上收 Core 与独立可视化验证 Sample 设计方案

> **登记日期**：2026-12-16
>
> **状态**：✅ 已完成（2026-12-16：Step 1～4 全部落地，D3D11 与 GL4 编译、视觉渲染及读回/契约自检全部通过）
>
> **定位**：此前为验证 G-15（CPU 到 GPU 纹理更新与行距处理），在 `source/Samples/06-TextureApp` 中临时加入了大量直接调用 `RHIContext` 与 `T3D_RENDER_BUFFER_MGR` 的离屏测试代码。按照引擎分层原则（**Sample 只通过引擎 Core 接口驱动，不主动调用 `RHIContext` API**）及 [`RHI-D3D11-Modern-Engine-Gaps-todo.md`](RHI-D3D11-Modern-Engine-Gaps-todo.md) §7.1 的验证原则，本文档给出以下重构与验证方案：
> 1. **Core 能力补全**：补齐 `Texture` / `TextureManager` 对 `Usage` 与 `CPUAccessMode` 的创建透传、修复 `Texture3D` 像素缓冲创建、统一默认采样器、新增 `Texture::blitTo` 与 `Agent::getRenderCapabilities()`，让引擎层完整承接 G-15 全部纹理类型的创建、更新、拷贝与读回；
> 2. **还原 `06-TextureApp`**：剥离所有 RHI 测试与读回代码，还原其「加载图片并在立方体上显示纹理」的入门演示职责；
> 3. **新建 `29-TextureUpdateApp`**：独立的可视化动态验证 Sample，构建带 6 个动态展台的 3D 展厅场景，通过引擎 `Material` / `Texture` / `Geometry` / `ForwardRenderPipeline` 渲染验证 G-15 的全部功能与正确性；
> 4. **RHI 契约测试归位**：将 `ctx->writeBuffer` 拒绝纹理等纯 RHI 层契约断言从渲染 Sample 中剥离，归位至 `20-ComputeApp` 等底层 RHI 自检用例集。
>
> **刻意不做**：本期 `29-TextureUpdateApp` **不做 `Texture1D` 可视化**（G-15 RHI 侧已覆盖 1D 更新；后续若需要可再加展台）。
>
> **关联文件**：
> - 资源与纹理：`source/Core/Include/Resource/T3DTexture.h`、`source/Core/Source/Resource/T3DTexture.cpp`、`source/Core/Include/Resource/T3DTextureManager.h`、`source/Core/Source/Resource/T3DTextureManager.cpp`
> - 引擎入口：`source/Core/Include/Kernel/T3DAgent.h`、`source/Core/Source/Kernel/T3DAgent.cpp`
> - 现有 Sample：`source/Samples/06-TextureApp/*`、`source/Samples/20-ComputeApp/*`、`source/Samples/CMakeLists.txt`
> - 关联文档：[`RHI-D3D11-Modern-Engine-Gaps-todo.md`](RHI-D3D11-Modern-Engine-Gaps-todo.md)（G-15、§7.1 / §7.2 / §7.3）、[`GPU-Readback-onRender-Design-todo.md`](GPU-Readback-onRender-Design-todo.md)（§0.3 第 5～6 条、§6 06-TextureApp 冒烟归属）

---

## 1. 现状问题与拆解动机

目前在 `source/Samples/06-TextureApp/TextureApp.cpp` 中验证 G-15 时暴露出两类问题：一类是 Sample 职责混杂，另一类是 Core 层能力尚不完整，迫使 Sample 绕过引擎接口直调 RHI。

### 1.1 Core 层能力缺口

| 编号 | 现状缺口 | 位置 | 导致的绕行行为 |
|---|---|---|---|
| C1 | `Texture` 创建写死 `Usage::kImmutable`，未暴露 `Usage` | `T3DTexture.cpp:238, 384, 688` | Sample 只能绕过 `T3D_TEXTURE_MGR`，直接调用 `T3D_RENDER_BUFFER_MGR.loadPixelBuffer*` 创建 `Usage::kStatic` / `Usage::kDynamic` 像素缓冲 |
| C2 | `TextureManager` 多数创建入口缺少 `Usage` 与 `CPUAccessMode` | `T3DTextureManager.h/.cpp` | 仅 `createTexture2D` 与 `createRenderTexture` 传了 `accMode`；`createTexture1D`、`createTexture2DArray`、`createTexture3D`、`createCubemap`、`createCubemapArray` 均写死 `kCPUNone`（`GPU-Readback-onRender-Design-todo.md` §0.3 第 5 条已登记） |
| C3 | `Texture3D` 未实际创建 GPU `PixelBuffer3D` | `T3DTexture.cpp:580-613` | `Texture3D::onCreate()` 与 `onLoad()` 未调用 `loadPixelBuffer3D`，`mPixelBuffer` 恒为 `nullptr`（而 D3D11/GL4/GLES3/Metal 后端均已实现 `createPixelBuffer3D`） |
| C4 | 缺少 `Texture` 级的 `blit` 接口 | `T3DTexture.h` | 动态纹理（`kDynamic \| kCPUWrite`）在 D3D11 下不能自带 `kCPURead`，Sample 被迫自建 `PixelBufferTextureWrapper` 并直调 `ctx->blit(...)` |
| C5 | 缺少 `Agent` 级只读能力查询门面 | `T3DAgent.h` | Sample 为了判断 `supportsReadback` 等特性，必须直接获取 `T3D_AGENT.getActiveRHIContext()->getCapabilities()` |
| C6 | 普通纹理创建不保证默认采样器 | `Texture2D::onCreate` 仅在 `shaderReadable==true` 时 `ensureDefaultSampler()`；而 `Texture2D::create` 写死 `shaderReadable=false` | 可采样纹理若未显式 `setSamplerDesc`，`ShaderVariantInstance::setTexture` 会绑到空 `SamplerState`（`06-TextureApp` 靠手写 `setSamplerDesc` 绕过） |

### 1.2 Sample 分层与验证形式问题

1. **`06-TextureApp` 职责被破坏**：原本是一个几十行场景搭建的入门 Sample，现掺杂了 GPU 读回冒烟（`__rb_src__` / `__rb_denied__`）及 6 组离屏 G-15 数据用例（`TextureApp.h/.cpp` 膨胀至 1400+ 行），且全部 G-15 纹理都没有绘制到屏幕上，只能靠日志看 `mismatched=0`。
2. **不符合「可视化场景验证」原则**：`RHI-D3D11-Modern-Engine-Gaps-todo.md` §7.1 要求用动态的、真实渲染出来的场景验证功能，错误能从画面上直观看出（错行、跳面、颜色串层、块损坏等），数据读回只作为补充验证。
3. **Sample 不应主动调用 `RHIContext` API**：`ctx->writeBuffer(pixelBuffer, ...)` 被拒绝等纯 RHI 层接口契约检查应当留在 RHI 测试集（如 `20-ComputeApp`），而不该放在上层可视化 Sample 中。允许只读使用经 `Agent` 暴露的 `RHICapabilities` 类型（见 §4.1）。

---

## 2. Core 层能力补全设计

目标：**上层应用只需通过 `T3D_TEXTURE_MGR`、`Texture`、`Material`、`Geometry` 和 `T3D_AGENT` 即可完成 G-15 的全部纹理创建、局部/全量更新、拷贝与读回验证，不主动调用 `RHIContext` API。**

### 2.1 `Texture` 与各派生类接入 `Usage` 与 `CPUAccessMode`

涉及文件：`source/Core/Include/Resource/T3DTexture.h`、`source/Core/Source/Resource/T3DTexture.cpp`

1. **`Texture` 基类新增字段与查询接口**：
   - 新增成员 `Usage mUsage {Usage::kImmutable};`，保持默认 `Usage::kImmutable`、`mCPUAccessMode = kCPUNone`，与历史资源及反序列化完全兼容。
   - 在 `Texture::cloneProperties(...)` 中同步复制 `mUsage` 与 `mCPUAccessMode`。
   - 新增引擎层只读查询接口：
     ```cpp
     /// 返回纹理创建时声明的用途（Usage::kImmutable / kStatic / kDynamic）
     Usage getUsage() const { return mUsage; }

     /// 是否允许从 CPU 通过 update() 写入数据（kStatic 或 kDynamic 返回 true）
     bool isUpdatable() const
     {
         return mUsage == Usage::kStatic || mUsage == Usage::kDynamic;
     }

     /// 是否保证跨后端支持局部子区域 / 非 mip0 / 非 slice0 更新。
     /// 仅 kStatic 返回 true：这是可移植语义（D3D11 上 kDynamic 受 Map(WRITE_DISCARD)
     /// 限制只能整张 mip0/slice0；GL4 上 kDynamic 实际可局部更新，但上层应按最严约束书写）。
     bool supportsPartialUpdate() const
     {
         return mUsage == Usage::kStatic;
     }
     ```
2. **统一所有 `Texture*` 派生类的创建签名与 `onCreate()` / `onLoad()`**：全部统一以 `Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone` 作为末尾参数（按使用频率 `Usage` 排在 `accMode` 之前，不再为 `Texture2D` 保留旧顺序特例）：
   - **`Texture1D`**：`create(...)` 与构造末尾追加 `Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone`；`onCreate()` / `onLoad()` 传入 `mUsage, mCPUAccessMode`。
   - **`Texture2D`**：
     - `create(...)` 两个重载（`Buffer` 与 `Image*`）统一改为 `..., Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone`；受保护构造同步调整为 `..., bool shaderReadable = false, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone`。
     - `onCreate()` / `onLoad()` 中 `loadPixelBuffer2D(&mDesc, MemoryType::kVRAM, mUsage, mCPUAccessMode)`，不再写死 `Usage::kImmutable`。
     - 同步调整受保护构造的 2 处基类调用（`source/Core/Source/Render/T3DRenderTexture.cpp` 第 45、102 行，透传 `Usage::kImmutable, accMode`）；`RenderTexture` 自身 `onCreate()` / `onLoad()` 已走 `loadRenderTexture`，行为不受影响。
     - 说明：普通纹理 `create` 仍写死 `shaderReadable=false`；D3D11 创建路径仍会带 `BIND_SHADER_RESOURCE`，**采样不依赖 `shaderReadable`**，真正挡画面的是缺 `SamplerState`（见 §2.1 第 3 点）。
   - **`Texture2DArray`**：`create(...)` 与构造末尾追加 `Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone`，直接透传给 `Texture2D` 基类。
   - **`Texture3D`**：
     - `create(...)` 与构造末尾追加 `Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone`。
     - **补全 `Texture3D::onCreate()` 与 `Texture3D::onLoad()`**：调用 `mPixelBuffer = T3D_RENDER_BUFFER_MGR.loadPixelBuffer3D(&mDesc, MemoryType::kVRAM, mUsage, mCPUAccessMode);`，非空时调用 `mPixelBuffer->setDebugName(getName())`（与 `Texture1D` / `Texture2D` 保持一致）。
     - 保持 `~Texture3D()` 中 `ownedByPB` 判定逻辑，避免 `PixelBuffer3D` 与 `Texture3D` 重复释放 `Data`。
   - **`Cubemap` 与 `CubemapArray`**：
     - `create(...)` 与构造末尾追加 `Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone`。
     - `Cubemap::createCubePixelBuffer()` 改为传入 `mUsage, mCPUAccessMode`（替代写死的 `Usage::kImmutable, CPUAccessMode::kCPUNone`）。
3. **默认采样器（落地决策）**：
   - **Core 在普通纹理 `onCreate()` 中一律调用 `ensureDefaultSampler()`**（不再仅当 `shaderReadable==true`），保证经 `T3D_TEXTURE_MGR` 创建、随后 `Material::setTexture` 绑定的纹理都有非空 `SamplerState`。
   - `ensureDefaultSampler()` 对无完整 mip 链的纹理将 `MipFilter` 设为 `kNone`，避免 GL「纹理不完整」黑屏；`mipmaps > 1` 且需要 mip 过滤时，由调用方再 `setSamplerDesc`（例如 `MipFilter = FilterOptions::kLinear`）。
   - `Cubemap::createCubePixelBuffer()` 已有采样器设置时保持不变，避免重复冲突。
4. **空初始 `Buffer`**：
   - D3D11 `buildSubresourceData` 对 `data == nullptr` 已返回 `T3D_OK`（不上传初始数据）。`Usage::kStatic` / `kDynamic` 纹理允许创建时 `data.Data == nullptr`，后续用 `Texture::update()` 填充。
   - 落地时再核对 GL4 / Vulkan / GLES3 / Metal 对空初始数据的 `CreateTexture*` / `glTexImage*` / `glTexStorage*` 路径；若某后端拒绝空数据，Core 侧对该后端补零填充或在 Sample 创建时传最小有效初始缓冲，并在该展台打 `WARNING` 降级说明。

### 2.2 `TextureManager` 全面透传 `Usage` 与 `CPUAccessMode`

涉及文件：`source/Core/Include/Resource/T3DTextureManager.h`、`source/Core/Source/Resource/T3DTextureManager.cpp`

**参数顺序约定（全接口统一）**：所有非 `RenderTexture` 的纹理创建接口末尾统一为 `Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone`（按使用频率 `Usage` 在前、`accMode` 在后；仅保留未传 `accMode` 的老调用点无感兼容）。全仓库显式传入 `accMode` 的外部调用点仅 2 处，改动成本极低：
- `source/Samples/24-SRGBApp/SRGBTestBehaviour.cpp:261`：同步改为 `..., UUID::INVALID, Usage::kImmutable, cpuAccess`；
- `source/Samples/06-TextureApp/TextureApp.cpp:218`：将在 Step 2 随读回冒烟移除。

| 接口 | 末尾统一参数（带默认值） |
|---|---|
| `createTexture1D(...)` | `Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone` |
| `createTexture2D(..., const Buffer &data, ...)` | `Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone`（置于 `uuid` 之后，取代原单独 `accMode`） |
| `createTexture2D(..., Image *image, ...)` | `Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone`（置于 `uuid` 之后，取代原单独 `accMode`） |
| `createTexture2DArray(...)` | `Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone` |
| `createTexture3D(...)` | `Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone` |
| `createCubemap(...)` | `Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone` |
| `createCubemapFromImages(...)` | `Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone` |
| `createCubemapArray(...)` | `Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone` |

对应更新 `TextureManager::newResource(const String &name, int32_t argc, va_list args)` 的可变参数个数断言与解包逻辑（统一扩展后更新所有内部 `createResource` 的 `argc`；`newResource` 仅由 `TextureManager` 内部调用，无外部 ABI 风险）。`clone()` 路径若仍调用不带新参的 `create(...)`，须保证随后 `cloneProperties` 在资源真正 `onCreate` 前写回 `mUsage` / `mCPUAccessMode`，或改为把二者传入 `create`。

### 2.3 Core 新增 `Texture::blitTo` 拷贝接口

涉及文件：`source/Core/Include/Resource/T3DTexture.h`、`source/Core/Source/Resource/T3DTexture.cpp`

- 在 `Texture` 基类新增接口：
  ```cpp
  /**
   * \brief 将本纹理的全部或子区域拷贝（blit）到目标纹理
   * \param [in] dst : 目标纹理（不可为 nullptr 且须已创建像素缓冲）
   * \param [in] srcOffset : 源起始像素坐标，默认 (0, 0, 0)
   * \param [in] srcSize : 拷贝像素尺寸，全 0 表示整张源纹理
   * \param [in] dstOffset : 目标起始像素坐标，默认 (0, 0, 0)
   * \return 成功返回 T3D_OK；资源或活动 RHI 上下文无效时返回 T3D_ERR_INVALID_POINTER
   * \remarks 与 Texture::update 一样可从主线程入队。若紧接 map 做读回校验，
   *          建议与 map 同在 Application::onRender 中按「先 blitTo、后 map」顺序调用，
   *          以保证同一帧命令序可见。
   */
  TResult blitTo(Texture *dst,
                 const Vector3 &srcOffset = Vector3::ZERO,
                 const Vector3 &srcSize = Vector3::ZERO,
                 const Vector3 &dstOffset = Vector3::ZERO) const;
  ```
- 内部实现：
  1. 检查 `this->getPixelBuffer() != nullptr` 与 `dst != nullptr && dst->getPixelBuffer() != nullptr`；
  2. 检查 `RHIContext *ctx = T3D_AGENT.getActiveRHIContext()` 非空；
  3. 转发 `ctx->blit(const_cast<Texture *>(this), dst, srcOffset, srcSize, dstOffset)`。

### 2.4 Core 新增 `Agent::getRenderCapabilities()` 只读门面

涉及文件：`source/Core/Include/Kernel/T3DAgent.h`、`source/Core/Source/Kernel/T3DAgent.cpp`

- 在 `Agent` 新增：
  ```cpp
  /// 返回当前活动渲染器的能力集；若无活动 RHI 上下文则返回全 false/0 默认能力集
  const RHICapabilities &getRenderCapabilities() const;
  ```
- 实现细节：
  - 同时修复 `Agent::getActiveRHIContext()` 在 `mActiveRHIRenderer == nullptr` 时潜在空指针风险，先判空再取 `getContext()`；
  - `getRenderCapabilities()` 在存在活动 `RHIContext` 时返回 `ctx->getCapabilities()`，否则返回静态默认 `RHICapabilities{}`，使上层可安全调用 `T3D_AGENT.getRenderCapabilities().supportsReadback`。

### 2.5 调用时序约定（Core / Sample 共用）

| API | 允许调用时机 | 说明 |
|---|---|---|
| `Texture::update(...)` | `Behaviour::onUpdate` / `onLateUpdate`，或 `Application` 任意主线程阶段 | 仅向 RHI 命令队列入队，与现有 `06-TextureApp` G-15 入队方式一致 |
| `Texture::blitTo(...)` | 主线程任意阶段可入队；**与 `map` 配对做读回时**放在 `Application::onRender`，且位于同帧 `map` 之前 | 保证 blit 结果对后续读回可见 |
| `Texture::map` / `unmap` | **必须**在 `Application::onRender` / `onPostRender`（见 `GPU-Readback-onRender-Design-todo.md`） | `Behaviour` 内禁止调用 `map`/`unmap` |
| `Material::setTexture` / 场景搭建 | 初始化或 `onUpdate` 均可 | 绑定约定见 §4.1 |

---

## 3. `06-TextureApp` 还原方案

涉及文件：`source/Samples/06-TextureApp/TextureApp.h`、`source/Samples/06-TextureApp/TextureApp.cpp`

1. 恢复到引入 GPU Readback 与 G-15 测试前的极简结构（对齐 commit `5202e2e7~1`）：
   - 移除 `onPreRender()`、`onRender()`、`onPostRender()`、`applicationWillTerminate()` 覆写；
   - 移除 `mReadbackTex`、`mDeniedTex`、`mReadbackHandle`、`mReadbackDone` 与全部 `mG15*` 成员变量；
   - 移除 `PixelBufferTextureWrapper`、`buildReadbackTextures()`、`buildUpdateTextureTests()`、`enqueueUpdateTextureReadbacks()`、`verifyUpdateTextureReadbacks()`。
2. 保留原有的单一职责：
   - 加载 `assets/samples/textures/blocks.png` → 通过 `T3D_TEXTURE_MGR.createTexture2D("textureCube", image)` 创建纹理 → 构造材质与带 UV 的立方体网格 → 交给场景树与 `ForwardRenderPipeline` 正常渲染展示。
   - **不主动调用 `RHIContext` API**。
3. **读回冒烟归属迁移**：原 06-TextureApp 的 `__rb_src__` / `__rb_denied__` 冒烟迁至 `29-TextureUpdateApp` §4.4；落地后同步修改 [`GPU-Readback-onRender-Design-todo.md`](GPU-Readback-onRender-Design-todo.md) §0.3 / §6 / §14，将「06-TextureApp 冒烟」改为「29-TextureUpdateApp 引擎层读回自检」。

---

## 4. 独立可视化验证 Sample：`29-TextureUpdateApp` 设计

### 4.1 定位、命名、工程结构与绑定约定

- **Sample 名称**：`29-TextureUpdateApp`（遵循 `RHI-D3D11-Modern-Engine-Gaps-todo.md` §7.1 第 10 条「按功能命名 + `App`」）。
- **目录与文件**：
  ```
  source/Samples/29-TextureUpdateApp/
  ├── CMakeLists.txt
  ├── TextureUpdateApp.h
  ├── TextureUpdateApp.cpp
  ├── TextureUpdateBehaviour.h    # 控制 6 个展台的逐帧动态纹理更新与相机自动巡航
  ├── TextureUpdateBehaviour.cpp
  ├── TextureUpdateShaders.h
  └── TextureUpdateShaders.cpp    # 多后端内嵌 shader（HLSL + GLSL；不支持后端安全降级）
  ```
- **构建接入**：在 `source/Samples/CMakeLists.txt` 中添加 `add_subdirectory(29-TextureUpdateApp)`（参照 `24-SRGBApp` / `28-OITApp` 放置在 `TINY3D_OS_DESKTOP` 分支，后续补齐 SPIR-V/ESSL 后可开放全平台）。
- **硬性约束**：
  - **禁止主动调用 `RHIContext` API**（含 `getActiveRHIContext()`、`writeBuffer`、`updateTexture`、`blit`、`map`/`unmap` 的 Context 重载等）。
  - **允许**只读使用 `T3D_AGENT.getRenderCapabilities()`（返回类型 `RHICapabilities` 经 Agent 头文件暴露；不因此放行直接拿 Context）。
  - 所有资源、材质、网格、更新、拷贝、读回均通过 `T3D_TEXTURE_MGR`、`T3D_MESH_MGR`、`T3D_SHADER_MGR`、`T3D_MATERIAL_MGR`、`Texture`、`GameObject`/`Geometry`、`T3D_AGENT` 完成。
- **材质绑定约定**：
  - 动态纹理必须经 `T3D_TEXTURE_MGR.createTexture*` 创建（进入资源表，带合法 UUID）。
  - 绑定统一使用 `material->setTexture(samplerName, texture->getUUID())`（内部由 `ShaderVariantInstance` 按 UUID 取资源并绑定 `PixelBuffer` + `SamplerState`）。
  - 多类型纹理（2DArray / 3D / Cube）的自定义 shader 须让反射得到正确的 `TEXTURE_TYPE`（`ShaderSamplerParam::setTextureType`），与 `tex2d_array` / `tex3d_slice` / `texcube_reflect` 声明一致。

### 4.2 可视化场景：动态纹理展示廊（6 个动态展台）

场景是一个明亮的室内展厅（深灰地面网格 + 6 个带编号底座的独立展台），相机沿预设平滑轨道绕行并依次在每个展台前短暂停留特写，确保静止截图与连续运动都能观察到全部细节。

所有展台均使用引擎标准 `GameObject` + `Transform3D` + `Mesh` + `Geometry` + `Material` + `Shader` 由 `ForwardRenderPipeline` 绘制。

**动态更新放在 `TextureUpdateBehaviour::onUpdate`**；读回自检放在 `TextureUpdateApp::onRender` / `onPostRender`（见 §2.5、§4.4）。

| 展台 | 验证的 G-15 能力 & Core 接口 | 动态表现设计 | 画面判读标准（正确 vs 出错） |
|---|---|---|---|
| **展台 1：非对齐动态电子看板** | `Texture2D`（`61×37`，非 32 对齐宽高，`Usage::kDynamic`, `kCPUWrite`）<br/>`tex->update(0, 0, TextureBox{}, data, rowPitch=300)`（整张覆盖，符合 `kDynamic` 可移植约束） | CPU 每帧按带右侧 padding 的 `rowPitch = 300`（`> 61*4=244`）生成竖直移动扫描亮柱、十字准星和边框，整张覆盖刷新 | **正确**：扫描亮柱笔直左右移动、边缘无阶梯锯齿、边框完整；<br/>**出错**：亮柱斜向撕裂、每行错位或颜色条纹（说明未按 `mapped.RowPitch` 逐行拷贝或 GL 未设 `GL_UNPACK_ALIGNMENT=1`） |
| **展台 2：多 Mip 局部刷新双联屏** | `Texture2D`（`64×48`, `mipmaps=3`, `Usage::kStatic`）<br/>局部 `TextureBox` + 非紧凑 `rowPitch` 分别更新 mip 0 与 mip 1 | 屏幕底图为固定的细棋盘格；左屏常规采样，右屏在 shader 中用 `SampleLevel(..., 1.0)` 固定采 mip 1。每帧仅局部更新 mip 0 一个绕圈移动的彩色矩形（`TextureBox{x, y, 0, 18, 12, 1}`），同时局部更新 mip 1 对应区块（`TextureBox{x/2, y/2, 0, 9, 6, 1}`） | **正确**：移动彩色块只在对应局部区域运动，底图棋盘格纹丝不动；左屏与右屏（mip 1）同步运动；<br/>**出错**：底图被清空、彩色块拖尾/位置偏移，或右屏静止不变 |
| **展台 3：BC3 压缩拼图展板** | `Texture2D`（`64×64`, `mipmaps=2`, `E_PF_BC3_UNORM`, `Usage::kStatic`）<br/>块对齐 `TextureBox`（4×4 倍数）+ mip 0 / mip 1 更新 | CPU 端内置极简 4×4 BC3 块编码器（纯色块 + alpha 渐变，无需外部工具），预先编码好底图；每 0.5 秒在指定 4×4 对齐区域（如 `TextureBox{16, 12, 0, 8, 8, 1}`，即起点 `(16,12)`、尺寸 `8×8`）局部替换一块高亮拼图并刷新 mip 1 | **正确**：拼图块锐利、颜色与相邻底画对齐无错块；<br/>**出错**：出现花块、斜条纹或整块色彩错乱（说明压缩格式未按 4×4 块计算行距/行数或 `D3D11_BOX` 未按块对齐） |
| **展台 4：多层纹理数组广告牌** | `Texture2DArray`（`64×64`, `arraySize=3`, `mipmaps=2`, `Usage::kStatic`）<br/>`tex->update(mip, slice, box, ...)` | 3 块并排立牌共享同一张 `Texture2DArray`（材质传入 `gSliceIndex = 0 / 1 / 2`）：0 号牌永远只展示静态基准纹理；1 号牌每帧只在 `slice=1` 的局部矩形写动态波纹；2 号牌每帧更新 `slice=2, mip=1` 的整面渐变 | **正确**：0 号牌稳定不变、1 号牌局部波纹流畅、2 号牌整面平顺渐变，三块牌互不串层；<br/>**出错**：写 `slice 1/2` 串到了 `slice 0`，或 3 块牌显示同一内容 |
| **展台 5：体积能量切片柱** | `Texture3D`（`32×32×16`, `Usage::kStatic`）<br/>三维 `TextureBox{x,y,z,width,height,depth}` + 自定义 `rowPitch` 与 `depthPitch` | 柱体内垂直放置一张随时间往复扫过 `w ∈ [0, 1]` 的切面（另有 3 层固定高度对照切片）；CPU 周期性只更新立体核心区域 `TextureBox{8, 8, 4, 16, 16, 8}`，带非紧凑 `rowPitch` 与 `depthPitch` | **正确**：切面扫入中间 `z ∈ [4..11]` 区间时，中心浮现清晰矩形高能核心；扫出区间后仅见暗色背景；<br/>**出错**：各高度切片内容相同（忽略了 `z` 偏移）或核心边缘斜裂（忽略了 `depthPitch`） |
| **展台 6：动态环境反射金属球** | `Cubemap`（`64×64`, `mipmaps=2`, `Usage::kStatic`）<br/>`tex->update(mip, face, box, ...)` | 转台上摆放两颗球采样同一张 `Cubemap`（左球采 mip 0 清晰反射，右球采 mip 1 模糊反射）：初始 6 个面为不同底色方便辨识方向；CPU 每帧在 face 4（`+Z`）局部更新移动亮斑，并周期性更新 face 2（`+Y`）的 mip 1 色温 | **正确**：左右两球对应方向同步出现清晰的移动亮斑与柔和顶部色温变化，其余面底色不变；<br/>**出错**：反射亮斑不更新（如非 immutable Cubemap 在 GL4 下的 DSA 坑）、亮斑落错面或发生面间覆盖 |

### 4.3 多后端 Shader 与降级策略

1. **自定义着色器列表**（写在 `TextureUpdateShaders.cpp`，同步提供 HLSL 与 GLSL）：
   - `tex2d_sample`：支持 `gMipLevel`（自动 / 指定 mip 采样），用于展台 1、2、3；
   - `tex2d_array`：采样 `Texture2DArray` 并按 `gSliceIndex` / `gMipLevel` 取层，用于展台 4；
   - `tex3d_slice`：采样 `Texture3D` 并按 `gSliceW` 取纵深切片，用于展台 5；
   - `texcube_reflect`：根据视图方向/法线计算反射向量采样 `TextureCube`（按 `gMipLevel` 区分镜面/磨砂球），用于展台 6。
2. **后端降级矩阵（符合 §7.1 第 8 条）**：

| 条件 | 受影响展台 | 行为 |
|---|---|---|
| `createTexture*` / `update()` 失败 | 对应展台 | `T3D_LOG_WARNING`，退回纯色/静态占位，不中断主循环 |
| Vulkan：`updateTexture` 拒 1D/3D（本期无 1D 展台） | 展台 5 | 占位 + `SKIP` 读回该项 |
| GLES3：拒压缩纹理更新 | 展台 3 | 占位 + `SKIP` |
| 缺对应 shader 源码（如 Vulkan 无 SPIR-V） | 依赖该 shader 的展台 | 跳过自建材质，打说明日志，避免黑屏崩溃 |
| Metal / Console：本机未跑过 | 全部 | 以编译通过为主；运行时按上表失败则降级 |
| `supportsReadback == false` | §4.4 全部读回 | 打印 `SKIP`，不崩 |

### 4.4 引擎层补充读回自检（非阻塞、不主动调 `RHIContext`）

在 `TextureUpdateApp::onRender()` / `onPostRender()` 中（仅在启动第 2 帧、`Behaviour::onUpdate` 已执行一轮后执行一次）：

1. 通过 `T3D_AGENT.getRenderCapabilities().supportsReadback` 判断是否支持读回；不支持则打印 `SKIP` 日志并跳过。
2. **承接原 06-TextureApp 读回冒烟**：`kCPURead` 程序化 2D 纹理 `map`/`unmap` 比对像素；`kCPUNone` 对照被拒；consumed handle 再 `unmap` 期望 `T3D_ERR_INVALID_PARAM`。
3. **全走引擎 `Texture` 接口抽检展台**：
   - 展台 2（`kStatic` 2D）、展台 3（BC3）、展台 4（`Texture2DArray`）、展台 5（`Texture3D`）、展台 6（`Cubemap`）直接调用 `tex->map(region)` / `tex->unmap(handle, dst)` 抽检指定 mip / slice 像素（在 Core 补全 `kCPURead` 创建透传后全部可用；后端不支持则该项 `SKIP`）；
   - 展台 1（`kDynamic | kCPUWrite`）：在 `onRender()` 内先 `dynTex->blitTo(dynReadbackTex.get())`，再对 `dynReadbackTex->map(...)` 读回校验非 32 对齐 `rowPitch` 拷贝结果。
4. **引擎层负向自检**（均经 `Texture::update` / `Texture::map`，不碰 Context）：
   - 创建一张 `Usage::kImmutable` 纹理并调 `update(...)` → 断言失败；
   - `Usage::kDynamic` 纹理做局部 `TextureBox` / 非 mip0 / 非 slice0 的 `update(...)` → 断言失败（可移植最严约束；与 D3D11 RHI 行为一致，经引擎层即可覆盖）；
   - `TextureBox` 越界 / `mipLevel` 越界 / `arraySlice` 越界 / 非 4×4 对齐 BC3 更新 / `rowPitch` 过小 → 断言返回对应错误码；
   - 对未带 `kCPURead` 的纹理调用 `map(...)` → 断言返回 `ReadbackHandle::invalid()`。
5. 结果按 `29-TextureUpdateApp : PASS / FAIL / SKIP` 输出汇总日志。

---

## 5. RHI 层契约自检的归位建议

原 `06-TextureApp` 中与渲染管线无关的 **纯 RHI 层负向测试**（例如直接对 `PixelBuffer` 调用 `RHIContext::writeBuffer(...)` 验证其被拒绝）：

- 迁移至 `source/Samples/20-ComputeApp`（该 Sample 本身即为 RHI 执行与边界契约测试用例集，统一通过 `PASS / FAIL` 汇总汇报）。
- **`kDynamic` 局部盒拒绝**：优先由 `29-TextureUpdateApp` §4.4 经 `Texture::update` 覆盖；20-ComputeApp 仅在需要直接断言 Context 错误码（如 `T3D_ERR_D3D11_UNSUPPORTED_OPERATION`）时再补一条 RHI 级用例。

职责边界：

- **`06-TextureApp`**：基础纹理加载与立方体显示入门示例（不主动调 `RHIContext`）；
- **`29-TextureUpdateApp`**：G-15 引擎层纹理动态更新的可视化验证 Sample（6 个动态展台 + 引擎级补充读回 / 负向自检）；
- **`20-ComputeApp`**：RHI 原语与底层负向契约测试（含 `writeBuffer` 拒绝纹理等）。

---

## 6. 实施分步计划与落地记录

1. **Step 1：Core 层补全** — ✅ 已完成
   - 修改 `T3DTexture.h/.cpp`、`T3DTextureManager.h/.cpp`、`T3DRenderTexture.cpp`、`T3DAgent.h/.cpp`（含 C6 默认采样器、`blitTo`、`getRenderCapabilities`、空指针修复），并同步调整 `source/Samples/24-SRGBApp/SRGBTestBehaviour.cpp:261` 的 `createTexture2D` 参序；
   - 增量编译 `T3DCore`、`T3DCoreEditor`、全部插件（`D3D11Renderer`、`GL4Renderer`、`VKRenderer`、`NullRenderer` 及各 Console 插件）及 `24-SRGBApp` 验证通过。
2. **Step 2：还原 `06-TextureApp`** — ✅ 已完成
   - 清理 `TextureApp.h/.cpp` 中所有 RHI/读回测试代码，保留 `assets/samples/textures/blocks.ttex` 引擎格式纹理加载；编译并在 Direct3D 11 上实机运行确认无 `ERROR`/`WARNING`。
3. **Step 3：实现 `29-TextureUpdateApp`** — ✅ 已完成
   - 创建 `source/Samples/29-TextureUpdateApp/*` 并接入 `source/Samples/CMakeLists.txt`（零直调 `RHIContext` API）；
   - 在 **Direct3D 11** 与 **OpenGL 4** 上实机运行并截图核对 6 个动态展台渲染完全一致；启动第 2 帧引擎层补充读回与负向自检全绿（D3D11：`PASS=18, FAIL=0, SKIP=0`；GL4：`PASS=17, FAIL=0, SKIP=0`），staging 池正常回收无泄漏。
4. **Step 4：RHI 契约用例归位 & 文档收口** — ✅ 已完成
   - 在 `source/Samples/20-ComputeApp/ComputeCases.cpp` 新增 `K37 texture update RHI contract`（`writeBuffer` 拒绝纹理、`updateTexture` 拒绝 `kImmutable`/越界/小 `rowPitch`、D3D11 `kDynamic` 局部盒），D3D11 与 GL4 均 `36 passed, 0 failed, 0 skipped`；
   - 已同步更新 [`RHI-D3D11-Modern-Engine-Gaps-todo.md`](RHI-D3D11-Modern-Engine-Gaps-todo.md)（G-15、§6、§7.2、§7.3、§7.4）与 [`GPU-Readback-onRender-Design-todo.md`](GPU-Readback-onRender-Design-todo.md)（§0.3、§6、§7.1、§7.2、§14），并将本文档状态更新为 ✅ 已完成。
