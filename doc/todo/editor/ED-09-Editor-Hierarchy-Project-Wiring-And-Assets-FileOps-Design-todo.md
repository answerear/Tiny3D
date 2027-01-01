# ED-09 设计与实现计划：Hierarchy & Project 面板断点接线与 Assets 文件操作菜单

> **对应任务**：`ED-09`（深化并大幅扩展旧草案 `doc/todo/T5-3-Editor-Hierarchy-Project-Wiring-Plan-todo.md`）  
> **前置与协同任务**：[ED-06 Project 到 Inspector 资产拖拽](ED-06-Editor-Project-To-Inspector-Asset-DragDrop-Design-todo.md)（先行落地 `ImListItem` 拖拽源、`T3D_ASSET_REF` 统一 Payload 协议与 Inspector 类型校验接收，本任务直接复用该底座并扩展拖入 Hierarchy 实例化）、`ED-00`（`doc/todo/platform/Platform-Desktop-Shell-And-FileDialog-Interface-Design-todo.md`：`T3D_SYSTEM_SERVICES` 跨平台资源管理器定位/打开、`Dir::moveToTrash` 跨平台回收站）、`ED-01`（`F2` 重命名 / `Del` 删除 / `Ctrl+R` 刷新）、`ED-02`（Hierarchy 重命名/Reparent/创建/删除走 `EditorEditService`）、`ED-11`（双击 `.tscene` 走 `PROJECT_MGR.openScene`）
> **覆盖缺失菜单项**：
> - `Assets -> Show in Explorer`（`ID_MENU_ITEM_SHOW_IN_EXPLORER`）
> - `Assets -> Open`（`ID_MENU_ITEM_OPEN`）
> - `Assets -> Delete`（`ID_MENU_ITEM_DELETE_ASSET`）
> - `Assets -> Rename`（`ID_MENU_ITEM_RENAME_ASSET`）
> - `Assets -> Copy Path`（`ID_MENU_ITEM_COPY_PATH`，`Alt+Ctrl+C`）
> - `Assets -> Refresh`（`ID_MENU_ITEM_REFRESH`，`Ctrl+R`）
> - `GameObject -> Set as first sibling` / `Set as last sibling` / `Clear Parent`（同级排序与层级调整协同）
> - 以及 `Hierarchy` 与 `Project` 两大面板工具栏、右键、拖拽、搜索、Favorites、面包屑与状态栏全部断点  
>
> **涉及模块**：`source/Editor/TinyImGui/`、`source/Editor/TinyEditor/`、档案公共接口及 `source/Plugins/Archive/MetaFileSystem/`。
>
> **协同边界**：ED-22 先提供 `SelectionManager` 基础接口；ED-10 `EditorDocumentManager` 管文档身份、路径与脏状态；ED-17 `EditorTaskManager` 管任务互斥与工程代次校验。本任务消费这些接口，不自建第二套管理器。
>
> **文档状态**：待实施

---

## 1. 现状分析与源码核验（重点纠偏）

核查 `source/Editor/TinyEditor/UIHierarchyWindow.cpp`、`UIProjectWindow.cpp` 与 `GUIExtension/ImPropertyDrawer.cpp`：

1. **关键实测纠偏：资产拖拽 Payload 格式（`ImPropertyDrawer.cpp:92, 507-524`）**  
   旧草案 `T5-3` 误写为传递 `&uuid, sizeof(UUID)` 二进制结构。实际源码 `ImPropertyDrawer.cpp:510-520` 明确约定：
   - Payload 类型名：`const char * const kAssetPayload = "T3D_ASSET_UUID";`
   - 负载内容：**`UUID::toString()` 的 UTF-8 字符串字节（不含多余 `\0` 或兼容 `String(data, size)`）**，接收端用 `uuid.fromString(text)` 解析！
   - `ImPropertyDrawer.cpp:1080-1086` 接收后直接赋值；字符串可解析不意味着资产类型匹配。提交前须在当前工程资产树和内置树按 UUID 解析，校验槽位期望的 `Meta::Type`，拒绝无效、过期、错类型和文件夹。通过后经 ED-02 `EditorPropertyHandle` 提交一次资产替换，控件不直接写入。
