# ED-03 设计与实现计划：TinyEditor 文档级 Undo / Redo 与 Edit 菜单

> 状态：待实施。结构编辑须等 [Core 对象图与组件生命周期](../core/Core-Editor-Object-Lifecycle-todo.md) 通过测试后接入，不能用按类型删除或事后修改 UUID 过渡。

## 1. 范围与协作

同一编辑动作产生一条可逆事务。撤销、重做和初次提交共用目标校验、原子写入与失败处理。覆盖 Inspector、Hierarchy、Scene Gizmo、组件菜单和场景对象剪贴板。不记录磁盘资产操作、编辑器偏好、纯视口移动、单独选择变化或 Play 期间的运行时修改；不把内存历史当作持久恢复档案。

- **ED-01** 负责唯一命令表、菜单与快捷键作用域。ED-03 提供历史状态与执行回调，不创建另一套命令系统。[ED-03B](ED-03B-Editor-Clipboard-Cut-Copy-Paste-Duplicate-Design-todo.md) 负责剪贴板、复制策略和组件粘贴，通过本任务提交事务。
- **ED-15 阶段 A** 提前交付 `SelectionManager`。历史使用当前文档的 `SelectionSnapshot`，含有序 `SelectionKey`、活动项和 Shift 锚点；单选是其特例。多选 UI 和高级 Inspector 可在此后接入，不互为前置。
- **ED-19 `EditorDocumentManager`** 唯一维护文档身份、版本、保存点、脏状态和恢复点。ED-03 按文档维护历史及保存点在栈中的位置，向 ED-19 报告状态变化。ED-04 负责场景文件流程，ED-07 负责 Play / Stop；二者通过 ED-19 决定切换与恢复。
- **ED-20 `EditorTaskManager`** 负责排队、互斥、取消、主线程帧末调度和完成通知。ED-03 只保存请求票据和历史前置条件，不另建任务调度器。
- **Core** 提供纯数据快照、按实例/UUID 增删与挂载、保序、对象图批次提交及回滚。编辑器不改引擎私表、不手工模拟脚本回调。

## 2. 当前约束与安全边界

1. `source/Core/Include/Kernel/T3DGameObject.h` 公开的是按名称/模板增删；按 `RTTRType` 的实现受保护。`GameObject::removeComponent(Component*)` **不存在**。`T3DGameObject.cpp` 的单删按类型找首项，无法保证删除选中的第二个同类型 Behaviour。两张组件表是无序多重映射，不能拿迭代顺序作恢复序号。
2. 受管 GameObject 构造会向当前 Scene 登记；`T3DComponent.cpp` 在构造及 `onPostLoad()` 尝试登记 `msComponents`，注销按 UUID 擦除。先创建原 ID 副本再清理可能让原件丢失登记。`GameObject::clone()` 也会挂载并启动组件。禁止用临时活对象、切换全局序列化开关或扫描删除“多余键”模拟隔离。
3. `T3DAgent.cpp` 的 `endFrame()` 先销毁组件、再销毁节点、再运行帧末任务。任务内新投递的销毁可能尚未注销。旧键释放、按实例核对登记、批次内销毁顺序由 Core 保证；编辑器不能每个 op 都强行冲刷全局队列。
4. `T3DSystemPrerequisites.h` 中 `RTTRObject` 是 `rttr::instance` 别名，并非对象基类。`T3DBinSerializer.h` 提供 `TResult serialize(DataStream&, const RTTRObject&)` 和 `TResult deserialize(DataStream&, RTTRVariant&)`，后者不是返回指定智能指针的工厂。两者都不提供脱离对象构造的图恢复事务。历史采用 Core 的值记录，不要求继承 `RTTRObject`，也不假设 T3DB 能自动迁移插件类型。
5. `EditorSceneImpl` 是宿主，会把对象与相机操作转给 runtime Scene。寻址必须先核对文档与实际编辑树，再使用 `EDITOR_SCENE.getGameObject(id)` 并核实宿主和组件身份。不得把宿主、编辑相机、编辑器专用根或其他文档中碰巧同 UUID 的对象当作目标。

