# ED-08 设计与实现计划：编辑器 Cut / Copy / Paste / Duplicate

> 状态：待实施。范围：同一工程内的场景对象图和 Inspector 组件剪贴板。复用 [ED-02 快照与文档事务](ED-02-Editor-Undo-Redo-System-Design-todo.md) 和 [Core 精确对象操作与组件生命周期](../core/Core-Editor-Object-Lifecycle-todo.md)。以下为待实现契约。

## 1. 安全边界

复制的单位是**一份可以离开原场景存活的纯数据对象图**。Copy 后删除源对象、Cut 后切换场景、连续粘贴以及直接 Duplicate 使用同一种图表示。首次创建副本为整批分配新 ID；回放已经完成的操作必须恢复记录中的 ID。

`T3DGameObject.cpp` 中受管构造会向当前 Scene 注册，`cloneSelf` 会挂载并启动组件；`T3DComponent.cpp` 的构造和 `onPostLoad()` 都会尝试插入全局 `msComponents`，`unregister()` 则按 UUID 擦除。`T3DScene.cpp` 移除 GameObject 也按 UUID 擦除。同场景原件仍存活时，临时副本插入失败不代表隔离成功，释放它可能把原件的键删掉。

因此禁止按源 UUID 反序列化临时 GameObject/Component 再 clone、destroy 或清键。关闭 serializer 生命周期回调不能消除构造副作用。`BinSerializer::deserialize` 输出 `RTTRVariant`，不是离线图读取器；`RTTRObject` 是反射实例视图，不是快照基类。`Duplicate` 不允许直接克隆活树绕过下述步骤。

## 2. 命令入口与职责

- **ED-01**：`ID_MENU_ITEM_CUT`、`ID_MENU_ITEM_COPY`、`ID_MENU_ITEM_PASTE`、`ID_MENU_ITEM_DUPLICATE` 分别关联 `ID_CMD_SCENE_CUT`、`ID_CMD_SCENE_COPY`、`ID_CMD_SCENE_PASTE`、`ID_CMD_SCENE_DUPLICATE`（默认 Ctrl+X/C/V/D）。同一行为跨面板共用命令 ID 和稳定键，按窗口分别注册。
- `Paste As Child` 关联 `ID_CMD_SCENE_PASTE_AS_CHILD`；组件头菜单使用 `ID_CMD_COMPONENT_COPY`、`ID_CMD_COMPONENT_PASTE_VALUES`、`ID_CMD_COMPONENT_PASTE_AS_NEW`，不复用对象粘贴命令。主菜单、右键和快捷键统一调用 `canExecute/execute`。`ClipboardActionRouter` 仅编排业务，不注册第二份命令表、不轮询按键。
- **文本、录键、模态与游戏输入**由 ED-01 优先仲裁。文本框中的 Ctrl+X/C/V 交给 ImGui，Ctrl+D 不操作场景。**Project 聚焦时不做磁盘剪贴板、资产 Duplicate 或 Ctrl+D，也不回退到悬停 Scene、全局场景命令或上一次场景选集**，即便剪贴板已有内容。菜单打开前保留真实面板上下文；无合法上下文则置灰。
- Hierarchy / Scene 使用对象命令；非文本 Inspector 仅在 ED-01 显式提供场景对象上下文时允许对象操作。组件头右键必须显式提供 `(ownerUUID, componentUUID)`，不能因剪贴板类型自动猜测目标。按键与菜单执行时再次核验焦点、载荷种类、目标、权限和模式。
- **ED-22 阶段 A `SelectionManager`** 提前提供有序选集和主选；**ED-10 `EditorDocumentManager`** 提供当前工程、文档身份、版本、编辑许可和恢复；**ED-17 `EditorTaskManager`** 负责互斥、取消、帧末任务和完成通知。写入只通过 ED-02 的一个外层事务调度，不在每个根上另投帧末任务。
- 本阶段只允许在工程打开、目标编辑文档就绪、非 Play/Pause、无构建替换/切换/恢复或冲突写任务时操作。Copy 也要求稳定可读的编辑图。只支持编辑器内存剪贴板，不修改系统文本剪贴板、Project 文件或 `.meta`。

## 3. 数据契约与有效期

`TinyEditor/Clipboard/EditorClipboard` 由 `EditorApp` 管理，只有一个有效载荷。拟提供 `getPayloadType()`、`snapshot()`、`replaceIfCurrent(expectedRevision, payload)`、`clear()`；每次替换/失效递增 `revision`。正在执行的请求使用不可变值副本和版本号，不持有可被下一次 Copy 改写的引用。