2. **`UIHierarchyWindow.cpp` 的 5 处断点**：
   - 工具栏 `+` 按钮回调为空（`:48`）、搜索框只打 Debug 日志（`:64`）、搜索跳转按钮回调为空（`:81`）；
   - 右键 `treeNodeRClicked` 为空（`:450`）；
   - 不支持拖拽改父子（Reparent）与同级排序、不支持原地重命名、不支持从 Project 拖 `.tprefab`/`.tmesh` 实例化进场景。
3. **`UIProjectWindow.cpp` 的 6 处断点**：
   - 工具栏 `+` 按钮为空（`:118`）、搜索框只打日志（`:133`）；
   - 右侧点击业务回调只打日志；`ImListItem::drawIconMode()` 已用 `Selectable` 与 `getSelectedName()` 做局部高亮，尚未联动资产选择、双击、右键和拖拽；`drawListMode()` 为空；
   - 左侧 `Favorites`（All Materials / All Models / All Prefabs）点击无过滤逻辑，反而把右侧列表清空；
   - 顶部面包屑 `ImTreeBar` 点击回调为空（`:925`）；
   - 底部 `UIAssetStatusBar` 为空壳。
4. **`Assets` 主菜单 6 个最高频基础文件操作全灰**：`Show in Explorer`、`Open`、`Delete`、`Rename`、`Copy Path`、`Refresh`。
5. **命令与焦点**：`UIMainWindow.cpp:388-392,579-583` 已区分 Edit 与 Assets 的删除/重命名，四项当前快捷键文本均为空；`UIHierarchyView::onCreate()` 已绑定场景 Delete 和创建命令，Project 左树已有 Folder / C++ Class 上下文菜单。`UIDockingWindow::onGUIBegin()` 未调用 `checkFocused()`，`ImWindow::checkFocused()` 又直接赋 `this`，须先接 ED-01 的真实焦点跟踪。
6. **文件操作并非两次改名即可完成**：`T3DMetaFSMonitor.cpp:646-656,686-740` 忽略 `.meta` / `.tmp` 通知，但资产的 `kRenamedOld` 走 `onFileRemoved`，旧路径不存在时删除旧 `.meta`、映射和待处理项；`kRenamedNew` 走 `onFileAdded`，读已有或生成新 `.meta`。监听在两次磁盘操作间运行就可能丢失原 UUID；`refreshAssets()` 不能修复这个竞态。

### 1.1 统一命令与选择契约

- 主菜单、右键、工具栏、双击和快捷键按 ED-01 方式 A 共用 `ImShortcutManager::canExecute/execute`，传强类型命令 ID 和目标窗口 ID。旧处理器只作为命令回调适配，不轮询键盘或双发菜单事件。执行和确认回调均重新检查目标、文档和任务状态。
- **Delete / F2 只按键盘焦点**：`ID_HIERARCHY_WINDOW`（含子视图）中，`ID_MENU_ITEM_DELETE` / `ID_MENU_ITEM_RENAME` 分别关联 `ID_CMD_SCENE_DELETE` / `ID_CMD_SCENE_RENAME`；`ID_PROJECT_WINDOW` 中，`ID_MENU_ITEM_DELETE_ASSET` / `ID_MENU_ITEM_RENAME_ASSET` 分别关联 `ID_CMD_ASSET_DELETE` / `ID_CMD_ASSET_RENAME`。四条命令均为 `kWindowFocused`。无对应焦点、文本编辑、模态框、游戏捕获、目标无效或命令禁用即停止，不向全局或另一面板回退。显式菜单以所属面板及打开时的有效目标为上下文，不能因弹出菜单短暂抢焦而跨域操作。
- §5 其余四项分别关联 `ID_CMD_ASSET_SHOW_IN_EXPLORER`、`ID_CMD_ASSET_OPEN`、`ID_CMD_ASSET_COPY_PATH`、`ID_CMD_ASSET_REFRESH`。资产打开遇到场景时复用 ED-11 的打开流程。兄弟排序和清除父级使用 `ID_CMD_SCENE_SET_AS_FIRST_SIBLING`、`ID_CMD_SCENE_SET_AS_LAST_SIBLING`、`ID_CMD_SCENE_CLEAR_PARENT`。
- `Ctrl+D` 和场景剪贴板仅用于支持的场景上下文。本期 **Project 不实现资产剪切、复制、粘贴或 Duplicate**；Project 聚焦时 `Ctrl+X/C/V/D` 和对应 Edit 操作均不得落入场景，即使仍有场景选中项。文本框原生编辑不受影响。`Alt+Ctrl+C` 独立执行 Copy Path，只复制路径文本。
- 通过 ED-22 `SelectionManager` 保存带类型的稳定选择（工程代次、文档 ID、对象或资产 UUID，根目录用规范路径）；树控件高亮只作投影。引用旧事件的视图由适配层通知，禁止多处持有独立业务选择。延迟回调只携带值，执行时按当前代次重新解析。