## 3. 历史模型与接口

### 3.1 每文档状态

以稳定的 `{工程代次, 文档 ID}` 分栈，不以文件路径、当前选中项或单一场景 UUID 分栈。主场景与 Prefab 隔离编辑分别拥有历史。每栈含：

- `transactions`、已执行条数 `cursor ∈ [0, size]`、可空 `cleanCursor`、历史版本、基线状态 ID 与各边界状态 ID。`transactions[cursor - 1]` 是下一个 Undo，`transactions[cursor]` 是下一个 Redo。状态 ID 区分同一数字游标上的不同分支；历史版本用于阻止过期任务。
- `UndoTransaction`：稳定事务 ID、显示名、正序 `ops`、`selectionBefore/After`、合并策略与时间戳、格式/字段版本、前后状态 ID。未提交的嵌套事务、连续会话、待执行请求与已提交历史分开保存。
- 每个操作仅存目标 UUID、稳定类型名和字段路径、纯数据前后值或完整图快照。历史、预览会话和异步票据不得跨帧保留 `GameObject*`、`Component*`、引擎智能指针、RTTR 类型/属性/`RTTRVariant`、游戏 DLL 的执行器或析构器。操作实现留在宿主；反射只在当前调用解析和转换。

### 3.2 TinyEditor 拟新增接口

以下列出语义而非已有 C++ 声明。`UndoManager` 由 `EditorApp` 管理，可用 `UNDO_MGR` 访问。先建立文档、任务、选择服务，再创建历史管理器和窗口；关闭时先拒绝请求、取消并等待在途执行，再释放窗口引用和管理器。

- `canUndo/canRedo`、`getUndoName/getRedoName`：只查询激活文档的已提交记录及当前守卫。`undo/redo`、`submit(transaction)` 返回拒绝原因或 ED-20 请求票据；完成回调携带实际 `TResult`、失败阶段、操作序号和目标 UUID。**受理不是成功。**
- `ScopedUndoTransaction`：`beginTransaction(name)`、`recordOperation(op)`、显式 `commit()` 与 `cancel()`。内层提交只合并到外层，最外层才提交一次。未显式提交的析构路径必须取消并还原预览；内层失败令外层失败，不允许只提交成功的前半段。空操作与前后相同的操作不入栈、不截断 Redo。
- `recordPropertyChange`、`captureComponentProperties`、`recordComponentSnapshot` 接收或当场转换为值记录。区分**待应用**和**已预览**，前者由事务执行，后者提交时验证现场并接管原值，禁止重复调用 setter。`beginContinuousEdit`、`commitContinuousEdit`、`cancelContinuousEdit` 见 §5。
- `prepare(direction, edit, context)` 按操作向同一 Core 批次描述变更并返回 `TResult`；不以 `void undo()/redo()` 忽略失败。`UndoPostContext` 汇总失效引用、相机 RT、Hierarchy、Inspector、Prefab 与选集刷新请求，不保存对象地址。
- `invalidatePending(scope)`、`suspendDocument`、`resumeDocument`、`discardDocument` 分开处理过期请求、临时冻结、验证恢复和最终关闭。`clear()` 只用于已获准的整体清理，不等于保存成功。`markClean` 必须绑定 ED-19 确认写入的文档、版本和状态 ID。

### 3.3 快照与字段

共用 Core 拟新增 `ObjectGraphSnapshot`、`ComponentRecord`、`PropertyBag` 与 `EncodedValue`。值带稳定类型、版本、受限长度、必要的引用种类及容器路径；只支持显式可逆的标量、字符串、枚举、数学值、UUID 和递归值容器。通用属性写入跳过只读、`NO_SERIALIZE`、身份、宿主、层级和缓存字段；不能无损捕获必要状态时拒绝操作。不能仅凭反射“可写”判定 setter 可回滚。

图快照包含多根有序列表、每根外部父级和同级位置、节点及组件的原 ID、组件顺序与更新槽位置、内部边、受影响外部边及 Prefab 数据。资产、模板键、节点引用、组件引用和普通 UUID 分开处理。无需构造临时组件来捕获默认值。若后续增加二进制编码，必须具备版本、容量及完整读写校验；`MemoryDataStream` 的定长写入不适合未知大小快照。

