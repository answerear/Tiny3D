# ED-20 设计与实现计划：Project Settings 与独立发布

> 状态：待实施。工程设置、Runtime 编译检查和资产包验证可先独立完成；**可分发 Build 和 Build And Run 依赖 [TinyPlayer 独立模式](../player/TinyPlayer-Standalone-Bundle-todo.md) 实现并通过脱离工程验收**。`TinyPlayer --project <工程根>` 仅用于开发调试，不是发布或降级路径。

## 1. 现状与交付范围

- `source/Editor/TinyEditor/UIMainWindow.cpp` 的 Save Project、Build Settings、Build And Run、Project Settings 为禁用项；`Validate Runtime Build` 已接到 `PlayModeController::validateRuntimeBuild()`。`CppBuildSystem::Variant::kRuntime` 验证的是业务库能否构建，不能证明发布目录能独立运行。
- `ProjectSettings.h/.cpp` 已保存 `StartupSceneUUID`、`GamePluginName`、`CppSourceRelativePath`。`ProjectSettings::save()` 已调用 `saveGameSettings()`，但后者失败目前只告警。`ProjectManager::saveProject()` 当前处理已修改场景及相关 Prefab，不等于“保存工程配置”。
- `ProjectManager.cpp` 在 `Temp/builtin` 准备内置资源，将内置和工程 Shader 编译到 `Temp/shaders`。`compileShader` 按当前编辑器后端选择单个 `hlsl` 或 `glsl`，不保证发布语言齐全。`source/Tools/BundleBuilder/Source/T3DBundleBuilderApp.cpp` 支持多输入根和语言裁剪，不会补编译缺失语言，也不把 `Tiny3D.cfg` 写入包。
- `source/Player/PlayerApp.cpp::go()` 当前无条件注入开发用 `Settings`，不会读取旁边的 cfg。无 `--project` 时，`applicationDidFinishLaunching()` 第 168–181 行在插件名为空时报参数错误，否则返回 `T3D_ERR_NOT_IMPLEMENT`。不能以头文件注释、复制宿主或进程创建成功判定发布已打通。

首期仅开放已验证的当前桌面平台、架构及渲染插件组合。若宿主不支持独立模式，Build Settings 展示阻断原因，最多提供明确标为“仅验证 Runtime / 仅构建资产包”的操作，不生成宣称可运行的分发目录。

## 2. 命令、设置与脏文档

所有菜单、窗口按钮、工具栏及快捷键经 ED-01 `ImShortcutManager` 共享命令与启用条件。没有打开工程、正在播放、工程切换或存在冲突写任务时禁止相应写操作；即使从快捷键触发也必须重新校验。

按 ED-01 方式 A，Project Settings、Save Project、Build Settings、Build And Run 的菜单 ID 分别关联 `ID_CMD_EDIT_PROJECT_SETTINGS`、`ID_CMD_FILE_SAVE_PROJECT`、`ID_CMD_FILE_BUILD_SETTINGS`、`ID_CMD_FILE_BUILD_AND_RUN`。窗口内的 Build 使用独立 `ID_CMD_FILE_BUILD`，不能与打开设置窗口或构建后启动混用。

### 2.1 Edit → Project Settings（`ID_MENU_ITEM_PROJECT_SETTINGS`）

`UIProjectSettingsWindow` 采用分类表单，编辑工程级草稿，不直接将编辑器当前 `Agent` 的全部设置当作游戏配置。

- **General / Player**：选择工程内已保存的 `.tscene`，按 `.meta` 记录启动 UUID；提供 Use Current Scene，未命名场景先经 ED-11 另存。展示业务插件逻辑名与 C++ 源码相对路径；检查与实际构建目标一致，不能仅改字段就假设库名已变更。
- **Graphics / Quality**：按目标实际能力选择 `RenderSettings::renderer`，设置 `maxShaderLOD`、`enableDynamicBatch`、`defaultTransparentMode`、`useReversedZ`。Graphics Tier 与同一份草稿同步。区分预览可立即生效与下次启动生效的字段，标记后端能力限制。
- **Window**：配置 `title`、正数 `width` / `height`、`fullscreen`、`resizable`、`vsync`。按 `source/Core/Include/Kernel/T3DSettings.h` 的真实字段序列化，不为未被运行时采用的选项承诺生效。