---

## 2. `TinyImGui` 轻量控件增强（供两面板复用）

在 `source/Editor/TinyImGui/` 中做 3 处极小且通用的回调扩展（无业务耦合）：

1. **`ImListItem`**（`ImListWidget.h/.cpp`）：
   - 复用既有高亮，支持从稳定选择恢复；补齐 `drawListMode()`，图标和列表模式统一处理点击；
   - 增加可选双击、右键、拖拽源回调，在 `Selectable` 后、`EndGroup` 或其他 Item 前调用，避免与原 `fireClickedEvent()` 双发；
   - 支持动态设置图标尺寸，绘制与命中区域一起缩放。
2. **`ImTreeNode`**（`ImTreeWidget.h/.cpp`）：
   - 增加可选拖拽回调 `mDragDropCallback`（同时支持 `BeginDragDropSource` 与 `BeginDragDropTarget`，并在节点上方/中间/下方 3 分区绘制插入线预览：上方 25% = 插入为前兄弟、中间 50% = 设为子节点、下方 25% = 插入为后兄弟！）。
3. **`ImTreeWidget` 空白区右键**：
   - 在树列表剩余空白区支持触发 `mBlankAreaRClickedCallback`，方便在空白处右键直接创建顶级物体或取消选中。

---

## 3. `UIHierarchyWindow` 全面接线设计

### 3.1 上下文菜单与 `+` 按钮
- 在 `UIHierarchyView::onCreate()` 构造 `ImContextMenu`（控件 ID `ID_HIERARCHY_CONTEXT_MENU` 待新增，叶子项与主菜单引用同一 `ID_CMD_*`）：
  - `Create Empty` / `Create Empty Child`
  - `3D Object -> Cube / Sphere / Capsule / Cylinder / Quad / Plane`
  - （待 `ED-16` 补入 `Light -> ...`、`Camera`、`Skybox`、`UI -> Canvas`；画布与主菜单共用相机宿主和重复组件检查）
  - 分隔线
  - `Cut` / `Copy` / `Paste` / `Duplicate` 复用 ED-08；`Rename (F2)` / `Delete (Del)` 复用 §1.1 场景命令，事务交给 ED-02。
  - 分隔线
  - `Toggle Active State`
  - `Prefab -> Select Prefab Root / Create Prefab / Extract From Prefab`（仅命中 Prefab 条件时启用）
- **触发点**：
  - `treeNodeRClicked(node)`：经 `SelectionManager` 选中 `node` 对应对象，兼容通知 `kEvtGameObjectSelected`，再弹出 `mContextMenu`；
  - 空白区右键或左上角 `+` 按钮：弹出创建子集菜单，目标父节点默认为场景根。

### 3.2 实时搜索过滤
- 维护 `String mSearchFilter`（转小写）；
- 当 `mSearchFilter` 非空时递归遍历 `mTreeWidget`：
  - 若某节点自身名称包含子串，或任一子孙节点匹配，则 `node->setVisible(true)` 并临时展开祖先节点；否则 `setVisible(false)`；
  - 搜索前保存展开快照；跳转按钮在匹配项间定位，清空后复用 `restoreViewState()` 恢复仍存在的节点，不能用搜索过程覆盖原快照。

### 3.3 双击 / `F2` 原地内联重命名
- 在 `UIHierarchyView` 维护 `UUID mRenamingUUID` 与 `char mRenameBuf[256]`；
- 收到 `Edit -> Rename`（`F2`）或双击已选中节点标签时进入内联编辑：该节点绘制 `ImGui::InputText("##HierarchyRename", ...)` 并自动聚焦（`SetKeyboardFocusHere`）；
- 按 `Enter` 或失焦只提交一次：复核文档、UUID、可编辑性及新名称，通过 `EditorEditService.setProperty` 提交 Name，由 ED-02 捕获旧值、写入并在成功后刷新树和报告 ED-10。`Esc`、切文档或目标失效均取消。

