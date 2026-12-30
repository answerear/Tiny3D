# 视锥剔除与变换/包围体同步修正方案（C 方案：版本号惰性更新）

> **登记日期**：2026-12-08
>
> **修订记录**：
> - 2026-12-14：结合代码核对，`E-08`、`E-01` 已全部落地（`c895baf9`、`46bfad15`、`40d2f67b`、`ab34f3d1`、`a56be071`）。新增第 4 节「实施结果」记录各改造点的代码证据、遗留项与验收情况；第 1 节标注为改造前现状；更新代码行号。
> - 2026-12-14（续）：补齐 `CameraBehaviour`（`T3DCameraBehaviour.h`）类注释时序约定，跑完 `03-IntersectionApp`（Debug/Release）与 `26-OcclusionCullingApp` 静态视锥统计实测，全部验收项闭合。
>
> **状态**：✅ 已完成（全部代码与实测验收均已完成，见第 4 节）
>
> **定位**：解决引擎当前 `Transform3D`、`Camera`、`Bound` 家族与 `ForwardRenderPipeline::cull()` / `GameObject::frustumCulling()` 之间更新机制脱节导致的**视锥与包围体滞后一帧、父节点移动相机漏更新、静态物体每帧空转重算、节点摘除回调实参错误以及 `Bound` 启用开关重复冲突**问题，为后续遮挡剔除（OC）与常规场景渲染提供可靠的剔除基座。
>
> **下游依赖文档**：
> - [`Pipeline-OcclusionCulling-Design-todo.md`](Pipeline-OcclusionCulling-Design-todo.md)（遮挡剔除依赖本方案提供的零滞后世界 AABB、视锥与有效 `Bound` 解析规则）
> - [`OcclusionCullingApp-Performance-Optimization-Plan-todo.md`](OcclusionCullingApp-Performance-Optimization-Plan-todo.md)（Stage 1 接入标准视锥剔除消除视锥外无效提交）
>
> **相关文件**：
> - 场景树与对象：`source/Utils/Include/T3DTree.h`、`source/Core/Source/Component/T3DTransformNode.cpp`、`source/Core/Source/Kernel/T3DGameObject.cpp`
> - 变换与相机：`source/Core/Include/Component/T3DTransform3D.h`、`source/Core/Source/Component/T3DTransform3D.cpp`、`source/Core/Include/Component/T3DTransform3D.inl`、`source/Core/Include/Component/T3DCamera.h`、`source/Core/Source/Component/T3DCamera.cpp`
> - 组件与包围体：`source/Core/Include/Component/T3DComponent.h`、`source/Core/Include/Bound/T3DBound.h`、`source/Core/Source/Bound/T3DBound.cpp`、`source/Core/Include/Bound/T3DFrustumBound.h`、`source/Core/Source/Bound/T3DFrustumBound.cpp`、`source/Core/Include/Bound/T3DAabbBound.h/.cpp`、`T3DSphereBound.h/.cpp`、`T3DObbBound.h/.cpp`、`T3DCapsuleBound.h/.cpp`
> - 渲染管线：`source/Core/Source/Render/T3DForwardRenderPipeline.cpp`

---

## 1. 现有机制与根因拆解

> 本节描述的是改造前（`c895baf9` 之前）的代码现状，文中行号均为改造前的行号。改造后的实现见第 4 节。

### 1.1 当前更新与剔除链路
- **逻辑更新阶段**（`Agent::update()` → `Scene::update()`）：
  1. `mRootGameObject->update()`：整树 DFS 调用 `GameObject::onUpdate()`，先按 `ComponentSettings::updateOrders`（`Transform3D` → `Camera` → `Geometry` → `Behaviour`）更新槽位内组件，再遍历落在无序队列 `mUpdateComponents2` 中的 `Bound` 等组件；
  2. `mRootGameObject->lateUpdate()`：整树 DFS 仅对 `Behaviour` 组件调用 `onLateUpdate()`，非 `Behaviour` 组件（`Transform3D`、`Camera`、`Bound` 家族）没有 `onLateUpdate()` 回调。
