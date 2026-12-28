# ED-08 设计与实现计划：GameObject 创建菜单补全（Camera / 4 类 Light / Skybox / UI Canvas / Empty Child）

> **对应任务**：`ED-08`（覆盖并大幅扩展原 `T5-4`）  
> **协同任务**：`ED-03`（节点与组件撤销）、`ED-09`（组件目录与宿主校验）、`ED-13`（收敛几何体创建）
> **覆盖缺失菜单项**：
> - `GameObject -> Create Empty Child`（`ID_MENU_ITEM_CREATE_EMPTY_CHILD`，`Alt+Shift+N`）
> - `GameObject -> Create Empty Parent`（`ID_MENU_ITEM_CREATE_EMPTY_PARENT`）
> - `GameObject -> Light -> Directional Light / Point Light / Spot Light / Ambient Light`
> - `GameObject -> Camera`（`ID_MENU_ITEM_CAMERA`）
> - `GameObject -> Skybox`（新增 ID：`ID_MENU_ITEM_CREATE_SKYBOX`）
> - `GameObject -> UI -> Canvas`（新增 ID：`ID_MENU_ITEM_CREATE_UI_CANVAS`）
> - `GameObject -> Center On Children`（`ID_MENU_ITEM_CENTER_ON_CHILDREN`）
> - `GameObject -> Make Parent`（`ID_MENU_ITEM_MAKE_PARENT`）  
> **涉及模块**：`source/Editor/TinyEditor/`；画布入口依赖 ED-09 的组件目录及后端提供的用途元数据，不新增 Core API。
> **预估工作量**：1.5 人日  
> **文档状态**：待实施

---

## 1. 现状分析与源码核验

1. **引擎侧目标组件均已就绪**：
   - `Camera`（`source/Core/Include/Component/T3DCamera.h`）
   - `DirectionalLight` / `PointLight` / `SpotLight` / `AmbientLight`（`source/Core/Include/Light/T3D*Light.h`）
   - `Skybox`（`source/Core/Include/Component/T3DSkybox.h`，且 `ProjectManager::BUILTIN_SKYBOX_MATERIAL_NAME` 已定义内置天空盒材质名！）
   - 当前 UI 后端已注册可序列化的画布组件，尚未声明供通用菜单识别的画布用途。
2. **场景编辑与运行时 UI 分离**：
   - 此菜单添加可保存、可撤销的场景组件。`UISystem::createCanvas` 创建的是业务持有的运行时画布，不能用来保存场景，也不会接管已有组件。详见 [Core UI 契约 §2.2](../UI-System-Interface-Design-todo.md)。
   - 菜单只向 [ED-09 组件目录](ED-09-Editor-Component-Dynamic-RTTR-Menu-Design-todo.md) 查询画布候选。不得包含或链接后端、拼接类型名、按固定名称查询 RTTR 或访问原生 Context。
3. **`UIHierarchyWindow.cpp` 样板代码收敛**：
   - 现有 `Create Empty` 与几何体创建统一收敛到 `createGameObjectUnder(TransformNode *parent, const String &baseName, const SetupFunc &setup)`：负责生成同级不重名名称、挂入父节点、录制 ED-03 `GameObjectLifecycleOp(kCreate)`，更新 Hierarchy、选择与 Inspector。
   - Skybox、Canvas 都是为已有宿主添加组件，复用 ED-09 添加命令，不能走新建节点工厂。成功后才经 ED-19 `EditorDocumentManager` 标记当前场景文档已修改。

---

## 2. 逐个缺失菜单项实现指导

顶栏、Hierarchy 右键、`+` 与快捷键通过 ED-01 唯一的 `ImShortcutManager` 执行同一命令。通用条件：工程与可写场景已打开、`EDITOR_SCENE.getRootGameObject()` 有效、非 Play（含暂停）且不在模式切换中。执行前重新解析目标 UUID 并检查文档是否仍匹配。

按 ED-01 方式 A，菜单 ID 只标识显示项。三种空对象操作分别关联 `ID_CMD_SCENE_CREATE_EMPTY`、`ID_CMD_SCENE_CREATE_EMPTY_CHILD`、`ID_CMD_SCENE_CREATE_EMPTY_PARENT`。Camera、Skybox、UI Canvas 分别关联 `ID_CMD_SCENE_CREATE_CAMERA`、`ID_CMD_SCENE_CREATE_SKYBOX`、`ID_CMD_SCENE_CREATE_UI_CANVAS`。Center On Children、Make Parent 使用 `ID_CMD_SCENE_CENTER_ON_CHILDREN`、`ID_CMD_SCENE_MAKE_PARENT`，后者与 ED-15 共用。

### 2.1 `Create Empty` / `Create Empty Child` / `Create Empty Parent`

