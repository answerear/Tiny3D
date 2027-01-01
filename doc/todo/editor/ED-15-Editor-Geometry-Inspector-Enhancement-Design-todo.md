# ED-15 设计与实现计划：Geometry Inspector 专项增强（SubMesh 下拉、Bound 播种与资源诊断）

> **对应任务**：`ED-15`（P1 / 阶段 C 协同；依赖 [ED-04](ED-04-Editor-AssetRef-ResourcePrep-And-Geometry-Visibility-Fix-todo.md)，建议在 [ED-05](ED-05-Editor-Asset-Picker-Window-Design-todo.md) / [ED-06](ED-06-Editor-Project-To-Inspector-Asset-DragDrop-Design-todo.md) 之后、与 [ED-14](ED-14-Editor-Component-Dynamic-RTTR-Menu-Design-todo.md) / [ED-16](ED-16-Editor-GameObject-Create-Menu-Design-todo.md) 同期落地）  
> **前置依赖**：[ED-04](ED-04-Editor-AssetRef-ResourcePrep-And-Geometry-Visibility-Fix-todo.md)（资源准备与原子联动 Undo 就绪）、已落地的 `ED-02`（`EditorEditService` 复合事务与组件生命周期操作）  
> **涉及模块**：`source/Editor/TinyEditor/`（复用 Core 既有 `Mesh::getSubMeshes()` 与 `Mesh::getBoundSeed*()` 公开接口，零 Core 破坏性改动）  
> **预估工作量**：1.0 人日  
> **文档状态**：待实施

---

## 1. 背景与现状分析

在 `ED-04` ~ `ED-06` 完成后，用户可以顺畅地为空 `GameObject` 添加 `Geometry` 并通过 Object Picker 或 Project 拖拽选择 Mesh，但 `Geometry` 在 Inspector 中的日常工作流仍有 3 处明显短板：

1. **`SubMesh` 为自由文本输入框，极易填错**：
   - `Geometry::SubMesh`（`T3DGeometry.h:146-151`）是 `String` 属性，目前由 `ImPropertyDrawer::drawString` 绘制为普通 `InputText`；
   - 对包含多个 SubMesh 的复杂 `.tmesh`（如多材质模型），用户根本不知道有哪些合法子网格名称，手动敲错还会触发 `prepareMeshByUUID` 校验失败回滚。
2. **空物体手动加 `Geometry` 时缺少包围体播种入口**：
   - 通过 `GameObject -> 3D Object -> Cube` 创建物体时，`UIHierarchyView::createBound` 会调用 `GameObject::seedBoundFromMesh` 按 Mesh 包围体种子自动创建 `AabbBound / SphereBound / ObbBound` 并绑定到 `geometry->setRenderBound(...)`；
   - 但用户通过「空物体 + Add Component `Geometry` + 选 Mesh」创建物体时没有 `Bound` 组件（虽然渲染端不剔除可见，但后续 `ED-12` Scene 视口射线点选、包围盒高亮、视锥剔除与遮挡剔除都会受影响）。
3. **资源异常缺少内联诊断**：
   - 当场景引用了缺失的 Mesh、SubMesh 名称不匹配、或 SubMesh 引用的 Material 缺失时，目前只在日志中输出错误，Inspector 里看不出具体故障点。

---

## 2. `Geometry.SubMesh` 动态下拉选择设计

文件：`source/Editor/TinyEditor/GUIExtension/ImPropertyDrawer.cpp`

### 2.1 属性分派识别
- 在 `ImPropertyDrawer::drawPropertyValue` 中，当宿主对象派生自 `Geometry`（覆盖 `Geometry` 与 `SkinnedGeometry`）且属性名为 `"SubMesh"` 时，分派至专用绘制函数 `drawGeometrySubMesh(const String &label, const Geometry *geometry, RTTRVariant &value)`。

### 2.2 枚举策略与交互行为
1. **解析当前 `Mesh`**：
   - 优先取 `geometry->getMeshObject()`；若为空但 `geometry->getMeshUUID() != UUID::INVALID`，尝试经 `T3D_MESH_MGR.getResource(meshUUID)` 只读获取（不在每帧 `onGUI` 中做阻塞磁盘 IO）；
