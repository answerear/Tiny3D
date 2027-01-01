# ED-04 设计与实现计划：资产引用资源准备、Geometry 原子联动 Undo 与空对象可见性修复

> **对应任务**：`ED-04`（P0 阻断级修复；紧接已落地的 [ED-01 命令](ED-01-Editor-Shortcut-System-Design-todo.md) / [ED-02 Undo](ED-02-Editor-Undo-Redo-System-Design-todo.md) / [ED-03 菜单治理](ED-03-Editor-Menu-Cleanup-Fixes-And-Help-Menu-todo.md)，作为当前未开工队列的**最高优第 1 项**先行落地）  
> **前置依赖**：仅依赖已落地的 `ED-02`（`EditorEditService` / `UndoOperations` / `EditorObjectAccess`）与现有 `T3D_ASSET_MGR`，**无 `ED-00` 或 Core 重构前置阻塞**  
> **解锁下游**：[ED-05 Object Picker](ED-05-Editor-Asset-Picker-Window-Design-todo.md)、[ED-06 Project 到 Inspector 资产拖拽](ED-06-Editor-Project-To-Inspector-Asset-DragDrop-Design-todo.md)、[ED-15 Geometry Inspector 增强](ED-15-Editor-Geometry-Inspector-Enhancement-Design-todo.md)、[ED-14 Component 动态菜单](ED-14-Editor-Component-Dynamic-RTTR-Menu-Design-todo.md)、[ED-16 GameObject 创建菜单](ED-16-Editor-GameObject-Create-Menu-Design-todo.md)  
> **涉及模块**：`source/Editor/TinyEditor/`（零 Core 源码改动，不破坏 `CoreObjectLifecycleTests` 契约）  
> **预估工作量**：0.5 ~ 1.0 人日  
> **文档状态**：待实施

---

## 1. 问题现象与源码根因核验

当用户在编辑器中执行 **创建空 `GameObject` → Inspector 添加 `Geometry` 组件 → 在 `MeshUUID` 下拉列表选择任意 Mesh** 时，点击选项后控件立刻弹回 `None`，无法选中网格；且即便绕过属性面板给新建空物体绑定网格，Scene / Game 视口也无法渲染该物体。

经源码逐行核验，该问题由 **4 处独立且叠加的缺陷** 造成：

1. **新添加的 `Geometry` 初始 `SubMesh == ""`，单属性校验必然失败并回滚**
   - `ImPropertyDrawer::drawAssetReference` 选中资产后，经 `EditorPropertyHandle::setValue` 生成单条 `PropertyOp("MeshUUID")`；
   - `source/Editor/TinyEditor/Undo/UndoOperations.cpp:947-965` 在写完单个属性后立刻调用 `EditorObjectAccess::prepareComponentResources(comp)`，失败时直接还原该字段；
   - `source/Core/Source/Component/T3DGeometry.cpp:446-455` 的 `Geometry::prepareMeshObject` 是为精确恢复设计的，明确规定 `subMeshName.empty()` 返回 `T3D_ERR_INVALID_PARAM`、找不到同名 SubMesh 返回 `T3D_ERR_NOT_FOUND`（绝不自动退回首个 SubMesh）；
   - 结果：空 `Geometry` 选任何 Mesh（即使已加载如 `cube`）必报 `T3D_ERR_INVALID_PARAM` 并被回滚；已有 `Geometry` 从一个 Mesh 切换到 SubMesh 名不同的另一个 Mesh 时也必报 `T3D_ERR_NOT_FOUND` 并被回滚。

2. **`EditorObjectAccess::prepareComponentResources` 未传 `Archive`，未载入内存的资产永远加载失败**
   - `UndoOperations.cpp` 多处调用 `EditorObjectAccess::prepareComponentResources(comp)` 时均使用默认参数 `archive = nullptr`；
   - `source/Core/Source/Component/T3DGeometry.cpp:516-525` 与 `T3DSkybox.cpp:158-167` 仅在 `archive != nullptr` 时才通过 `T3D_MESH_MGR.loadMesh(archive, uuid)` / `T3D_MATERIAL_MGR.loadMaterial(archive, uuid)` 从档案加载资源；
   - 结果：场景尚未加载过的内置网格（如 `sphere`、`capsule`、`cylinder`）或工程网格（如 `test-cube`）以及 Skybox 材质均会返回 `T3D_ERR_RES_LOAD_FAILED` 并回滚。

