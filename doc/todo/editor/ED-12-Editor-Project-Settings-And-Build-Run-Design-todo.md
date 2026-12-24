# ED-12 设计与实现计划：Project Settings 窗口与 Build & Run 发布打包闭环

> **对应任务**：`ED-12`（`T5` 未覆盖的 P1 发布闭环缺口）  
> **前置依赖**：
> - `ED-00`（`doc/todo/platform/Platform-Desktop-Shell-And-FileDialog-Interface-Design-todo.md`：`T3D_FILE_DIALOG.openFolder()`、`T3D_DESKTOP_SHELL.launchDetached()`、`Dir::getAppExecutablePath()`）
> - `ED-05`（`UIConsoleWindow` 实时输出构建与打包日志）  
> **覆盖缺失菜单项**：
> - `File -> Save Project`（`ID_MENU_ITEM_SAVE_PROJECT`）
> - `File -> Build Settings...`（`ID_MENU_ITEM_BUILD_SETTINGS`，`Ctrl+Shift+B`）
> - `File -> Build And Run`（`ID_MENU_ITEM_BUILD_AND_RUN`，`Ctrl+B`）
> - `Edit -> Project Settings...`（`ID_MENU_ITEM_PROJECT_SETTINGS`）  
> **涉及模块**：`source/Editor/TinyEditor/`（复用引擎已有 `ProjectSettings`、`RenderSettings`、`CppBuildSystem` Runtime、`BundleBuilder` 与 `TinyPlayer`）  
> **预估工作量**：4.0 人日  
> **文档状态**：待实施

---

## 1. 现状分析与发布底座核验

Tiny3D 的**整个发布工具链底层已经完备**，唯独缺编辑器里的图形化入口与串接编排：

1. **配置数据层已就绪**：
   - `ProjectSettings`（`source/Editor/TinyEditor/ProjectSettings.h`）：已包含 `StartupSceneUUID`、`GamePluginName`、`CppSourceRelativePath`，以及同时写出给 `TinyPlayer` 读取的 `saveGameSettings()`（`Game.tasset`）；
   - `RenderSettings`（`source/Core/Include/Kernel/T3DSettings.h:40-88`）：已完整反射 `fullscreen`、`resizable`、`width`、`height`、`title`、`vsync`、`renderer`、`maxShaderLOD`、`enableDynamicBatch`、`defaultTransparentMode`、`useReversedZ`。
2. **业务 C++ Runtime 编译已就绪**：
   - `CppBuildSystem`（`PlayModeController::validateRuntimeBuild()` 已验证）已完整支持构建 `CppBuildSystem::Variant::kRuntime` 无编辑器依赖的发布版业务动态库。
3. **资产打包工具已就绪**：
   - `BundleBuilder`（`source/Tools/BundleBuilder/Source/T3DBundleBuilderApp.cpp:55-75`）真实 CLI：
     ```bash
     bundlebuilder --assets <Project/Assets> --assets <Project/Temp/Shaders> \
                   --out <OutDir/Data> \
                   [--keep-languages hlsl,glsl,spirv,msl] \
                   [--binary] [--verify]
     ```
4. **独立 Runtime 宿主已就绪**：
   - `TinyPlayer`（`source/Player/PlayerApp.h`）：开发期支持 `--project <dir>`，导出发布后直接读取同目录 `Tiny3D.cfg` 与 `Data/` Bundle 运行。

---

## 2. `Edit -> Project Settings...` 与 `File -> Save Project` 设计

### 2.1 新增窗口 `UIProjectSettingsWindow`（`source/Editor/TinyEditor/UIProjectSettingsWindow.h/.cpp`）
参考现有的 `UIPreferencesWindow`（左右分栏布局：左侧分类树 + 右侧表单），支持工程级配置可视化编辑：

| 左侧分类 | 可编辑项 | 底层落盘目标 |
|----------|----------|--------------|
| **General / Player** | • **Startup Scene**（资产选择器槽，支持拖入 `.tscene` 或下拉挑选工程内全部场景，写入 `ProjectSettings::StartupSceneUUID`）<br/>• **Product / Window Title**（`RenderSettings::title`）<br/>• **Game Plugin Name**（`ProjectSettings::GamePluginName`）<br/>• **C++ Source Path**（只读或可配 `CppSourceRelativePath`） | `ProjectSettings/ProjectSettings.tasset` + `Game.tasset` + 导出模板 `Tiny3D.cfg` |
| **Graphics / Quality** | • **Default Renderer**（下拉：`Direct3D11` / `OpenGL4` / `Vulkan` / `Metal`，写入 `RenderSettings::renderer`）<br/>• **Max Shader LOD / Graphics Tier**（与 `Edit -> Graphics Tier` 双向同步）<br/>• **Enable Dynamic Batching**（`enableDynamicBatch`，勾选时实时同步当前渲染管线）<br/>• **Default Transparent Mode**（`kSortedAlpha` / `kOIT` 等）<br/>• **Use Reversed-Z**（`useReversedZ`） | 工程级 `ProjectSettings/RenderSettings.tasset`（导出时合并入 `Tiny3D.cfg`） |
| **Window / Resolution** | • **Default Width / Height**（`1280x720` / `1920x1080` 等）<br/>• **Fullscreen / Resizable / VSync** | 同上 |

