# Core 前置任务：编辑器对象图与组件生命周期

> 状态：待实现，以下新增 API 均为设计契约。阻塞 [ED-03 结构事务](../editor/ED-03-Editor-Undo-Redo-System-Design-todo.md) 与 [ED-03B 剪贴板写入](../editor/ED-03B-Editor-Clipboard-Cut-Copy-Paste-Duplicate-Design-todo.md)，同时供创建、删除、重排和组件菜单复用。

## 1. 责任与现状

Core 负责对象身份、索引、层级、更新顺序、资源与生命周期的一致性；TinyEditor 负责命令、选择、历史、命名、文档及任务调度。Core 不依赖 TinyEditor，不读取 UI 选集，不持有 Undo 栈。编辑器专用声明、实现、包含和导出按 `#if defined(T3D_EDITOR)` 隔离，独立文件放 `source/Core/{Include,Source}/Editor/`，只进 `T3DCoreEditor`，经 `Tiny3D.h` 提供。公共修复需验证 Runtime 与 Editor 两种构建和插件 ABI。

核对现有源码后的约束：

- `Kernel/T3DGameObject.h/.cpp`：`addComponent` 按类型生成 UUID 并立即接线；`removeComponent` 按类型/名称/模板定位，没有按实例移除的重载。`mComponents`、`mComponentObjects` 是两个无序多重映射。独立按类型取首项不能保证两表命中同一个实例，也不能充当组件顺序。`cloneSelf` 已挂载、排入更新队列并触发生命周期，不能用作离线复制器。
- `Component/T3DComponent.cpp`：构造与 `onPostLoad()` 都尝试 `msComponents.emplace`；`unregister()` 按 UUID 擦除。`GameObject` 受管构造会登记到当前 Scene；`Resource/T3DScene.cpp` 中对象插入未检查 `emplace` 的成功位、移除按 UUID。原 ID 的临时副本即使登记失败，销毁也可能删掉原件。关闭序列化生命周期回调不能隔离构造副作用。
- `Kernel/T3DAgent.cpp`：`endFrame()` 先 `destroyComponents()`、再 `destroyGameObjects()`、再执行本批帧末任务。前一个任务中新入队的销毁不会因下一任务也在帧末就自动完成。恢复前必须确认旧实例已解绑并注销。
- `Component/T3DTransformNode.cpp` 的 `mChildrenUUID` 指向 **Transform 组件**，不是 GameObject。`Component/T3DCamera.cpp` 的 `onStart/onDestroy` 会改相机表，`setOrder` 也会重新登记；当前 `Scene::removeCamera(Camera*)` 按 order 擦除，同 order 的其他相机可能受影响。

## 2. 共享纯数据协议（拟新增）

`ObjectGraphSnapshot` 只含由宿主持有的值：格式版本、类型/字段模式版本、有序根列表、节点表、组件表、引用描述和必要的外部边补丁。节点记录 UUID、名称、Active 等可持久状态、父 GameObject UUID、同级索引、有序组件 UUID；组件记录 UUID、所属节点、稳定类型名、组件序号、更新槽内相对顺序、带类型标签的 `PropertyBag`。外部父节点和插入位置单列为 `Placement`，不把未选父级当作图内节点。单组件快照复用 `ComponentRecord`。

- `PropertyBag` 是字段路径到 `EncodedValue` 的映射：类型标识、版本、宿主值/受限字节及嵌套引用描述。不得存对象、智能指针、RTTR 句柄、`RTTRVariant`、插件分配器或闭包。反射只在当前调用临时使用；拒绝未支持的字段及不可逆的 setter。身份、宿主、层级和运行时缓存不走通用属性写入。
- 为每个 UUID 明确语义：对象身份、GameObject 引用、Component 引用、资产、Prefab 模板键、普通值。用结构字段和注册的类型/字段描述递归处理容器、映射键值及覆盖项；不能按字段名、数值命中或“没有资产标记”猜测。资产与模板键原样保留；未分类的潜在引用拒绝复制，带路径报错。
- `PreserveIds`：恢复/回放使用记录的全部原 ID，不生成替代 ID。`RemapIds`：首次复制为**所有根**建立一张 `(种类, 旧 UUID) → 新 UUID` 表，覆盖所有节点与组件；分配结束才改写内部边，再验证目标图。剪贴板策略由 ED-03B 提供，Core 检查外部引用的文档归属、类型和可空性。结果返回最终纯数据快照与映射；后续回放只用 `PreserveIds`。
- 在删除前采集图外指向被删目标的受支持边（包括兄弟组件的非拥有引用和 Prefab 映射）。按策略断开并记录前后值，恢复时按目标身份校验后重接；不能安全处理的必需引用阻止删除。复制不改写图外对象。