1. **公共头**：格式版本、工程代次、来源文档 ID 与实例代次、可选来源场景资产 UUID、类型/字段/编解码版本、插件代次、载荷种类和大小。来源路径只供提示，不能用来判定身份。
2. **`GameObjectSubtreesPayload`**：一份 TinyEditor `ObjectGraphSnapshot`，含所有有序根、节点/组件表、各根原父级及同级位置、组件原顺序、引用描述、完整 Prefab 实例边界和来源标记。图外指向原件的反向边修复数据仅用于删除历史，不写进可粘贴载荷。`isFromCut` 只用于提示，不表示可以回收旧 UUID。
3. **`ComponentPayload`**：稳定类型名、版本、来源宿主与组件 UUID、`ComponentRecord` 及允许粘贴的 `PropertyBag`。属性值、容器及引用按 ED-02 §3.3 编码；不能存 `RTTRVariant`、`rttr::type/property`、对象/智能指针、插件函数或依赖插件释放的内存。不能无损表示必要数据则 Copy 失败并保留旧载荷。
4. **失效规则**：同工程切场景保留已完成的纯数据载荷，但取消原文档的一切排队请求。关闭/切换工程、退出或游戏插件卸载前清空并使票据失效；本阶段热更新一律失效，需重新复制。即使是纯字节，也必须在使用前检查格式、类型、字段、引用描述和版本；未来如允许保留，须先有明确的迁移与验证契约。取消、失败和迟到回调不能重新发布旧载荷。

## 4. 多根规划：先完成全部身份与引用改写，再创建对象

### 4.1 选择归一化与捕获

从 ED-22 的 `SelectionSnapshot` 读取场景对象键、活动项和 Shift 锚点，在同一文档版本中校验。保留原快照供 Undo 恢复，只对本次操作的副本剪枝：排除编辑器宿主、内建节点及场景根，去重；有选中祖先的后代不再作为独立根。按场景树先序输出，保留主选对应的根。空集不能 Copy / Cut / Duplicate；失效目标、跨文档混选、不可编辑的删除目标或异常环使整批失败，不静默少做一项。

`EditorObjectSnapshot.captureGraph` 一次只读捕获，检查闭包、组件可编码性、长度和内存预算。捕获不修改全局表、不持有源对象；Duplicate 使用这一临时**值快照**，不写 `EditorClipboard`。Cut 同时保留恢复所需的外部边与原位置，另作 ED-02 删除前像。

### 4.2 目标位置、顺序和命名

- 普通 Paste：主选为普通节点时贴在其后、与它同级；无选中或明确选中场景根时追加到当前编辑场景根。`Paste As Child`：追加到明确右键目标的最后。跨场景也按当前目标放置，不尝试查找来源父级。已选锚点在排队后失效要取消，不偷偷改挂场景根。
- Duplicate：每个新根紧跟自己的源根，可分属多个父级。根据每个父级的原始有序子列表一次计算最终列表，避免先插入的副本让后续索引偏移。例如同时复制 A、B，得到 A、A 副本、B、B 副本。多根 Paste 在锚点后连续插入，保持根的相对顺序。
- 每个目标父级维护一份现有及本批已预留名称集合。原名未占用就保留；冲突时仅剥离末尾 ` (数字)`，按 `基础名 (1)`、`基础名 (2)` 找首个空位并立即保留。Redo 使用记录的最终名称和位置，不重复运行命名算法。

### 4.3 一张共享表、两遍处理

由 ED-02 的 `EditorObjectSnapshot.prepareGraph` 按 `RemapIds`、目标位置和本节引用策略生成纯数据计划。Core 只提供身份占用、归属和字段语义等查询，不决定复制策略。

1. **建表**：校验所有根和组件的源身份、类型工厂、模式、数量、拓扑和插入许可。遍历整份图，给每个节点与组件分配最终 UUID，生成**一张所有根共享**的 `(对象种类, 源 UUID) → 目标 UUID` 表。避开无效 ID、源 ID、活动 Scene、全局组件表、待销毁和本批保留 ID。不得一棵建完就实例化；A 的组件可以引用 B，B 也可以回指 A。
2. **重写**：对独立的候选值记录应用完整映射，改写对象身份、宿主、内部父级、子链、组件表、内部引用及 Prefab 实例值。最外层位置用本次目标计划。递归处理数组、映射键值、嵌套结构和有类型的覆盖值，检查改写后键冲突。最后验证所有边与目标种类，确认无指向源图的内部旧 ID。原剪贴板不变。

### 4.4 引用判定