### 3.4 拖拽改父子（Reparent）与同级排序 + 接收 Project 资产拖入
1. **内部节点拖拽（Payload `"T3D_HIERARCHY_GO_UUID"`）**：
   - **循环祖先防呆检查（红线）**：拖放前必须检查目标父节点不能是拖拽节点自身或其任意子孙节点，否则会形成环状树导致无限递归死循环！
   - 依据落点在目标节点的上 25% / 中 50% / 下 25%：
     - **中间 50%**：将 `dragged` 设为 `target` 的最后一个子节点；
     - **上 25% / 下 25%**：以 `target->getParent()` 为新父级，排在 `target` 之前或之后；
   - 按文档 ID 和 UUID 重解源与目标，拒绝场景根、跨文档、只读或已销毁目标。通过 `EditorEditService.setParent` 提交位置和保持世界变换的意图；服务按摘除后的索引规划，不能安全转换则取消。Core 在帧末同步 `TreeNode` 双向链表、`mChildrenUUID` 与活动状态，ED-02 成功后发布历史并报告 ED-10。
2. **外部 Project 资产拖入（复用 [ED-06](ED-06-Editor-Project-To-Inspector-Asset-DragDrop-Design-todo.md) 统一协议 `kAssetDragDropPayloadType = "T3D_ASSET_REF"` / `AssetDragDropPayload`）**：
   - 悬停阶段即校验 `projectEpoch` 与 `assetType`（仅允许 `kPrefab` / `kMesh` 高亮）；落放时再按资产树复核存在性与类型：
     - **`Meta::Type::kPrefab`**：通过 `EditorEditService` 提交源 Prefab UUID 和目标父级，由服务规划实例身份、引用及受控挂载，保留模板映射；
     - **`Meta::Type::kMesh`**：通过同一服务一次创建 `GameObject` + `Transform3D` + `Geometry`（绑定该 Mesh UUID + 默认材质）+ `AabbBound`。两种拖入均在成功后生成一条创建历史。

---

## 4. `UIProjectWindow` 全面接线设计

### 4.1 资产拖拽发射源（由 ED-06 先行落地，本任务直接复用）
Project 右侧 `ImListItem` 的拖拽源回调、值捕获防悬垂规范、`ImAssetDragDrop.h` 统一 POD Payload（`kAssetDragDropPayloadType = "T3D_ASSET_REF"`，含 `projectEpoch` / `uuid[40]` / `assetType`）以及 `ImPropertyDrawer` 类型感知接收端已独立拆分至 **[ED-06](ED-06-Editor-Project-To-Inspector-Asset-DragDrop-Design-todo.md)** 先行落地。本任务在 `UIAssetDetailView` 扩展搜索、Favorites 与列表模式时，保持复用该拖拽源回调并在 `drawListMode()` 中同步挂载，同时在 §3.4(2) 的 Hierarchy 侧复用同一 Payload 接收 `.tprefab` / `.tmesh` 实例化。

### 4.2 左侧 `Favorites` 虚拟分组真实过滤
在 `UIProjectWindow.cpp` 中，将 `Favorites` 子节点打上类型筛选标签（`FavoriteFilter` 枚举，存放在 `UIAssetNode` 中，不依赖 `mAssetNode`）：
- `All Materials` → 递归遍历 `PROJECT_MGR.getAssetRoot()`，收集所有 `Meta::Type::kMaterial` 节点填入右侧 `UIAssetDetailView`；
- `All Models` → 收集所有 `Meta::Type::kMesh`；
- `All Prefabs` → 收集所有 `Meta::Type::kPrefab`；
- `All Scenes` → 收集所有 `Meta::Type::kScene`（建议顺手补齐）；
- `All Textures` → 收集所有 `Meta::Type::kTexture`（建议顺手补齐）。