## 4. 五类原子操作

### 4.1 `PropertyOp`：单字段差量

记录 `{goUUID, 可选 componentUUID, 声明类型, fieldPath, before, after, 引用语义}`。覆盖 Name、Active、Enabled、局部 TRS、相机/灯光和已注册的脚本字段。回放重新解析目标、校验类型、可写性和预期当前值；Undo 写 before，Redo 写 after。转换或 `set_value` 失败必须报告，不跳过。Active、资产替换、相机 Order 等带副作用的字段走 Core 适配及安全点，不当作纯数值处理。涉及 Prefab 覆盖的修改同时记录覆盖条目的前后值，不回滚已写盘资产。

### 4.2 `ComponentSnapshotOp`：原地多字段

Reset、粘贴组件值、容器及批量改动记录同一组件的前后 `PropertyBag`。先验证全部字段、目标类型及依赖顺序，再按计划原地写入；任一失败连同已写字段一起恢复。禁止替换实例或写 UUID、宿主、Transform 子链和 Prefab 身份。资源准备及依赖字段联动纳入同一批次。

### 4.3 `ComponentLifecycleOp`：添加和精确移除

记录 Add/Remove、宿主 UUID、完整 `ComponentRecord`、同类与更新槽顺序、相关外部边。删除前捕获原件；新建用 Core 返回的最终记录。所有分支走帧末：

- Add 的 Undo / Remove 的 Redo：先按 `(ownerUUID, componentUUID)` 解析并核对类型，通过拟新增 `ObjectGraphEdit::removeComponentByUUID` 或同批已核验实例的 `removeComponent(owner, instance)` 移除。禁止按类型删首项。
- Add 的 Redo / Remove 的 Undo：通过 Core 批次 `addComponent` 指定**记录的原 UUID 和位置**，或 `attachComponent` 挂回本批隔离创建的实例。撞键、错误宿主、缺失类型、重复 Transform 或无法恢复顺序均失败。不得生成新 ID 后改写历史。
- Core 同步双表、宿主、Transform、两套更新队列、待 Start、相机、兄弟引用和生命周期。编辑器不重复 `onStart`、`onDestroy`、Awake 或登记 Camera。

### 4.4 `GameObjectLifecycleOp`：创建和删除多根对象图

Create、Delete、Cut、Paste、Duplicate 及可支持的 Prefab 实例化均以整批图为单位。删除前采集祖先剪枝后的原始图、父级、精确索引和外部边；创建记录最终配置、命名、放置和实际分配的 ID。Create 的 Undo / Delete 的 Redo 校验目标图再 `stageErase`；反向恢复统一 `prepareGraph(..., PreserveIds, ...)` 再 `stageGraph`。多根互引不能拆开恢复。拒绝删除场景根、遗漏依赖或在原父级失效时改挂根节点。

**首次复制**才由 ED-03B 用 `RemapIds` 生成新图。Undo 删新图，Redo 使用该次新图的原 ID；Undo Cut 恢复被剪对象的旧 ID。回放不读当前剪贴板、不重新命名、不调用 `clone()`。

### 4.5 `HierarchyReparentOp`：父级与同级重排

记录有序移动集、前后父 GameObject UUID、精确索引及前后局部位置、四元数和缩放。保持世界变换时先求局部值，父变换不可逆则拒绝。Core `stageMove` 以整批移出后再插入的最终序列检查环和越界，同步子链及 Transform 组件 UUID 顺序。不得由编辑器临时拆挂无关兄弟；Undo/Redo 直接还原记录的局部值，避免累积误差。

## 5. 连续编辑与合并