- **GameObject / Component 引用**按显式字段语义重映射，含自引用和跨根边。Transform 的 `mChildrenUUID` 指向子 Transform **组件**；不得换成节点 UUID。图外对象仅在来源与目标为同一文档实例、原目标仍存在且类型匹配时保留。跨场景、重载后或目标已删除时，可空字段明确置空并报告路径；必需引用使整批失败。同 UUID 出现在另一个场景不算原目标。
- **资产 UUID**（Mesh、Material、Texture、源 Prefab 等）、模板键和普通 UUID 值原样保留，即便数值也出现在映射表。按工程与资源类型验证必需资产。`ImPropertyDrawer::inferAssetType` 的展示推断、字段名、是否命中表或缺少某个元数据都不能作为引用证明；由 Core 结构规则与字段描述分类。未分类的潜在引用或不支持的编码拒绝复制并报告。
- **完整 Prefab 实例**保留 `SourcePrefabUUID`、`MappedTemplateUUIDs` 和 `PropertyModification::TargetObjectUUID` 模板键；按共享表改写平行的 `MappedInstanceUUIDs` 和覆盖值内明确的对象引用。校验两数组等长、无重复模板键、实例目标可解析。宿主与层级接好后由 Core 调用 `rebuildRuntimeMapFromSerializedUUIDs()` 并逐项核验，不保存 `Object*` 运行时映射，也不只改运行时表。
- **部分 Prefab 子树**只去掉对未复制外层实例的依赖，作为普通子树粘贴；子树内独立且完整的嵌套实例仍按完整实例处理。若无法证明边界或安全拆分覆盖，整批拒绝。不得通过复制修改源 Prefab 资产或原实例映射。

## 5. 从准备到发布

1. **受理**：记录 ED-02 文档/工程/插件代次、源与目标 UUID、位置锚点、选集、历史版本及相关剪贴板 revision。排队不改变场景、历史、剪贴板或选集。选择、目标版本或剪贴板已变且会影响本次操作时拒绝旧请求。
2. **准备**：主线程安全点复核票据。`EditorEditService` 按 §4 完成整批规划，预留历史、选集和候选载荷，按 ED-02 §6 安排恢复步骤。没有最终映射前不得构造副本。使用 Core 延迟初始化与受控挂载，先连齐跨根引用、层级及组件，验证资源和 Prefab。Cut 先可恢复地摘除原件，不提前销毁。
3. **发布**：最后验票，确认无剩余可失败写入。Core 完成登记、组件队列、层级、活动状态和生命周期处理，ED-02 一次发布历史、游标、选集、剪贴板与文档变更。Cut 的移除与载荷替换共用提交点。刷新 Hierarchy、Inspector、Game RT 和 Prefab 一次。创建副本成功后选中新根集合，并尽量保持主选对应关系。
4. **失败/取消**：Core 清理局部失败，TinyEditor 按 ED-02 逆序补偿已完成步骤、放弃暂存或复挂原件。不得残留占用的 ID、临时对象、断开的引用、任务、相机或更新项；原件的键和实例必须仍然匹配。保留旧剪贴板、选择、游标、Redo 分支和脏状态；工程关闭/热更导致的主动失效不得被回滚覆盖。回滚校验失败冻结文档，交 ED-10 恢复。

## 6. 操作与历史映射

- **Copy**：只捕获，在校验通过后一次替换载荷；不入历史、不改选集或 dirty。允许复制后删除原件再粘贴。
- **Cut**：准备新载荷，帧末提交一个多根 `GameObjectLifecycleOp(Delete)`；成功后才替换剪贴板并移除无效选择。Undo 以 `PreserveIds` 恢复原父级、精确位置、原节点/组件 ID、外部边与选集。Redo 再删同一组，不覆盖后来复制的内容。
- **Paste / Paste As Child**：每次调用都从不可变载荷生成新的 `RemapIds` 计划，包含来自 Cut 的首次 Paste。一次提交一个多根 `GameObjectLifecycleOp(Create)`；不清空载荷。每次成功产生一条独立历史。
- **Duplicate**：从当前选集只读捕获，走与 Paste 完全相同的共享映射、引用修复、构造、提交和回滚路径，仅位置策略不同。成功与失败都不改变剪贴板。
- **回放创建**：Undo 删除这次实际创建的图；Redo 用保存的最终快照 `PreserveIds` 原样恢复，包含最终名称和索引。回放不查源对象、不依赖当前剪贴板，碰到原 ID 已占用必须失败且不移动游标。

## 7. Inspector 组件操作

