# Tiny3D 引擎能力全景与缺口分析报告

> **更新日期**：2026-10-29（运行时 UI 部分于 2026-12-24 补充）
> **任务类型**：全引擎现状分析与设计对照（基于 `source/*`、`CMakeLists.txt` 及 `doc/todo/*` 源码级核验）  
> **定位**：盘点 Tiny3D 当前已落地的核心能力、各图形后端/平台真实完成度、设计文档与代码实现的偏差，并按 P0 / P1 / P2 梳理后续演进路线图。

---

## 0. 总体结论

Tiny3D 目前已经完成了从「**跨平台基础设施 → 全自动 RTTR 反射闭环 → 场景与组件模型 → 前向渲染管线与现代化 RHI → 离线资产工具链 → 运行时 UI → 桌面编辑器与 C++ 热重载**」的完整架构闭环。

近期一系列关键特性已落地合入主干：
1. **CMake 原生反射管线**（`ReflectionPreprocessor` + `Tiny3DReflectHelpers.cmake`，淘汰旧 `cct`/`nmake` 链路）；
2. **RHI Compute / UAV / StructuredBuffer / Instanced & Indirect Draw / GPU Readback**（A/B/C/D 四期共 26 项全部合入，D3D11 与 GL4/GLES3 已通过 `20-ComputeApp` 验证）；
3. **相机后处理效果链**（`CameraBehaviour` + `CameraEffectBehaviour` + 临时 RT 池 Ping-Pong 翻转 + MSAA Resolve）；
4. **Core 运行时 UI 统一接口**（`UISystem`、`UICanvas`、状态与动作订阅；可选 RmlUi 6.3 后端支持后处理前和 Overlay 两个阶段及 Stencil 裁剪）；
5. **HLSLCross 自研跨编译器**（用 `DXC + SPIRV-Cross` 完全替换已归档的 `ShaderConductor`）；
6. **编辑器 Play 模式与业务 C++ 插件热重载**（`PlayModeController` + `CppBuildSystem` 后台构建 + 影子拷贝防文件锁死 + 帧末安全点销毁重建）。

**当前核心短板**集中在两方面：
- **Gameplay 关键支撑子系统空白**：物理引擎（Physics 3D/2D）、音频系统（Audio）、TypeScript/V8 脚本运行时（路线 B）、动画状态机（Animator/BlendTree）尚无实现代码；
- **渲染画质与编辑器交互深度不足**：材质仍为 Blinn-Phong（无 PBR/IBL）、Scene 视口缺 3D Gizmo 手柄与点击拾取、编辑器无 Undo/Redo 命令栈，且 Metal 后端与 Linux/iOS 平台层仍有阻塞级缺口。

---

## 1. 模块分层与成熟度总览

```mermaid
flowchart TB
    subgraph L7["L7 离线工具链 (Tools/)"]
        RPP["ReflectionPreprocessor (rpp)"]
        SCC["ShaderCrossCompiler (scc) + HLSLCross"]
        MCONV["MeshConverter / ImageConverter"]
        BGEN["BuiltinGenerator / BundleBuilder"]
    end

    subgraph L6["L6 桌面编辑器与宿主 (Editor/ & Player/)"]
        ED["TinyEditor (ImGui Docking + Inspector + PlayMode)"]
        LN["TinyLauncher"]
        PL["TinyPlayer"]
    end

    subgraph L4["L4 插件体系 (Plugins/)"]
        REND["Renderer: D3D11 / GL4 / GLES3 / VK / Metal / Null (+Console)"]
        ARCH["Archive: FileSystem / MetaFS / BundleFS / AndroidAsset"]
        IMG["ImageCodec: FreeImageCodec"]
        RML["可选 UI 后端: T3DRmlUi / T3DRmlUiEditor"]
    end

    subgraph L3["L3 引擎核心 (Core/Runtime & Core/Editor)"]
        KERN["Kernel: Agent / GameObject / Scene / Time"]
        UI["UI: UISystem / UICanvas / UIState / UIConnection"]
        COMP["Component: Transform3D / Camera / Light / Geometry / Skybox / Behaviour / Prefab"]
        PIPE["Render & Material: ForwardRenderPipeline / ShaderVariantSet / Pass"]
        RHI["RHI: RHIContext / RHICapabilities / RHIThread"]
        RES["Resource & Serializer: AssetManager / 11x ResourceManager / Json & Bin Archive / Meta"]
    end

    subgraph L0_L2["L0-L2 基础层 (Platform / Log / Utils / Reflect / System / Math / Framework)"]
        PLAT["T3DPlatform (SDL2 / IO / Thread / SharedLibrary / ZipAssetManager)"]
        SYS["T3DSystem (Object / SmartPtr / UUID / ObjectTracer) + T3DReflect (RTTR)"]
        MATH["T3DMath (模板数学库 / SSE & NEON) + T3DFramework (EventManager)"]
    end

    L6 --> L3
    L4 --> L3
    L7 --> L3
    L3 --> L0_L2
```

| 层级 | 目录 / 目标名 | 成熟度 | 核心职责 | 代表入口文件 |
|------|---------------|--------|----------|--------------|
| **L0 平台与工具** | `Platform/` (`T3DPlatform`)、`Log/` (`T3DLog`)、`Utils/` (`T3DUtils`) | 生产可用（Win/Android/macOS） | 跨平台窗口、文件系统监控、线程池、定时器、动态库加载、`ZipAssetManager`、分级日志 | `source/Platform/Include/T3DPlatform.h` |
| **L1 对象与反射** | `System/` (`T3DSystem`)、`Reflect/` (`T3DReflect`)、`Math/` (`T3DMath`) | 生产可用 | `Object` 基类、侵入式 `SmartPtr`、`UUID`、`ObjectTracer`、`TCLASS`/`TPROPERTY` 反射宏、模板数学库 | `source/System/Include/T3DObject.h` |
| **L2 事件框架** | `Framework/` (`T3DFramework`) | 生产可用 | 同步 `sendEvent` / 异步 `postEvent`、单播/多播/广播、双缓冲事件队列与调用栈保护 | `source/Framework/Include/T3DEventManager.h` |
| **L3 引擎核心** | `Core/Runtime` (`T3DCore`)、`Core/Editor` (`T3DCoreEditor`) | 核心完备，高阶特性待扩 | `Agent` 帧循环、`GameObject`-`Component`、`ForwardRenderPipeline`、`RHIContext`、`AssetManager`、`UISystem` 与 `UICanvas`、序列化与 `.meta` | `source/Core/Include/Kernel/T3DAgent.h` |
| **L4 插件生态** | `Plugins/Renderer`、`Archive`、`ImageCodec`、`RmlUi` | D3D11/GL4/GLES3/VK 可用 | 图形 API 后端、虚拟档案系统、FreeImage 纹理解码、RmlUi 6.3 运行时 UI | `source/Plugins/CMakeLists.txt` |
| **L5 运行时宿主** | `Player/` (`TinyPlayer`)、业务 `GamePlugin` | 基础可用 | 独立游戏运行器、业务 C++ 动态库插件模板 | `source/Player/PlayerApp.h` |
| **L6 桌面编辑器** | `Editor/TinyEditor`、`TinyLauncher`、`TinyImGui`、`ImGuiImpl` | 核心工作流打通 | 场景编辑、RTTR Inspector、C++ 异步编译与热重载、Play/Stop 闭环 | `source/Editor/TinyEditor/EditorApp.h` |
| **L7 离线工具链** | `Tools/*` (`rpp` / `scc` / `HLSLCross` / `mconv` / `imgconv` / `bgen` / `bundlebuilder`) | 生产可用 | AST 反射生成、DXC+SPIRV-Cross 跨编译、FBX 转换、纹理解码、内置资产与打包 | `source/Tools/CMakeLists.txt` |

---

## 2. 已具备能力详解（按六大技术域）

### 2.1 基础设施、反射与序列化（`Platform` / `System` / `Reflect` / `Serializer`）

- **全自动反射闭环**：
  - 构建期由 CMake（`source/CMake/Utils/Tiny3DReflectHelpers.cmake`）生成 `ReflectionSettings.json`，调用 `ReflectionPreprocessor (rpp)` 基于 Libclang 解析 AST，为 `T3DSystem`、`T3DMath`、`T3DCore`、`T3DCoreEditor`、`TinyEditor`、`TinyLauncher`、`T3DRmlUi` 自动生成 RTTR 注册代码。
  - **一处声明，三处复用**：基于 `RttrArchive`（`source/Core/Include/Serializer/T3DRttrArchive.h`）统一驱动 JSON（`JsonArchive`）/ 二进制（`BinArchive`）序列化、`Prefab` 属性覆盖对比以及编辑器 `UIInspectorWindow` 属性绘制。
- **内存与对象安全**：
  - 全继承自 `Object` 的侵入式引用计数（`SmartPtr<T>`），配合 `ObjectTracer` 追踪存活对象与内存泄漏。
  - 针对多线程 RHI 架构，`Agent::postFrameEndTask`（`source/Core/Include/Kernel/T3DAgent.h`）提供了帧末安全点任务队列，确保卸载场景、渲染目标或插件 DLL 时 RHI 线程已空闲且命令队列已排空（`drainRHICommands`）。
- **跨平台动态库与 APK 资产提取**：
  - `SharedLibrary` 统一封装 Windows `LoadLibrary` 与 POSIX `dlopen`（支持 `kSharedLibraryIsolated` 符号隔离与模块路径反查 `getModuleDir`）。
  - `ZipAssetManager` 解决 Android APK 内 `assets/plugins/` 下 `.so` 无法直接 `dlopen` 的问题，启动时自动提取至可写目录并加载。

### 2.2 场景、组件与 Gameplay 生命周期（`Core/Kernel` / `Component` / `Bound`）