1. `ImPropertyDrawer` 在绘制控件前保存候选旧值，`IsItemActivated()` 开启会话，键含文档代次、控件、完整目标集合及属性路径。Drag/Slider、文本、拾色弹窗与 Gizmo 使用同一协议；旋转存四元数，Gizmo 在 `IsUsing()` 边沿记录整组局部 TRS。多选保留每个目标自己的旧值。
2. 拖动期间只预览可安全逆转的值，不改历史游标或持久保存点。资源和结构变化用暂存值，结束后走帧末批次。`IsItemDeactivatedAfterEdit()`、确认或弹窗关闭只提交一次；失焦无变化直接结束。Esc、控件消失、目标改变或部分写入失败恢复全部旧值。Checkbox、Combo 和资产选择器走单次事务。
3. 保存前先完成连续编辑并等待实际提交；失败中止保存。切换与热重载先冻结入口，已预览内容在旧对象仍有效时明确提交或取消还原，再进入文档守卫；不能只丢弃会话。恢复失败转 §6 的恢复流程。
4. 离散微调可显式 `allowMerge`：仅同文档同代、连续两条单字段记录、目标/类型/路径完全相同、值首尾衔接、距上次不超过 800 ms、无 Redo 分支、无保存/切换屏障时合并。不得跨过保存点或仍在保存的版本；保留最初 before、最新 after 与新状态 ID。结构、粘贴和跨控件编辑不自动合并。

## 6. 调度、失败回滚与提交点

### 6.1 请求有效性

结构、资源、生命周期及其混合事务统一由 ED-20 在主线程 `T3D_AGENT.postFrameEndTask` 安全点执行，整笔事务只调度一次。纯值事务仅在无竞争、无副作用且获得同一文档写许可时可同步完成。每文档最多一笔在途写入；忙时拒绝重复 Undo/Redo，完成后重新查询。保存、切换、Play、构建替换及插件卸载同样遵守互斥。

票据绑定 `{工程代次, 文档 ID, 文档实例代次, 版本, 插件代次, 请求序号, 历史版本, cursor, 事务 ID, 方向}`。排队时只复制值，执行前和发布前复核文档、目标、预期游标、模式及取消状态。`postFrameEndTask` 没有可假定的撤单句柄：ED-20 取消令牌并使旧代次失效，迟到的宿主回调先验证弱生命周期票据，不能捕获裸 `this` 或 DLL 代码；过期回调也不能清掉新请求的 busy 标记。

### 6.2 执行协议

1. **锁定现场**：开启防重入守卫，保存执行前选集、视图状态、脏状态和历史边界。Undo 按逆序、Redo 与新编辑按正序，预演整批依赖；允许前一 op 创建的目标被后一 op 使用，不能只对初始活树逐条查找。
2. **准备**：每个结构或混合事务的 op 向同一 Core `ObjectGraphEdit` 提交变更，`prepare` 校验类型、引用、顺序、资源和回滚前像。纯值同步路径同样要有完整逆向日志。准备最终快照、候选历史与可无失败交换的选集/剪贴板数据；分配失败不得丢旧 Redo。销毁前同步解除 Inspector、Hierarchy `userData`、锁定对象和 Gizmo 对将失效实例的引用，屏蔽中间通知。
3. **提交**：最后一次验票后进入不可中断区。数据成功发布，才用预先准备的状态一次交换历史、游标、选择及相关剪贴板，并向 ED-19 报告版本与保存点关系。Undo 成功 `cursor -= 1`，Redo 成功 `cursor += 1`；新编辑仅成功时截断旧分支、合并或入栈。退出守卫前不允许回调二次录制。
4. **失败或提交前取消**：回滚当前失败步骤的部分写入，逆序撤回此前成功步骤和已预览改动，恢复资源、索引、队列、选集、视图及原剪贴板。`cursor`、`cleanCursor`、历史版本、Redo 分支和文档 dirty 不变。禁止越过坏记录、静默少做一个 op 或直接移动游标。报告事务名、失败阶段、目标和原因。
5. **回滚失败**：停用该文档的编辑、保存与回放，隔离历史并保留诊断；由 ED-19 负责从验证过的恢复点恢复。不得清栈伪装干净或保存半成品。已经确定提交后的 UI 通知错误需重新同步视图并报告，不把已发布的图当作提交失败再执行一次。

### 6.3 提交后刷新