| 菜单项 | 父节点选择规则 | 实现细节 |
|--------|---------------|----------|
| **`Create Empty`** (`Ctrl+Shift+N`) | 若无选中或选中场景根 → 挂场景根下；若选中普通节点 → 挂**同级父节点**下（与 Unity 顶部菜单一致） | 创建 `"GameObject"` + `Transform3D` |
| **`Create Empty Child`** (`Alt+Shift+N`) | 必须已选中一个节点（含场景根）；挂为选中节点的**子节点** | 创建 `"GameObject"` + `Transform3D` 挂于选中节点下，自动展开选中节点 |
| **`Create Empty Parent`** | 必须已选中一个非根 `GameObject` | 在一个 `ScopedUndoTransaction("Create Empty Parent")` 中：<br/>1) 在选中节点的原父节点同级位置创建新空节点 `newParent`（世界位置取选中节点当前世界位置）；<br/>2) 将选中节点 Reparent 到 `newParent` 下（局部位置归零保持世界位置不变！）；<br/>3) 选中 `newParent` |

### 2.2 `GameObject -> Light -> 4 类光源`

在 `UIEditorWidgetID.h` 新增下表 4 个控件 ID，依次关联 `ID_CMD_SCENE_CREATE_DIRECTIONAL_LIGHT`、`ID_CMD_SCENE_CREATE_POINT_LIGHT`、`ID_CMD_SCENE_CREATE_SPOT_LIGHT`、`ID_CMD_SCENE_CREATE_AMBIENT_LIGHT`。`ID_MENU_ITEM_LIGHT` 改为可用 Popup 父菜单，自身无命令；Hierarchy 右键和 `+` 按钮菜单复用叶子命令。

| 子菜单项 | 新增 ID | 组件与合理默认参数 |
|----------|---------|-------------------|
| `Directional Light` | `ID_MENU_ITEM_CREATE_DIRECTIONAL_LIGHT` | `Transform3D`（默认欧拉角旋转 `X = 50°, Y = -30°, Z = 0°`，光照斜向下，立竿见影）+ `DirectionalLight`（白光、默认强度 `1.0f`） |
| `Point Light` | `ID_MENU_ITEM_CREATE_POINT_LIGHT` | `Transform3D`（默认位置 `(0, 2, 0)`）+ `PointLight`（默认衰减常数 `1.0 / 0.09 / 0.032` 或组件默认有效半径） |
| `Spot Light` | `ID_MENU_ITEM_CREATE_SPOT_LIGHT` | `Transform3D`（位置 `(0, 3, 0)`、向下俯仰）+ `SpotLight`（默认内切角 `25°`、外切角 `35°`） |
| `Ambient Light` | `ID_MENU_ITEM_CREATE_AMBIENT_LIGHT` | `Transform3D` + `AmbientLight`（柔和暖灰环境光，如 `(0.25, 0.25, 0.28)`） |

### 2.3 `GameObject -> Camera`（`ID_MENU_ITEM_CAMERA`）
- 创建 `"Camera"` + `Transform3D`（默认位置 `(0, 1, -5)` 朝向原点）+ `Camera` + `FrustumBound`；
- 继承 `T3D_AGENT.getSettings().renderSettings` 中的默认 `defaultTransparentMode` 与 `useReversedZ`；
- 设置默认透视参数：`fovY = 60°`, `near = 0.1f`, `far = 1000.0f`；
- **关键绑定**：使用 ED-07 的 Game RT 绑定流程。当前 `bindGameRenderTarget()` 在目标为空时直接返回，且只设 RT；需先在安全点 `ensureGameRenderTarget()`，再绑定并按实际尺寸同步宽高比。重做时同样补绑，RT 不入序列化。

### 2.4 `GameObject -> Skybox`（新增 `ID_MENU_ITEM_CREATE_SKYBOX`）
1. **确定唯一宿主**：选中带 `Camera` 的运行场景节点时添加至相机本身；否则（含无选择、选中普通节点）明确显示“添加至场景根”，目标为 `EDITOR_SCENE.getRootGameObject()`。不新建独立 Skybox 节点，也不挂在普通节点、相机子节点或编辑器辅助根上。若执行时原目标失效则取消，不静默改挂其他宿主。
2. **添加与初始化**：复用 ED-09 校验；已有 `Skybox`（包括禁用、空材质）时定位已有组件，不覆盖、不重复添加。按 `ProjectManager` 默认场景的做法先 `T3D_ASSET_MGR.loadMaterial(ProjectManager::BUILTIN_SKYBOX_MATERIAL_NAME)`，成功后添加组件并调用 `Skybox::setMaterial()` 同步缓存和 UUID。`onLoadResource` 是受保护的生命周期回调。加载或添加失败时提示原因，不留半成品、不标脏。成功后对初始化完成的组件记录一次 `ComponentLifecycleOp(kAdd)`，重做恢复材质。
3. **显示条件**：`ForwardRenderPipeline::resolveSkyboxMaterial` 优先取相机上启用且有材质的组件，其次取根节点的有效组件。仅 `Camera::ClearFlags::kSkybox` 请求绘制天空盒；无有效材质时回退纯色。对其他清屏模式提示用户，不擅改相机或承诺所有视口同步显示。ED-16 Lighting 共用上述规则。