- **GameObject-Component 体系（`source/Core/Include/Kernel/T3DGameObject.h`）**：
  - 支持按类型或类名增删查组件（`addComponent<T>` / `getComponent<T>` / `getComponents<T>`）、按 `Settings.updateOrders` 优先级分槽更新、整棵子树深拷贝 `clone()`。
  - 区分自身激活态 `isActive()`（对标 `activeSelf`）与层级激活态 `isActiveInHierarchy()`，换父或切换开关时自动同步子树 `Behaviour` 的 `onEnable` / `onDisable`。
- **完整 `Behaviour` 脚本生命周期（`source/Core/Include/Component/T3DBehaviour.h`）**：
  - 完整实现 `onAwake` → `onEnable` → `onStart`（延迟至首次 Update 前）→ `onFixedUpdate`（固定步长，单帧最多 8 步）→ `onUpdate` → `onLateUpdate` → `onDisable` → `onDestroy`（帧末延迟销毁）。
  - 支持 `executeInEditMode()`，允许特定组件（如 `RmlCanvas`）在编辑器非 Play 态下运行。
- **相机扩展钩子与后处理组件**：
  - `CameraBehaviour`（`onPreRender` / `onPostRender`）与 `CameraEffectBehaviour`（`onRenderImage(ctx, src, dst, depth)`，支持按 `EffectOrder` 稳定排序串联多个全屏后处理 Pass）。
- **Prefab 预制体与 Override 体系（`source/Core/Include/Component/T3DPrefabInstance.h`）**：
  - 支持预制体实例化、属性级修改记录（`PropertyModification`）、变体与 Unpack 操作，编辑器 Inspector 支持 Override 高亮与还原。
- **几何包围体与视锥剔除（`source/Core/Include/Bound/`）**：
  - 内置 `AabbBound`、`SphereBound`、`ObbBound`、`CapsuleBound`、`FrustumBound`，网格加载时可通过 `GameObject::seedBoundFromMesh` 自动播种剔除包围体，支持 `Camera::cullingMask` 与 `GameObject::cameraMask` 按位过滤。

### 2.3 渲染管线与材质着色器系统（`Core/Render` / `Material` / `Tools/HLSLCross`）

- **前向渲染管线（`source/Core/Source/Render/T3DForwardRenderPipeline.cpp`）**：
  - **阴影 Pass（`renderShadowMap`）**：提取场景首个方向光（`mImportantDirLight`），构建正交光空间矩阵并乘以后端 `getDepthRemapMatrix()`，绘制 `ShadowCaster` Pass 到 $2048 \times 2048$ `D24S8` 深度纹理，前向 Pass 中执行 $3 \times 3$ PCF 比较采样。
  - **前向 Pass（`renderForward`）**：按相机 → 渲染队列 → 材质分组绘制 `ForwardBase` Pass（单次支持 1 盏环境光、1 盏主阴影方向光、最多 4 盏点光源 `kMaxPointLights = 4` 与 4 盏聚光灯 `kMaxSpotLights = 4`），超出单 Pass 容量的额外方向光/点光源/聚光灯自动切分为 `LightBatch` 并通过 `ForwardAdd` Pass（`Blend One One`、`ZWrite Off`、`ZTest LEqual`）逐批叠加绘制；不透明队列（`queue < 3000`）按材质聚合绘制，透明队列（`queue >= 3000`）按相机距离平方从后往前（Back-to-Front）稳定排序并复用相邻同材质状态绘制。
  - **天空盒绘制（`renderSkybox`）**：在不透明队列之后、透明队列之前，利用全屏三角形与 `inverse(VP)` 反投影绘制 Cubemap 天空盒，利用已有深度剔除被遮挡像素。
  - **后处理与全屏绘制（`runCameraPostprocessing` / `drawFullscreen`）**：内置按 `(width, height, format)` 分桶复用的临时 RT 池（`mTempRTPool`），自动处理 MSAA 源的 Resolve，串联执行相机上的 `CameraEffectBehaviour` 后再 Blit 回目标窗口。
- **多层材质与三维着色器变体（`Core/Material/`）**：
  - 采用 `Shader` → `Technique` → `Pass` → `ShaderVariantSet` 结构，变体按 `(UUID) × (Keyword 组合) × (Language)` 三维索引，运行时仅编译当前活动 RHI 对应语言的变体；支持按 `Shader::setMaxLOD` 与全局 `RenderSettings::maxShaderLOD`（联动编辑器 `Graphics Tier 1/2/3`）自动筛选并切换匹配的 `TechniqueInstance`。
- **自研着色器跨编译链（`HLSLCross` + `scc`）**：
  - 基于 Flex/Bison 解析 `.shader` 文件，通过 `HLSLCross`（`DXC` 编译 HLSL 到 SPIR-V，再经 `SPIRV-Cross` 转译）一次性产出 `hlsl`、`glsl`、`essl`、`spirv`、`msl_macos`、`msl_ios` 变体，并结合 Console 渲染后端提取常量缓冲与采样器反射信息写入 `.tshader`。

### 2.4 RHI 抽象层与多图形后端（`Core/RHI` / `Plugins/Renderer`）

- **统一 RHI 契约（`source/Core/Include/RHI/T3DRHIContext.h`）**：
  - 包含 75+ 个纯虚接口，强制所有后端显式实现或通过 `T3D_RHI_UNSUPPORTED(capField)` 宏声明不支持（Debug 下自动断言 `getCapabilities().capField == false`，杜绝「假成功空壳」）。
  - **能力覆盖**：
    - 常规图形：RenderWindow / RenderTexture（含 Resize）、Blend / DepthStencil / Rasterizer / Sampler 状态、VB / IB / CB / PixelBuffer（1D/2D/3D/Cubemap）、6 个着色器阶段绑定、Blit / CopyBuffer / WriteBuffer；
    - 硬件实例化：`VertexAttribute::InputRate::kPerInstance` + `renderInstanced` / `renderIndexedInstanced`；
    - Compute 与 GPU-Driven：`StructuredBuffer`（`kStructured` / `kByteAddress` / `kTyped` + Counter/Append）、`set{VS,PS,CS}StructuredBuffers`、`setCSUnorderedAccessBuffers`、`dispatch` / `dispatchIndirect`、`uavBarrier`、`copyStructureCount`、`renderIndirect` / `renderIndexedIndirect`；
    - GPU 读回：`map`（`onRender` 内录制 Copy 到 Staging）+ `unmap`（`onPostRender` 内同步阻塞读回紧凑像素/缓冲数据）。

### 2.5 资源管理、动画与运行时 UI（`Core/Resource` / `Animation` / `Core/UI` / `Plugins/RmlUi`）

- **资源与档案体系**：
  - 11 类 `ResourceManager`（Mesh / SkinnedMesh / Skeleton / Animation / Material / Shader / Texture / Image / Prefab / Scene / Dylib）均支持 UUID 与文件名双索引缓存及 `unloadUnused` 引用计数回收。
  - `AssetManager`（`source/Core/Include/Resource/T3DAssetManager.h`）封装 `CompositeArchive` 搜索链，屏蔽底层是物理磁盘（`FileSystem`）、编辑器带 `.meta` 目录（`MetaFileSystem`）、打包产物（`BundleFileSystem`）还是 Android APK（`AndroidAsset`）。
- **骨骼动画**：
  - 支持 `Skeleton` 骨骼树、`AnimationClip` / `AnimationTrack` 关键帧插值，以及 `AnimationPlayer` 的 CPU 蒙皮（`CPUSkinning`）与 GPU 顶点着色器骨骼矩阵上传。
- **运行时 UI 契约（`source/Core/Include/UI/`）**：
  - 业务通过 `<Tiny3D.h>` 取得 `T3D_AGENT.getUISystem()`，为相机创建 `UICanvas`，用 `UIState` 和 `UIList` 提交数据，用 `onAction` 订阅命名动作并保留 `UIConnection`，最后请求加载文档。运行中用 `setValue` 更新，退出前断开订阅并关闭画布。详见 [UI 接口设计 §7](UI-System-Interface-Design-todo.md)。
  - `21-RmlUiApp`、`22-DynamicBatchApp`、`30-ClearColorMRTApp` 均走上述接口。关闭 `TINY3D_BUILD_RMLUI` 后不构建专用示例，后两个样例可无 HUD 运行，保留快捷键和原有自检。
- **可选 RmlUi 6.3 后端（`source/Plugins/RmlUi/`）**：
  - 插件负责 RML/RCSS、数据绑定、事件转换和热重载；通过 `RmlRenderInterface` 对接 `RHIContext`，支持 FreeType 文字排版、纹理、2D 变换、Scissor 与 Stencil 裁剪。
  - `RmlCanvas` 是后端组件，与相机同节点。Inspector 可通过反射配置场景文档列表、排序、DPI 和渲染阶段（`kBeforePostProcess` / `kOverlay`）。业务不直接创建或接管该组件。
  - **待修复**：TinyEditor 仍无条件请求 `T3DRmlUiEditor`。样例的开关验证不代表编辑器支持无后端启动，见 [后端部署 §10.4](RmlUi-Integration-Design-todo.md)。

### 2.6 桌面编辑器与验证示例集（`Editor/` / `Samples/`）

- **TinyEditor 桌面编辑器（`source/Editor/TinyEditor/`）**：
  - 具备 `UIHierarchyWindow`、`UISceneWindow`、`UIGameWindow`、`UIInspectorWindow`、`UIProjectWindow`、`UIPreferencesWindow` 及多语言支持；
  - `ImPropertyDrawer` 基于 RTTR 自动绘制基础类型、数学向量/颜色、枚举下拉框、数组容器与资产拖拽槽；
  - `PlayModeController` 实现完整的业务 C++ 插件后台编译、DLL 影子拷贝、热重载以及进入/退出 Play 模式的场景自动保存与还原。
