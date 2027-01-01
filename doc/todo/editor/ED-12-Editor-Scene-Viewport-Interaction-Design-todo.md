# ED-12 设计与实现计划：Scene 视口完整交互与视图对齐菜单项

> **对应任务**：`ED-12`（深化并扩展旧草案 `doc/todo/T5-5-Editor-SceneView-Camera-Picking-Gizmo-Plan-todo.md`）  
> **协同任务**：`ED-01`（快捷键路由 `F`/`Shift+F`/`Q`/`W`/`E`/`R`）、`ED-02`（Gizmo 复用 `EditorEditService` 连续编辑会话）
> **覆盖缺失菜单项**：
> - `Edit -> Frame Selected`（`ID_MENU_ITEM_FRAME_SELECTED`，`F`）
> - `Edit -> Lock View to Selected`（`ID_MENU_ITEM_LOCK_VIEW_TO_SELECTED`，`Shift+F`）
> - `GameObject -> Move To View`（`ID_MENU_ITEM_MOVE_TO_VIEW`，`Ctrl+Alt+F`）
> - `GameObject -> Align With View`（`ID_MENU_ITEM_ALIGN_WITH_VIEW`，`Ctrl+Shift+F`）
> - `GameObject -> Align View to Selected`（`ID_MENU_ITEM_ALIGN_VIEW_TO_SELECTED`）  
> **涉及模块**：`source/Editor/TinyEditor/`、`source/External/`（引入单文件 `ImGuizmo`）  
> **预估工作量**：4.0 人日  
> **文档状态**：待实施

---

## 1. 现状分析与源码核验（含 3 个关键坑点）

核查 `source/Editor/TinyEditor/UISceneWindow.cpp`（共 75 行）与 `source/Editor/TinyEditor/EditorSceneImpl.cpp:274-348`：

1. **RT 尺寸与视口脱节**：
   - `EditorSceneImpl::refreshSceneRenderTarget()`（`:320`）按主窗口 `RenderWindow` 尺寸创建 `__@#SceneRT#@__`，而 `UISceneWindow::onGUI()`（`:56-68`）用居中裁剪 UV 绘制；
   - `EditorSceneImpl::build()`（`:289`）将编辑器相机 `mSceneCamera` 的宽高比写死为 `mGameRTWidth / mGameRTHeight`（`1920/1080`），导致 Scene 视口拉伸变形、面板拉大时 UV 越界。
2. **零鼠标键盘交互**：无相机漫游、无左键点选、无 Gizmo、无辅助网格与选中高亮。
3. **源码核验出的 3 个必须规避的引擎坑点**：
   - **坑点 A：Reversed-Z 投影矩阵（`source/Core/Include/Component/T3DCamera.h:250-255`）**  
     `T3DSettings.h` 中 `RenderSettings::useReversedZ = false`，新相机继承工程设置。仅当相机请求开启且活动 RHI 的 `supportsReversedZ` 为真时，`Camera::isReversedZActive()` 才为真；此时相机投影近平面 $z=1$、远平面 $z=0$，否则使用标准深度。不能根据后端名称推断。
     - **射线反投影**：用相机世界基向量及投影参数构造射线，不硬编码 NDC 近远值。辅助线裁剪按实际相机投影判断。
     - **`ImGuizmo` 矩阵桥接**：按相机手性和透视/正交参数构造非反转投影副本，适配列主序；不修改相机或渲染管线深度状态。
   - **坑点 B：Scene RT 帧中重建 RHI 线程风险**  
     当用户拖拽改变 Scene 面板尺寸时，每帧都在 `onGUI()` 里立刻 `releaseAllResources()` 重建 RT 极易引起 RHI 纹理悬空或严重卡顿。应做**防抖 + 帧末安全重建**（在 `UISceneWindow` 记录期望尺寸 `mDesiredRTSize`，当尺寸变化超过 1px 且不在高频抖动或投递至 `T3D_AGENT.postFrameEndTask` 重建，本帧先复用旧 RT）。
   - **坑点 C：Gizmo 与射线拾取/快捷键冲突**  
     当 `ImGuizmo::IsOver()` 或 `ImGuizmo::IsUsing()` 为真时，左键点击禁止触发射线点选；当按住右键漫游时，`W/E/R/Q` 用于相机飞行，禁止被 `ED-01` 全局快捷键拦截切换 Gizmo 模式！

