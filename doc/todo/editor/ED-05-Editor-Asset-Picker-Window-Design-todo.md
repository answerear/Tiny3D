# ED-05 设计与实现计划：Unity 风格资产选择弹窗（Object Picker）与 Inspector ObjectField 重构

> **对应任务**：`ED-05`（P0 / 阶段 A-B 前期；依赖 [ED-04](ED-04-Editor-AssetRef-ResourcePrep-And-Geometry-Visibility-Fix-todo.md)，可与 [ED-06](ED-06-Editor-Project-To-Inspector-Asset-DragDrop-Design-todo.md) 并行实施，早于 `ED-07` / `ED-09` / `ED-18` 落地）  
> **前置依赖**：[ED-04](ED-04-Editor-AssetRef-ResourcePrep-And-Geometry-Visibility-Fix-todo.md)（确保选中未载入资产与 `Geometry.MeshUUID` 提交不再静默回滚）、已落地的 `ED-01`（模态弹窗快捷键屏蔽机制已在 `EditorApp.cpp:1073,1106` 就绪）与 `ED-02`  
> **下游复用**：[ED-18 资产 Inspector](ED-18-Editor-Asset-Creation-And-Asset-Inspector-Design-todo.md)（材质 Shader / 纹理槽直接复用本弹窗）、[ED-22 Inspector 进阶](ED-22-Editor-Prefab-Mode-UI-And-Inspector-Advanced-Design-todo.md)（多选混合态槽位复用）  
> **涉及模块**：`source/Editor/TinyEditor/`（零 Core / TinyImGui 破坏性改动）  
> **预估工作量**：1.5 人日  
> **文档状态**：待实施

---

## 1. 现状分析与目标

当前 `source/Editor/TinyEditor/GUIExtension/ImPropertyDrawer.cpp:1115-1239` 的 `drawAssetReference` 仅提供一个紧贴属性行的窄小 `ImGui::BeginPopup("##AssetPicker")` 纯文本列表，存在以下体验短板：

1. **信息维度不足**：只能看到短名（如 `cube`、`test-cube`），无法区分同名资产所在目录，也无法区分来自工程 `Assets/` 还是编辑器 `Built-in`；
2. **浏览效率低**：窗口固定窄小、不可缩放、无类型图标/网格视图、无路径与 UUID 摘要，项目资产增多后难以辨认；
3. **槽位形态不像 Unity ObjectField**：目前整个控件是单个普通按钮，既没有类型小图标、也没有独立的「靶心选择按钮」，选中槽位后也不支持 `Delete / Backspace` 快速清空引用。

**本任务目标**：构建通用的 Unity 风格 **Object Picker 资产选择弹窗（`ImAssetPickerWindow`）** 并重构 Inspector 的资产引用槽位，覆盖全部已识别资产类型（`Mesh`、`Texture`、`Material`、`Shader`、`Skeleton`、`Animation`、`Prefab`、`Scene`）。

---

## 2. Inspector 资产引用槽位（ObjectField）重构

在 `ImPropertyDrawer::drawAssetReference` 中将原有单按钮重构为标准 Unity 式 ObjectField 组合控件（沿用 `beginPropertyRow(label)` 左标签、右控件列对齐）：

```text
MeshUUID        [ [MeshIcon] cube (Mesh)         ] [ ◉ ]
                 |<--------- 槽位主框 --------->|  |选择按钮|
```