### 2.2 File → Save Project（`ID_MENU_ITEM_SAVE_PROJECT`）

由 ED-10 `EditorDocumentManager` 管理工程设置、场景、Prefab 和资产的脏状态。Save Project 保存工程级设置文档；场景、Prefab、材质使用各自的保存命令和统一保存流程。拆清现有 `ProjectManager::saveProject()` 的场景职责并保留原调用方的保存保护，不能把旧函数直接接到新菜单，也不在这里遍历并强制写回所有材质。

1. 保存 `ProjectSettings/ProjectSettings.tasset` 并同步派生开发期 `ProjectSettings/Game.tasset`；修正 `saveGameSettings()` 失败的传播和回读校验，避免重复调用或部分成功即清脏。
2. 拟新增 `ProjectSettings/RenderSettings.tasset` 和 `ProjectSettings/BuildSettings.tasset`，为旧工程提供缺省值和版本迁移。临时路径与本机输出目录偏好不写入发布 cfg。所有设置保存失败均保留对应脏状态并提示具体文件。
3. 构建前另由 ED-10 列出影响快照的脏文档，确认保存或取消；按 ED-11 场景、ED-18 材质及各文档的保存规则处理。存在保存失败、未解决外部冲突、待提交导入设置时不得继续使用旧磁盘内容。

### 2.3 File → Build Settings / Build And Run

- `ID_MENU_ITEM_BUILD_SETTINGS`（`Ctrl+Shift+B`）打开 `UIBuildSettingsWindow`。`BuildProfile` 记录目标平台和架构、目标渲染后端集合、选用的 Runtime 配置、语言策略、二进制与校验选项。`--verify` 隐含 `--binary`。首期全量打包经过筛选的运行时资源，启动场景必须在内，不提供尚未实现依赖分析的场景剔除开关。
- 展示宿主版本及独立模式支持状态、必需插件、目标语言、输出目录和阻断项。通过 [ED-00](../platform/Platform-Desktop-Shell-And-FileDialog-Interface-Design-todo.md) 选择目录和显示导出结果；未配置目录时先选择，取消不创建任务。
- `ID_MENU_ITEM_BUILD_AND_RUN`（`Ctrl+B`）与 Build 共用同一管线，只增加成功后的独立启动动作。开发期运行工程应另设明确的调试入口，不能复用该命令冒充发布成功。

## 3. 发布管线与失败边界

拟新增 `source/Editor/TinyEditor/Build/ProjectBuildPipeline`，只负责构建计划和阶段依赖。ED-17 `EditorTaskManager` 统一管理互斥、进度、日志、超时、取消、收尾和工程代次，协调 Play、C++ 构建与 [ED-19 导入](ED-19-Editor-Asset-Import-And-Reimport-Pipeline-Design-todo.md)。主线程处理文档和 UI，工作线程仅操作快照、工具及暂存文件。`ImProgressDialog` 显示阶段和可取消状态，ED-07 Console 展示工具、工作目录、退出码与诊断。

受控的 CMake、构建器、`scc`、`bundlebuilder` 等统一走 ED-00 拟新增的 `Process::start(ProcessStartInfo)`，从参数生成开始使用独立 argv、显式工作目录、stdout/stderr 捕获与取消回收。用 `Dir::getAppExecutablePath` 等平台接口定位工具并检查存在性。迁移 `CppBuildSystem` 及 `ProjectManager` 的旧命令字符串调用，不另开等待线程或使用脱离启动执行工具。以下命令仅表示参数顺序，不是待拼接的 shell 字符串。

### 阶段 1：保存、校验和冻结输入

完成第 2 节保存检查。验证启动场景 UUID 非空、非 `UUID::INVALID`、唯一且对应可读 `.tscene`，业务插件名和源目录有效，宿主、目标插件、工具及运行库齐备。按真实路径拒绝输出与工程、输入根、SDK 或构建目录重叠，防止递归打包或替换原件；非空且不归本工具管理的目录不得直接清空。

