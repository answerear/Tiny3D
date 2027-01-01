# ED-03 设计与实现计划：主菜单瘦身清理、已有菜单缺陷修复与 Help 菜单实现

> **对应任务**：`ED-03`（阶段 A 快速止血，建议作为整批编辑器改造的首个提交）  
> **前置依赖**：[ED-00 平台接口](../platform/Platform-Desktop-Shell-And-FileDialog-Interface-Design-todo.md)、[ED-01 统一命令与快捷键](ED-01-Editor-Shortcut-System-Design-todo.md)。
> **覆盖缺失菜单项**：
> - `Help -> About`（`ID_MENU_ITEM_ABOUT`）
> - `Help -> User Manual`（`ID_MENU_ITEM_USER_MANUAL`）
> - `Help -> API Document`（`ID_MENU_ITEM_API_DOCUMENT`）
> - 全量 27 个空 Popup 子菜单清理与纯 Unity 历史遗留项瘦身
> - 4 处已有菜单项逻辑/体验 Bug 修复 + 硬编码国际化与 ID 拼写治理  
> **涉及模块**：`source/Editor/TinyEditor/`（零 Core 改动；OS 跨平台打开能力由 `T3DPlatform` 的 `ED-00` 提供）  
> **预估工作量**：1.0 人日  
> **文档状态**：待实施

---

## 1. 背景与问题清单（源码核验）

根据 `doc/todo/editor/TinyEditor-Menu-Review-And-Capability-Gaps-todo.md` 的全量代码审计，当前主菜单栏存在三类影响第一印象与日常操作的基础缺陷：

1. **27 个悬停弹出空白黑框的空 Popup**（`source/Editor/TinyEditor/UIMainWindow.cpp`）：
   - `Component` 菜单下 17 个静态分类子菜单；
   - `Assets -> Create` 下 9 个空 Popup（`Visual Scripting`、`Shader`、`Testing`、`Playables`、`Text`、`Text Mesh Pro`、`Legacy`、`UI Toolkit`、`Search`）；
   - `Window -> Search` 1 个空 Popup。
2. **4 处已有可用菜单项存在启用条件或行为 Bug**：
   - `UIMainWindow.cpp:65-68`：`Prefab Variant`、`Select Prefab Root`、`Extract From Prefab` 与 `Prefab` 共用 `onMenuItemEnabledPrefabOps`，导致选中普通非 Prefab 物体时三项仍高亮可点；
   - `UIProjectWindow.cpp:661-675`：`onMenuItemEnabledCreateFolder` 未判断 `UIAssetNode::getAssetNode() != nullptr`，选中 `Favorites` 虚拟节点时 `Folder` 亮着但点击无效；`onMenuItemCreateFolder` 硬编码 `u8"新建文件夹"`，连续创建冲突；
   - `UIHierarchyWindow.cpp:545-621`：`Create Empty` 及 6 个 `3D Object` 项在未选中节点时被置灰，且选中物体时默认建成子物体（与 `Create Empty Child` 冲突）；
   - 多处文案硬编码英文未走 `STR(...)` 多语言表，多处 Widget ID 存在拼写错误。
3. **`Help` 顶级菜单 0% 可用**：
   - `About`、`User Manual`、`API Document` 三项全绑 `queryDisableDefault`，而仓库实际已经存在 `doc/api/Tiny3D-API.chm` 与完整的版本/渲染后端信息。

---

## 2. 逐项功能实现指导

### 2.0 清理菜单时的命令迁移规则

- 宿主向 `ImShortcutManager` 注册 `ID_CMD_HELP_ABOUT`、`ID_CMD_HELP_USER_MANUAL`、`ID_CMD_HELP_API_DOCUMENT`，稳定键分别为 `Help.About`、`Help.UserManual`、`Help.ApiDocument`，默认 `ImGuiKey_None`。三个 Help 叶子项通过 `ImMenuItemData::commandID` 显式关联，菜单与 ED-23 搜索共用 `canExecute/execute`，不再派发旧点击事件。
- 删除或重建菜单只改变展示关联。仅当行为本身下线时由注册者注销命令，保留仍由右键、工具栏、快捷键或搜索使用的行为。未实现占位项保持禁用且 `commandID` 为 `kNone`，隐藏功能不得从搜索或旧键位绕过。移除 `Window → Search` 空 Popup，保留 `Edit → Find` 和 `Edit → Search All...` 给 ED-23。
- 修正控件枚举拼写不改变 `ID_CMD_*` 或持久化 `commandKey`，不为旧拼写登记第二条命令。`ID_MENU_ITEM_PREV_WINDOW`、`ID_MENU_ITEM_DELETE_ASSET`、`ID_MENU_ITEM_RENAME_ASSET` 仍是控件 ID。所有执行回调先复核业务状态，不能假定总有 `ImWidget*`。

