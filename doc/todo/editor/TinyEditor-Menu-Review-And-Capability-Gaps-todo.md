# TinyEditor 菜单入口审查与编辑器能力缺口分析报告

> **更新日期**：2027-01-01
>
> **阅读说明**：§1–3 为源码静态审查快照，§4–7 为待实现设计和验收要求。新增命令和拟议 API 不计入现有接线率。可从 §6 按依赖顺序进入各专项文档。
>
> **编号规则**：`ED-xx` 严格按实施优先级顺序编号，编号越小越先做。`ED-00` 仍为 Platform 前置；[ED-01 命令](ED-01-Editor-Shortcut-System-Design-todo.md)、[ED-02 Undo](ED-02-Editor-Undo-Redo-System-Design-todo.md) 与 [ED-03 菜单治理](ED-03-Editor-Menu-Cleanup-Fixes-And-Help-Menu-todo.md) 已落地。文档、任务、选择的阶段 A 已落地，但其剩余工作分别排在 [ED-10](ED-10-Editor-Document-State-And-Recovery-Design-todo.md)、[ED-17](ED-17-Editor-Task-Manager-Design-todo.md)、[ED-22](ED-22-Editor-Prefab-Mode-UI-And-Inspector-Advanced-Design-todo.md)。**当前下一项建议立即开工为 [ED-04 资产引用资源准备与空对象可见性修复](ED-04-Editor-AssetRef-ResourcePrep-And-Geometry-Visibility-Fix-todo.md)**，随后依次落地 [ED-05 Object Picker](ED-05-Editor-Asset-Picker-Window-Design-todo.md) 与 [ED-06 Project 到 Inspector 资产拖拽](ED-06-Editor-Project-To-Inspector-Asset-DragDrop-Design-todo.md)。原剪贴板任务现为 [ED-08](ED-08-Editor-Clipboard-Cut-Copy-Paste-Duplicate-Design-todo.md)。
>
> **命令归属**：[ED-01](ED-01-Editor-Shortcut-System-Design-todo.md) 覆盖命令注册、启用、派发和键位；原先单独规划、后并入该文的快捷键扩展任务不再占用独立编号。各任务按方式 A 增量接入：`ID_MENU_ITEM_*` 只标识控件；内置行为在 `EditorCommandID.h` 的强类型枚举 `EditorCommandID` 中按分组加入 `ID_CMD_*`，自动递增。菜单通过 `toCommandID` 显式关联，改键配置只认稳定的 `commandKey`。未实现占位项不预分配命令。
>
> **关联文档**：`doc/todo/Tiny3D-Capability-Status-todo.md`（§6.7 T5 批次）、`doc/todo/T5-2` ~ `T5-7` 实现计划  
> **目标**：全面盘点 `TinyEditor` 当前主菜单、工具栏、上下文菜单与快捷键的真实接线状态，指出菜单体系本身的设计缺陷，系统梳理编辑器缺失的核心能力（区分「T5 已规划」与「T5 未覆盖的新增缺口」），并给出菜单瘦身与分阶段补齐路线图。

---

## 0. 核心结论速览

截至本次源码核验，`TinyEditor` 已搭好完整的 **7 顶级主菜单栏 + 7 窗口 Docking 框架 + RTTR 反射 Inspector + C++ 后台编译与 Play 热重载**骨架，但**菜单入口的真实可用率偏低，且存在明显的“大而空的 Unity 菜单外壳”与“高频编辑闭环断点”**：

1. **主菜单栏接线率约 20%**：
   - 7 大顶级菜单共定义 **150+ 个叶子菜单项**与 **40+ 个子弹出菜单（Popup）**，其中**真正可触发且有业务逻辑的叶子项仅 31 项**；
   - `Component`（17 个空 Popup）与 `Help`（3 项全灰）两个顶级菜单 **0% 可用**；
   - `Assets` 与 `Window` 菜单下存在大量悬停会展开**空白黑框**的空 Popup。
2. **全局快捷键系统完全缺失（“假快捷键”）**：
   - 30+ 个菜单项标注了 `Ctrl+S`、`Ctrl+Z`、`Ctrl+P`、`Ctrl+D`、`F` 等快捷键字符串，但 `TinyImGui/Source/ImMenu.cpp:676` 仅将其作为纯文本传给 `ImGui::MenuItem` 显示，全仓无任何全局键盘路由，所有快捷键均无效。
3. **非主菜单入口断点集中**：
   - `Hierarchy` / `Project` 工具栏 `+` 按钮、搜索框均为空回调或仅打日志；
   - `Project` 面板右侧资产列表缺少 `BeginDragDropSource`（导致 `ImPropertyDrawer` 已做好的拖拽接收槽无法使用）、缺少右键菜单与双击打开；
   - `Scene` 视口无相机漫游、无点选、无 Gizmo；`Console` 面板 `onGUI()` 为空；`Game` 视口仅 `Play` 通，`Pause`/`Step` 置灰且分辨率写死 `1920x1080`。
4. **超出 T5-1~T5-7 之外的关键编辑器能力缺口**：
   - **统一命令与快捷键、局部查找与全局搜索**；
   - **跨文档保存与恢复、后台任务互斥与取消、Platform 受控进程和拖放契约**；
   - **资产创建与资产 Inspector（材质 `.tmat` / 纹理 `.ttex` / 着色器 / UI 文档模板与文本预览）**；
   - **离线工具链集成（在编辑器内一键导入 FBX/图片/Shader 并触发 Reimport，以及打包发布 `Build Settings` / `Build And Run`）**；
   - **Project Settings 窗口、布局重置、Scene/Game 视口辅助工具与 Prefab 隔离编辑 UI**。

---

## 1. 主菜单栏全量审计（源码实测）

代码入口：`source/Editor/TinyEditor/UIMainWindow.cpp`（菜单数据 `create*MenuItemData` 第 310–858 行，菜单树 `build*Menu` 第 862–1389 行）与 `source/Editor/TinyEditor/UIEditorWidgetID.h`。

### 1.1 总览统计

| 顶级菜单 | 叶子项总数 | 已实现（✅） | 置灰未实现（⬜） | 空 Popup 子菜单（⚠️） | 接线率 | 备注 |
|----------|:----------:|:------------:|:----------------:|:---------------------:|:------:|------|
| **File** | 13 | 3 | 10 | 0 | 23% | 仅 `Save` / `Validate Runtime Build` / `Exit` 可用 |
| **Edit** | 47 *(Selection 20项计入)* | 8 | 39 | 0 *(Selection 展开全灰)* | 17% | 仅 PrefabRoot / Delete / Play / Stop / Preferences / Graphics Tier 1~3 |
| **Assets** | 44 | 7 | 37 | **9** | 16% | 仅 Folder / C++ Class / Prefab / Prefab Variant / Extract / Open&Compile C++ |
| **GameObject** | 24 | 7 | 17 | 0 *(6 个 Popup 已置灰)* | 29% | 仅 `Create Empty` 与 `3D Object` 下 6 种几何体 |
| **Component** | 1 | 0 | 1 | **17** | **0%** | 17 个分类子菜单全部可展开但为空 |
| **Window** | 23 | 6 | 17 | **1** (`Search`) | 26% | 仅 `Panels` 下 6 个窗口显隐开关可用 |
| **Help** | 3 | 0 | 3 | 0 | **0%** | 全部置灰 |
| **合计** | **155** | **31** | **124** | **27** | **20%** | — |