1. `Copy Component`：按宿主和组件 UUID 捕获 `ComponentRecord` 和可粘贴字段，编码成功才替换载荷。保留原身份仅供引用判定，不作为目标身份直接写入。
2. `Paste Component Values`：要求目标具体类型、格式和字段版本兼容。沿用目标宿主和组件 ID；被明确标记为自身/宿主的引用映到目标自身/宿主，其他边遵循 §4.4。只写允许字段，跳过 UUID、宿主、层级、Prefab 身份与缓存；Transform 只贴可编辑局部值。先取前像，再原地提交一条 `ComponentSnapshotOp`，中途失败恢复全部旧值。
3. `Paste Component As New`：拒绝 Transform、单独的 Prefab 身份组件及违反宿主约束的类型。预分配新组件 ID，按同一引用协议重写自身和宿主，经 `EditorEditService.addComponent` 组织初始化和精确挂载，自动记录实际 ID、位置、更新顺序与状态为 `ComponentLifecycleOp(Add)`。Undo 精确移除新增实例，Redo 保留该次 ID，不影响同类型其他组件。

## 8. 落地与验收

`TinyEditor/Clipboard/EditorClipboard` 管值载荷与版本；`SubtreeClipboardUtil` 管剪枝、位置、去重命名和复制策略；`ClipboardActionRouter` 将只读复制交给快照服务，将文档写入交给 `EditorEditService`，不自行录制。`EditorApp` 管启停和失效，`UIMainWindow`、`UIHierarchyWindow`、`UIInspectorWindow` 只接 ED-01 回调。新增文件纳入 TinyEditor 构建，Core 的构造/登记测试在前置任务完成。

### 8.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 实机验证）

1. **自动化单测（`XXTests`）**：
   - 新增无头单测 `EditorClipboardTests`（或在 `EditorUndoRedoTests` 中扩充剪贴板套件，置于 `source/Tests/EditorClipboard/`），自动化覆盖多根共享 `RemapIds`、跨根互引与组件引用重映射、资产/模板键原样保留、Cut/Paste/Duplicate 连续回放、组件 `Copy/Paste Values/Paste As New` 与故障回滚（V1–V7），并同步回归 Core 双变体与 Undo 单测：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target CoreObjectLifecycleTests CoreEditorObjectLifecycleTests EditorUndoRedoTests EditorClipboardTests
     .\source\bin\Windows\Debug\CoreObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\CoreEditorObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\EditorUndoRedoTests.exe
     .\source\bin\Windows\Debug\EditorClipboardTests.exe
     ```
2. **`D:\private\TestProj` 实机交互验证**：
   - 打开 `D:\private\TestProj`（`SimpleScene.tscene` 含 `Cube`、`Plane`、`Camera` 及 `NewBehaviour`），复测 Hierarchy/Scene/Project 焦点隔离下的 `Ctrl+X/C/V/D`、组件头右键粘贴、Prefab 实例复制及跨场景粘贴（测毕不保存或还原 `SimpleScene.tscene`）：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj -o
     ```

### 8.2 验收场景清单（V1–V7）

- **V1** 同场景保留源对象，选中父子重叠和两个跨根互引对象，分别 Paste、Duplicate。规划期对象构造数为零；原表项仍指向原实例，副本内自引用、双向引用、组件引用和 Transform 子序都指向正确新目标。
- **V2** 资产、模板键及普通 UUID 与某个源对象数值相同，复制后仅对象引用改写。跨场景粘贴无外部依赖的图成功；遇可空外部边置空并提示，必需边或未分类字段拒绝。不能误连目标场景同 UUID 对象。
- **V3** Copy 后删源，连续成功 Paste 三次；三套不同 ID、三个独立事务、名称不冲突。改变剪贴板后逐步 Undo/Redo，校验三套 ID、同级顺序、材质、相机与后续属性历史。
- **V4** Cut → Paste As Child → 两次 Undo：先移除新图，再以原 ID 与顺序恢复原图及外部边。模拟第二根构造、资源、字段、引用或注册失败，断言无部分副本、无原表项丢失、无旧载荷覆盖或游标前移。
- **V5** Copy A 后 Duplicate B，再 Paste 仍得到 A。完整 Prefab、内部片段与嵌套完整实例分别验证链接、覆盖、平行数组和运行时映射；不改变源实例。
- **V6** Transform 仅允许 Values；同类多组件 As New 后反复回放，校验实例、原有顺序与更新次数。目标字段不兼容或第 N 个 setter 失败，前像完整。
- **V7** 文本、Project（含鼠标悬停 Scene）、模态及游戏输入不误触场景；重复按键在写入忙时不绕过守卫。跨场景切换取消旧请求，已完成载荷可重新校验粘贴；热更、关闭工程和退出后载荷失效，迟到任务无副作用。