### 2.1 缺失菜单项：`Help -> About`（`ID_MENU_ITEM_ABOUT`）

#### 需求定义
点击 `Help -> About` 弹出非破坏性模态对话框（`UIAboutDialog` 或 `UIMainWindow` 内嵌模态弹窗），展示：
- 引擎与编辑器名称：`Tiny3D Engine / TinyEditor`
- 版本号与构建信息：版本号（取自 `T3D_VERSION_STRING` 或 `CMake` 宏）、编译日期/配置（Debug/Release）、目标架构（x64/ARM64）
- 当前活动 RHI 渲染后端名称（如 `Direct3D 11` / `OpenGL 4` / `Vulkan` / `Metal`，从 `T3D_AGENT.getActiveRenderer()->getName()` 读取）
- 版权与开源协议声明（MIT License，Answer Wong）及 GitHub 仓库链接按钮（点击用系统浏览器打开）
- `Copy System Info` 按钮（调用 `ImGui::SetClipboardText(...)` 复制版本 + OS + RHI 信息，方便提 Issue）与 `Close` 按钮。

#### 实现路径
1. **事件与启用绑定**（`source/Editor/TinyEditor/UIMainWindow.cpp`）：
   - `ID_MENU_ITEM_ABOUT` 关联 `ID_CMD_HELP_ABOUT`，命令允许未打开工程或 Play 态查看；
   - 命令回调调用 `UIMainWindow::onMenuItemAbout`：置 `mShowAboutModal = true;`。
2. **模态绘制**（在 `UIMainWindow::onGUI()` 末尾调用 `drawAboutModal()`）：
   ```cpp
   void UIMainWindow::drawAboutModal()
   {
       const char *popupId = STR(TXT_ABOUT_DIALOG_TITLE);
       if (mShowAboutModal)
       {
           ImGui::OpenPopup(popupId);
           mShowAboutModal = false;
       }

       ImVec2 center = ImGui::GetMainViewport()->GetCenter();
       ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
       if (ImGui::BeginPopupModal(popupId, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
       {
           ImGui::TextUnformatted("TinyEditor - Tiny3D Engine");
           ImGui::Separator();
           ImGui::Text("Renderer : %s", getActiveRendererName().c_str());
           ImGui::Text("Build    : %s (%s %s)", getBuildConfigName(), __DATE__, __TIME__);
           ImGui::Text("License  : MIT License (c) 2024-2026 Answer Wong");
           ImGui::Spacing();
           if (ImGui::Button(STR(TXT_COPY_INFO)))
           {
               ImGui::SetClipboardText(buildSystemInfoText().c_str());
           }
           ImGui::SameLine();
           if (ImGui::Button(STR(TXT_CLOSE)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
           {
               ImGui::CloseCurrentPopup();
           }
           ImGui::EndPopup();
       }
   }
   ```

---

### 2.2 缺失菜单项：`Help -> User Manual`（`ID_MENU_ITEM_USER_MANUAL`）与 `Help -> API Document`（`ID_MENU_ITEM_API_DOCUMENT`）

#### 需求定义
- **`Help -> User Manual`**：优先打开本地用户手册（查找 `Editor/doc/` 或仓库根目录 `README.md` / `doc/`）；若本地文件不存在，则回退打开项目在线文档 URL。
- **`Help -> API Document`**：按优先级探测本地 API 文档：
  1. `<AppDir>/doc/api/html/index.html` 或 `<RepoRoot>/doc/api/html/index.html`
  2. `<AppDir>/doc/api/Tiny3D-API.chm` 或 `<RepoRoot>/doc/api/Tiny3D-API.chm`（仓库当前已存在 `doc/api/Tiny3D-API.chm`）
  3. 均不存在时弹出 `ImMessageBox` 友好提示如何通过 `doc/api/Doxyfile` 生成本地文档。