---

### 1.2 逐菜单详细审计

#### 1.2.1 `File` 菜单（`UIMainWindow.cpp:310-355, 931-968`）

| 菜单项 | 快捷键文案 | 状态 | 代码绑定与现状 | 关联计划 |
|--------|------------|:----:|----------------|----------|
| `New Scene` | `Ctrl+N` | ⬜ | `queryDisableDefault` | T5-7 |
| `Open Scene` | `Ctrl+O` | ⬜ | `queryDisableDefault` | T5-7 |
| `Open Recent Scene` | — | ⬜ | `queryDisableDefault` | ED-11 / ED-21 |
| `Save` | `Ctrl+S` | ✅ | `UIMainWindow::onMenuItemSave` → `PROJECT_MGR.saveProject()`（仅在场景脏时启用；Play 态未禁用） | 已实现（需补 Play 态保护与快捷键） |
| `Save As` | `Ctrl+Shift+S` | ⬜ | `queryDisableDefault`（缺 SaveFileDialog） | T5-7 |
| `Save As Scene Template` | — | ⬜ | `queryDisableDefault` | 建议裁剪 |
| `New Project` | — | ⬜ | `queryDisableDefault` | 可联动 `TinyLauncher` |
| `Open Project` | — | ⬜ | `queryDisableDefault` | 可联动 `TinyLauncher` |
| `Save Project` | — | ⬜ | `queryDisableDefault`（`ProjectSettings` 保存未接） | ED-20 仅保存工程设置；ED-10 单独新增 Save All |
| `Build Settings...` | `Ctrl+Shift+B` | ⬜ | `queryDisableDefault` | **新增高优缺口** |
| `Build And Run` | `Ctrl+B` | ⬜ | `queryDisableDefault` | **新增高优缺口** |
| `Validate Runtime Build` | — | ✅ | Lambda → `PLAY_MODE_CTRL.validateRuntimeBuild()`（文案硬编码英文，未国际化） | 已实现 |
| `Exit` | — | ✅ | Lambda → `EditorApp::exitApp()`（含未保存弹窗提示） | 已实现 |

#### 1.2.2 `Edit` 菜单（`UIMainWindow.cpp:359-473, 973-1053`）

| 菜单项 | 快捷键文案 | 状态 | 代码绑定与现状 | 关联计划 |
|--------|------------|:----:|----------------|----------|
| `Undo` / `Redo` | `Ctrl+Z` / `Ctrl+Y` | ⬜ | `queryDisableDefault` | T5-6 |
| `Select All` / `Deselect All` / `Select Children` / `Insert Selection` | `Ctrl+A` / `Shift+D` / `Shift+C` / `Ctrl+I` | ⬜ | `queryDisableDefault`（注：`Insert Selection` 为 `Invert Selection` 拼写误植） | 待多选体系落地 |
| `Select Prefab Root` | `Ctrl+Shift+R` | ✅ | `UIMainWindow::onMenuItemSelectPrefabRoot`（⚠️ 启用条件过宽：非 Prefab 对象也高亮） | 已实现（需收紧启用条件） |
| `Cut` / `Copy` / `Paste` | `Ctrl+X` / `Ctrl+C` / `Ctrl+V` | ⬜ | `queryDisableDefault` | ED-08；Project 不回退到场景 |
| `Duplicate` / `Rename` | `Ctrl+D` / — | ⬜ | `queryDisableDefault` | ED-08 对象复制；ED-09 按焦点绑定 F2 |
| `Delete` | — | ✅ | `UIHierarchyView::onMenuItemDelete`（未标 `Del` 快捷键） | ED-01/09 按焦点分流；场景删除走 ED-02 |
| `Frame Selected` / `Lock View to Selected` | `F` / `Shift+F` | ⬜ | `queryDisableDefault`（ID 拼写有误：`ID_MEHU_ITEM_FRAME_SELECTED`） | T5-5 / T5-6 |
| `Find` / `Search All...` | `Ctrl+F` / — | ⬜ | `queryDisableDefault` | ED-23；命令结果复用 ED-01 |
| `Play` | `Ctrl+P` | ✅ | Lambda → `PLAY_MODE_CTRL.play()` | 已实现 |
| `Pause` | `Ctrl+Shift+P` | ⬜ | `queryDisableDefault` | T5-1 |
| `Stop` | `Ctrl+Alt+P` | ✅ | Lambda → `PLAY_MODE_CTRL.stop()` | 已实现 |
| `Selection -> Load/Save Selection 0..9` (20 项) | `Ctrl+Shift/Alt+0..9` | ⬜ | 父级 Popup 可展开，内部 20 项全灰 | 建议精简/延后 |
| `Project Settings...` | — | ⬜ | `queryDisableDefault` | **新增高优缺口** |
| `Preferences...` | — | ✅ | `UIMainWindow::onMenuItemPreferences` → 打开 `UIPreferencesWindow`（主题、Playmode Tint、External IDE） | 已实现（待扩充项） |
| `Shortcuts...` | — | ⬜ | `queryDisableDefault` | 随快捷键系统补齐 |
| `Clear All PlayerPrefs` | — | ⬜ | `queryDisableDefault`（引擎无 PlayerPrefs） | 建议裁剪 |
| `Graphics Tier -> Tier 1 / 2 / 3` (3 项) | — | ✅ | Checkable，直接读写 `T3D_AGENT.getSettings().renderSettings.maxShaderLOD`（200 / 400 / MAX） | 已实现 |

#### 1.2.3 `Assets` 菜单（`UIMainWindow.cpp:477-633, 1057-1199`）