### 4.3 工具栏 `+`、实时搜索、面包屑与状态栏
- **左上角 `+` 按钮**：复用 `Assets -> Create` 已接入的创建项和启用条件，其他项由对应任务接入。要求有效可写目录；Favorites 虚拟分组不能作为父目录，`C++ Class` 仅允许 `PROJECT_MGR.isCppSourceRoot()` 命中的目录；
- **搜索框**：支持在当前目录（或当输入以 `t:Material` 形式或勾选全局搜时在全工程 `Assets/`）实时过滤右侧 `UIAssetDetailView`；
- **顶部面包屑 `ImTreeBar` 点击**（`UIProjectWindow.cpp:925`）：按稳定目录键重新解析，联动左树、路径栏和列表；不得跨刷新缓存 `AssetNode*`；
- **底部 `UIAssetStatusBar`**：
  - 左侧显示当前选中资产的相对路径（如 `Assets/Materials/Wood.tmat`）与 `UUID` 短码（悬停 Tooltip 显示完整 UUID）；
  - 右侧放置图标缩放滑条（`32px ~ 128px`），拖到最左自动切紧凑列表视图。

### 4.4 右侧资产单击 / 双击 / 右键交互
- **单击**：经 `SelectionManager` 同步资产选择、状态栏和 Inspector。新增按需解析接口，返回的节点只在本轮同步访问有效，当前浏览目录与选择分开保存；
- **双击**：复用 §5.2 `Assets -> Open` 统一分发逻辑；
- **右键**：左右栏均先选择命中项，再弹出菜单；空白或 Favorites 分组不得沿用旧文件目标。右侧菜单与左树、主菜单共用同一套命令。

---

## 5. 对应 6 个缺失 `Assets` 主菜单项逐项实现指导

> `AssetOperations` 为拟新增的业务入口。`AssetNode::getFullPath()` 才是资产本体路径，非根节点的 `getPath()` 是 `.meta` 路径。磁盘操作用规范绝对路径，档案与 ED-11 使用相对 `Assets/` 的路径，Copy Path 使用相对工程根的路径，不混用。

### 5.0 Rename / Delete 共用的文件事务（待实现）

1. **锁定目标并预检**。弹窗只存工程代次、资产 UUID、原相对路径和版本。确认后通过 ED-17 排除构建、导入、重载、保存、工程切换和并发写入，禁止 Play 中修改。重新解析目标并核对本体和 `.meta`、UUID、可写性及子树清单；根、内置、虚拟、只读、越界、符号链接逃逸、源已变化或目标冲突均拒绝。按规范路径组件比较祖先关系，适配大小写规则，不能用字符串前缀误伤同名前缀目录。保护业务源码根 `CppSourceRelativePath` 及其祖先，不允许绕开配置改动。
2. **先接管监控，再动磁盘**。通过档案公开接口扩展事务能力，不让编辑器直接依赖插件私有类。按工程、事务号、旧/新/暂存路径及其子树建立变更范围，和 `MetaFSMonitor` 的回调、待重试及映射读写串行化，等待已在处理的相关变更完成。事务内合并 Rename Old/New、Remove/Add、Modify 及子项乱序/重复通知，不执行默认删旧、生成新或触发 ED-11 重载；无关外部变更照常处理。接口不可用时禁用写操作，不能仅设 UI 布尔值或靠两次改名间隔足够短。
3. **可恢复执行**。在同卷且不受 Assets 监控的独立暂存目录保存事务清单、原路径、UUID、元数据及必要备份；逐步记录已完成的改动，禁止覆盖。文件夹的子项与内部 `.meta` 随目录移动，目录自身旁置的 `.meta` 另行处理。每步检查结果，失败或取消则在保护范围内逆序恢复本体、旁置文件、目录后代、映射及已变更的路径记录。回滚失败保留恢复包与明确路径，阻止继续写入，提示修复或启动时恢复，不能把部分成功报告为完成。
4. **按最终状态提交**。核对磁盘、原 UUID 和子树清单，成批移除旧键、登记新键，同步 `mPathMappings`、`mUUIDMappings`、`mPendingPaths` 及加载资源路径缓存；删除则清理相应键。先移旧再登记，避免 `addPathLUT` 对重复 UUID 保留旧映射。配合 §5.3–5.6 更新文档/配置并验证重建，失败按清单回滚。提交或回滚后同步监控队列，按事务记录和最终文件指纹去重迟到事件，真实外部变化交 ED-11 重新核对，不能按固定时间屏蔽全部事件。成功只发布一次逻辑变更；回滚后若重建过树也须重绑视图，不发送成功消息。

