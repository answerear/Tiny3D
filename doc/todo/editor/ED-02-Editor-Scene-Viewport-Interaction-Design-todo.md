# ED-02 设计与实现计划：Scene 视口完整交互与视图对齐菜单项

> **对应任务**：`ED-02`（深化并扩展旧草案 `doc/todo/T5-5-Editor-SceneView-Camera-Picking-Gizmo-Plan-todo.md`）  
> **协同任务**：`ED-01`（快捷键路由 `F`/`Shift+F`/`Q`/`W`/`E`/`R`）、`ED-03`（Gizmo 变换结束写入 `UndoManager`）  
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
     `Camera::isReversedZActive()` 在支持 Reversed-Z 的后端（D3D11/Vulkan/Metal/GL4）上默认激活，此时 `getProjectionMatrix()` 输出 `[0, 1]` 裁剪深度（近平面 $z=1$，远平面 $z=0$），而非 OpenGL 经典的 `[-1, 1]`！
     - **射线反投影**：若直接套用 `zNear = -1, zFar = 1` 做 `(P * V)^{-1}`，射线方向会彻底错乱；应采用**基于相机世界基向量与 `fovY` / `aspect` 的几何射线构造法**（彻底免疫 Reversed-Z 与不同 RHI NDC 深度约定差异）。
     - **`ImGuizmo` 矩阵喂入**：`ImGuizmo::Manipulate` 内部假定 OpenGL 标准列主序右/左手透视投影矩阵（非 Reversed-Z）；给 `ImGuizmo` 传参时，必须按当前相机参数生成一份标准非 Reversed-Z 投影矩阵并做必要的行列主序转置，绝不能把 Reversed-Z 的 `mProjectMatrix` 直接喂给 `ImGuizmo`。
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
   - 若尺寸发生变化，记录待重建尺寸并投递 `T3D_AGENT.postFrameEndTask` 在帧末释放旧 `mSceneTarget` 并创建新尺寸 RT，同时更新 `mSceneCamera->setAspectRatio(Real(width) / Real(height))`；
   - `UISceneWindow::onGUI()` 绘制 `ImGui::Image(EDITOR_SCENE.getSceneRT(), avail, ImVec2(0, 0), ImVec2(1, 1))`（按需适配 OpenGL 后端 Y 翻转），不再使用旧的居中裁剪越界 UV。
2. **Scene 顶部工具栏**：
   - 左侧 Gizmo 工具切换按钮组：`[View (Q)]` `[Move (W)]` `[Rotate (E)]` `[Scale (R)]`
   - 坐标系切换：`[Local / World]`
   - 吸附开关：`[Snap]`（可配置步进，默认按住 `Ctrl` 临时吸附：位移 0.5 / 旋转 15° / 缩放 0.1）
   - 辅助显示开关：`[Grid]` `[Gizmos]`（控制地面网格与选中包围盒/相机视锥绘制）
   - 右侧保留原有 `Shading Mode` 下拉框（`Shaded` / `Wireframe` / `Shaded Wireframe`）。

### 3.2 编辑器相机漫游控制（对齐 Unity Scene View）

在 `UISceneWindow` 记录 `mViewportMin`、`mViewportMax`、`mIsViewportHovered`。鼠标在视口内按下时置 `mActiveDragMode`，松开前即使鼠标移出视口也持续捕获：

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
     - 正交相机：由 `orthoHeight` 偏移射线起点，方向恒为 `forward`。
   - **完全绕过 `mProjectMatrix` 的 Reversed-Z 与深度范围差异**，在 D3D11 / Vulkan / GL4 / Metal 上结果 100% 一致！
