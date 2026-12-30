# Tiny3D Web 平台与 WebGL 2.0 适配方案

> **登记日期**：2026-12-30  
> **状态**：待实施。现状来自仓库源码检查，尚未执行 Emscripten 交叉编译或浏览器验证。  
> **首版目标**：通过 HTTP 在浏览器打开 `GeometryApp.html`，由 Tiny3D 现有场景、材质和 RHI 路径绘制纹理立方体。  
> **实施顺序**：P1 `01-HelloApp` 启动 → P2 `05-GeometryApp` 出图 → P3 资源与交互场景 → P4 高级渲染与降级 → P5 发布与兼容性。

## 1. 目标与边界

将 Web 作为独立的运行平台。使用 Emscripten 把 C++ Runtime 和必要插件静态链接为 WebAssembly，通过 SDL2 接收窗口与输入事件，通过 WebGL 2.0 绘制到一个 HTML Canvas。复用现有 RHI、场景、资源管理和 HLSL 离线编译流程，不要求业务层直接调用浏览器 API。

**首版范围（P1～P2）**

- 以桌面 Chromium 浏览器为首个验收环境，单 Canvas、主线程渲染、单采样、资源预加载。启动不依赖 WASM 多线程或跨源隔离。
- P1 用 `01-HelloApp` + `NullRenderer` 验证配置、反射、插件和帧循环；P2 必须使用真实 WebGL 2.0 上下文，禁止回退到 NullRenderer 后报告成功。
- 保留 Android GLES3 的 EGL 路径和现有 Shader 产物。Windows、Android 等原生平台继续支持原有主循环及动态插件。

**不纳入首版**：WebGL 1.0、WebGPU、浏览器内运行 TinyEditor 或编译工具、动态加载 WASM 插件、完整桌面 GPU 能力、微信小游戏等非标准浏览器宿主。首版发布 Sample，不等同于已支持 TinyPlayer 导出任意游戏。

预期产物为 `source/bin/Web/` 下每个应用对应的 `.html`、`.js`、`.wasm` 及使用预加载时的 `.data`。最终按构建配置分目录部署；HTML 负责 Canvas、加载进度和启动错误提示。

## 2. 当前代码与主要差距

以下为实施时优先检查的入口。新增的目录、宏、目标和命令均为方案，不代表仓库已支持。

### 2.1 构建、插件和配置

- [顶层 CMake](../../../source/CMakeLists.txt) 没有 Web 分支，通用 `UNIX AND NOT APPLE` 会进入 Linux 配置；当前还按指针宽度定义 `T3D_OS_X86` / `T3D_OS_X64`。WASM32 的 32 位指针不能作为启用 x86 代码的依据。
- [Renderer 选择](../../../source/Plugins/Renderer/CMakeLists.txt) 目前在 Android 上启用 GLES3，其他平台会查找 GLES 模拟器 SDK。[GLES3 Runtime](../../../source/Plugins/Renderer/OpenGLES3/Runtime/CMakeLists.txt) 直接构建 `SHARED` 并链接 `GLESv3`、`EGL`、`android`、`log` 和 glslang。仅关闭全局共享库开关不够。
- [Samples 构建](../../../source/Samples/CMakeLists.txt) 负责选择 Sample、过滤公共 Shader 头文件和声明部署依赖；顶层另有多处无条件 `add_dependencies`。限制 Web 只构建两个示例时，两处必须同步调整。[05-GeometryApp](../../../source/Samples/05-GeometryApp/CMakeLists.txt) 也需要 Web 可执行目标。
- [部署脚本](../../../source/CMake/Utils/DeploySampleAssets.cmake) 目前只接受 Windows、Android。[Android 配置](../../../assets/config/Android/Tiny3D.cfg) 包含多个插件、`OpenGL ES 3` 渲染器和 4 倍 MSAA，不能直接作为 Web 首版配置。
- [Agent](../../../source/Core/Source/Kernel/T3DAgent.cpp) 的文件配置入口先执行 `loadConfig()`，再 `loadPlugins()` 和 `initRenderer()`。非 Android 路径在读取配置前就要加载 `FileSystemArchive`。渲染器是按 `renderSettings.renderer` 查找的，不能把插件名 `GLES3Renderer` 当成渲染器名。