---

## 2. 核心架构设计

在 `source/Editor/TinyEditor/` 下拆分两个职责清晰的协作类（均为 `UISceneWindow` 成员，无 `static` 成员变量）：

1. **`SceneCameraController`**（`source/Editor/TinyEditor/SceneView/SceneCameraController.h/.cpp`）：
   - 维护编辑器相机独立状态：`mYaw`、`mPitch`、`mPivotPoint`、`mPivotDistance`、`mFlySpeed`、`mLockTargetUUID`（用于 `Lock View to Selected`）、平滑过渡插值状态（用于 `Frame Selected` 平滑聚焦）。
   - 统一负责 Flythrough / Pan / Orbit / Zoom 与 `frameTarget()` / `alignCameraToTransform()`。
2. **`SceneViewHelper`**（`source/Editor/TinyEditor/SceneView/SceneViewHelper.h/.cpp`）：
   - `screenPointToRay(Camera*, ImVec2 mousePos, ImVec2 vpMin, ImVec2 vpMax)`：免疫 Reversed-Z 的解析射线构造；
   - `pickGameObject(const Ray &ray)`：遍历当前场景激活节点包围体求最近命中；
   - `drawGridOverlay(ImDrawList*, ...)` & `drawSelectionBounds(ImDrawList*, ...)`：基于 ImGui `DrawList` 绘制无限参考地网格与选中物体 3D 包围盒线框（首版零额外渲染管线改动，后续可无缝升级为原生 DebugDraw Pass）。

---

## 3. 核心交互功能实现细节

### 3.1 面板自适应 Scene RT 与工具栏

1. **`EditorSceneImpl::requestSceneRenderTargetResize(uint32_t width, uint32_t height)`**：
   - 将宽高夹取在 `[64, 4096]`；
   - 若尺寸发生变化，合并待重建尺寸并投递 `T3D_AGENT.postFrameEndTask`，在帧末安全重建 `mSceneTarget`，同步 `mSceneCamera->setAspectRatio(Real(width) / Real(height))`；
   - `UISceneWindow::onGUI()` 按已生效 RT 的宽高比在可用区内绘制完整图像，使用 `[0,1]` UV（按需适配后端 Y 翻转）。重建前允许临时留边，拾取、叠加层与 Gizmo 共用实际图像矩形。
2. **Scene 顶部工具栏**：
   - 左侧 Gizmo 工具切换按钮组：`[View (Q)]` `[Move (W)]` `[Rotate (E)]` `[Scale (R)]`
   - 坐标系切换：`[Local / World]`
   - 吸附开关：`[Snap]`（可配置步进，默认按住 `Ctrl` 临时吸附：位移 0.5 / 旋转 15° / 缩放 0.1）
   - 辅助显示开关：`[Grid]` `[Gizmos]`（控制地面网格与选中包围盒/相机视锥绘制）
   - 右侧保留原有 `Shading Mode` 下拉框（`Shaded` / `Wireframe` / `Shaded Wireframe`）。

### 3.2 编辑器相机漫游控制（对齐 Unity Scene View）

在 `UISceneWindow` 记录实际图像矩形 `mViewportMin`、`mViewportMax`、`mIsViewportHovered`。鼠标在视口内按下时置 `mActiveDragMode`，松开前即使鼠标移出视口也持续捕获。相机运动与聚焦插值使用未缩放时间，ED-13 暂停时仍可操作：