| 分组 | 菜单项 | 状态 | 代码绑定与现状 | 处理建议 |
|------|--------|:----:|----------------|----------|
| `Create`（可用） | `Folder` | ✅ | `UIAssetHierarchyView::onMenuItemCreateFolder`（⚠️ 硬编码名 `新建文件夹`、选中 Favorites 时亮着但无效果） | 修复命名/冲突/禁用判断 |
| `Create`（可用） | `C++ Class` | ✅ | `UIAssetHierarchyView::onMenuItemCreateCppClass`（仅在选中 `Assets/Source` 时启用） | 可增加类名输入弹窗 |
| `Create`（可用） | `Prefab` / `Prefab Variant` | ✅ | `UIMainWindow::onMenuItemCreatePrefab*`（⚠️ 固定落 `Prefabs/` 无命名与重名处理；Variant 启用条件过宽） | 完善路径与启用条件 |
| `Create`（引擎已有能力但未接） | `Scene` / `Material` / `Shader` / `Render Texture` / `Animation` | ⬜ | `queryDisableDefault`（`Shader` 是空 Popup！） | **高优补齐**：补全 `Scene` / `Material` / `Shader` / `UI Document` 创建 |
| `Create`（空 Popup 缺陷） | `Visual Scripting`、`Shader`、`Testing`、`Playables`、`Text`、`Text Mesh Pro`、`Legacy`、`UI Toolkit`、`Search` | ⚠️ | **9 个 Popup 的 `queryEnable` 为 `nullptr`，悬停弹出空白框** | 除 `Shader` 外建议全部移除 |
| `Create`（引擎未具备/Unity 照搬） | `Type Script`、`2D -> Physics Material 2D`、`Shader Variant Collection`、`Dylib`、`Scene Template*`、`Audio Mixer`、`Lightmap/Lighting Settings`、`Animator*`、`Timeline/Signal`、`GUI Skin`、`Custom Font`、`Brush`、`Terrain Layer` | ⬜ | 全量置灰 | 按引擎路线图清理：保留远期规划或先隐藏，彻底移除纯 Unity 概念 |
| 文件操作 | `Show in Explorer`、`Open`、`Delete`、`Rename`、`Copy Path`（`Alt+Ctrl+C`） | ⬜ | `ID_MENU_ITEM_DELETE_ASSET` / `ID_MENU_ITEM_RENAME_ASSET` 当前键位为空 | ED-09；与 Project 右键菜单共用 |
| 导入与刷新 | `Import New Asset...`、`Refresh` (`Ctrl+R`)、`Reimport`、`Reimport All` | ⬜ | 全量置灰（`Refresh` 底层 `PROJECT_MGR.refreshAssets()` 已有；导入可调 `mconv`/`imgconv`/`scc`） | **P1 补齐** |
| 引用与依赖 | `Find References In Scene`、`Find References In Project`、`Select Dependencies` | ⬜ | 全量置灰 | P2 补齐 |
| Prefab & C++ | `Extract From Prefab`、`Open C++ Project`、`Compile C++` | ✅ | 均已接通（`Extract From Prefab` 启用条件待收紧） | 已实现 |
| 其他 | `Open Scene Additive`、`Import/Export Package`、`View in Package Manager`、`View in Import Activity Window`、`Properties` | ⬜ | 全量置灰（ID typo：`ID_MENU_IETM_...`） | `Properties` 交 ED-18，其他暂隐藏/清理 |

#### 1.2.4 `GameObject` 菜单（`UIMainWindow.cpp:637-701, 1203-1254`）

| 菜单项 | 状态 | 代码绑定与现状 | 关联计划 / 建议 |
|--------|:----:|----------------|-----------------|
| `Create Empty` (`Ctrl+Shift+N`) | ✅ | `UIHierarchyView::onMenuItemCreateEmpty`（⚠️ 必须先选 Hierarchy 节点，且实际行为是创建为**子节点**） | 无选中时应挂在场景根下，并与 `Create Empty Child` 区分语义 |
| `Create Empty Child` / `Create Empty Parent` | ⬜ | `queryDisableDefault` | P1 补齐 |
| `3D Object -> Cube / Sphere / Capsule / Cylinder / Quad / Plane` | ✅ | 6 项全通（`Quad`/`Plane` 硬编码英文未国际化；6 个 handler 代码大量复制粘贴，可抽公共方法） | 已实现（可重构去重） |
| `Light` (Popup) / `Camera` | ⬜ | `queryDisableDefault`，引擎 4 种 Light + Camera 组件已完备 | **T5-4** |
| `UI` (Popup) | ⬜ | `queryDisableDefault`，场景画布用途元数据待补 | **新增高优**：`UI -> Canvas` 为选中相机添加持久化组件，复用 ED-14 校验 |
| `Effects` / `Audio` / `Video` / `UI Toolkit` / `Visual Scripting Scene Variables` | ⬜ | 置灰（ID typo：`GAMEOJECT`、`VARAIBLES`） | 隐藏/裁剪；可补充 `Skybox` 快捷创建入口 |
| `Center On Children`、`Make Parent`、`Clear Parent`、`Set as first/last sibling` | ⬜ | `queryDisableDefault`（场景层级结构调整） | P1/P2 补齐 |
| `Move To View`、`Align With View`、`Align View to Selected` | ⬜ | `queryDisableDefault`（依赖 Scene 相机交互） | 随 T5-5 补齐 |
| `Toggle Active State` (`Alt+Shift+A`) | ⬜ | `queryDisableDefault` | **T5-6** |

#### 1.2.5 `Component` 菜单（`UIMainWindow.cpp:705-748, 1258-1301`）

- **`Add...` (`Ctrl+Shift+A`)**：置灰。
- **17 个分类子菜单**（`Mesh`、`Effects`、`Physics`、`Physics 2D`、`Navigation`、`Audio`、`Video`、`Rendering`、`Tilemap`、`Layout`、`Playables`、`Miscellaneous`、`Scripts`、`UI`、`Visual Scripting`、`Event`、`UI Toolkit`）：**全部 `queryEnable = nullptr`，鼠标悬停会弹出 17 个空白子菜单**。
- **核心问题**：`UIInspectorWindow::collectComponentCandidates()`（`UIInspectorWindow.cpp:457-487`）早已通过 RTTR 动态枚举了所有带 `UUID` 构造函数的 `Component` 派生类（含热重载后的业务 C++ `Behaviour`），而主菜单 `Component` 完全是静态死骨架，未与 RTTR 联动。

#### 1.2.6 `Window` 菜单（`UIMainWindow.cpp:752-832, 1305-1371`）

| 菜单项 | 状态 | 代码绑定与现状 | 关联计划 / 建议 |
|--------|:----:|----------------|-----------------|
| `Panels -> Console / Game / Hierarchy / Inspector / Project / Scene` | ✅ | Checkable 切换 6 个面板显隐（typo：`ID_MENU_ITEM_GAME_WIDNOW`；Console 面板本身为空壳） | 已实现（T5-2 补 Console 内容） |
| `Next Window` / `Previous Window` | ⬜ | `queryDisableDefault`，后者为 `ID_MENU_ITEM_PREV_WINDOW` | ED-21 |
| `Layouts -> Reset All Layouts` | ⬜ | `Layouts` 可展开，内仅 1 个置灰项（`TinyEditorInitData.cpp` 默认 ini 数据已在仓库中但未启用） | **P1 补齐**（支持重置/保存布局） |
| `Search` (Popup) | ⚠️ | `queryEnableDefault`，但无任何子项，**展开为空白框** | ED-03 移除空壳，ED-23 走 Edit 入口 |
| `Package Manager`、`Asset Management`、`Text`、`Text Mesh Pro`、`General`、`Rendering`、`Animation`、`Audio`、`Sequencing`、`Analysis`、`AI`、`UI Toolkit`、`Visual Scripting` | ⬜ | 全量置灰 | 裁剪无效项；按引擎演进逐步开放 `Rendering/Lighting`、`Animation`、`Profiler` |

#### 1.2.7 `Help` 菜单（`UIMainWindow.cpp:836-849, 1375-1389`）

| 菜单项 | 状态 | 代码绑定与现状 | 建议 |
|--------|:----:|----------------|------|
| `About` | ⬜ | `queryDisableDefault` | **P1 快速补齐**：弹出版本/渲染后端/版权信息对话框 |
| `User Manual` / `API Document` | ⬜ | `queryDisableDefault`（仓库已有 `doc/api/Tiny3D-API.chm` 及 `doc/api/html/index.html`） | **P1 快速补齐**：调用系统浏览器打开本地/在线文档 |

---

## 2. 非主菜单入口（工具栏、上下文菜单与面板交互）审计