- **渲染剔除阶段**（`ForwardRenderPipeline::cull()`，`T3DForwardRenderPipeline.cpp:327, 359`）：
  - 分别对编辑器相机（`T3D_EDITOR`）与场景相机列表调用根节点的 `GameObject::frustumCulling(camera, this)`，遍历激活节点的 `Renderable` 与 `Bound`（优先 `renderable->getRenderBound()`，否则回退 `go->getComponent<Bound>()`），通过相机上的 `FrustumBound::test(bound)` 裁剪并入队。

### 1.2 五处架构缺陷
1. **`Transform3D` 是惰性求值，但整个 `Bound` 家族仍是 `onUpdate()` 每帧轮询**：
   - `Transform3D::getLocalToWorldTransform()`（`T3DTransform3D.cpp:119-147`）在 `mIsDirty` 为真时按需计算并缓存 `mWorldTransform`，无论何时修改位置或朝向都能取到最新世界矩阵；
   - 但 `FrustumBound`、`AabbBound`、`SphereBound`、`ObbBound`、`CapsuleBound` 均没有依赖追踪，只在各自的 `onUpdate()` 中重算世界空间几何体。只要任意物体或相机在 **`onLateUpdate()`**、**后更新的其他 `GameObject`**、**父节点移动**或**树外逻辑**（如直接调 `lookAt()` / `setPosition()`）中改变位姿，其世界包围体/视锥体就会**滞后一帧**；
   - 同时，场景中大量静止不动的物体（如 `26-OcclusionCullingApp` 的 1,521 个城市物件）每帧也要在 `onUpdate()` 里全部空转重算一次世界包围体。
2. **`Camera` 依赖的 `Transform3D` 局部 TRS 回调存在语义缺失与实现缺陷**：
   - `Camera::onStart()` 只向同节点 `Transform3D` 注册了局部 `Position` / `Orientation` / `Scaling` 变化回调（`T3DCamera.cpp:514-526`），而 `Transform3D::setDirty(true, true)` 递归子节点时不会触发子节点的这三类回调（祖先变动时子节点局部 TRS 并未改变，无法也无意义传局部 `(old, new)` 值），且 `Transform3D::onDetachParent()` 未调用 `setDirty(true, true)`；
   - 若相机挂载在移动的父节点（如车辆、角色挂点）下且自身局部坐标不变，`Camera::mIsViewDirty` 不会置真，`getViewMatrix()` 会持续返回旧缓存；
   - 同时，全仓库除 `Camera` 外无任何模块使用这三组局部回调，但每个 `Transform3D` 都因此背负 3 个 `TUnorderedMap`；且 `setLocalMatrix()` 不触发回调、`scale()` 的回调逻辑存在实参笔误（`T3DTransform3D.inl:266-274` 传增量而非实际前后缩放）。移除它并以 `mWorldTRSVersion` 替代可彻底消除二义性与死代码。
3. **为何不能直接复读 `Transform3D::isDirty()` 或只用上游单布尔**：
   - `Transform3D::mIsDirty` 是世界变换缓存 `mWorldTransform` 的脏标记，会在帧内任意组件（如子节点、脚本、`Geometry`）首次调用 `getLocalToWorldTransform()` 时被清回 `false`，后续 `Bound` 再读取时会误判未变；
   - 若在 `Transform3D` 上放单一 `mIsBoundDirty` 并由第一个 `Bound` 清 `false`，在同对象挂载多 `Bound`（如 `renderable->getRenderBound()` + 物理碰撞 `Bound`）时会发生“第一个清脏、第二个漏更新”。
4. **`TreeNode::removeChild(key, action)` 回调实参错误**：
   - `T3DTree.h:175-192` 中按键移除子节点的重载调用的是 `action(static_cast<pointer_t>(this))`，即把**父节点自身**传给回调，并且没有把子节点的 `mParent` 置空；
   - `TransformNode::removeChild(const UUID &)`（`T3DTransformNode.cpp:444-450`）依赖这个回调执行 `n->onDetachParent(this)` 与 `mChildrenUUID.remove(n->getUUID())`，实际作用对象变成了父节点。若在 `Transform3D::onDetachParent()` 中补标脏而不先修这个问题，会把父节点整棵子树错误标脏，而被摘下的子节点反而不标。