| 操作 | 触发条件 | 行为 |
|------|----------|------|
| **Flythrough 漫游** | 右键按住 + 鼠标移动 + `W/A/S/D/Q/E` | 鼠标 `Delta` 更新 `mYaw`（绕世界 Y）与 `mPitch`（夹取 $[-89^\circ, +89^\circ]$）；`W/S` 沿前向、`A/D` 沿右向、`E/Q` 沿世界上向移动；按住 `Shift` 速度 ×3；滚轮实时调节 `mFlySpeed`（夹取 `[0.5, 200.0]`） |
| **Pan 平移** | 中键按住拖拽（或 `Q` 模式下左键拖拽） | 按相机到 `mPivotPoint` 的距离动态缩放平移灵敏度，沿相机 Right / Up 平移相机与 `mPivotPoint` |
| **Orbit 环绕** | `Alt` + 左键按住拖拽 | 围绕 `mPivotPoint` 球面旋转相机，保持相机始终朝向 `mPivotPoint` |
| **Zoom 推拉** | 鼠标滚轮（非右键飞行态） | 沿相机前向按当前 `mPivotDistance` 比例推拉（距离近时细腻，远时快速） |
| **Lock View 跟随** | `Lock View to Selected` 开启期间 | 每帧追踪 `mLockTargetUUID` 对应 `GameObject` 的世界坐标增量 `delta`，同步平移编辑器相机与 `mPivotPoint`；目标不存在或用户手动执行 Flythrough/Pan 时自动解除锁定 |

### 3.3 免疫 Reversed-Z 的射线构造与点选（Ray Picking）

1. **解析射线构造 `screenPointToRay`**：
   - 计算归一化坐标 $u \in [0, 1], v \in [0, 1]$，转为屏幕偏移 $x_{\text{ndc}} = 2u - 1, \; y_{\text{ndc}} = 1 - 2v$；
   - 直接从编辑器相机世界变换读取 `eye`、`right`、`up`、`forward`（核验 Tiny3D 坐标约定 `T3D_COORDINATION_RH` / `LH`），结合 `tanHalfFov = tan(fovY * 0.5f)` 与 `aspect`：
     - 透视相机：
       $$\text{dir} = \text{normalize}\big(\text{forward} + x_{\text{ndc}} \cdot \text{aspect} \cdot \tan(\tfrac{\text{fovY}}{2}) \cdot \text{right} + y_{\text{ndc}} \cdot \tan(\tfrac{\text{fovY}}{2}) \cdot \text{up}\big)$$
       `Ray(eye, dir)`；
     - 正交相机：`h = camera->getOrthographicSize()` 为半高，起点为 `eye + right * (xNdc * aspect * h) + up * (yNdc * h)`，方向恒为单位 `forward`。
   - 以实际显示的 RT 与相机宽高比为准，统一处理 UV 翻转；零尺寸、图像外和工具栏上的点击均不构造射线。
2. **场景包围体求交（近似拾取，不做逐像素可见性测试）**：
   - 左键在图像内按下并抬起、位移小于 4px 且未参与 Pan / Orbit / Gizmo 操作才触发；按下到释放期间任一帧 `IsOver()` 或 `IsUsing()` 均拦截本次点选。
   - 由 `EDITOR_SCENE.getRootGameObject()` 的 `TransformNode::visitActive` 遍历，跳过根、隐藏及不在相机掩码内的物体。通过 `getAabb()` / `getObb()` / `getSphere()` 读取更新后的世界包围体。
   - 在 `SceneViewHelper` 为 `IntrRayAabb`、`IntrRayObb`、`IntrRaySphere` 提供统一适配，统一按世界射线 `O + tD`（`|D|=1`）的非负首交参数排序。现有 `test` 重载不保证这一语义，不以未经验证的结果剔除候选：
     - 盒体按三轴 slab 区间求交，平行轴需检查起点是否在区间内；OBB 先将 `O - center` 与 `D` 分别投影到各单位轴，区间取 `±getExtent(i)`（已经是半长）。当前 `IntrRayAabb` 距离重载存在 Z 分支读取 Y 边界等问题，`IntrRayObb` 距离重载也不能直接用于世界距离排序；修正并通过回归前由适配层计算区间。
     - `IntrRaySphere::test(distance)` 返回球心到射线所在直线的偏距，非首交 `t`；现有交点重载也不能替代求根。令 `L = center - O`、`p = dot(L,D)`、`q = r² - (dot(L,L) - p²)`，`q` 小于负容差时无交，否则两根为 `p ± sqrt(max(0,q))`。勿用 `p < 0` 排除球内起点。
     - 取区间内第一个非负边界（起点在体内取出口，相切计一次，出口在后方则舍弃），按相机前向深度过滤裁剪面外的交点，等距按 UUID 稳定排序。包围体空隙、透明和遮挡均可能与可见像素不同。
   - 对无 `Bound` 的节点（如空节点、`Camera`、`Light`），可按其屏幕图标半径做兜底球体求交（半径随相机距离缩放，便于点选光源和相机）；
   - 若多次在同一点点击且存在多个重叠命中，支持按命中距离循环切换（第二次点击切到后面被遮挡的物体）；
   - 无候选时清空选择；通过现有选择事件同步 Hierarchy 与 Inspector，ED-22 接入后统一由 `SelectionManager` 更新选择并通知，不双发。