| 面板 / 文件 | 已有控件 / 入口 | 当前真实状态 | 缺失的关键交互 |
|-------------|-----------------|--------------|----------------|
| **Hierarchy**<br/>(`UIHierarchyWindow.cpp`) | 左上角 `+` 按钮、搜索输入框、搜索跳转按钮、树视图 | • `+` 按钮回调为空（:48）<br/>• 搜索框只打 Debug 日志（:64）<br/>• 跳转按钮回调为空（:81）<br/>• 右键 `treeNodeRClicked` 为空（:450）<br/>• 仅支持单选与 Prefab 蓝字标识 | 1) `+` 与右键菜单（Create / Duplicate / Rename / Delete / Prefab 操作）；<br/>2) 实时搜索过滤与定位；<br/>3) **鼠标拖拽改父子（Reparent）与调整同级顺序**；<br/>4) **从 Project 拖 `.tprefab` / `.tmesh` 直接实例化进场景**；<br/>5) 双击/`F2` 原地重命名、快捷激活/隐藏开关、多选 |
| **Project**<br/>(`UIProjectWindow.cpp`) | 工具栏 `+` 按钮、搜索框、左侧 Favorites + 文件夹树、路径面包屑、右侧缩略图列表、底部状态栏 | • `+` 按钮为空（:118）、搜索框只打日志（:133）<br/>• 左侧右键菜单仅 `Folder` & `C++ Class`（:260）<br/>• Favorites（All Materials/Models/Prefabs）节点无过滤逻辑，点击反而清空右侧<br/>• 面包屑 `ImTreeBar` 点击回调为空（:925）<br/>• 右侧 `ImListItem` 点击只打日志（:1175），无右键、无双击、无 `BeginDragDropSource`<br/>• 底部 `UIAssetStatusBar` 为空壳 | 1) **`ImGui::BeginDragDropSource("T3D_ASSET_UUID")`** 打通拖拽到 Inspector（接收端已就绪！）；<br/>2) 资产完整右键菜单（Create / Open / Rename / Delete / Show in Explorer / Copy Path / Reimport / Refresh）；<br/>3) 双击打开 `.tscene`、双击进入子目录、双击 `.h/.cpp` 用外部 IDE 打开、双击 `.tprefab` 进入 Prefab 编辑；<br/>4) 选中资产联动 Inspector 编辑；<br/>5) Favorites 真实类型过滤、搜索过滤、面包屑跳转、状态栏显示路径/UUID 与缩放滑条 |
| **Scene**<br/>(`UISceneWindow.cpp`) | `Shading Mode` 下拉框、`ImGui::Image` | • 仅绘制静态图，RT 尺寸绑定主窗口而非面板自身大小（:320），面板过大时 UV 越界<br/>• 无任何鼠标键盘交互 | 1) 面板自适应 RT 尺寸与相机宽高比；<br/>2) 编辑器相机漫游（右键+WASD / 中键 Pan / Alt+左键 Orbit / 滚轮 / `F` 聚焦）；<br/>3) 左键射线点选（Picking）与 Hierarchy/Inspector 双向同步；<br/>4) 3D 变换 Gizmo（Q/W/E/R + Local/World + Snap）；<br/>5) 地面网格（Grid）、选中线框/包围盒高亮、Camera/Light 图标与视锥辅助线、2D/3D 视角切换 |
| **Game**<br/>(`UIGameWindow.cpp`) | `Play` / `Pause` / `Step` 工具栏、游戏视口 | • `Play` 可用；`Pause` / `Step` 常驻置灰（:234-243）<br/>• `EditorSceneImpl` 将 Game RT 写死 `1920x1080`（:137） | 1) Pause / Step 单帧步进（T5-1）；<br/>2) 分辨率/宽高比下拉框（Free Aspect / 16:9 / 16:10 / 4:3 / 移动端竖屏）；<br/>3) Scale 缩放滑条、`Maximize on Play`、`Stats` 性能浮层（FPS/DrawCall/Triangles） |
| **Inspector**<br/>(`UIInspectorWindow.cpp` + `ImPropertyDrawer.cpp`) | Header（Active/Name/UUID/Prefab Overrides）、RTTR 组件列表、组件右键（Reset/Remove）、Add Component 弹窗 | • **完成度最高**的面板，基础类型/向量/颜色/枚举/容器/资源槽(含弹窗选择器与拖拽接收端)均已实现<br/>• 仅监听 `kEvtGameObjectSelected`，不支持资产对象 | 1) **资产 Inspector 模式**（编辑 `.tmat` 材质参数与 Shader、查看 `.ttex`/`.tmesh`/`.tshader`/`.tprefab` 详情）；<br/>2) 多选编辑；<br/>3) 面板 `Lock` 锁按钮；<br/>4) 组件 Copy/Paste Values、组件显式上下移动；<br/>5) Prefab Override 逐属性 Revert / Apply（目前只有全部 Apply All / Revert All） |
| **Console**<br/>(`UIConsoleWindow.cpp`) | 空窗口 | `onGUI()` 完全空白（:34-37） | 接入 `T3DLog` Sink，支持 Info/Warning/Error 计数与筛选、搜索、Clear、Collapse、Clear on Play、堆栈详情与跳转源码（T5-2） |
| **Preferences**<br/>(`UIPreferencesWindow.cpp`) | General、External Tools | 主题切换、Playmode Tint、VS 检测与浏览已可用 | 补充界面语言切换（目前 `EditorApp.cpp:484` 硬编码 `lang-zh-hans.txt`）、渲染后端选择、Scene 相机速度、字体/DPI 缩放 |

---

## 3. 菜单基础设施与代码质量问题清单

在补齐功能前，本次 Review 发现以下底层/细节问题，建议优先或在对应任务中顺手修复：

1. **快捷键框架缺失（`source/Editor/TinyImGui/Source/ImMenu.cpp:676`）**
   - 现有 `ImMenuItemData::shortcut` 仅做展示。接入 ED-01 后，宿主向 `ImShortcutManager` 注册命令（可无键位），`ImMenuItemData::commandID` 只引用命令。多个入口可以共用一个行为，菜单重建不重复注册。仅键盘入口筛选焦点、输入框和按键；菜单、右键、工具栏与搜索统一按命令 ID 和上下文走 `canExecute/execute`，业务守卫对全部入口有效。
2. **文件对话框能力不全且未跨平台（`source/Editor/TinyImGui/Include/ImOpenFileDialog.h`）**
   - 目前仅有 `openExplorerFileDialog` 与 `openExplorerFolderDialog`，**缺少 `saveExplorerFileDialog`（另存为对话框）**，直接卡住 `File -> Save As`、场景/资源导出；
   - 原包装不覆盖全部桌面端；新增能力统一落在 ED-00，Editor 使用 `T3D_FILE_DIALOG`。`CppBuildSystem.cpp:1446,1500` 的受控进程调用也需下沉，不能用脱离式启动替代。
3. **Play 模式下缺少编辑操作保护**
   - 进入 Play 态后，`File -> Save`、`GameObject -> Create*`、`Edit -> Delete`、Prefab 创建/Unpack 未被禁止或警告；Play 态修改场景理论上应在 Stop 时回滚，若误按 `Save` 会将运行时脏状态覆盖回工程 `.tscene`。