### 2.5 `GameObject -> UI -> Canvas`（新增 `ID_MENU_ITEM_CREATE_UI_CANVAS`）

1. **选择宿主**：在通用启用条件之外，必须选中带 `Camera` 的节点。未选中相机时提示先按 §2.3 创建或选择相机。不要创建空的 `UI Canvas` 节点，也不要把画布挂到相机子节点；当前后端只绘制与相机同一节点的画布。
2. **查找候选**：检查 `T3D_AGENT.getUISystem()` 及组件目录中的画布用途。无后端、无唯一候选或相机已有画布时置灰并说明原因。元数据尚未接入时保持置灰。
3. **添加组件**：执行时重新核验选中对象和候选，通过 ED-09 与 Inspector 共用的添加命令把组件挂到相机本身。成功后记一条 `ComponentLifecycleOp(kAdd)`、标记场景已修改并展开属性；失败不改场景。文档资源由 [ED-10](ED-10-Editor-Asset-Creation-And-Asset-Inspector-Design-todo.md) 创建。

### 2.6 `GameObject -> Center On Children`（`ID_MENU_ITEM_CENTER_ON_CHILDREN`）
- **启用条件**：选中非根 `GameObject`，且其 `TransformNode` 至少有 1 个子节点，且非 Play 态。
- **实现**：
  1. 计算所有直接子节点世界坐标的几何中心 `avgWorldPos`；
  2. 记录偏移 `worldDelta = avgWorldPos - parentWorldPos`；
  3. 在 1 个 `ScopedUndoTransaction("Center On Children")` 内：将父节点移至 `avgWorldPos`，同时将每个直接子节点的世界位置保持原位（反算各自新局部 `Position`），这样视觉上子物体纹丝不动，而父节点枢轴精准归中！

### 2.7 `GameObject -> Make Parent`（`ID_MENU_ITEM_MAKE_PARENT`）
- ED-15 `SelectionManager` 接入前置灰；接入后至少选中两个有效节点，以活动对象为父节点，拒绝根节点重挂及祖先环。保持世界变换，在同一事务写入 `HierarchyReparentOp`。

---

## 3. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Editor/TinyEditor/UIEditorWidgetID.h`、`EditorCommandID.h` | 修改 | 分别维护菜单控件 ID 与本节行为的命令 ID |
| `source/Editor/TinyEditor/UIMainWindow.cpp` | 修改 | 注册并装配 `GameObject` 菜单下的新项与子菜单 |
| `source/Editor/TinyEditor/ComponentCatalog.*` 与共享添加命令 | 配合 ED-09 | 校验 Skybox / Canvas 宿主，统一初始化和撤销 |
| `source/Editor/TinyEditor/UIHierarchyWindow.h` / `.cpp` | 修改 | 抽出统一 `createGameObjectUnder` 工厂；实现全部创建与 `Center On Children` / `Create Empty Parent`；同步挂入 Hierarchy 右键与 `+` 菜单 |
| `source/Editor/TinyEditor/Language/Language.h` 及语言文件 | 修改 | 补充光源/Skybox/UI Canvas 多语言文本及置灰原因 |

---

## 4. 验收测试清单

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | 依次点击 `GameObject -> Light -> Directional / Point / Spot / Ambient Light` | 4 种光源均正常创建、自动命名去重、Inspector 显示完整 RTTR 参数、Scene 画面光照实时生效且可 `Ctrl+Z` 撤销 |
| **V2** | 点击 `GameObject -> Camera` | 创建带 `Camera` + `FrustumBound` 的节点，已自动绑定 Game RT，Game 视口正常出图不崩溃 |
| **V3** | 无选择或选普通物体时添加 Skybox，再选相机添加不同材质的 Skybox | 仅场景根与相机各有一个组件，节点数不变；`kSkybox` 下相机优先，禁用后回退根；撤销、重做、保存重开后宿主与材质正确 |
| **V3a** | 重复添加、加载默认材质失败、切换清屏模式 | 不覆盖旧配置、不产生失败操作的 Undo 或脏标记；非 `kSkybox` 不强制显示，两处材质均不可用时回退纯色 |
| **V3b** | 选中相机并执行 `GameObject -> UI -> Canvas` | 画布与相机同节点，可撤销、重做；配置文档后保存重开，Game 视口能预览 |
| **V3c** | 无后端、缺少用途元数据、选中普通节点或相机已有画布 | 画布菜单置灰，不新增节点、不覆盖已有文档、不产生撤销记录 |
| **V4** | 选中含 2 个子节点的父物体点击 `Center On Children`；选中普通物体点击 `Create Empty Parent` | 父节点枢轴精确居中而子物体世界位置不变；整组变换可一步 `Ctrl+Z` 完美还原 |