- **18 个验证示例工程（`source/Samples/`）**：
  - 覆盖基础窗口（`01-HelloApp`）、数学与求交（`02-TransformationApp` / `03-IntersectionApp`）、相机（`04-CameraApp`）、几何体（`05-GeometryApp`）、纹理与读回（`06-TextureApp`）、场景（`07-SceneApp`）、四类光源与阴影（`08-DirectionalLightApp` / `09-PointLightApp` / `10-SpotLightApp` / `11-LightApp` / `12-ShadowApp`）、脚本组件（`15-BehaviourApp`）、相机后处理（`19-PostProcessingApp`）、输入（`18-InputApp`）、骨骼动画（`13-SkeletalAnimationApp`）、Bundle 资源加载（`14-ResourceApp`）、预制体（`17-PrefabApp`）、天空盒（`16-SkyboxApp`）、GPU 计算与间接绘制粒子（`20-ComputeApp`）以及运行时 UI（`21-RmlUiApp`）。

---

## 3. RHI 渲染后端与平台支持矩阵（代码实测口径）

### 3.1 渲染后端能力对照表

| RHI 能力项 | Direct3D 11 | OpenGL 4.3+ | OpenGL ES 3.1+ | Vulkan | Metal | Reference3D |
|------------|:-----------:|:-----------:|:--------------:|:------:|:-----:|:-----------:|
| **基础图形管线 (VB/IB/CB/State/Draw)** | ✅ 完整 | ✅ 完整 | ✅ 完整 | ✅ 完整 | ⚡ 骨架有 P0 冲突 | ❌ 旧架构无法编译 |
| **离屏 RT / MSAA Resolve / Blit** | ✅ 完整 | ✅ 完整 | ✅ 完整 | ✅ 完整 | ⚠️ 缺格式转换 Blit | ❌ 未实现 |
| **MRT 多渲染目标** | ✅ 最多 8 个 | ✅ 最多 8 个 | ✅ 最多 4/8 个 | ⚠️ 未完整接线 | ⚠️ 基础 MRT 已接入（待修 PSO/验收） | ❌ 未实现 |
| **Shader 运行时反射** | ✅ `D3DReflect` | ✅ `glslang` | ✅ `glslang`/离线 | ✅ `SPIRV-Reflect` | ❌ 空桩返回 OK | ❌ 未实现 |
| **硬件实例化 (`renderInstanced`)** | ✅ 含 BaseInst | ✅ 4.2+ BaseInst | ✅ `startInst=0` | ✅ 完整 | ✅ 已实现 | ❌ 未实现 |
| **结构化缓冲 (`StructuredBuffer`)** | ✅ 3 种形态齐全 | ✅ SSBO | ✅ SSBO (VS 按设备) | 🔇 Stub (待 E1) | 🔇 Stub (待 E3) | ❌ 未实现 |
| **Compute Dispatch + Buffer UAV** | ✅ CS 5.0 全量 | ✅ GL 4.3+ | ✅ ES 3.1+ | 🔇 Stub (待 E1) | 🔇 Stub (待 E3) | ❌ 未实现 |
| **纹理 UAV (`RWTexture2D`)** | ✅ 支持 (Mip 0) | ✅ 支持 (Mip 0) | ✅ 支持 (Mip 0) | 🔇 Stub | 🔇 Stub | ❌ 未实现 |
| **Indirect Draw + `copyStructureCount`** | ✅ 完整 | ✅ 完整 | ✅ 完整 | 🔇 Stub (待 E1) | 🔇 Stub (待 E3) | ❌ 未实现 |
| **GPU → CPU 读回 (`map` / `unmap`)** | ✅ 缓冲+全纹理 | ✅ 缓冲+纹理 | ✅ 缓冲+2D 彩色 | ✅ 缓冲+纹理 | ❌ 未实现 | ❌ 未实现 |
| **Console 无头反射后端 (供 `scc` 用)** | ✅ `D3D11Console` | ✅ `GL4Console` | ✅ 共用 `GL4Console` | ✅ `VKConsole` | ❌ 缺失 | ❌ 缺失 |

### 3.2 目标操作系统支持对照表

| 操作系统 | 平台抽象 (`T3DPlatform`) | 主力渲染后端 | 工具链 (`Tools/`) | 编辑器 (`TinyEditor`) | 当前主要阻塞点 |
|----------|--------------------------|--------------|-------------------|-----------------------|----------------|
| **Windows (x64)** | ✅ 完整（14+ Adapter） | D3D11 / GL4 / Vulkan | ✅ 全套可用 | ✅ 完整可用 | 无（主力开发与回归平台） |
| **Android (arm64)** | ✅ 完整（JNI + `ZipAssetManager`） | GLES3 / Vulkan | —（仅主机运行） | —（仅桌面） | 部分低端设备 GLES 3.1 不支持 VS 侧 SSBO（`20-ComputeApp` 已加 CPU 降级） |
| **macOS** | ✅ 完整（Cocoa + `UnixSharedLibrary` + `OSXDebugMemManager`；详见 `doc/todo/osx/Platform-OSX-Completion-And-Fixes-todo.md`） | Metal（待修）/ GL4 | ✅ Universal（`x86_64;arm64`） | ⚠️ 受限于渲染后端 | 1) `x86_64` / `arm64` / Universal 构建已收口（见 `doc/todo/osx/Apple-Universal-Support-Plan-todo.md`）；<br/>2) Metal 后端存在 P0 阻塞缺陷（含 ARC 必崩 Bug）及大量现代能力缺口，详见 `doc/todo/Metal/Metal-Renderer-Backend-todo.md` |
| **iOS** | ⚠️ 缺 `ZipAssetManager` / Thread 等 | Metal（CMake 已注释） | — | — | 缺 SDL2 iOS 预编译库、缺 `MetalWindow` UIKit 分支、缺 `assets/config/iOS` |
| **Linux (x64/arm64)** | ❌ 无法编译 | GL4 / Vulkan（CMake 已注释） | ⚠️ 仅 `HLSLCross` 就绪 | ❌ 未打通 | `LinuxFactory` 缺 `createPlatform` / `Thread` / `SyncObject` / `Process` / `Locale` 等十余个纯虚实现 |

---

## 4. 已有文档与代码实现的偏差核对（设计对照）

根据源码核验，仓库中部分早期文档与当前真实代码已产生明显偏差，后续维护以本表为准：

| 文档 / 历史记录声称 | 代码实际现状 | 结论 |
|---------------------|--------------|------|
| `doc/Tiny3D-Architecture.md` 声称支持 Direct3D 9、OpenGL 3、OpenGL ES 2、Reference3D | `D3D9`、`Reference3D` 仍停留在已删除的旧 `HardwareBufferManager` 体系，CMake 默认关闭且无法编译；`OpenGLES2` 仅 5 个空壳文件；OpenGL 已升级为 `OpenGL4` | **架构文档过时** |
| `doc/Tiny3D-Architecture.md` 未提及 `AssetManager`、`RmlUi`、`HLSLCross`、Compute RHI | 上述模块均已在 `Core/Resource`、`Plugins/RmlUi`、`Tools/HLSLCross`、`Core/RHI` 中完整落地 | **架构文档滞后于代码** |
| `doc/todo/Inspector-Panel-Implementation-todo.md` 及旧盘点将 Inspector 视为空壳 | `UIInspectorWindow.cpp` + `ImPropertyDrawer.cpp` 已超 1600 行，完整支持反射属性编辑、组件增删重置、Prefab Override | **已完整落地** |
| 旧版差距分析认为「无 GPU Instancing、无 Indirect Draw、无 Compute Dispatch、无后处理、无运行时 UI、无 Play 模式 DLL 加载」 | 这 6 项在近期迭代中**均已落地**（见 `T3DRHIContext.h`、`T3DForwardRenderPipeline.cpp`、`Plugins/RmlUi`、`PlayModeController.cpp`） | **已完整落地** |

---

## 5. 引擎目前还缺什么能力？（按优先级分类）

### 5.1 P0 级：决定「能否开发完整游戏」的核心空白与阻塞项

| 编号 | 缺失领域 | 具体缺口说明 | 关联路径 / 现有基础 |
|------|----------|--------------|---------------------|
| **GAP-01** | **物理引擎（Physics 3D / 2D）** | **全仓空白**。目前仅有 `Math` 与 `Bound` 的几何求交（Ray/AABB/Sphere/OBB），没有任何刚体动力学（`RigidBody`）、碰撞体组件（`BoxCollider`/`SphereCollider`/`MeshCollider`）、触发器/碰撞事件回调（`onCollisionEnter`/`onTriggerEnter`）、角色控制器、关节约束或物理宽相加速。需引入 Jolt Physics / PhysX / Bullet 并接入 `Scene::fixedUpdate`。 | `source/Core/Include/Bound/T3DBound.h` |
| **GAP-02** | **音频系统（Audio System）** | **全仓空白**。无 `AudioClip` 资源管理、无 `AudioSource` / `AudioListener` 组件、无 2D/3D 空间音效衰减与混音器后端（如 miniaudio / OpenAL / FMOD）。 | `source/Core/Include/Kernel/T3DAgent.h` |
| **GAP-03** | **动态脚本运行时（TypeScript / V8 路线 B）** | C++ `Behaviour`（路线 A）虽已跑通，但改一行逻辑需重跑 CMake/MSVC 编译。`doc/todo/引擎接入TypeScript和V8.md` 规划的 V8 Isolate 生命周期、RTTR→V8 自动绑定、`.d.ts` 声明导出、`ScriptBehaviour` 组件与脚本秒级热重载（M4.1–M4.7）**尚无任何代码落地**。 | `doc/todo/引擎接入TypeScript和V8.md` |
| **GAP-04** | **Metal 渲染后端修复与 iOS 打通** | `Plugins/Renderer/Metal` 虽有代码骨架（约 30%～35% 完成度），但距离对齐 D3D11 存在 **P0 阻塞缺陷与大量现代能力缺口**：<br/>1) `createMTLBuffer` / `compileMSLFunction` 在 ARC 下跨函数返回 `(__bridge void *)` 导致 Use-After-Free 必崩；<br/>2) 顶点缓冲与 cbuffer 在 `buffer(0)` 槽位直接冲突，且缺少 Pending 资源绑定表；<br/>3) `bindCurrentPipeline` 禁止 `ps == nil`、缺 `rasterSampleCount`、裸指针异或 key，深度附件硬编码 `DontCare` 导致阴影丢失；<br/>4) `reflectShaderAllBindings` 为空桩（且 HLSLCross 会重排 MSL 纹理/采样器绑定号）；<br/>5) `blit` 仅支持同格式直拷、`writeBuffer` 无多帧同步，且 Compute/UAV/Readback/Query/RHIThread 均未接入。 | `doc/todo/Metal/Metal-Renderer-Backend-todo.md` |

