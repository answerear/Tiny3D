# ED-06 设计与实现计划：Hierarchy & Project 面板断点接线与 Assets 文件操作菜单

> **对应任务**：`ED-06`（深化并大幅扩展旧草案 `doc/todo/T5-3-Editor-Hierarchy-Project-Wiring-Plan-todo.md`）  
> **前置与协同任务**：`ED-00`（`doc/todo/platform/Platform-Desktop-Shell-And-FileDialog-Interface-Design-todo.md`：`T3D_DESKTOP_SHELL` 跨平台资源管理器定位/打开/回收站）、`ED-01`（`F2` 重命名 / `Del` 删除 / `Ctrl+R` 刷新）、`ED-03`（Hierarchy 重命名/Reparent/创建/删除走 `UndoManager`）、`ED-04`（双击 `.tscene` 走 `PROJECT_MGR.openScene`）  
> **覆盖缺失菜单项**：
> - `Assets -> Show in Explorer`（`ID_MENU_ITEM_SHOW_IN_EXPLORER`）
> - `Assets -> Open`（`ID_MENU_ITEM_OPEN`）
> - `Assets -> Delete`（`ID_MENU_ITEM_ASSETS_DELETE`）
> - `Assets -> Rename`（`ID_MENU_ITEM_ASSETS_RENAME`）
> - `Assets -> Copy Path`（`ID_MENU_ITEM_COPY_PATH`）
> - `Assets -> Refresh`（`ID_MENU_ITEM_REFRESH`，`Ctrl+R`）
> - `GameObject -> Set as first sibling` / `Set as last sibling` / `Clear Parent`（同级排序与层级调整协同）
> - 以及 `Hierarchy` 与 `Project` 两大面板工具栏、右键、拖拽、搜索、Favorites、面包屑与状态栏全部断点  
> **涉及模块**：`source/Editor/TinyImGui/`（`ImListItem` / `ImTreeNode` 拖拽与双击回调扩展）、`source/Editor/TinyEditor/`  
> **预估工作量**：4.0 人日  
> **文档状态**：待实施

---

## 1. 现状分析与源码核验（重点纠偏）

核查 `source/Editor/TinyEditor/UIHierarchyWindow.cpp`、`UIProjectWindow.cpp` 与 `GUIExtension/ImPropertyDrawer.cpp`：

1. **关键实测纠偏：资产拖拽 Payload 格式（`ImPropertyDrawer.cpp:92, 507-524`）**  
   旧草案 `T5-3` 误写为传递 `&uuid, sizeof(UUID)` 二进制结构。实际源码 `ImPropertyDrawer.cpp:510-520` 明确约定：
   - Payload 类型名：`const char * const kAssetPayload = "T3D_ASSET_UUID";`
   - 负载内容：**`UUID::toString()` 的 UTF-8 字符串字节（不含多余 `\0` 或兼容 `String(data, size)`）**，接收端用 `uuid.fromString(text)` 解析！
   - **结论**：只要 Project 侧 `ImListItem` 按 `"T3D_ASSET_UUID"` + `uuid.toString()` 发射，Inspector 中所有资产槽位（Mesh / Material / Texture / Shader / Prefab）**零改动即刻打通**！
2. **`UIHierarchyWindow.cpp` 的 5 处断点**：
   - 工具栏 `+` 按钮回调为空（`:48`）、搜索框只打 Debug 日志（`:64`）、搜索跳转按钮回调为空（`:81`）；
   - 右键 `treeNodeRClicked` 为空（`:450`）；
   - 不支持拖拽改父子（Reparent）与同级排序、不支持原地重命名、不支持从 Project 拖 `.tprefab`/`.tmesh` 实例化进场景。
3. **`UIProjectWindow.cpp` 的 6 处断点**：
   - 工具栏 `+` 按钮为空（`:118`）、搜索框只打日志（`:133`）；
   - 右侧 `ImListItem` 点击只打日志（`:1175`），无双击、无右键、无选中态高亮、无 `BeginDragDropSource`；
   - 左侧 `Favorites`（All Materials / All Models / All Prefabs）点击无过滤逻辑，反而把右侧列表清空；
   - 顶部面包屑 `ImTreeBar` 点击回调为空（`:925`）；
   - 底部 `UIAssetStatusBar` 为空壳。
4. **`Assets` 主菜单 6 个最高频基础文件操作全灰**：`Show in Explorer`、`Open`、`Delete`、`Rename`、`Copy Path`、`Refresh`。

---