## 3. 最小接口面

以下为**拟新增的语义签名**，省略 C++ 引用限定，非现有重载。所有写操作均经同一 `ObjectGraphEdit` 批次，返回 `TResult` 并输出失败阶段、对象 UUID、类型及字段路径；返回成功不代表仅仅投递了任务。

- `captureGraph(scene, orderedRoots, outSnapshot)`、`captureComponent(owner, componentId, outRecord)`：只读捕获，不创建运行时对象。`resolveComponent(owner, componentId, outInstance)` 校验宿主及唯一性；指针只在当前安全调用内借用。
- `prepareGraph(scene, snapshot, idPolicy, placements, referencePolicy, outPlan)`：纯数据预检、保留/重映射、计算最终层级和组件顺序，返回可校验的计划。`beginEdit(scene, outEdit)` 后可在一批内 `stageGraph(plan)`、`stageErase(orderedRoots)`、`stageMove(nodeId, placement, localTRS)`、`stageProperties(target, before, after)`；支持先创建后改属性等按序依赖。
- `edit.addComponent(owner, typeName, finalUUID, position, values)`：按指定新 ID 或恢复 ID 创建；`edit.attachComponent(owner, stagedInstance, position)`：挂载本批隔离构造且身份已确定的实例。二者共用挂载逻辑，不接受已挂载、待销毁、来自别的批次或与登记表冲突的实例。单组件恢复必须能保留原 ID 和顺序。
- `edit.removeComponent(owner, instance)` 与 `edit.removeComponentByUUID(owner, componentId)`：前者校验指针与登记身份，后者精确解析后共用移除实现。拒绝错误宿主、失效/重复请求和单独移除必需 Transform；禁止退化成按类型删首个。整图删除可按内部协议移除 Transform。
- `edit.prepare(outResult)` 完成可失败工作并给出实际前后快照、受影响 UUID、待刷新标志；`edit.commit()` 原子发布，`edit.rollback()` 逆序撤回，未提交析构只回滚。提交前可放弃，提交后撤销是反向新批次。`outResult` 不得泄漏暂存实例。ED-03 先准备好历史记录及界面解绑，再越过提交点。

## 4. 安全点和提交顺序

1. **限定批次。** 主线程帧末、目标 Scene 仍匹配且没有并发编辑才允许写入。Core 按组件先于节点的顺序完成必要的前序销毁，或报告忙并等下一安全点；不得在批次中途清空无关全局队列。检查目标 Scene、全局组件表、本批保留集和待销毁集合。旧键仍在则拒绝恢复；新 ID 撞键只允许在纯数据规划期重分配。提交前再次校验。
2. **预检。** 校验格式/长度/数量、类型工厂、字段可写性与资源依赖、ID 唯一性、父级/引用存在性、根与子树闭包、无环、单 Transform、组件约束和位置。按整批最终序列计算多根移动/恢复，越界或锚点失效即失败。预留容器和回滚日志空间，模拟正向或逆向操作得到目标状态；相互依赖的根不能逐棵发布。
3. **隔离构造。** 使用不自动登记的节点构造路径及新增的批次局部组件注册上下文；只用最终 ID。构造、属性 setter、加载回调不得改写活动 Scene、全局表、相机表、队列或触发用户脚本。先建全体节点与组件，再写普通值、挂宿主、连引用、建层级，最后准备资源及校验派生数据。暂存指针仅由批次拥有；中止须断开环，不经过按原 UUID 删除活动对象的路径。未提供安全构造/加载适配的类型拒绝操作。
4. **准备变更。** 对现有对象的原地属性、索引、关联、组件顺序、更新队列、活动状态和待启动列表保存精确前像。移除先暂存摘除计划，禁止提前 `onDestroy`。可失败的资源准备需显式返回状态，不能把 `void onLoadResource` 当成功凭据。所有可失败步骤在不可逆回调前完成；若必须暂改活动数据，隔离观察者且每一步先记逆操作。
5. **发布。** 在无重入区一次应用登记表、挂载、层级、外部边、更新与资源变更；检查每次插入结果，擦除只允许“键和实例均匹配”，重复注销不得影响同 ID 新实例。发布中失败按日志恢复至批次前。图完整且不再有可失败写入后，才按 §5 派发生命周期、完成已提交的延迟销毁并返回刷新标记。新旧同 ID 不可同时可见；不能安全完成的同批替换在预检拒绝。
6. **回滚与诊断。** 当前失败步骤的部分写入也要撤销，随后逆序撤回此前步骤；释放保留 ID、资源和临时强引用，验证图、索引及队列等同前像。回滚校验失败返回独立严重错误，调用方冻结编辑并请求 ED-19 恢复。不可逆用户回调只能在确定提交后通知；不得承诺回滚脚本外部副作用。提交后通知异常单独报告，禁止将已提交数据伪报为未提交。