### 2.2 菜单项接线
- **`Edit -> Project Settings...`**（`ID_MENU_ITEM_PROJECT_SETTINGS`）：
  - 启用条件：`PROJECT_MGR.isProjectOpened()`；
  - 回调：打开并聚焦 `UIProjectSettingsWindow`（若已打开则置顶）。
- **`File -> Save Project`**（`ID_MENU_ITEM_SAVE_PROJECT`）：
  - 启用条件：`PROJECT_MGR.isProjectOpened() && !PLAY_MODE_CTRL.isPlaying()`；
  - 回调：一次性保存工程级所有非场景配置（`ProjectSettings::save()` + `saveGameSettings()` + `RenderSettings` + 工程内已修改但未保存的脏材质资产），并清除工程设置脏标记。

---

## 3. `File -> Build Settings...` 与 `File -> Build And Run` 设计

### 3.1 新增发布配置结构 `BuildProfile`（存入 `ProjectSettings` 或 `ProjectSettings/BuildSettings.tasset`）

```cpp
enum class BuildTargetPlatform : uint8_t
{
    kCurrentDesktop, ///< 当前宿主桌面平台（Windows x64 / macOS Universal / Linux x64）
};

TSTRUCT()
struct BuildProfile
{
    TPROPERTY() BuildTargetPlatform targetPlatform {BuildTargetPlatform::kCurrentDesktop};
    TPROPERTY() String              outputDir      {};           ///< 上次导出目录（UTF-8）
    TPROPERTY() TArray<String>      shaderLanguages{"hlsl", "glsl"}; ///< 传给 bundlebuilder --keep-languages
    TPROPERTY() bool                binaryFormat   {true};       ///< 传给 bundlebuilder --binary (T3DB)
    TPROPERTY() bool                verifyBinary   {false};      ///< 传给 bundlebuilder --verify
    TPROPERTY() bool                developmentBuild{false};     ///< Debug/Release 业务插件选择
    TPROPERTY() bool                compileAllShaders{true};     ///< 打包前强制全量编齐所有目标后端 Shader
};
```

### 3.2 `UIBuildSettingsWindow` 界面设计（`File -> Build Settings...`, `Ctrl+Shift+B`）
- **Startup & Included Scenes 区**：清晰显示当前启动场景（若未设置或已失效则以红字警示并提供 `[Use Current Scene]` 一键设为启动场景按钮）；
- **Target & Options 区**：
  - 目标平台展示（当前桌面平台）
  - 保留着色器语言多选框（`HLSL` / `GLSL` / `SPIR-V` / `MSL` / `ESSL`，至少勾选与 `RenderSettings::renderer` 对应的语言，自动防呆校验！）
  - `Binary Asset Format (T3DB)`、`Verify Binary Round-Trip`、`Development Build` 开关
  - 输出目录输入框 + `[Browse...]`（调用 `ED-00` 的 `T3D_FILE_DIALOG.openFolder()`）
- **底部操作栏**：
  - `[Build]`：执行完整导出，成功后弹出结果摘要并提供 `[Reveal Output Folder]`（调用 `T3D_DESKTOP_SHELL.revealInFileManager(outputDir)`）；
  - `[Build And Run]`：导出成功后自动拉起独立 `TinyPlayer` 运行！

### 3.3 后台发布编排器：`ProjectBuildPipeline`（5 阶段状态机）

文件：`source/Editor/TinyEditor/Build/ProjectBuildPipeline.h` / `.cpp`（`Singleton`，由 `EditorApp` 启停）

点击 `Build` 或 `Build And Run` 时，严格按以下 5 步在后台线程推进，配合 `ImProgressDialog` 展示实时阶段与进度，全部日志实时流向 `Console`：