## 2. `TinyImGui` 轻量控件增强（供两面板复用）

在 `source/Editor/TinyImGui/` 中做 3 处极小且通用的回调扩展（无业务耦合）：

1. **`ImListItem`**（`ImListWidget.h/.cpp`）：
   - 增加选中态标志 `mSelected` 与高亮底框绘制；
   - 增加可选回调：`mDoubleClickedCallback`、`mRightClickedCallback`、`mDragDropSourceCallback`（在 `ImGui::ImageButton` / `Selectable` 之后立刻调用，使外部能直接在正确 Item 上发起 `ImGui::BeginDragDropSource`）；
   - 支持动态设置图标缩放尺寸 `mIconSize`（默认 `64.0f`，供状态栏缩放滑条联动）。
2. **`ImTreeNode`**（`ImTreeWidget.h/.cpp`）：
   - 增加可选拖拽回调 `mDragDropCallback`（同时支持 `BeginDragDropSource` 与 `BeginDragDropTarget`，并在节点上方/中间/下方 3 分区绘制插入线预览：上方 25% = 插入为前兄弟、中间 50% = 设为子节点、下方 25% = 插入为后兄弟！）。
3. **`ImTreeWidget` 空白区右键**：
   - 在树列表剩余空白区支持触发 `mBlankAreaRClickedCallback`，方便在空白处右键直接创建顶级物体或取消选中。

---

## 3. `UIHierarchyWindow` 全面接线设计

### 3.1 上下文菜单与 `+` 按钮
- 在 `UIHierarchyView::onCreate()` 构造完整的 `ImContextMenu`（`ID_HIERARCHY_CONTEXT_MENU`）：
  - `Create Empty` / `Create Empty Child`
  - `3D Object -> Cube / Sphere / Capsule / Cylinder / Quad / Plane`
  - （待 `ED-08` 补入 `Light -> ...`、`Camera`、`Skybox`、`UI -> Canvas`；画布与主菜单共用相机宿主和重复组件检查）
  - 分隔线
  - `Cut` / `Copy` / `Paste` / `Duplicate` / `Rename (F2)` / `Delete (Del)`（复用 `ED-03` 命令）
  - 分隔线
  - `Toggle Active State`
  - `Prefab -> Select Prefab Root / Create Prefab / Extract From Prefab`（仅命中 Prefab 条件时启用）
- **触发点**：
  - `treeNodeRClicked(node)`：先选中 `node` 并派发 `kEvtGameObjectSelected`，再弹出 `mContextMenu`；
  - 空白区右键或左上角 `+` 按钮：弹出创建子集菜单，目标父节点默认为场景根。

### 3.2 实时搜索过滤
- 维护 `String mSearchFilter`（转小写）；
- 当 `mSearchFilter` 非空时递归遍历 `mTreeWidget`：
  - 若某节点自身名称包含子串，或任一子孙节点匹配，则 `node->setVisible(true)` 并临时展开祖先节点；否则 `setVisible(false)`；
  - 搜索框清空后，通过已有的 `restoreViewState()` 恢复搜索前的折叠状态。

### 3.3 双击 / `F2` 原地内联重命名
- 在 `UIHierarchyView` 维护 `UUID mRenamingUUID` 与 `char mRenameBuf[256]`；
- 收到 `Edit -> Rename`（`F2`）或双击已选中节点标签时进入内联编辑：该节点绘制 `ImGui::InputText("##HierarchyRename", ...)` 并自动聚焦（`SetKeyboardFocusHere`）；
- 按 `Enter` 或失焦确认：若新名称非空且有变化，通过 `UNDO_MGR.recordPropertyChange("Rename", go, nullptr, "Name", oldName, newName)` 修改并同步刷新节点文本；按 `Esc` 放弃。

### 3.4 拖拽改父子（Reparent）与同级排序 + 接收 Project 资产拖入
1. **内部节点拖拽（Payload `"T3D_HIERARCHY_GO_UUID"`）**：
   - **循环祖先防呆检查（红线）**：拖放前必须检查目标父节点不能是拖拽节点自身或其任意子孙节点，否则会形成环状树导致无限递归死循环！
   - 依据落点在目标节点的上 25% / 中 50% / 下 25%：
     - **中间 50%**：将 `dragged` 设为 `target` 的最后一个子节点；
     - **上 25% / 下 25%**：将 `dragged` 设为 `target->getParent()` 的子节点，并排在 `target` 之前或之后（使用 `ED-03` 中的 `attachChildAtIndex` 同步维护 `TreeNode` 双向链表与 `mChildrenUUID`）；
   - 通过 `ScopedUndoTransaction("Reparent " + go->getName())` 录制 `HierarchyReparentOp`（同时触发 `syncHierarchyActiveState()` 与 `kEvtModifyScene`）。