4. **已有菜单项的启用逻辑与边界缺陷**
   - `UIMainWindow.cpp:65-68`：`ID_MENU_ITEM_PREFAB_VARIANT`、`ID_MENU_ITEM_SELECT_PREFAB_ROOT`、`ID_MENU_ITEM_EXTRACT_FROM_PREFAB` 与 `ID_MENU_ITEM_PREFAB` 混用同一个 `onMenuItemEnabledPrefabOps`（仅判 `selected != nullptr`），导致选中非 Prefab 物体时这 3 项仍可点击并报错；应改为检查 `PrefabUtility::getPrefabRoot(go) != nullptr`（且 `Variant` 需检查 `getComponent<PrefabInstance>() != nullptr`）；
   - `UIProjectWindow.cpp:661-675`：`onMenuItemEnabledCreateFolder` 未检查 `UIAssetNode::getAssetNode() != nullptr`，导致选中 `Favorites` 虚拟节点时右键 `Folder` 亮着但点击无效；且 `onMenuItemCreateFolder` 硬编码名 `u8"新建文件夹"`，连续创建会重名冲突；
   - `UIHierarchyWindow.cpp:545-621`：`Create Empty`（及 6 种 3D Object）在未选中任何节点时置灰，无法直接往场景根创建物体；且选中普通物体时默认建成子物体，与菜单中的 `Create Empty Child` 定位冲突。
5. **未国际化硬编码与标识符拼写错误**
   - 硬编码英文：`"Validate Runtime Build"`（`UIMainWindow.cpp:342`）、`"Quad"` / `"Plane"`（`UIMainWindow.cpp:659-661`）、`UIPreferencesWindow.cpp` 中 `"Editor Theme"` / `"Playmode Tint"`；
   - 拼写错误建议在合适时机清理：
     - `ID_MEHU_ITEM_FRAME_SELECTED` → `ID_MENU_ITEM_FRAME_SELECTED`
     - `ID_MENU_ITEM_INSERT_SELECTION` → `ID_MENU_ITEM_INVERT_SELECTION`
     - `ID_MENU_IETM_VIEW_IN_IMPORT_ACTIVITY_WINDOW` → `ID_MENU_ITEM_...`
     - `ID_MENU_ITEM_GAMEOJECT_UI_TOOLKIT` / `ID_MENU_ITEM_VISUAL_SCRIPTING_SCENE_VARAIBLES`
     - `ID_MENU_ITEM_GAME_WIDNOW` / `ID_GAME_WIDNOW_TOOL_BTN_PLAY` / `ID_PROEJCT_TOOLBAR_SEARCH_INPUT`
6. **空 Popup 菜单污染体验**
   - 27 个无子项的 Popup 未置灰也未隐藏，用户浏览菜单栏时会出现大量空白小框，极大影响编辑器完成度观感。

---

## 4. 编辑器缺失能力全景分类（附与 T5 计划对照）

表内未重估的数字仅为旧版单项参考，不含新增前置、失败恢复和跨模块联调，不能直接相加作为排期。P0 / P1 / P2 描述交付价值；实际排期优先级与依赖顺序统一见 **§6.2**。

```mermaid
flowchart TB
    subgraph P0["P0 阻塞级：日常场景编辑不可缺少"]
        S0["资产引用资源准备/原子联动/可见性修复 ED-04"]
        S0B["Unity 风格 Object Picker ED-05 + 资产拖拽 ED-06"]
        S1["统一命令与快捷键 ED-01"]
        S2["Scene 视口漫游/点选/Gizmo ED-12<br/>(T5-5)"]
        S3["Undo/Redo ED-02 + 对象剪贴板 ED-08"]
        S4["场景新建/打开/另存为 + 热重载 ED-11<br/>(T5-7)"]
        S5["Console 日志面板 ED-07<br/>(T5-2)"]
        S6["Hierarchy/Project 交互与文件操作 ED-09<br/>(T5-3 + 扩展)"]
        S7["文档与恢复 ED-10 / 任务 ED-17 / 选择 ED-22 A"]
    end

    subgraph P1["P1 关键工作流：打通完整内容生产与发布"]
        M0["Geometry Inspector 增强 ED-15<br/>(SubMesh 下拉/Bound 播种/诊断)"]
        M1["资产创建与材质/纹理 Inspector ED-18<br/>(新增，T5 未覆盖)"]
        M2["资产导入与 Reimport 管线 ED-19<br/>(对接 mconv/imgconv/scc，新增)"]
        M3["GameObject 补 Camera/Light/Skybox/UI Canvas ED-16<br/>(T5-4 + 扩展)"]
        M4["Component 菜单 RTTR 动态联动 ED-14<br/>(新增，T5 未覆盖)"]
        M5["Project Settings 与 Build/Export 闭环 ED-20<br/>(对接 BundleBuilder + TinyPlayer，新增)"]
        M6["Play Pause/Step + Game 视口分辨率/Stats ED-13<br/>(T5-1 + 扩展)"]
    end

    subgraph P2["P2 体验打磨与专业子工具"]
        E1["菜单瘦身清理 + Help 文档/About ED-03"]
        E2["Window 布局重置/保存 + Preferences 语言/后端 ED-21"]
        E3["Prefab 隔离编辑 + Inspector 多选 ED-22 B"]
        E4["资产依赖查询 + Rendering/Animation/Profiler 面板 ED-24"]
        E5["Find / Search All ED-23"]
    end

    P0 --> P1 --> P2
```

### 4.1 P0 级：补齐基础编辑器可用性闭环

