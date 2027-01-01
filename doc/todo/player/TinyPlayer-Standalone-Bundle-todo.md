# TinyPlayer 独立发布模式：从 Tiny3D.cfg 启动只读 Bundle

> 状态：待实施；是 [ED-20 独立发布与 Build And Run](../editor/ED-20-Editor-Project-Settings-And-Build-Run-Design-todo.md) 的硬前置。首期面向经验证的桌面目标，交付条件是**只凭导出目录、无 `--project` 参数即可运行启动场景和业务插件**。

## 1. 现状与模式边界

`source/Player/PlayerApp.cpp` 的 `go()` 现在无条件调用 `fillRuntimeSettings()`，再调用接收 `Settings` 的 `Agent::init` 重载。该重载不读 cfg。`applicationDidFinishLaunching()` 的无工程分支（当前 168–181 行）只复制 `gameSettings`，插件名为空时返回 `T3D_ERR_INVALID_PARAM`，否则返回 `T3D_ERR_NOT_IMPLEMENT`。仅把 cfg 放在可执行文件旁，或只改启动回调，都不能使发布包工作。

- **开发模式**：显式 `TinyPlayer --project <工程根>`。保留 SDK 查找、`ProjectSettings/Game.tasset`、`Library/CppAssemblies/Runtime` 和 `Assets`、`Temp/shaders`、`Temp/builtin` 的 MetaFS 搜索链。现有业务插件加载失败可告警继续的行为限于开发调试。缺少参数值或工程无效时报告开发模式错误，不自动切换到发布模式。
- **独立模式**：不传 `--project`，仅以包内 `Tiny3D.cfg` 为配置来源。禁止从 `TINY3D_SDK_ROOT`、编译期 SDK 路径、原工程或编辑器目录补文件。配置、插件或资源缺失必须使启动失败，不能退回开发模式或以空窗口报成功。

## 2. ED-20 与 Player 的目录和配置契约

`<AppRoot>` 指目标平台解析出的应用运行目录，通常为可执行文件所在目录；带应用包的平台须由部署和 Platform 对齐包内位置。整个目录可搬迁，不能用启动进程的工作目录推断位置。

- `<AppRoot>/TinyPlayer`：平台实际可执行文件，链接 Runtime `T3DCore`。同目录提供与其架构、配置和 ABI 匹配的运行库及传递依赖，不携带编辑器库。
- `<AppRoot>/Tiny3D.cfg`：按 `source/Core/Include/Kernel/T3DSettings.h` 的完整 `Settings` 结构序列化并回读，独立于 Bundle。`renderSettings` 指定可用的渲染器、窗口、质量等；`pluginSettings.pluginPath` 首期为 `.`，`plugins` 按依赖顺序列出 `BundleFSArchive`、对应渲染插件、所需编解码器及可选运行时 UI 等。用于引导 cfg 的 `FileSystemArchive` 必须在引导时已经能加载。业务插件不重复列入引擎插件列表。
- `gameSettings.startupSceneUUID` 是有效场景 UUID 字符串，`gameSettings.gamePluginName` 是不带路径和平台库前后缀的业务插件名，`gameSettings.bundlePath` 固定为相对路径 `Data/bundle`（与 `GameSettings` 默认值一致）。首期要求业务插件，纯数据无插件模式另行设计。不得把开发期 `Game.tasset` 作为发布配置兜底。
- `<AppRoot>/` 下还包含 Runtime 业务动态库和所需依赖。按平台文件名部署，按配置逻辑名加载。`<AppRoot>/Data/bundle/` 是 BundleBuilder 的完整输出目录，包含 `bundle.manifest` 和按 UUID 命名的资源文件。需要的内置资源、启动场景、材质、纹理、已编译 Shader、UI 文档及其依赖应在包内可解析。

## 3. 启动实现顺序

### 3.1 在初始化渲染器和窗口前选择配置

在 `PlayerApp::go()` 参数解析后分流。开发模式沿用 `fillRuntimeSettings`；独立模式走 `Agent::init(argc, argv, true, true, String("Tiny3D.cfg"))` 的配置文件重载，避免硬编码的开发用渲染器、窗口及 SDK 插件目录覆盖 cfg。`source/Core/Source/Kernel/T3DAgent.cpp` 中该重载先 `initSystem` 和 `loadConfig`，再初始化时间、插件、渲染器、窗口及 UI，最后才进入启动回调。

这里有两个必须先验证的引导条件：

1. `Agent` 使用 `Dir::getAppPath()`，但 `source/Platform/Source/Adapter/Linux/T3DLinuxDir.cpp` 当前从 `getcwd()` 取路径。须由 Platform 提供可靠的应用目录，未通过异地工作目录测试的目标不能宣称支持独立发布。所有配置和插件相对路径以此目录解析，拒绝绝对路径、路径穿越及解析后逃出包根的路径。
2. 桌面 `Agent::loadConfig` 在读取 `pluginSettings` 前就调用 `loadPlugin("FileSystemArchive")`，此时 `mPluginsPath` 初值是 `.`。须确保从应用目录显式引导该库（例如按应用目录调用 `loadPluginFromPath`），检查 Archive 创建和读取结果；不能指望 cfg 内的 `pluginPath` 解决引导问题。配置路径与插件名应在实际加载前完成约束检查，必要的 Core 修订需兼容现有配置调用方。

### 3.2 挂载只读 Bundle