按 `UndoPostContext` 合并刷新一次：Core 已完成资源和活动状态处理；编辑器按需要 `EDITOR_SCENE.bindGameRenderTarget()`、刷新 Hierarchy 并保留展开态、更新 Inspector 与 Prefab 覆盖提示。Undo 恢复 `selectionBefore`，Redo 恢复 `selectionAfter`，通过 ED-15 按当前文档重解析有效键、主选和锚点，无有效目标则清空。失败时恢复的是**执行前现场**，不是目标方向的历史选集。RT 未就绪不得向渲染提交空目标。

## 7. 保存点与生命周期

### 7.1 游标和脏状态

- ED-19 确认已打开持久文档后建立初始保存点；新建未命名文档没有持久保存点，即使空栈也不能自动标干净。保存/另存为仅在写入成功且对应文档版本匹配时确认保存点；失败、取消和过期完成通知不能清脏。另存为若改变文档身份，按 ED-19 决定迁移或新建历史，不能按相同路径猜测。
- 新编辑成功截断 Redo 时，保存点若位于被删分支则 `cleanCursor` 失效。超过默认 100 条或内存预算淘汰前 `n` 条时，`cursor` 减 `n`；保存点若小于 `n` 则失效，否则同减 `n`。边界状态 ID 同步更新；单条事务超预算在提交前拒绝，不得只保留半条。
- 只有保存点可达且状态 ID 匹配才向 ED-19 报告“历史已回到保存点”。非历史修改、未命名、冲突及恢复状态仍由 ED-19 综合判定。标题栏 `*`、`kEvtModifyScene`、`isSceneModified()` 是投影，不由 Undo 直接无条件写 `false`。

### 7.2 切场景、Play 与热重载

- **切换/重载/关闭/退出**：在拆对象或 DLL **前**阻止新请求、递增代次、取消 ED-20 排队任务，按 §5 结束预览，等待已进入不可中断区的工作结束。同步解除 UI 引用。切换预检和保存守卫期间保留旧历史；ED-19 成功发布目标后才切栈，关闭成功才丢弃旧栈。取消或失败时恢复原文档、游标、保存点和选集，不复活旧排队任务。进入 Prefab 模式只挂起主栈。
- **当前 Play 事实**：`PlayModeController::doPlay()` 可能先 `applyBuiltAssembly()`，再 `saveSceneIfDirty()`，随后在现有场景进入 Play；不是克隆一份运行树。`doStop()` 调用 `reloadScene()` 卸载并通过 `T3D_ASSET_MGR.loadScene(uuid)` 从磁盘重新加载。现实现无 current 时回退 `StartupSceneUUID`，不能据此证明恢复的是先前编辑文档。
- **目标 Play 协议**：按 ED-04/07，在任何可能卸插件的步骤前，由 ED-19 完成保存守卫并固定编辑场景资产 UUID、文档身份、已保存版本和恢复点。未命名须先保存，取消、保存失败或没有可读磁盘版本则中止。冻结编辑栈，Play/Pause 全程不录制、不回放。Stop 按进入前捕获的 UUID 恢复，不能使用游戏中切换后的场景或启动场景。等文档、版本、类型模式、当前边界图与预期 UUID 验证通过，才恢复可重放历史；历史中已删除的对象按快照和操作依赖验证，不要求它们当前存活。
- **插件热重载**：卸载前取消所有受影响文档的排队工作，清理会话、反射缓存、插件回调和暂存实例，隔离纯数据历史；ED-03B 同步失效剪贴板。重建后逐项验证类型、字段、编解码版本与引用语义。验证不通过就隔离对应历史、报告并禁用旧回放，不得跨不兼容记录拼接新旧栈。恢复树本身失败则保持冻结，交 ED-19 恢复；不能因 `isPlaying()==false` 自动开放。

## 8. Edit 菜单和快捷键

按 ED-01 方式 A，`UIEditorWidgetID` 只标识控件，`ImShortcutManager` 按 `ImCommandID` 和上下文统一 `canExecute/execute`。菜单、右键、工具栏与快捷键复用同一判断；展示文案从当前绑定获取，不自行轮询或重复注册。文本框、模态、录键、游戏输入和任务互斥按 ED-01 守卫处理。