5. **`Bound` 启用开关与基类 `Component` 重复冲突且未接入剔除流程**：
   - `Component` 基类（`T3DComponent.h:74-87, 165`）已自带 `bool mEnabled {true}`、`isEnabled()`（非虚，RTTR `"Enabled"`）和 `virtual void setEnabled(bool)`；
   - `Bound`（`T3DBound.h:101-108, 175-176`）又另起了一套 `bool mIsEnabled {false}`，定义了同名 `isEnabled()` 遮蔽基类非虚函数，并注册了重复的 RTTR `"enable"` 属性，且未重写 `supportsEnabled()`；
   - 通过 `Component*` 读写开关（如 Inspector `drawComponentSwitch()`）会出现“读 `Component::mEnabled`、写 `Bound::mIsEnabled`”的不一致；同时 `GameObject::frustumCulling()` 当前也不检查 `FrustumBound` 与物体 `Bound` 的 `isEnabled()`。

---

## 2. 设计方案：C 方案（单调递增版本号 + 惰性按需更新）与视锥同步

### 2.1 为什么选择递增版本号（C 方案）与不变量证明

对比三种方案：
- **A. 上游放单一 `bool`**：仅适合 1 个 `Transform3D` 对 1 个 `Bound`，同一 `GameObject` 挂载多 `Bound` 时第二个会漏更新；
- **B. 每个 `Bound` 各自持 `bool` + 上游通知回调**：可行但需要跨组件注册/反注册回调表，组件添加顺序与 `clone` 重绑容易遗漏；
- **C. 上游单调递增 `uint64_t` 版本号 + 下游各自记录缓存版本号**：只占 8 字节，无跨组件回调表与生命周期解绑问题，天然支持任意数量消费者（`Camera`、多个 `Bound`、渲染与物理系统）。

**为什么版本号不会漏更新**：`Transform3D` 现有脏标记满足一个不变量——**某节点为脏，则它的所有子孙节点都为脏**：
- 读取某节点的世界变换会沿父链递归，把该节点及其所有祖先一起清为干净，但不会清子孙；
- `setDirty(true, true)` 遇到已经为脏的子节点就停止递归，而该子节点的子孙按不变量本来就是脏的。

在这个不变量之下，“本节点或任意祖先发生变化”一定会让本节点的 `mIsDirty` 经历一次从 `false` 到 `true` 的跳变（若本来就是脏的，说明上一次跳变后还没有人读过，版本号已经领先于所有消费者的缓存）。因此每个消费者只要比较“自己缓存的版本号”与“当前版本号”，就一定能发现变化。`uint64_t` 工程上可视为永不溢出，无需归零。

### 2.2 分层改造细节

1. **修正 `TreeNode::removeChild(key, action)`（前置修复）**：
   - `T3DTree.h` 中将 `action(static_cast<pointer_t>(this))` 改为 `action(itr->second.get())`（把被移除的子节点传给回调），并在移除后将 `node->mParent = nullptr`，与指针重载 `removeChild(pointer_t, action)` 行为一致；
   - 回归验证 `TransformNode::removeChild(const UUID &)` 的 `mChildrenUUID` 维护与 `syncHierarchyActiveState()` 调用。
2. **`Transform3D` 维护单调递增世界版本号 `mWorldTRSVersion` 并清理局部 TRS 回调**：
   - 新增 `uint64_t mWorldTRSVersion {1}`（初值为 `1`）及 `uint64_t getWorldTRSVersion() const`；
   - 在 `Transform3D::setDirty(bool isDirty, bool recursive)` 中，仅当 `mIsDirty` 从 `false` 变为 `true` 时执行 `++mWorldTRSVersion`：
     - 同一帧连续多次调用 `setPosition` / `rotate` / `scale`（中间未被读取）仅递增一次；
     - 父节点变动递归子节点 `setDirty(true, true)` 时，所有受影响子树节点的 `mWorldTRSVersion` 同步递增；
     - 在第 1 条修复后，补全 `Transform3D::onDetachParent()` 调用 `setDirty(true, true)`（`onAttachParent()` 已有）。回调发生在 `mParent` 置空之前，脏标记保留到下次读取时按无父节点路径重算，结果正确。
   - **移除无人使用的局部 TRS 变化回调**：删除 `Transform3D` 中的 `PositionChangedCallback` / `OrientationChangedCallback` / `ScalingChangedCallback`、对应的 `add*ChangedCallback` / `remove*ChangedCallback` / `on*Changed` 函数、`mPositionCallbacks` / `mOrientationCallbacks` / `mScalingCallbacks` 三个 `TUnorderedMap` 及 `T3DTransform3D.inl` 中的调用和旧注释，避免与世界变换版本机制产生二义性并减小每个 `Transform3D` 实例开销。