### 5.2 P1 级：决定「画面竞争力、动画表现力与编辑器效率」的重要缺口

| 编号 | 缺失领域 | 具体缺口说明 | 关联路径 / 现有基础 |
|------|----------|--------------|---------------------|
| **GAP-05** | **现代 PBR 材质、IBL 与高阶光影** | 1) **无 PBR 与 IBL**：内置 `Tiny3DStandard.shader` 仍为 Blinn-Phong，`IndirectLight` 为空类，缺金属度-粗糙度 PBR 工作流、辐照度漫反射/预滤波高光 Cubemap + BRDF LUT（IBL）与反射探针；<br/>2) **阴影单一**：仅首个方向光投射单张固定范围（`kShadowDistance = 15`）阴影，缺级联阴影（CSM）及点光/聚光阴影；<br/>3) **缺内置后处理效果库**：虽有 `CameraEffectBehaviour` 机制，但引擎未内置 Bloom、ToneMapping（ACES）、FXAA/TAA、SSAO 等标准效果；<br/>4) **透明排序与动态合批**：~~透明队列缺 back-to-front 深度排序~~（**T1-1 已完成**）；~~`ForwardRenderPipeline::setupBatch()` 仅有声明无实现~~（**T1-4 已完成**）。 | `source/Core/Include/Render/T3DForwardRenderPipeline.h` |
| **GAP-06** | **RHI 跨后端 Compute/UAV 收尾与材质层集成** | 1) **五期后端对齐未完**：`VKContext` 的 Compute / UAV / Indirect 仍为 `T3D_RHI_UNSUPPORTED` 桩（E1）；~~`GL4Context` / `GLES3Context` 缺 `RWTexture2D`（`glBindImageTexture`）支持，绑定纹理 UAV 会静默失效（E2/E4）~~（**T3-1 已完成**）；<br/>2) ~~**SRV 输入类型不对称**~~（**T0-1 已完成**：已放宽为 `ShaderResourceBuffers = TArray<RenderBufferPtr>`，支持 `VertexBuffer` / `IndexBuffer` 作为 `ByteAddressBuffer` 绑定给 VS/PS/CS 读取，并通过 `20-ComputeApp` K9 验证）；<br/>3) **材质层未接通 Compute**：`Pass::addShaderVariant` 对 `kCompute` 返回 `T3D_ERR_NOT_IMPLEMENT`，缺少独立的 `ComputeShader` 资源类。 | `doc/todo/RHI-Compute-UAV-Indirect-Draw-Design-todo.md` |
| **GAP-07** | **动画状态机（Animator）与通用粒子系统** | 1) **动画高阶能力待扩**：~~`AnimationPlayer` 仅支持单 Clip 播放，`pausePlayback` / `resumePlayback` 及双 Clip 混合重载均为空实现/返回无效值~~（**T0-4 / T1-2 已完成**：`AnimationPlayer` 已支持单/双/多 Clip 播放、暂停/恢复、CrossFade 平滑过渡及 `SkeletonPose` 整姿求值管线）；仍缺 `Animator` 状态机、混合树节点图（BlendTree）、IK、根运动（Root Motion）与顶点变形（BlendShape / Morph Target）；<br/>2) **缺引擎级粒子组件**：粒子目前仅在 `Samples/20-ComputeApp/ParticleSystem.*` 中作为 Sample 演示代码存在，Core 层无通用的 `ParticleSystem` 组件、发射器模块与粒子专用材质管线。 | `source/Core/Include/Animation/T3DAnimationPlayer.h` |
| **GAP-08** | **TinyEditor 编辑器交互闭环补齐** | 1) **Scene 视口缺 Gizmo 与拾取**：`UISceneWindow::onGUI()` 仅绘制着色模式下拉框与 `ImGui::Image`，无 3D 变换手柄（Translate/Rotate/Scale Gizmo）、无视口相机漫游控制、无鼠标射线点击选中物体（Picking）；<br/>2) **无 Undo / Redo 命令栈**：所有属性编辑、组件增删、节点拖拽均不可撤销，菜单项常驻禁用；<br/>3) **Console 面板为空**：`UIConsoleWindow::onGUI()` 为空函数，未对接 `T3DLog` 实时显示日志与堆栈；<br/>4) **缺多选与子编辑器**：Inspector 仅支持单选（`mSelectedGameObject`），缺动画时间轴/曲线编辑器、材质预览球与内嵌 Profiler 面板。 | `source/Editor/TinyEditor/UISceneWindow.cpp` |

### 5.3 P2 级：跨平台工程尾项、资产扩展与大规模场景能力

| 编号 | 缺失领域 | 具体缺口说明 | 关联路径 / 现有基础 |
|------|----------|--------------|---------------------|
| **GAP-09** | **Linux 平台补齐、macOS 彻底原生 arm64 与软渲染重写** | 1) **Linux 编译阻塞**：需在 `T3DPlatform` 补齐 `LinuxPlatform`（转调 `UnixSharedLibrary::queryModulePath`）及 `LinuxFactory` 的 `PosixThread` / `PosixSyncObject` / `PosixProcess` / `PosixLocale` 创建（见 `Platform-SharedLibrary-Abstraction-todo.md` §8 P1b）；<br/>2) **macOS Apple Silicon (arm64) 第三方库与工具链解锁（见 T2）**：`SPIRV-Cross` 源码化与 `rpp` 优先链本机 Xcode `libclang` 已就绪，但 `dependencies/freeimage`、`dependencies/fbxsdk`、`dependencies/dxc`（`libdxcompiler.dylib`）、`dependencies/sdl2` 仍仅含 `x86_64` 切片，`FindGlslang.cmake` 写死 `.lib` 扩展名，且 `scc` / `bgen` 离线工具在 macOS 下仍耦合 Windows 专属的 `D3D11RendererConsole` / `scc.exe`，导致 `source/CMakeLists.txt:16-20` 与 `generate-xcode-osx.sh:19` 仍强制锁定 `x86_64`；<br/>3) **Reference3D 软渲染重写**：按 `Reference3D-Software-Renderer-Design-todo.md` 基于 `RHIContext` + SPIR-V 4-lane SIMD 虚拟机重写全平台软件渲染后端。 | `doc/todo/ShaderConductor-Replacement-todo.md`<br/>`doc/todo/Reference3D-Software-Renderer-Design-todo.md` |
| **GAP-10** | **大场景加速、异步流式资源与单元测试 CI** | 1) **空间加速结构**：`GameObject::frustumCulling` 目前为场景树全量 DFS 遍历，缺 Octree / BVH 空间划分与遮挡剔除（Occlusion Culling）；<br/>2) **异步加载与现代资产格式**：`Resource` 虽有 `kLoading` 枚举但无 `loadAsync` 后台流式加载实现；~~`AssetManager` 尚未覆盖 `Skeleton` / `SkeletalAnimation`~~（**T0-2 已完成**）；模型导入仅支持 FBX/Ogre（缺 glTF 2.0）；移动端缺 ASTC / ETC2 / KTX2 硬件压缩纹理导入管线；<br/>3) **大世界与 AI 组件**：缺多场景叠加（Additive Scene）、高度图地形（Terrain）、贴花（Decal）与导航网格寻路（NavMesh）；<br/>4) **自动化测试与跨平台 CI**：无 C++ 单元测试套件（如 GoogleTest / Catch2），CI 仅覆盖 Windows 手动触发构建。 | `source/Core/Include/Resource/T3DResource.h` |

---

## 6. 存量「半成品」模块收口优先级（先引擎内核与后端，后编辑器，最后新建子系统）

> **排序原则**：
> 1. **先引擎本体（Runtime / RHI / 渲染管线 / 动画 / 跨平台工具链与后端），后编辑器（`TinyEditor`）**；
> 2. 完全不引入新的第三方重型子系统（物理、音频、V8 脚本全部后置）；
> 3. 只针对仓库内「接口/头文件/数据结构/UI 控件已经写好，但函数体为空、`return T3D_OK`、写死取首个元素、受限于旧 `x86_64` 预编译库或为 `T3D_RHI_UNSUPPORTED` 桩」的存量半成品，按 **T0 → T5** 六个批次推进。

### 6.1 总览：六个收口批次

```mermaid
flowchart LR
    T0["T0 核心层小切口收尾<br/>(0.5~1.5 天/项，零风险)"] --> T1["T1 动画与渲染管线半成品<br/>(补齐 Core 已声明空函数)"]
    T1 --> T2["T2 macOS ARM64 工具链与依赖库<br/>(Apple Silicon 原生构建解锁)"]
    T2 --> T3["T3 RHI 多后端与材质 Compute<br/>(消灭 T3D_RHI_UNSUPPORTED 桩)"]
    T3 --> T4["T4 跨平台尾项与重型后端<br/>(Linux / Metal / Reference3D)"]
    T4 --> T5["T5 编辑器 TinyEditor 断点接线<br/>(引擎完备后再接活 UI)"]
```

---

### 6.2 T0 批次：引擎核心层「临门一脚」的小切口（0.5～1.5 天即可清零）

这批任务都在 `T3DCore` / `RHI`，**底层逻辑其实已经写好 90% 以上**，只是差一个签名放宽、一次 map 查找或几个转调函数，性价比最高：