冻结工程配置、资源及 `.meta` 清单、依赖摘要和工具版本，在输出同卷建立独立暂存目录。工程输入、工具中间结果和最终 `<AppRoot>` 分开，后续不读取随时变化的编辑器状态。提交前再次检查版本和会话。

### 阶段 2：构建 Runtime 业务插件

按 `CppSourceRelativePath` 定位工程，使用 `CppBuildSystem::Variant::kRuntime`；检查本次实际产物、逻辑库名、架构、构建配置、依赖及与 Runtime `T3DCore` 的兼容性。不得复制 Editor 变体、依赖 `T3DCoreEditor` 的库或上次构建遗留的旧 DLL。首期独立宿主要求业务插件，缺失即阻断。

### 阶段 3：按发布后端编译并验证 Shader

1. 从最终 `renderSettings.renderer` 及包内允许切换的后端推导必需语言，配置不得删掉必需项。按已验证能力映射，例如 Direct3D11 → `hlsl`、OpenGL4 → `glsl`、Vulkan → `spirv`、OpenGL ES → `essl`、macOS Metal → `msl_macos`。有语言枚举不代表有目标插件，无法部署或编译的组合直接报错。
2. 按 [ED-18](ED-18-Editor-Asset-Creation-And-Asset-Inspector-Design-todo.md) 和 ED-19 校验工程 `Assets` 及 `Temp/builtin` 下全部待发布 `.shader` 及其 `MetaShaderLab`。监控自动创建的 `shaderUUID` 可为 `UUID::INVALID`，须在冻结前由资产流程分配、持久化并回读；快照中仍无效、重复或与已有产物冲突则停止。不得在构建副本中临时换号。
3. 每个源以一个 CSV 参数执行 `scc <源> -t <csv> -o <本次暂存/Temp/shaders> -u <shaderUUID>`，例如 `-t hlsl,glsl,spirv`。本次产物与编辑器缓存隔离，不按语言多次覆盖同名输出。检查基名碰撞、退出码、`.tshader` 和 `.tshader.meta` 的 UUID、实际需要的 Pass/阶段/变体是否逐一包含全部必需语言；工具未写出配对元数据时需由资产流程按已验证 UUID 补齐后回读。
4. `T3DShaderCompiler.cpp` 要求 Metal 编译目标区分 `msl_macos` / `msl_ios`，不接受裸 `msl`；BundleBuilder 的保留语言名称则是 `msl`。分别生成编译 CSV 与保留 CSV，不能无条件复制同一字符串。裁剪前后都要检查真实语言覆盖，不能将 `--keep-languages` 当成编译开关。

### 阶段 4：打包和核验 Data/bundle

对快照中的 `Assets`、本次 `Temp/shaders`、`Temp/builtin` 使用重复的 `--assets` 参数。保留必要的 `.meta` 和 ShaderLab 条目以生成别名，过滤业务源码、编辑器专用文件、导入记录及无关缓存；拒绝跨根同路径不同内容、UUID 冲突和缺失必需元数据。

```text
bundlebuilder --assets <快照/Assets> --assets <本次暂存/Temp/shaders>
              --assets <快照/Temp/builtin> --out <暂存AppRoot/Data/bundle>
              --keep-languages <保留语言csv> [--binary] [--verify]
```

`BundleBuilderApp::scanDir` 未汇总每次子调用的错误，缺根或缺 `.meta` 也可能仅告警跳过。除退出码及校验报告外，必须解析 `Data/bundle/bundle.manifest`，与预期运行时清单比对，检查 UUID 文件可读、启动场景与依赖齐全、ShaderLab 逻辑 UUID 能重定向到编译 `shaderUUID`，并重新核验包内语言。二进制往返验证不替代独立启动测试。

### 阶段 5：组装、提交与可选启动

