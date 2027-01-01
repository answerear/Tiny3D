# ED-21 设计与实现计划：Window 布局管理、Preferences 完善与工程切换

> **对应任务**：`ED-21`（P2 编辑器日常体验打磨）
>
> **前置依赖**：
> - `ED-00`（`doc/todo/platform/Platform-Desktop-Shell-And-FileDialog-Interface-Design-todo.md`：`Process::startDetached`、`T3D_FILE_DIALOG.openFolder`、`Dir::getAppExecutablePath`）
> - ED-01 统一命令与面板焦点；ED-12 Scene 相机设置；ED-11 场景守卫适配 ED-10 `EditorDocumentManager`；ED-17 `EditorTaskManager` 协调互斥、取消与退出。
>
> **覆盖缺失菜单项**：
> - `Window -> Layouts -> Reset All Layouts`（`ID_MENU_ITEM_RESET_ALL_LAYOUTS`）+ 自定义布局保存/切换/删除
> - `Window -> Next Window`（`ID_MENU_ITEM_NEXT_WINDOW`）& `Window -> Previous Window`（`ID_MENU_ITEM_PREV_WINDOW`）
> - `File -> New Project...`（`ID_MENU_ITEM_NEW_PROJECT`）& `File -> Open Project...`（`ID_MENU_ITEM_OPEN_PROJECT`）
> - `Edit -> Preferences...` 面板功能扩充（界面语言切换、字体/UI 缩放、Scene 相机速度、默认渲染后端）
>
> **涉及模块**：`source/Editor/TinyEditor/`、`source/Editor/TinyLauncher/` 和两端 IPC 协议；平台能力由 ED-00 提供，不引入 OS 分支。
>
> **工作量**：原估 2.0 人日，新增跨进程握手、失败恢复与两端联调需另行估算。
>
> **文档状态**：待实施

---

## 1. 现状分析与源码核验

1. **布局已有默认数据，首次加载未启用**：
   - `TinyEditorInitData.cpp` 的 `kTinyEditorInitData` 含六个当前面板和历史窗口、DockSpace 记录。沿用前要核对当前 `DockSpaceOverViewport` 和 `UIDockingWindow::onGUIBegin()` 使用的实际窗口名，清除过时条目。`Wide` 是拟新增预设。
   - `EditorApp::createImGuiEnv()` 在创建上下文后设置 `mIniPath = <应用目录>/TinyEditorGUI.ini`、`io.IniFilename = mIniPath.c_str()`；默认布局分支仍被注释，注释中 `iniPath` 也不是成员名。`engineUpdate()` 内依次执行 `mNetworkMgr->poll()`、`mImGuiImpl->update()`、`ImGui::NewFrame()`、`DockSpaceOverViewport` 和窗口更新，最后 `EndFrame()`；`Render()` 在 `enginePreRender()`。
2. **`Preferences` 存在硬编码限制**：
   - `source/Editor/TinyEditor/EditorApp.cpp:483-484` 硬编码加载 `lang-zh-hans.txt`（英文包 `lang-en-us.txt` 被注释掉），且 `EditorSettings`（`source/Editor/TinyEditor/EditorSettings.h`）目前仅有 4 个字段（`externalEditorPath`、`externalEditorName`、`themeId`、`playModeTint`）；
   - `EditorApp::startup()` 的顺序是 `createEngine` → `createLanguageMgr` → `readEditorSettings` → 刷新 RHI → `createImGuiEnv`。`createEngine()` 注册 D3D11、GL4 等插件但当前固定选择 `RHIRenderer::DIRECT3D11`；偏好文件 `<Cache>/Settings.dat` 依赖引擎序列化服务，不能把读取函数直接移到引擎初始化前。
   - `EditorApp.cpp:558-563` 只加载 16px / 20px，默认 20px；`ImSearchInputText` 还显式取 16px。`UIPreferencesWindow` 已有 General 的主题、Play 染色和 External Tools，须保留。
3. **工程切换断点**：
   - `UIMainWindow.cpp` 的 New / Open Project、Reset、Next / Previous 仍禁用；Preferences 已有处理器。`EditorApp::parseCommandLine()` 接收 `-p <父目录> -n <工程名> -o`（打开）或 `-c`（新建），`ProjectManager::openProject` 自己拼接父目录和名称。`TinyLauncher/LocalProjectsView.cpp:616-638` 仍硬编码 `TinyEditor.exe` 并拼命令串。
   - `LauncherApp::startup()` 检测到已有实例时唤醒它，**目前不支持 `--new-project`**。编辑器的 `NetworkManager` 连接 Launcher 的 `127.0.0.1:5327`；`EditorApp::startup()` 在创建主窗口之前就上报 `createProject` / `openProject`。现有应答只更新发送方状态，不是旧编辑器可用的目标就绪握手。