2. **外部 Project 资产拖入（Payload `"T3D_ASSET_UUID"`）**：
   - 接收到资产 UUID 后，通过 `AssetNode` 查找其 `Meta::Type`：
     - **`Meta::Type::kPrefab`**：加载对应 `Prefab`，调用 `prefab->instantiate(currentScene, targetParentNode)`，挂入场景并录制 `GameObjectLifecycleOp(kCreate)`；
     - **`Meta::Type::kMesh`**：创建新 `GameObject` + `Transform3D` + `Geometry`（绑定该 Mesh UUID + 默认材质）+ `AabbBound`，挂入场景并录制 `GameObjectLifecycleOp(kCreate)`。

---

## 4. `UIProjectWindow` 全面接线设计

### 4.1 资产拖拽发射源（打通 Inspector & Hierarchy）
在 `UIAssetDetailView::createListItem(AssetNode *node)` 注册 `dragDropSourceCallback`：
```cpp
if (meta != nullptr && meta->getType() != Meta::Type::kFolder)
{
    if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
    {
        const String uuidStr = meta->getUUID().toString();
        // 严格匹配 ImPropertyDrawer.cpp:510 的 UTF-8 字符串格式
        ImGui::SetDragDropPayload("T3D_ASSET_UUID", uuidStr.data(), uuidStr.size());
        ImGui::Text("[%s] %s", Meta::toTypeString(meta->getType()).c_str(), node->getTitle().c_str());
        ImGui::EndDragDropSource();
    }
}
```
> **注意**：`uuidStr.size()` 不含末尾 `\0`，与 `ImPropertyDrawer.cpp:517` 的 `String(data, DataSize)` 精确匹配！

### 4.2 左侧 `Favorites` 虚拟分组真实过滤
在 `UIProjectWindow.cpp` 中，将 `Favorites` 子节点打上类型筛选标签（`FavoriteFilter` 枚举，存放在 `UIAssetNode` 中，不依赖 `mAssetNode`）：
- `All Materials` → 递归遍历 `PROJECT_MGR.getAssetRoot()`，收集所有 `Meta::Type::kMaterial` 节点填入右侧 `UIAssetDetailView`；
- `All Models` → 收集所有 `Meta::Type::kMesh`；
- `All Prefabs` → 收集所有 `Meta::Type::kPrefab`；
- `All Scenes` → 收集所有 `Meta::Type::kScene`（建议顺手补齐）；
- `All Textures` → 收集所有 `Meta::Type::kTexture`（建议顺手补齐）。

### 4.3 工具栏 `+`、实时搜索、面包屑与状态栏
- **左上角 `+` 按钮**：弹出与 `Assets -> Create` 同步的创建菜单（`Folder`、`C++ Class`、`Scene`，以及后续 `ED-10` 新增的 `Material` / `Shader` / `UI Document`），以当前左侧选中目录为父目录（若当前在 Favorites，回落到 `Assets` 根目录）；
- **搜索框**：支持在当前目录（或当输入以 `t:Material` 形式或勾选全局搜时在全工程 `Assets/`）实时过滤右侧 `UIAssetDetailView`；
- **顶部面包屑 `ImTreeBar` 点击**（`UIProjectWindow.cpp:925`）：每个面包屑节点携带对应 `AssetNode*`，点击后立即同步左侧树选中项并刷新右侧列表；
- **底部 `UIAssetStatusBar`**：
  - 左侧显示当前选中资产的相对路径（如 `Assets/Materials/Wood.tmat`）与 `UUID` 短码（悬停 Tooltip 显示完整 UUID）；
  - 右侧放置图标缩放滑条（`32px ~ 128px`），拖到最左自动切紧凑列表视图。

### 4.4 右侧资产单击 / 双击 / 右键交互
- **单击**：高亮选中项，更新底部状态栏与 `UIProjectWindow::getSelectedAssetNode()`（供主菜单 `Assets -> *` 及后续 `ED-10` 资产 Inspector 联动）；
- **双击**：复用 §5.2 `Assets -> Open` 统一分发逻辑；
- **右键**：弹出资产上下文菜单（与主菜单 `Assets` 文件操作完全共用同一套 Handler）。

---