| 优先级 | 模块 | 现状（半成品位置） | 要补齐的内容 | 实现计划文档 | 预估 |
|:------:|------|-------------------|--------------|--------------|:----:|
| **T0-1** | **RHI SRV 输入类型放宽** | ✅ **已完成**（`T3DTypedef.h`、`T3DRHIContext.h` 及全后端签名已切换为 `ShaderResourceBuffers`，GL4/GLES3 已改调 `getGLBufferHandle`，`20-ComputeApp` K9 验证通过） | 将参数放宽为 `ShaderResourceBuffers`（`TArray<RenderBufferPtr>`），修改 GL4 侧按 `getResourceType()` 分发，打通 Compute Shader 直接读网格 VertexBuffer | `doc/todo/RHI-Compute-UAV-Indirect-Draw-Design-todo.md` (§12.8.5) | **已完成** |
| **T0-2** | **AssetManager 门面补全** | ✅ **已完成**（`T3DMeshManager` 补齐 `loadSkinnedMesh`，`T3DAssetManager` 补齐 `loadSkinnedMesh` / `loadSkeleton` / `loadAnimation` / `loadDylib` 双重载，`14-ResourceApp` 验证通过） | 在 `AssetManager` 补齐 `loadSkinnedMesh` / `loadSkeleton` / `loadAnimation` / `loadDylib`（按文件名与 UUID 双重载） | `doc/todo/AssetManager 资源加载门面设计.md` (§十一) | **已完成** |
| **T0-3** | **Agent 窗口查找与渲染队列移除** | ✅ **已完成**（`T3DAgent` 补齐 `addRenderWindow` 空指针校验、`getRenderWindow(name)` 从 `mRenderWindows` 查找及 `processEvents` 默认窗口判空；`T3DForwardRenderPipeline::removeRenderable` 实现三级遍历移除并清理空分组，`T3DCore` 与 `T3DCoreEditor` 编译通过） | 1) 恢复 `mRenderWindows.find(name)`；<br/>2) 实现 `removeRenderable` 从 `mRenderQueue` 中移除指定对象 | `doc/todo/T0-3-Agent-Window-And-Pipeline-RemoveRenderable-Plan-todo.md` | **已完成** |
| **T0-4** | **AnimationPlayer 单 Clip 播放闭环** | ✅ **已完成**（`T3DAnimationPlayer` 支持按 `clipName` 查找 `AnimationClip` 并返回递增 `PlaybackID`，通过 `mElapsedMS` / `mIsPaused` 实现 `pausePlayback` / `resumePlayback` / `stopPlayback` 闭环，`T3DSkinnedGeometry` 同步补齐 `pause` / `resume` 门面，`13-SkeletalAnimationApp` 验证通过） | 1) 保存 `mCurrentClipName` 并在 `clips.find(mCurrentClipName)` 查找，调用 `generateID()` 返回真实播放 ID；<br/>2) 增加 `mIsPaused` 与 `mElapsedMS` 时间累加，补齐 `pausePlayback` / `resumePlayback` | `doc/todo/T0-4-AnimationPlayer-Clip-And-Pause-Plan-todo.md` | **已完成** |

---

### 6.3 T1 批次：引擎运行时动画混合与渲染管线「已声明未实现」功能（各 1.5～3 天）

这批功能的**头文件接口、枚举或配置项已经在 `T3DCore` 中定义好**，把空壳填成真实逻辑即可让引擎核心渲染与动画能力闭环：

| 优先级 | 模块 | 现状（半成品位置） | 要补齐的内容 | 实现计划文档 | 预估 |
|:------:|------|-------------------|--------------|--------------|:----:|
| **T1-1** | **透明物体从后往前排序（Back-to-Front）** | ✅ **已完成**（`T3DForwardRenderPipeline` 对 `queue >= kBuiltinQueueTransparent` 的透明队列复用 `mTransparentItems` 连续缓冲，基于 `Bound` 世界中心或 `Transform3D` 平移计算相机距离平方，通过 `std::sort` 从远到近排序并以入队流水号 `order` 保序，相邻同材质物体复用渲染状态与着色器，`16-SkyboxApp` 验证通过） | 对 `queue >= kBuiltinQueueTransparent` 的队列，不再按材质合并，改为收集 `(distanceSqToCamera, Renderable*)` 按距离降序排列后逐个绘制 | `doc/todo/T1-1-Transparent-Queue-Sorting-Plan-todo.md` | **已完成** |
| **T1-2** | **AnimationPlayer 双/多片段混合过渡（CrossFade）** | ✅ **已完成**（`T3DAnimationPlayer` 引入 `BonePose` / `SkeletonPose` 整姿缓冲与 `ClipState` 轨道状态，实现 `sampleClipPose`、`blendPoses` / `blendPosesWeighted` / `blendPosesLayered` 无状态混合算子及 `applySkeletonPose` 三步求值管线，补齐单片段 `isBlending` CrossFade、双片段 `playClip(from, to, startMS)` 与多片段 `playClips` 叠加播放，`13-SkeletalAnimationApp` 验证通过） | 在 `updateBones()` 中同时对 `fromClip` 与 `toClip` 求值，按过渡时间权值 $\alpha \in [0,1]$ 对骨骼局部 `translation` / `scaling` 做 `lerp`、对 `orientation` 做 `slerp` | `doc/todo/T1-2-AnimationPlayer-CrossFade-Blending-Plan-todo.md` | **已完成** |
| **T1-3** | **Technique LOD 与 ForwardAdd 多光源 Pass** | ✅ **已完成**（`RenderSettings::maxShaderLOD` 与 `Shader::setMaxLOD` 支持按有效上限自动筛选 `Material` 的 `TechniqueInstance` 并联动编辑器 `Graphics Tier 1/2/3`；`ForwardRenderPipeline` 引入 `LightBatch` 混合分批模式与 `ForwardAdd` 叠加 Pass 突破 4 点光/4 聚光/单方向光上限，内置 `Tiny3DStandard` 补齐 `FORWARD_ADD` Pass，`11-LightApp` 6 点光与 LOD 实时切换验证通过） | 1) 支持按全局/Shader 最大 LOD 等级筛选 Technique；<br/>2) 补齐 `ForwardAdd` 叠加 Pass 以突破 4 点光/4 聚光上限 | `doc/todo/T1-3-Technique-LOD-And-ForwardAdd-Plan-todo.md` | **已完成** |
| **T1-4** | **动态合批 `ForwardRenderPipeline::setupBatch()`** | ✅ **已完成**（`RenderSettings::enableDynamicBatch` 与 `RenderPipeline::enableDynamicBatch` 打通，`Geometry` 维护 `getSharedMaterial()` 支持同材质分组；`ForwardRenderPipeline` 实现 `canDynamicBatch`、`setupBatch` 与 `submitRenderGroup`，将满足条件的小网格在 CPU 侧变换至世界空间写入复用池动态 VB/IB 单次提交，新建独立样例 `22-DynamicBatchApp` 验证通过） | 对共享同一 Material、顶点数低于阈值（如 $\le 300$ 顶点）的小网格，在 CPU 侧变换至世界空间合并进共享动态 VB/IB 单次提交 | `doc/todo/T1-4-ForwardPipeline-Dynamic-Batching-Plan-todo.md` | **已完成** |

---

### 6.4 T2 批次：macOS ARM64（Apple Silicon）工具链与第三方依赖库原生适配（各 0.5～2.5 天）

> **进展更新（2026-12-22）**：`FreeImage`、`FBX SDK`、`DXC`、`LLVM`、`SDL2` 五项 macOS 预编译库已全部更新为 `x86_64 + arm64` Universal，且主工程 CMake、Xcode 生成脚本、`rpp`、`T3DMath` SIMD 与 `Tiny3DSDK` 的 Universal 改造（T1-1～T1-8）已全部落地验收，详见 `doc/todo/osx/Apple-Universal-Support-Plan-todo.md`；`T3DPlatform` OSX 侧缺陷与语义对齐清单见 `doc/todo/osx/Platform-OSX-Completion-And-Fixes-todo.md`。以下保留历史依赖清单供 `glslang` / `scc` / `bgen` 后续尾项参考：

#### 6.4.1 第三方源码仓库、对应分支与目标产物总表