3. **`Camera` 接入版本号并移除回调订阅**：
   - 新增 `uint64_t mProjMVersion {1}` 与 `uint64_t getProjMVersion() const`：在 `setProjectionType`、`setFovY`、`setAspectRatio`、`setOrthographicSize`、`setFarPlaneDistance`、`setNearPlaneDistance`、`cloneProperties` 把 `mIsProjDirty` 置真时同步 `++mProjMVersion`；
   - 新增 `mutable uint64_t mCachedViewXformVersion {0}`：`getViewMatrix()` 判断 `mIsViewDirty || (mXformNode != nullptr && mXformNode->getWorldTRSVersion() != mCachedViewXformVersion)`，重算后写回版本号并清 `mIsViewDirty`。父节点移动、挂接、脱离均可自动感知，并移除 `Camera::onStart()` / `Camera::onDestroy()` 中对 `Transform3D` 三类局部回调的注册与反注册代码。
4. **基类 `Bound` 统一承载缓存版本号，各派生类惰性更新 + 统一启用开关**：
   - **基类 `Bound`（`T3DBound.h/.cpp`）**：
     - 增加 `protected` 成员 `mutable uint64_t mCachedDirtyVersion {0}`，以及虚方法 `virtual void ensureUpdated() const` 和纯虚方法 `virtual void update() const = 0`（`T3DBound.cpp` 已包含 `T3DTransform3D.h`，在 `.cpp` 实现不引入额外头文件依赖）；
     - 基类默认 `ensureUpdated()`：取 `getGameObject()->getTransformNode()`（转为 `Transform3D*`），比较 `xform->getWorldTRSVersion() != mCachedDirtyVersion`；不一致时调用 `update()` 并写回 `mCachedDirtyVersion`；
     - 在 `Bound::cloneProperties()` 中重置 `mCachedDirtyVersion = 0`，所有子类克隆后首次读取自动按新节点变换重算；
     - 在 `Bound::test(Bound *bound) const` 开头先调用一次 `ensureUpdated()` 刷新自身，再分发到 `testSphere` / `testAabb` / `testFrustum` 等派生实现（因为这些实现直接读取本对象的 `mFrustum` / `mAabb` 等成员，不会经过 getter）。
   - **普通几何 `Bound`（`AabbBound` / `SphereBound` / `ObbBound` / `CapsuleBound`）**：
     - 无需各自新增版本号成员或编写 `ensureUpdated()`，直接复用基类 `Bound::mCachedDirtyVersion` 与 `Bound::ensureUpdated()`；
     - 将世界空间几何体（`mAabb` / `mSphere` / `mObb` / `mCapsule`）改为 `mutable`，`update()` 改为 `void update() const override`；
     - 世界几何体的读取接口 `getAabb()` / `getSphere()` / `getObb()` / `getCapsule()` 开头调用 `ensureUpdated()`；
     - 局部几何参数变化（`setParams` / `setOriginal*` / `setCenter` / `setSize` 等）时将继承自基类的 `mCachedDirtyVersion` 重置为 `0`。
   - **`FrustumBound`**：
     - 复用基类 `mCachedDirtyVersion` 缓存 `Transform3D::getWorldTRSVersion()`，自身仅额外增加 `mutable uint64_t mCachedProjMVersion {0}` 缓存 `Camera::getProjMVersion()`；
     - 重写 `void ensureUpdated() const override`：当 `xform->getWorldTRSVersion() != mCachedDirtyVersion` 或 `camera->getProjMVersion() != mCachedProjMVersion` 时调用 `update()` 并同步更新两个版本号（若宿主无 `Camera` 组件则安全跳过，避免仅通过 `setFrustumFaces` 手动构造测试视锥时崩溃）；无需在 `Camera` 上额外维护“视图投影合成版本号”；
     - 将 `mFrustum`、`mOriginalFrustum` 标为 `mutable`，`update() const override` 直接写入它们（不经过非 `const` 的 `setFrustumFaces()`），在 `setFrustumFace` / `setFrustumFaces` / `setOriginalFrustum` / `cloneProperties` 时重置版本缓存，并在 `getFrustum()` 开头调用 `ensureUpdated()`；
     - 对外提供公开方法 `void syncFromCamera()`（内部调用 `ensureUpdated()`）。
   - **淘汰 `onUpdate()` 轮询**：移除 `AabbBound` / `SphereBound` / `ObbBound` / `CapsuleBound` / `FrustumBound` 的 `onUpdate()` 逐帧重算。
   - **合并 `Bound` 启用开关到 `Component::mEnabled`（默认 `true`，不做旧场景兼容）**：
     - 删除 `Bound::mIsEnabled`、`Bound::isEnabled()`、`Bound::setEnabled()` 及 `Bound::cloneProperties()` 对 `mIsEnabled` 的拷贝，统一复用基类 `Component::mEnabled`（默认即 `true`）；
     - `Bound` 重写 `bool supportsEnabled() const override { return true; }`（与 `Camera` / `Renderable` / `Light` / `Skybox` / `Behaviour` 一致，Inspector 正常显示启用开关并消除重复的 `"enable"` 属性；旧序列化场景可忽略重做）。