1. **槽位主框（占剩余宽度减去右侧按钮宽度）**：
   - 左侧绘制对应 `Meta::Type` 的 16×16 资产小图标（复用 `IM_TEXTURE_MGR` 加载 `ICON_NAME_MESH` / `ICON_NAME_MATERIAL` / `ICON_NAME_TEXTURE` / `ICON_NAME_SHADER` / `ICON_NAME_PREFAB` / `ICON_NAME_SCENE`）；
   - 显示文案规则：
     - `UUID::INVALID` → 弱化色显示 `None (<TypeName>)`（如 `None (Mesh)`）；
     - 已解析资产 → 显示 `<AssetName>`（悬停 Tooltip 显示完整相对路径与来源 `Assets / Built-in`）；
     - 资产缺失 → 告警色显示 `Missing (<ShortUUID>)`（悬停 Tooltip 显示完整 UUID）；
   - **该主框继续作为 `ED-06` 资产拖拽的 `BeginDragDropTarget` 命中区域**；
   - **快捷操作**：
     - 单击槽位主框：选中/聚焦该槽位；在后续 `ED-09` 接入 Project 定位后可扩展为 Ping 高亮资产；
     - 双击槽位主框 或 点击右侧选择按钮 `[◉]`：打开 Object Picker 窗口；
     - 槽位获得焦点（或鼠标悬停且无文本输入激活）时按 `Delete` / `Backspace`：直接将值置为 `UUID::INVALID`（走 `ED-02` + `ED-04` 提交，支持 Undo）。
2. **右侧选择按钮（固定正方形 `GetFrameHeight() × GetFrameHeight()`）**：
   - 统一点击即弹出 `ImAssetPickerWindow`。

---

## 3. 独立资产选择弹窗设计（`ImAssetPickerWindow`）

新增文件：
- `source/Editor/TinyEditor/GUIExtension/ImAssetPickerWindow.h`
- `source/Editor/TinyEditor/GUIExtension/ImAssetPickerWindow.cpp`
- 并在 `source/Editor/TinyEditor/GUIExtension/ImGuiExtension.h` 统一导出（`TinyEditor/CMakeLists.txt` 按目录通配 `GUIExtension/` 自动收录，重跑 CMake 即可纳入工程）。

### 3.1 候选快照与生命周期安全（红线）
- **严禁跨帧持有 `AssetNode *`**：`ProjectManager::applicationFocusGained` / `refreshAssets` 会整棵销毁并重建资产树；
- 打开弹窗当帧从 `PROJECT_MGR.getAssetRoot()` 与 `PROJECT_MGR.getBuiltinAssetRoot()` 递归快照全部匹配 `matchesAssetType(requiredType, meta->getType())` 的候选项，全部存为纯值：
  ```cpp
  struct AssetPickerCandidate
  {
      UUID       uuid         {UUID::INVALID};
      Meta::Type metaType     {Meta::Type::kUnknown};
      String     name         {};            ///< 显示名（Title 为空时退回 Filename）
      String     relativePath {};            ///< 如 "Assets/Models/test-cube.tmesh" 或 "Built-in/meshes/cube.tmesh"
      bool       isBuiltin    {false};       ///< 区分工程资产与内置资产
  };
  ```
- 同时记录打开时的上下文句柄（`ImGuiID ownerFieldID`、`Meta::Type requiredType`、`UUID originalUUID`、`UUID highlightedUUID`），确保：
  - 同一时刻仅有一个活动弹窗；
  - 返回的选中结果只被发起打开的那个属性槽消费（按 `ownerFieldID` 匹配），绝不串槽；
  - 工程关闭或切换时主动关闭弹窗并清空候选快照。

### 3.2 窗口形态与快捷键隔离
- 使用 **`ImGui::BeginPopupModal(windowTitle, &isOpen, ImGuiWindowFlags_None)`**：
  - 标题按类型动态生成：`Select Mesh`、`Select Material`、`Select Texture`、`Select Shader`、`Select Prefab`、`Select Scene` 等；
  - 首次打开居中显示（`ImGuiCond_Appearing`），默认初始尺寸 `520 × 480`，限制最小尺寸 `360 × 320`，允许用户自由拖动与调整大小；
  - **自动无缝对接 `ED-01` 快捷键守卫**：`EditorApp.cpp:1073,1106` 已检查 `ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)`，使用 `BeginPopupModal` 时窗口打开期间以及按 `Esc` / 回车关闭当帧，底层编辑器快捷键（如 `Delete`、`Ctrl+Z`、`F`）均不会穿透误触。

### 3.3 窗口内部三段式布局