### 5.1 `Assets -> Show in Explorer`（`ID_MENU_ITEM_SHOW_IN_EXPLORER`）
- **启用条件**：选中任意有效 `AssetNode`（文件夹或文件均可，含根目录）。
- **实现**：直接调用 `ED-00` 提供的平台无关接口 `T3D_SYSTEM_SERVICES.revealInFileManager(node->getFullPath())`，由 `T3DPlatform` 底层在对应操作系统文件管理器中高亮选中目标文件/目录（编辑器层零平台分支）。

### 5.2 `Assets -> Open`（`ID_MENU_ITEM_OPEN`）
- **启用条件**：选中存在且可读的真实资产或目录。
- **按 `Meta::Type` 路由**：
  - `kFolder`：进入该子目录（同步左侧树、面包屑与右侧列表）；
  - `kScene`：复用 ED-11 拟新增的 Open 流程 `PROJECT_MGR.openScene(relPath)`，由 ED-10 统一守卫未保存文档，取消或失败保持原文档，不重复弹窗；
  - `.h` / `.cpp` / `.shader` / `.txt` / `.json` / `.rml` / `.rcss`：与 ED-07 共用待扩展的 `ExternalIDELauncher` 文件打开接口，当前 `openSolution` 不是通用文件 API；未配置 IDE 时回退 `T3D_SYSTEM_SERVICES.openFile(fullPath)`；
  - `kPrefab`：当前提示或跳转选中；待 `ED-22` 落地后进入 Prefab 隔离编辑模式；
  - 其他未知类型：直接调用 `T3D_SYSTEM_SERVICES.openFile(fullPath)`。

### 5.3 `Assets -> Rename`（`ID_MENU_ITEM_RENAME_ASSET`，Project 焦点 `F2`）
- 按 §5.0 预检。内联预选文件主体并保留扩展名，文件夹编辑完整名称；拒绝空名、`.`、`..`、分隔符、保留名、非法字符、与本体或旁置文件冲突的名字。仅大小写变化使用唯一中间名并纳入监控范围；平台无法保证时明确拒绝。`Esc` 取消，同名不提交。
- 在事务中将原本体和原 `.meta` 成对移至新路径，不能用新生成的 `.meta` 替代。对目录逐一校验后代 UUID、双向映射及相对路径，任何不一致均回滚。
- **文档及路径联动**：直接命中当前场景、其他打开文档（含 Prefab）或其父目录时，只有所有持有者都能原子迁移路径才允许，否则在动盘前拒绝。按 UUID 和目录边界映射更新 ED-10 文档路径、保存目标、外部版本/恢复记录、标题、ED-11 Recent、构建场景清单、路径型引用及视图位置；保持文档身份、脏状态、Undo 保存点和 `StartupSceneUUID` 不变。不可迁移的引用先阻止并说明，不直接写不存在的 `ProjectManager` 路径成员。源码文件改名后提示检查 include 与重新编译，不声称自动重构。

### 5.4 `Assets -> Delete`（`ID_MENU_ITEM_DELETE_ASSET`，Project 焦点 `Delete`）
- §5.0 外，禁止删除当前或其他打开文档、启动场景、被任务占用的资产及**包含任一受保护目标的父目录**。按 UUID 和路径双重核对；发现受保护依赖无法确认时阻止。列出递归范围、旁置文件及引用影响，说明不进入场景 Undo，显式确认后再复核。
- 先把资产及旁置 `.meta` 移入同一个可恢复暂存包；验证映射、重建结果和关联变更后，使用 ED-00 `Dir::moveToTrash(packagePath)` 对完整包执行一次回收，作为最后的不可逆步骤。不得分两次独立回收。取消、不支持或失败时从暂存/备份还原并提示，禁止静默永久删除。成功后清理 Recent、失效选择和缓存，浏览位置回到最近有效父目录；不能顺带删除其他文档的引用。

### 5.5 `Assets -> Copy Path`（`ID_MENU_ITEM_COPY_PATH`，`Alt+Ctrl+C`）
- **启用条件**：选中工程 `Assets/` 内可解析的真实节点。
- **实现**：将相对于工程目录的规范化路径（如 `Assets/Materials/Wood.tmat`）写入剪贴板 `ImGui::SetClipboardText(relPath.c_str())`，并在 Console 打印一行 Info 提示已复制。