5. **`ForwardRenderPipeline::cull()` 与 `GameObject::frustumCulling()` 同步检查 `isEnabled()`**：
   - 在 `ForwardRenderPipeline::cull(Scene *scene)` 调用 `go->frustumCulling(...)` 的两处之前显式调用 `syncFromCamera()`（与 `Bound::test()` 内部的惰性检查一起形成显式同步 + 集中预热）：
     - `T3DForwardRenderPipeline.cpp:327`（`#if defined(T3D_EDITOR)` 编辑器相机）：取得 `mEditorCamera` 上的 `FrustumBound`，当 `frustum != nullptr && frustum->isEnabled()` 时调用 `frustum->syncFromCamera()`；
     - `T3DForwardRenderPipeline.cpp:359`（场景相机循环内，`cullingMask & cameraMask` 通过后）：取得 `sceneCamera` 上的 `FrustumBound`，当 `frustum != nullptr && frustum->isEnabled()` 时调用 `frustum->syncFromCamera()`。
   - `GameObject::frustumCulling()`（`T3DGameObject.cpp:745-780`）同步对齐开关语义：
     - 若相机 `frustum == nullptr || !frustum->isEnabled()`，视为未启用视锥剔除（直接提交启用的 `Renderable`）；
     - 物体有效 `Bound` 解析规则：优先取 `renderable->getRenderBound()`；若为 `nullptr`，遍历 `go->getComponents<Bound>()` 取**第一个 `isEnabled()` 为 `true` 的 `Bound`**（不改变通用 `GameObject::getComponent<T>()` 的语义，避免影响外部查询已禁用组件）；
     - 若最终 `bound == nullptr || !bound->isEnabled()`（包括显式指定的 `renderBound` 被禁用），视同无有效包围体，不剔除直接提交。
6. **投影近平面公式核查**：
   - 核对 `FrustumBound::update()`（`T3DFrustumBound.cpp:251-260`）中近平面提取公式（当前使用 `row3 + row2`，匹配未做 DX Z 重映射前的 `Camera::getProjectionMatrix()`，即 OpenGL 风格的 `perspective_RH/LH`）；
   - 补充透视（LH/RH）与正交投影近远平面临界点的单元测试，确保无边缘漏剔/误剔。
7. **帧内时序约定**：
   - `ForwardRenderPipeline::renderForward()` 在 `cull()` 之后才执行 `invokeCameraBehaviours(ctx, camera, true)`（即 `onPreRender`）。版本号方案能保证这里取到的视图矩阵是最新的，但**本帧剔除结果已经确定**，在 `onPreRender` 中移动相机仍会造成一帧剔除滞后；
   - 约定：相机位姿只在 `onUpdate()` / `onLateUpdate()` 中修改，`onPreRender()` 只做视口、清屏等渲染参数调整，并在 `Behaviour` 文档与 `Camera` 注释中写明。

---

## 3. 验收标准与实施任务