| 编号 | 缺失能力 | 核心交付物 | T5 覆盖情况 | 预估 |
|------|----------|------------|:-----------:|:----:|
| **ED-00** | **Platform 桌面能力** | Shell、对话框、路径、受控进程与拖放内存契约；公共接口只维护一份，具体实现分平台 | T5 未覆盖 | 待重估 |
| **ED-01** | **统一命令与快捷键系统** | `ImShortcutManager` 唯一注册表，强类型命令 ID、菜单显式关联、公共查询/执行、键盘作用域、冲突检测与改键持久化（已落地） | T5 未覆盖 | 已落地 |
| **ED-02** | **文档级 Undo / Redo** | 按实例精确增删、对象图恢复、连续编辑、失败补偿与保存点（已落地） | T5-6 | 已落地 |
| **ED-04** | **资产引用资源准备、`Geometry` 原子联动 Undo 与空对象可见性修复** | `EditorObjectAccess::prepareComponentResources` 回退 `T3D_ASSET_MGR.getArchive()` 及 `INVALID` 清空；`EditorEditService` 预加载 Mesh 解析 `SubMesh` 并走 `ComponentSnapshotOp` 原子提交；修复新建 `GameObject` 的 `cameraMask = 0x1` | **❌ 新增阻断修复** | **0.5~1.0 d** |
| **ED-05** | **Unity 风格资产选择弹窗（Object Picker）与 ObjectField 重构** | 新增独立可缩放模态窗口 `ImAssetPickerWindow`（搜索、All/Assets/Built-in 分页、图标网格/列表切换、底栏相对路径与 UUID）；重构 Inspector ObjectField 槽位与 `Delete` 清空，统一覆盖全部资产引用槽 | **❌ 新增** | **1.5 d** |
| **ED-06** | **Project 面板到 Inspector 的类型安全资产拖拽** | 统一 `T3D_ASSET_REF` POD Payload 协议；`ImListItem` 通用拖拽源回调；`UIProjectWindow` 值捕获拖拽发射与悬浮预览；`ImPropertyDrawer` 类型/代次/存在性三重校验接收（作为 ED-09 前导底座先行落地） | ⚠️ T5-3 仅提雏形，无类型校验与协议 | **1.0 d** |
| **ED-07** | **Console 日志面板** | `T3DLog` 增加线程安全 Sink 回调；实现分级过滤（Info/Warning/Error）、搜索、Clear、Collapse、详情面板、Clear on Play | ✅ T5-2 | **1.5 d** |
| **ED-08** | **Cut / Copy / Paste / Duplicate** | 多根统一 UUID 映射，复制分配新身份、撤销恢复原身份；不支持 Project 磁盘剪贴板 | T5-6 扩展 | 单列估算 |
| **ED-09** | **Hierarchy & Project 面板断点全面接线** | • Hierarchy：`+` 按钮、右键菜单、实时搜索、**拖拽 Reparent 与同级排序**、双击/F2 重命名、接收 Project 拖入实例化（复用 ED-06 协议）；<br/>• Project：`+` 按钮、完整资产右键（Open/Rename/Delete/Show in Explorer/Copy Path/Refresh）、双击打开 `.tscene`/源码/子目录、面包屑点击、Favorites 筛选、状态栏 | ⚠️ T5-3 仅覆盖部分，需补文件操作/Reparent/Favorites | **4.0 d** |
| **ED-10** | **文档状态与恢复** | 当前文档、保存点、Save All、关闭守卫、外部冲突、崩溃恢复 | T5-7 扩展 | 待估 |
| **ED-11** | **场景生命周期与热重载** | ED-00 对话框；切换回退、Save As 身份、Play/插件还原、监控合并与拟新增 `ResourceManager::reloadResource` | T5-7 | 待重估 |
| **ED-12** | **Scene 视口完整交互** | Scene RT 跟随窗口尺寸；编辑器相机漫游（Fly/Pan/Orbit/Zoom/`F` 聚焦）；射线点选；`ImGuizmo`（Translate/Rotate/Scale + Local/World）；地面网格与选中包围盒高亮 | ✅ T5-5（补 Grid/高亮） | **4.0 d** |
| **ED-17** | **编辑器任务管理** | 受理与完成分离、互斥、取消、帧末提交和退出回收 | 跨任务前置 | 待估 |

### 4.2 P1 级：把引擎已有能力彻底接入编辑器（生产与发布闭环）

| 编号 | 缺失能力 | 核心交付物 | 引擎已有基础 | T5 覆盖情况 | 预估 |
|------|----------|------------|--------------|:-----------:|:----:|
| **ED-13** | **Play 态 Pause / Step 与 Game 视口增强** | `PlayModeController` / `Agent` 支持暂停与单帧步进；Game 窗口增加分辨率/宽高比下拉框（解除 `1920x1080` 硬编码）、Stats 浮层（FPS/DrawCall/Triangles）及 Play 态编辑操作守卫 | `PlayModeController`、`ForwardRenderPipeline` | ⚠️ T5-1 仅含 Pause/Step | **2.5 d** |
| **ED-14** | **`Component` 主菜单与 RTTR 动态联动** | 淘汰 17 个空静态 Popup；复⽤ `UIInspectorWindow::collectComponentCandidates()` 按组件基类分组（Transform/Camera/Light/Rendering/Bound/UI/Scripts）动态填充子菜单，`Add...` 聚焦 Inspector 弹窗 | RTTR 反射注册已完备 | **❌ T5 未覆盖** | **1.0 d** |
| **ED-15** | **`Geometry` Inspector 专项增强** | `Geometry.SubMesh` 动态下拉选择（枚举当前 `Mesh::getSubMeshes()`）；一键 `[Seed Bound from Mesh]` 经 `ED-02` 复合事务播种包围体；Mesh/SubMesh/Material 缺失内联诊断条 | `Mesh::getSubMeshes`、`getBoundSeed*`、`GameObject::seedBoundFromMesh` 已就绪 | **❌ 新增** | **1.0 d** |
| **ED-16** | **GameObject 创建菜单补全** | 补齐 `Camera`、4 类 `Light`（Directional/Point/Spot/Ambient）、`Skybox`、`UI -> Canvas`；修复 `Create Empty` 与 `Create Empty Child` 语义；抽离 3D 几何体公共创建函数 | `Camera` / `Light*` / `Skybox` 已就绪；画布依赖 ED-14 候选与后端用途声明 | ⚠️ T5-4 仅含 Camera & Light | **1.5 d** |
| **ED-18** | **核心资产创建与资产 Inspector（材质 / 纹理 / 着色器 / UI 文档）** | 1) `Assets -> Create` 支持新建 `Scene (.tscene)`、`Material (.tmat)`、`Shader (.shader)`、`UI Document`（首个模板 `.rml/.rcss`）；<br/>2) **Inspector 支持选中资产对象**：可视化编辑 `.tmat` 的 Shader、颜色/数值参数、纹理槽、RenderQueue、Keyword；只读预览 `.ttex` 尺寸/格式/缩略图、`.tmesh` 顶点/SubMesh 信息 | `Material` / `Texture` / `Mesh` 序列化与加载已就绪，UI 模板按资源生成 | **❌ T5 未覆盖** | **4.5 d** |
| **ED-19** | **外部资产导入与 Reimport** | `APP_DROPFILE`、工具参数数组、持久化源和产物清单、保护手工编辑材质、分组验证与回滚 | 现有工具 `mconv` / `imgconv` / `scc`，缺统一调度 | T5 未覆盖 | 待重估 |
| **ED-20** | **Project Settings 与 Build And Run** | 工程设置、Runtime 插件、多后端 Shader 验证、`Data/bundle`、无工程独立启动验收 | TinyPlayer 当前仅开发模式可用，独立模式是前置任务 | T5 未覆盖 | 待重估 |

### 4.3 P2 级：编辑器体验打磨、布局管理与专业子面板

| 编号 | 缺失能力 | 核心交付物 | 预估 |
|------|----------|------------|:----:|
| **ED-03** | **菜单瘦身与细节缺陷清理** | 清理 27 个空 Popup 与纯 Unity 历史遗留项（见 §5）；修复 Prefab 菜单启用判断、Folder 创建命名冲突、未国际化文案与 ID 拼写错误；补齐 `Help -> About / User Manual / API Document`（已落地） | **已落地** |
| **ED-21** | **Window 布局管理与 Preferences 完善** | 接通 `Window -> Layouts -> Reset All Layouts`（启用 `kTinyEditorInitData`）及自定义布局保存/切换；`Preferences` 补齐界面语言切换（中/英）、渲染后端选择、编辑器字体大小；`File -> New/Open Project` 支持拉起/通知 `TinyLauncher` 切换工程 | **2.0 d** |
| **ED-22** | **选择服务、Prefab 与 Inspector 进阶** | 选择服务提前到阶段 A；隔离编辑、保存不退出、恢复主场景、实例同步、多选属性和 Lock 后续接入 | 待重估 |
| **ED-23** | **Find / Search All** | 面板查找、对象/组件/资产定位；命令结果读取 ED-01 `getAllCommands()`，执行时重新校验 | 待估 |
| **ED-24** | **专业诊断与资产治理面板** | 1) `Assets -> Find References In Scene/Project` & `Select Dependencies`（基于 UUID 引用扫描）；<br/>2) `Window -> Rendering -> Lighting`（环境光、天空盒、阴影距离与分辨率设置）；<br/>3) `Window -> Analysis -> Profiler`（帧耗时、RHI DrawCall、对象/显存统计）；<br/>4) `Window -> Animation`（`AnimationPlayer` 动画片段预览与 CrossFade 调试） | **5.0+ d** |