**统一命令**：按 ED-01 方式 A，原菜单 ID 只标识控件。菜单、快捷键及其他入口按 `ImCommandID` 和上下文调用 `canExecute/execute`。Preferences 和面板显隐保留已有业务处理器，分别由 `ID_CMD_EDIT_PREFERENCES` 和各面板的 `ID_CMD_WINDOW_*` 调用，Console 与 ED-07 共用 `ID_CMD_WINDOW_CONSOLE`。

- Reset、Save、Delete、切换布局分别关联 `ID_CMD_LAYOUT_RESET`、`ID_CMD_LAYOUT_SAVE`、`ID_CMD_LAYOUT_DELETE`、`ID_CMD_LAYOUT_APPLY`。动态布局叶子项共用切换命令，捕获并复核稳定布局键，不以菜单 ID 或下标定位。
- Next / Previous Window 关联 `ID_CMD_WINDOW_NEXT` / `ID_CMD_WINDOW_PREV`；New / Open Project 关联 `ID_CMD_FILE_NEW_PROJECT` / `ID_CMD_FILE_OPEN_PROJECT`。

---

## 2. 逐项功能实现指导

### 2.1 `Window -> Layouts` 布局管理系统（`EditorLayoutManager`）

新建 `source/Editor/TinyEditor/EditorLayoutManager.h` / `.cpp`，由 `EditorApp` 持有，在 ImGui 上下文销毁前停止处理请求，启动失败清理也走同一逻辑：

#### 1) 布局目录约定
- 所有自定义布局 `.ini` 文件统一存放在 `Dir::getCachePath() + sep + "Layouts"`（复用 `T3DPlatform` 已有的用户本机缓存目录，不污染工程目录）；
- 内置两套开箱即用预设：`Default`（源自 `kTinyEditorInitData`）与 `Wide`（大视口宽屏预设）。

#### 2) 首次加载与运行时应用
1. **启动**：在 `EditorApp::createImGuiEnv()` 创建上下文、启用 Docking、设置 `io.IniFilename` 后检查 `mIniPath`。有效配置按 ImGui 首帧读取机制加载一次；缺失、空或损坏则备份异常文件并 `LoadIniSettingsFromMemory(kTinyEditorInitData)`。本仓库 ImGui 加载函数已设置 `SettingsLoaded`，不手改上下文标志。此时主窗口尚未创建，面板可见性留到主窗口创建后的首帧前恢复。应用目录不可写时明确切至可写缓存路径并保持 `mIniPath` 字符串生命周期。
2. **运行时**：命令回调只提交带参数副本的 `mPendingLayoutAction`，在下一次 `EditorApp::engineUpdate()` 的 `mImGuiImpl->update()` 后、`ImGui::NewFrame()` **之前**统一执行。不得在当前 Dock 树遍历、`EndFrame()` 到 `Render()` 之间或渲染回调里重载。只在上下文和主窗口均有效时处理，切换工程或销毁时取消未执行请求。
3. **重置与切换**：先校验文件大小、格式版本、面板和 Docking 数据，保存旧布局、显示状态及焦点快照，再清理旧设置并从内存加载。`ImGui::ClearIniSettings()` 属 `imgui_internal.h`，只在版本适配层封装；加载 API 没有成功返回值，应用后复核，失败恢复快照并提示。Reset 使 Scene / Game / Hierarchy / Inspector / Project / Console 全部 `setVisible(true)`，不删除用户预设；切换恢复该布局的显示状态。离屏窗口移回现有显示器，下一帧布局稳定后再持久化有效结果。
4. **保存与删除**：`Save Layout...` 输入如 `Shader Debug`，禁止空名、路径穿越、非法字符及覆盖 `Default` / `Wide`，同名先确认。复制 `SaveIniSettingsToMemory` 的结果，另存面板可见性、版本等信息（ImGui ini 不负责 `mVisible`）；临时文件写完校验后替换，失败保留旧版。刷新 `Window -> Layouts` 列表；`Delete Layout...` 只允许确认删除自定义项，删除当前预设先成功切回默认。活动 ini 与预设分开，自动保存不得改写预设。

---