2. **场景包围体求交**：
   - 左键抬起时检查：`mIsViewportHovered && !ImGuizmo::IsOver() && !mWasDraggingGizmo && mouseDownMoveDist < 4.0f`；
   - 遍历 `EDITOR_SCENE.getRootGameObject()` 下所有激活节点（`visitActive`），跳过场景根节点与非渲染隐藏节点；
   - 优先使用节点 `AabbBound` / `ObbBound` / `SphereBound`（世界空间包围体）调用 `Math::intersects(ray, bound)` 求最小正距离 $t_{\min}$；
   - 对无 `Bound` 的节点（如空节点、`Camera`、`Light`），可按其屏幕图标半径做兜底球体求交（半径随相机距离缩放，便于点选光源和相机）；
   - 若多次在同一点点击且存在多个重叠命中，支持按命中距离循环切换（第二次点击切到后面被遮挡的物体）；
   - 派发 `kEvtGameObjectSelected`，同步驱动 `UIHierarchyWindow` 展开定位选中行与 `UIInspectorWindow` 刷新。

### 3.4 3D 变换手柄（`ImGuizmo`）与 `ED-03` Undo 联动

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
   - `buildGuizmoViewMatrix(camera, float outView[16])` 与 `buildGuizmoProjMatrix(camera, float outProj[16])`：输出列主序标准 OpenGL 视图与透视矩阵；
   - 读取选中节点 `Transform3D` 的世界矩阵转成 `float worldMat[16]` 传入 `ImGuizmo::Manipulate(...)`；
   - 若返回值 `true`（本帧有变换）：将新世界矩阵乘以父节点世界矩阵逆矩阵得到新局部矩阵，分解出 `localPos`、`localRot`、`localScale` 写回 `Transform3D`。
3. **与 `ED-03` `UndoManager` 无缝衔接**：
   - 检测 `bool isUsing = ImGuizmo::IsUsing();`：
     - `false -> true`（按下 Gizmo 手柄瞬间）：缓存选中节点的旧局部 `(pos, rot, scale)`；
     - `true -> false`（松开手柄瞬间）：若值发生变化，通过 `ScopedUndoTransaction("Transform " + go->getName())` 一次性录制变更后的 `Position` / `Orientation` / `Scaling`（仅 1 条 Undo 历史！）。

### 3.5 辅助线框（Grid + Selection AABB）

- 使用 `ImGui::GetWindowDrawList()` 将 3D 世界线段经编辑器相机 ViewProj 投影至 2D 视口坐标（裁剪掉相机背后 $w \le 0$ 线段，对跨越近平面线段做精确插值裁剪）：
  - **参考地网格**：围绕相机水平投影点动态生成 $Y=0$ 平面网格，按距离衰减 Alpha，高亮 X 轴（红）与 Z 轴（蓝）；
  - **选中高亮**：绘制选中物体 `AabbBound` / `ObbBound` 的 12 条橙色线框边；若选中对象带 `Camera` 组件，绘制其视锥体 12 条辅助线；若带 `DirectionalLight` / `SpotLight`，绘制光照朝向/锥体辅助线。

---

## 4. 对应缺失菜单项逐项实现指导

所有 5 项均同步注册进 `ED-01` 的 `EditorCommandManager`：