```text
+----------------------------------------------------------+
| Select Mesh                                          [x] |
+----------------------------------------------------------+
| [🔍 Search...                     ]  [All][Assets][Built-in] |
+----------------------------------------------------------+
|  +------+  +------+  +------+  +------+                  |
|  | None |  | Icon |  | Icon |  | Icon |                  |
|  |      |  | cube |  |sphere|  |test..|                  |
|  +------+  +------+  +------+  +------+                  |
|  ...（支持滚动，图标滑条拉到最左自动切紧凑单行列表）...       |
+----------------------------------------------------------+
| Assets/Models/test-cube.tmesh  [Copy UUID]   [==o==] 64px|
+----------------------------------------------------------+
|                                       [ Cancel ] [ Select ]|
+----------------------------------------------------------+
```

1. **顶部工具条**：
   - 搜索输入框（`ImGuiTextFilter`）：窗口出现的首帧自动 `ImGui::SetKeyboardFocusHere()`，支持同时匹配 `name` 与 `relativePath`（大小写不敏感）；
   - 来源筛选切换按钮组（`All` / `Assets` / `Built-in`）：高亮当前激活项，方便用户快速只看工程资产或内置几何体。
2. **中间候选区（`ImGui::BeginChild("##AssetPickerContent", ..., ImGuiChildFlags_Border)`）**：
   - 第一项固定为 `None`（`UUID::INVALID`）；
   - 支持 **图标网格视图**（默认 64px，自动按内容区宽度换行，图标居中 + 截断文件名 + 悬停 Tooltip 显示全名与相对路径）与 **紧凑列表视图**（当缩放滑条 ≤ 24px 时自动切换为每行 `16px 图标 + 名称 + 右侧灰字相对路径`）；
   - **图标纹理缓存**：在 `ImAssetPickerWindow` 内按 `Meta::Type` 懒加载并缓存对应的 `ImTextureID`（来自 `IM_TEXTURE_MGR.loadTexture(ICON_NAME_*)`），退出时按需释放，不在绘制循环中反复加载；
   - **键盘导航与鼠标交互**：
     - 单击某项：高亮该项并更新底栏路径/UUID 详情；
     - 双击某项 或 点击 `[Select]` 或 焦点不在搜索框时按 `Enter`：确认选中结果并关闭弹窗；
     - 搜索框中按 `Enter`：若仅剩 1 个筛选结果（或当前有高亮项）直接确认并关闭；
     - 按 `Esc` 或点击 `[Cancel]` / 标题栏关闭按钮：取消关闭，返回 `false`（不改原属性、不产生 Undo 历史）。
3. **底部状态栏与操作栏**：
   - 左侧显示当前高亮项的 `relativePath`（`None` 项显示 `"None"`），右侧附带小按钮复制完整 UUID；
   - 右侧提供缩略图尺寸滑条（`16px ~ 96px`，默认 `64px`，`<= 24px` 切列表模式）；
   - 最底行右对齐 `[Cancel]` 与 `[Select]` 按钮，操作意图清晰无歧义。

> **为什么首期采用「确认后提交」而非「单击即实时写场景」？**  
> 因为在大型工程中逐项浏览未加载的高模 `.tmesh` 时，单击即时加载并提交会造成卡顿且需要引入复杂的预览-取消事务回滚（尤其涉及 `Geometry.MeshUUID` + `SubMesh` 联合切换）。采用「单击看路径详情、双击 / 回车 / 点 Select 一次性提交」既流畅又保证每次打开弹窗最多产生一条干净的 Undo 记录。

---

## 4. 协同与扩展点

- **与 `ED-04` 协作**：弹窗确认返回新 `UUID` 后，`ImPropertyDrawer::drawPropertyValue` 照常走 `EditorPropertyHandle::setValue` → `EditorEditService`（`Geometry.MeshUUID` 自动走 `ED-04` 的 `ComponentSnapshotOp` 原子提交）；
- **与 `ED-06` 协作**：ObjectField 主框预留的 `BeginDragDropTarget` 与 Object Picker 共用同一 `value` 写回出口；
- **与 `ED-18` / `ED-22` 协作**：将 `ImAssetPickerWindow` 设计为独立组件，不绑定 `Component *`，`MaterialAssetInspector` 的 Shader/Texture 槽位与多选混合态属性均可直接调用 `ImAssetPickerWindow::open(...)` / `draw(...)`。