### 2.2 `Window -> Next Window`（`ID_MENU_ITEM_NEXT_WINDOW`）& `Previous Window`（`ID_MENU_ITEM_PREV_WINDOW`）
- **实现**：在 `UIMainWindow` 中按固定顺序维护当前打开的 Docking 面板列表（`Scene -> Game -> Hierarchy -> Inspector -> Project -> Console`）：
  - 使用 ED-01 修复后的真实面板焦点（子控件归属父面板），跳过隐藏、已销毁窗口；菜单临时聚焦时使用进入菜单前的面板。无可见面板时禁用，无匹配焦点时正向首项、反向末项，只有一个面板时直接聚焦它；
  - `Next Window` 切至 `(idx + 1) % visiblePanels.size()`，`Previous Window` 切至 `(idx + N - 1) % visiblePanels.size()`；
  - 使用 `UIDockingWindow::onGUIBegin()` 传给 `Begin` 的 `target->getName().c_str()` 调用 `ImGui::SetWindowFocus`，必要时待目标首次 `Begin` 时请求焦点，让对应 Dock 标签前置；
  - 菜单已标 `Ctrl+Tab` / `Ctrl+Shift+Tab`。仓库 ImGui 默认也处理这两个键，ED-01 接管时在版本适配层停用冲突的 `ConfigNavWindowingKeyNext/Prev` 路由，确保一次按键只切换一次；文本输入、模态及游戏键盘捕获期间遵循 ED-01 禁用策略。

---

### 2.3 `Edit -> Preferences...` 面板扩充（`EditorSettings` + `UIPreferencesWindow`）

在 `source/Editor/TinyEditor/EditorSettings.h` 中扩展反射字段（向后兼容旧配置文件，新增字段带合理默认值）：

```cpp
TSTRUCT()
struct EditorSettings
{
    // --- 已有字段 ---
    TPROPERTY() String    externalEditorPath {};
    TPROPERTY() String    externalEditorName {};
    TPROPERTY() int32_t   themeId            {0};
    TPROPERTY() ColorRGBA playModeTint       {0.80f, 0.80f, 0.80f, 1.00f};

    // --- ED-21 新增字段 ---
    /// 界面语言代码："zh-hans" | "en-us"
    TPROPERTY() String    language           {"zh-hans"};

    /// 16 / 20 已预载；14 / 18 / 24 需在启动时额外加载
    TPROPERTY() int32_t   fontSize           {20};

    /// Scene 视口相机默认飞行速度（联动 ED-12 SceneCameraController）
    TPROPERTY() float     sceneCameraSpeed   {5.0f};

    /// Scene 视口鼠标灵敏度
    TPROPERTY() float     sceneCameraSensitivity {0.2f};

    TPROPERTY() bool      invertMouseY       {false};
    TPROPERTY() bool      gridVisibleByDefault {true};

    /// 空值沿用可用的默认后端；仅接受当前构建支持的渲染器
    TPROPERTY() String    preferredRenderer  {};
};
```

在 `UIPreferencesWindow` 中补充对应 UI 项与即时/重启反馈：
1. **General 页**：
   - **Language**（简体中文 / English）：在 `createEngine()` 成功后先 `readEditorSettings()` 再 `createLanguageMgr()`，按白名单选择语言包，缺失则回退可用默认包并提示。保存后明确提示重启生效；若实现即时切换，必须在帧外同时重建菜单与缓存标签，不得重复注册命令。
   - **Editor Font Size**（14 / 16 / 18 / 20 / 24）：已加载的有效字体下一帧前切换 `io.FontDefault`；未加载字号提示重启，在字体纹理建立前补载。保留搜索控件等显式字号，校验空字体和回退；UI 缩放按基准样式重算尺寸，禁止连续乘算累计放大。
   - **Preferred Renderer**：只列出当前构建有插件且与 ImGui 后端兼容的项。`EditorSettings` 保存选择，同时原子生成引擎启动前可读的最小本机引导记录；`createEngine()` 在 `mEngine->init()` 前校验并映射至 `settings.renderSettings.renderer`，不依靠启动后反序列化更改已创建的 RHI。失效值回退可用默认项并提示；写入失败明确告知未应用，禁止声称只写 `Tiny3D.cfg` 即生效。
2. **Scene View 页（新增左侧分类）**：
   - **Fly Speed**、**Mouse Sensitivity** 校验范围后与 **Invert Mouse Y** 同步 ED-12 相机控制器；**Grid Visible by Default** 应用于新视图，不覆盖已有视图的手动开关。
3. **External Tools 页**：保留既有 VS 探测与 IDE 选择器，底层浏览按钮改用 `ED-00` 的 `T3D_FILE_DIALOG.openFile`。

---