### 3.4 3D 变换手柄（`ImGuizmo`）与 `ED-02` Undo 联动

1. **三方库集成**：
   - 将 MIT 协议的 `ImGuizmo.h` + `ImGuizmo.cpp`（与当前 Dear ImGui 1.90.6 兼容版本）放入 `source/External/imguizmo/`，并在 `source/Editor/TinyEditor/CMakeLists.txt` 中加入编译；
   - 在每帧 `UISceneWindow::onGUI()` 绘制完 `ImGui::Image` 后调用：
     ```cpp
     ImGuizmo::SetOrthographic(camera->getProjectionType() == Camera::Projection::kOrthographic);
     ImGuizmo::SetDrawlist(ImGui::GetWindowDrawList());
     ImGuizmo::SetRect(mViewportMin.x, mViewportMin.y,
                       mViewportMax.x - mViewportMin.x,
                       mViewportMax.y - mViewportMin.y);
     ```
2. **矩阵转换桥接**：
   - `buildGuizmoViewMatrix(camera, float outView[16])` 与 `buildGuizmoProjMatrix(camera, float outProj[16])`：输出列主序视图矩阵和对应的标准透视或正交投影；
   - 读取选中节点 `Transform3D` 的世界矩阵转成 `float worldMat[16]` 传入 `ImGuizmo::Manipulate(...)`；
   - 编辑态若返回值为 `true`：按 `local = inverse(parentWorld) * newWorld` 反算局部矩阵，分解为候选局部 TRS。Play（含暂停）只保留观察和选择。
3. **按 ED-02 §5 处理 `ImGuizmo::IsUsing()` 边沿**：
   - 按下时通过 `EditorEditService` 开启会话，服务先捕获每个目标的旧局部 TRS，再接收首帧和后续预览值。
   - 松开时确认一次，有变化才生成一条历史，不重复写入或补录。Esc、父矩阵不可逆、目标失效或预览失败时取消并恢复全部旧值。

### 3.5 辅助线框（Grid + Selection AABB）

- 使用 `ImGui::GetWindowDrawList()` 将 3D 世界线段经编辑器相机 ViewProj 投影至 2D 视口坐标（裁剪掉相机背后 $w \le 0$ 线段，对跨越近平面线段做精确插值裁剪）：
  - **参考地网格**：围绕相机水平投影点动态生成 $Y=0$ 平面网格，按距离衰减 Alpha，高亮 X 轴（红）与 Z 轴（蓝）；
  - **选中高亮**：绘制选中物体 `AabbBound` / `ObbBound` 的 12 条橙色线框边；若选中对象带 `Camera` 组件，绘制其视锥体 12 条辅助线；若带 `DirectionalLight` / `SpotLight`，绘制光照朝向/锥体辅助线。

---

## 4. 对应缺失菜单项逐项实现指导