### 2.2 主循环与线程

- [`Agent::run()`](../../../source/Core/Source/Kernel/T3DAgent.cpp) 使用 `while (mIsRunning)`；[`SampleWindowApp::go()`](../../../source/Samples/Common/SampleApp.cpp) 在 `run()` 返回后立即删除 `Agent`。仅把循环改为异步注册会导致后续帧访问已释放的引擎对象。
- [Core Runtime CMake](../../../source/Core/Runtime/CMakeLists.txt) 显式定义 `T3D_ENABLE_RHI_THREAD=1`，覆盖 [T3DConfig.h](../../../source/Core/Include/T3DConfig.h) 的默认值。现有渲染命令、线程同步和帧末清理已有单线程分支，可优先复用。
- [Platform](../../../source/Platform/CMakeLists.txt) 按系统和 Desktop / Mobile 选择 Adapter；[SDLApplication](../../../source/Platform/Source/Adapter/Common/T3DSDLApplication.cpp) 已封装 SDL 事件轮询。Web 应独立选择实现，不能默认归入 Mobile。

### 2.3 GLES3 与 Shader

- [GLES3ContextBase](../../../source/Plugins/Renderer/OpenGLES3/Base/Source/T3DGLES3ContextBase.cpp) 依次尝试 EGL ES 3.2、3.1、3.0，并调用 glslang 做运行时反射；[RenderWindow](../../../source/Plugins/Renderer/OpenGLES3/Runtime/Source/T3DGLES3RenderWindow.cpp) 包含 Android 原生窗口和 EGL Surface 处理。两者都需要拆出平台依赖。
- [公共头文件](../../../source/Plugins/Renderer/OpenGLES3/Base/Include/T3DGLES3PrerequisitesBase.h) 引入 EGL、GLES 3.1/3.2；[GLES3Context](../../../source/Plugins/Renderer/OpenGLES3/Runtime/Source/T3DGLES3Context.cpp) 混有 `glDispatchCompute`、`glDrawElementsBaseVertex`、`glTexStorage2DMultisample`、`glMapBufferRange`、EGL 扩展查询等。运行时关闭能力不能解决编译或链接时的符号缺失。
- [公共 GLES3 Shader](../../../source/Samples/Common/SampleShaders_gles3.h) 使用 `#version 310 es` 和 `layout(binding = …)`。WebGL 2.0 以 ESSL 3.00 为目标，不能只替换版本行。[scc](../../../source/Tools/ShaderCrossCompiler/Source/T3DShaderCross.cpp) 已提供 `-t essl -m 300` 版本覆盖参数，实际生成、反射和浏览器链接仍需验证。
- [05-GeometryApp](../../../source/Samples/05-GeometryApp/GeometryApp.cpp) 使用程序生成的 `E_PF_B8G8R8X8` 纹理和公共 `kSampleVS` / `kSamplePS`。因此首个图形验收可以覆盖网格、常量、采样和通道转换，不必等待完整的外部图片解码及网络资源系统。

## 3. 实施设计

### 3.1 CMake 与交叉编译

1. 在通用 UNIX 判断之前识别 `EMSCRIPTEN`，设置 `TINY3D_OS_WEB`、`TINY3D_OS=Web` 和编译宏 `T3D_OS_WEB`；WASM32 使用独立的 `T3D_ARCH_WASM32`。检查指针宽度、SIMD、对齐、平台导出宏以及 Desktop / Mobile 二选一分支。
2. Web 只编译 Runtime、必要依赖、白名单插件和 Sample。关闭 `TINY3D_BUILD_SHARED_LIBS`、`TINY3D_BUILD_EDITOR`、`TINY3D_BUILD_TOOLS`、`TINY3D_BUILD_RMLUI`；逐个处理硬编码的 `SHARED`、原生库查找和部署命令。顶层依赖仅对存在的目标声明。
3. 使用 Emscripten SDL2 port，保证编译时能找到头文件、最终链接时能解析符号。图形应用使用 `-sMIN_WEBGL_VERSION=2`、`-sMAX_WEBGL_VERSION=2`，首版允许 `-sALLOW_MEMORY_GROWTH=1`，输出后缀设为 `.html`。参数限定在 Web 目标，不污染宿主工具或原生构建。
4. RTTR 运行库及实际需要的 Protobuf 运行库由源码交叉编译；是否能用 lite 取决于生成代码和反射依赖。禁止链接宿主机预编译库。确认静态链接优化后仍能按类型名创建对象、反序列化 `Settings`。
5. 保留 [CMake 原生反射生成](../../../source/CMake/Utils/Tiny3DReflectHelpers.cmake)，通过 `TINY3D_HOST_RPP` 指定宿主机 `rpp`，向其传入目标平台宏与头文件路径。宿主机 `scc` 负责离线 Shader；普通 Sample 构建消费已生成产物。区分 C++ 类型反射与 Shader 资源反射，两者不能互相替代。

