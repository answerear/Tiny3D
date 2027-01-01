# ED-02 设计与实现计划：TinyEditor 文档级 Undo / Redo 与 Edit 菜单

> 状态：待实施。普通可逆属性可先接入；结构编辑须等 [Core 精确对象操作与组件生命周期](../core/Core-Editor-Object-Lifecycle-todo.md) 通过测试，不能用按类型删除或事后修改 UUID 过渡。

## 1. 范围与协作

同一编辑动作产生一条可逆事务。撤销、重做和初次提交共用目标校验、原子写入与失败处理。覆盖 Inspector、Hierarchy、Scene Gizmo、组件菜单和场景对象剪贴板。不记录磁盘资产操作、编辑器偏好、纯视口移动、单独选择变化或 Play 期间的运行时修改；不把内存历史当作持久恢复档案。

**业务层只表达编辑意图，不另写撤销记录。** TinyEditor 的 `EditorEditService` 统一接收可撤销的文档编辑，自动采集变化并交给 `UndoManager`。自动记录只覆盖经该服务发起的编辑，不全局拦截 Core setter、RTTR 写入或生命周期通知。直接修改引擎对象不会自动入栈，文档编辑不得先改对象再补录历史。

- **ED-01** 负责唯一命令表、菜单与快捷键作用域。ED-02 提供历史状态与执行回调，不创建另一套命令系统。[ED-08](ED-08-Editor-Clipboard-Cut-Copy-Paste-Duplicate-Design-todo.md) 负责剪贴板、复制策略和组件粘贴，涉及文档写入时通过 `EditorEditService` 提交一次复合编辑。
- **ED-22 阶段 A** 提前交付 `SelectionManager`。历史使用当前文档的 `SelectionSnapshot`，含有序 `SelectionKey`、活动项和 Shift 锚点；单选是其特例。多选 UI 和高级 Inspector 可在此后接入，不互为前置。
- **ED-10 `EditorDocumentManager`** 唯一维护文档身份、版本、保存点、脏状态和恢复点。ED-02 按文档维护历史及保存点在栈中的位置，向 ED-10 报告状态变化。ED-11 负责场景文件流程，ED-13 负责 Play / Stop；二者通过 ED-10 决定切换与恢复。
- **ED-17 `EditorTaskManager`** 负责排队、互斥、取消、主线程帧末调度和完成通知。ED-02 只保存请求票据和历史前置条件，不另建任务调度器。
- **Core** 提供受控读取、精确增删与挂载、保序、延迟初始化和单次操作的局部失败保护。TinyEditor 负责快照、身份与引用映射、整笔编辑的预检、执行顺序、提交及失败补偿。编辑器不改引擎私表、不手工模拟脚本回调。