## 5. 对应 6 个缺失 `Assets` 主菜单项逐项实现指导

> **架构原则**：主菜单 `Assets -> *` 与 Project 面板左右两栏的右键菜单**必须共用同一套业务执行函数**（封装在 `UIProjectWindow` 或独立 `AssetOperations` 助手中，统一检查 `getSelectedAssetNode()`），避免两套代码分叉！

### 5.1 `Assets -> Show in Explorer`（`ID_MENU_ITEM_SHOW_IN_EXPLORER`）
- **启用条件**：选中任意有效 `AssetNode`（文件夹或文件均可，含根目录）。
- **实现**：直接调用 `ED-00` 提供的平台无关接口 `T3D_DESKTOP_SHELL.revealInFileManager(node->getFullPath())`，由 `T3DPlatform` 底层在对应操作系统文件管理器中高亮选中目标文件/目录（编辑器层零平台分支）。

### 5.2 `Assets -> Open`（`ID_MENU_ITEM_OPEN`）
- **启用条件**：选中任意有效 `AssetNode`。
- **按 `Meta::Type` 路由**：
  - `kFolder`：进入该子目录（同步左侧树、面包屑与右侧列表）；
  - `kScene`：触发 `ED-04` 的 `guardUnsavedScene` 后调用 `PROJECT_MGR.openScene(relPath)`；
  - `.h` / `.cpp` / `.shader` / `.txt` / `.json` / `.rml` / `.rcss`：优先通过 `ExternalIDELauncher` 用配置的外部 IDE 打开，未配置外部 IDE 时回退 `T3D_DESKTOP_SHELL.openFile(fullPath)`；
  - `kPrefab`：当前提示或跳转选中；待 `ED-15` 落地后进入 Prefab 隔离编辑模式；
  - 其他未知类型：直接调用 `T3D_DESKTOP_SHELL.openFile(fullPath)`。

### 5.3 `Assets -> Rename`（`ID_MENU_ITEM_ASSETS_RENAME`，`F2`）
- **启用条件**：选中非根 `AssetNode`（不能重命名 `Assets` 根目录本身），且非内置只读资产（`!isBuiltinAsset(node)`），且 `!PLAY_MODE_CTRL.isPlaying()`。
- **实现与关键红线**：
  1. 弹出重命名输入框（或右侧项内联 `InputText`），自动预选不含扩展名的文件名主体（`title`）；
  2. 校验文件名合法性（禁止 `/ \ : * ? " < > |`、禁止空名、禁止同目录重名）；
  3. **磁盘同步改名规则（极关键！）**：
     - 同时把 `<oldPath>` 重命名为 `<newPath>`，**并且把 `<oldPath>.meta` 重命名为 `<newPath>.meta`**！
     - 这样该资产的 **`UUID` 100% 保持不变**，场景中所有通过 UUID 引用该材质/贴图/网格/Prefab 的组件不会断链！
  4. 若重命名的是当前正在打开的场景 `.tscene`，同步更新 `PROJECT_MGR.mCurrentScenePath` 与主窗口标题；
  5. 若重命名的是 `.h` / `.cpp`，提示用户可按需触发 `Compile C++`；
  6. 调用 `PROJECT_MGR.refreshAssets()` 并派发 `kEvtRefreshAssets`。

### 5.4 `Assets -> Delete`（`ID_MENU_ITEM_ASSETS_DELETE`，`Delete`）
- **启用条件**：选中非根、非内置 `AssetNode`，且 `!PLAY_MODE_CTRL.isPlaying()`。
- **实现与安全保护**：
  1. **强确认弹窗**：文件删除直接作用于磁盘（不入场景 Undo 栈），必须弹出 `ImMessageBox` 明确列出待删路径（若是文件夹则提示“将递归删除其下所有文件”）；
  2. 若待删文件正好是当前打开的 `.tscene`，阻止删除并提示“无法删除当前正在编辑的场景”；
  3. 执行安全磁盘删除：调用 `ED-00` 提供的 `T3D_DESKTOP_SHELL.moveToTrash(fullPath)` 与 `T3D_DESKTOP_SHELL.moveToTrash(metaFullPath)` 将资产及其 `.meta` 一并移入系统回收站（若当前平台返回 `T3D_ERR_NOT_SUPPORT`，在确认弹窗提示后回退 `Dir::remove` / `Dir::removeDir`）；
  4. 清空 Project 选中态，调用 `PROJECT_MGR.refreshAssets()` 并派发 `kEvtRefreshAssets`。