### 5.6 `Assets -> Refresh`（`ID_MENU_ITEM_REFRESH`，`Ctrl+R`）
- **启用条件**：已打开工程、非 Play、无冲突写任务。手动刷新、回前台、重新获焦、文件事务和外部变更合并到同一安全点，禁止在列表遍历或事务中途销毁树。
- `ProjectManager.cpp:1245-1273` 现有 `refreshAssets()` 返回 `void`，直接 `destroy()` → `AssetNode::GC()` → `populate()`，不负责生成缺失 `.meta`、传播 `populate` 失败或派发 `kEvtRefreshAssets`。先由 MetaFS 按策略核对和补齐新资产元数据；已知资产缺失原 `.meta` 时提示恢复，不能盲目生成新 UUID。
- 刷新前保存目录、展开、筛选、选择、锁定目标的稳定键和视图代次，切断树、列表、面包屑、状态栏、Inspector 与异步事件的旧指针；复用 `UIAssetHierarchyView::detachAssetsSubTree()`，将 `kEvtHierarchyNodeClicked` 等延迟消息改为值或做代次失效处理。刷新一开始所有旧 `AssetNode*` 均视为失效，不能在刷新后读取原节点找 UUID。
- 增加可检查的重建结果；成功后统一广播一次 `kEvtRefreshAssets`，去掉前台/焦点事件引起的重复重建。`UIProjectWindow::rebuildViews()` 按新树重新解析并恢复状态；根用规范路径恢复，目标消失则清选并回退有效目录。失败清理半成品、显示可重试状态，文件事务走回滚；真实外部内容变化交 ED-11 帧末处理，不能把 UI 重建当作资源重载。

### 5.7 顺带接通：`GameObject` 层级排序项
复用 §3.4 的层级校验与 Undo，根节点、无效目标及无变化操作禁用：
- `GameObject -> Set as first sibling`（`ID_MENU_ITEM_SET_AS_FIRST_SIBLING`，`Ctrl+=`，移到同级首位）
- `GameObject -> Set as last sibling`（`ID_MENU_ITEM_SET_AS_LAST_SIBLING`，`Ctrl+-`，移到同级末尾）
- `GameObject -> Clear Parent`（`ID_MENU_ITEM_CLEAR_PARENT`，提升至场景根节点下）

---

## 6. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Editor/TinyImGui/Include/ImListWidget.h` & `Source/ImListWidget.cpp` | 修改 | 扩展 `ImListItem` 选中高亮、双击/右键/拖拽源回调、动态图标尺寸 |
| `source/Editor/TinyImGui/Include/ImTreeWidget.h` & `Source/ImTreeWidget.cpp` | 修改 | 扩展 `ImTreeNode` 拖拽源/目标（上/中/下三区指示线）与空白区右键 |
| `source/Editor/TinyEditor/UIHierarchyWindow.h` / `.cpp` | 修改 | 接通 `+`、右键菜单、搜索过滤、内联重命名、拖拽 Reparent/排序、接收 Project 拖入实例化 |
| `source/Editor/TinyEditor/UIProjectWindow.h` / `.cpp` | 修改 | 接通 `+`、搜索、`BeginDragDropSource("T3D_ASSET_UUID")`、Favorites 过滤、面包屑点击、状态栏、双击与完整资产文件操作 |
| `source/Editor/TinyEditor/UIMainWindow.cpp` | 修改 | 接通 `Assets` 6 个文件操作菜单项与 `GameObject` 3 个层级排序菜单项 |
| `TinyEditor/ProjectManager`、`AssetOperations`、`EditorEventDefine.h` | 修改 / 新增 | 稳定键、事务、路径迁移、检查刷新结果、合并事件 |
| `TinyEditor/GUIExtension/ImPropertyDrawer.cpp`、`ExternalIDELauncher` | 修改 | 校验资产类型、统一文件打开 |
| 档案公开接口、`source/Plugins/Archive/MetaFileSystem/` 的 `T3DMetaFSMonitor` 及档案实现 | 扩展 | 抑制与合并事务事件、维护映射和重试、回滚及迟到事件核对 |

---

## 7. 验收测试清单

### 7.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 副本实机验证）