### 3.1 验收标准
1. **零滞后同步**：在 `onLateUpdate()`、跨对象更新及父节点移动、挂接、脱离场景下，动态物体 `Bound`、父挂点 `Camera` 视图矩阵与 `FrustumBound` 均做到当帧零滞后同步；同一 `GameObject` 挂载多 `Bound` 互不干扰。
2. **树节点摘除正确**：`TransformNode::removeChild(const UUID &)` 后，被移除节点的 `getParent()` 为空，父节点的 `mChildrenUUID` 正确。
3. **开关语义一致**：`Bound` 统一复用 `Component::mEnabled`（默认 `true`、`supportsEnabled()` 返回 `true`）：未显式禁用的相机正常执行视锥剔除，将 `FrustumBound` 设为 `setEnabled(false)` 后跳过 `syncFromCamera()` 与裁剪；物体挂载多个 `Bound` 时禁用第一个会自动回退使用下一个启用的 `Bound`，全部禁用则不剔除。
4. **静态零空转**：大量静态物件（如 `26-OcclusionCullingApp` 的 1,521 个城市物件）不再每帧在 `onUpdate()` 重算世界包围体。
5. **近远平面临界点正确**：LH/RH 透视与正交投影近远平面边界测试通过，无漏剔/误剔。

### 3.2 任务清单（编号沿用 `E-08` / `E-01` 供下游文档引用）

| 编号 | 状态 | 模块 | 任务内容 | 涉及主要文件 |
|---|---|---|---|---|
| **E-08** | ✅ `c895baf9` `46bfad15` `40d2f67b` | 版本号惰性更新与 `Bound` 开关统一（C 方案） | 修正 `TreeNode::removeChild(key, action)` 回调实参与 `mParent`；`Transform3D::mWorldTRSVersion`（含 `onDetachParent` 标脏）并移除无人使用的局部 TRS 回调表与接口；`Camera::mProjMVersion` 与视图矩阵版本判定并移除回调订阅；基类 `Bound` 统一承载 `mCachedDirtyVersion` / `ensureUpdated()` / `update() const` 及 `Bound::test()` 入口刷新自身，四个几何 `Bound` 直接复用、`FrustumBound` 额外增加 `mCachedProjMVersion`，移除 `onUpdate()` 轮询；`Bound` 合并复用 `Component::mEnabled` 并重写 `supportsEnabled()` | `T3DTree.h`、`T3DTransformNode.cpp`、`T3DTransform3D.h/.cpp/.inl`、`T3DCamera.h/.cpp`、`T3DBound.h/.cpp`、`T3DAabbBound` / `T3DSphereBound` / `T3DObbBound` / `T3DCapsuleBound` / `T3DFrustumBound` |
| **E-01** | ✅ `ab34f3d1` `a56be071` + 注释补齐 | 视锥同步与开关语义对齐 | `FrustumBound::syncFromCamera()` + `ForwardRenderPipeline::cull()`（改造前 327、359 行）与 `GameObject::frustumCulling()` 同步检查 `FrustumBound::isEnabled()` 与物体有效 `Bound::isEnabled()`（`renderBound` 为空时取 `go->getComponents<Bound>()` 首个启用项）+ 投影平面单测 + `onPreRender` 时序约定 | `T3DFrustumBound.h/.cpp`、`T3DGameObject.cpp`、`T3DForwardRenderPipeline.cpp`、`T3DCameraBehaviour.h` |

---

## 4. 实施结果（2026-12-14 核对）

### 4.1 各改造点的代码证据