按 ED-01 方式 A，下表的 ID 仅用于菜单展示，五项依次关联 `ID_CMD_SCENE_FRAME_SELECTED`、`ID_CMD_SCENE_LOCK_VIEW_TO_SELECTED`、`ID_CMD_SCENE_MOVE_TO_VIEW`、`ID_CMD_SCENE_ALIGN_WITH_VIEW`、`ID_CMD_SCENE_ALIGN_VIEW_TO_SELECTED`。ED-03 修正菜单枚举拼写不改变命令身份。

Q/W/E/R 使用 ED-01 §6 的 `ID_CMD_SCENE_TOOL_*`，工具栏与快捷键共用启用条件和执行回调；右键飞行时屏蔽工具切换，不另注册全局按键监听。Gizmo 与菜单写入均遵守 ED-13 编辑守卫，事务成功后经 ED-10 `EditorDocumentManager` 标记对应文档已修改，纯视图操作不标脏。

| 菜单项 & ID | 启用条件 | 实现细节 | Undo 行为 |
|-------------|----------|----------|-----------|
| **`Edit -> Frame Selected`**<br/>(`ID_MENU_ITEM_FRAME_SELECTED`, `F`) | 选中任意 `GameObject` | 派发 `kEvtFrameSelected`（新增于 `EditorEventDefine.h`）至 `UISceneWindow`：`SceneCameraController::frameGameObject(go)` 计算目标包围球中心 `center` 与半径 `R`（无 `Bound` 时默认 `R = 1.5f`），设置 `mPivotPoint = center`，在 0.25s 内平滑插值将相机移至 `center - forward * (R / sin(fovY * 0.5f) * 1.2f)` | 纯视图操作，不入 Undo 栈 |
| **`Edit -> Lock View to Selected`**<br/>(`ID_MENU_ITEM_LOCK_VIEW_TO_SELECTED`, `Shift+F`) | 选中任意 `GameObject`（Checkable 菜单项） | 切换 `SceneCameraController::toggleLockToSelected(go->getUUID())`；开启时先自动执行一次 `frameGameObject`，此后每帧跟随目标世界位移；再按 `Shift+F` 或手动漫游时自动取消勾选 | 纯视图操作，不入 Undo 栈 |
| **`GameObject -> Move To View`**<br/>(`ID_MENU_ITEM_MOVE_TO_VIEW`, `Ctrl+Alt+F`) | 选中非根 `GameObject` 且非 Play 态 | 以编辑器相机当前 `mPivotPoint` 为目标（无明确 pivot 则取 `cameraEye + cameraForward * 5.0f`），反算局部 `Position` | 通过 `EditorEditService.setProperty` 提交一次 |
| **`GameObject -> Align With View`**<br/>(`ID_MENU_ITEM_ALIGN_WITH_VIEW`, `Ctrl+Shift+F`) | 选中非根 `GameObject` 且非 Play 态 | 将选中物体的世界位置与世界朝向对齐到编辑器相机的 `worldPosition` 与 `worldOrientation` | 通过 `EditorEditService` 一次提交 `Position` 和 `Orientation` |
| **`GameObject -> Align View to Selected`**<br/>(`ID_MENU_ITEM_ALIGN_VIEW_TO_SELECTED`) | 选中任意 `GameObject` | 与上一项相反：将编辑器相机的世界位置和朝向直接对齐到选中物体的 `Transform3D`（常用于预览场景中某台 `Camera` 看到的视角） | 纯视图操作，不入 Undo 栈 |

---

