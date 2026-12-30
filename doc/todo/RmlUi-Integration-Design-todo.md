# RmlUi 运行时 UI 接入设计与分步计划

> 目标：以 [RmlUi](https://github.com/mikke89/RmlUi)（HTML/CSS 风格的 C++ UI 库）作为 Tiny3D 的**运行时 UI 系统**，覆盖 Windows（D3D11 / GL4 / Vulkan）与 Android（GLES3 / Vulkan），在编辑器 GameView 与独立运行时表现一致。
>
> **业务只依赖 Core 的画布、状态和动作契约**。布局、样式、交互声明留在 RML/RCSS；插件负责组件、数据模型和动作适配、输入、文件及渲染。下文所有 `Rml::` 调用和组件访问均限于后端实现，不是业务示例。
>
> 与引擎的接入方式：`T3DRmlUi` 实现 Core 的运行时 UI 接口 `UISystem`，Core 在启动、每帧更新、相机绘制、关闭等时机直接调用该接口。接口本身的定义、调用点与实现约定见 [`UI-System-Interface-Design-todo.md`](UI-System-Interface-Design-todo.md)（下称「UI 接口文档」），本文只写 RmlUi 这一侧。
>
> 本文是后端设计与验收要求，非验证报告。业务签名、错误语义和最小示例见 [UI 接口文档 §7](UI-System-Interface-Design-todo.md#7-业务公开接口)。基线版本：**RmlUi 6.3（2026-08-22 发布）**。

---

## 0. 与自研方案文档的关系

[`Runtime-UI-System-Design-todo.md`](Runtime-UI-System-Design-todo.md) 是此前的自研方案（`RectTransform` / `UICanvas` / `stb_truetype` …）。本文档**取代其中所有 UI 本体部分**（§4–§9、§12 Phase 0b 之后）。

该文档里与 UI 无关、本身就是管线缺陷修复的两项仍然有效，可独立推进，但**不再是本方案的前置条件**（理由见 §3.3）：

| 项 | 原文位置 | 本方案下的地位 |
|----|---------|---------------|
| 队列派发重构（`kBuiltinQueueSkybox`、`Geometry+100` 偏移解析、阶段表归并） | §3.3 | 独立管线改进，与 UI 解耦 |
| 队列内排序（`RenderGroup` 拍平、透明队列 back-to-front） | §3.4 | 独立管线改进，与 UI 解耦 |

---

## 1. 背景与目标

### 1.1 为什么改选 RmlUi

自研方案里最贵、且引擎当前完全为零的三块，RmlUi 都已成熟实现：

| 能力 | 引擎现状 | RmlUi 6.3 |
|------|---------|-----------|
| 文本 | 无任何文本渲染；`FindFreetype.cmake` 存在但无使用者 | FreeType 光栅化 + 字形图集 + 字体回退 + `@font-face`；可选 HarfBuzz 整形 |
| 布局 | 无 | Block / Inline / Flexbox / Table / 绝对定位 / 滚动容器 |
| 控件与事件 | 无 | 表单控件（input / textarea / select / range / checkbox）、焦点、冒泡、拖拽、手柄 / 键盘导航、**原生触控与惯性滚动（6.2）**、**IME（6.3）** |
| 样式 | 无 | RCSS：选择器、伪类、过渡、动画、变换、渐变、滤镜、box-shadow、**CSS 变量（6.3）**、媒体查询 |
| 数据驱动 | 无 | MVVM 数据绑定（`data-model` / `data-for` / `data-if` …），无需脚本层 |
| 调试 | 无 | 内建 Debugger（元素树、样式、数据模型查看） |

许可证 MIT；要求 C++17（与引擎 `source/CMakeLists.txt:153-154` 一致）；唯一必需外部依赖是 FreeType，且可整体替换为自定义字体引擎（`RMLUI_FONT_ENGINE=none`）。

### 1.2 本期目标（Phase 0–4）

1. RmlUi + FreeType **源码编入**，Windows / Android 同一套 CMake 构建。
2. `RmlRenderInterface`：基于引擎 RHI，覆盖 D3D11 / GL4 / GLES3 / Vulkan；先做必需接口，再做 transform 与 clip mask。
3. `RmlFileInterface`：所有 `.rml` / `.rcss` / 字体 / 图片走引擎 `Archive`，桌面目录、Android APK、Bundle 三种来源透明。
4. `RmlSystemInterface` + 输入桥：时间、日志、剪贴板、光标、软键盘 / IME；`AppEvent` → `Rml::Context::ProcessXxx`。
5. `RmlUiSystem` 实现 `UISystem` 接口；`RmlCanvas` 组件挂在 Camera 所在 GameObject 上，持有一个 `Rml::Context`，默认**在相机后处理之后绘制**（屏幕空间 Overlay 语义）。
6. 编辑器：Add Component 可添加、GameView 正确显示与交互、Inspector 可编辑属性；Play 模式外静态预览。
7. `source/Samples/21-RmlUiApp/` 分阶段验收样例，含 Android 工程。

### 1.3 本期边界（暂不实现）

- **高级渲染特性**：layer 栈、滤镜（blur / drop-shadow / color-matrix / mask-image）、渐变 shader、`box-shadow`。接口有默认空实现，不实现时这些 RCSS 特性静默不生效，排 Phase 5。
- **世界空间 UI**（UI 贴到 3D 物体上）：基础设施（`RenderTexture` 可采样）已在，排 Phase 6。
- **Lua 绑定**：引擎脚本语言是 TypeScript + V8，不引入 Lua。官方 Lua 插件关闭，TS 绑定按 §9 自研，排在 V8 脚本系统落地之后（Phase S1–S2）。
- **SVG / Lottie 插件**：额外依赖 lunasvg / rlottie，本期关闭。
- **可视化 UI 编辑器**：`.rml` / `.rcss` 用外部文本编辑器编写，本期只做文件改动后的热重载（Phase 4）。
- **HarfBuzz 复杂文字整形**（阿拉伯 / 印度系）：中英日韩不需要。

---

## 2. RmlUi 侧：需要引擎实现的接口

基于 RmlUi 6.3 头文件（`Include/RmlUi/Core/*.h`）整理。

### 2.1 `Rml::RenderInterface`

| 分组 | 函数 | 本期 |
|------|------|------|
| **必需** | `CompileGeometry(Span<const Vertex>, Span<const int>)` → handle | Phase 1 |
| | `RenderGeometry(handle, Vector2f translation, TextureHandle)` | Phase 1 |
| | `ReleaseGeometry(handle)` | Phase 1 |
| | `LoadTexture(Vector2i &dims, const String &source)` | Phase 1 |
| | `GenerateTexture(Span<const byte> rgbaPremultiplied, Vector2i dims)` | Phase 1（字形图集走这里） |
| | `ReleaseTexture(handle)` | Phase 1 |
| | `EnableScissorRegion(bool)` / `SetScissorRegion(Rectanglei)` | Phase 1 |
| **可选** | `SetTransform(const Matrix4f *)` | Phase 2 |
| | `EnableClipMask(bool)` / `RenderToClipMask(op, geometry, translation)` | Phase 2（stencil） |
| | `PushLayer` / `CompositeLayers` / `PopLayer` / `SaveLayerAsTexture` / `SaveLayerAsMaskImage` | Phase 5 |
| | `CompileFilter` / `ReleaseFilter` / `CompileShader` / `RenderShader` / `ReleaseShader` | Phase 5 |

关键约定（来自头文件注释，直接决定实现方式）：

- **顶点格式**：`Vertex { Vector2f position; ColourbPremultiplied colour; Vector2f tex_coord; }`，20 字节，**颜色为预乘 alpha 的 RGBA8**。索引是 `int`（32 位）。
- **生命周期**：`CompileGeometry` 传入的顶点 / 索引数据在 `ReleaseGeometry` 之前保证有效且不变 —— 可以一次性上传成静态缓冲，不必每帧重传。
- **纹理**：`GenerateTexture` 输入是 RGBA8 **预乘 alpha**；`LoadTexture` 加载的图片也应由渲染器自行预乘（官方 GL3 后端即如此）。
- **Scissor**：`SetScissorRegion` 给的是**窗口坐标，左上原点**，不受 transform 影响。
- **Transform**：`nullptr` 表示单位矩阵；只作用于带 geometry handle 的绘制函数。

### 2.2 `Rml::SystemInterface`

| 函数 | 引擎映射 |
|------|---------|
| `GetElapsedTime()` | `T3D_TIME` 的非缩放累计时间（`T3DTime.h`），换算成秒 |
| `LogMessage(type, msg)` | `T3D_LOG_ERROR/WARNING/INFO/DEBUG(LOG_TAG_RMLUI, ...)` |
| `TranslateString` | 本期直通；本地化系统接入点 |
| `JoinPath` | 默认实现即可（相对路径以文档所在目录为基准） |
| `SetMouseCursor(name)` | **需补平台 API**（§6.4） |
| `SetClipboardText` / `GetClipboardText` | **需补平台 API**（§6.4） |
| `ActivateKeyboard(caretPos, lineHeight)` / `DeactivateKeyboard()` | **需补平台 API**：Android 弹出 / 收起软键盘（§6.4） |

### 2.3 `Rml::FileInterface`

`Open / Close / Read / Seek / Tell / Length / LoadFile`。见 §5。

### 2.4 `Rml::TextInputHandler` / `Rml::TextInputContext`（IME）

`TextInputHandler::OnActivate / OnDeactivate / OnDestroy` 收到输入框激活通知；`TextInputContext` 提供 `GetBoundingBox`、`SetCompositionRange`、`SetText`、`CommitComposition` 等方法，用于把 IME 组字串写回输入框。6.3 的 SDL 后端已有完整 IME 实现（PR #928），可作为对照。见 §6.3。

### 2.5 `Rml::Context` 输入与驱动

| 方法 | 用途 |
|------|------|
| `ProcessMouseMove / ProcessMouseButtonDown / Up / ProcessMouseWheel / ProcessMouseLeave` | 鼠标 |
| `ProcessTouchStart / Move / End / Cancel`（6.2 新增） | 触控 + 惯性滚动 |
| `ProcessKeyDown / Up(KeyIdentifier, modifiers)` | 键盘 |
| `ProcessTextInput(String)` | 已提交的文本 |
| `SetDimensions(Vector2i)` / `SetDensityIndependentPixelRatio(float)` | 尺寸与 DPI |
| `Update()` / `Render()` | 每帧驱动 |
| `IsMouseInteracting()` | 插件汇总命中结果，游戏侧只查询 `UISystem::isPointerOverUI()` |

---

## 3. 现状分析：引擎侧的接入面

### 3.1 已就绪的基础设施

| 环节 | 现状 | 结论 |
|------|------|------|
| 2D 批渲染范例 | [`ImGuiImplTiny3D.cpp`](../../source/Editor/ImGuiImpl/ImGuiTiny3D/Source/ImGuiImplTiny3D.cpp) 完全基于 RHI：渲染状态 `:349-391`、纹理 `:395-421`、正交投影与常量缓冲 `:557-575`、顶点声明 `:580-608`、逐 cmd scissor / 绑纹理 / 子范围 `ctx->render` `:787-813` | 调用序列照抄 |
| RHI 能力 | `setScissorRect`（左上原点）、`render(indexCount, startIndex, baseVertex)`、stencil（`StencilOp` 全集，`T3DDepthStencilState.h:63-100`）、混合因子含 `kOne`（可做预乘） | 必需接口 + clip mask 所需能力齐全 |
| 纹理创建 | `T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(desc, ...)`；`E_PF_R8G8B8A8` 可用 | 直接可用 |
| 图片解码 | `ImageCodec::decode(uint8_t *data, size_t size, Image &)`（`T3DImageCodec.h:121`）；Windows / Android 配置都加载 `FreeImageCodec` | `LoadTexture` 直接用 |
| 文件读取 | `Archive::read(name, ArchiveReadCallback, userData)`（`T3DArchive.h:119`），回调里拿到 `DataStream` | 适配成 `FileInterface` |
| 平台事件 | `SDLApplication::pollEvents` 把 `SDL_Event` 原样 memcpy 成 `AppEvent` 广播给 `IAppEventListener`（`T3DSDLApplication.cpp:117-123`）；`APP_TEXTINPUT / APP_TEXTEDITING` 已定义（`T3DAppEvents.h:77-79, 253-288`） | 文本 / IME 事件能收到 |
| 键码 | `T3DAppKeyboard.h` 的 `KeyCode` / `ScanCode` 是 SDL 风格 | 可移植 RmlUi SDL 后端的键码转换表 |
| DPI | `DeviceInfo::getScreenDPI()`（`T3DDeviceInfo.h:107`），Android / Windows / OSX 均有实现 | 换算 dp-ratio |
| 相机钩子 | `CameraBehaviour::onPreRender / onPostRender`（`T3DCameraBehaviour.h:60-67`） | 插入点都在后处理之前（§3.2），改由 Core 的 `UISystem::render` 接入 |
| 反射 | `tiny3d_enable_reflection(TARGET ...)`（`source/CMake/Utils/Tiny3DReflectHelpers.cmake:161`），独立模块可接入 rpp | 新组件可反射、可序列化、可 Add Component |
| 插件生命周期 | `Plugin::install / startup / shutdown / uninstall`（`T3DPlugin.h:53-71`），由 `Tiny3D.cfg` 的 `plugins` 列表驱动 | 只用于向 Agent 注册 / 注销 `UISystem` 实现（§4.1） |
| Bundle 打包 | `BundleBuilder` 把 `kFile / kTxt / kBin` 原样拷贝并记录 path → UUID（`T3DBundleBuilderApp.cpp:634-644`）；`BundleFSArchive::read(name)` 按 manifest 路径查 UUID（`T3DBundleFSArchive.cpp:158-170`） | `.rml` 等纯文本 / 二进制资源按路径可读 |

### 3.2 关键约束一：UI 必须画在后处理之后

`renderForward` 的流程（[`T3DForwardRenderPipeline.cpp:493-603`](../../source/Core/Source/Render/T3DForwardRenderPipeline.cpp)）：

```cpp
        drawCameraQueue(ctx, camera, cameraWorldPos, drawSkybox, skyboxMaterial, rasterizerOverride);   // :555
        // ...
        ctx->endPass();                                                  // :564
        invokeCameraBehaviours(ctx, camera, false);                      // :566  onPostRender
        // ...
        if (srcColor != nullptr && finalColor != srcColor)
        {
            result = runCameraPostprocessing(ctx, camera, srcColor);     // :577  效果链
        }
        if (result != nullptr && finalColor != result)
        {
            ctx->blit(result, camera->getRenderTarget(), offset, box, offset);   // :591
        }
        ctx->reset();                                                    // :595
```

现有两个钩子都在效果链**之前**：`onPostRender`（`:566`）以及旧方案设想的 Overlay(4000) 队列槽位。UI 若在这两处绘制，会被 Bloom / 色调映射 / 颜色分级再处理一遍，与 Unity「Screen Space - Overlay」语义不符，文字也会被 tonemap 压暗、被 bloom 晕开。

> **Overlay 队列本身没有设计问题，后处理也没有。** `kBuiltinQueueOverlay` 是场景队列，语义对齐 Unity：用于镜头光晕这类「场景内最后绘制」的覆盖效果，本就应该经过后处理。Unity 的 UI 同样不在这个队列：`UI/Default` 标的是 `Queue = Transparent`，Screen Space - Overlay 的 Canvas 由 UI 系统在相机渲染之后单独绘制。旧方案把 4000 当成 UI 槽位，是被该常量原注释「UI 与覆盖层」误导（注释已修正）。
>
> 也不应把 4000 及以上的队列挪到效果链之后：最终目标上没有场景深度（深度留在 `srcRT`，blit 不拷贝）、颜色已从线性 HDR 变为 tonemap 后的 LDR、MSAA 已 resolve，场景材质在那里绘制会全部出错。所以「场景内覆盖效果走 Overlay 队列、屏幕空间 UI 走独立的后处理后绘制点」是两件事，引擎缺的是后者。

`Application::onRender`（`T3DApplication.h:114-123`）虽然在整条管线之后，但它是应用级回调：拿不到「哪台相机、它的最终 RT 是什么」，也不归场景组件所有，编辑器 GameView 需要的「随相机走」语义表达不了。

**结论**：管线在两个时机调用 Core 的 `UISystem::render(ctx, camera, target, phase)`（UI 接口文档 §3、§4）：

| 阶段 | 调用位置 | 对应 Unity |
|------|---------|-----------|
| `UIRenderPhase::kOverlay`（默认） | blit（`:591`）之后、`ctx->reset()`（`:595`）之前，目标为相机最终目标 | Screen Space - Overlay |
| `UIRenderPhase::kBeforePostProcess` | `onPostRender`（`:566`）之后，目标为相机源目标 | Screen Space - Camera，希望 UI 也吃 bloom 时使用 |

Core 只认识接口，不知道 RmlUi 的存在。

### 3.3 关键约束二：不走 `Renderable` / 渲染队列

旧方案 §2.2 列出了 UI 不能走 `addRenderable` 的三个卡点（多材质按指针排序、只能整 IB 画完、无 scissor）。RmlUi 的模型是**立即提交**：`Context::Render()` 期间按绘制顺序逐个回调 `RenderGeometry`、`SetScissorRegion`、`SetTransform`，顺序、裁剪和状态全部由库决定。所以渲染接口在钩子里直接对 RHI 发命令即可，完全绕开队列。

由此，旧方案的两项管线重构（队列阶段表、队列内排序）**不再是 UI 的前置条件**（§0）。

### 3.4 关键约束三：GL 渲染到纹理时的 scissor 翻转不一致

GL4 / GLES3 在渲染到 FBO 时会把投影矩阵上下翻转，让纹理内容与 D3D 约定一致：

```cpp
// T3DGLES3Context.cpp:262-270（GL4 同构，T3DGL4Context.cpp:517-525）
        if (mRenderingToFBO)
        {
            mProjMatrix = flipYMat * projMat;
            mProjectionFlipped = true;
        }
```

但 `setScissorRect` **无论是否渲染到 FBO**，都执行「左上原点 → GL 左下原点」的翻转（`T3DGLES3Context.cpp:858-910`，`:880` 为 `glY = fbHeight - (y + height)`；GL4 `T3DGL4Context.cpp:1118-1140` 同构）。

推演：投影已翻转时，逻辑坐标 y=0（顶部）落到 NDC y=-1，也就是 GL 帧缓冲的第 0 行（底部）。逻辑矩形 `(x, y, w, h)` 在 GL 帧缓冲坐标里就是 `(x, y, w, h)` 本身，不该再翻。现状会把裁剪区域上下颠倒。

ImGui 只画到窗口（`ImGuiImplTiny3D.cpp:249-253` 绑的是 `RenderTarget::create(mRenderWindow)`），所以从未暴露。RmlUi 会画进相机 RT —— 编辑器 GameView 一定是 RT（`EditorSceneImpl.cpp:384-388`），带后处理的运行时相机也是 —— **GL 后端必然踩中**。

**结论**：Phase 1 修复 GL4 / GLES3 的 `setScissorRect`：`mRenderingToFBO` 时不翻转。同时核对 `setViewport` 是否有相同问题（见 §12 待确认项）。D3D11 / Vulkan 都是左上原点，不受影响。

### 3.5 关键约束四：着色器必须走 ShaderLab 多后端变体

`ImGuiImplTiny3D` 用内联 shader 字符串，只有 **HLSL** 与 **GLSL 330** 两份（`:294-305`，其余渲染器一律落到 GLSL 330）。它能这样做，是因为 ImGui 只服务桌面编辑器 —— `source/External/CMakeLists.txt:19-21` 只在 `TINY3D_OS_DESKTOP` 下编 imgui。

RmlUi 要跑 Android GLES3 和 Vulkan，内联 GLSL 330 在这两个后端都不可用。

**结论**：RmlUi 用到的 shader 全部写成 ShaderLab，编译成多语言 `.tshader` 容器（HLSL / GLSL / ESSL / SPIR-V 变体并存，运行时按当前渲染器选取），按 UUID 加载。多语言容器机制已由 [`Shader-MultiBackend-Variant-Design-todo.md`](Shader-MultiBackend-Variant-Design-todo.md) 落地，scc 支持 `hlsl / glsl / essl / spirv / msl` 多目标（`T3DShaderCompiler.cpp:268-284`）。

> **注意**：`BuiltinGenerator` 当前调用 scc 时只传了 `-t hlsl`（`T3DBuiltinShaders.cpp:134-140`），内置 shader 很可能只有 HLSL 变体。两条路二选一（§12 第 10 项）：
> 1. 让 `BuiltinGenerator` 传全部目标语言，内置 shader 直接成为多语言容器；
> 2. RmlUi 的 shader 作为普通 ShaderLab 资产（`.tshaderlab`，`Meta::kShaderLab`）放在 `assets/` 下，由 `BundleBuilder` 的 ShaderLab 编译分支（`T3DBundleBuilderApp.cpp:357`）生成多语言 `.tshader`。
>
> 倾向第 1 条：天空盒等其它内置 shader 上 Android 同样需要它。

### 3.6 关键约束五：引擎关闭顺序

`Agent::~Agent`（`T3DAgent.cpp:102-248`）的拆除顺序：

| 行 | 动作 |
|----|------|
| `:123-126` | `mActiveRHIRenderer->destroy()` |
| `:156-175` | 卸载场景、销毁全部组件 / GameObject |
| `:219-220` | `mRenderStateMgr = nullptr; mRenderBufferMgr = nullptr;` |
| `:248` | `unloadPlugins()` → 各插件 `shutdown()` / `uninstall()` |

RmlUi 的字体图集纹理、文档缓存是**全局**的，`Rml::Shutdown()` 时才会回调 `ReleaseTexture`。若把 `Rml::Shutdown()` 放进插件 `shutdown()`，那时 RHI 和渲染资源管理器都已销毁。

**结论**：`~Agent` 最开始（`stopRenderThread()` 之前）直接调用 `UISystem::shutdown()`（UI 接口文档 §4），`RmlUiSystem::shutdown()` 在其中销毁所有 context 并执行 `Rml::Shutdown()`，此时 RHI 仍然有效。`RmlCanvas` 组件随场景在 `:156-175` 销毁，晚于 `shutdown()`，所以它的 `onDestroy` 要先检查系统是否已关闭：已关闭时 context 早已不存在，只做注销。

### 3.7 其它需要注意的现状

- **编辑器输入坐标未映射到 GameView**：`Input` 直接存窗口坐标（`T3DInput.cpp:487, 501`），编辑器里窗口是整个编辑器主窗口，GameView 只是其中一块 ImGui 区域。现有 `Input::getMousePosition` 在 Play 模式下给的就是编辑器窗口坐标（从代码看未做映射）。RmlUi 需要的是 GameView RT 内的像素坐标，必须补一层映射（§6.2）。
- **编辑器输入门控**：仅 Play 模式、焦点在 `Game` / `GameView` 窗口、且 ImGui 不在文本输入时，`Input::setEnabled(true)`（`EditorApp.cpp:879-897`）。RmlUi 输入桥复用 `T3D_INPUT.isEnabled()`（`T3DInput.h:100`）作为同一道门。
- **RHI 线程**：`T3D_ENABLE_RHI_THREAD` 默认 0（`T3DConfig.h:42-45`），但架构支持命令入队、在 RHI 线程执行。渲染接口只能通过 `RHIContext` / 资源管理器发命令，不得缓存原生句柄；释放资源靠丢弃智能指针，交给资源管理器的 `GC()`（`T3DAgent.cpp:735-736`）。
- **Vulkan 的 pass 约束**：绘制必须包在 `beginPass / endPass` 内。`UISystem::render` 进入时上一个 pass 已结束，RmlUi 绘制前要自己 `setRenderTarget + beginPass`（不清屏），结束后 `endPass`（UI 接口文档 §6）。
- **Android 插件形态**：Android 上渲染器、档案等插件都是 `SHARED`，`.so` 被拷进 `app/libs/<ABI>`（`01-HelloApp/CMakeLists.txt:122-127`）。RmlUi 相关库按同一方式部署。
- **`PixelBuffer2DDesc` 必须堆分配**：`PixelBufferT` 内部保存 desc 指针，栈上的 desc 会悬空（`ImGuiImplTiny3D.cpp:403-405` 注释）。

---

## 4. 总体架构

### 4.1 模块形态

```
source/External/freetype/          FreeType 2.13.x 源码，静态库，仅被 RmlUi 链接
source/External/RmlUi/             RmlUi 6.3 源码，SHARED（rmlui），导出 Rml:: 符号
source/Plugins/RmlUi/                      引擎适配层 T3DRmlUi，SHARED
├── Include/  T3DRmlXxx.h
├── Source/   T3DRmlXxx.cpp
├── Runtime/  运行时目标
└── Editor/   编辑器目标
```

`T3DRmlUi` 是运行时后端插件，编辑器对应 `T3DRmlUiEditor`。`install` 创建 `RmlUiSystem`，经 `T3D_AGENT.setUISystem(...)` 登记，`uninstall` 注销。宿主决定加载哪些插件，Core 不按插件名选择实现。Editor / Player 经 `UISystem` 驱动运行时 UI；场景编辑与受管画布的区别见 [UI 接口文档 §2.2](UI-System-Interface-Design-todo.md)。

- `Samples`（含 `21-RmlUiApp`）与 `GamePlugin` 只经 `<Tiny3D.h>` 或聚合它的公共头使用 Core。业务创建 `UICanvas`、按值发布 `UIState`、保留 `UIConnection`，不包含或前置声明后端类型，不通过反射按名称创建具体组件，不链接插件或第三方 UI 库。
- 业务可传 `.rml` 路径；不要在 C++ 中内嵌布局、拼接样式、访问 DOM、缓存文档指针、注册原生监听器或手动 `Update()`。更换后端时仍需适配资源，编辑器自身的 ImGui 不在本次范围内。
- Core 管理画布身份、订阅、动作队列和文档状态。插件拥有组件、Context、模型快照与原生桥接对象。运行库与资产由部署层按开关交付，打包不构成业务链接（§10）。
- 插件通过 `T3DRmlUiPrerequisites.h` 引入 `<Tiny3D.h>`，不应再零散包含 Core 子头。`RmlCanvas` 当前的 `getContext()`、`documentsLoaded()`、`setDocumentsLoaded()`、`releaseContext()` 虽为 C++ 公有成员，但仅供后端内部使用。后续应收紧访问权限，保留系统和输入桥所需的访问，不通过反射、脚本或 Core 暴露原生对象。

引擎调用点见 UI 接口文档 §3–§6，受管画布的后端适配见本文 §8。

### 4.2 类结构

```mermaid
classDiagram
    Behaviour <|-- RmlCanvas
    UISystem <|-- RmlUiSystem
    Rml_RenderInterface <|-- RmlRenderInterface
    Rml_SystemInterface <|-- RmlSystemInterface
    Rml_FileInterface <|-- RmlFileInterface
    Rml_TextInputHandler <|-- RmlTextInputHandler
    IAppEventListener <|-- RmlInputBridge
    Plugin <|-- RmlUiPlugin

    RmlUiPlugin --> RmlUiSystem : install 创建并 setUISystem
    Agent --> UISystem : startup / update / shutdown / releaseAll
    ForwardRenderPipeline --> UISystem : render(camera, target, phase)
    RmlUiSystem *-- RmlRenderInterface
    RmlUiSystem *-- RmlSystemInterface
    RmlUiSystem *-- RmlFileInterface
    RmlUiSystem *-- RmlTextInputHandler
    RmlUiSystem *-- RmlInputBridge
    RmlCanvas --> RmlUiSystem : onAwake 注册 / onDestroy 注销
    RmlCanvas o-- Rml_Context

    class UISystem {
        <<interface>>
        +createCanvas(camera, desc, out)
        +startup()
        +shutdown()
        +update()
        +render(ctx, camera, target, phase)
        +isPointerOverUI()
        +wantsKeyboard()
        +releaseAll()
    }
    class RmlUiSystem {
        +registerCanvas(canvas)
        +unregisterCanvas(canvas)
        -createCanvasImpl(id, camera, desc)
        -ensureFont()
    }
    class RmlCanvas {
        -RenderMode mRenderMode
        -TArray~String~ mDocuments
        -int32 mSortOrder
        -Rml_Context mContext
    }
```

| 类 | 职责 |
|----|------|
| `RmlUiPlugin` | 插件入口。`install()`：创建 `RmlUiSystem` 并 `T3D_AGENT.setUISystem`；`uninstall()`：`setUISystem(nullptr)` 并释放 |
| `RmlUiSystem` | 实现 `UISystem`。`startup()` 安装接口、初始化并注册输入桥；`update()` 按 §4.3 投递输入、派发动作、处理加载和布局；`render()` 按相机与阶段绘制；`releaseAllImpl()` 释放 Context 与适配器；`shutdown()` 先调用 Core 的 `releaseAll()`，再关闭 RmlUi、释放 GPU 资源 |
| `RmlRenderInterface` | §7 |
| `RmlFileInterface` | §5 |
| `RmlSystemInterface` | §6.4 |
| `RmlTextInputHandler` | §6.3 |
| `RmlInputBridge` | §6.1–6.2：`AppEvent` → 事件队列 → 在 `RmlUiSystem::update()` 中投递给目标 canvas 的 `Rml::Context` |
| `RmlCanvas` | 组件。一个 canvas 对应一个 `Rml::Context`；保存文档列表、渲染模式、排序、DPI 等配置。驱动与绘制全部由 `RmlUiSystem` 完成，组件本身不参与帧更新 |

### 4.3 帧内流程

```mermaid
flowchart TB
    subgraph Poll["Application::pollEvents"]
        P1["RmlInputBridge::onAppEvent<br/>只入队，不立即处理"]
    end
    subgraph Update["Agent::update"]
        U1["Scene::update<br/>onUpdate / onLateUpdate：发布业务状态"]
        U2["UISystem::update → RmlUiSystem::update<br/>① 投递输入，原生事件只入队动作<br/>② 输入桥返回后 Core 派发动作<br/>③ 处理清理、资源变更和加载<br/>④ 同步尺寸、提交状态、更新布局"]
    end
    subgraph Render["ForwardRenderPipeline::renderForward(camera)"]
        R1["场景绘制 → onPostRender<br/>→ UISystem::render(kBeforePostProcess)"]
        R2["效果链 runCameraPostprocessing → blit"]
        R3["UISystem::render(kOverlay)<br/>该相机上各 canvas 的 Context::Render()"]
    end
    P1 --> U1 --> U2 --> R1 --> R2 --> R3
```

设计要点：

- **输入入队、在 `UISystem::update` 投递**：`pollEvents` 发生在 `update()` 之前（`T3DAgent.cpp:666-669`）。若在监听器里直接 `ProcessMouseButtonDown`，UI 回调就跑在场景 `onStart` 刷新和固定步长更新之前，回调里访问的组件状态可能还没就绪。改为入队，由 `UISystem::update` 在 `Scene::update` 之后统一投递。
- **动作有序，值可合并**：输入桥返回后 `dispatchActions()` 按画布、订阅身份校验并派发，连续两次点击是两个动作。回调和场景写入同一字段只提交最后值。首帧加载前的输入不追投；布局期间新产生的动作留到下一次派发。
- **每帧一次正常布局更新**：安全点处理延迟清理、字体、资源变更和文档请求，提交脏字段后对每个有效活动画布执行一次 `Context::Update()`。绘制只调用 `Context::Render()`，不运行游戏回调。应用 `onPreRender` 或 `onPostRender` 写入的状态在下一次 UI 更新可见。
- **画进相机目标**：编辑器 GameView（RT）与运行时窗口走同一条路径，无需特殊分支。编辑器 Scene View 的编辑器相机不挂 `RmlCanvas`，`render` 对它直接返回。

### 4.4 坐标系与尺寸

| 项 | 约定 |
|----|------|
| Context 尺寸 | 相机最终目标尺寸 × viewport 比例（`Viewport` 是归一化值），即物理像素 |
| dp-ratio | `RmlCanvas::mDpRatio > 0` 时用它；否则自动：Android `getScreenDPI() / 160`，桌面 `getScreenDPI() / 96` |
| RCSS 单位 | 作者写 `dp`，物理像素 = dp × dp-ratio；写 `px` 则为物理像素 |
| 原点 | 左上，y 向下（与 RmlUi、`setScissorRect`、`AppEvent` 一致） |
| 投影 | 由 `ctx->setViewProjectionTransform(Identity, ortho(0, W, H, 0))` 设置，取 `ctx->getProjViewMatrix()` —— **让后端自己处理 FBO 翻转**，UI 代码不写任何平台分支 |

窗口 resize（`APP_WINDOWEVENT_RESIZED`）或 RT 尺寸变化时，`RmlUiSystem::update` 在 `Context::Update()` 之前检测到相机目标尺寸差异，调用 `SetDimensions`。

---

## 5. 文件接口

### 5.1 实现

`Archive::read` 是回调式的，`DataStream` 只在回调内有效（`T3DArchive.h:43, 119`）。所以 `Open` 时把整个文件读进内存，句柄指向内存块，`Seek / Tell / Read` 都在内存上完成：

```cpp
// 建议实现：source/Plugins/RmlUi/Source/T3DRmlFileInterface.cpp
struct RmlFileHandle
{
    TArray<uint8_t> Data;
    size_t          Pos {0};
};

Rml::FileHandle RmlFileInterface::Open(const Rml::String &path)
{
    Archive *archive = T3D_ASSET_MGR.getArchive();   // CompositeArchive 搜索链
    if (archive == nullptr || !archive->exists(path))
    {
        return 0;
    }

    auto *fh = new RmlFileHandle();
    TResult ret = archive->read(path,
        [fh](DataStream &stream, const String &, void *)
        {
            fh->Data.resize(stream.size());
            stream.read(fh->Data.data(), fh->Data.size());
            return T3D_OK;
        }, nullptr);

    if (T3D_FAILED(ret))
    {
        delete fh;
        return 0;
    }
    return reinterpret_cast<Rml::FileHandle>(fh);
}
```

额外重写 `LoadFile(path, String &out)`，免掉默认实现的 Seek / Tell 往返。

### 5.2 路径约定

| 来源 | 条件 |
|------|------|
| 桌面开发 | `FileSystemArchive` / `MetaFSArchive` 挂在搜索链上，按相对 `assets/` 的路径读 |
| Android APK | `AndroidAssetArchive`（启动时最先加载，`T3DAgent.cpp:1341-1350`） |
| Bundle 发布 | `BundleFSArchive::read(name)` 查 manifest 的 path → UUID（`T3DBundleFSArchive.cpp:158-170`），**未命中直接失败、不回退** |

Bundle 能按路径读到 `.rml` / `.rcss` / `.ttf` / `.png`，前提有两个：

1. 这些文件在编辑器里生成了 `.meta`（类型 `kFile`，`T3DMeta.h:59`）—— 见 §12 待确认项。
2. `BundleBuilder` 按原始字节拷贝 `kFile` 并写入 manifest（`T3DBundleBuilderApp.cpp:634-644`，已确认）。

约定：**RML 文档内部资源一律写相对路径**（`<link href="../style/main.rcss"/>`、`src="images/btn.png"`），由 `JoinPath` 以文档目录为基准解析，因此整个 UI 目录可整体搬迁。

---

## 6. 输入、文本与系统接口

### 6.1 事件映射

`RmlInputBridge` 实现 `IAppEventListener`，在 `RmlUiSystem::startup()` 时 `T3D_APPLICATION.addEventListener(...)`。监听器只入队，`RmlUiSystem::update()` 中统一投递（UI 接口文档 §6）。

| AppEvent | Rml 调用 | 备注 |
|----------|---------|------|
| `APP_MOUSEMOTION` | `ProcessMouseMove(x, y, mods)` | 坐标先经 §6.2 映射 |
| `APP_MOUSEBUTTONDOWN / UP` | `ProcessMouseButtonDown / Up(idx, mods)` | SDL 按键 1/2/3 → Rml 0/1/2 |
| `APP_MOUSEWHEEL` | `ProcessMouseWheel(Vector2f(-x, -y), mods)` | 方向与 RmlUi SDL 后端一致 |
| `APP_FINGERDOWN / MOTION / UP` | `ProcessTouchStart / Move / End` | SDL 给归一化坐标，需乘目标尺寸 |
| `APP_KEYDOWN / UP` | `ProcessKeyDown / Up(KeyIdentifier, mods)` | 键码表移植自 RmlUi `RmlUi_Platform_SDL.cpp` 的 `ConvertKey`（MIT） |
| `APP_TEXTINPUT` | IME 组字中 → `CommitComposition`；否则 `ProcessTextInput` | 见 §6.3 |
| `APP_TEXTEDITING` | `SetCompositionRange` + `SetText` | 见 §6.3 |
| `APP_WINDOWEVENT_FOCUS_LOST` / 鼠标离开 | `ProcessMouseLeave()` | 清 hover 状态 |

投递目标：按 `RmlCanvas::mSortOrder` **降序**逐个尝试，`Process*` 返回「事件已被 UI 消费」时停止向下传递。

**门控**：`T3D_INPUT.isEnabled()` 为 false 时整批丢弃。编辑器的 Play / 焦点 / ImGui 文本输入门控（`EditorApp.cpp:879-897`）因此对 UI 同样生效。

**防止点击穿透**：经 `T3D_AGENT.getUISystem()` 判空后查询 `isPointerOverUI()` 与 `wantsKeyboard()`。结果截至最近一次 UI 投递；场景更新还看不到本帧的新触点。按钮走动作，全屏轻触在 UI 投递后的应用阶段判断命中；禁用输入时不得派发残余点击。

### 6.2 编辑器 GameView 坐标映射

编辑器中，鼠标坐标是编辑器主窗口坐标，而 UI 画在 GameView 的 RT 里，RT 又以某个偏移和缩放显示在 ImGui 窗口中（`UIGameWindow.cpp`）。

新增（建议放 Core `Input`，同时修复 `Input::getMousePosition` 在编辑器里的同一问题）：

```cpp
// 建议实现：T3DInput.h
/// 指针坐标映射：窗口坐标中 viewRect 区域对应到 targetSize 大小的渲染目标
/// \remarks 编辑器 GameView 每帧设置；运行时不设置即为恒等映射
void setPointerMapping(const Rect &viewRect, const Size &targetSize);
Vector2 mapPointer(const Vector2 &windowPos) const;
```

`UIGameWindow` 每帧在绘制 RT 图像后，用图像的屏幕矩形与 `mGameRT` 尺寸调用它；`RmlInputBridge` 统一调用 `mapPointer`。

### 6.3 文本输入与 IME

`RmlTextInputHandler` 的状态机（对照 6.3 SDL 后端 IME 实现）：

| 时机 | 动作 |
|------|------|
| `OnActivate(ctx)` | 记下当前 `TextInputContext`；`ctx->GetBoundingBox(rect)` → `Window::setTextInputRect(rect)`（候选框跟随）→ `Window::startTextInput()` |
| `APP_TEXTEDITING(text, start, length)` | 组字中：`SetCompositionRange` 后 `SetText(text, ...)`，显示下划线组字串 |
| `APP_TEXTINPUT(text)` | 正在组字则 `CommitComposition(text)`；否则 `context->ProcessTextInput(text)` |
| `OnDeactivate` / `OnDestroy` | `Window::stopTextInput()`；清空当前 context |

注意 `AppTextEditingEvent / AppTextInputEvent` 的 `text` 只有 32 字节（`T3DAppEvents.h:253-288`，与 SDL2 一致）。长组字串会被 SDL 拆成多个事件，或改发 `SDL_TEXTEDITING_EXT`（需开启 `SDL_HINT_IME_SUPPORT_EXTENDED_TEXT`）。v1 先按 32 字节处理，中文输入法逐词提交时足够。

### 6.4 平台层需补的 API

当前平台层**没有**以下任何封装（全仓库无 `SDL_StartTextInput / SDL_SetClipboardText / SDL_CreateSystemCursor` 的非 imgui 调用）：

| API | 放置位置 | SDL2 实现 |
|-----|---------|-----------|
| `startTextInput() / stopTextInput() / setTextInputRect(rect)` | `IWindowInterface` + `Window` | `SDL_StartTextInput / SDL_StopTextInput / SDL_SetTextInputRect`；Android 上 `SDL_StartTextInput` 即弹出软键盘 |
| `getClipboardText() / setClipboardText()` | `Application` 或 `Window` | `SDL_GetClipboardText`（需 `SDL_free`）/ `SDL_SetClipboardText` |
| `setSystemCursor(SystemCursor)` | `Window` | `SDL_CreateSystemCursor` 缓存 + `SDL_SetCursor`；RmlUi 光标名 → 枚举映射（`pointer`→Hand、`text`→IBeam、`move`→SizeAll …） |

桌面与移动端适配器（`T3DSDLDesktopWindow.cpp`、`T3DSDLMobileWindow.cpp`）各实现一份；`Null` / 无窗口平台空实现。

**编辑器冲突**：ImGui 也监听 SDL 文本事件。Play 模式下 UI 输入框获得焦点时，ImGui 不应同时调用 `SDL_StopTextInput`。`EditorApp` 在 `UISystem::wantsKeyboard()` 为 true 时跳过 ImGui 的文本输入控制（经 Core 接口查询，编辑器不链接 `T3DRmlUi`）。

---

## 7. 渲染接口

### 7.1 GPU 资源

| 资源 | 数量 | 说明 |
|------|------|------|
| `RmlUI-Color` / `RmlUI-Texture` 内置 shader | 各 1 | §7.5 |
| 顶点声明 | 1 | `Position: FLOAT2`、`Color: UBYTE4_NORM`、`TexCoord: FLOAT2`，**顺序与 `Rml::Vertex` 一致**（ImGui 是 pos / uv / col，不能照抄） |
| 常量缓冲 | 1（动态） | `float4x4 Transform; float2 Translation;` 每次绘制写一次 |
| BlendState | 2 | 预乘 alpha：`Src = kOne, Dst = kOneMinusSrcAlpha`（颜色与 alpha 相同）；`Replace`：关闭混合（Phase 5 layer 合成用） |
| DepthStencilState | 4 | 无模板；模板测试 `Equal ref`；写模板 `Replace`；写模板 `Incr`（clip mask，§7.4） |
| RasterizerState | 2 | `CullMode = kNone`、`ScissorEnable = true / false` |
| SamplerState | 1 | Linear + Clamp |

### 7.2 Geometry

```cpp
// 建议实现
struct RmlGeometry
{
    VertexBufferPtr VB;
    IndexBufferPtr  IB;
    uint32_t        IndexCount {0};
};

Rml::CompiledGeometryHandle RmlRenderInterface::CompileGeometry(
    Rml::Span<const Rml::Vertex> vertices, Rml::Span<const int> indices)
{
    auto *geo = new RmlGeometry();
    geo->VB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(sizeof(Rml::Vertex), vertices.size(), /*buffer*/...,
        MemoryType::kVRAM, Usage::kStatic, kCPUNone);
    geo->IB = T3D_RENDER_BUFFER_MGR.loadIndexBuffer(IndexType::E_IT_32BITS, indices.size(), /*buffer*/...,
        MemoryType::kVRAM, Usage::kStatic, kCPUNone);
    geo->IndexCount = static_cast<uint32_t>(indices.size());
    return reinterpret_cast<Rml::CompiledGeometryHandle>(geo);
}
```

每个 geometry 一对静态缓冲，与 RmlUi 官方 GL3 / DX11 后端的做法一致：RmlUi 会缓存编译结果，元素不变就不会重新编译。`ReleaseGeometry` 只 `delete` 包装结构，缓冲由智能指针 + 资源管理器 `GC()` 延迟回收，RHI 线程开启时同样安全。

小 geometry 极多（每个元素背景、每段文本各一个）会产生大量小缓冲，是潜在的性能点 —— 见 §11 第 6 条与 Phase 4 的测量项。

### 7.3 绘制

```cpp
// 建议实现
void RmlRenderInterface::RenderGeometry(Rml::CompiledGeometryHandle handle,
    Rml::Vector2f translation, Rml::TextureHandle texture)
{
    auto *geo = reinterpret_cast<RmlGeometry *>(handle);
    PixelBuffer2D *tex = reinterpret_cast<PixelBuffer2D *>(texture);

    bindProgram(tex != nullptr ? mTextureProgram : mColorProgram);   // 程序变化时才重新绑定
    writeConstants(mTransform, translation);                         // Transform × (pos + translation)

    if (tex != nullptr)
    {
        PixelBuffers texs; texs.push_back(PixelBuffer2DPtr(tex));
        mCtx->setPSPixelBuffers(0, texs);
    }

    VertexBuffers vbs; vbs.push_back(geo->VB);
    VertexStrides strides; strides.push_back(sizeof(Rml::Vertex));
    VertexOffsets offsets; offsets.push_back(0);
    mCtx->setVertexBuffers(0, vbs, strides, offsets);
    mCtx->setIndexBuffer(geo->IB.get());
    mCtx->render(geo->IndexCount, 0, 0);
}
```

注意：GL 下必须先 `setVertexDeclaration`（VAO）再绑 VB / IB（`ImGuiImplTiny3D.cpp:577-579` 的注释）。

`UISystem::render` 中一台相机、一个阶段的外层流程：

```cpp
// 建议实现：RmlUiSystem::render
void RmlUiSystem::render(RHIContext *ctx, Camera *camera, RenderTarget *target, UIRenderPhase phase)
{
    collectCanvases(camera, phase, mDrawList);     // 挂在该相机 GameObject 上、渲染模式匹配的 canvas，按 SortOrder 升序
    if (mDrawList.empty())
    {
        return;                                    // 编辑器相机、无 UI 的相机走这里
    }

    ctx->setRenderTarget(target);
    ctx->setViewport(camera->getViewport());
    ctx->beginPass();                              // 不清屏
    mRenderInterface->beginFrame(ctx, W, H);       // 设投影、状态、scissor 归位
    for (RmlCanvas *canvas : mDrawList)
    {
        canvas->getContext()->Render();            // Update() 已在 update() 中完成
    }
    mRenderInterface->endFrame();                  // scissor 恢复全屏、关 stencil
    ctx->endPass();
}
```

### 7.4 Scissor、Transform 与 Clip Mask

- **Scissor**：`EnableScissorRegion(false)` 切到不带 scissor 的 RasterizerState；`SetScissorRegion` 直接 `ctx->setScissorRect`（左上原点；GL 的 FBO 翻转问题由 §3.4 的修复兜底）。
- **Transform**（Phase 2）：`SetTransform` 存下矩阵（`nullptr` → 单位阵），写入常量缓冲。RmlUi 的 `Matrix4f` 默认列主序（`RMLUI_MATRIX_ROW_MAJOR=OFF`），与引擎 `Matrix4` 的内存布局及 shader 中 `mul` 的顺序要对齐一次（§12 待确认项）。
- **Clip Mask**（Phase 2）：RmlUi 在两种情况下使用 —— 带 transform 的元素裁剪（scissor 只能是轴对齐矩形）和 `border-radius` + `overflow: hidden`。用 stencil 实现，对照官方 GL3 后端：

| 操作 | 实现 |
|------|------|
| `RenderToClipMask(Set)` | 清 stencil 为 0 → 关颜色写入 → `Replace` 写 1 → ref = 1 |
| `RenderToClipMask(SetInverse)` | 清 stencil 为 1 → 关颜色写入 → `Replace` 写 0 → ref = 1 |
| `RenderToClipMask(Intersect)` | 关颜色写入 → `Incr` → ref += 1 |
| `EnableClipMask(true)` | 后续绘制使用 `Equal ref` 测试 |

前提是最终目标带 stencil 缓冲。编辑器 GameView RT 带深度模板（`EditorSceneImpl.cpp:384-388`）；窗口目标视后端而定。没有 stencil 时降级为不裁剪，并输出一次 warning。

### 7.5 内置 shader

```
// assets/editor/builtin/shaders/RmlUI-Texture.tshader（示意）
// 不写 Queue 标签：UI 不进渲染队列（§3.3），Overlay 队列是场景队列（§3.2）
ZWrite Off  ZTest Always  Cull Off
Blend One OneMinusSrcAlpha          // 预乘 alpha
// VS: o.pos = mul(tiny3d_MatrixVP, mul(Transform, float4(v.pos + Translation, 0, 1)));
//     o.color = v.color; o.uv = v.uv;
// PS: return _MainTex.Sample(sampler_MainTex, uv) * color;
```

`RmlUI-Color` 同构，PS 直接返回顶点色。采样器命名必须是 `Texture2D _MainTex; SamplerState sampler_MainTex;` —— D3D11 反射要求 sampler 变量名以 `sampler` 开头。

运行时绑定：按 UUID 加载内置 Shader → 取 technique 第一个 pass 的无关键字变体 → `ctx->setVertexShader / setPixelShader`；常量通过变体反射得到的 CB 布局写入。`ForwardRenderPipeline::setupShaders / setupShaderConstants`（`T3DForwardRenderPipeline.cpp:1092-1205`）已有这段逻辑，但它是管线的私有成员 —— Phase 1 先抽一个 Core 内的公共工具函数（例如 `ShaderBinder`），管线与 RmlUi 共用，避免复制。

### 7.6 纹理

| 入口 | 实现 |
|------|------|
| `GenerateTexture(rgba, dims)` | 堆分配 `PixelBuffer2DDesc`，`E_PF_R8G8B8A8`，`shaderReadable = true` → `loadPixelBuffer2D`。数据已预乘 |
| `LoadTexture(dims, source)` | `RmlFileInterface` 读字节 → `ImageCodec::decode(data, size, image)` → 转 RGBA8 → **CPU 预乘 alpha** → 同上 |
| `ReleaseTexture` | 从句柄表移除智能指针 |

句柄即 `PixelBuffer2D *`，句柄表 `TUnorderedMap<PixelBuffer2D*, PixelBuffer2DPtr>` 持有引用（同 `ImGuiImplTiny3D::registerTexture`，`:425-430`）。

Phase 4 扩展：`source` 以 `.ttexture` 结尾时改走 `T3D_ASSET_MGR.loadTexture(path)`，直接复用引擎纹理资源（含压缩格式与 mipmap）。

### 7.7 状态隔离

UI 绘制夹在 `UISystem::render` 里，进入前上一个 pass 已结束；`kOverlay` 阶段退出后管线立刻 `ctx->reset()`（`T3DForwardRenderPipeline.cpp:595`），`kBeforePostProcess` 阶段之后紧接着是效果链，效果自己会完整设置状态。所以渲染接口只需：

1. `beginFrame` 时**完整**设置所有状态，不假设任何继承状态；
2. `endFrame` 时把 scissor 恢复为全屏、关闭 stencil 测试 —— `reset()` 是否覆盖 scissor 未经实测，保守起见自行恢复。

---

## 8. 受管画布与插件适配

### 8.1 组件与相机

业务持有 `UICanvas` 值句柄。插件在相机宿主上创建 [`RmlCanvas`](../../source/Plugins/RmlUi/Include/T3DRmlCanvas.h)，沿用 `onAwake` 创建 Context 和登记组件的路径。创建失败只回滚本次组件；已有同类组件则报重复，不接管场景、Inspector 创建的组件，不清空其多文档配置。

- **场景编辑约束**：画布与 `Camera` 必须在同一 `GameObject`，只建带 Transform 的独立节点或相机子节点都不会被该相机绘制。计划由插件声明 UI 分类和画布用途，菜单与 Inspector 共用候选及校验逻辑。当前 `RmlCanvas` 只声明了 `TCLASS()`，尚无该用途元数据；不得用具体类名字符串作为回退。
- 保持 `Documents`、`SortOrder`、`DpRatio`、`RenderMode` 的反射名称和序列化值。运行时句柄、状态和回调不写入场景。
- `UIRenderPhase::kOverlay` 为 1，`RenderMode::kOverlay` 为 0，两者的 `kBeforePostProcess` 也相反，按枚举名称显式映射，不能按整数强转。绘制按 `sortOrder` 升序、输入降序；`dpRatio <= 0` 使用平台值。拒绝无效阶段和非有限比例。
- 在 `render(camera)` 依宿主、阶段和激活状态筛选，不在组件里另做帧更新。多台相机共享窗口时，把全屏 HUD 交给最后绘制的呈现相机，避免被后续相机覆盖。

### 8.2 快照与命名动作

一个受管画布使用一个 Context，最多一个模型和一份主文档。插件在加载前校验初值，再创建模型和声明动作。失败须撤销半成品。标量 getter 只读取插件保存的快照。列表按 `UIList.columns` 声明行结构，通过索引和字段名访问当前快照，不跨更新缓存数组元素地址。整表在安全点替换，按顶层键标脏。模型名、字段和动作均来自调用方，不在插件写死样例逻辑。

例如 `items` 初始为空时也要声明列。以下为业务片段，假定 `canvas` 已创建且尚未加载文档；增删分两次 UI 更新观察，清空时保留 `columns`。

```cpp
UIList items;
items.columns = {{"name", UIScalarKind::kString}, {"count", UIScalarKind::kInt32}};
TResult rc = canvas.bindModel("hud", UIState{{"items", items}});
// 绑定成功后，在业务增删物品时提交新快照：
if (T3D_SUCCEEDED(rc)) {
    items.rows.push_back({{"name", String("Potion")}, {"count", int32_t{2}}});
    rc = canvas.setValue("items", items);
}
```

RML 在 `data-model="hud"` 下用 `data-for="item : items"` 展示 `{{ item.name }} × {{ item.count }}`。按钮用 `data-event-click="hit"` 等命名动作。插件对每个动作只绑定一次原生桥；桥只按画布身份和动作名调用 `queueAction`，不捕获业务对象。Core 持有回调并校验订阅序号，断开再订阅不会收到旧事件。

### 8.3 加载、重载与销毁

- `loadDocument` 受理请求后进入 `kPending`，在活动画布的加载点尝试一次。受管主文档只走一条加载路径，不能与原组件的多文档加载重复。显示后上报 `kReady`；失败上报 `kFailed`，记录路径与结果，不逐帧重试。修复资源后可显式 `reloadDocument()`。
- 可监控文件系统的播放态下，RCSS 变更只刷新样式，RML 变更重建文档、丢弃旧文档未派发动作，复用 Context、当前模型和订阅。重载失败可能暂时无画面，不保证保留焦点或未绑定文本。APK 内资产不承诺自动监控。
- 停用宿主暂停输入、派发和更新，保留状态。回调内 `close()` 立即失效所有副本并停止派发；物理移除、重载等到输入和回调栈退出。宿主销毁走同一失效路径，不递归移除自身。先让 Context 停止引用 getter 和集合定义，再销毁适配器。
- `releaseAll()` 清空队列和业务回调、失效句柄后才释放后端实例；重新 Play 使用新身份。`shutdown()` 在 RHI 销毁前复用清理流程。不要从正在执行的回调里直接卸载 DLL（§11 第 3 条）。

---

## 9. TypeScript / V8 脚本绑定

> 引擎脚本路线为 **TypeScript + V8**（[`引擎接入TypeScript和V8.md`](引擎接入TypeScript和V8.md)，下称「V8 文档」），不使用 Lua。脚本绑定不在首版范围内，后续业务入口以 §9.2 的 Core 契约为准。

### 9.1 可行性

- **RmlUi 内核与脚本语言无关**。官方的 Lua 支持只是一个可选插件（`RMLUI_LUA_BINDINGS`，本方案保持 `OFF`），它完全基于 RmlUi 公开的 C++ 扩展点实现，没有用到内部接口。同样的扩展点可以接 V8。
- **官方没有 JS / TS 绑定**，社区有过 Duktape / QuickJS 的私有接入，但没有可直接复用的成熟插件，需要自己实现。
- **编译与绑定**：TS 先由 `tsc` / esbuild 编译为 JS（V8 文档 M4.6），适配工作包括 V8 绑定和 `.d.ts` 类型声明。UI 后端无需直接接触 JS 函数或对象。

以下为第三方原生扩展点调研，仅供对照，不是拟实现的脚本 API：

| 扩展点 | 用途 | Lua 插件中的对应 |
|--------|------|-----------------|
| `Rml::Plugin`（`OnContextCreate / OnContextDestroy / OnDocumentLoad / OnDocumentUnload / OnElementCreate / OnElementDestroy`） | 跟踪对象生命周期，元素销毁时让 JS 包装失效 | 插件主类 |
| `Rml::EventListener` | 把 JS 函数挂到元素上（`addEventListener`） | Lua 事件监听器 |
| `Rml::EventListenerInstancer`（`Factory::RegisterEventListenerInstancer`） | RML 中的内联事件属性 `onclick="..."` 编译为 JS 函数 | 内联事件 |
| `Rml::ElementInstancer` 注册 `body` → `ElementDocument` 子类，重写 `LoadInlineScript / LoadExternalScript` | RML 中的 `<script>` 标签 | Lua 文档类 |
| `Rml::DataModelConstructor::BindCustomDataVariable` + 自定义 `Rml::VariableDefinition`；`BindEventCallback` | 数据模型绑定到 JS 对象；`data-event-*` 回调进 JS | Lua 数据模型 |

### 9.2 后续脚本边界（不在首版范围内）

上表是第三方扩展点调研，不是脚本公开 API。后续若提供 TypeScript 绑定，应复用 Core 契约。结构和样式仍在资源中，逻辑放在 `ScriptBehaviour`；不向脚本导出插件组件、原生 Context、DOM 或事件对象，不引入内联脚本入口。

### 9.3 模块与依赖

脚本模块依赖 Core，`v8::` 限于脚本模块。`TINY3D_BUILD_SCRIPT` 关闭时 C++ 接口不受影响。若 V8 文档 M4.2 的 RTTR 自动绑定不能覆盖值类型、订阅令牌，需评估手写绑定；`.d.ts` 只描述引擎公开契约。

### 9.4 值编组、调用时机与异常

复用 V8 文档 M4.2 的转换设施，按模型声明校验 `boolean`、`number`（区分 `int32_t` 与 `float`）、UTF-8 文本和带列声明的列表。按值提交，不保存 JS 对象地址，不在布局期间进入 V8 取值。

主线程派发命名动作时建立 `HandleScope`、`Context::Scope` 和 `TryCatch`，异常转日志。渲染阶段不运行脚本，回调内关闭遵守 §8.3。

### 9.5 生命周期与热重载

V8 文档 M4.7 的实例重建需考虑旧实例 `onDisable` 断开订阅、`Reset`、新实例回填字段后 `onEnable` 重新订阅。资源重载与脚本实例重建分开处理；前者保留订阅，后者不复用旧闭包。业务插件卸载前清空回调，所有 `v8::Global` 须在 isolate 销毁前释放。

---

## 10. 构建与部署

实际入口为 `source/Samples/CMakeLists.txt` 的 `tiny3d_deploy_sample`。样例只对 `Tiny3DSampleRuntime` 建立构建顺序依赖。Windows 的 `Tiny3DSampleAssets` 及 Android 的 `deployTiny3DSampleAssets` 共用 `source/CMake/Utils/DeploySampleAssets.cmake`。`JsonArchive` 顺序读取 `Magic`、`Version`、`Object`，因此只替换并回读校验插件数组，不能将整份配置按键重排。

Android 在样例 `Android` 目录使用 `gradlew.bat :app:assembleDebug -PTINY3D_BUILD_RMLUI=ON` 或 `OFF`。`source/Platform/Android/tiny3d-sample-runtime.gradle` 在合并前过滤旧配置和旧 UI 资源；库由 app 的 CMake 目标及其运行依赖提供，不取历史 `app/libs`。这些样例内嵌的 Tiny3D 库只提供 Java 和资源，独立 AAR 仍自行构建原生库。不同样例共享引擎 ABI 输出目录，切换构建组合时应串行构建。

### 10.1 FreeType

- 源码放 `source/External/freetype/`（RmlUi 官方支持 2.13.3），**静态库 + PIC**，仅被 `rmlui` 链接。
- 关闭可选依赖：`FT_DISABLE_ZLIB`、`FT_DISABLE_BZIP2`、`FT_DISABLE_PNG`、`FT_DISABLE_HARFBUZZ`、`FT_DISABLE_BROTLI` 全部 `ON`。
- RmlUi 的 CMake 通过 `find_package(Freetype)` 查找。引擎的 `CMAKE_MODULE_PATH` 已指向 `source/CMake/Packages/`（`source/CMakeLists.txt:209-214`），而那里恰好有一个无人使用的 `FindFreetype.cmake`。**改写它**：in-tree 的 `freetype` target 存在时，直接导出 `Freetype::Freetype` 并设置 `FREETYPE_FOUND` 等变量，从而让 RmlUi 的查找命中源码构建的 target（见 §12 待确认项）。

选源码编入而非预编译，是因为 Android 要多 ABI，预编译要维护「Windows x64 + Android arm64-v8a + armeabi-v7a + x86_64」四份二进制；FreeType 自带 CMake 且无强制依赖，源码编入代价最低。

### 10.2 RmlUi

```cmake
# 建议实现：source/External/RmlUi/CMakeLists.txt 的包装层（上游源码放子目录 RmlUi-6.3/）
set(BUILD_SHARED_LIBS            ON  CACHE BOOL "" FORCE)   # 仅作用于此子树，见下
set(RMLUI_SAMPLES                OFF CACHE BOOL "" FORCE)
set(RMLUI_FONT_ENGINE            "freetype" CACHE STRING "" FORCE)
set(RMLUI_LUA_BINDINGS           OFF CACHE BOOL "" FORCE)   # 脚本走 V8 自研绑定（§9）
set(RMLUI_SVG_PLUGIN             OFF CACHE BOOL "" FORCE)
set(RMLUI_LOTTIE_PLUGIN          OFF CACHE BOOL "" FORCE)
set(RMLUI_TRACY_PROFILING        OFF CACHE BOOL "" FORCE)
set(RMLUI_PRECOMPILED_HEADERS    ON  CACHE BOOL "" FORCE)
set(RMLUI_THIRDPARTY_CONTAINERS  ON  CACHE BOOL "" FORCE)
add_subdirectory(RmlUi-6.3)
set_property(TARGET rmlui PROPERTY FOLDER "External/RmlUi")
```

- `BUILD_SHARED_LIBS` 是全局变量，必须在包装 `CMakeLists.txt` 内以 `block()` / 函数作用域隔离，或在 `add_subdirectory` 之后恢复，避免影响 protobuf / rttr。
- 第三方库是后端实现依赖。是否需要单独部署动态库取决于插件实际依赖，不得向业务透传头文件、编译选项或链接需求。
- Debugger 插件（`rmlui_debugger`）只在非 Shipping 配置链接。
- `source/External/CMakeLists.txt` 增加 `add_subdirectory(freetype)` 与 `add_subdirectory(RmlUi)`，受新选项 `TINY3D_BUILD_RMLUI`（桌面与 Android 默认 `ON`）控制。

### 10.3 `T3DRmlUi`

- `source/Plugins/CMakeLists.txt` 加 `add_subdirectory(RmlUi)`（受 `TINY3D_BUILD_RMLUI` 控制）。
- Runtime 和 Editor 插件目标分别依赖 `T3DCore` 和 `T3DCoreEditor`，应将 `rmlui_core` 及非 Release 的 `rmlui_debugger` 设为插件私有依赖。Core、插件和业务模块按同一版接口重编，不承诺旧二进制 ABI 兼容。
- `tiny3d_enable_reflection(T3DRmlUi ...)` 生成 `RmlCanvas` 的反射代码；rpp 约束：每个带 `TCLASS` 的非模板头必须有同名 `.cpp`。
- 导出宏 `T3D_RMLUI_API`，日志标签 `LOG_TAG_RMLUI`。

### 10.4 部署

以下针对动态插件路径。`Samples` 的公共部署逻辑负责库、配置和资源清单，单独构建样例可用构建顺序依赖或部署目标，不用 `target_link_libraries` 捎带生成插件。静态宿主如需注册，由最终装配层单独处理，不能据此推断静态启动链已验证。

- 以 `assets/config/{Windows,Android}/Tiny3D.cfg` 为模板，在部署目录按 `TINY3D_BUILD_RMLUI` 生成或选择最终配置。只处理 `pluginSettings.plugins` 中对应插件条目，保持其他插件顺序，不覆盖仓库模板。
- **ON**：最终配置只有一个 `T3DRmlUi` 条目，部署插件及其真实动态依赖、RML/RCSS、字体、纹理和着色器；加入 `21-RmlUiApp`。检查 Windows 实际启动目录和共享该配置的每个 APK 的 `assets/Tiny3D.cfg`、`assets/assets/samples/ui/` 与 `lib/<abi>/`。Gradle 与 CMake 使用同一开关和同一份配置，避免后续复制覆盖。
- **OFF**：最终配置不请求该插件，排除残留 UI 库，不构建专用样例。普通样例应能无 HUD 启动，仍保留快捷键、触摸与自检。配置仍要求加载但库缺失时，应报告部署错误；不能全局忽略插件加载失败。
- **边界检查**：检查三个样例的手写源码、实际编译命令和链接响应文件，排除插件及第三方头路径、原生类型、字符串反射和内嵌标记。用 Windows `dumpbin /DEPENDENTS` 或 NDK `llvm-readelf -d` 检查样例自身可执行文件或 `.so`，不应直接导入 UI 插件或第三方 UI 库。插件自己的依赖与打包清单另查。

**TinyEditor 单独验收（待修复）**：`EditorApp` 自建 `Settings`，目前无条件加入 `T3DRmlUiEditor`。修改样例 `Tiny3D.cfg` 不会改变该列表。宿主装配应与 `TINY3D_BUILD_RMLUI` 一致：ON 时保证编辑器插件先构建并部署，显式要求的库缺失时报告错误；OFF 时不登记、不依赖该目标。清除旧插件后验证 OFF 能启动、ImGui 可用、场景画布创建入口置灰；再切回 ON 验证预览与 Play / Stop。样例的 ON/OFF 测试不能替代这项验收。

### 10.5 字体

- 默认字体：`assets/fonts/` 放一套 Latin 字体 + 一套**子集化**的思源黑体 / Noto Sans SC（常用 3500 字 + 标点，约 1–2 MB；全量 CJK 字体 10 MB 以上，不适合移动端包体）。
- `RmlUiSystem` 初始化时 `Rml::LoadFontFace(path, /*fallback_face*/ true)` 加载 CJK 字体作为回退字体；项目字体可在 RCSS 中用 `@font-face`（6.3 新增）声明。
- 字体路径同样走 `RmlFileInterface`，Bundle 发布路径一致。

---

## 11. 风险与已知坑

1. **GL 渲染到纹理时 scissor 上下颠倒**（§3.4）：Phase 1 必须修，否则 GL4 / GLES3 下 GameView 与带后处理的相机里所有裁剪（滚动区域、`overflow: hidden`）都错位。
2. **预乘 alpha 贯穿全链路**：顶点色、`GenerateTexture`、`LoadTexture`、混合因子必须一致使用预乘。任一环节用了直通 alpha，表现为半透明边缘发黑或发白。`LoadTexture` 的 CPU 预乘最容易漏。
3. **业务 DLL 卸载**：业务不向 `Rml::Factory` 注册对象。即使状态按值保存，Core 持有的 `TFunction` 仍可能在业务 DLL 中执行或析构。`PlayModeController::unloadGamePlugin` 必须等动作派发栈退出，调用 `releaseAll()`，在卸载前释放全部回调和临时副本。卸载 UI 后端本身还须先销毁插件组件并排空延迟销毁队列；不支持带存活组件热切换后端。
4. **输入事件时机**：若图省事在 `pollEvents` 回调里直接投递给 RmlUi，UI 回调会早于场景 `onStart` 刷新。坚持「入队 + `UISystem::update` 投递」（§4.3）。
5. **Vulkan 的 pass 管理**：`UISystem::render` 里必须自己 `beginPass / endPass`，且 `beginPass` 不能清掉已有颜色 —— 需确认 Vulkan 后端在未调用 `clearColor` 时 render pass 的 loadOp 是 `LOAD`（UI 接口文档 §9 第 1 项）。
6. **小 geometry 数量**：复杂界面可能有上千个 geometry，每个一对静态缓冲，每次绘制写一次常量缓冲。桌面问题不大；移动端若成为瓶颈，优化方向是把 translation 合进顶点（放弃 geometry 复用）或做 geometry 大缓冲子分配。Phase 4 用 RmlUi 自带 Debugger + 帧统计实测。
7. **编辑器文本输入冲突**：ImGui 与 RmlUi 都会控制 `SDL_StartTextInput / StopTextInput`，需按 §6.4 让二者互斥。
8. **32 字节文本事件上限**（§6.3）：超长组字串需要 SDL 的扩展事件，v1 不处理。
9. **字体包体**：全量 CJK 字体对移动端包体影响大，必须子集化；动态字符（玩家昵称）超出子集时需要系统字体回退（Android 读 `/system/fonts`），排 Phase 6。
10. **MSAA**：UI 画在已 resolve 的最终目标上，不参与 MSAA。RmlUi 的文字与圆角自带 alpha 抗锯齿，一般无影响；倾斜的 transform 元素边缘会有锯齿。
11. **RmlUi 布局行为随版本变化**：6.3 有两项会改变布局的 breaking change（滚动容器尺寸、表单控件按 dp-ratio 缩放）。升级 RmlUi 版本时要回归 UI 截图。
12. **脚本重载**（§9.5）：新实例不得收到旧订阅的排队事件，也不得复用已失效的画布。
13. **退出时 V8 句柄泄漏或崩溃**（§9.5）：在 isolate 销毁前释放回调持有的 `v8::Global`，核对 `ScriptEngine` 与 UI 的关闭顺序。
14. **数据模型跨边界开销**（§9.4）：大列表整表提交时需测量转换、快照复制及布局开销，避免每帧重复提交未变化的列表。

---

## 12. 待确认项（落地前逐条验证）

| # | 问题 | 验证方式 |
|---|------|---------|
| 1 | GL4 / GLES3 的 `setViewport` 在 FBO 下是否与投影翻转一致（与 scissor 同类问题） | 读 `GL4Context::setViewport`；GameView 中设置非全屏 viewport 实测 |
| 2 | Vulkan 后端在不调 `clearColor` 时 `beginPass` 的 loadOp | 见 UI 接口文档 §9 第 1 项（接口落地时即验证） |
| 3 | `ctx->reset()` 是否恢复 scissor 与 stencil 状态 | 见 UI 接口文档 §9 第 2 项 |
| 4 | 编辑器是否为 `.rml / .rcss / .ttf / .otf / .png` 自动生成 `kFile` 类型的 `.meta` | 读 `MetaFSMonitor` 的扩展名分支；新建文件实测 |
| 5 | RmlUi 6.3 CMake 查找 FreeType 的确切形式（`find_package(Freetype)` 的版本要求、是否使用 `Freetype::Freetype` target） | 读上游 `CMakeLists.txt`；改写后的 `FindFreetype.cmake` 能否命中 in-tree target |
| 6 | 引擎 `Matrix4` 的内存布局与 shader `mul` 顺序，相对 RmlUi 列主序 `Matrix4f` 是否需要转置 | 写一个 `transform: rotate(30deg)` 的元素，四后端对比 |
| 7 | `Input` 在编辑器 Play 模式下 `getMousePosition` 确实是主窗口坐标（§3.7 的推断） | 在 GameView 左上角点击，打印坐标 |
| 8 | Android `getScreenDPI()` 的返回值语义（物理 DPI 还是 density × 160） | 读 `T3DAndroidDeviceInfo.cpp`；在 Pixel 7 上打印 |
| 9 | `rmlui` 与引擎各 `.so` 在 Android 上是否统一使用 `c++_shared` STL | 检查 Android 工具链参数；STL 不一致会导致跨库 `std::string` 崩溃 |
| 10 | 内置 shader 是否已含 ESSL / SPIR-V 变体（`BuiltinGenerator` 只传 `-t hlsl`，§3.5） | 检查 `assets/editor/builtin/shaders/*.tshader` 的语言键；Android 上加载任一内置 shader 实测 |
| 11 | RmlUi 6.3 中 `BindCustomDataVariable`、`VariableDefinition` 虚函数签名、`Plugin` 回调列表、`ElementDocument::LoadInlineScript` 签名是否与 §9.1 一致 | 读上游 `Include/RmlUi/Core/DataModelHandle.h`、`DataVariable.h`、`Plugin.h`、`ElementDocument.h`；对照 Lua 插件源码 `Source/Lua/` |
| 12 | `ScriptEngine::shutdown` 与 `UISystem::shutdown` 在 `~Agent` 中的实际先后顺序（§9.5） | V8 M4.1 落地后读 `~Agent`；记录订阅释放和 isolate 销毁的顺序 |

---

## 13. 现有代码改动清单

| # | 文件 | 改动 | 阶段 |
|---|------|------|------|
| 1 | `source/External/CMakeLists.txt`、新增 `source/External/freetype/`、`source/External/RmlUi/` | 源码编入，受 `TINY3D_BUILD_RMLUI` 控制 | 0 |
| 2 | `source/CMake/Packages/FindFreetype.cmake` | 改写为优先命中 in-tree `freetype` target | 0 |
| 3 | `source/CMakeLists.txt`、`source/Plugins/CMakeLists.txt` | 新选项 `TINY3D_BUILD_RMLUI`；Plugins 里 `add_subdirectory(RmlUi)` | 0 |
| 4 | 新增 `source/Plugins/RmlUi/` | 适配层模块全部代码 | 0–4 |
| 5 | Core `UISystem` 接口及其全部调用点（Agent、渲染管线、`PlayModeController`、`EditorApp` 文本输入门控） | 按 UI 接口文档 §3–§7 实施。编辑器的文本输入互斥（§6.4）与卸载业务插件前的清理都经接口完成，编辑器**不链接** `T3DRmlUi` | 前置 |
| 6 | `source/Plugins/Renderer/OpenGL4/.../T3DGL4Context.cpp`、`OpenGLES3/.../T3DGLES3Context.cpp` | `setScissorRect` 在 `mRenderingToFBO` 时不翻转 y（§3.4） | 1 |
| 7 | `source/Core/.../T3DForwardRenderPipeline.*` → 新增 `ShaderBinder`（暂名） | 把 `setupShaders / setupShaderConstants` 抽成公共工具，管线与 RmlUi 共用 | 1 |
| 8 | `source/Tools/BuiltinGenerator/...`、`assets/editor/builtin/shaders/` | 新增 `RmlUI-Color`、`RmlUI-Texture` 内置 shader（Phase 5 再加 gradient / blur 等），UUID 用 `BuiltinGuidUtil::readExistingMetaUUID` 保持稳定；scc 调用改为输出全部目标语言（§3.5） | 1 |
| 9 | `source/Platform/Include/Adapter/T3DWindowInterface.h`、`Window`、桌面 / 移动 SDL 适配器 | `startTextInput / stopTextInput / setTextInputRect`、剪贴板、系统光标（§6.4） | 3 |
| 10 | `source/Core/Include/Input/T3DInput.h/.cpp` | `setPointerMapping / mapPointer`，`getMousePosition` 同步走映射（§6.2） | 3 |
| 11 | `source/Editor/TinyEditor/UIGameWindow.cpp` | 每帧设置指针映射 | 3 |
| 12 | Windows / Android 配置与样例部署逻辑 | 按开关处理最终插件条目、运行库和资源（§10.4） | 1 |
| 13 | `22-DynamicBatchApp`、`30-ClearColorMRTApp`、`21-RmlUiApp` 与 `assets/samples/ui/` | 业务使用 Core API，布局和样式移入资源；移除后端编译与链接依赖 | 1–4 |
| 14 | `source/Core/.../Script/T3DScriptEngine.h`（V8 文档 M4.2） | 新增手写原生绑定注册接口（如 `registerNativeModule`），供非 RTTR 类型使用（§9.3） | S1 |
| 15 | `source/Core/Source/Kernel/T3DAgent.cpp` | 核对 `~Agent` 中 `ScriptEngine::shutdown()` 与 `UISystem::shutdown()` 的先后顺序（§9.5） | S1 |
| 16 | V8 文档 M4.7 热重载流程 | 明确「旧实例 `onDisable` → `Reset` → 新实例回填 → `onEnable`」（§9.5） | S1 |
| 17 | 脚本模块及类型声明 | 后续若启用脚本，仅绑定 Core 业务契约（§9） | S1–S2 |

---

## 14. 分阶段实施计划

### 统一接口回归清单

已执行的用例和未覆盖项见 [UI 接口文档 §8.1](UI-System-Interface-Design-todo.md)。`RmlModelTests` 与 `*AppUITests` 属于后端白盒测试，只有专用测试代码可以直接驱动原生模型或查询 DOM；验证业务依赖时检查正式样例目标。

- **平台与开关**：按 §10.4 检查配置和最终产物。Windows ON 测三个样例，OFF 测两个普通样例；Android ON 测 `21-RmlUiApp`、`22-DynamicBatchApp`，OFF 测 `22-DynamicBatchApp` 及一个非 UI 样例。在同一输出环境至少切换一次 ON → OFF → ON，另测配置要求插件但缺库的负例。
- **22-DynamicBatchApp**：`dynamic_batch.rml` 与同名 RCSS；切换、启用、禁用三个按钮与快捷键同步，HUD 点击和空白轻触各只切换一次，拖动不误触。第 N 帧 `onPostRender` 提交的统计在 N+1 显示。
- **30-ClearColorMRTApp**：`clear_color_mrt.rml` 与同名 RCSS；只在 PresentCamera 上绘制 Overlay。四个模式、轮换、暂停、隐藏和恢复与 `1`–`4`、`G`、`P`、`H` 一致，当帧状态在 UI 更新前或动作中提交。场景降级或无 HUD 时仍执行 ClearColor 自检。
- **21-RmlUiApp**：`main.rml` 的 `hud` 模型覆盖 `clicks`、`hp`、`score` 和 `items`。检查 `ping` 单次加一、血量从 86 每次减 10 至 0、得分从 120 每次加 25、`data-for` 增删、清空再添加，回归中文 IME、滚动、图片、裁剪和旋转。
- **时序与清理**：验证首次显示、缺文件后修复重试、RML 和 RCSS 各重载三次后状态保留且单击只触发一次、双相机阶段隔离、DPI 和尺寸变化后的触点对齐。检查每活动画布每帧一次正常更新；关闭、相机销毁、反复 Play / Stop、退出后无残留回调和过期句柄访问。`T3D_RMLUI_SMOKE` 退出烟测不能代替交互验收。

### 后端分阶段目标

每阶段以 `source/Samples/21-RmlUiApp/` 中一个可运行场景作为验收；「四后端」指 D3D11 / GL4 / Vulkan（Windows）+ GLES3（Android）。

**前置**：UI 接口文档中的 `UISystem` 接口与 Core 调用点落地，并用其中的 `DebugUISystem` 测试实现完成验证（UI 接口文档 §8）。这一步不依赖 RmlUi，可以先做。

### Phase 0：依赖编入

FreeType + RmlUi 源码编入；`FindFreetype.cmake` 改写；`T3DRmlUi` 最小模块：插件 `install` 注册 `RmlUiSystem`，`startup()` 执行 `Rml::Initialise()`，`shutdown()` 执行 `Rml::Shutdown()`，其余接口方法空实现。

**验收**：Windows 与 Android 全量构建通过；`21-RmlUiApp` 启动日志出现 RmlUi 版本号；退出时 `Rml::Shutdown()` 先于 RHI 销毁，无泄漏、无崩溃。

### Phase 1：最小渲染链路（风险最高）

必需的 9 个渲染接口；`RmlFileInterface`；`RmlSystemInterface` 的时间与日志；`RmlCanvas`（仅 `kOverlay`）；`RmlUiSystem` 的 `update / render`；GL scissor 修复；`ShaderBinder` 抽取；两个内置 shader。

**验收**：

- 加载一个含背景色块、图片、中英文混排文本、`overflow: scroll` 滚动区域的 RML 文档，四后端显示一致。
- 相机挂 Bloom 等后处理时，UI 不被后处理影响。
- 编辑器 GameView（Edit 模式静态预览）与独立运行一致；GL4 下滚动区域裁剪位置正确（验证 §3.4 修复）。
- 窗口 resize 后布局正确重排。

> 此阶段用一个静态文档检查预乘 alpha、FBO 翻转、shader 多后端；绘制时机与关闭顺序另按前置步骤验证。

### Phase 2：Transform 与 Clip Mask

`SetTransform`；stencil clip mask；`kBeforePostProcess` 渲染模式。

**验收**：`transform: rotate / scale` 的元素四后端显示一致（验证 §12 第 6 条）；`border-radius` + `overflow: hidden` 裁剪正确；旋转容器内的子元素被正确裁剪；无 stencil 的目标降级并输出 warning。

### Phase 3：输入、文本与 IME

`RmlInputBridge`（鼠标 / 滚轮 / 键盘 / 触控）；平台层文本输入 / 剪贴板 / 光标 API；`RmlTextInputHandler`；编辑器指针映射与门控；`isPointerOverUI / wantsKeyboard`。

**验收**：

- 按钮 hover / active 样式、点击回调正确；滚动区域可用鼠标滚轮与触控拖动，触控松手有惯性。
- `<input type="text">` 可输入英文、可用 Windows 微软拼音与 Android 输入法输入中文，候选框位置跟随光标；Ctrl+C / V 可用。
- Android 上点输入框弹出软键盘，失焦收起。
- 编辑器 Play 模式下 GameView 内点击位置准确（GameView 缩放、停靠位置变化均正确）；焦点不在 GameView 时 UI 不响应。
- 点击 UI 按钮时，游戏侧可通过 `isPointerOverUI()` 屏蔽穿透。

### Phase 4：数据绑定、工作流与性能

数据模型示例（HUD：血量、分数、列表）；`.rml / .rcss` 文件改动热重载（编辑器 Play 模式）；Debugger 开关（F8，非 Shipping）；dp-ratio 自动计算；`.ttexture` 纹理复用；Bundle 发布验证；性能测量。

**验收**：

- 业务调用 `UICanvas::setValue`，插件提交脏值，界面随布局刷新；`data-for` 列表增删正确。
- 编辑器 Play 中修改 `.rcss` 保存后，界面在 1 秒内刷新。
- 1280×720 与 Pixel 7 实机上，以 `dp` 编写的界面物理尺寸一致。
- Bundle 打包后 Android 实机加载正常（验证 §5.2 的路径链路）。
- 记录典型 HUD 与复杂菜单的 geometry 数、draw call 数、CPU 耗时（`Context::Update` / `Render` 分开计时），作为 §11 第 6 条的决策依据。

> **Phase 0–4 构成最小可用闭环** —— 到此可以做完整的游戏主菜单、HUD、设置界面。建议先交付到这里，用真实界面检验，再决定后续投入。

### Phase 5：高级渲染特性

Layer 栈（`PushLayer / PopLayer / CompositeLayers`，`RenderTexture` 池）；滤镜 `opacity / blur / drop-shadow / color-matrix / mask-image`；`CompileShader` 渐变（linear / radial / conic / repeating）；`box-shadow`。对照官方 GL3 / DX11 后端实现，新增对应 ShaderLab 内置 shader。

### Phase 6：扩展

世界空间 UI（canvas 渲染到 `RenderTexture`，由 3D 材质采样；输入需射线 → UV 映射）；系统字体回退；HarfBuzz；本地化（`TranslateString` 接入）。

### 脚本绑定线：Phase S1–S2

独立于 Phase 0–6 的一条并行线，**前置条件**：本文 Phase 4 完成（C++ 侧数据模型与事件已验证），V8 文档 M4.1（`ScriptEngine`）、M4.2（含手写绑定注册接口）、M4.4（`ScriptBehaviour`）完成。在此之前 UI 逻辑用 C++ 写，两条线互不阻塞。

**Phase S1：画布与动作**

评估脚本模块对 Core 画布、命名动作及订阅令牌的绑定；核对退出顺序与热重载约定（§13 第 14–17 项）。

**验收**：

- 纯 TS 实现主菜单：按钮动作切换页面、资源声明 hover 样式、关闭画布；类型声明支持补全与编译检查。
- 回调中关闭画布后，旧句柄失效，剩余动作不再派发。
- 编辑器 Play → Stop 循环 20 次、退出引擎，无 V8 句柄泄漏、无崩溃（验证 §12 第 12 项）。
- 修改监听器代码后热重载，点击按钮执行新代码。

**Phase S2：数据模型**

按 §9.4 编组标量和列表，通过 Core 提交模型与变更，响应命名动作。

**验收**：

- 用 TS 重写 Phase 4 的 HUD 示例（血量、分数、`data-for` 背包列表、`data-event-click` 购买），表现与 C++ 版一致。
- 热重载替换 `buy` 实现后，点击立即走新逻辑，数据不丢。
- 记录 1000 行列表整表提交与布局更新的耗时（§11 第 14 条）。

---

## 15. 选型决策汇总

| 决策 | 选择 | 关键理由 |
|------|------|----------|
| UI 内核 | RmlUi 6.3 | 文本 / 布局 / 控件 / IME / 数据绑定这些引擎为零的部分全部成熟；MIT；C++17；渲染接口是「三角形 + 纹理 + scissor」的薄接口，与已验证的 `ImGuiImplTiny3D` 同构 |
| 依赖获取 | 源码编入（RmlUi + FreeType） | Android 多 ABI 免维护预编译；FreeType 无强制依赖 |
| 与 Core 的接入 | 实现 Core 的 `UISystem` 接口，插件 `install` 时注册 | Core 可在启动、更新、绘制、关闭、卸载业务代码时直接调用 UI，而不依赖具体 UI 库；与渲染器插件同构；更换 UI 方案时引擎侧接入点不变（UI 接口文档） |
| 模块形态 | 按配置加载独立后端，业务只依赖 Core | 画布、状态与动作不暴露原生类型；部署插件不要求业务链接插件或第三方库 |
| UI 归属 | Core 提供 `UICanvas` 句柄；后端在相机节点上用 `RmlCanvas` 管理 `Rml::Context` | `RmlUiSystem` 统一驱动与绘制；场景编辑仅通过反射保存配置，不序列化运行时句柄或原生对象 |
| 绘制插入点 | 管线在效果链与 blit 之后调用 `UISystem::render(kOverlay)`，`onPostRender` 之后调用 `kBeforePostProcess` | 现有钩子都在后处理之前（§3.2）；Overlay 语义要求不受后处理影响 |
| 渲染队列 | 不走 `Renderable` / 队列 | RmlUi 立即提交，自己决定顺序与裁剪（§3.3）；旧方案的队列重构因此不再是前置 |
| Shader | ShaderLab 内置 shader + scc 多后端 | 内联字符串只有 HLSL / GLSL 330，无法上 GLES3 / Vulkan（§3.5） |
| 投影翻转 | 交给 `setViewProjectionTransform` | 各后端已有 FBO 翻转逻辑，UI 代码零平台分支；GL scissor 不一致在后端修复（§3.4） |
| 输入投递时机 | 事件入队，`UISystem::update` 在 `Scene::update` 之后投递并 `Context::Update()` | 回调晚于 `onStart`；本帧游戏逻辑与 UI 回调的改动一次性刷新到布局；渲染阶段不运行游戏代码（§4.3） |
| 文本输入 | 平台层补 SDL 文本输入 / 剪贴板 / 光标封装 + `TextInputHandler` | 平台层当前完全没有这些封装；6.3 SDL 后端有可对照的 IME 实现 |
| 关闭 | `~Agent` 开头直接调用 `UISystem::shutdown()` | 插件卸载晚于 RHI 销毁（§3.6）；有了接口，Core 直接调用即可，无需回调机制 |
| 脚本 | TypeScript + V8 自研绑定，关闭官方 Lua 插件 | 与引擎脚本路线统一；RmlUi 扩展点公开，Lua 插件可作实现参考（§9.1） |
| 脚本接入深度 | 后续沿用 Core 的画布、状态和动作 | 不向脚本暴露后端对象，脚本重载与文档重载分别管理订阅（§9.2、§9.5） |