| §2.2 改造点 | 提交 | 代码证据 |
|---|---|---|
| 1. `TreeNode::removeChild(key, action)` 修正 | `c895baf9` | `T3DTree.h:183` 改为 `action(itr->second)`，把被移除的子节点传给回调；第 186 行 `node->mParent = nullptr` |
| 2. `Transform3D::mWorldTRSVersion` 与移除局部 TRS 回调 | `46bfad15` | `T3DTransform3D.h:392` `mWorldTRSVersion {1}`；`T3DTransform3D.cpp:159` 仅在脏标记跳变时递增；`onDetachParent()`（`T3DTransform3D.cpp:184-189`）调用 `setDirty(true, true)`；`Position` / `Orientation` / `Scaling` 回调表与接口已全部删除 |
| 3. `Camera` 接入版本号 | `46bfad15` | `T3DCamera.h:422-424` `mProjMVersion {1}`、`mCachedViewXformVersion {0}`；各投影 setter 同步 `++mProjMVersion`；`getViewMatrix()`（`T3DCamera.cpp:133`）比较世界版本号；回调订阅已移除 |
| 4. `Bound` 基类惰性更新与开关统一 | `40d2f67b` | `Bound::ensureUpdated()`（`T3DBound.cpp:53-72`）、`Bound::test()` 入口刷新（第 79 行）、`cloneProperties()` 重置版本号（第 135 行）；`supportsEnabled()` 返回 `true`（`T3DBound.h:75`）；`Bound::mIsEnabled` 与重复的 `"enable"` 属性已删除；五个派生 `Bound` 均不再重写 `onUpdate()` |
| 4. `FrustumBound` 双版本号 | `40d2f67b` | `T3DFrustumBound.h:204` `mCachedProjMVersion`；`ensureUpdated()`（`T3DFrustumBound.cpp:112-116`）同时比较世界版本号与投影版本号；`syncFromCamera()`（`T3DFrustumBound.h:76`） |
| 5. `cull()` 显式同步与开关检查 | `ab34f3d1` | `ForwardRenderPipeline::cull()`：编辑器相机 `T3DForwardRenderPipeline.cpp:354`、场景相机第 396 行调用 `syncFromCamera()`，对应的 `frustumCulling()` 调用在第 359、399 行 |
| 5. `GameObject::frustumCulling()` 开关语义 | `ab34f3d1` | `T3DGameObject.cpp:745` 起：`FrustumBound` 未启用时不剔除（第 752 行）；`renderBound` 为空时回退到首个启用的 `Bound`（第 771-785 行）；最终无有效 `Bound` 时直接提交 |
| 6. 投影近远平面单测 | `a56be071` | `IntersectionApp::testFrustumProjectionPlanes()` |
| 7. 帧内时序约定 | `46bfad15` + 后续补齐 | `T3DCamera.h:45-46`、`T3DCameraBehaviour.h:38-40`（类注释）与 `T3DCameraBehaviour.h:62-70`（`onPreRender()` 方法注释）均已写明位姿与投影参数仅在 `onUpdate()` / `onLateUpdate()` 修改，`onPreRender()` 仅调整视口、清屏等渲染参数 |
| 验收用例 | `a56be071` | `IntersectionApp::testBoundAndFrustumSync()`：版本号同步、树节点摘除与管线剔除测试 |

### 4.2 验收实测结果（2026-12-14 实测）

1. **`03-IntersectionApp` 单元测试（NullRenderer，Debug & Release 双配置）**：
   - `source/bin/Windows/Debug/03-IntersectionApp.exe` 与 `source/bin/Windows/Release/03-IntersectionApp.exe` 均退出码 `0`：
     - `E-01 Frustum Projection Tests finished, failures=0`（透视 LH/RH 与正交近远平面临界点通过）
     - `E-08 Bound & Frustum Sync Tests finished, failures=0`（`onLateUpdate` / 跨对象 / 父节点移动挂接摘除、`TransformNode::removeChild(UUID)`、`Bound` 开关统一与多 `Bound` 回退、静态版本号不变通过）
     - `=== IntersectionApp Summary: totalFailures=0 ===`
     - Debug 退出确认 `Total leak objects 0`（NullRenderer 卸载阶段存在两条既有的 `T3DResourceManager(578)` / `T3DRenderWindow(191)` 关机日志 ERROR，与本单测无关）。
2. **`26-OcclusionCullingApp` 静态零空转与视锥剔除实测（D3D11 & GL4）**：
   - 全城 `1,521` 个静态物件仅挂 `AabbBound`（不重写 `onUpdate()` 逐帧重算），`ForwardRenderPipeline::cull()` 视锥裁剪后每帧实际进入 OC 测试的物件数随视野动态变化（`207.2 ~ 926.2` / 全程 `45.0 ~ 926.2`，15 秒默认窗口 `456.8 ~ 748.8`），不再每帧对全部 1,521 个静态物件空转重算包围体；`--check-culling` 全程验证坏帧为 `0`（见 [`Pipeline-OcclusionCulling-Design-todo.md`](Pipeline-OcclusionCulling-Design-todo.md) §6.4）。
3. **遗留项**：无（`T3DCameraBehaviour.h` 注释补齐与上述验收实测均已完成）。