在独立分支从 `T3D_AGENT.getSettings().gameSettings` 取得配置并校验。使用应用目录和 `bundlePath` 得到绝对路径，调用 `T3D_ARCHIVE_MGR.loadArchive(bundleRoot, "BundleFileSystem", Archive::AccessMode::kReadOnly)`；`BundleFSArchive` 是插件名，`BundleFileSystem` 才是 Archive 类型。

`source/Plugins/Archive/BundleFileSystem/Source/T3DBundleFSArchive.cpp` 的 `create()` 即使清单加载失败也可能返回非空 Archive，随后只能按 UUID 直读。发布模式必须验证清单存在、版本和解析有效、启动场景条目及其数据存在，不能只判断指针。若无通用验证入口，先补清单校验能力，Player 不直接依赖插件私有类型。校验逻辑 Shader UUID 到编译 UUID 的别名及文件，避免仅场景能打开、材质却失效。

调用 `T3D_ASSET_MGR.init(AssetManager::Mode::kRuntime)`、`unmountAll()`，仅将该只读 Archive 以优先级 0 挂载。不得调用开发分支的 `mountProjectArchives()`，也不得按名称回退到工程散文件。用实际资源读取验证挂载生效。

### 3.3 注册业务类型、载入场景并进入主循环

1. 将现有 `loadGamePlugin()` 的开发目录解析与加载动作拆开。独立模式从包内确定的插件目录调用 `T3D_AGENT.loadPluginFromPath(gamePluginName, pluginDir)`，在场景反序列化前完成业务类型注册。加载失败、依赖缺失、缺少必需类型均为错误，不沿用开发模式的告警后继续。
2. 复用并加强 `loadStartupScene()`：验证字符串格式及非 `UUID::INVALID`，调用 `T3D_ASSET_MGR.loadScene(uuid)`，核对场景和必需资源，调用 `T3D_SCENE_MGR.setCurrentScene`。日志按模式明确指向 cfg 或 `Game.tasset`。
3. `bindCameras` 当前为 `void`，无默认窗口时仅记录错误。改为可上报失败的步骤，检查默认窗口、RenderTarget 和启动场景可用相机，给相机绑定目标并保留生命周期。首期有窗口的发布测试场景必须可见，且至少有一个可观察的自定义 Behaviour 在运行。
4. 仅初始化成功后执行 `engine->run()`。失败按阶段记录模式、相对路径、插件名或场景 UUID 和错误码；释放已持有的场景和目标、卸下本次挂载，确保业务实例先于插件销毁，沿 `go()` → `source/Player/main.cpp` 返回非零退出码。正常退出同样验证清理顺序。

## 4. 验收与 ED-20 解锁条件

### 4.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 开发与独立包双模式实机验证）

1. **自动化单测（`XXTests`）**：
   - 构建并运行 Runtime 变体单测 `CoreObjectLifecycleTests`（确认 `T3DCore` Runtime 变体无编辑器符号泄漏），并新增/运行 `PlayerStandaloneTests`（置于 `source/Tests/PlayerStandalone/`，自动化覆盖缺/坏 `Tiny3D.cfg`、缺 `bundle.manifest`、越界路径、非法 UUID 等 §4.2 第 2 项失败分支返回非零退出码）：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target CoreObjectLifecycleTests PlayerStandaloneTests
     .\source\bin\Windows\Debug\CoreObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\PlayerStandaloneTests.exe
     ```
2. **`D:\private\TestProj` 双模式实机验证**：
   - **开发模式回归（第 3 项）**：直接以 `D:\private\TestProj` 实测 `--project` 参数路径与 Runtime 业务插件 `TestProj.dll` 加载：
     ```powershell
     .\source\bin\Windows\Debug\TinyPlayer.exe --project D:\private\TestProj
     ```
   - **独立发布模式正例（第 1、2 项）**：经 ED-20（或命令行 `scc` + `bundlebuilder`）从 `D:\private\TestProj` 导出独立发布包至含空格/中文的隔离目录（如 `D:\private\TestProj 发布包`），关闭编辑器并隔离原工程/SDK 目录与环境变量后，在另一工作目录下**无 `--project` 参数**启动包内 `TinyPlayer.exe` 完成全量正反例验收。

### 4.2 验收场景清单

1. **独立正例**：用对应目标的 Runtime 发布包，关闭编辑器，把整个包复制到含空格和中文的新目录。让原工程、SDK、编辑器和构建目录不可访问，清除 SDK 环境变量及相关库搜索路径，从另一工作目录无参数启动。确认读取包内 cfg 的非默认窗口配置和渲染器，加载包内插件、只读 Bundle 和指定场景；验证相机首帧、材质与纹理、Shader 别名和业务脚本可观察行为。运行不生成工程 `.meta` 或依赖可写的包目录。
2. **失败逐项验证**：分别移除或损坏 cfg、引导插件、渲染插件、业务库及其依赖、`bundle.manifest`、场景数据、必需 Shader；再试非法 UUID、错误类型、越界路径和无可用相机。均应报告具体阶段并失败退出，不出现空白成功窗口、不搜索工程、不遗留挂载。
3. **开发回归**：显式传有效 `--project` 仍按工程配置、Runtime 业务库和三个 MetaFS 根加载；传空值、缺值或无效工程不静默使用发布包。此项通过不能替代独立正例。
4. **交接**：为通过上述测试的宿主版本、目标、架构和渲染后端记录可发布能力。ED-20 仅对匹配的宿主开放独立 Build / Build And Run，使用本契约的相同目录和配置。仅能启动进程、BundleBuilder 返回成功或编辑器所在机器上 F5 可运行均不算发布验收。