#### 实现路径
1. **调用 `T3DPlatform` 平台无关接口**（由 `ED-00` 提供，编辑器层零 `#if defined(T3D_OS_*)` 平台代码）：
   - 打开在线文档 / 官网链接：直接调用 `T3D_SYSTEM_SERVICES.openUrl(url)`；
   - 打开本地手册或 `Tiny3D-API.chm` / `index.html`：直接调用 `T3D_SYSTEM_SERVICES.openFile(localDocPath)`；
   - 若返回错误（如文件缺失或当前平台不支持），弹出 `ImMessageBox` 友好提示。
2. **菜单绑定**（`UIMainWindow.cpp:844-846`）：
   - 两个菜单项按 §2.0 关联命令，命令无需打开工程即可启用；
   - 命令回调分别调用 `UIMainWindow::onMenuItemUserManual` 与 `UIMainWindow::onMenuItemApiDocument`。

---

### 2.3 主菜单瘦身与 27 个空 Popup 清理

#### 原则（三分类治理）
在 `source/Editor/TinyEditor/UIMainWindow.cpp` 中定义编译期开关（默认 `0`）：
```cpp
/// 暂未接入对应引擎子系统（物理/音频/粒子/地形/脚本等）的远期菜单项开关
#ifndef T3D_EDITOR_SHOW_FUTURE_MENUS
#define T3D_EDITOR_SHOW_FUTURE_MENUS 0
#endif
```

| 处理类别 | 具体菜单条目 | 操作方式 |
|----------|-------------|----------|
| **彻底移除（纯 Unity 历史壳子，与 Tiny3D 路线无关）** | • `Assets -> Create`：`Text Mesh Pro`、`UI Toolkit`、`Visual Scripting`、`Playables`、`Testing`、`Legacy`、`GUI Skin`、`Scene Template Pipeline`、`Scene Template From Scene`、`Dynamic Link Library Reference`、`Search`、`Custom Render Texture`<br/>• `Edit`：`Clear All PlayerPrefs`、`Selection -> Load/Save Selection 0..9`（20 项空条目）<br/>• `GameObject`：`UI Toolkit`、`Visual Scripting Scene Variables`<br/>• `Window`：`Text`、`Text Mesh Pro`、`UI Toolkit`、`Visual Scripting`、`Sequencing`、`Package Manager`、`Asset Management`、`Search`（空 Popup）<br/>• `File`：`Save As Scene Template` | 从 `create*MenuItemData`、`build*Menu` 与 `UIEditorWidgetID.h` 中删除（同步清理不再引用的多余 TXT key 或保留注释说明） |
| **用 `#if T3D_EDITOR_SHOW_FUTURE_MENUS` 暂隐（待引擎子系统就绪后一键恢复）** | • `Assets -> Create`：`Type Script`、`2D -> Physics Material 2D`、`Audio Mixer`、`Animator*`、`Timeline/Signal`、`Brush`、`Terrain Layer`、`Lightmap/Lighting Settings`<br/>• `GameObject`：`Effects`、`Audio`、`Video`<br/>• `Window`：`Audio`、`AI` | 用宏包裹，默认界面清爽零干扰，不丢未来设计入口 |
| **空 Popup 立即止血（保留入口但先置灰，供 `ED-14` / `ED-18` 填充）** | • `Component` 下 17 个静态空 Popup → **全部删除**，暂只留 `Component -> Add...`（置灰），由 `ED-14` 替换为 RTTR 动态分组菜单<br/>• `Assets -> Create -> Shader` → 改为普通 `kNormal` 菜单项（而非空 Popup），置灰待 `ED-18` 接通 | 彻底消灭所有悬停出现空白黑框的现象（**空 Popup 归零**） |

---

### 2.4 修复 4 处已有菜单项的逻辑与边界缺陷

#### Bug 1：Prefab 菜单项启用条件过宽（`UIMainWindow.cpp:65-68, 1481`）
- **现状**：`ID_MENU_ITEM_PREFAB`、`ID_MENU_ITEM_PREFAB_VARIANT`、`ID_MENU_ITEM_SELECT_PREFAB_ROOT`、`ID_MENU_ITEM_EXTRACT_FROM_PREFAB` 全部绑定到同一个 `onMenuItemEnabledPrefabOps`。
- **修复**：四项依次关联 `ID_CMD_PREFAB_CREATE`、`ID_CMD_PREFAB_CREATE_VARIANT`、`ID_CMD_PREFAB_SELECT_ROOT`、`ID_CMD_PREFAB_EXTRACT`，以对应函数提供命令的 `canExecute`：
  - `onMenuItemEnabledCreatePrefab`：`selected != nullptr && !isSceneRoot(selected) && !isPlaying`
  - `onMenuItemEnabledCreatePrefabVariant`：`selected != nullptr && PrefabUtility::getPrefabRoot(selected) != nullptr && !isPlaying`
  - `onMenuItemEnabledSelectPrefabRoot`：`selected != nullptr && PrefabUtility::getPrefabRoot(selected) != nullptr`
  - `onMenuItemEnabledExtractFromPrefab`：`selected != nullptr && PrefabUtility::getPrefabRoot(selected) != nullptr && !isPlaying`