| 依赖项 | 维护仓库 (`answerear/*`) | 当前引擎版本 | 推荐分支 / Tag | 主要生成的依赖文件（按平台落盘路径） | 依赖该产物的引擎模块 | 依赖该库的具体引擎功能 |
|--------|:------------------------:|:------------:|:--------------:|--------------------------------------|----------------------|------------------------|
| **DXC** | [DirectXShaderCompiler](https://github.com/answerear/DirectXShaderCompiler) | `1.9.2607` | 分支 `release-1.9.2607`<br/>(Tag `v1.9.2607`) | • **macOS (`dependencies/dxc/prebuilt/OSX/`)**：`libdxcompiler.dylib` (Universal `arm64+x86_64`)<br/>• **Windows (`dependencies/dxc/prebuilt/Windows/x64/`)**：`dxcompiler.dll`<br/>• **Linux (`dependencies/dxc/prebuilt/Linux/{x64,arm64}/`)**：`libdxcompiler.so` | `HLSLCross`、`ShaderCrossCompiler (scc)`、`BuiltinGenerator (bgen)`（运行期 `LoadLibrary`/`dlopen` 动态加载） | 1) **HLSL → SPIR-V 编译前端**：将 `.shader` 中的 Vertex / Fragment / Compute HLSL 源码按宏变体编译为 SPIR-V 字节码；<br/>2) **跨平台多语言着色器转译**：作为 `SPIRV-Cross` 的前置输入，支撑 `scc` 一次性生成 `hlsl` / `glsl` / `essl` / `spirv` / `msl_macos` / `msl_ios` 六种后端代码并打包 `.tshader`；<br/>3) **内置着色器离线烘焙**：支撑 `bgen` 生成 `Tiny3DStandard`、`Skybox-Cubemap`、`RmlUI-*` 等内置 `.tshader` 资产 |
| **FreeImage** | [FreeImage](https://github.com/answerear/FreeImage) | `3.18.0` | 分支 `main`<br/>(Tag `v3.18.0`) | • **macOS (`dependencies/freeimage/prebuilt/OSX/`)**：`libfreeimage.a`、`libfreeimage-3.18.0.dylib` (Universal)<br/>• **Windows (`dependencies/freeimage/prebuilt/win32/{x64,x86}/`)**：`FreeImage.dll`、`FreeImage.lib`<br/>• **Android (`dependencies/freeimage/prebuilt/Android/<ABI>/`)**：`libFreeImage.a`、`libFreeImageShared.so`<br/>• **Linux (`dependencies/freeimage/prebuilt/Linux/`)**：`libfreeimage.a`、`libfreeimage-3.18.0.so`<br/>• **iOS (`dependencies/freeimage/prebuilt/iOS/`)**：`libfreeimage-arm64.a`、`libfreeimage-x86_64.a` | `FreeImageCodec`、`FreeImageCodecEditor`、`ImageConverter (imgconv)`、`MeshConverter (mconv)`、`BuiltinGenerator (bgen)` | 1) **运行时与编辑器图像编解码**：支撑 `Image::load` / `save` 对 PNG、JPG、TGA、BMP、DDS、HDR 等格式解码、像素格式转换、翻转与编码落盘；<br/>2) **纹理与 UI/天空盒贴图加载**：支撑 `TextureManager` 加载 2D 贴图、`Skybox` Cubemap 六面体贴图、`RmlUi` 界面纹理及编辑器图标/资产缩略图；<br/>3) **离线贴图转换与 GPU 读回截图**：支撑 `imgconv` 纹理转换、`mconv` 材质贴图导入、`bgen` 内置纹理烘焙及渲染帧截图保存 |
| **SDL2** | [SDL](https://github.com/answerear/SDL) | `2.32.11` | 分支 `release-2.32.x`<br/>(或 `SDL2`) | • **macOS (`dependencies/sdl2/prebuilt/osx/`)**：`libSDL2-2.0.0.dylib`、`libSDL2-2.0.dylib` (Universal)<br/>• **Windows (`dependencies/sdl2/prebuilt/windows/{x64,x86}/`)**：`bin/SDL2.dll`、`lib/SDL2.lib`、`lib/SDL2main.lib`、`lib/SDL2-static.lib`<br/>• **Android (`dependencies/sdl2/prebuilt/android/<ABI>/`)**：`bin/libSDL2.so`、`lib/libSDL2.a`、`lib/libSDL2main.a`<br/>• **iOS (`dependencies/sdl2/prebuilt/ios/`)**：`libSDL2.a` | `T3DPlatform` 及所有运行时宿主（`TinyPlayer`、`Samples`）、编辑器（`TinyEditor`、`TinyLauncher`）、各渲染后端窗口、离线工具 | 1) **跨平台窗口与原生图形句柄桥接**：创建管理宿主窗口，并通过 `SDL_GetWindowWMInfo` 提取 `HWND` / `NSWindow` / `CAMetalLayer` / `ANativeWindow` 供 D3D11 / GL4 / GLES3 / Vulkan / Metal 创建 Swapchain；<br/>2) **系统消息泵与多端输入采集**：驱动 `Agent::processEvents` 轮询窗口事件、键鼠/滚轮/触屏输入，支撑游戏输入系统、`TinyImGui` 与 `RmlUi` 交互事件注入及剪贴板操作；<br/>3) **平台基础服务**：显示器分辨率/DPI 查询、系统路径与高精度计时辅助 |
| **glslang** | [glslang](https://github.com/answerear/glslang) | `16.2.0` | Tag `16.2.0`<br/>(或分支 `vulkan-sdk-1.4.341`) | • **macOS (`dependencies/glslang/prebuilt/OSX/{Debug,Release}/`)** 与 **Linux (`prebuilt/Linux/x64/`)**：<br/>  `libglslang.a`、`libMachineIndependent.a`、`libGenericCodeGen.a`、`libOSDependent.a`、`libSPIRV.a`、`libglslang-default-resource-limits.a`（Debug 带 `d` 后缀）<br/>• **Windows (`dependencies/glslang/prebuilt/Windows/x64/{Debug,Release}/`)**：<br/>  `glslang[d].lib`、`MachineIndependent[d].lib`、`GenericCodeGen[d].lib`、`OSDependent[d].lib`、`SPIRV[d].lib`、`glslang-default-resource-limits[d].lib`<br/>• **Android (`dependencies/glslang/prebuilt/Android/<ABI>/`)**：<br/>  合并后的 `libglslang.a` + `libglslang-default-resource-limits.a` | `GL4Renderer`、`GL4RendererConsole`、`GLES3Renderer` | 1) **GLSL / ESSL 运行期语法解析与 SPIR-V 生成**：在 `GL4ShaderReflect`（GL4 与 GLES3 共用）中将运行时或离线输入的 GLSL / ESSL 着色器（VS/FS/CS）编译为 SPIR-V AST/IR；<br/>2) **Uniform / UBO / SSBO / Sampler / Image 自动反射**：提取 Constant Buffer 成员偏移与尺寸、纹理采样器槽位、StructuredBuffer 及 Compute UAV 绑定布局；<br/>3) **无头 Console 离线反射**：支撑 `GL4RendererConsole` 在 `scc` 离线打包 `.tshader` 时提取 GLSL / ESSL 反射元数据 |
| **SPIRV-Tools** | [SPIRV-Tools](https://github.com/answerear/SPIRV-Tools) | `v2026.1`<br/>(`fbe4f3ad91`) | 分支 `vulkan-sdk-1.4.341`<br/>(Tag `v2026.1`) | 与 `glslang` 同目录输出配套优化器静态库：<br/>• **macOS / Linux (`dependencies/glslang/prebuilt/{OSX,Linux/x64}/{Debug,Release}/`)**：<br/>  `libSPIRV-Tools.a`、`libSPIRV-Tools-opt.a`（Debug 带 `d` 后缀）<br/>• **Windows (`dependencies/glslang/prebuilt/Windows/x64/{Debug,Release}/`)**：<br/>  `SPIRV-Tools[d].lib`、`SPIRV-Tools-opt[d].lib`<br/>• **Android (`dependencies/glslang/prebuilt/Android/<ABI>/`)**：合并打入 `libglslang.a` 中 | 被 `glslang` (`SPIRV` 组件) 静态链接调用（间接服务于 `GL4Renderer`、`GL4RendererConsole`、`GLES3Renderer`） | 1) **SPIR-V IR 合法化与优化 Pass**：在 `glslang::GlslangToSpv` 阶段执行函数内联、死代码消除（DCE）、常量折叠与指令合法化；<br/>2) **SPIR-V 字节码校验**：保障 `glslang` 产出的 SPIR-V 二进制符合规范并能被反射器正确解析 |
| **FBX SDK** *(闭源官方包)* | Autodesk 官方预编译包 | `2020.3.7` | 官方 Release 包<br/>(无需源码构建，**已完成**) | • **macOS (`dependencies/fbxsdk/prebuilt/OSX/`)**：`libfbxsdk.dylib`、`libfbxsdk.a`、`libalembic.a` (Universal)<br/>• **Linux (`dependencies/fbxsdk/prebuilt/Linux/`)**：`libfbxsdk.so`、`libfbxsdk.a`、`libalembic.a`<br/>• **Windows (`dependencies/fbxsdk/prebuilt/Windows/{x64,arm64}/{debug,release}/`)**：`libfbxsdk.dll`、`libfbxsdk.lib` | `MeshConverter (mconv)` | 1) **静态/动态 3D 网格导入**：解析 `.fbx` 节点层级、多边形顶点属性（位置/法线/切线/UV/顶点色）、SubMesh 与包围盒，导出 `.tmesh` 资产；<br/>2) **骨骼树与蒙皮权重提取**：解析 `FbxSkeleton` 骨骼层级、逆绑定矩阵（BindPose）与 `FbxSkin` 顶点蒙皮权重，导出 `.tskel` 与蒙皮网格；<br/>3) **骨骼关键帧动画与材质/预制体生成**：采样 `FbxAnimStack` 骨骼平移/旋转/缩放关键帧轨迹导出 `.tanim`，并关联生成 `.tmat` 材质与 `.tprefab` 预制体 |

#### 6.4.2 T2 批次具体推进任务表

| 优先级 | 模块 / 依赖项 | 现状（不支持 ARM64 的具体位置与原因） | 要补齐的内容 | 关联路径 / 参考文档 | 预估 |
|:------:|--------------|--------------------------------------|--------------|---------------------|:----:|
| **T2-1** | **DXC 着色器编译器库（`libdxcompiler.dylib`）** | `dependencies/dxc/prebuilt/OSX/libdxcompiler.dylib`（见 `dependencies/dxc/VERSION.txt:18-22`）<br/>当前文件是从已归档的旧 `ShaderConductor` 过渡搬来的旧版二进制，**仅有 `x86_64` 单架构切片**；切到 `arm64` 时会被 `FindDXC.cmake:55-68` 的 `lipo -archs` 检查直接 `FATAL_ERROR` 拦截，导致 `HLSLCross` 与 `ShaderCrossCompiler (scc)` 无法构建 | 从 DirectXShaderCompiler 源码（已 Fork 至 `https://github.com/answerear/DirectXShaderCompiler`，v1.9.2607+）按 `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` 编译 Universal `libdxcompiler.dylib` 并替换入库，确保 `lipo -archs` 同时包含 `x86_64 arm64` | `dependencies/dxc/VERSION.txt`<br/>`source/CMake/Packages/FindDXC.cmake`<br/>`doc/todo/ShaderConductor-Replacement-todo.md` (§4.1) | **1.0 d** |
| **T2-2** | **FreeImage 图像编解码库（`FreeImage`）** | `dependencies/freeimage/prebuilt/OSX/`（`libfreeimage.a` / `libfreeimage-3.18.0.dylib`）<br/>预编译库**仅有 `x86_64` 架构**，直接阻塞运行时/编辑器纹理解码插件 `FreeImageCodec`、`FreeImageCodecEditor` 以及依赖它的离线工具 `ImageConverter (imgconv)`、`MeshConverter (mconv)`、`BuiltinGenerator (bgen)` | 方案 A：基于已建好的跨平台 CMake 源码仓 `https://github.com/answerear/FreeImage`（FreeImage 3.18.0，已内置 `-DPNG_ARM_NEON_OPT=0`）在 macOS 下编译 `arm64 + x86_64` Universal 静态库/动态库替换；<br/>方案 B：长期用源码内联的 `stb_image` + `libpng`/`libjpeg` 替代 | `source/CMake/Packages/FindFreeImage.cmake`<br/>`source/Plugins/ImageCodec/FreeImageCodec/` | **1.5 d** |
| **T2-3** | **Autodesk FBX SDK（`libfbxsdk`）** | ✅ **已完成**（已更新为 Autodesk FBX SDK 2020.3.7 官方预编译包：`dependencies/fbxsdk/prebuilt/OSX/` 已替换为 `x86_64 + arm64` Universal 的 `libfbxsdk.dylib`、`libfbxsdk.a`、`libalembic.a`；同时补齐 `dependencies/fbxsdk/prebuilt/Linux/` 并更新 `FindFBXSDK.cmake` 与 `MeshConverter/CMakeLists.txt`） | 升级至 Autodesk FBX SDK 2020.3.2+ 官方 macOS 版本（原生提供 `arm64` 与 `x86_64` Universal 二进制），更新 `dependencies/fbxsdk/include` 与 `prebuilt/OSX/` 并校对 `FindFBXSDK.cmake` | `source/CMake/Packages/FindFBXSDK.cmake`<br/>`source/Tools/MeshConverter/CMakeLists.txt` | **已完成** |
| **T2-4** | **SDL2 窗口与多媒体库（`libSDL2`）** | `dependencies/sdl2/prebuilt/osx/libSDL2-2.0.dylib`（及 `ProjectCMakeModule.cmake:117` 引用的 `libSDL2-2.0.0.dylib`）<br/>仓库自带的预编译 dylib 为早期 `x86_64` 产物，且 `source/CMakeLists.txt:121-128` 专门写了针对 `x86_64` 屏蔽 `/opt/homebrew`（arm64 Homebrew）的兼容补丁；作为 `T3DPlatform` 的底层核心依赖，直接影响所有运行时、编辑器与离线工具 | 使用 SDL 2.28/2.30+ 官方 macOS Universal 二进制（或基于已 Fork 的 `https://github.com/answerear/SDL` 的 `SDL2` 分支自建 `arm64;x86_64` 的 `libSDL2-2.0.0.dylib` + `libSDL2main.a`）更新 `dependencies/sdl2/prebuilt/osx/`，统一 `FindSDL2.cmake` 与 `ProjectCMakeModule.cmake` 中的文件名 | `source/CMake/Packages/FindSDL2.cmake`<br/>`source/CMake/Utils/ProjectCMakeModule.cmake` | **1.0 d** |
| **T2-5** | **glslang + SPIRV-Tools 着色器前端库** | `dependencies/glslang/prebuilt/OSX/` 与 `source/CMake/Packages/FindGlslang.cmake:56-60`<br/>1) `FindGlslang.cmake` 桌面端分支硬编码拼接 Windows 静态库后缀 `${_lib}d.lib` / `${_lib}.lib`，macOS/Linux 下根本无法匹配 `.a`；<br/>2) `prebuilt/OSX` 缺少 `arm64`（或 Universal）的 `libglslang.a` / `libSPIRV-Tools.a` 等 7 个静态库，导致 `GL4Renderer` 与 `GL4RendererConsole` 在 macOS ARM64 上无法链接 | 1) 修复 `FindGlslang.cmake`：非 MSVC 桌面平台按 `lib${_lib}.a` 查找；<br/>2) 基于已 Fork 的 `https://github.com/answerear/glslang` 与 `https://github.com/answerear/SPIRV-Tools` 编译 macOS `arm64;x86_64` Universal 静态库放入 `dependencies/glslang/prebuilt/OSX/`（或像 `spirv-cross` 一样改为源码构建） | `source/CMake/Packages/FindGlslang.cmake`<br/>`source/Plugins/Renderer/OpenGL4/` | **1.5 d** |
| **T2-6** | **离线工具集（`scc` / `bgen` / `protoc` / `flex&bison`）macOS 原生闭环** | 1) `ShaderCrossCompiler`：`T3DShaderCrossApp.cpp:142-156` 在 `-t hlsl/msl_macos/msl_ios` 时默认加载 `D3D11RendererConsole`（仅 Windows 存在，`Plugins/Renderer/CMakeLists.txt:32-49` 在 macOS 下未构建任何 Console 反射后端），导致 `scc` 在 macOS 上无法生成 `.tshader`；<br/>2) `BuiltinGenerator`：`T3DBuiltinShaders.cpp:135-145` 硬编码 `scc.exe`，且 `#elif defined(T3D_OS_MAC)` 分支为空（宏名还写错成 `T3D_OS_MAC` 而非 `T3D_OS_OSX`），同时 `scc` / `mconv` / `bgen` 在 macOS 被配成 `MACOSX_BUNDLE`（`.app`）导致同目录 CLI 子进程调用路径不一致；<br/>3) `tools/protobuf/` 与 `tools/WinFlexBison/`：仓库仅存了 Windows `.exe`/`.bat`，macOS ARM64 下重新生成 `.pb.cc` 或词法/语法文件需依赖系统工具 | 1) 在 `Plugins/Renderer/CMakeLists.txt` 为 macOS 启用 `GL4RendererConsole`（或基于 SPIRV-Cross/SPIRV-Reflect 提供跨平台无头反射），解除 `scc` 对 `D3D11RendererConsole` 的强依赖；<br/>2) 修复 `T3DBuiltinShaders.cpp` 的 `T3D_OS_OSX` 分支（调用同目录 `scc` 并追加 `msl_macos` target），将 `scc` / `mconv` / `bgen` 在 macOS 下统一改为普通命令行可执行文件（去掉 `MACOSX_BUNDLE`，对齐 `imgconv` 与 `bundlebuilder`）；<br/>3) 为 `tools/protobuf/` 补齐 `.sh` 生成脚本（优先調用 `protoc` / Homebrew `flex` & `bison`） | `source/Tools/ShaderCrossCompiler/Source/T3DShaderCrossApp.cpp`<br/>`source/Tools/BuiltinGenerator/Source/T3DBuiltinShaders.cpp`<br/>`source/Plugins/Renderer/CMakeLists.txt` | **2.0 d** |
| **T2-7** | **CMake 与 Xcode 生成脚本解除 `x86_64` 硬编码锁** | 1) `source/CMakeLists.txt:16-20` 默认将 `CMAKE_OSX_ARCHITECTURES` 设为 `"x86_64"`；<br/>2) `source/Projects/generate-xcode-osx.sh:19` 写死 `ENGINE_ARCH="x86_64"` 且仍残留已废弃的 `cct` / `nmake` 旧反射流程；`refresh-xcode-osx.sh:20` 同样写死 `x86_64`；<br/>3) `dependencies/llvm/prebuilt/OSX/libclang.dylib`（LLVM 15）在未装完整 Xcode 仅装 CommandLineTools 的机器上回退时需确认为 Universal | 在 T2-1～T2-6 就位后：<br/>1) 移除 `source/CMakeLists.txt:16-20` 的 `x86_64` 强制覆盖，默认跟随宿主机原生架构（`arm64`）或支持 `arm64;x86_64` Universal 构建；<br/>2) 重写 `generate-xcode-osx.sh` 与 `refresh-xcode-osx.sh`：切到 CMake 原生反射链路（`TINY3D_REFLECT_CMAKE_NATIVE=ON`），默认架构改为 `arm64`（可通过环境变量覆盖），全量验证 Apple Silicon 原生编译与运行 | `source/CMakeLists.txt`<br/>`source/Projects/generate-xcode-osx.sh`<br/>`source/Projects/refresh-xcode-osx.sh` | **1.0 d** |

