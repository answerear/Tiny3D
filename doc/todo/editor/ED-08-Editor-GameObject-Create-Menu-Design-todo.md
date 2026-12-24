# ED-08 设计与实现计划：GameObject 创建菜单补全（Camera / 4 类 Light / Skybox / UI Canvas / Empty Child）

> **对应任务**：`ED-08`（覆盖并大幅扩展原 `T5-4`）  
> **协同任务**：`ED-03`（所有新建节点均纳入 `UndoManager`）、`ED-13`（已先期清理 3D 几何体公共创建函数）  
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
   - 现有 `Create Empty` 与 6 种几何体创建有大量重复代码，统一收敛到两个标准工厂助手：
     - `createGameObjectUnder(TransformNode *parent, const String &baseName, const SetupFunc &setup)`：负责自动生成同级不重名名称（如 `Point Light`、`Point Light (1)`）、挂入父节点、录制 `ED-03` `GameObjectLifecycleOp(kCreate)`、重建 Hierarchy 树项并自动展开/选中、通知 Inspector 与场景脏标记。

---

## 2. 逐个缺失菜单项实现指导

所有创建类菜单项的通用启用条件：`PROJECT_MGR.isProjectOpened() && !PLAY_MODE_CTRL.isPlaying() && EDITOR_SCENE.getRootGameObject() != nullptr`。

### 2.1 `Create Empty` / `Create Empty Child` / `Create Empty Parent`

| 菜单项 | 父节点选择规则 | 实现细节 |
|--------|---------------|----------|
| **`Create Empty`** (`Ctrl+Shift+N`) | 若无选中或选中场景根 → 挂场景根下；若选中普通节点 → 挂**同级父节点**下（与 Unity 顶部菜单一致） | 创建 `"GameObject"` + `Transform3D` |
| **`Create Empty Child`** (`Alt+Shift+N`) | 必须已选中一个节点（含场景根）；挂为选中节点的**子节点** | 创建 `"GameObject"` + `Transform3D` 挂于选中节点下，自动展开选中节点 |
| **`Create Empty Parent`** | 必须已选中一个非根 `GameObject` | 在一个 `ScopedUndoTransaction("Create Empty Parent")` 中：<br/>1) 在选中节点的原父节点同级位置创建新空节点 `newParent`（世界位置取选中节点当前世界位置）；<br/>2) 将选中节点 Reparent 到 `newParent` 下（局部位置归零保持世界位置不变！）；<br/>3) 选中 `newParent` |

### 2.2 `GameObject -> Light -> 4 类光源`

在 `UIEditorWidgetID.h` 新增 4 个 ID，并把 `ID_MENU_ITEM_LIGHT` 从 `queryDisableDefault` 改为可用 Popup 父菜单（同时挂入 Hierarchy 右键菜单与 `+` 按钮菜单）：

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
- **关键绑定**：调用 `EDITOR_SCENE.bindGameRenderTarget()`，并同步 `aspectRatio` 为当前 Game RT 宽高比，确保新建相机立即可在 Game 视口渲染不崩溃！

### 2.4 `GameObject -> Skybox`（新增 `ID_MENU_ITEM_CREATE_SKYBOX`）
- 依据 `source/Core/Include/Component/T3DSkybox.h:35` 的引擎语义（场景根节点或相机上启用的 `Skybox` 生效）：
  - 若当前选中节点带有 `Camera` 组件，询问或直接为其挂载 `Skybox`；
  - 否则创建一个 `"Skybox"` 节点（或挂载到场景根节点），添加 `Skybox` 组件并默认尝试绑定内置天空盒材质（按 `ProjectManager::BUILTIN_SKYBOX_MATERIAL_NAME` 从 `PROJECT_MGR.getBuiltinAssetRoot()` 查找 UUID 并调用 `onLoadResource`），让用户一点即见蓝天白云效果！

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
- 配合后续多选（`ED-15`）：当前单选阶段置灰（或当多选 2+ 节点时启用，将第一个选中节点设为其余节点的父节点，保持世界变换并写入 `HierarchyReparentOp`）。

---

## 3. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Editor/TinyEditor/UIEditorWidgetID.h` | 修改 | 新增 4 种 Light、`Skybox`、`UI Canvas` 的菜单 ID |
| `source/Editor/TinyEditor/UIMainWindow.cpp` | 修改 | 注册并装配 `GameObject` 菜单下的新项与子菜单 |
| `source/Editor/TinyEditor/UIHierarchyWindow.h` / `.cpp` | 修改 | 抽出统一 `createGameObjectUnder` 工厂；实现全部创建与 `Center On Children` / `Create Empty Parent`；同步挂入 Hierarchy 右键与 `+` 菜单 |
| `source/Editor/TinyEditor/Language/Language.h` 及语言文件 | 修改 | 补充光源/Skybox/UI Canvas 多语言文本及置灰原因 |

---

## 4. 验收测试清单

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | 依次点击 `GameObject -> Light -> Directional / Point / Spot / Ambient Light` | 4 种光源均正常创建、自动命名去重、Inspector 显示完整 RTTR 参数、Scene 画面光照实时生效且可 `Ctrl+Z` 撤销 |
| **V2** | 点击 `GameObject -> Camera` | 创建带 `Camera` + `FrustumBound` 的节点，已自动绑定 Game RT，Game 视口正常出图不崩溃 |
| **V3** | 点击 `GameObject -> Skybox`；选中相机并执行 `GameObject -> UI -> Canvas` | Skybox 自动绑定默认材质；画布与相机同节点，可撤销、重做；配置文档后保存重开，Game 视口能预览 |
| **V3a** | 无后端、缺少用途元数据、选中普通节点或相机已有画布 | 菜单置灰，不新增节点、不覆盖已有文档、不产生撤销记录 |
| **V4** | 选中含 2 个子节点的父物体点击 `Center On Children`；选中普通物体点击 `Create Empty Parent` | 父节点枢轴精确居中而子物体世界位置不变；整组变换可一步 `Ctrl+Z` 完美还原 |
