# Core 前置任务：精确对象操作与组件生命周期

> **待实现** · [ED-02 结构撤销](../editor/ED-02-Editor-Undo-Redo-System-Design-todo.md) 和 [ED-08 剪贴板写入](../editor/ED-08-Editor-Clipboard-Cut-Copy-Paste-Duplicate-Design-todo.md) 的前置任务。下文代码标为“现状”或“拟改”，后者是设计示例。

**例子：同一个 GameObject 上有三个同类型脚本，用户点了删除 B。**

```text
Inspector       [ A ]  [ B ]  [ C ]
                         ↓
现在传类型名     TestBehaviour   → 只能找到某个同类型实例
拟改传身份       宿主 ID + B 的 ID → 只允许移除 B，否则报错
```

看分工：[§1](#ownership)　看回滚与 Undo：[§4](#removal)　看具体改法：[§7](#changes)　看实施顺序：[§8](#delivery)

<a id="ownership"></a>

## 1. 责任与现状

**方案二：`EditorObjectAccess` 放在 TinyEditor。** 它把文档中的目标和恢复数据转换为引擎调用。Core 只公开受控的对象操作，自己维护私有表和生命周期。

```mermaid
flowchart TB
    subgraph Editor["TinyEditor · 一次用户操作"]
        UI["Inspector：删除 B"] --> S["EditorEditService"]
        S --> P["EditorObjectSnapshot：保存 B 的属性和位置"]
        S --> H["UndoManager：整笔成功才入栈"]
        P -->|"读取布局"| E["EditorObjectAccess：解析目标、调用公开接口"]
        H -->|"执行、回放、补偿"| E
    end
    subgraph Engine["T3DCoreEditor · 引擎对象操作"]
        G["GameObject：精确摘除、挂载、更新槽"]
        C["Scene / Component：登记和生命周期"]
        G --> R["RemovalHandle：暂时保活原实例"]
    end
    E -->|"公开 API"| G
    E -->|"查询归属和登记状态"| C
```

依赖方向只有 `TinyEditor → T3DCoreEditor`。Core 不声明、导出或授予 `EditorObjectAccess` 友元权限，不接收 `ComponentRecord`、`ObjectGraphSnapshot`，也不实现通用 `ObjectGraphEdit`。

- **两种构建共用**：修复双表误删、重复注销等问题；原有创建、增删、克隆和加载入口不经过编辑事务。
- **仅编辑器**：指定身份恢复、延迟挂载等声明、实现和导出均用 `#if defined(T3D_EDITOR)` 隔离，见 §7.1。

## 2. 只读访问与身份校验

- **读取 B**：TinyEditor 先校验文档及代次，`EditorObjectAccess` 在目标 Scene 按宿主 UUID 找到 GameObject，再按组件 UUID 解析 B。Core 复核宿主、登记及实际实例，提供只读的层级、组件顺序、更新槽和引用信息；不构造临时对象，不开放私表写权限。
- **恢复 B**：TinyEditor 提供原 UUID，Core 在登记时复核占用与待销毁状态。冲突即失败，不换号、不覆盖。复制时由编辑器提供新 UUID。
- **重接引用**：ED-02/08 决定跨文档策略及哪些引用需要重写；Core 校验类型、归属和完整性。必需引用无法安全断开或恢复时拒绝操作。

## 3. 接口分工：以删除 B 为例

### 3.1 Core：在现有 GameObject 上提供受控操作

拟新增的 `public` 成员节选。按实例单删可供两种构建复用；指定身份、暂存和复挂只供编辑器使用。两种删除共用 §7.2 的精确定位逻辑。

```cpp
// T3DGameObject.h · GameObject::public
TResult removeComponent(Component *instance);  // 普通删除，沿用延迟销毁

#if defined(T3D_EDITOR)
TResult resolveComponent(const UUID &id, Component *&out) const;
TResult detachComponent(Component *instance, RemovalHandle &out);
TResult restoreDetached(RemovalHandle &handle);
TResult finalizeRemoval(RemovalHandle &handle);
#endif
```

### 3.2 TinyEditor：把稳定 ID 转成受控调用

拟改 `Edit/EditorObjectAccess.cpp`。以下为在帧末已复核文档、取得实际业务 Scene 后的调用示例：

```cpp
TResult EditorObjectAccess::detachComponent(
    Scene &scene, const UUID &ownerId, const UUID &componentId,
    RemovalHandle &out)
{
    GameObject *owner = scene.getGameObject(ownerId);
    if (!owner) return T3D_ERR_NOT_FOUND;

    Component *target = nullptr;
    TResult result = owner->resolveComponent(componentId, target);
    if (T3D_FAILED(result)) return result;

    return owner->detachComponent(target, out);
}
```

`removeComponentByUUID` 是 TinyEditor 的单步封装，只有不再需要补偿时才可调用普通删除。**可撤销编辑在提交前使用 `detachComponent`**，由 ED-02 决定复挂或确认。Core 返回实际 `TResult` 和必要的刷新标志；编辑器补充操作阶段、UUID 和字段路径。排队成功不等于执行成功。

<a id="removal"></a>

## 4. 安全点和局部失败保护

**失败回滚复挂原来的 B；提交后 Undo 用同一个 UUID 重建 B。**

```mermaid
flowchart TD
    A["ED-02 保存 B 的值和位置"] --> B["EditorObjectAccess 调用 GameObject 摘除 B"]
    B --> Q{"后续步骤全部成功？"}
    Q -->|"否或取消"| R["restoreDetached：复挂原 B"]
    R --> F["不重跑 Awake，不写历史"]
    Q -->|"是"| C["finalizeRemoval：确认删除并入销毁队列"]
    C --> H["ED-02 发布一条删除历史"]
    H -->|"用户按 Undo"| U{"旧登记已释放？"}
    U -->|"否"| W["报告忙，保留历史游标"]
    U -->|"是"| N["EditorObjectAccess 按记录调用 Core 重建 B"]
```

- **何时执行**：ED-17 在主线程帧末调度。`endFrame()` 先销毁组件、再销毁节点、最后执行帧末任务。任务中新排队的销毁未必当帧完成，不强制冲刷无关队列。
- **提交之前**：恢复或复制时，显式指定 Scene 和最终身份，延迟登记、接线及启动。暂存对象不得污染活动场景、相机表或更新队列；互引对象必须一起可见时，只对该组依赖做受控挂载。
- **失败归谁**：Core 清除单次操作的部分写入；TinyEditor 按 ED-02 §6 逆序补偿已完成步骤。无法恢复时返回严重错误。Core 不保存跨步骤日志。
- **不可逆边界**：全部可失败步骤完成后才派发生命周期、最终销毁或通知观察者。无法延迟且后续仍可能失败的组合须事先拒绝。提交后通知异常单独报告，不承诺撤回脚本的外部副作用。

## 5. 挂载与释放不变量

检查一次操作是否完整，看这五处：

- [ ] **身份**：双表和顺序表中的组件一一对应，宿主正确；Transform 还要核对 `mTransformNode`（§7.2）。
- [ ] **队列**：更新位置可恢复，删除后无残留；待 Start 不重复，Bound 引用能断开和重接（§7.2–7.3）。
- [ ] **层级**：子链、子数和 `mChildrenUUID` 一致；接线后统一同步激活状态和 Prefab 映射（§7.4、§7.6）。
- [ ] **内置组件**：资源和接线就绪后只启动一次；Camera 只在所属 Scene 精确登记（§7.5）。
- [ ] **Behaviour**：按 Play / `executeInEditMode()` 和层级激活条件执行 `Awake → 刷新 Enable → 延迟 Start`。禁用不等于永不 Awake。移除时已启用才 Disable，已 Awake 才 Destroy；回调中的结构修改延后执行。

## 6. 交付门槛与自动化测试

Core 测试直接调用引擎公开接口，不编译或链接 `EditorObjectAccess`。文档寻址、整笔补偿、快照往返和历史验收归 ED-02 §9，跨根复制与引用映射归 ED-08 §8。

<details>
<summary>展开 6 组 Core 用例：精确删除、队列、身份、层级、故障注入、双构建</summary>

1. 同宿主三个同类型 Behaviour，按实例移除中间项；编辑器构建另测按 UUID 解析、摘除后复挂、确认销毁后按原 ID 重建。检查两张表、顺序、更新槽、Start 与 Update/Late/Fixed 次数；错误宿主、重复 ID、第二个 Transform、移除必需 Transform 均无变更。
2. 预设槽与回退槽分别覆盖删除、恢复、重排；删除待 Start、禁用、未 Awake、`executeInEditMode` 及不调基类 Destroy 的脚本。确认无重复回调、遗留强引用和下一帧失效访问。删除并恢复 Bound、两个同 order 相机中的一个，另一相机保持不变。
3. 延迟构造后放弃，验证全局表、活动 Scene、相机和脚本均未受影响；完成互引对象挂载时，首个回调即可解析全部依赖。同帧保 ID 恢复须等旧键释放，撞键与迟到注销均不影响原件或新实例。
4. 跨父移动、同级中间插入、原位复挂及活动父切换，验证子链、Transform UUID 顺序、Prefab 双数组与运行时映射。拒绝环、越界、无效父级及错误引用。
5. 分别在构造、资源准备、索引插入、挂载和摘除中注入失败，检查本次操作无残留、无提前回调；局部恢复校验失败返回严重错误。
6. 连续挂载、摘除、销毁及卸载场景/游戏插件，确认全局表和强引用回到基线。验证 Editor 与 Runtime 双构建、原场景/Prefab 读写与既有运行时路径，无编辑器接口泄漏到 Runtime。

</details>

<a id="changes"></a>

## 7. 文件级改造清单

只看删除 B 的改法：**§7.7 保留所选 ID → §3.2 在 TinyEditor 解析目标 → §7.2 在 Core 锁定 B → §7.3 安全注销**。

### 7.1 文件归属：适配类放 TinyEditor，底层操作留在 Core

```text
source/
├─ Editor/TinyEditor/Edit/
│  ├─ EditorObjectAccess.h             新增：面向编辑器的对象访问接口
│  └─ EditorObjectAccess.cpp           新增：目标解析、记录转换、调用 Core
└─ Core/
   ├─ Include/Kernel/T3DGameObject.h   扩展：公开操作和句柄声明
   ├─ Source/Kernel/T3DGameObject.cpp  扩展：双表、队列、句柄实现
   └─ Include/、Source/               其余引擎类见 §7.3–7.6
```

`RemovalHandle` 是 **Core 定义、TinyEditor 暂时持有** 的不透明句柄。完整公开类型放在 `T3DGameObject.h` 的编辑器分支，私有实现及构造、移动、析构在 Core 内完成。外部可创建空句柄并按引用传回原宿主，不能访问内部指针、队列或登记表。

<details>
<summary>展开：拟增接口、句柄寿命与 CMake 接入</summary>

- **查询**：`GameObject::readComponentLayout` 按序返回 `{componentId, componentIndex, slotKind, slotKey, indexInSlot}`。Scene 和 Component 的只读查询区分可用、已登记、待销毁。借用指针仅当前调用有效。
- **创建**：`Scene::createDetachedNode` / `GameObject::createDetachedComponent` 接收最终身份。`GameObject::attachComponent` / `TransformNode::insertChildAt` 按指定位置接线。属性、层级、引用和资源齐备后 `finishAttachment` 启动，提交前可 `discardAttachment`。Core 只接收引擎类型和参数，恢复记录的拆解见 [ED-02 §3.2.3](../editor/ED-02-Editor-Undo-Redo-System-Design-todo.md)。
- **摘除**：`GameObject::detachComponent` / `Scene::detachSubtree` 返回只移动、不可复制的局部句柄。句柄绑定原操作和宿主，必须在当前安全点内确认或复挂，拒绝错宿主、重复使用和跨帧使用。不得入历史或替代 ED-02 的纯值临时键。未确认退出须释放暂存或复挂原件，恢复失败必须上报。
- **构建**：[Tiny3D.h](../../../source/Core/Include/Tiny3D.h) 已聚合 `T3DGameObject.h`，无需包含 TinyEditor 头。仅 Core 的句柄及受控扩展按 `T3D_EDITOR` 成对隔离并正确导出。`EditorObjectAccess` 只加入 [TinyEditor/CMakeLists.txt](../../../source/Editor/TinyEditor/CMakeLists.txt)，不使用 `T3D_ENGINE_API`，不加入任何 Core 构建目标。不要手改反射生成文件。

</details>

### 7.2 必改：GameObject 的精确增删、顺序与更新队列

文件：[Include/Kernel/T3DGameObject.h](../../../source/Core/Include/Kernel/T3DGameObject.h)、[Source/Kernel/T3DGameObject.cpp](../../../source/Core/Source/Kernel/T3DGameObject.cpp)。

**现状：两次 `find`，可能选中不同实例。** 下面是一种可能的排列，两个无序多重映射没有共同的“第一项”。

```text
                          find 命中      按实例定位 B
mComponents       [ A, B, C ] → A        [ A, ·, C ]
mComponentObjects [ C, A, B ] → C        [ C, A, · ]
```

**拟改：先锁定 B，再核对两张表。** `target` 是已经解析并保活的组件指针。旧名称/模板入口也只按类型选一次，然后共用这段定位逻辑。

```cpp
// GameObject::findComponentEntries 内部示意，尚未修改任何容器。
auto findUnique = [target](auto &table, const auto &key) {
    auto range = table.equal_range(key);
    auto hit = table.end();
    for (auto it = range.first; it != range.second; ++it) {
        if (it->second.get() != target) continue;
        if (hit != table.end()) return table.end(); // 同一实例重复登记
        hit = it;
    }
    return hit;
};

auto byType = findUnique(mComponents, type);
auto byName = findUnique(mComponentObjects, type.get_name().to_string());
if (byType == mComponents.end() || byName == mComponentObjects.end())
    return false; // 缺项或重复：两张表都不动
```

`detachComponentInternal` 还要校验宿主、必需 Transform 和更新槽。全部通过后，保存位置并按命中的迭代器摘除，不能再按类型擦除。

<details>
<summary>展开：旧接口兼容、加载、顺序和更新队列</summary>

- **旧接口**：Runtime 保留 Disable 和入队时序。`removeComponents(type)` 先收集实例再逐个处理；`removeAllComponents()` 保留整对象销毁路径，允许此时移除 Transform。编辑器可撤回阶段不调 `invokeDisable`、`destroyComponent` 或 `unregister`。
- **挂载**：拆开 `addComponent` 的 RTTR 构造、宿主/双表/Transform/队列接线、启动。`cloneSelf` 和 `setAllComponents → setupTransformNode/setupComponents` 复用检查。加载时 `mComponentObjects` 已填好，不重复插入。Runtime 单加仍即时启动；工具态关闭回调时不建宿主强引用、不启动。不得用 `cloneSelf()` 离线恢复。
- **显示顺序**：拟增编辑器专用 `mComponentOrder`，随新增、克隆、加载、移除、全清和复挂同步。保留 `Components` 反射字段及 `getAllComponents()` 类型。旧数据按稳定类型名和 UUID 建立初始顺序，首期只保证会话内保序，不改磁盘格式。
- **更新顺序**：`putUpdatingQueue` 优先精确类名，再选 Behaviour 槽。预设 `mUpdateComponents` 按槽内索引插入；回退 `mUpdateComponents2` 实际是 [std::multimap](../../../source/Platform/Include/T3DType.h)，只能在 `equal_range(typeName)` 内恢复相对位置。改正头文件“无序队列”的描述。槽配置不兼容时拒绝恢复。
- **引用清理**：`eraseUpdatingQueue` 按指针摘除，之后核对两处均无残留。`unlinkComponentReferences` 不能只查一个 `Renderable`，须断开所有指向目标 Bound 的连接，复挂时恢复同一组连接。

</details>

### 7.3 必改：登记、待启动和延迟销毁

文件：[Include/Component/T3DComponent.h](../../../source/Core/Include/Component/T3DComponent.h)、[Source/Component/T3DComponent.cpp](../../../source/Core/Source/Component/T3DComponent.cpp)、[Include/Resource/T3DScene.h](../../../source/Core/Include/Resource/T3DScene.h)、[Source/Resource/T3DScene.cpp](../../../source/Core/Source/Resource/T3DScene.cpp)，以及 §7.2 的 `GameObject`。

**拟改 `Component::unregister()`：旧 B 迟到的清理不能删掉新 B。**

```diff
 void Component::unregister()
 {
     mGameObject = nullptr;
-    msComponents.erase(mUUID);
+    auto it = msComponents.find(mUUID);
+    if (it != msComponents.end() && it->second.get() == this)
+        msComponents.erase(it);
 }
```

`Component(const UUID&)` 和 `onPostLoad()` 共用登记检查：同键同实例可重复调用，同键异实例报冲突。构造函数和 `void` 回调不能返回 `TResult`，工厂或加载边界必须复核，失败不挂载。

<details>
<summary>展开：Scene 归属、指定 UUID 构造、待 Start 和最终释放</summary>

- **Scene 登记（公共修复）**：`addGameObject` 检查 `emplace` 的成功位，`removeGameObject(GameObject*)` 校验键与实例再删。保留显式按 UUID 删除入口，但迟到销毁不得使用它。`GameObject::destroyGameObject` 目前从 `getCurrentScene()` 删除；编辑器路径须带入实际所属 Scene，不能因切换宿主而删到另一棵树，也不能把无所属场景的模板当活动对象。
- **指定身份（编辑器扩展）**：现有 `GameObject(name, managed=false)` 仍生成 UUID；增加内部指定最终 ID 的未登记构造路径，复用更新槽初始化。组件使用已有 RTTR 的 UUID 构造入口，在构造前设置仅限本次工厂调用的延迟登记上下文，匹配目标身份并在退出时恢复；`onPostLoad` 也必须遵守暂存状态。禁止先登记再 `setUUID`，禁止切换全局序列化开关。无法安全构造的类型返回不支持。
- **待 Start**：`Scene::enqueuePendingStart` 拒绝已启动或重复实例；新增按实例撤下待启动项的内部接口，复挂恢复原位置。`flushPendingStart` 已把队列交换到局部 `batch`，调用或重新排队前还须核对实例仍挂载、所属场景正确且未待销毁。`onUnload` 释放残留待启动强引用。`GameObject::tryAwakeBehaviour` 的编辑器路径使用目标 Scene，与 `awakeBehaviours(scene)` 一致，不能误投到宿主队列。
- **最终释放**：确认后才对已启用 Behaviour 调用 `invokeDisable`，进入既有 `destroyComponent` / `destroyGameObject` 路径；整树仍按子节点优先、组件先于节点处理。保留 `destroyComponents` 对 `wasAwaked()` 的判断及无条件 `unregister`、清宿主兜底。检查 `msWaitingDestroyComponents` 和 `msWaitingDestroyGameObjects`，旧键未释放时禁止同 ID 重建，交调用方在下一个安全点复核。

</details>

### 7.4 必改：Transform 指定位置挂载与重排

文件：[Include/Component/T3DTransformNode.h](../../../source/Core/Include/Component/T3DTransformNode.h)、[Source/Component/T3DTransformNode.cpp](../../../source/Core/Source/Component/T3DTransformNode.cpp)。当前头文件定义的是 `USE_GENARAL_MULTI_TREE`，应修改继承 `TreeNode` 的 `#else` 分支，不是前面的旧兄弟链实现。

**把 C 移到 B 前面**：先摘 C，再按索引 1 插入。两行必须同时变化。

```text
                     原顺序             移动后
TreeNode 子节点      [ A,  B,  C ]  →  [ A,  C,  B ]
mChildrenUUID       [ TA, TB, TC ]  →  [ TA, TC, TB ]
                       ↑
                A 的 Transform UUID，不是 A 的 GameObject UUID
```

<details>
<summary>展开：通用树头插修复、跨父移动与恢复路径</summary>

1. **通用树的必要修复**：[source/Utils/Include/T3DTree.h](../../../source/Utils/Include/T3DTree.h) 的 `insertAfterChild` 在判断空前驱前已访问 `prevNode->getKey()`，且没有像 `addChild` 那样设置 `mParent` 和 `mIsDirty`。先处理空前驱表示头插；非空前驱必须按键及实例属于当前父节点。拒绝已挂载、重复键和自身挂载，成功时同步 `mChildren`、`mChildrenMap`、`mSelfItr`、`mParent` 及脏标志；失败撤销本次插入。`removeChild(pointer, ...)` 也要确认同键同实例。此模板同时被 `ImWidget` 使用，不引入 Scene、UUID 策略或编辑器依赖。
2. **Transform 层包装**：拟增 `insertChildAt(node, index)`，索引基于摘除后的序列，范围 `[0, childCount]`。校验父链无环、目标身份和归属；在同一位置插入子 Transform 的 UUID 到 `mChildrenUUID`，不要写 GameObject UUID。尾插复用 `addChild` 的语义；不要仅调用基类插入后漏掉 `onAttachParent`。同父排序优先移动现有列表项和对应 UUID，不拆挂无关兄弟。
3. **跨父移动**：保活节点，保存旧父级、位置和局部 TRS；在 `GameObject::ActiveSyncScope` 内完成受控摘挂及局部值写入，失败恢复旧位置与 TRS。该作用域析构只减计数，不会自动刷新；层级稳定且允许派发时，对受影响根调用一次 `syncHierarchyActiveState()`。复用 `Transform3D::onAttachParent/onDetachParent` 的变换缓存失效逻辑。
4. **恢复路径**：`setupHierarchy()` 目前从全局 `msComponents` 查找并忽略缺项及插入失败。未登记对象不能走该路径；由受控挂载接口使用已解析的子实例，校验派生类型、重复挂载、顺序及返回值。加载已有 `mChildrenUUID` 时只建实际子链，不能重复追加序列化项。

</details>

### 7.5 必改：相机按实例登记，避免误删和串场

文件：§7.3 的 `Scene`，以及 [Include/Component/T3DCamera.h](../../../source/Core/Include/Component/T3DCamera.h)、[Source/Component/T3DCamera.cpp](../../../source/Core/Source/Component/T3DCamera.cpp)。

**现状**：`mCameras.erase(camera->getOrder())` 会删掉同一 order 的所有相机。

**拟改**：order 只用来缩小查找范围，实例指针才是删除依据。

```cpp
TResult Scene::removeCamera(Camera *camera)
{
    if (!camera) return T3D_ERR_INVALID_PARAM;
    auto range = mCameras.equal_range(camera->getOrder());
    for (auto it = range.first; it != range.second; ++it) {
        if (it->second != camera) continue;
        mCameras.erase(it);
        return T3D_OK;
    }
    return T3D_ERR_NOT_FOUND;
}
```

- `addCamera` 区分同实例重复登记和异实例 UUID 冲突。`Scene::onPostLoad` 的补登记与 `Camera::onStart` 共用检查，保留 Player 加载时 current 为空的路径。
- `Camera::setOrder` 实际委托 `updateOrder`。未登记的相机只设置值；已登记的通过所属 Scene 的可检查接口迁移键，失败保留旧 order 和登记。`onStart`、`onDestroy` 及重排必须指向同一实际 Scene；编辑器可在登记时保存非拥有的归属信息，摘除、卸载时清除，禁止延迟回调解引用已释放的 Scene。Game RT 重绑只返回需求标志。

### 7.6 按支持类型接入：资源和 Prefab

- [T3DGeometry.cpp](../../../source/Core/Source/Component/T3DGeometry.cpp) / [T3DSkybox.cpp](../../../source/Core/Source/Component/T3DSkybox.cpp)：`onLoadResource` 均为 `void`。编辑器先验证 Mesh、指定 SubMesh、Material 可解析，再调用 `setMeshObject` / `setMaterial` 并核对结果。精确恢复时不接受 Geometry 自动退回首个 SubMesh，也不能把 Skybox 仅输出日志当成功。优先复用现有接口；若无法在替换旧资源前检查成功，在对应 `Include/Component/` 头和实现中补可返回 `TResult` 的准备函数，不改全体组件虚函数签名。
- [T3DPrefabInstance.h](../../../source/Core/Include/Component/T3DPrefabInstance.h) / [T3DPrefabInstance.cpp](../../../source/Core/Source/Component/T3DPrefabInstance.cpp)：`rebuildRuntimeMapFromSerializedUUIDs()` 当前先清表、按两数组较短长度遍历并跳过未命中项。拟抽出可检查的重建入口，先校验等长、模板键唯一、实例归属和目标完整性，构造候选映射后再交换；失败保留原表。模板键如何分配、哪些引用需要改写仍由 TinyEditor 决定。

### 7.7 默认不改的文件与下游接入

- [T3DAgent.cpp](../../../source/Core/Source/Kernel/T3DAgent.cpp)：保留 `endFrame()` 的 `destroyComponents → destroyGameObjects → runFrameEndTasks` 顺序。测试帧末新投递的销毁，不新增全局队列冲刷或 Core 事务调度器。
- [T3DBehaviour.cpp](../../../source/Core/Source/Component/T3DBehaviour.cpp)、[T3DTransform3D.cpp](../../../source/Core/Source/Component/T3DTransform3D.cpp)：复用 `invokeAwake`、`refreshActiveState`、`invokeStart`、`invokeDisable` 及父级变化回调；不由编辑器写脚本状态位或模拟回调。
- **另由 ED-02/14 接入**：[UIInspectorWindow.cpp](../../../source/Editor/TinyEditor/UIInspectorWindow.cpp) 当前通过 `getComponents<Component>()` 枚举，`applyPendingActions()` 又把选中的组件转成类型名再 `removeComponent(name)`。改为按有序布局绘制；点击时提交文档、宿主和组件 UUID 给 `EditorEditService`，执行时由 `EditorObjectAccess` 解析。创建及 Reset 同样走服务，不再自行 `notifySceneModified()`。[EditorSceneImpl.cpp](../../../source/Editor/TinyEditor/EditorSceneImpl.cpp) 仅核对宿主与 runtime 的转发边界。

<a id="delivery"></a>

## 8. 建议实施顺序与测试入口

1. **精确移除**：先补 §6 第 1、2 项的失败用例，再改双表按实例定位、重复注销、待 Start、Bound 与同 order Camera。验证普通增删不依赖编辑器，暂不开启保 ID 回放。
2. **身份与保序**：接入 §7.1 只读查询、最终身份构造、顺序与更新槽位置；验证创建、克隆、加载及销毁后两表和队列一致。覆盖 §6 第 1、3 项。
3. **受控挂载和层级**：补齐临时句柄、延迟启动、复挂、首中尾插入和跨父移动；覆盖 §6 第 3–5 项。Core 独立测试通过后，在 TinyEditor 接入 `EditorObjectAccess` 和 ED-02 结构命令。
4. **资源与集成**：按 §7.6 逐类开放，验证 §6 第 5、6 项。未通过资源或引用恢复测试的类型明确拒绝，不能降级为直接写入。

<details>
<summary>展开：测试文件、链接目标和回归范围</summary>

**拟新增测试文件**：`source/Tests/CoreObjectLifecycle/CMakeLists.txt`、`CoreObjectLifecycleTests.cpp`。在 [source/CMakeLists.txt](../../../source/CMakeLists.txt) 建立 Core 目标后按 `if(TARGET T3DCore)` 接入子目录，不依赖启用 Samples。参考 [Tests/UIContract/CMakeLists.txt](../../../source/Tests/UIContract/CMakeLists.txt) 的独立可执行目标布局，但不复用已链接 `T3DCore` 的 `UIContractSupport` 给编辑器测试。

- `CoreObjectLifecycleTests` 链接 `T3DCore`，覆盖公共修复、旧接口、加载和销毁；若 `TARGET T3DCoreEditor` 存在，再建 `CoreEditorObjectLifecycleTests`，定义 `T3D_EDITOR`、链接 `T3DCoreEditor`，追加延迟挂载、保序及失败注入。两目标可共用测试源，不在一个进程混链两套 Core。
- 测试夹具初始化 `Agent` 所需的组件顺序、RTTR 类型和测试 Scene，记录回调计数；每例收尾完成销毁并核对登记表、强引用和队列基线。通用树另测空前驱头插、同键异实例、已挂载节点、插入后移除与 `ImWidget` 使用场景。外部测试只经 `<Tiny3D.h>` 使用 Core。
- 新目标接入后，分别构建并运行上述测试，回归原场景/Prefab 读写和插件加载。最后在 TinyEditor 验证“删除第二个同类型 Behaviour → Undo → Redo”，同时检查 UUID、顺序、更新次数与 Inspector 选中目标。这一步属于 ED-02 集成验收，不是 Core 单测。

### 8.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 联调验证）

1. **自动化单测（`XXTests`）**：
   - `CoreObjectLifecycleTests`（Runtime 变体 `T3DCore`）与 `CoreEditorObjectLifecycleTests`（Editor 变体 `T3DCoreEditor`）已在 `source/Tests/CoreObjectLifecycle/` 落地，直接构建并运行（同时可联动 `EditorUndoRedoTests` 验收上层编辑服务）：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target CoreObjectLifecycleTests CoreEditorObjectLifecycleTests EditorUndoRedoTests
     .\source\bin\Windows\Debug\CoreObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\CoreEditorObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\EditorUndoRedoTests.exe
     ```
2. **`D:\private\TestProj` 编辑器联调验证**：
   - 打开 `D:\private\TestProj`（`SimpleScene.tscene` 的 `Cube` 已挂 `NewBehaviour`），复挂第二个 `NewBehaviour` 后实测“删除第二个同类型 Behaviour → Undo → Redo”及跨父重排（测毕不保存或还原 `SimpleScene.tscene`）：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj -o
     ```

</details>