```
[Phase 1: 前置校验 & 保存] (主线程)
   • 若当前场景有未保存修改 → 提示先保存（或自动保存当前场景与 ProjectSettings + Game.tasset）
   • 校验 StartupSceneUUID 有效、输出目录合法（禁止选在工程 Assets/ 目录内部防止递归自打包！）

[Phase 2: 编译 Runtime 变体业务 C++ 插件] (后台，复用 CppBuildSystem::Variant::kRuntime)
   • 若工程存在 Assets/Source，编译无编辑器依赖的 Runtime 游戏插件动态库
   • 失败立即中止并定位日志到 Console

[Phase 3: 编译目标后端 Shader] (后台，按 shaderLanguages 调用 scc)
   • 确保工程 Assets/ 中所有 .shader 均编译到 Temp/Shaders/ 且包含所选 --keep-languages 变体

[Phase 4: 调用 BundleBuilder 打包资产] (后台)
   • 通过 Dir::getAppExecutablePath("bundlebuilder") 解析工具路径（零平台宏）
   • 组装参数：--assets <Assets> --assets <Temp/Shaders> --assets <Temp/Builtin> --out <OutDir/Data>
              --keep-languages <csv> [--binary] [--verify]

[Phase 5: 组装独立可分发目录 & 可选启动] (后台 → 主线程收尾)
   • 拷贝 TinyPlayer 可执行文件 + 所需引擎核心动态库与所选渲染插件到 <OutDir>
   • 拷贝 Phase 2 产物 Runtime 业务动态库与 ProjectSettings/Game.tasset
   • 根据 ProjectSettings + RenderSettings 生成独立的 <OutDir>/Tiny3D.cfg
   • 若为 Build And Run → 主线程调用 T3D_DESKTOP_SHELL.launchDetached(
       Dir::getExecutablePath(outDir, "TinyPlayer"), {}, outDir) 独立拉起运行！
```

### 3.4 `File -> Build And Run`（`ID_MENU_ITEM_BUILD_AND_RUN`, `Ctrl+B`）快捷行为
- 启用条件：`PROJECT_MGR.isProjectOpened() && !PLAY_MODE_CTRL.isPlaying() && !PLAY_MODE_CTRL.isBuildInFlight() && !BUILD_PIPELINE.isRunning()`；
- 若 `BuildProfile::outputDir` 尚未配置或目录不存在：自动先弹出 `T3D_FILE_DIALOG.openFolder()` 让用户选定一次输出目录并记住；
- 已配置输出目录时：直接按上次配置一键触发 5 阶段打包并启动 `TinyPlayer`！

---

## 4. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Editor/TinyEditor/ProjectSettings.h` / `.cpp` | 修改 | 扩展 `BuildProfile` 与工程级 `RenderSettings` 持久化 |
| `source/Editor/TinyEditor/UIProjectSettingsWindow.h` / `.cpp` | 新增 | `Edit -> Project Settings...` 窗口 |
| `source/Editor/TinyEditor/UIBuildSettingsWindow.h` / `.cpp` | 新增 | `File -> Build Settings...` 窗口 |
| `source/Editor/TinyEditor/Build/ProjectBuildPipeline.h` / `.cpp` | 新增 | 5 阶段后台发布编排器（Runtime C++ + Shader + `BundleBuilder` + `TinyPlayer` 组装与脱离启动） |
| `source/Editor/TinyEditor/UIMainWindow.h` / `.cpp` | 修改 | 接通 `Project Settings...`、`Save Project`、`Build Settings...`、`Build And Run` |
| `source/Editor/TinyEditor/EditorApp.h` / `.cpp` & `CMakeLists.txt` | 修改 | 管理 `ProjectBuildPipeline` 生命周期与新文件编译 |

---

## 5. 验收测试清单

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | 打开 `Edit -> Project Settings...`，修改启动场景、窗口分辨率与 `Enable Dynamic Batching`，点击 `File -> Save Project` | `ProjectSettings.tasset`、`Game.tasset` 及渲染配置正确落盘，重启编辑器后配置保持不变 |
| **V2** | 打开 `File -> Build Settings...`，勾选 `Binary (T3DB)` + `Verify`，选择桌面导出目录并点击 `Build` | 进度弹窗依次跑完 5 阶段，输出目录生成完整的 `TinyPlayer` + 动态库 + `Tiny3D.cfg` + `Data/` 二进制资产包 |
| **V3** | 点击 `File -> Build And Run`（或按 `Ctrl+B`） | 打包完成后自动独立拉起 `TinyPlayer` 窗口并正常加载启动场景与业务 C++ 脚本；关闭编辑器后 `TinyPlayer` 仍独立运行不受影响 |
| **V4** | 业务 C++ 代码误用 `#ifdef T3D_EDITOR` 编辑器专有符号时点击 `Build` | Phase 2 准确拦截报错并在 Console 高亮显示编译错误，不产出残缺包 |
| **V5** | 故意将输出目录选在工程 `Assets/` 目录内部 | Phase 1 立即拦截弹窗警告，防止无限递归打包 |