- 按 [Player 目录契约](../player/TinyPlayer-Standalone-Bundle-todo.md) 向暂存 `<AppRoot>` 部署 `TinyPlayer`、Runtime 核心库、引导用 `FileSystemArchive`、`BundleFSArchive`、目标渲染插件、所需编解码器/UI 插件、Runtime 业务库及传递依赖。校验架构、配置和包内解析路径。
- 在 `<AppRoot>/Tiny3D.cfg` 序列化完整的 `Settings` 并回读。写入目标 `renderSettings`、`pluginSettings.pluginPath = "."` 和引擎插件列表，设置 `gameSettings.startupSceneUUID`、`gamePluginName`、`bundlePath = "Data/bundle"`。业务插件由 Player 单独加载。cfg 在包外；不依赖 `Game.tasset`、SDK 路径或原工程。
- 全部检查通过后才切换版本目录，保留上一份成功输出直到切换和复核完成。失败或取消时停止派发、回收进程树并清理本次暂存；替换中延迟取消，切换失败恢复旧版。任何未完成或已取消的构建都不得启动 Player。
- Build 成功后可显示导出目录。Build And Run 再使用 ED-00 `Process::startDetached(完整Player路径, {}, AppRoot)`，**无 `--project` 参数**。这里只报告进程启动请求是否成功；启动失败单独报告并保留构建结果，不将创建进程视为场景已加载。发布验收需实际观察独立启动结果。

## 4. 接线和验收

`ProjectSettings`、`ProjectManager` 处理配置及保存边界；`UIProjectSettingsWindow`、`UIBuildSettingsWindow` 和 `UIMainWindow` 接入命令；`Build/ProjectBuildPipeline`、`CppBuildSystem` 接入 ED-17。`EditorApp` 与 `CMakeLists.txt` 管理生命周期和编译。独立模式实现归 `source/Player/` 前置任务，不在编辑器里模拟加载。

### 4.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 实机发布验证）

1. **自动化单测（`XXTests`）**：
   - 新增无头单测目标 `EditorBuildPipelineTests`（置于 `source/Tests/EditorBuildPipeline/`），覆盖 `BuildSettings`/`RenderSettings` 往返序列化、多后端语言映射（含 `msl_macos` vs `msl` 区分）、输出目录重叠拦截、`bundle.manifest` 完整性与语言覆盖校验及失败不覆盖旧输出目录；同步回归 `CoreObjectLifecycleTests`、`EditorTaskManagerTests` 与 `PlatformDesktopTests`：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target CoreObjectLifecycleTests EditorBuildPipelineTests
     .\source\bin\Windows\Debug\CoreObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\EditorBuildPipelineTests.exe
     ```
2. **`D:\private\TestProj` 实机交互与独立包验证**：
   - 复制 `D:\private\TestProj` 为 `D:\private\TestProj_Verify`（或使用 `D:\private\TestProj` 并在测毕还原 `ProjectSettings/`），启动编辑器执行 Project Settings / Save Project / Build Settings / Build And Run，将成品导出到**与工程及仓库目录不重叠**的独立目录（如 `D:\private\TestProj_Build`）：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj_Verify -o
     ```
   - 导出完成后，按第 5 项要求关闭编辑器、将 `D:\private\TestProj_Build` 搬迁到隔离路径（并移走/重命名副本工程目录），在非产物目录的工作目录下**无 `--project` 参数**启动 `TinyPlayer.exe` 完成独立包实机验收。

### 4.2 验收场景清单

1. 保存并重开工程，核对启动场景、渲染设置及 BuildProfile。模拟 `Game.tasset` 写失败、材质保存失败或取消场景另存，脏状态与日志准确，构建不继续。
2. 未实现独立模式的宿主只允许单项验证；Runtime 编译失败、插件架构不符、目标目录重叠或有未解决的导入冲突时不得产生新发布版本。
3. 编辑器运行在 D3D11，发布目标另需 GLSL。验证工程与内置 Shader 均用 `-t hlsl,glsl`，打包后仍含两种语言；删去任一变体、别名、元数据或启动场景文件，即便工具返回零也须失败。
4. 覆盖文本与 `--binary --verify` 两种构建，检查 `Tiny3D.cfg` 和 `Data/bundle/bundle.manifest` 的位置。注入中途取消、磁盘错误和目录切换失败，验证旧包完整、不残留进程、不误启动。
5. 从菜单和 `Ctrl+B` 分别运行，确认只在成功后无参数启动。关闭编辑器，移走原工程并隔离 SDK，搬迁导出目录，从其他工作目录重新启动。按 Player 前置文档逐项验证配置、业务行为、场景画面和缺件失败，不能用开发模式代测。