### 2.4 `File -> New Project...`（`ID_MENU_ITEM_NEW_PROJECT`）与 `File -> Open Project...`（`ID_MENU_ITEM_OPEN_PROJECT`）

采用新进程接手，保留当前工程直到就绪确认。以下请求关联与回执均为**待扩展**的应用层协议，不能用现有 Launcher 应答代替。

1. **入口和守卫**。Play、已有切换或冲突任务期间禁用。Open 通过 ED-00 `T3D_FILE_DIALOG.openFolder()` 选择工程根，校验实际目录、`Assets/`、`ProjectSettings/ProjectSettings.tasset`；取消、无效目录或同一工程不发起切换。New 委托 Launcher 选模板、父目录与工程名，禁止覆盖现有目录。启动切换前经 ED-10 统一处理全部未保存文档，ED-11 `guardUnsavedScene` 只作适配；取消或任一保存失败立即停止。“放弃”只授权最终关闭，等待期间保留旧内容与 Undo。
2. **登记与启动**。原实例先登记唯一请求 ID、来源实例、工程代次、文档版本和超时，再发起请求。New 通过 ED-00 `Process::startDetached(Dir::getAppExecutablePath("TinyLauncher"), {}, Dir::getAppPath())` 启动或唤起 Launcher，连接后通过新增 IPC 请求进入新建向导；向导确认后把规范目标回传并绑定请求，再拉起编辑器。未实现该协议时只可打开 Launcher 供用户手动新建，原实例不退出。Open 可请求 Launcher 中转或在通道就绪后直接启动新编辑器。
3. **参数契约**。将规范目标根拆成父目录 `parent` 与末级工程名 `name`，保留空格、中文和点号，不能把整个工程目录传给 `-p`。使用 `Process::startDetached(Dir::getAppExecutablePath("TinyEditor"), {"-p", parent, "-n", name, "-o"}, Dir::getAppPath())`，新建仅将末项换成 `"-c"`；Launcher 的 `startTinyEditor` 也改用参数数组。例：打开 `D:/Work Dir/Demo.1` 时 `-p` 值为 `D:/Work Dir`，`-n` 值为 `Demo.1`。不用 `--project`，不手工拼命令行。为关联回执，由启动方预分配新实例 ID，并同步扩展 `parseCommandLine` 和启动参数传递请求 ID、新实例 ID，或由等价 IPC 握手传递；这些字段不是现有解析器能力。
4. **等待就绪**。`Process::startDetached` 成功、进程出现、TCP 连接、心跳、Launcher 确认以及原 `MSGID_CREATE_PROJECT` / `MSGID_OPEN_PROJECT` 应答均不算 Ready。新实例须完成目标工程、启动场景和主窗口初始化后回送 `Ready(请求 ID, 规范目标工程, 新实例 ID)`，启动失败尽可能返回带原因的失败回执。Launcher 维护来源实例路由并转发，旧实例在 `engineUpdate()` 轮询中非阻塞处理，等待时当前工程仍可用。两实例共存时协调 `Settings.dat` 和活动 ini 的写入权，旧实例退出不得用旧快照覆盖新实例设置。
5. **提交或取消**。只接受当前请求、目标、预期新实例及来源工程代次全部匹配的一次 Ready。重查等待期间的编辑和任务变化，有新修改重新守卫；ED-17 确认任务可安全收尾后才允许走正常 `EditorApp::shutdown()` 清理。统一关闭路径，改掉现有 `exitApp()` 保存未检查结果即设 `mExitApp` 的分支，不重复弹窗、不提前调用 `closeProject()` 或重复执行 PlayMode 生命周期。
6. **失败保留原工程**。启动失败、向导取消、加载失败、协议不支持、断连、超时或最终关闭被拒绝均结束本次等待并提示，保留旧窗口、文档、选择、任务上下文与 Undo；失配回执不提交，重复和迟到回执忽略。允许重试，新请求使用新 ID；独立启动的进程不按受控任务强制终止。未能建立握手时不得自动退出。

---