### 5.5 `Assets -> Copy Path`（`ID_MENU_ITEM_COPY_PATH`）
- **启用条件**：选中任意有效 `AssetNode`。
- **实现**：将相对于工程目录的规范化路径（如 `Assets/Materials/Wood.tmat`）写入剪贴板 `ImGui::SetClipboardText(relPath.c_str())`，并在 Console 打印一行 Info 提示已复制。

### 5.6 `Assets -> Refresh`（`ID_MENU_ITEM_REFRESH`，`Ctrl+R`）
- **启用条件**：`PROJECT_MGR.isProjectOpened() && !PLAY_MODE_CTRL.isPlaying()`。
- **实现**：
  1. 调用 `PROJECT_MGR.refreshAssets()` 重新扫描磁盘 `Assets/` 并补齐缺失的 `.meta`；
  2. 广播 `kEvtRefreshAssets` 刷新 Project 左右视图（尽量保持当前目录路径展开与选中态不丢失）；
  3. 若发现已加载资源时间戳更新，复用 `ED-04` 的热重载通道在帧末刷新对应内存资源。

### 5.7 顺带接通：`GameObject` 层级排序项
配合 §3.4 的 `attachChildAtIndex` 与 `HierarchyReparentOp`，零额外成本顺手接通：
- `GameObject -> Set as first sibling`（将选中节点移到同级 index = 0）
- `GameObject -> Set as last sibling`（将选中节点移到同级末尾）
- `GameObject -> Clear Parent`（将选中节点提升挂到场景根节点下）

---

## 6. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Editor/TinyImGui/Include/ImListWidget.h` & `Source/ImListWidget.cpp` | 修改 | 扩展 `ImListItem` 选中高亮、双击/右键/拖拽源回调、动态图标尺寸 |
| `source/Editor/TinyImGui/Include/ImTreeWidget.h` & `Source/ImTreeWidget.cpp` | 修改 | 扩展 `ImTreeNode` 拖拽源/目标（上/中/下三区指示线）与空白区右键 |
| `source/Editor/TinyEditor/UIHierarchyWindow.h` / `.cpp` | 修改 | 接通 `+`、右键菜单、搜索过滤、内联重命名、拖拽 Reparent/排序、接收 Project 拖入实例化 |
| `source/Editor/TinyEditor/UIProjectWindow.h` / `.cpp` | 修改 | 接通 `+`、搜索、`BeginDragDropSource("T3D_ASSET_UUID")`、Favorites 过滤、面包屑点击、状态栏、双击与完整资产文件操作 |
| `source/Editor/TinyEditor/UIMainWindow.cpp` | 修改 | 接通 `Assets` 6 个文件操作菜单项与 `GameObject` 3 个层级排序菜单项 |
| `source/Editor/TinyEditor/ProjectManager.h` / `.cpp` | 修改 | 补齐 `renameAsset(node, newName)` 与 `deleteAsset(node)`（带 `.meta` 联动） |

---

## 7. 验收测试清单

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | 从 Project 右侧拖拽 `.tmat` / `.ttex` / `.tmesh` 到 Inspector 对应属性槽 | 槽位高亮接收，属性即时更新、画面立即生效，且可按 `Ctrl+Z` 撤销 |
| **V2** | 从 Project 右侧拖拽 `.tprefab` 或 `.tmesh` 到 Hierarchy 某节点上 | 在该节点下正确实例化 Prefab 或 Mesh 物体，且支持 Undo/Redo |
| **V3** | 在 Hierarchy 中拖拽节点到另一节点中间（设子）与上下缘（改顺序），再尝试把父节点拖给自己的子节点 | 正常情况父子与同级顺序准确变化且支持 Undo；拖给自身子孙被安全拦截无死循环 |
| **V4** | 在 Hierarchy 点击 `+`、右键节点、输入搜索词、按 `F2` 重命名 | 全部交互正常；清空搜索词后树展开状态恢复 |
| **V5** | 在 Project 点击 Favorites 下 `All Materials` / `All Models` / `All Prefabs`、点击面包屑、拖动底部图标缩放滑条 | 右侧准确筛选出全工程对应类型资产；面包屑跳转正确；图标平滑缩放 |
| **V6** | 对任意材质资产依次测试 `Show in Explorer`、`Copy Path`、`Rename`、`Refresh`、`Delete` | 资源管理器高亮定位准确；重命名同步改 `.meta` 且场景引用不断链；删除有二次确认并送入回收站同时清理 `.meta` |