| 菜单项 & ID | 启用条件 | 实现细节 | Undo 行为 |
|-------------|----------|----------|-----------|
| **`Edit -> Frame Selected`**<br/>(`ID_MENU_ITEM_FRAME_SELECTED`, `F`) | 选中任意 `GameObject` | 派发 `kEvtFrameSelected`（新增于 `EditorEventDefine.h`）至 `UISceneWindow`：`SceneCameraController::frameGameObject(go)` 计算目标包围球中心 `center` 与半径 `R`（无 `Bound` 时默认 `R = 1.5f`），设置 `mPivotPoint = center`，在 0.25s 内平滑插值将相机移至 `center - forward * (R / sin(fovY * 0.5f) * 1.2f)` | 纯视图操作，不入 Undo 栈 |
| **`Edit -> Lock View to Selected`**<br/>(`ID_MENU_ITEM_LOCK_VIEW_TO_SELECTED`, `Shift+F`) | 选中任意 `GameObject`（Checkable 菜单项） | 切换 `SceneCameraController::toggleLockToSelected(go->getUUID())`；开启时先自动执行一次 `frameGameObject`，此后每帧跟随目标世界位移；再按 `Shift+F` 或手动漫游时自动取消勾选 | 纯视图操作，不入 Undo 栈 |
| **`GameObject -> Move To View`**<br/>(`ID_MENU_ITEM_MOVE_TO_VIEW`, `Ctrl+Alt+F`) | 选中非根 `GameObject` 且非 Play 态 | 将选中物体的世界坐标移动到编辑器相机当前 `mPivotPoint`（若无明确 pivot 则取 `cameraEye + cameraForward * 5.0f`），反算局部 `Position` 写回 `Transform3D` | 开启 `ScopedUndoTransaction("Move To View")` 录制 `PropertyOp("Position")` |
| **`GameObject -> Align With View`**<br/>(`ID_MENU_ITEM_ALIGN_WITH_VIEW`, `Ctrl+Shift+F`) | 选中非根 `GameObject` 且非 Play 态 | 将选中物体的世界位置与世界朝向同步对齐到编辑器相机当前的 `worldPosition` 与 `worldOrientation`（极常用于把 `Main Camera` 对齐到当前 Scene 视角！） | 开启 `ScopedUndoTransaction("Align With View")` 录制 `Position` + `Orientation` |
| **`GameObject -> Align View to Selected`**<br/>(`ID_MENU_ITEM_ALIGN_VIEW_TO_SELECTED`) | 选中任意 `GameObject` | 与上一项相反：将编辑器相机的世界位置和朝向直接对齐到选中物体的 `Transform3D`（常用于预览场景中某台 `Camera` 看到的视角） | 纯视图操作，不入 Undo 栈 |

---

## 5. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/External/imguizmo/ImGuizmo.h` / `.cpp` | 新增 | 引入 MIT 协议 `ImGuizmo` |
| `source/Editor/TinyEditor/SceneView/SceneCameraController.h` / `.cpp` | 新增 | Fly/Pan/Orbit/Zoom、平滑 Frame、Lock View 跟随 |
| `source/Editor/TinyEditor/SceneView/SceneViewHelper.h` / `.cpp` | 新增 | 解析射线构造、包围体拾取、Grid 与选中/相机/灯光辅助线框绘制 |
| `source/Editor/TinyEditor/UISceneWindow.h` / `.cpp` | 修改 | 工具栏、自适应 RT、`ImGuizmo` 绘制与 Undo 联动、响应 `kEvtFrameSelected` |
| `source/Editor/TinyEditor/EditorSceneImpl.h` / `.cpp` | 修改 | 增加 `requestSceneRenderTargetResize`（帧末安全重建）与 `getSceneCamera()` 访问器 |
| `source/Editor/TinyEditor/EditorEventDefine.h` | 修改 | 新增 `kEvtFrameSelected`、`kEvtSceneViewCommand` |
| `source/Editor/TinyEditor/UIMainWindow.cpp` | 修改 | 接通 5 个视图/对齐菜单项 |
| `source/Editor/TinyEditor/CMakeLists.txt` | 修改 | 加入 `ImGuizmo` 与 `SceneView/*.cpp` |

---

## 6. 验收测试清单

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | 任意拖拽改变 `Scene` 面板宽高与长宽比 | 画面比例始终正确无拉伸、无黑边越界、无 RHI 校验错误 |
| **V2** | 右键 + WASD/QE 飞行、中键 Pan、Alt+左键 Orbit、滚轮 Zoom | 在 D3D11 / GL4 后端均流畅可控；右键飞行时按 `W/E/R` 不误切 Gizmo 模式 |
| **V3** | 在 D3D11（Reversed-Z 启用）下左键点击场景中不同深度的多个 Cube/Sphere | 射线拾取像素级精准，点击空白取消选中，Hierarchy 与 Inspector 同步高亮 |
| **V4** | 按 `W/E/R` 拖拽 Gizmo 移动/旋转/缩放父子节点，松手后按 `Ctrl+Z` / `Ctrl+Y` | 局部/世界模式均准确变换且无父节点偏移错位；整次拖拽只记 1 条 Undo 历史 |
| **V5** | 依次测试 `Frame Selected (F)`、`Lock View to Selected (Shift+F)`、`Move To View`、`Align With View`、`Align View to Selected` | 5 项菜单与快捷键全部精准生效，后两项写物体变换的操作支持 Undo/Redo |