---

### 6.5 T3 批次：RHI 渲染后端存量 Stub 填平与材质 Compute 接入（各 1.5～3.5 天）

在 RHI 抽象层已经定型的前提下，把各渲染后端里标记为 `T3D_RHI_UNSUPPORTED` 或空实现的存量函数填平，让多后端能力真正对齐 D3D11：

| 优先级 | 模块 | 现状（半成品位置） | 要补齐的内容 | 实现计划文档 | 预估 |
|:------:|------|-------------------|--------------|--------------|:----:|
| **T3-1** | **GL4 / GLES3 纹理 UAV（`RWTexture2D`）** | ✅ **已完成**（`GL4PixelBuffer1D/2D/3D` 与 `GLES3PixelBuffer1D/2D/3D` 记录 `GLInternalFormat` 并在带 `kGPUUnorderedAccess` 时改走 `glTexStorage*` 创建不可变存储纹理；`setCSUnorderedAccessBuffers` 支持 `glBindImageTexture` 绑定，`uavBarrier` 补充 `GL_PIXEL_BUFFER_BARRIER_BIT` 并自动解绑 image unit，`20-ComputeApp` K5 在 OpenGL 4 下实测 `PASS`） | 为 `GL4PixelBuffer2D` / `GLES3PixelBuffer2D` 在 `kGPUUnorderedAccess` 时记录内部格式，绑定时调用 `glBindImageTexture`，放开 `20-ComputeApp` K5 的 GL 掩码 | `doc/todo/GL4-Renderer-Backend-todo.md` (附录 B) | **已完成** |
| **T3-2** | **Vulkan 后端 Compute / UAV / Indirect / MRT 补齐（五期 E1）** | `T3DVKContext.cpp`<br/>图形管线、Swapchain、Instancing、Readback 均已实现，唯独 `createStructuredBuffer`、`setCSUnorderedAccessBuffers`、`dispatch`、`uavBarrier`、`renderIndexedIndirect` 等 11 个接口是 `T3D_RHI_UNSUPPORTED` stub | 实现 Vulkan SSBO / Storage Image 描述符绑定、`vkCmdDispatch` / `vkCmdDispatchIndirect`、`vkCmdPipelineBarrier`、`vkCmdDrawIndexedIndirect` 以及 MRT Framebuffer | `doc/todo/VK-Renderer-Backend-todo.md` (附录 A) | **3.5 d** |
| **T3-3** | **Material / Pass 层接入 ComputeStage** | `T3DPass.cpp:359-362`<br/>`Pass::addShaderVariant` 的 `SHADER_STAGE::kCompute` 分支直接 `return T3D_ERR_NOT_IMPLEMENT;`，导致 `20-ComputeApp` 被迫手写 dummy Pass 绕过材质系统 | 在 `Pass` / `PassInstance` 增加 `mComputeShaders`（`ShaderVariantSets`），支持在 `.shader` / `.tshader` 中编译、反射、持久化并绑定 Compute Stage | `doc/todo/T3-3-Material-Pass-ComputeStage-Plan-todo.md` | **2.0 d** |