---

## 5. 主菜单瘦身与整理建议（去 Unity 壳化）

当前主菜单栏有大量直接照搬 Unity 的条目，在 Tiny3D 中既无对应子系统，也无落地计划，建议按三类原则做一次性整理：

### 5.1 建议直接移除（与 Tiny3D 技术路线无关）
- **Assets -> Create**：`Text Mesh Pro`、`UI Toolkit`、`Visual Scripting`、`Playables`、`Testing`、`Legacy`、`GUI Skin`、`Scene Template Pipeline`、`Scene Template From Scene`、`Dynamic Link Library Reference`、`Search`、`Custom Render Texture`
- **Edit**：`Clear All PlayerPrefs`（待将来真有持久化 KV 系统再加）
- **GameObject**：`UI Toolkit`、`Visual Scripting Scene Variables`
- **Component**：删除全部 17 个静态写死空子菜单，改为 **RTTR 动态生成**（`Transform` / `Camera` / `Light` / `Rendering` / `Bound` / `UI` / `Scripts`），按元数据识别 UI 分类和画布用途。
- **Window**：`Text`、`Text Mesh Pro`、`UI Toolkit`、`Visual Scripting`、`Sequencing`、`Package Manager`、`Asset Management`（空壳）、`Search`（空 Popup）

### 5.2 建议暂时隐藏（待对应引擎子系统落地后按需恢复）
使用宏或配置开关隐藏，避免满屏置灰干扰日常工作流：
- 依赖物理引擎（GAP-01）：`Physics`、`Physics 2D`、`Physics Material 2D`
- 依赖音频系统（GAP-02）：`Audio`、`Audio Mixer`
- 依赖脚本系统（GAP-03）：`Type Script`
- 依赖粒子/地形/寻路/状态机（GAP-07 / GAP-10）：`Effects (Particle)`、`Terrain Layer`、`Brush`、`Animator Controller`、`Animator Override Controller`、`Avatar Mask`、`Timeline`、`Signal`、`AI / Navigation`、`Open Scene Additive`

### 5.3 建议新增（贴合 Tiny3D 自身特色）
- `GameObject -> Light -> Directional / Point / Spot / Ambient Light`
- `GameObject -> Skybox`
- `GameObject -> UI -> Canvas`（选中相机，无后端或没有唯一画布候选时置灰）
- `Assets -> Create -> Material / Shader / UI Document`（按模板创建资源）
- `Window -> Panels -> Preferences`（除 `Edit -> Preferences...` 外提供统一入口）或 `Window -> Rendering -> Lighting` / `Window -> Analysis -> Profiler`

---

## 6. 建议实施顺序（与现有 T5 计划的衔接）

### 6.1 模块前置任务

- **ED-00**：[Platform 公共接口](../platform/Platform-Desktop-Shell-And-FileDialog-Interface-Design-todo.md) 统一定义平台无关契约；[Windows](../windows/Platform-Desktop-Shell-And-FileDialog-Win32-Implementation-todo.md)、[macOS](../osx/Platform-Desktop-Shell-And-FileDialog-OSX-Implementation-todo.md)、[Linux](../linux/Platform-Desktop-Shell-And-FileDialog-Linux-Implementation-todo.md) 各自实现。ED-17 用受控 `Process::start`，ED-20/21 启动独立应用用 `Process::startDetached`，两者不混用。
- **Core**：[对象与组件生命周期](../core/Core-Editor-Object-Lifecycle-todo.md) 阻塞结构 Undo、粘贴与回退；[资源热重载](../core/Core-Resource-Hot-Reload-todo.md) 阻塞 ED-11/18/19 的运行中刷新；[Prefab 生命周期](../core/Core-Prefab-Mode-Lifecycle-todo.md) 阻塞 ED-22 隔离保存与退出。ED-13 另需同步改 `Agent` / `Time`，ED-14 需验证组件元数据。
- **Player**：[独立启动与 Bundle](../player/TinyPlayer-Standalone-Bundle-todo.md) 必须先脱离原始工程跑通，再开放独立发布。开发参数 `--project` 不能作为发布验收。

### 6.2 交付顺序与专项索引（统一优先级编排）

1. **A 基础协议与 P0 紧急止血**（零 `ED-00` 阻塞项先行）：
   - 已落地底座：[ED-01 命令](ED-01-Editor-Shortcut-System-Design-todo.md)、[ED-02 Undo](ED-02-Editor-Undo-Redo-System-Design-todo.md)、[ED-03 菜单治理与 Help](ED-03-Editor-Menu-Cleanup-Fixes-And-Help-Menu-todo.md) 以及文档/任务/选择阶段 A；
   - **P0 第 1 顺位（立即开工）**：[ED-04 资产引用资源准备、`Geometry` 原子联动 Undo 与空对象可见性修复](ED-04-Editor-AssetRef-ResourcePrep-And-Geometry-Visibility-Fix-todo.md)（修复空物体挂 Geometry 选不上 Mesh 且不可见的阻断 Bug）；
   - **P0 第 2 顺位（紧随 ED-04，可并行）**：[ED-05 Unity 风格 Object Picker 资产选择窗](ED-05-Editor-Asset-Picker-Window-Design-todo.md) + [ED-06 Project 到 Inspector 类型安全资产拖拽](ED-06-Editor-Project-To-Inspector-Asset-DragDrop-Design-todo.md)（均不依赖 `ED-00` 或 MetaFS 文件事务，直接闭环空物体 → 添加 Geometry → 弹窗选 Mesh / Project 拖 Mesh → 可见渲染 → Undo/Redo）；
   - **平台前置**：[ED-00 平台桌面能力](../platform/Platform-Desktop-Shell-And-FileDialog-Interface-Design-todo.md)（为阶段 B/C 面板打开、文件对话框与受控进程提供底座）。