1. **自动化单测（`XXTests`）**：
   - 新增无头单测目标 `EditorAssetFileOpsTests`（置于 `source/Tests/EditorAssetFileOps/`），覆盖 §5.0 文件事务、MetaFS 监控事件抑制与乱序/迟到去重、改名保 UUID、第二步移动失败回滚、受保护目录拦截及刷新稳定键恢复（V8–V11）；同时回归 Core 与 Undo 单测（覆盖 Hierarchy Reparent 与兄弟排序，V3、V12）：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target CoreEditorObjectLifecycleTests EditorUndoRedoTests EditorAssetFileOpsTests
     .\source\bin\Windows\Debug\CoreEditorObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\EditorUndoRedoTests.exe
     .\source\bin\Windows\Debug\EditorAssetFileOpsTests.exe
     ```
2. **`D:\private\TestProj` 实机交互验证（涉及磁盘写删，建议用副本）**：
   - 因本任务覆盖 Rename / Delete 回收站、父目录改名及外部删除测试，**先将 `D:\private\TestProj` 复制为临时副本 `D:\private\TestProj_Verify`**（可按需向副本 `Assets/` 放入 `.tmat`/`.tmesh`/`.tprefab` 测试样本），再启动编辑器逐项验证 V1–V12：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj_Verify -o
     ```
   - 仅验证非破坏性 Hierarchy 交互（搜索、拖拽 Reparent、兄弟排序且不保存）时，也可直接打开 `D:\private\TestProj`（`-n TestProj`）。

### 7.2 验收场景矩阵

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | 拖材质、贴图、网格到合法与错误属性槽，再拖无效或已删除 UUID | 合法引用写入一次并可撤销；无效拖放不修改属性、脏状态或 Undo |
| **V2** | 从 Project 右侧拖拽 `.tprefab` 或 `.tmesh` 到 Hierarchy 某节点上 | 在该节点下正确实例化 Prefab 或 Mesh 物体，且支持 Undo/Redo |
| **V3** | 在 Hierarchy 中拖拽节点到另一节点中间（设子）与上下缘（改顺序），再尝试把父节点拖给自己的子节点 | 正常情况父子与同级顺序准确变化且支持 Undo；拖给自身子孙被安全拦截无死循环 |
| **V4** | 在 Hierarchy 点击 `+`、右键节点、输入搜索词、按 `F2` 重命名 | 全部交互正常；清空搜索词后树展开状态恢复 |
| **V5** | 在 Project 点击 Favorites 下 `All Materials` / `All Models` / `All Prefabs`、点击面包屑、拖动底部图标缩放滑条 | 右侧准确筛选出全工程对应类型资产；面包屑跳转正确；图标平滑缩放 |
| **V6** | 主菜单、左右栏右键和双击执行 Open、定位、`Alt+Ctrl+C`、`Ctrl+R` | 共用启用条件且只执行一次；复制 `Assets/...` 本体路径；场景打开取消/保存失败保留原文档 |
| **V7** | 场景和资产都曾被选中，交叉焦点与悬停测试 Delete/F2；再试文本框、模态、无焦点、空白、只读及 Project 的 `Ctrl+X/C/V/D` | 仅焦点面板的有效对象响应一次；禁用即停止，Project 不触发资产剪贴板、复制副本或任何场景操作 |
| **V8** | 文件和含多级子资产目录改名；在两次移动之间和提交后注入乱序、重复和迟到监控通知 | 原 `.meta` 和全部 UUID 保持；旧映射消失、新映射双向一致；无误重载，真实外部修改仍可见；重启后依然正确 |
| **V9** | 注入第二步移动失败、目标冲突、映射/配置/重建失败、回收站拒绝及回滚失败 | 能回滚时本体、旁置文件、映射与路径记录全部复原；不能恢复时保留恢复包、禁止继续写入并报错，不误报成功或永久删除 |
| **V10** | 删除或改名当前场景、启动场景、Prefab、源码根及其父目录，并测试普通同名前缀目录 | 保护目标不可绕过；允许的改名同步标题、Recent、后代路径和下次保存位置，身份与脏状态不变；普通目录确认后连同 `.meta` 整包回收 |
| **V11** | 搜索、弹窗、拖拽和延迟点击期间交替触发前台、焦点、手动刷新与外部删除 | 合并重建且不访问旧指针；失效回调被拒绝，合法选择与路径恢复，缺失目标清选；重建失败可重试 |
| **V12** | 构建、Play 或切工程期间尝试写入；Hierarchy 执行首末排序、Clear Parent 后 Undo/Redo | 冲突写入禁用，过期确认无效；层级及变换可恢复，场景 Undo 不包含磁盘事务 |