---

### 6.6 T4 批次：跨平台底层尾项与重型渲染后端收口（已有完整施工蓝图）

这三项同样属于**引擎底层与渲染后端**，且已有代码骨架或详细设计文档，完成它们后引擎在五端与软硬渲染后端上将彻底完备：

| 优先级 | 模块 | 现状（半成品位置） | 要补齐的内容 | 实现计划文档 | 预估 |
|:------:|------|-------------------|--------------|--------------|:----:|
| **T4-1** | **T3DPlatform 的 Linux 工厂与平台类补齐（P1b）** | `source/Platform/Include/Adapter/Linux/T3DLinuxFactory.h`<br/>`LinuxFactory` 缺少 `createPlatform` / `Thread` / `SyncObject` / `Process` / `Locale` 实现，导致 `T3DPlatform` 在 Linux 上无法实例化 | 复用 `Adapter/Unix/` 下现成的 `PosixThread`、`PosixSyncObject`、`PosixProcess`、`PosixLocale`，新建 `LinuxPlatform` 转调 `UnixSharedLibrary::queryModulePath`，打通 Linux 编译 | `doc/todo/Platform-SharedLibrary-Abstraction-todo.md` (§11) | **2.0 d** |
| **T4-2** | **Metal 渲染后端对齐 D3D11（M1～M4）** | `source/Plugins/Renderer/Metal/`（23 文件约 5300 行，综合完成度 30%～35%）<br/>已于 2026-12-21 完成代码级审计与缺口重估 | **M1** 修 ARC 必崩 Bug（P0-0）、VB 高位槽 23 偏移、Pending 绑定表、depth-only/MSAA PSO、深度 `Store`、`MetalMSLReflect`、全屏 Blit 与 `writeBuffer` 多帧同步；**M2** 补纹理上传/子资源/只读深度/Resize/Editor；**M3** 补 Compute/UAV/Indirect/Readback/Query；**M4** 接 `RHIThread` 与 Console | `doc/todo/Metal/Metal-Renderer-Backend-todo.md` (§29、§31) | **M1: 6～8 d**<br/>(全量 24～34 d) |
| **T4-3** | **Reference3D 软件渲染器重写** | `source/Plugins/Renderer/Reference3D/`<br/>26 个旧文件仍继承已废弃的 `HardwareBufferManager`，无法编译 | 归档旧代码至 `Legacy/`，基于 `RHIContext`（最新 96 接口契约）+ `spirv-reflect` + 4-lane SIMD SPIR-V 虚拟机重写 | `doc/todo/Reference3D-Software-Renderer-Design-todo.md` (§6, §9) | **10～15 d** |

---

### 6.7 T5 批次：编辑器 `TinyEditor` 现有面板与菜单断点接通（待引擎基本能力完备后推进）

待 T0～T4 把引擎自身运行时与跨平台能力全部收口后，再回头把 `TinyEditor` 里已经画出来的空窗口、空按钮和置灰菜单接活：

| 优先级 | 模块 | 现状（半成品位置） | 要补齐的内容 | 实现计划文档 | 预估 |
|:------:|------|-------------------|--------------|--------------|:----:|
| **T5-1** | **Play Mode 下 Pause / Step（单帧步进）** | `UIGameWindow.cpp:234-243` & `UIMainWindow.cpp:410`<br/>Game 窗口工具栏上的 Pause 与 Step 按钮、Edit 菜单的 Pause 项图标和按钮都已建好，但常驻置灰、回调为空 | 在 `PlayModeController` / `Agent` 增加 `mIsPaused` 与 `stepOneFrame()`：Pause 态下冻结 `Scene::update` / `fixedUpdate` 与 `AnimationPlayerMgr`；点 Step 放行一帧后再自动挂起 | `doc/todo/Game-Plugin-Play-Mode-Design-todo.md` (§14) | **1.5 d** |
| **T5-2** | **Console 日志面板实现** | `UIConsoleWindow.cpp:34-37`<br/>窗口已注册并可在 Window 菜单勾选打开，但 `UIConsoleWindow::onGUI()` 是纯空函数 | 在 `T3DLog` 增加日志监听回调，在 `UIConsoleWindow` 中实现 Info / Warning / Error 分级过滤、关键词搜索、Clear、Collapse 折叠与自动滚动 | `doc/todo/T5-2-Editor-Console-Window-Plan-todo.md` | **1.5 d** |
| **T5-3** | **Hierarchy 与 Project 窗口工具栏按钮及右键菜单接线** | 1) `UIHierarchyWindow.cpp:48,64,81,450`：左上角 `+` 按钮回调为空、搜索框不筛树、右键为空；<br/>2) `UIProjectWindow.cpp:118,1175`：左上角 `+` 按钮为空、缺 `BeginDragDropSource` | 1) Hierarchy `+` 按钮与右键弹出创建/删除上下文菜单；搜索框实时过滤树节点；<br/>2) Project 面板右侧 `ImListItem` 补上 `ImGui::BeginDragDropSource`，打通拖拽资产到 Inspector | `doc/todo/T5-3-Editor-Hierarchy-Project-Wiring-Plan-todo.md` | **2.5 d** |
| **T5-4** | **GameObject 菜单补齐 Camera / Light 创建** | `UIMainWindow.cpp:658-670`<br/>`GameObject -> 3D Object` 下 6 种几何体全通，但同级的 `Light` 和 `Camera` 菜单项被绑在 `queryDisableDefault` 上未实现 | 抽出通用创建辅助函数，补齐创建带 `Camera`、`DirectionalLight`、`PointLight`、`SpotLight`、`AmbientLight` 组件的菜单回调 | `doc/todo/T5-4-Editor-Create-Camera-Light-Menu-Plan-todo.md` | **1.0 d** |
| **T5-5** | **Scene 视口交互（相机漫游 + 射线点选 + Gizmo）** | `UISceneWindow.cpp:38-70`<br/>目前只画了 Shading Mode 下拉框和 `ImGui::Image`，鼠标在 Scene 窗口内无法旋转平移编辑器相机、无法点击选中物体、无变换手柄 | 1) 鼠标右键+WASD / 中键平移 / 滚轮缩放驱动 `EditorCamera`；<br/>2) 左键点击用射线与场景 `Bound` 求交选中物体；<br/>3) 集成 `ImGuizmo` 绘制 Translate / Rotate / Scale 手柄 | `doc/todo/T5-5-Editor-SceneView-Camera-Picking-Gizmo-Plan-todo.md` | **3.5 d** |
| **T5-6** | **Edit 菜单常用操作与 Undo / Redo 命令栈** | `UIMainWindow.cpp:365-400`<br/>`Undo (Ctrl+Z)`、`Redo (Ctrl+Y)`、`Duplicate (Ctrl+D)`、`Rename`、`Frame Selected (F)` 菜单项均已建好但处于 `queryDisableDefault` | 1) 接通 `Duplicate`（调 `GameObject::clone()`）、`Copy/Paste`、`Toggle Active`、`Frame Selected`；<br/>2) 引入基于 UUID + RTTR 快照的 `UndoManager` 命令栈 | `doc/todo/T5-6-Editor-Undo-Redo-And-EditMenu-Plan-todo.md` | **4.0 d** |
| **T5-7** | **File 菜单新建/打开/另存为场景 & 资产热重载** | 1) `UIMainWindow.cpp:316-326` `New Scene` / `Open Scene` / `Save As` 仍为 disable；<br/>2) 外部工具覆盖资产后内存 `Resource` 未自动 `reload()` | 1) 接通 `ImOpenFileDialog` 实现新建空场景、切换打开 `.tscene`、另存为场景；<br/>2) `MetaFSMonitor` 修改事件在帧末安全点触发对应已加载 `Resource::reload()` | `doc/todo/T5-7-Editor-Scene-FileMenu-And-HotReload-Plan-todo.md` | **2.5 d** |

---

### 6.8 延后项（明确放后，不占当前排期）

以下模块属于**从零新建的独立子系统**，统一排在 T0～T5 存量收口完成之后：
- **延后 1**：TypeScript / V8 脚本虚拟机与自动绑定（`doc/todo/引擎接入TypeScript和V8.md`）
- **延后 2**：3D / 2D 物理引擎接入（RigidBody / Collider / Jolt 或 PhysX）
- **延后 3**：音频系统接入（AudioClip / AudioSource / miniaudio 或 OpenAL）
- **延后 4**：全新高阶特性（PBR + IBL 材质重构、CSM 级联阴影、Animator 状态机、地形 Terrain、NavMesh 寻路）