2. **无有效 Mesh 时**：
   - 使用 `ImGui::BeginDisabled()` 禁用下拉框，显示 `"None"`（悬停提示 `"Assign a Mesh first"`）；
3. **存在有效 Mesh 时**：
   - 枚举 `mesh->getSubMeshes()` 中的全部 SubMesh 名称（按字典序稳定排序，展示如 `"#0"` 或真实子网格名，并可在右侧灰字附带顶点数/三角形数或材质名提示）；
   - 当前 `SubMesh` 不在列表中时，下拉框头部以警告文案显示 `"Missing (<current>)"`，展开后可一键切回任意合法 SubMesh；
   - 选中新项后返回 `changed = true`，沿用 `drawPropertyValue` 现有通路经 `EditorPropertyHandle::setValue` 提交 `PropertyOp("SubMesh")` → `UndoOperations` 调用 `EditorObjectAccess::prepareComponentResources(comp)` 切换子网格并重建渲染材质，天然支持单步 `Ctrl+Z` / `Ctrl+Y`。

---

## 3. 按 Mesh 播种包围体（Seed Bound from Mesh）辅助功能

文件：`source/Editor/TinyEditor/UIInspectorWindow.cpp`、`source/Editor/TinyEditor/Edit/EditorEditService.h` / `.cpp`

### 3.1 为什么采用显式操作按钮而非「选 Mesh 时静默强加 Bound」
- 用户可能特意不想使用默认包围体，或物体上已有自定义 `Bound`；
- 隐式在属性修改里偷偷新增另一个组件会让 Undo 栈语义变得出人意料；
- 因此在 `Geometry` 组件展开区域底部提供清晰的上下文操作按钮：**`Seed Bound from Mesh`**（若已有 `Bound` 但 `geometry->getRenderBound() == nullptr`，文案显示为 `Bind / Seed Bound` 或提示已存在 `Bound`）。

### 3.2 走 `ED-02` 复合事务，严禁绕过 Undo
在 `EditorEditService` 中新增受控方法（内部用 `ScopedUndoTransaction` 编排，整笔原子提交与回滚）：
```cpp
TResult seedBoundFromGeometryMesh(const DocumentKey &docKey,
    const UUID &ownerId,
    const UUID &geometryComponentId,
    UndoManager::CompletionCallback onComplete = nullptr);
```
1. **前置校验**：
   - 文档可编辑、非 Play 态；
   - 目标 `GameObject` 与 `Geometry` 有效；
   - `Mesh *mesh = geo->getMeshObject()` 非空且 `mesh->getBoundSeedType() != Bound::Type::NONE`；
   - 检查目标 `GameObject` 尚未持有同类 `Bound` 组件（已有 `Bound` 组件时：按钮置灰并给出 Tooltip 说明 `"GameObject already has a Bound component"`，避免覆盖用户手工调过的包围体）。
2. **复合事务编排**：
   - 根据 `mesh->getBoundSeedType()`（`Sphere` / `Aabb` / `Obb` / `Capsule` 等，与 `T3DGameObject.cpp::seedBoundFromMesh` 一致）确定对应 `Bound` 组件 `RTTRType` 与初始种子属性包（`Center`/`Radius`/`Min`/`Max` 等）；
   - 通过 `ComponentLifecycleOp(kAdd)` 创建并挂载该 `Bound` 组件，并设置 `Geometry` 的 `renderBoundUUID` 关联；
   - 失败时由 `UndoOperations` 事务补偿全部回滚，不留孤立组件；成功后一次 `Ctrl+Z` 即可同时移除新增的 `Bound` 与解绑 `renderBound`。

---

## 4. `Geometry` 资源状态内联诊断条

在 `UIInspectorWindow::drawComponent` 绘制完 `Geometry` 的属性之后（与 §3 按钮同属组件底部扩展区，仅当存在问题时显示，正常态保持界面干净）：