## 5. 挂载与释放不变量

- 引入可验证的组件顺序（例如每宿主有序 UUID 列表），初始化覆盖创建、加载和既有添加路径。按同一实例同步 `mComponents`、`mComponentObjects`、顺序表、`mTransformNode` 与 `setGameObject`。按类型分组的无序表不定义顺序；保序指组件枚举、同类相对位置及同一更新槽内次序。原有磁盘格式无顺序时建立确定的初始顺序，若需跨保存保序须有向后兼容的显式序号及往返测试。
- 更新槽遵循 `putUpdatingQueue` 的精确类型、Behaviour 槽及回退规则；恢复时插到记录的位置，不能一律追加。移除通过 `eraseUpdatingQueue` 精确摘掉 `mUpdateComponents` 或 `mUpdateComponents2` 中的目标，并验证两处均无残留。用 `unlinkComponentReferences` 等解除 `Renderable` 到 Bound 的引用，恢复要能重接。`Scene::mPendingStart` 去重并移除失效实例，不让已删除脚本再 Start 或被强引用滞留。
- 层级按最终有序列表同步父子、兄弟、子数及 `mChildrenUUID`，不得为了插入而对未变化兄弟反复触发生命周期。整批接线后统一同步 `activeInHierarchy` 语义。Prefab 平行数组按身份复核，宿主与层级完成后重建运行时映射并验证全部应有条目。
- 内置组件完成接线和资源准备后只启动一次。Camera 的启动、销毁、重排和回滚按 UUID/实例精确维护所属 Scene 的登记，不按 order 整组删；不与编辑器重复登记。返回需重绑 Game RT 的标志，由编辑器负责绑定。
- Behaviour 遵守 Play / `executeInEditMode()`、层级 Active 与 Enabled 语义：兄弟和层级到位后再 Awake，随后刷新 Enable、投递延迟 Start；禁用不等于永不 Awake。已启用的脚本移除先 Disable，已 Awake 的才 Destroy。依照 `destroyComponents()` 由框架兜底注销和清宿主，哪怕脚本未调用基类；脚本回调请求的结构修改延至后续批次。

## 6. 交付门槛与自动化测试

在 Core 测试目标加入可注入失败的场景、组件和生命周期计数器；同时检查有序 UUID、登记表的键与实例、队列内容及回调次数，不只比较序列化文本。

1. 同宿主三个同类型 Behaviour，按实例移除中间项，再按原 UUID 挂回、按 UUID 删除、重新添加。检查两张表、顺序、更新槽、Start 与 Update/Late/Fixed 次数；错误宿主、重复 ID、第二个 Transform、移除必需 Transform 均无变更。
2. 预设槽与回退槽分别覆盖删除、恢复、重排；删除待 Start、禁用、未 Awake、`executeInEditMode` 及不调基类 Destroy 的脚本。确认无重复回调、遗留强引用和下一帧失效访问。删除并恢复 Bound、两个同 order 相机中的一个，另一相机保持不变。
3. 同场景源仍存活时复制两个互引根，包含 Transform、组件自引用、嵌套容器、Prefab 和与对象 UUID 数值相同的资产。纯数据阶段断言构造次数为零；提交后原表项仍指向原实例，新图只登记最终 ID。删除后同帧恢复须等待旧键释放；保 ID 碰撞失败不得覆盖原件。
4. 多根跨父重排、同级中间插入、原位回放、外部边断开/重接及活动父切换；验证子链与 Transform UUID 顺序、Prefab 双数组与运行时映射。拒绝环、无效父级、错误引用种类、缺少必需资产及不兼容版本。
5. 在第 N 个构造、字段写入、资源准备、跨根连接、索引插入和发布中注入失败。比较前后对象图、两级注册表、相机、更新/销毁/Start 队列与资源引用；失败批次不得触发生命周期。模拟回滚校验失败，确认返回严重错误而非成功。
6. 连续复制、删除、保 ID 恢复及卸载场景/游戏插件，确认全局表和强引用回到基线。验证 Editor 与 Runtime 双构建、原场景/Prefab 读写及原有组件添加和销毁路径，无编辑器接口泄漏到 Runtime。