**预期构建入口**（仓库根目录，先激活 emsdk，准备宿主机 `rpp`；以下为适配后的验证命令，尚不可直接作为现有构建说明）：

```powershell
emcmake cmake -S source -B build/web -G Ninja `
    -DCMAKE_BUILD_TYPE=Release `
    -DTINY3D_HOST_RPP="<宿主机 rpp 绝对路径>" `
    -DTINY3D_BUILD_SHARED_LIBS=OFF -DTINY3D_BUILD_EDITOR=OFF `
    -DTINY3D_BUILD_TOOLS=OFF -DTINY3D_BUILD_RMLUI=OFF `
    -DTINY3D_BUILD_SAMPLES=ON
cmake --build build/web --target HelloApp
cmake --build build/web --target GeometryApp
```

首次通过时记录 emsdk、CMake、Ninja、宿主工具版本及实际输出目录。用本地 HTTP 服务访问生成的 HTML，不使用 `file://`。

### 3.2 Platform、主循环和生命周期

在 `source/Platform/{Include,Source}/Adapter/Web/` 中按现有 Interface → Wrapper → Factory 模式新增 Web Factory 和必要实现。复用 Common SDL 事件和验证可用的 Unix 文件操作。Core 和 Sample 不直接包含 Web Adapter 私有头文件。

- **窗口与输入**：SDL2 创建并管理单个 Canvas 对应的窗口，沿用现有事件分发。区分 CSS 尺寸、绘制缓冲区像素尺寸与设备像素比；同步 viewport、相机宽高比和指针坐标。失焦时释放按键状态，全屏及 Pointer Lock 由用户操作触发。
- **主循环**：将 `Agent::run()` 的循环体抽成单帧入口，保留 `beginFrame → pollEvents → update → renderOneFrame → endFrame` 的顺序及三个 Application 渲染回调。原生仍同步循环；Web 通过 Platform 注册 `emscripten_set_main_loop_arg` 或等价的浏览器帧回调，每次只执行一帧并交还控制权。
- **所有权**：Web 启动对象持有 `Agent` 到最后一帧。初始化失败时不注册回调；主动退出时先取消回调、解绑事件，再调用一次 `applicationWillTerminate()` 并释放对象。页面被强制关闭时不依赖同步析构保存数据。
- **单线程**：Web 构建统一设置 `T3D_ENABLE_RHI_THREAD=0`，保证 Core、插件和调用方对公共头定义一致。检查线程池、日志、资源任务与同步等待；不得让主线程等待需要浏览器事件循环才能完成的任务。
- **前后台**：页面隐藏时暂停或限帧，恢复后重置计时基准，避免一次补跑大量模拟。控制台输出日志；进程启动、文件监控等不支持的能力显式报错或按接口返回不可用。

### 3.3 静态插件与启动资源

保留按名称加载插件的配置语义。由 Web 可执行目标的启动模块显式引用插件工厂，建立“插件名 → 创建与销毁函数”注册表；Core 只依赖注册接口，业务 Sample 无需包含具体插件头文件。