3. **新建空 `GameObject` 的 `cameraMask` 为 `0`，绑定 Mesh 后仍会被相机剔除**
   - 引擎 `T3DGameObject.h:684` 默认 `uint32_t mCameraMask {0x1}`，渲染遍历 `T3DGameObject.cpp:934` 执行 `(camera->getCullingMask() & go->getCameraMask()) == 0` 剔除判定；
   - 但 `source/Editor/TinyEditor/Edit/EditorEditService.cpp:48` 的 `buildDefaultNodeSnapshot` 与 `EditorObjectSnapshot.h:205` 的 `NodeRecord::cameraMask` 均为 `0`，`UndoOperations.cpp:248` 按快照覆写 `goPtr->setCameraMask(0)`，导致所有经 `EditorEditService::createGameObject` 创建的节点默认对全部相机不可见。

4. **将 `Geometry.MeshUUID` 选回 `None`（`UUID::INVALID`）或 `ResetComponent` 时不会清空已绑定的运行时网格**
   - `EditorObjectAccess.cpp:455-463` 当 `meshUUID == UUID::INVALID` 时直接返回 `T3D_OK`，未调用 `geo->setMeshObject(nullptr, nullptr)`，旧的 `mMesh / mSubMesh / mMaterial` 依然驻留并继续渲染（与 `Skybox::prepareMaterial(UUID::INVALID)` 行为不一致）。

---

## 2. `EditorObjectAccess::prepareComponentResources` 修复设计

文件：`source/Editor/TinyEditor/Edit/EditorObjectAccess.cpp`

### 2.1 默认回退 `T3D_ASSET_MGR.getArchive()`
- 在 `prepareComponentResources(Component *comp, Archive *archive)` 入口增加档案解析：
  ```cpp
  Archive *effectiveArchive = archive;
  if (effectiveArchive == nullptr && AssetManager::getInstancePtr() != nullptr)
  {
      effectiveArchive = T3D_ASSET_MGR.getArchive();
  }
  ```
- **边界与测试兼容**：
  - 编辑器运行期间 `ProjectManager::mountAssetArchives()` 已向 `T3D_ASSET_MGR` 挂载 `Assets`（优先级 0）、`CompiledShaders`（优先级 1）、`Builtin`（优先级 2）三个档案，按 UUID 可同时解析工程与内置资源；
  - `CoreObjectLifecycleTests::T09` 和 `EditorUndoRedoTests` 不初始化 `AssetManager` 单例（`getInstancePtr() == nullptr`），`effectiveArchive` 保持 `nullptr`，既有精确恢复与失败回滚单元测试行为完全不变。

### 2.2 `Geometry` 清空绑定与加载校验
- 当 `Geometry *geo = dynamic_cast<Geometry *>(comp)` 时：
  - 若 `meshUUID == UUID::INVALID`：
    - 调用 `geo->setMeshObject(nullptr, nullptr)`，显式释放 `mMesh`、`mSubMesh`、克隆 `mMaterial` 与 `mSharedMaterial` 并清空 `mMeshUUID / mSubMeshName`；
    - 返回 `T3D_OK`。
  - 若 `meshUUID != UUID::INVALID`：
    - 调用 `geo->prepareMeshByUUID(meshUUID, geo->getSubMesh(), effectiveArchive)`；
    - 保持 Core 的精确匹配契约不松动（不改 `T3DGeometry.cpp` 的严格校验逻辑）。
- 同步将 `Skybox` 分支中的 `archive` 改为传入 `effectiveArchive`，顺带修通编辑器中尚未预载的 Skybox 材质切换。

---

## 3. `Geometry.MeshUUID` 与 `SubMesh` 原子联动 Undo 设计

文件：`source/Editor/TinyEditor/Edit/EditorEditService.h` / `.cpp`

### 3.1 为什么必须打包为 `ComponentSnapshotOp`（不能拆两条 `PropertyOp`）
- `UndoOperations.cpp:952` 对每条 `PropertyOp` 单独执行完就立刻调 `prepareComponentResources(comp)`：
  - 若 Forward 拆为 `Op1(MeshUUID)` + `Op2(SubMesh)`，执行完 `Op1` 时 `SubMesh` 还是旧值或空串，`Op1` 校验必败；
  - 若 Undo 逆序先执行 `Op2(SubMesh)`，此时 `MeshUUID` 仍是新网格，还原旧 `SubMesh` 时校验同样必败。
- 而 `UndoOpKind::kComponentSnapshot`（`UndoOperations.cpp:1017-1028`）会先通过 `applyPropertyBag` **一次性写入整个差异包（同时含 `MeshUUID` 与 `SubMesh`）**，再统一调用一次 `prepareComponentResources(comp)`；失败时自动用 `bagToRevert` 原子恢复两者并重新准备资源。Forward / Undo / Redo 三条路径完全对称！