#### Bug 2：`Assets -> Create -> Folder` 在 Favorites 节点误启用且硬编码重名（`UIProjectWindow.cpp:610-675`）
- **现状**：`onMenuItemEnabledCreateFolder` 只判断 `selection != nullptr`，选中 `Favorites` 虚拟分组时点击会静默失败；且新文件夹固定叫 `u8"新建文件夹"`，第二次创建直接失败。
- **修复**：
  1. 主菜单与 Project 右键共用 `ID_CMD_ASSET_CREATE_FOLDER`，其启用判断 `onMenuItemEnabledCreateFolder` 额外检查：
     ```cpp
     UIAssetNode *uiNode = static_cast<UIAssetNode *>(selection->getUserData());
     enabled = (uiNode != nullptr && uiNode->getAssetNode() != nullptr
                && uiNode->getAssetNode()->getMeta() != nullptr
                && uiNode->getAssetNode()->getMeta()->getType() == Meta::Type::kFolder);
     ```
  2. 新增 `generateUniqueChildName(AssetNode *parent, const String &baseName)` 助手：若 `New Folder` 已存在，自动递增生成 `New Folder 1`、`New Folder 2`...（基础名走 `STR(TXT_NEW_FOLDER_DEFAULT_NAME)` 多语言表）。

#### Bug 3：`GameObject -> Create Empty` 与 3D 几何体在无选中节点时无法创建（`UIHierarchyWindow.cpp:545-621`）
- **现状**：未在 Hierarchy 选中任何节点时 `Create Empty` 与 `3D Object -> Cube...` 全部置灰；选中某物体时直接挂为子节点，与 `Create Empty Child` 语义冲突。
- **修复**：
  1. 复用 ED-16 的 `ID_CMD_SCENE_CREATE_EMPTY`，几何体各自关联独立命令（如 `ID_CMD_SCENE_CREATE_CUBE`）。启用条件改为 `PROJECT_MGR.isProjectOpened() && !PLAY_MODE_CTRL.isPlaying() && EDITOR_SCENE.getRootGameObject() != nullptr`（无须先选节点）；
  2. `Create Empty` 与 `3D Object -> *`：若未选中或选中场景根，挂在场景根节点下；若选中了普通物体，默认挂到选中物体的**同级父节点**下（与 Unity 顶级 `Create Empty` 对齐，或保留右键菜单内为子节点，将“挂为子节点”明确归属 `Create Empty Child`）；
  3. 将 6 个几乎重复的 `onMenuItemCreateCube/Sphere/Capsule/Cylinder/Quad/Plane` 抽离为统一的私有辅助函数 `createPrimitiveObject(const String &name, const char *meshName, const char *subMeshName)`，减少约 200 行重复代码。

#### Bug 4：硬编码英文国际化与 Widget ID 拼写清理
- 补齐 `data/lang/lang-zh-hans.txt` 与 `lang-en.txt`（及 `Language.h`）中缺失的 Key：
  - `TXT_VALIDATE_RUNTIME_BUILD`（`"Validate Runtime Build"` / `"校验运行期构建"`）
  - `TXT_QUAD` / `TXT_PLANE`（`UIMainWindow.cpp:659-661`）
  - `TXT_ABOUT_DIALOG_TITLE`、`TXT_COPY_INFO`、`TXT_CLOSE`、`TXT_DOC_NOT_FOUND`
  - `UIPreferencesWindow.cpp` 中的 `"Editor Theme"` / `"Playmode Tint"`