1. **链接**：静态构建排除各插件的 `*PluginDLL.cpp`，避免 [GLES3](../../../source/Plugins/Renderer/OpenGLES3/Runtime/Source/T3DGLES3PluginDLL.cpp) 与 [FileSystem](../../../source/Plugins/Archive/FileSystem/Source/T3DFSArchivePluginDLL.cpp) 的 `gPlugin`、`dllStartPlugin`、`dllStopPlugin` 同名冲突。显式引用工厂，防止 Release 链接裁剪。
2. **启动**：预加载资源就绪后、`Agent::init()` 前登记工厂。`loadConfig()` 先通过静态路径安装 `FileSystemArchive`，读入配置，再按配置安装其余插件，最后选择渲染器。重复加载同名插件不重复构造，失败要能回滚；卸载走 `uninstallPlugin()`，按依赖逆序释放。
3. **配置**：新增 `assets/config/Web/Tiny3D.cfg` 模板，为 `01-HelloApp` 和 `05-GeometryApp` 分别生成匹配已链接插件的配置。区分插件名与渲染器注册名；首版关闭 MSAA、UI 和不需要的 Codec。遵守现有 `JsonArchive` 对 `Magic`、`Version`、`Object` 的顺序要求。
4. **路径**：建议将每个目标的独立暂存目录通过 `--preload-file <暂存目录>@/app` 挂载至 MEMFS。`Dir::getAppPath()` 对应 `/app`，默认配置为 `/app/Tiny3D.cfg`，资源放到 `/app/assets/`。统一路径大小写，配置或资源变化必须触发重新打包；不预加载整个仓库的 `assets/`。
5. **扩展**：P3 再引入 `BundleFSArchive` 和图片解码，优先复用离线转换资源。P5 将 HTTP 下载、进度、缓存和失败重试与同步 Archive 读取分开：下载完毕再挂载或交付资源，不能在同步读接口内阻塞等待网络。MEMFS 刷新即丢失，需持久化的数据另接 IndexedDB。

### 3.4 WebGL 2.0 渲染路径

保留 `OpenGLES3` 作为共享实现，按职责拆分上下文、呈现和特有 API。优先提取必要差异，不整份复制 `T3DGLES3Context.cpp`，也不要求先重组所有目录。

- **上下文**：首选 SDL2 在 Web 窗口上创建并持有唯一 GL Context，显式请求 ES 3.0 对应的 WebGL 2.0。Renderer 通过平台接口使用该上下文，不再另建 EGL Surface 或再次创建 WebGL Context。实际上下文可用后再查询扩展和限制；检查 `initRenderer()` 早于默认窗口创建的现有时序。
- **呈现**：保留 RHI 的 `swapBuffers()` 调用语义，Web 走所选 SDL / 浏览器的呈现路径，帧回调结束后交还浏览器合成。禁用 EGL 换缓冲、线程迁移和 `eglGetProcAddress`。
- **编译隔离**：将 EGL、ES 3.1/3.2 头文件、枚举及函数移入对应平台实现。Web 保留 RHI 接口，不支持的操作按既有错误契约返回；不允许未实现操作返回假成功。
- **能力填充**：`RHICapabilities` 先按 WebGL 2.0 保守初始化，再按实际扩展、数值上限与 FBO 完整性开放。不能仅凭 GLES 版本或存在同名枚举推断能力。

**首版必需**：默认帧缓冲清屏、深度测试、剔除、VAO/VBO/IBO、索引绘制、UBO、2D 纹理、Sampler、VS/FS 编译链接。核对索引偏移单位、纹理行对齐、BGRX → RGBA 通道转换、UV 方向及深度范围。

**后续按能力开放**：

- 实例化、MRT、深度纹理、Cube / Array / 3D 纹理、阴影和离屏后处理。查询 `MAX_DRAW_BUFFERS`、`MAX_COLOR_ATTACHMENTS`、UBO 对齐及纹理限制，按最小有效上限分配。
- MSAA 不沿用 ES 3.1 的多采样纹理路径；离屏改用多采样 Renderbuffer 和 `blitFramebuffer` 解析到单采样纹理，验证格式和采样数。无可用路径时退回单采样。
- 浮点可渲染、线性过滤、混合分别探测；压缩纹理按 ETC、ASTC、S3TC 等扩展选择，保留未压缩备选。没有浮点渲染能力时走 LDR 或关闭要求 HDR 的效果。
- 动态写入优先 `glBufferSubData`，需要可写映射语义时使用 CPU 暂存。读回不依赖 `glMapBufferRange`；按资源类型评估 `readPixels` / `getBufferSubData` 桥接，异步纹理读回用 PBO + Fence 跨帧查询。未满足现有读回契约前不声明支持。
- 遮挡查询与 GPU 计时分别验证；计时扩展不可用或结果处于 disjoint 状态时丢弃对应数据，不把 CPU 时间冒充 GPU 时间。