2. **B 可恢复编辑**：先接 [ED-07 Console](ED-07-Editor-Console-Window-Design-todo.md)，再基于已落地的 [ED-02 Undo](ED-02-Editor-Undo-Redo-System-Design-todo.md) 接入 [ED-08 剪贴板](ED-08-Editor-Clipboard-Cut-Copy-Paste-Duplicate-Design-todo.md)（两者也可并行）。先抽取 ED-09 §5.0 文件事务，再补 [ED-10 文档剩余守卫与恢复](ED-10-Editor-Document-State-And-Recovery-Design-todo.md)，然后接 [ED-11 场景](ED-11-Editor-File-Scene-Lifecycle-And-HotReload-Design-todo.md)，避免双击打开与保存互相等待。T5-2/6/7 按上述契约对齐。
3. **C 面板、组件与运行**：[ED-09 层级和工程](ED-09-Editor-Hierarchy-Project-Wiring-And-Assets-FileOps-Design-todo.md)（直接复用 `ED-06` 资产拖拽协议与 `ImListItem` 回调底座，补齐 Hierarchy Reparent/拖入实例化与完整资产文件操作）、[ED-12 视口](ED-12-Editor-Scene-Viewport-Interaction-Design-todo.md)、[ED-13 播放](ED-13-Editor-Play-Pause-Step-And-Game-Viewport-Design-todo.md)；[ED-14 组件准入](ED-14-Editor-Component-Dynamic-RTTR-Menu-Design-todo.md) 与 [ED-15 Geometry Inspector 增强](ED-15-Editor-Geometry-Inspector-Enhancement-Design-todo.md)（`SubMesh` 下拉、一键 `Seed Bound from Mesh` 与缺失诊断）协同完成后开启 [ED-16 创建菜单](ED-16-Editor-GameObject-Create-Menu-Design-todo.md) 中的 Canvas。对应 T5-1/3/4/5。
4. **D 资产和发布**：先补 [ED-17 任务阶段 B](ED-17-Editor-Task-Manager-Design-todo.md)，再做 [ED-18 资产编辑](ED-18-Editor-Asset-Creation-And-Asset-Inspector-Design-todo.md)（材质 Shader/纹理槽直接复用 `ED-05` Object Picker 与 `ED-06` 拖拽协议）→ [ED-19 导入](ED-19-Editor-Asset-Import-And-Reimport-Pipeline-Design-todo.md) → [ED-20 设置与发布](ED-20-Editor-Project-Settings-And-Build-Run-Design-todo.md)。先交付资产草稿和设置，重导、热更、独立发布分别按前置验收解锁。
5. **E 高级工具**：[ED-21 布局与切工程](ED-21-Editor-Window-Layouts-Preferences-And-Project-Switch-Design-todo.md)、[ED-22 其余隔离编辑与多选 Inspector](ED-22-Editor-Prefab-Mode-UI-And-Inspector-Advanced-Design-todo.md)、[ED-23 搜索](ED-23-Editor-Find-And-Search-All-Design-todo.md)、[ED-24 诊断](ED-24-Editor-Diagnostics-References-Lighting-Profiler-Animation-Design-todo.md)。各专项内部阶段编号仅在本篇有效。

## 7. 跨模块验收门槛与统一验证基线

### 7.1 双轨验证基线（所有 `ED-xx` 及关联前置文档通用）

所有编辑器功能的验收均采用**「无头自动化单测 `XXTests` + `D:\private\TestProj` 实机交互验证」**双轨方式执行：

1. **自动化单测（`XXTests`）**：
   - 统一在 `source/Tests/<Module>/` 下以 `EXCLUDE_FROM_ALL` 独立可执行目标组织，Windows 下构建与运行范式：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target <TargetName>
     .\source\bin\Windows\Debug\<TargetName>.exe
     ```
   - **已有必跑基线目标**：
     - `CoreObjectLifecycleTests`（Runtime `T3DCore` 生命周期与精确对象操作）
     - `CoreEditorObjectLifecycleTests`（Editor `T3DCoreEditor` 延迟挂载、保序与资源准备）
     - `EditorUndoRedoTests`（文档隔离、任务/选择、编辑服务与 Undo/Redo 闭环）
     - 涉及运行时 UI / Canvas / UI Document 的专项同步回归：`UIContractTests`、`RmlModelTests`、`RmlUiAppUITests`、`DynamicBatchAppUITests`、`ClearColorMRTAppUITests`
   - 后续各 `ED-xx` 专项按模块边界扩充既有目标或新增对应 `XXTests` 目标（如 `EditorShortcutTests`、`PlatformDesktopTests`、`EditorConsoleTests`、`EditorClipboardTests`、`EditorAssetFileOpsTests`、`EditorSceneViewTests`、`EditorPlayModeTests`、`EditorComponentCatalogTests`、`EditorTaskManagerTests`、`EditorAssetPipelineTests`、`EditorBuildPipelineTests`、`EditorSearchTests`、`EditorDiagnosticsTests` 等），作为合入前的自动化回归门槛。
2. **`D:\private\TestProj` 实机交互验证**：
   - 统一使用现成测试工程 `D:\private\TestProj`（已含 `Assets/Scenes/SimpleScene.tscene`、`Assets/Source/` C++ GamePlugin、`Library/CppAssemblies/`、`ProjectSettings/` 与 `Temp/builtin/` 全部内置资产）启动编辑器：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj -o
     ```
     > 注意：`ProjectManager::openProject` 按 `<path>\<name>` 拼接工程根，因此 `-p` 传父目录 `D:\private`，`-n` 传工程名 `TestProj`，`-o` 表示打开工程。
   - **基线保护与隔离约定**：
     - 只读/可逆交互验证可直接在 `D:\private\TestProj` 进行，测毕不保存或还原 `SimpleScene.tscene`；
     - 凡涉及磁盘资产增删改名、另存/新建场景、导入/覆盖、故意损坏文件、改 C++ 源码热更或故障注入的验证，**须先复制一份副本（如 `D:\private\TestProj_Verify`，以 `-p D:\private -n TestProj_Verify -o` 启动）或在验证后还原 `D:\private\TestProj`**；
     - `D:\private\TestProj\Assets/` 默认仅含 `Scenes/` 与 `Source/`（内置模型/材质/贴图位于 `Temp/builtin/`），需验证工程侧非内置模型/材质/纹理/Prefab 资产的用例，按需在 `Assets/`（或副本）中放入测试样本或经编辑器创建/导入；
     - `ED-20` 独立发布与 `ED-21` 切工程分别配合独立导出目录（如 `D:\private\TestProj_Build`）与第二工程目录（如 `D:\private\TestProj_Switch`）。

### 7.2 跨模块验收门槛

1. 解绑 Save 后菜单、工具栏和命令搜索仍共享启用与执行；文本框 Delete 不删除物体，Project 焦点 Ctrl+D 不回退到 Scene。
2. 新建空 `GameObject` 挂载 `Geometry` 后，分别通过 Object Picker 弹窗与 Project 拖拽绑定未载入的内置/工程 Mesh、`SubMesh` 自动填入且视口立即渲染，错类型拖拽不触发高亮或写入，选回 `None` 彻底清除模型，全部操作支持单步 Undo/Redo。
3. 复制两个相互引用的根并连续粘贴两次，原件仍能按 UUID 找到。撤销、重做保持各副本引用；删除第二个同类组件并撤销后只恢复该实例及位置。
4. 启动场景 A，打开 B 并另存 C，再编译插件和 Play/Stop，仍回到 C；打开损坏场景时保留原文档、选集与历史。
5. 主场景有未保存修改时进入 Prefab，模拟保存失败不退出；恢复后 Ctrl+S 不覆盖主场景。关闭途中取消不释放其他文档。
6. 重命名资产或含场景的父目录，注入 `.meta` 操作失败并恢复；重导模型保留人工材质，坏 Shader 不替换旧资源；关闭工程后迟到任务不污染新工程。
7. 工程切换未收到匹配 Ready 时原窗口可用；导出后移走原工程和工具目录，不带 `--project` 启动，验证启动场景、插件及每个声明支持的渲染后端。