## 3. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Editor/TinyEditor/EditorLayoutManager.h` / `.cpp` | 新增 | 布局重置/保存/切换/删除管理（在 `ImGui::NewFrame()` 前安全应用） |
| `source/Editor/TinyEditor/EditorSettings.h`、本机引导配置 | 修改 / 新增 | 偏好字段、旧配置迁移、启动前渲染器选择 |
| `source/Editor/TinyEditor/UIPreferencesWindow.h` / `.cpp` | 修改 | 扩充 General / Scene View 设置项 |
| `source/Editor/TinyEditor/EditorApp.h` / `.cpp`、`TinyEditorInitData.cpp` | 修改 | 启动顺序、布局预设和帧前应用、启动参数、就绪及关闭守卫 |
| `source/Editor/TinyEditor/UIMainWindow.h` / `.cpp` | 修改 | 接通 `Window -> Layouts`、`Next/Previous Window`、`File -> New/Open Project` |
| `TinyLauncher/LauncherApp.cpp`、`LocalProjectsView.cpp`、两端 `NetworkManager` 与协议定义 | 修改 | 唤起、新建向导请求、参数数组、请求关联与就绪/失败中转 |
| `source/Editor/TinyEditor/CMakeLists.txt` 与生成流程 | 核查 | 根目录 `.h/.cpp` 已由 `set_project_files` 收集；重新配置并更新反射、协议生成物，新增子目录才补收集规则 |

---

## 4. 验收测试清单

### 4.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 实机与双工程切换验证）

1. **自动化单测（`XXTests`）**：
   - 新增无头单测目标 `EditorLayoutAndPrefsTests`（置于 `source/Tests/EditorLayoutAndPrefs/`），验证 `EditorLayoutManager` 名称合法性/预设保护/损坏 ini 回退、`EditorSettings` 旧配置迁移与 `preferredRenderer` 本机引导记录原子写入、以及 `-p <parent> -n <name> -o/-c`（含空格/中文/点号）命令行拆分与回执匹配规则；同步回归 `EditorUndoRedoTests` 与 `PlatformDesktopTests`：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target EditorLayoutAndPrefsTests EditorUndoRedoTests
     .\source\bin\Windows\Debug\EditorLayoutAndPrefsTests.exe
     .\source\bin\Windows\Debug\EditorUndoRedoTests.exe
     ```
2. **`D:\private\TestProj` 实机交互验证（V5–V8 需配第二工程）**：
   - 布局与偏好（V1–V4）可直接以 `D:\private\TestProj` 启动编辑器实测（建议备份本地布局/设置目录，以便测试 V2 首次无 ini 启动）；
   - `File -> New / Open Project` 切换验收（V5–V8）将 `D:\private\TestProj` 复制出一份含空格/中文/点号的第二工程（如 `D:\private\TestProj Switch.1`），从 `D:\private\TestProj` 发起跨工程切换并验证 Ready 握手与旧实例退出守卫：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj -o
     ```

### 4.2 验收场景矩阵

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | 故意把 6 个面板拖乱并关掉其中 2 个 → 点击 `Window -> Layouts -> Reset All Layouts` | 下一帧开始前安全重置为标准默认布局，6 个面板全部恢复显示，无 ImGui 断言报错 |
| **V2** | 首次无 ini 启动；将双屏布局保存为 `Shader Debug`，在 Default、Wide、自定义间切换再重启，尝试删除、非法名称、损坏文件及写入失败 | 首帧有默认布局；布局和面板显隐可恢复，预设不可覆盖删除；出错保留可用布局，断开副屏后仍能找回窗口 |
| **V3** | 读取旧偏好，切换中英文、16/20 和未加载字号、Scene 参数、渲染后端与 IDE | 预载字号下一帧生效；需重启的项目有提示，重启读取正确，缺失包、字体或插件有回退；主题、Play 染色与 IDE 选择不丢失 |
| **V4** | 菜单与 `Ctrl+Tab` / `Ctrl+Shift+Tab` 循环，包含子控件、隐藏面板、零或单面板、模态和输入框 | 正反向顺序、焦点及 Dock 标签正确，命令只执行一次，无越界或键盘抢占 |
| **V5** | New 测试 Launcher 未运行、已运行和旧协议；Open 测试含空格、点号和中文的工程目录 | 向导创建用 `-c`，打开用 `-o`，均传 `-p` 父目录与 `-n` 名称，目标根不重复拼接；旧协议只唤起，不自动退出 |
| **V6** | 测试取消、同工程、非法路径、未保存场景/Prefab 保存失败、任务冲突、等待期间继续编辑 | 不破坏原工程；保存失败不启动切换，等待中的新修改须再次守卫，取消后内容和 Undo 保留 |
| **V7** | 模拟启动成功但未就绪、加载或主窗口失败、断连、超时、错工程/错实例、旧请求迟到及重复回执 | 均不导致错误退出；失败可重试，过期回执不影响新请求，原工程可继续编辑 |
| **V8** | 目标加载、主窗口就绪后返回匹配 Ready | 确认文档与任务可关闭后旧实例只退出一次，正常排空 RHI、关闭工程与 IPC，新实例可用且偏好、布局无旧实例覆盖 |