**默认禁用**：Compute、Geometry、Tessellation、SSBO、UAV、Append/Consume、Indirect Draw/Dispatch。BaseVertex / BaseInstance 不作为基础能力；非零偏移要求显式转换或报不支持，不能忽略参数。依赖这些功能的效果必须选择经验证的替代路径，或在启动时明确提示不可用。

**上下文丢失**：现有 `Agent` 设备失效路径偏向安全退出。首版至少能停止提交、提示原因并允许重新加载；P5 再实现 `webglcontextlost` / `webglcontextrestored` 恢复，重新探测能力并重建程序、Buffer、纹理、FBO 和状态缓存，禁止复用旧句柄。

### 3.5 Shader 与资源绑定

沿用 [Samples Shader 单源方案](../samples/Samples-Shader-SCC-Migration-todo.md) 和 [SampleShaderEmbedder](../../../source/Tools/SampleShaderEmbedder/README.md)。WebGL 2.0 是独立的**生成配置**，底层仍使用 `scc` 的 `essl` 目标，不修改 Android 现有版本。

1. 从 `kSampleVS` / `kSamplePS` 对应的 HLSL 开始，在宿主机验证 `scc -t essl -m 300`，保留 `TINY3D_OPENGLES=1`，按需要增加 `TINY3D_WEBGL=1`。首版只生成可用的 VS/FS，不把 Compute 等不支持阶段加入清单。
2. 扩展 [生成清单](../../../source/Tools/SampleShaderEmbedder/shaders.json) 和 [生成器](../../../source/Tools/SampleShaderEmbedder/generate_sample_shaders.py)，建议配置名 `webgl2`、后缀 `_webgl2.h`，版本与宏参与缓存键。校验 `#version 300 es`，检查不支持的 `layout(binding=…)`、精度和跨阶段接口；不得手改生成头或在运行时替换版本字符串。
3. 同步更新 [SampleShaders.cpp](../../../source/Samples/Common/SampleShaders.cpp)、[SampleShaderSource.cpp](../../../source/Samples/Common/SampleShaderSource.cpp) 和 CMake 头文件过滤。即使继续使用 `OpenGL ES 3` 注册名，也必须在 Web 构建选择 ESSL 300 产物。缺失变体时记录 Sample、阶段、目标和错误，不回退到其他方言。
4. 分开处理**离线反射**与**浏览器编译链接**。优先由宿主工具随 Shader 输出引擎所需的常量块、成员偏移、纹理及采样器映射，填入 `ShaderVariant`；链接后复用现有 UBO 名称查询、`glUniformBlockBinding` 和 Sampler 绑定逻辑。验证 `std140`、矩阵布局和被优化掉的变量。不能只移除 glslang 而丢失材质绑定信息。
5. 若离线反射暂不完整，先明确缺失字段和体积成本，再决定是否短期交叉编译 glslang。最终验收以浏览器真实编译、链接和绘制为准，生成器 `--verify` 不能替代运行验证。

## 4. 分阶段任务与验收

以下均为待办，不代表对应 Sample 已经兼容。工期为单人初估，未包含 WebGPU、完整游戏导出或多线程移植；P1、P2 完成后根据实测重新评估。

### P1　运行时启动（预估 3～5 个工作日）

- [ ] 新增 Web 构建分支和最小依赖集，打通宿主 `rpp`、静态 RTTR 注册和 Release 链接。
- [ ] 完成 Platform Factory、SDL 事件、目录和日志适配，接入单帧驱动、单线程执行和退出清理。
- [ ] 静态注册 `FileSystemArchive`、`NullRenderer`，通过 MEMFS 读取 Web 配置启动 `01-HelloApp`。
- [ ] 并行验证公共 VS/PS 的 ESSL 300 生成和反射数据，提前暴露 P2 工具链风险。

**验收**：从干净构建目录生成并通过 HTTP 打开 `HelloApp.html`。看到启动日志，帧计数连续增长至少 300 帧，页面可交互，切到后台再返回仍能运行。主动退出只清理一次；缺配置或未知插件有明确报错。`01-HelloApp` 本身不绘制几何体，不以画面判定 WebGL 成功。