## 5. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/External/imguizmo/ImGuizmo.h` / `.cpp` | 新增 | 引入 MIT 协议 `ImGuizmo` |
| `source/Editor/TinyEditor/SceneView/SceneCameraController.h` / `.cpp` | 新增 | Fly/Pan/Orbit/Zoom、平滑 Frame、Lock View 跟随 |
| `source/Editor/TinyEditor/SceneView/SceneViewHelper.h` / `.cpp` | 新增 | 解析射线构造、包围体拾取、Grid 与选中/相机/灯光辅助线框绘制 |
| `source/Editor/TinyEditor/UISceneWindow.h` / `.cpp` | 修改 | 工具栏、自适应 RT、`ImGuizmo` 绘制与 Undo 联动、响应 `kEvtFrameSelected` |
| `source/Editor/TinyEditor/EditorSceneImpl.h` / `.cpp` | 修改 | 增加 `requestSceneRenderTargetResize`（帧末安全重建），相机读取复用 `EditorScene::getEditorCamera()` |
| `source/Editor/TinyEditor/EditorEventDefine.h` | 修改 | 新增 `kEvtFrameSelected`、`kEvtSceneViewCommand` |
| `source/Editor/TinyEditor/UIMainWindow.cpp` | 修改 | 接通 5 个视图/对齐菜单项 |
| `source/Editor/TinyEditor/CMakeLists.txt` | 修改 | 加入 `ImGuizmo` 与 `SceneView/*.cpp` |

---

## 6. 验收测试清单

### 6.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 实机验证）

1. **自动化单测（`XXTests`）**：
   - 新增无头单测目标 `EditorSceneViewTests`（置于 `source/Tests/EditorSceneView/`），精确覆盖 `screenPointToRay`（透视/正交、标准深度与 Reversed-Z 免疫）、`SceneViewHelper` 的 Ray-AABB / Ray-OBB / Ray-Sphere 解析首交排序与球内/相切/背后剔除（V3、V3a、V3b）、以及 `buildGuizmoProjMatrix` 桥接校验；同步回归 `EditorUndoRedoTests`（校验 Gizmo 连续编辑会话提交单条 Undo）：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target EditorSceneViewTests EditorUndoRedoTests
     .\source\bin\Windows\Debug\EditorSceneViewTests.exe
     .\source\bin\Windows\Debug\EditorUndoRedoTests.exe
     ```
2. **`D:\private\TestProj` 实机交互验证**：
   - 直接打开 `D:\private\TestProj`（`SimpleScene.tscene` 已有 `Cube`、`Plane`、`Camera` 与光源，均带 `AabbBound`/`FrustumBound`），逐项验证 V1–V5 的面板拖拽调尺寸、右键飞行/Pan/Orbit/Zoom、点击拾取、Gizmo 平移/旋转/缩放 Undo 及 5 个视图对齐菜单项（测毕不保存或还原 `SimpleScene.tscene`）：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj -o
     ```

### 6.2 验收场景矩阵

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | 任意拖拽改变 `Scene` 面板宽高与长宽比 | 画面比例始终正确无拉伸、无黑边越界、无 RHI 校验错误 |
| **V2** | 右键 + WASD/QE 飞行、中键 Pan、Alt+左键 Orbit、滚轮 Zoom | 在 D3D11 / GL4 后端均流畅可控；右键飞行时按 `W/E/R` 不误切 Gizmo 模式 |
| **V3** | 透视与正交下分别测试默认关闭、开启且支持、请求开启但不支持 Reversed-Z | 中心及四角射线对应相同目标，Gizmo 对齐；无候选时清空，Hierarchy 与 Inspector 同步 |
| **V3a** | 沿 +Z 点选球心 `(0,0,10)`、半径 1 与球心 `(0.6,0,4)`、半径 1 的重叠球 | 按 `t=3.2`、`9` 从近到远循环，不能按偏距 `0`、`0.6` 排序 |
| **V3b** | 测试远处非对称 AABB、平移旋转 OBB、体内起点、相切、背后物体及中空网格 | 首交符合解析值，背后无命中；网格孔洞允许命中包围体，拖拽手柄不改变选择 |
| **V4** | 按 `W/E/R` 拖拽 Gizmo 移动/旋转/缩放父子节点，松手后按 `Ctrl+Z` / `Ctrl+Y` | 局部/世界模式均准确变换且无父节点偏移错位；整次拖拽只记 1 条 Undo 历史 |
| **V5** | 依次测试 `Frame Selected (F)`、`Lock View to Selected (Shift+F)`、`Move To View`、`Align With View`、`Align View to Selected` | 每次命令只执行一次；仅 `Move To View`、`Align With View` 写物体变换并支持 Undo/Redo |