### 3.2 `EditorEditService` 统一拦截与专用入口
1. 在 `EditorEditService` 新增语义化辅助方法（同时从 `setProperty` 对 `Geometry::MeshUUID` 透明分流，这样 `ImPropertyDrawer`、Object Picker、`Project` 拖拽、未来多选编辑无需各写一套逻辑）：
   ```cpp
   TResult setGeometryMesh(const DocumentKey &docKey,
       const TArray<PropertyTargetKey> &targets,
       const UUID &newMeshUUID,
       const String &preferredSubMesh = "",
       const String &label = "Edit MeshUUID");
   ```
2. **执行前预检与 `SubMesh` 解析规则**（针对每个目标 `Geometry` 组件）：
   - 先核对文档可编辑性、解析目标 `Geometry *geo`；
   - 读取当前 `oldMeshUUID = geo->getMeshUUID()`、`oldSubMesh = geo->getSubMesh()`；
   - 计算目标 `(targetMeshUUID, targetSubMesh)`：
     - **清空路径**（`newMeshUUID == UUID::INVALID`）：`targetMeshUUID = UUID::INVALID`，`targetSubMesh = ""`；
     - **绑定/切换路径**（`newMeshUUID != UUID::INVALID`）：
       1. 先从 `T3D_MESH_MGR.getResource(newMeshUUID)` 查找，未载入时经 `T3D_ASSET_MGR.loadMesh(newMeshUUID)` 预加载；
       2. 校验结果非空、类型为 `kMesh` 或 `kSkinnedMesh` 且 `mesh->getSubMeshes()` 非空（否则返回 `T3D_ERR_RES_LOAD_FAILED` 并输出明确 `EDITOR_LOG_WARNING`，不生成 Undo 历史）；
       3. 决定 `targetSubMesh` 优先级：
          - 若 `preferredSubMesh` 非空且存在于 `mesh->getSubMeshes()` → 选用 `preferredSubMesh`；
          - 否则若 `oldSubMesh` 非空且存在于 `mesh->getSubMeshes()` → 保留 `oldSubMesh`（同名 SubMesh 切换网格时不意外跳变）；
          - 否则 → 选用 `mesh->getSubMeshes().begin()->first`（内置网格即为 `"#0"`）；
       4. 顺带确认目标 SubMesh 的 `materialUUID` 可被 `T3D_MATERIAL_MGR` 解析或通过 `T3D_ASSET_MGR.getArchive()` 加载（预检失败直接拒绝，不提交无效事务）。
   - 若 `oldMeshUUID == targetMeshUUID && oldSubMesh == targetSubMesh`，跳过该目标（不生成空事务）。
3. **构造 `ComponentSnapshotOp` 提交**：
   - 使用 `EditorObjectSnapshot::encodeVariant` 按 `MeshUUID`（`RefSemantics::kAssetRef`）与 `SubMesh`（`RefSemantics::kPlainValue`）构造 `oldBag` 与 `newBag`，调用 `sortDeterministic()`；
   - 经 `ScopedUndoTransaction` 压入 `UndoOp::makeComponentSnapshot(...)` 并 `commit()`；
   - **副作用收益**：
     - 对 `Geometry` 执行右键 `Reset`（`resetComponent`）时，其默认属性包为 `MeshUUID = INVALID` + `SubMesh = ""`，配合 §2.2 的清空逻辑，`Reset` 与 `Ctrl+Z` 撤回 `Reset` 自动完整工作。

### 3.3 材质着色器关键字核验
- 已核验 `PassInstance::PassInstance` 在创建时会以 `pass->getCurrentKeyword()` 初始化默认变体；在实现测试阶段须实测加载工程 `.tmesh`（如 `test-cube.tmesh`）与 6 种内置 `.tmesh` 后首帧着色是否正常，若存在材质未切换默认关键字导致白模/不绘，则在 `prepareMeshObject` 之后的编辑器加载检查或资产加载路径补充统一验证。

---

## 4. 新建空 `GameObject` 渲染可见性修复

文件：
- `source/Editor/TinyEditor/Edit/EditorObjectSnapshot.h`
- `source/Editor/TinyEditor/Edit/EditorEditService.cpp`

1. 将 `NodeRecord::cameraMask` 默认值从 `0` 改为 `0x1`（与 `T3DGameObject.h:684` 的 `uint32_t mCameraMask {0x1}` 严格一致）：
   ```cpp
   uint32_t cameraMask {0x1};
   ```