---

## 5. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Editor/TinyEditor/GUIExtension/ImAssetPickerWindow.h` | 新增 | Unity 风格资产选择器声明与候选快照结构 |
| `source/Editor/TinyEditor/GUIExtension/ImAssetPickerWindow.cpp` | 新增 | 搜索、All/Assets/Built-in 筛选、网格/列表双视图、图标缓存、底栏详情与模态生命周期实现 |
| `source/Editor/TinyEditor/GUIExtension/ImGuiExtension.h` | 修改 | 引入 `ImAssetPickerWindow.h` |
| `source/Editor/TinyEditor/GUIExtension/ImPropertyDrawer.cpp` | 修改 | 重构 `drawAssetReference` 为 Unity 式 ObjectField 槽位并接入 `ImAssetPickerWindow` 与 `Delete` 清空 |
| `source/Editor/TinyEditor/EditorApp.cpp`（或 `ProjectManager.cpp`） | 修改 | 工程关闭/退出时调用 `ImAssetPickerWindow::shutdown()` 清理状态与图标引用 |

---

## 6. 验收测试清单

### 6.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 实机验证）

1. **自动化单测（`XXTests`）**：
   - 回归 `CoreEditorObjectLifecycleTests` 与 `EditorUndoRedoTests`（验证经弹窗确认及槽位 `Delete` 清空走 `EditorEditService` 原子提交与单步 Undo/Redo 不破坏底层契约；纯值 `AssetPickerCandidate` 过滤与类型匹配辅助逻辑可并入 `EditorUndoRedoTests` 或新增 `EditorAssetPickerTests`）：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target CoreEditorObjectLifecycleTests EditorUndoRedoTests
     .\source\bin\Windows\Debug\CoreEditorObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\EditorUndoRedoTests.exe
     ```
2. **`D:\private\TestProj` 实机交互验证**：
   - 直接打开 `D:\private\TestProj` 验证 V1–V6（`SimpleScene.tscene` 已有 `Camera`+`Skybox` 与 `Cube`+`Geometry`，`Temp/builtin/` 已有全部内置网格/材质；测试 `Assets` 页签工程资产过滤时可在 `D:\private\TestProj\Assets/` 放一份样本资产，测毕清理且不保存场景）：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj -o
     ```

### 6.2 验收场景矩阵

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | 点击 `Geometry.MeshUUID` 右侧选择按钮或双击槽位 | 弹出居中可缩放的 `Select Mesh` 模态窗口，列出 `None` 及全部工程/内置网格，搜索框自动获焦 |
| **V2** | 切换 `All` / `Assets` / `Built-in` 标签并输入关键词（含路径片段）过滤 | 列表实时准确过滤；底栏准确显示选中项的相对路径与 UUID |
| **V3** | 拖动底栏缩放滑条从 `96px` 拉到 `16px` 再拉回 | 图标网格平滑缩放；拉到最左自动切为紧凑单行列表，不闪烁、不越界 |
| **V4** | 单击高亮 → 双击 / 回车 / 点 `Select` 确认；再测试按 `Esc` / 点 `Cancel` 取消 | 确认时准确写入目标槽位并生成一条 Undo 记录；取消时不修改原值、不污染 Undo 且 `Esc` 不穿透到底层窗口 |
| **V5** | 在窗口打开期间切出编辑器再切回（触发 `ProjectManager` 资产树重建），再选择项确认 | 全程无野指针崩溃，候选快照仍能正确提交选中 UUID |
| **V6** | 分别测试 `Skybox.MaterialUUID`、`Geometry.MeshUUID` 以及槽位 `Delete` 快捷键清空 | 所有支持 `inferAssetType` 的资产槽均显示对应标题与图标，清空可单步 Undo |