- 统一修正 `UIEditorWidgetID.h` 与全仓引用中的拼写错误（一次性全局替换，防止后续 `ED-01` ~ `ED-24` 继续扩散错误拼写）：
  - `ID_MEHU_ITEM_FRAME_SELECTED` → `ID_MENU_ITEM_FRAME_SELECTED`
  - `ID_MENU_ITEM_INSERT_SELECTION` → `ID_MENU_ITEM_INVERT_SELECTION`
  - `ID_MENU_IETM_VIEW_IN_IMPORT_ACTIVITY_WINDOW` → 移除或更正
  - `ID_MENU_ITEM_GAME_WIDNOW` → `ID_MENU_ITEM_GAME_WINDOW`
  - `ID_GAME_WIDNOW_TOOL_BTN_PLAY` → `ID_GAME_WINDOW_TOOL_BTN_PLAY`
  - `ID_PROEJCT_TOOLBAR_SEARCH_INPUT` → `ID_PROJECT_TOOLBAR_SEARCH_INPUT`

---

## 3. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Editor/TinyEditor/UIEditorWidgetID.h` | 修改 | 清理移除项 ID、修正 6 处拼写错误 |
| `source/Editor/TinyEditor/EditorCommandID.h` | 修改 | 声明本任务接入的行为 ID；控件改名不生成新命令 |
| `source/Editor/TinyEditor/UIMainWindow.h` / `.cpp` | 修改 | 瘦身清理 27 个空 Popup、拆分 Prefab 启用判断、实现 `Help -> About / User Manual / API Document` |
| `source/Editor/TinyEditor/UIProjectWindow.cpp` | 修改 | 修复 `Folder` 在 Favorites 启用 Bug 及重名递增 |
| `source/Editor/TinyEditor/UIHierarchyWindow.h` / `.cpp` | 修改 | 修复 `Create Empty` 无选中置灰问题、抽离 3D 几何体公共创建函数 |
| `source/Editor/TinyEditor/UIPreferencesWindow.cpp` | 修改 | 补齐主题/染色标签国际化 |
| `source/Editor/TinyEditor/Language/Language.h` 及语言资源文件 | 修改 | 补充新增多语言键 |

> **注**：打开本地文档与浏览器 URL 直接复用 `ED-00` 下沉至 `T3DPlatform` 的 `T3D_SYSTEM_SERVICES.openFile()` / `openUrl()`，无需在 `TinyEditor` 中新增任何平台相关代码。

---

## 4. 验收测试清单

### 4.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 实机验证）

1. **自动化单测（`XXTests`）**：
   - 回归命令与编辑核心测试（若已落地 `EditorShortcutTests` 一并运行，校验 Help 三个无键位命令注册及已裁剪/隐藏项未进入命令表）：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target EditorUndoRedoTests
     .\source\bin\Windows\Debug\EditorUndoRedoTests.exe
     ```
2. **`D:\private\TestProj` 实机交互验证**：
   - 直接打开 `D:\private\TestProj` 逐项核验 V1–V7（其中 V5 在 `Assets/` 下连续新建文件夹后，测毕删除临时新建文件夹以保持工程干净）：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj -o
     ```

### 4.2 验收场景矩阵

| 编号 | 验收项 | 预期结果 |
|------|--------|----------|
| **V1** | 逐一悬停浏览 7 个顶级菜单下所有子菜单 | **0 个空白 Popup 黑框**；不再存在纯 Unity 冗余项 |
| **V2** | 点击 `Help -> About` | 居中弹出 About 模态窗，正确显示当前 RHI 渲染后端名、构建时间与协议，`Copy Info` 可复制到剪贴板，按 `Esc` 或 `Close` 关闭 |
| **V3** | 点击 `Help -> API Document` 与 `User Manual` | Windows 下自动调用系统关联程序打开 `doc/api/Tiny3D-API.chm`（或 HTML 首页）；缺失时弹出清晰提示框不崩溃 |
| **V4** | 选中普通 Cube（非 Prefab）时打开 `Assets -> Create` / `Edit` | `Prefab` 可点；`Prefab Variant`、`Select Prefab Root`、`Extract From Prefab` 均置灰 |
| **V5** | 在 Project 左侧点击 `Favorites`，右键菜单或主菜单 `Assets -> Create -> Folder` | `Folder` 正确置灰；切回 `Assets` 连续点 3 次 `Create -> Folder` 依次生成不重名文件夹 |
| **V6** | 取消选中 Hierarchy 中任何节点后点击 `GameObject -> Create Empty` 和 `3D Object -> Cube` | 正常可用并挂在场景根节点下 |
| **V7** | 解绑 About、切换语言、重启后从 ED-23 搜索打开；查询已裁剪或隐藏项 | Help 只触发一次；已裁剪或隐藏项不能从搜索或旧键位执行 |