| 诊断条件 | 界面提示样式 | 显示文案 |
|----------|--------------|----------|
| `meshUUID != INVALID && geo->getMeshObject() == nullptr` | 错误色（`palette.logError`） | `Mesh asset is missing or failed to load (UUID: ...)` |
| `geo->getMeshObject() != nullptr && geo->getSubMeshObject() == nullptr` | 警告色（`palette.logWarning`） | `SubMesh '<name>' was not found in current Mesh.` |
| `geo->getSubMeshObject() != nullptr && geo->getMaterial() == nullptr` | 警告色（`palette.logWarning`） | `Material for SubMesh '<name>' is not loaded (UUID: ...).` |
| `geo->getMeshObject() != nullptr && owner->getComponents<Bound>().empty()` | 提示色（`ImGui::TextDisabled`） | `No Bound component attached (picking & culling disabled).` + `[Seed Bound from Mesh]` 按钮 |

---

## 5. 与后续任务的协同边界

- **与 `ED-12`（Scene 视口点选与包围盒高亮）**：通过 `Seed Bound from Mesh` 播种后，手工组装的 `Geometry` 物体与 `3D Object -> Cube` 拥有完全一致的 `Bound` 剔除与射线检测能力；
- **与 `ED-14` / `ED-16`**：从 `Component -> Rendering -> Geometry` 添加的组件自动具备完整 SubMesh 下拉、诊断提示与一键播种能力；
- **与 `ED-18`（资产 Inspector）**：后续 `ED-18` 落地后，在 `Geometry` 诊断条的材质区域可进一步扩展「点击定位/编辑该材质」快捷跳转。

---

## 6. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Editor/TinyEditor/GUIExtension/ImPropertyDrawer.h` / `.cpp` | 修改 | 为 `Geometry.SubMesh` 增加 `drawGeometrySubMesh` 动态下拉选择与 Missing 态提示 |
| `source/Editor/TinyEditor/Edit/EditorEditService.h` / `.cpp` | 修改 | 新增 `seedBoundFromGeometryMesh` 原子复合事务入口 |
| `source/Editor/TinyEditor/UIInspectorWindow.cpp` | 修改 | 在 `Geometry` 组件尾部绘制资源内联诊断条与 `[Seed Bound from Mesh]` 按钮 |

---

## 7. 验收测试清单

### 7.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 实机验证）

1. **自动化单测（`XXTests`）**：
   - 在 `EditorUndoRedoTests` 中扩充 `seedBoundFromGeometryMesh` 复合事务与失败补偿、SubMesh 属性变更与 `prepareComponentResources` 同步用例，并回归 Core 编辑器生命周期单测（覆盖 V1、V3、V4）：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target CoreEditorObjectLifecycleTests EditorUndoRedoTests
     .\source\bin\Windows\Debug\CoreEditorObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\EditorUndoRedoTests.exe
     ```
2. **`D:\private\TestProj` 实机交互验证**：
   - 直接打开 `D:\private\TestProj`（`SimpleScene.tscene` 已有 `Cube`/`Plane` 带 `Geometry`+`AabbBound`，`Temp/builtin/` 已有 `cube`/`sphere`/`test-cube.tmesh`），逐项验证 V1–V5（V1 可额外向 `Assets/` 放一份多 SubMesh 的 `.tmesh` 样本验证下拉列表，V5 可在未保存场景下临时构造缺失 UUID 验证诊断条，测毕不保存或还原）：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj -o
     ```

### 7.2 验收场景矩阵

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | 选中已绑定多 SubMesh 网格的 `Geometry` → 点击 `SubMesh` 下拉框切换子网格 | 列出该 Mesh 全部合法 SubMesh；切换后视口几何与材质同步更新，可单步 `Ctrl+Z` 撤销 |
| **V2** | 选中未绑定 Mesh（`MeshUUID == None`）的 `Geometry` | `SubMesh` 控件呈禁用态显示 `"None"`，无法手输非法字符串 |
| **V3** | 空 `GameObject` 挂 `Geometry` 选 `cube` → 点击 `[Seed Bound from Mesh]` | 自动按 `cube` 的包围体种子添加对应 `Bound` 组件并关联 `renderBound`；按 `Ctrl+Z` 一键撤销新增 `Bound` |
| **V4** | 物体已有 `Bound` 时查看 `Geometry` 底部区域 | 不重复添加 `Bound`，提示清晰无误操作 |
| **V5** | 构造引用缺失 Mesh 或缺失 Material 的 `Geometry` 场景对象并在 Inspector 选中 | 底部准确展示对应错误/警告诊断条及缺失资源 UUID，不崩溃 |