- `ID_MENU_ITEM_UNDO`、`ID_MENU_ITEM_REDO` 分别关联 `ID_CMD_EDIT_UNDO`、`ID_CMD_EDIT_REDO`，默认 Ctrl+Z、Ctrl+Y。显示本地化 `Undo <操作名>` / `Redo <操作名>`，不可用时置灰；InputText 内保留文本撤销。
- Cut / Copy / Paste / Duplicate 委托 ED-03B。Project 聚焦时不提供磁盘剪贴板或 Ctrl+D，禁止因场景仍有旧选集而回退到场景命令。Project 的 Delete / Rename 由 ED-06 独立处理，不进场景历史。
- `ID_MENU_ITEM_DELETE`、`ID_MENU_ITEM_RENAME` 复用 ED-06 的 `ID_CMD_SCENE_DELETE`、`ID_CMD_SCENE_RENAME`：删除剪枝后的非根选集；改名确认后记录 Name，Esc 取消。`ID_MENU_ITEM_TOGGLE_ACTIVE_STATE` 关联 `ID_CMD_SCENE_TOGGLE_ACTIVE_STATE`，记录 Active。只在 ED-01 允许的编辑上下文处理。Frame Selected 复用 ED-02 的 `ID_CMD_SCENE_FRAME_SELECTED`，不入历史。

## 9. 实施顺序与验收

1. `TinyEditor/Undo/UndoManager`、`UndoOperations` 与 `EditorApp` 生命周期：接入 ED-01/15/19/20，先完成值操作、预览、保存点与失败测试。`ImPropertyDrawer`、`UIInspectorWindow`、`UISceneWindow` 使用同一事务入口。
2. Core 前置测试通过后接入 `UIHierarchyWindow`、组件菜单、ED-03B 和 `UIMainWindow`。`PlayModeController`、`EditorSceneImpl` 仅接入文档切换和失效协议，不在多个窗口各自清栈。新文件纳入 TinyEditor 构建清单。
3. 自动化覆盖状态机和 Core 故障注入；在编辑器中复测真实输入、渲染与插件卸载。通过标准：

- **V1** 拖动 3 秒、多选 Gizmo、拾色弹窗、文本改名各生成一条记录；Esc、无变化、控件消失和中途失败无残留预览。文本框 Ctrl+Z 不改变场景。
- **V2** 连续编辑中保存，成功后再改并撤回保存点；验证保存失败、未命名、外部修改、分支截断、合并屏障、队首淘汰和相同游标不同状态 ID 不误清脏。
- **V3** 同类型三个 Behaviour 中精确移除第二个，再撤销/重做；核对原 UUID、枚举顺序、更新槽、待 Start 及回调次数。原 ID 被占用则失败且游标不动。
- **V4** 多根删除、重排、带 Mesh/Material/Camera 的子树恢复反复五次；核对原层级、Transform 子序、资源、RT、展开态、主选和外部引用。先创建再修改后逐步撤销/重做，验证依赖目标仍可解析。
- **V5** 在新编辑、Undo 和 Redo 的第 N 个 op、属性写入、资源准备和发布中分别注入失败；图、队列、选集、脏状态、游标及 Redo 分支完全不变。再注入回滚失败，验证进入 ED-19 恢复态。
- **V6** 结构操作排队后快速连按、切场景、关闭工程、热重载、退出；旧任务不得执行或释放新锁。切换取消及目标加载失败保留原栈；两个文档历史、选集互不串用。
- **V7** 编辑非启动场景，Play 中切换场景再 Stop；按进入前已保存 UUID 从磁盘恢复，只有验证通过才继续回放。覆盖保存失败、磁盘加载失败、热更字段变化及插件卸载前在途任务。
- **V8** Edit 菜单、右键、重绑定按键行为一致；Project 焦点、文本框和游戏输入不误操作场景。复制/粘贴、剪切和 Duplicate 的新旧身份、原子发布及复用规则另见 ED-03B。