### P2　真实 WebGL 2.0 出图（预估 5～10 个工作日）

- [ ] 分离 EGL、原生窗口和 ES 3.1/3.2 专属代码，完成 Web Context、能力查询和基础绘制。
- [ ] 完成 Web Shader 的生成、嵌入、选择、反射和绑定，打通 `05-GeometryApp`。
- [ ] 核对窗口缩放、设备像素比和画面；保留原生参考截图与 Web 结果供比对。

**验收**：浏览器确认实际上下文为 WebGL 2.0；`05-GeometryApp` 通过现有场景和材质路径显示纹理立方体，几何、遮挡、颜色及 UV 与原生参考一致。调整窗口后画面比例正确，无持续 GL 错误。禁用 WebGL 2.0 时显示明确失败原因。**P1、P2 都通过才算首版完成。**

### P3　资源与交互场景（预估 5～8 个工作日）

- [ ] 打通 Bundle、图片解码或离线纹理、Mesh、Material、Scene 和动画资源；验证配置、资源相对路径及增量打包。
- [ ] 优先验证 `14-ResourceApp`、`06-TextureApp`、`04-CameraApp`、`18-InputApp`，随后验证 `07-SceneApp`、`13-SkeletalAnimationApp`。

**验收**：冷启动能加载外部资源并操作相机，刷新后可重复运行。缺失资源能定位到逻辑路径，切换场景后无持续增长的资源占用。

### P4　扩展渲染与降级（预估 5～10 个工作日）

- [ ] 先验证 `11-LightApp`、`16-SkyboxApp`、`12-ShadowApp`、`22-DynamicBatchApp`，再按能力开放 MRT、MSAA、后处理和 UI。
- [ ] 单独验证 `23-HDRApp`、`35-ReadbackApp`、`36-GPUQueryApp`、`28-OITApp`、`21-RmlUiApp` 等；需要桌面构建分支的 Sample 先补 Web 目标。
- [ ] 对 `20-ComputeApp`、依赖 Compute 的 Hi-Z 和 GPU Driven 路径明确标记不支持，或另行实现并验证替代路径。

**验收**：逐项记录“通过 / 降级 / 不支持 / 未验证”、浏览器版本、所需扩展和原因。至少覆盖一次缺少可选扩展的场景，确认没有静默黑屏或错误绘制。

### P5　发布与浏览器兼容（预估 5～10 个工作日）

- [ ] 增加按需下载、缓存版本和失败重试；记录首屏下载量、首帧耗时、WASM 内存峰值和稳定帧耗时。
- [ ] 验证 HTTP 服务的 `.wasm` MIME 类型 `application/wasm`、压缩响应头、跨域资源策略和同版本产物发布，避免旧 JS 搭配新 WASM。
- [ ] 验证上下文丢失与恢复、页面隐藏与恢复、高 DPI、触摸和移动端内存限制。覆盖桌面 Chrome / Firefox / Safari，以及 Android Chrome 和 iOS Safari 真机。

**验收**：发布包可在干净缓存和已有缓存下启动；中断下载后可重试，模拟丢失上下文后可恢复画面。归档平台兼容清单和性能基线，无法恢复的环境给出可操作的重载提示。

## 5. 回归要求与后续决策

- **每次改动公共代码**：验证 Windows 原生主循环和动态插件、Android EGL/GLES3 启动与 `05-GeometryApp` 出图。Shader 生成器执行 `--verify`，检查非 Web 产物无意外变化。未具备测试环境的项明确标为未验证。
- **P1 后复估**：确认交叉编译依赖、静态反射注册、配置读档和线程等待是否全部打通。若失败，先区分宿主工具、WASM 链接和浏览器运行错误。
- **P2 后复估**：根据 Web Shader 反射完整性、包体和首帧数据决定 glslang 去留；根据真实场景测量决定是否需要多线程。启用 pthreads 时另行评估 Worker、SharedArrayBuffer、COOP / COEP、OffscreenCanvas 和主线程代理成本。
- **长期演进**：若产品必须支持 Compute、SSBO、Indirect 等能力，再新增独立 WebGPU 后端，复用本方案的 Web 平台、构建、资源与主循环。不要在 WebGL 2.0 能力表中提前声明这些能力。