设计参考：借鉴 Unity [SerializedObject](https://docs.unity3d.com/6000.0/Documentation/ScriptReference/SerializedObject.ApplyModifiedProperties.html) 的属性提交和 [Undo](https://docs.unity3d.com/6000.0/Documentation/ScriptReference/Undo.html) 的专用结构操作，以及 UE [IPropertyHandle](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Editor/PropertyEditor/IPropertyHandle) 的属性封装和 [FScopedTransaction](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Editor/UnrealEd/FScopedTransaction) 的作用域分组。TinyEditor 要求显式提交；撤销分组本身不保证失败回滚，后者另按 §6 实现。

## 2. 当前约束与安全边界

1. `source/Core/Include/Kernel/T3DGameObject.h` 公开的是按名称/模板增删；按 `RTTRType` 的实现受保护。`GameObject::removeComponent(Component*)` **不存在**。`T3DGameObject.cpp` 的单删按类型找首项，无法保证删除选中的第二个同类型 Behaviour。两张组件表是无序多重映射，不能拿迭代顺序作恢复序号。
2. 受管 GameObject 构造会向当前 Scene 登记；`T3DComponent.cpp` 在构造及 `onPostLoad()` 尝试登记 `msComponents`，注销按 UUID 擦除。先创建原 ID 副本再清理可能让原件丢失登记。`GameObject::clone()` 也会挂载并启动组件。禁止用临时活对象、切换全局序列化开关或扫描删除“多余键”模拟隔离。
3. `T3DAgent.cpp` 的 `endFrame()` 先销毁组件、再销毁节点、再运行帧末任务。任务内新投递的销毁可能尚未注销。旧键释放、按实例核对登记、批次内销毁顺序由 Core 保证；编辑器不能每个 op 都强行冲刷全局队列。
4. `T3DSystemPrerequisites.h` 中 `RTTRObject` 是 `rttr::instance` 别名，并非对象基类。`T3DBinSerializer.h` 提供 `TResult serialize(DataStream&, const RTTRObject&)` 和 `TResult deserialize(DataStream&, RTTRVariant&)`，后者不是返回指定智能指针的工厂。两者都不提供脱离对象构造的图恢复事务。历史采用 TinyEditor 持有的值记录，不要求继承 `RTTRObject`，也不假设 T3DB 能自动迁移插件类型。
5. `EditorSceneImpl` 是宿主，会把对象与相机操作转给 runtime Scene。寻址必须先核对文档与实际编辑树，再使用 `EDITOR_SCENE.getGameObject(id)` 并核实宿主和组件身份。不得把宿主、编辑相机、编辑器专用根或其他文档中碰巧同 UUID 的对象当作目标。

## 3. 历史模型与接口

### 3.1 每文档状态

以稳定的 `{工程代次, 文档 ID}` 分栈，不以文件路径、当前选中项或单一场景 UUID 分栈。主场景与 Prefab 隔离编辑分别拥有历史。每栈含：

- `transactions`、已执行条数 `cursor ∈ [0, size]`、可空 `cleanCursor`、历史版本、基线状态 ID 与各边界状态 ID。`transactions[cursor - 1]` 是下一个 Undo，`transactions[cursor]` 是下一个 Redo。状态 ID 区分同一数字游标上的不同分支；历史版本用于阻止过期任务。
- `UndoTransaction`：稳定事务 ID、显示名、正序 `ops`、`selectionBefore/After`、合并策略与时间戳、格式/字段版本、前后状态 ID。未提交的嵌套事务、连续会话、待执行请求与已提交历史分开保存。
- 每个操作仅存目标 UUID、稳定类型名和字段路径、纯数据前后值或完整图快照。历史、预览会话和异步票据不得跨帧保留 `GameObject*`、`Component*`、引擎智能指针、RTTR 类型/属性/`RTTRVariant`、游戏 DLL 的执行器或析构器。操作实现留在宿主；反射只在当前调用解析和转换。

### 3.2 TinyEditor 拟新增接口

以下列出语义而非已有 C++ 声明。`EditorApp` 先建立文档、任务和选择服务，再依次创建 `UndoManager`、`EditorEditService` 和窗口；关闭时先拒绝新请求、结束预览、取消并等待在途执行，再按相反顺序释放。

#### 3.2.1 业务入口：`EditorEditService`

窗口和命令回调提供稳定目标、编辑意图及输入值，不构造 `UndoTransaction`，不直接调用 `record*`，也不自行标脏或刷新其他窗口。服务按编辑类型选择 §4 的操作，负责采集原值、组织变更和提交；`UndoManager` 按 §6 执行、发布历史、向 ED-10 报告并汇总刷新。Core 只提供数据和对象操作，不依赖编辑器历史。

- **普通属性**：`ImPropertyDrawer` 绑定 `EditorPropertyHandle`。句柄只保存文档身份及代次、稳定目标集合、声明类型和字段路径。`getValue()` 按需解析并支持混合值；`setValue(value)` 委托服务的 `setProperty`，由服务复核写权限、采集各目标原值及 Prefab 覆盖，按 §3.3 计算差量。新增受支持字段无需编写撤销逻辑。
- **连续编辑**：公共控件和 Gizmo 通过服务开始会话、更新预览、确认或取消（§5）。服务保留首次修改前的值，确认时接管已预览结果，不逐帧调用单次编辑接口。
- **结构编辑**：`createGameObject`、`deleteGameObject`、`duplicateGameObject`、`addComponent`、`removeComponent`、`setParent` 接收稳定目标及操作参数。服务在删除前捕获原件，创建时记录最终身份和配置；结构变化不能靠普通字段差量推断。
- **复合编辑**：已有命令由服务自动分组。新工具可通过 `EditorEditService.beginTransaction(name)` 组合编辑意图，内部使用下述 `ScopedUndoTransaction`。例如创建 Camera、添加组件、设置位置只提交一次；尚未创建的目标用事务内临时键引用，执行时解析为最终 UUID，历史只留最终值。临时键不得跨事务复用，提交返回票据而非活对象。无法完整表达副作用时增加专用适配和回滚测试，否则拒绝编辑。

单次编辑和会话确认沿用下述提交结果与完成通知。Undo / Redo 命令直接调用 `UndoManager`，回放和失败回滚复用底层操作，不重新发起业务编辑。其他任务中提到的“写入 `UndoManager`”或“使用 `ScopedUndoTransaction`”由服务内部完成，窗口不再包一层事务。

#### 3.2.2 历史管理与内部录制：`UndoManager`

- `canUndo/canRedo`、`getUndoName/getRedoName`：只查询激活文档的已提交记录及当前守卫。`undo/redo`、`submit(transaction)` 返回拒绝原因或 ED-17 请求票据；完成回调携带实际 `TResult`、失败阶段、操作序号和目标 UUID。**受理不是成功。**
- `ScopedUndoTransaction`：`beginTransaction(name)`、`recordOperation(op)`、显式 `commit()` 与 `cancel()`。内层提交只合并到外层，最外层才提交一次。未显式提交的析构路径必须取消并还原预览；内层失败令外层失败，不允许只提交成功的前半段。空操作与前后相同的操作不入栈、不截断 Redo。
- `recordPropertyChange`、`captureComponentProperties`、`recordComponentSnapshot` 接收或当场转换为值记录。区分**待应用**和**已预览**，前者由事务执行，后者提交时验证现场并接管原值，禁止重复调用 setter。`beginContinuousEdit`、`commitContinuousEdit`、`cancelContinuousEdit` 见 §5。
- `prepare(direction, plan, context)` 由各操作向同一份 **TinyEditor 执行计划**追加依赖、目标状态与恢复方式，返回 `TResult`。`UndoPostContext` 汇总失效引用、相机 RT、Hierarchy、Inspector、Prefab 与选集刷新请求，不保存对象地址。
- `invalidatePending(scope)`、`suspendDocument`、`resumeDocument`、`discardDocument` 分开处理过期请求、临时冻结、验证恢复和最终关闭。`clear()` 只用于已获准的整体清理，不等于保存成功。`markClean` 必须绑定 ED-10 确认写入的文档、版本和状态 ID。

#### 3.2.3 对象访问：`EditorObjectAccess`（TinyEditor 内部）

`EditorEditService` 决定一次编辑包含哪些操作，`UndoManager` 管理提交与回放，`EditorObjectAccess` 把已校验的目标和数据转换成 [Core 公开接口调用](../core/Core-Editor-Object-Lifecycle-todo.md)。窗口不直接使用适配类。它不维护历史、不另投任务，也不需要 Core 友元权限。

```text
source/Editor/TinyEditor/
├─ Edit/
│  ├─ EditorEditService.h/.cpp      编辑意图和组合操作
│  ├─ EditorPropertyHandle.h/.cpp   属性绑定与连续编辑
│  ├─ EditorObjectSnapshot.h/.cpp   值记录、差量与身份映射
│  └─ EditorObjectAccess.h/.cpp     解析目标、读取布局、执行底层操作
└─ Undo/
   ├─ UndoManager.h/.cpp            历史栈与回放
   ├─ UndoTransaction.h/.cpp        事务及作用域
   └─ UndoOperations.h/.cpp         各类操作的正向与反向计划
```

- **定位**：在已授权的实际 Scene 内按 `ownerUUID` 找宿主，通过 `GameObject::resolveComponent` 按 `componentUUID` 找实例。复核类型和归属，禁止以全局 UUID 命中或同类型首项代替。只读布局交给 `EditorObjectSnapshot` 生成值记录。
- **执行**：`removeComponentByUUID` 只封装无需复挂的单步删除。事务中的 `detachComponent` 返回 Core 的 `RemovalHandle`；`restoreComponent` 和 `restoreGameObject` 消费 `ComponentRecord` 或已规划的图，将最终 UUID、位置、字段和引用分别交给引擎接口。快照和引用策略不传入 Core。
- **寿命**：`RemovalHandle` 由 Core 实现，只能由当前安全点的执行上下文临时持有。提交前失败时复挂原实例，成功时确认释放。历史、预览和异步票据中只存值，Undo 不复用旧句柄。

### 3.3 TinyEditor 快照与差量：`EditorObjectSnapshot`

ED-02、ED-08、Prefab 编辑和 ED-10 共用此值协议。`captureComponent`、`captureGraph` 经 `EditorObjectAccess` 读取对象布局，结合 RTTR 和可复用的序列化能力采集数据；捕获、比较和规划不创建活对象，不要求 Core 认识以下类型。

- `PropertyBag` 按字段路径保存 `EncodedValue`，包含稳定类型、版本、受限长度、引用语义和容器路径。支持可逆的标量、字符串、枚举、数学值、UUID 及递归值容器。跳过只读、`NO_SERIALIZE`、身份、宿主、层级和缓存字段；无法无损保留必要状态则拒绝。反射可写不代表 setter 可回滚。二进制编码须校验版本、容量和完整读写；不能假定定长 `MemoryDataStream` 能容纳未知大小的图。
- `ComponentRecord` 保存 UUID、宿主、稳定类型名、组件序号、更新槽及槽内位置、属性与相关引用。`ObjectGraphSnapshot` 保存格式和模式版本、有序根、节点表、组件表、引用与 Prefab 数据。节点含 UUID、名称、Active、父级、同级索引和有序组件 UUID。每根外部父级与位置单列为 `Placement`，不把未选父级复制进图。
- **按范围比较**：普通字段只比较目标字段；Reset、粘贴值和联动属性在受控修改前后比较受影响的属性集合，按稳定编码排除未变化项。保留回放所需依赖，不能只保存最后一个控件的值。结构编辑按受影响子树捕获，普通编辑不逐帧扫描整个场景。

### 3.4 身份、引用与执行计划

- `EditorObjectSnapshot.prepareGraph` 接收快照、目标文档、位置及引用策略，输出纯数据计划。`PreserveIds` 用于恢复和历史回放，撞键失败；`RemapIds` 用于首次复制，先为全部根的节点与组件建立一张 `(种类, 旧 UUID) → 新 UUID` 表，再重写内部引用。Core 只接收最终身份并复核可用性。粘贴的位置、命名和跨文档策略见 ED-08 §4。
- 按结构及字段描述区分 GameObject、Component、资产、模板键和普通 UUID，递归检查容器、映射键值及 Prefab 覆盖。不能凭字段名或 UUID 数值猜测引用。复制不改资产、模板键与图外对象；删除前另存受影响外部引用及其前后值，恢复时复核身份再重接。无法分类或无法安全处理必需引用则报告路径并拒绝。
- 原 `ObjectGraphEdit` 中的跨对象编排由 `EditorEditService` 与 `UndoManager` 共用的编辑器执行计划承担，不另建历史栈。简单值操作直接走 §4.1；多根、互引或混合操作按 §6 处理。ED-10 重建复用快照与执行计划，不作为新用户编辑入栈。卸载前的可恢复性预检可标记待释放的原实例，实际恢复仍须逐一确认旧键已释放。

## 4. 五类原子操作

### 4.1 `PropertyOp`：单字段差量

记录 `{goUUID, 可选 componentUUID, 声明类型, fieldPath, before, after, 引用语义}`。覆盖 Name、Active、Enabled、局部 TRS、相机/灯光和已注册的脚本字段。回放重新解析目标、校验类型、可写性和预期当前值；Undo 写 before，Redo 写 after。转换或 `set_value` 失败必须报告，不跳过。Active、资产替换、相机 Order 等带副作用的字段走 Core 适配及安全点，不当作纯数值处理。涉及 Prefab 覆盖的修改同时记录覆盖条目的前后值，不回滚已写盘资产。

### 4.2 `ComponentSnapshotOp`：原地多字段

Reset、粘贴组件值、容器及批量改动记录同一组件的前后 `PropertyBag`。先验证全部字段、目标类型及依赖顺序，再按计划原地写入；任一失败连同已写字段一起恢复。禁止替换实例或写 UUID、宿主、Transform 子链和 Prefab 身份。资源准备及依赖字段联动纳入同一批次。

### 4.3 `ComponentLifecycleOp`：添加和精确移除

记录 Add/Remove、宿主 UUID、完整 `ComponentRecord`、同类与更新槽顺序、相关外部边。删除前捕获原件；新建由快照服务按实际初始化结果生成记录。所有分支走帧末：

- Add 的 Undo / Remove 的 Redo：由 `EditorObjectAccess` 解析 `(ownerUUID, componentUUID)` 并核对类型，调用宿主的 `detachComponent`。提交前取消用 `restoreDetached` 复挂；整笔确认后才调用 `finalizeRemoval`。禁止按类型删首项。
- Add 的 Redo / Remove 的 Undo：旧键释放后，`EditorObjectAccess.restoreComponent` 用**记录的原 UUID 和位置**调用 Core 延迟创建与挂载接口。撞键、错误宿主、缺失类型、重复 Transform 或无法恢复顺序均失败。不得生成新 ID 后改写历史。
- Core 同步双表、宿主、Transform、两套更新队列、待 Start、相机、兄弟引用和生命周期。编辑器不重复 `onStart`、`onDestroy`、Awake 或登记 Camera。

### 4.4 `GameObjectLifecycleOp`：创建和删除多根对象图

Create、Delete、Cut、Paste、Duplicate 及可支持的 Prefab 实例化均以整批图为单位。删除前采集祖先剪枝后的原始图、父级、精确索引和外部边；创建记录最终配置、命名、放置和实际分配的 ID。Create 的 Undo / Delete 的 Redo 校验目标图后经 `EditorObjectAccess` 精确摘除；反向恢复由 `restoreGameObject` 按 §3.4 的 `PreserveIds` 计划调用 Core 延迟初始化与挂载。多根互引不能拆开恢复。拒绝删除场景根、遗漏依赖或在原父级失效时改挂根节点。

**首次复制**才由 ED-08 用 `RemapIds` 生成新图。Undo 删新图，Redo 使用该次新图的原 ID；Undo Cut 恢复被剪对象的旧 ID。回放不读当前剪贴板、不重新命名、不调用 `clone()`。

### 4.5 `HierarchyReparentOp`：父级与同级重排

记录有序移动集、前后父 GameObject UUID、精确索引及前后局部位置、四元数和缩放。保持世界变换时先求局部值，父变换不可逆则拒绝。服务计算整批移出再插入的最终序列，检查环和越界；Core 复核并同步子链及 Transform 组件 UUID 顺序。不得由编辑器临时拆挂无关兄弟；Undo/Redo 直接还原记录的局部值，避免累积误差。

## 5. 连续编辑与合并

1. `ImPropertyDrawer` 通过 `EditorPropertyHandle` 读取候选旧值，控件只改临时值；检测到 `IsItemActivated()` 时由句柄委托 `EditorEditService` 开启会话，先捕获原值再应用首帧输入。会话键含文档代次、控件、完整目标集合及属性路径。Drag/Slider、文本、拾色弹窗与 Gizmo 使用同一协议；Gizmo 用 `IsUsing()` 的起止边沿界定会话，由服务为每个目标分别保存整组局部 TRS，旋转存四元数。
2. 拖动期间只预览可安全逆转的值，不改历史游标或持久保存点。资源和结构变化用暂存值，结束后走帧末批次。`IsItemDeactivatedAfterEdit()`、确认或弹窗关闭只提交一次；失焦无变化直接结束。Esc、控件消失、目标改变或部分写入失败恢复全部旧值。Checkbox、Combo 和资产选择器走单次事务。
3. 保存前先完成连续编辑并等待实际提交；失败中止保存。切换与热重载先冻结入口，已预览内容在旧对象仍有效时明确提交或取消还原，再进入文档守卫；不能只丢弃会话。恢复失败转 §6 的恢复流程。
4. 离散微调可显式 `allowMerge`：仅同文档同代、连续两条单字段记录、目标/类型/路径完全相同、值首尾衔接、距上次不超过 800 ms、无 Redo 分支、无保存/切换屏障时合并。不得跨过保存点或仍在保存的版本；保留最初 before、最新 after 与新状态 ID。结构、粘贴和跨控件编辑不自动合并。

## 6. 调度、失败回滚与提交点

### 6.1 请求有效性

结构、资源、生命周期及其混合事务统一由 ED-17 在主线程 `T3D_AGENT.postFrameEndTask` 安全点执行，整笔事务只调度一次。纯值事务仅在无竞争、无副作用且获得同一文档写许可时可同步完成。每文档最多一笔在途写入；忙时拒绝重复 Undo/Redo，完成后重新查询。保存、切换、Play、构建替换及插件卸载同样遵守互斥。

Prefab 退出同步和 ED-10 重建若已处于 ED-17 排他任务内，复用该任务的安全点和明确授权的文档范围，不嵌套排队。复用执行计划不解除普通编辑守卫；Prefab 同步只向实际变化的主文档发布历史，恢复点重建不新增历史。

票据绑定 `{工程代次, 文档 ID, 文档实例代次, 版本, 插件代次, 请求序号, 历史版本, cursor, 事务 ID, 方向}`。排队时只复制值，执行前和发布前复核文档、目标、预期游标、模式及取消状态。`postFrameEndTask` 没有可假定的撤单句柄：ED-17 取消令牌并使旧代次失效，迟到的宿主回调先验证弱生命周期票据，不能捕获裸 `this` 或 DLL 代码；过期回调也不能清掉新请求的 busy 标记。

### 6.2 执行协议

1. **锁定现场**：开启防重入守卫，保存执行前选集、视图状态、脏状态和历史边界。Undo 按逆序、Redo 与新编辑按正序，预演整批依赖；允许前一 op 创建的目标被后一 op 使用，不能只对初始活树逐条查找。
2. **整笔预检**：TinyEditor 校验目标、字段可逆性、身份、引用、层级顺序、类型、资源及内存预算。每步明确恢复方式，预留逆向记录、候选历史、选集和剪贴板空间。不能延后不可逆回调、不能可靠补偿或不能隔离中间状态的组合，在写入前拒绝。
3. **可撤回执行**：编辑器在每次写入前保存所需前像，按依赖经 `EditorObjectAccess` 调用 Core 受控接口。先用最终 ID 延迟创建相互依赖的对象，配置属性、层级、引用和资源，再完成受控挂载；移除前解除 Inspector、Hierarchy `userData`、锁定对象和 Gizmo 引用，先摘除、暂不销毁。屏蔽中间通知，核对实际结果并生成最终快照。纯值同步路径只需相应字段的恢复数据。
4. **提交**：最后验票，全部可失败步骤成功后进入不可中断区。由 Core 完成不可逆的生命周期处理；TinyEditor 用已准备好的数据一次交换历史、游标、选集及相关剪贴板，向 ED-10 报告版本与保存点关系。Undo 成功 `cursor -= 1`，Redo 成功 `cursor += 1`；新编辑仅成功时截断旧分支、合并或入栈。退出守卫前禁止二次录制。提交后的通知错误单独报告并重新同步，不重放已提交的操作。
5. **失败或提交前取消**：Core 负责清除单次底层调用的部分写入；TinyEditor 恢复失败字段的前像、逆序补偿此前完成的步骤及预览，放弃暂存或原位复挂，并核验图、索引、队列、资源、选集、视图和剪贴板。不得用普通反向增删模拟生命周期。`cursor`、`cleanCursor`、历史版本、Redo 分支和文档 dirty 不变。报告事务名、失败阶段、操作序号、目标和原因。
6. **恢复失败**：底层报告状态不一致或编辑器补偿校验失败时，停止该文档编辑、保存与回放，隔离历史并保留诊断，交 ED-10 从验证过的恢复点重建。不清栈伪装干净，不保存半成品。已提交后的用户 Undo 是一次新的反向执行，与取消未提交的编辑不同。

### 6.3 提交后刷新

按 `UndoPostContext` 合并刷新一次：Core 已完成资源和活动状态处理；编辑器按需要 `EDITOR_SCENE.bindGameRenderTarget()`、刷新 Hierarchy 并保留展开态、更新 Inspector 与 Prefab 覆盖提示。Undo 恢复 `selectionBefore`，Redo 恢复 `selectionAfter`，通过 ED-22 按当前文档重解析有效键、主选和锚点，无有效目标则清空。失败时恢复的是**执行前现场**，不是目标方向的历史选集。RT 未就绪不得向渲染提交空目标。

## 7. 保存点与生命周期

### 7.1 游标和脏状态

- ED-10 确认已打开持久文档后建立初始保存点；新建未命名文档没有持久保存点，即使空栈也不能自动标干净。保存/另存为仅在写入成功且对应文档版本匹配时确认保存点；失败、取消和过期完成通知不能清脏。另存为若改变文档身份，按 ED-10 决定迁移或新建历史，不能按相同路径猜测。
- 新编辑成功截断 Redo 时，保存点若位于被删分支则 `cleanCursor` 失效。超过默认 100 条或内存预算淘汰前 `n` 条时，`cursor` 减 `n`；保存点若小于 `n` 则失效，否则同减 `n`。边界状态 ID 同步更新；单条事务超预算在提交前拒绝，不得只保留半条。
- 只有保存点可达且状态 ID 匹配才向 ED-10 报告“历史已回到保存点”。非历史修改、未命名、冲突及恢复状态仍由 ED-10 综合判定。标题栏 `*`、`kEvtModifyScene`、`isSceneModified()` 是投影，不由 Undo 直接无条件写 `false`。

### 7.2 切场景、Play 与热重载

- **切换/重载/关闭/退出**：在拆对象或 DLL **前**阻止新请求、递增代次、取消 ED-17 排队任务，按 §5 结束预览，等待已进入不可中断区的工作结束。同步解除 UI 引用。切换预检和保存守卫期间保留旧历史；ED-10 成功发布目标后才切栈，关闭成功才丢弃旧栈。取消或失败时恢复原文档、游标、保存点和选集，不复活旧排队任务。进入 Prefab 模式只挂起主栈。
- **当前 Play 事实**：`PlayModeController::doPlay()` 可能先 `applyBuiltAssembly()`，再 `saveSceneIfDirty()`，随后在现有场景进入 Play；不是克隆一份运行树。`doStop()` 调用 `reloadScene()` 卸载并通过 `T3D_ASSET_MGR.loadScene(uuid)` 从磁盘重新加载。现实现无 current 时回退 `StartupSceneUUID`，不能据此证明恢复的是先前编辑文档。
- **目标 Play 协议**：按 ED-11/13，在任何可能卸插件的步骤前，由 ED-10 完成保存守卫并固定编辑场景资产 UUID、文档身份、已保存版本和恢复点。未命名须先保存，取消、保存失败或没有可读磁盘版本则中止。冻结编辑栈，Play/Pause 全程不录制、不回放。Stop 按进入前捕获的 UUID 恢复，不能使用游戏中切换后的场景或启动场景。等文档、版本、类型模式、当前边界图与预期 UUID 验证通过，才恢复可重放历史；历史中已删除的对象按快照和操作依赖验证，不要求它们当前存活。
- **插件热重载**：卸载前取消所有受影响文档的排队工作，清理会话、反射缓存、插件回调和暂存实例，隔离纯数据历史；ED-08 同步失效剪贴板。重建后逐项验证类型、字段、编解码版本与引用语义。验证不通过就隔离对应历史、报告并禁用旧回放，不得跨不兼容记录拼接新旧栈。恢复树本身失败则保持冻结，交 ED-10 恢复；不能因 `isPlaying()==false` 自动开放。

## 8. Edit 菜单和快捷键

按 ED-01 方式 A，`UIEditorWidgetID` 只标识控件，`ImShortcutManager` 按 `ImCommandID` 和上下文统一 `canExecute/execute`。菜单、右键、工具栏与快捷键复用同一判断；展示文案从当前绑定获取，不自行轮询或重复注册。文本框、模态、录键、游戏输入和任务互斥按 ED-01 守卫处理。

- `ID_MENU_ITEM_UNDO`、`ID_MENU_ITEM_REDO` 分别关联 `ID_CMD_EDIT_UNDO`、`ID_CMD_EDIT_REDO`，默认 Ctrl+Z、Ctrl+Y。显示本地化 `Undo <操作名>` / `Redo <操作名>`，不可用时置灰；InputText 内保留文本撤销。
- Cut / Copy / Paste / Duplicate 委托 ED-08。Project 聚焦时不提供磁盘剪贴板或 Ctrl+D，禁止因场景仍有旧选集而回退到场景命令。Project 的 Delete / Rename 由 ED-09 独立处理，不进场景历史。
- `ID_MENU_ITEM_DELETE`、`ID_MENU_ITEM_RENAME` 复用 ED-09 的 `ID_CMD_SCENE_DELETE`、`ID_CMD_SCENE_RENAME`：删除剪枝后的非根选集；改名确认后记录 Name，Esc 取消。`ID_MENU_ITEM_TOGGLE_ACTIVE_STATE` 关联 `ID_CMD_SCENE_TOGGLE_ACTIVE_STATE`，记录 Active。只在 ED-01 允许的编辑上下文处理。Frame Selected 复用 ED-12 的 `ID_CMD_SCENE_FRAME_SELECTED`，不入历史。

## 9. 实施顺序与验收

1. 在 [TinyEditor/CMakeLists.txt](../../../source/Editor/TinyEditor/CMakeLists.txt) 为 §3.2.3 的 `Edit/` 和 `Undo/` 增加 `.h`、`.cpp` 收集规则。`EditorObjectAccess` 只编入 TinyEditor，通过 `<Tiny3D.h>` 使用引擎，不加入 Core 构建或头文件。先接入 `EditorApp` 与 ED-01/22/10/17，完成字段差量、连续编辑、保存点和失败测试；Inspector 与 Gizmo 移除直接写入和重复录制。
2. 补齐编辑器快照、引用规划和跨步骤补偿；Core 对应原语通过测试后接入 `UIHierarchyWindow`、组件菜单、ED-08 和 `UIMainWindow`。`PlayModeController`、`EditorSceneImpl` 仅接入文档切换和失效协议，不在多个窗口各自清栈。
3. **验证方式（`XXTests` 单测 + `D:\private\TestProj` 实机验证）**：
   - **自动化单测（必跑）**：构建并运行 Core 双变体生命周期单测与本专项核心单测 `EditorUndoRedoTests`（完整覆盖下方 V1–V12 的事务、快照、失败补偿、保存点、热重载代次与边界守卫）：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target CoreObjectLifecycleTests CoreEditorObjectLifecycleTests EditorUndoRedoTests
     .\source\bin\Windows\Debug\CoreObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\CoreEditorObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\EditorUndoRedoTests.exe
     ```
   - **`D:\private\TestProj` 实机交互验证**：启动编辑器打开 `D:\private\TestProj`（`SimpleScene.tscene` 中已有 `Cube`、`Plane`、`Camera`、灯光及自定义 `NewBehaviour`），复测真实连续拖拽、文本改名、多同类型组件精确删除、Play/Stop 与插件编译热重载后的 Undo/Redo（会修改或保存场景的用例先备份或测毕还原 `SimpleScene.tscene`）：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj -o
     ```

### 验收场景清单（V1–V12）

- **V1** 拖动 3 秒、多选 Gizmo、拾色弹窗、文本改名各生成一条记录；Esc、无变化、控件消失和中途失败无残留预览。文本框 Ctrl+Z 不改变场景。
- **V2** 连续编辑中保存，成功后再改并撤回保存点；验证保存失败、未命名、外部修改、分支截断、合并屏障、队首淘汰和相同游标不同状态 ID 不误清脏。
- **V3** 同类型三个 Behaviour 中精确移除第二个，再撤销/重做；核对原 UUID、枚举顺序、更新槽、待 Start 及回调次数。原 ID 被占用则失败且游标不动。
- **V4** 多根删除、重排、带 Mesh/Material/Camera 的子树恢复反复五次；核对原层级、Transform 子序、资源、RT、展开态、主选和外部引用。先创建再修改后逐步撤销/重做，验证依赖目标仍可解析。
- **V5** 在新编辑、Undo 和 Redo 的第 N 个 op、属性写入、资源准备和最终验票中分别注入失败；图、队列、选集、脏状态、游标及 Redo 分支完全不变，未提前触发生命周期。分别模拟 Core 局部恢复失败和编辑器补偿失败，均进入 ED-10 恢复态；提交后通知失败不重复执行。
- **V6** 结构操作排队后快速连按、切场景、关闭工程、热重载、退出；旧任务不得执行或释放新锁。切换取消及目标加载失败保留原栈；两个文档历史、选集互不串用。
- **V7** 编辑非启动场景，Play 中切换场景再 Stop；按进入前已保存 UUID 从磁盘恢复，只有验证通过才继续回放。覆盖保存失败、磁盘加载失败、热更字段变化及插件卸载前在途任务。
- **V8** Edit 菜单、右键、重绑定按键行为一致；Project 焦点、文本框和游戏输入不误操作场景。复制/粘贴、剪切和 Duplicate 的新旧身份、原子发布及复用规则另见 ED-08。
- **V9** 新增一个受支持的反射字段，复用通用绘制器即可撤销和重做，无字段专用录制代码。验证首帧即改值仍能撤回原值，确认预览不重复调用 setter。通过服务添加组件并初始化只产生一条历史，一次 Undo 完整移除，Redo 恢复初始化结果；回放和回滚均不新增历史。
- **V10** 对含互引根、嵌套容器、Prefab 和外部引用的快照做纯值往返，捕获与规划的活对象构造数为零。验证保 ID 恢复、复制重映射、资产与模板键不变；不可逆字段、过期属性句柄和无法安全补偿的组合均在写入前拒绝。
- **V11** 用事务内临时键创建节点、添加组件并设置属性，成功只入栈一次；内层失败、未显式提交或取消时不留下节点、预览、回调或历史。回放不依赖原临时键。
- **V12** 两种 Core 目标均可独立构建，无 `EditorObjectAccess` 声明、友元或链接依赖。TinyEditor 集成测试验证错误宿主、跨文档同 UUID、待销毁目标均不误操作；失败复挂原实例，提交后 Undo 按原 ID 重建，历史中无 Core 句柄。