2. 将 `EditorEditService.cpp:48` `buildDefaultNodeSnapshot` 中的 `node.cameraMask = 0;` 改为 `node.cameraMask = 0x1;`。
3. **渲染剔除核验**：`T3DGameObject.cpp:948-967` 在目标物体没有任何 `Bound` 组件时直接调用 `pipeline->addRenderable(camera, renderable)` 不剔除。因此修完 `cameraMask` 后，空 `GameObject` 挂 `Geometry` 选好 Mesh 无需额外强制加 `Bound` 即可立即在 Scene / Game 视口渲染（按需播种 `Bound` 由 `ED-15` 提供）。

---

## 5. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Editor/TinyEditor/Edit/EditorObjectAccess.cpp` | 修改 | `prepareComponentResources` 默认回退 `T3D_ASSET_MGR.getArchive()`；`Geometry` UUID 为 `INVALID` 时调用 `setMeshObject(nullptr, nullptr)` 清空绑定 |
| `source/Editor/TinyEditor/Edit/EditorEditService.h` / `.cpp` | 修改 | 1) 修复 `buildDefaultNodeSnapshot` 中 `cameraMask = 0x1`；2) 新增 `setGeometryMesh` 并在 `setProperty` 对 `Geometry.MeshUUID` 分流，预加载 Mesh 解析 `SubMesh` 并通过 `ComponentSnapshotOp` 原子提交 |
| `source/Editor/TinyEditor/Edit/EditorObjectSnapshot.h` | 修改 | `NodeRecord::cameraMask` 默认值修正为 `0x1` |
| `source/Tests/EditorUndoRedo/EditorUndoRedoTests.cpp` | 补充用例 | 补充 `Geometry.MeshUUID` 切换、清空、新建节点默认 `cameraMask` 与 Undo/Redo 回归测试 |

---

## 6. 验收测试清单

### 6.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 实机验证）

1. **自动化单测（`XXTests`）**：
   - 在 `source/Tests/EditorUndoRedo/EditorUndoRedoTests.cpp` 补充 `Geometry.MeshUUID` 原子联动切换、`UUID::INVALID` 清空、新建空节点默认 `cameraMask == 0x1` 与 Undo/Redo 用例，并同步回归 Core 双变体生命周期单测（含 T09 精确恢复契约）：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target CoreObjectLifecycleTests CoreEditorObjectLifecycleTests EditorUndoRedoTests
     .\source\bin\Windows\Debug\CoreObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\CoreEditorObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\EditorUndoRedoTests.exe
     ```
2. **`D:\private\TestProj` 实机交互验证**：
   - 直接打开 `D:\private\TestProj` 执行 V1–V5（`Temp/builtin/` 已内置 `sphere`/`capsule`/`cylinder`/`test-cube.tmesh`；验证 V2 工程侧 `Assets/` 档案 Mesh 时，可先向 `D:\private\TestProj\Assets\Models\` 放入或拷贝一份测试 `.tmesh` 及 `.meta`，测毕清理且不覆盖保存 `SimpleScene.tscene`）：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj -o
     ```

### 6.2 验收场景矩阵

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | 新建空 `GameObject` → Add Component `Geometry` → 选未加载过的内置 Mesh（如 `sphere`、`capsule`、`cylinder`） | `MeshUUID` 立即显示对应名称，`SubMesh` 自动填入 `"#0"`，Scene / Game 视口立刻渲染出正确模型 |
| **V2** | 同上，选择工程资产目录下的 Mesh（如 `test-cube`） | 成功从 `Assets` 档案加载网格与材质并正确渲染 |
| **V3** | 在已有 `Geometry` 上切换至 SubMesh 名称不同的另一个 Mesh | 不会因旧 SubMesh 名不匹配回滚，自动切到新 Mesh 的合法 SubMesh 并刷新画面 |
| **V4** | 将 `MeshUUID` 选回 `None`，或对 `Geometry` 执行右键 `Reset` | 视口中模型立刻消失，`MeshUUID` 变 `None`、`SubMesh` 变空，不残留旧材质/网格 |
| **V5** | 对 V1–V4 连续执行 `Ctrl+Z` / `Ctrl+Y` | 每次 Undo/Redo 原子同步恢复 `MeshUUID`、`SubMesh` 与视口渲染，无残余脏状态或回滚报错 |
| **V6** | 回归运行 `CoreObjectLifecycleTests`（含 T09）与 `EditorUndoRedoTests` | 全部测试用例 100% 通过，不破坏 Core 的精确恢复失败保护契约 |
