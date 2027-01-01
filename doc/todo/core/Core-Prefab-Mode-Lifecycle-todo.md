# Core：Prefab 隔离编辑、独立保存与实例同步

> 待实施。阻塞 [ED-22 阶段 B](../editor/ED-22-Editor-Prefab-Mode-UI-And-Inspector-Advanced-Design-todo.md)，不阻塞其阶段 A 选择服务。延迟初始化、精确挂载与生命周期复用 [Core 对象操作](Core-Editor-Object-Lifecycle-todo.md)；快照、身份映射策略及多实例同步计划由 TinyEditor 复用 [ED-02 §3、§6](../editor/ED-02-Editor-Undo-Redo-System-Design-todo.md)。编辑器专用接口、实现和包含均以 `T3D_EDITOR` 隔离，Core 不引用 TinyEditor、面板或 Undo 栈。

## 1. 当前源码为什么不能直接接 UI

1. `source/Core/Source/Component/T3DPrefabUtility.cpp` 的 `enterPrefabMode` 在已有模式时调用 `exitPrefabMode(false)`，随后创建 `__PrefabMode__`、初始化并 `instantiateUnlinked()`，最后才 `setCurrentScene(sPrefabModeScene)`。克隆失败可能留下临时场景。`Scene::onPostInit` 在编辑器构建会修改宿主 runtime；受管 GameObject 构造、组件启动及相机登记可能依赖当前场景，事后改指针无法撤销错误登记。
2. 现有 `exitPrefabMode(true)` 先 `setRootGameObject(sPrefabModeRoot)`，再 `T3D_ASSET_MGR.savePrefab`；**保存失败仍清空静态状态并卸载临时场景**，不恢复原 `currentScene`，也未传播卸载错误。`Scene::onUnload` 对根执行延迟销毁；缓存模板若与编辑树共用节点，保存成功也可能留下待销毁对象。
3. `Resource/T3DPrefab.cpp` 的 `instantiateUnlinked()` 不保留克隆映射；`Prefab::cloneProperties` 浅拷贝根和对象表。`PrefabManager::ensureCached` 不替换已存在的同 UUID 对象。无链接克隆、浅拷贝或另存一个同 UUID 对象都不是安全的模板发布方案。`createPrefab` 还可能让缓存根与原场景实例共享身份和对象，进入前必须识别并隔离。
4. `TinyEditor/ProjectManager::saveProject()` 依赖场景 dirty，先保存 runtime 再尝试退出 Prefab，并忽略退出错误。ED-22 必须同步改调用方：先识别活动文档，只调用对应保存入口，错误原样上报。不能以主场景已保存代替 Prefab 已保存。

## 2. 拟议契约与职责

保留 `PrefabUtility` 现有查询和兼容进出签名，新增独立保存及临时场景只读访问。下面是目标声明，并非已存在的完整 API。

```cpp
static TResult enterPrefabMode(Prefab *prefab);
static TResult savePrefabMode();
static TResult exitPrefabMode(bool save);
static bool isInPrefabMode();
static Prefab *getPrefabModePrefab();
static Scene *getPrefabModeScene(); // 借用，仅会话有效时可用
```

- 一次只允许一个会话：空闲 → 准备 → 编辑 → 保存或退出。进入中、保存中和退出中拒绝重入；不得自动丢弃上次会话。无会话保存报错，无会话退出幂等。`savePrefabMode()` 只保存源 Prefab，成功和失败都留在编辑态；`exitPrefabMode(true)` 兼容实现必须先调用它，失败立即返回，严禁清指针、卸载或切场景。`exitPrefabMode(false)` 不写资产，只在上层已保存或明确放弃后关闭。
- Core 会话强持有原 `currentScene`、主 `runtimeScene`、临时场景、编辑根和源资产，记录原挂载位置，维护引擎运行时映射。`EditorScene::mRuntimeScene` 是裸指针，不能承担保活职责。TinyEditor 会话保存纯数据基线、模板↔编辑身份表、源路径/版本与最后成功版本。只有完整进入才发布会话；只有完整退出才清除。
- TinyEditor `PrefabModeController` 在 ED-17 `EditorTaskManager` 排他任务中调用，ED-10 `EditorDocumentManager` 管主文档和 Prefab 各自的身份、修改版本、保存点与恢复记录；ED-02 分栈，ED-22 阶段 A 按文档切选集。ED-01 `ImShortcutManager` 统一命令守卫。主文档即使未命名或 dirty 也只挂起，不强制写盘。
- **跨层接缝（拟增）**：进入前由宿主提供会话级适配，包括挂载后 RT 绑定及校验、基于档案的 ED-09 写事务、主场景同步计划的准备/提交/回滚。§3–5 的快照采集、引用重写与跨步骤补偿在宿主执行；边界只传 Core 值数据、最终身份、操作结果和受限生命周期的回调，不传编辑器快照或事务类型。缺少适配时禁止进入写模式。可失败的挂载和实例验证须在释放临时树前完成，不得等 `exitPrefabMode` 返回后才发现主树无法使用。

## 3. `currentScene` 与 `runtimeScene` 的不变量

编辑器稳定态的 `T3D_SCENE_MGR.getCurrentScene()` 始终是 `EditorSceneImpl` 宿主；业务内容由宿主 `getRuntimeScene()` 指向。编辑主场景时指向 main，隔离时指向 temp。宿主 `getRuntimeRootTransform()` 下只有一个活动业务场景根，temp 的场景根下另挂一个可编辑模板根。`EditorSceneImpl::update` 遍历宿主树，`bindGameRenderTarget()` 从 current 取相机，单独改一个指针不够。

### 3.1 进入（主线程帧末）

1. 在任何创建、加载或 `init()` 前固化宿主、主场景和原挂载关系。验证工程和源版本、模板根、档案归属及临时场景名无缓存冲突；源加载也需隔离，不允许把模板对象登记进主场景。
2. 宿主先从模板快照建立 §4 的身份表并重写内部引用。Core 显式指定临时 Scene，按最终身份延迟初始化并挂载，禁止自动替换宿主 runtime、向旧 Scene 注册或提前触发用户回调。检查根、全部组件、相机表、映射及引用。不能先用会污染当前场景的普通克隆，再靠 `addGameObject` 补登记。失败撤回部分注册、释放临时缓存和队列，原树继续可用。
3. 宿主同步释放面板引用。主根 `removeFromParent()`，暂停主树更新、待启动队列和渲染；不卸载主 Scene。恢复 `setCurrentScene(host)`，宿主 `setRuntimeScene(temp)`，把 temp 场景根 `addChild` 到宿主业务根下，宿主重绑 Game RT 并校验相机。无相机显示空态，RT 未就绪不得提交空目标。失败逆序撤销并复挂主根。
4. 验证只剩一个业务根，发布会话与临时场景，通知编辑器切文档、切栈和重建选择。孤立编辑禁止移除唯一编辑根、把对象挂到其外部或在主场景执行命令。

### 3.2 返回与清理

1. 若要求保存，先完成 §4，任何失败立即留场。明确放弃只丢弃最后成功保存之后的编辑。按最后成功模板准备 §5 的主场景同步，未保存过则跳过；主场景版本变化、冲突或无法回滚时先阻断退出。
2. 固化临时恢复点，解除面板引用，解绑 temp 根，恢复 `setCurrentScene(savedHost)`、`savedHost->setRuntimeScene(main)` 与原主根位置；在不可重入窗口应用可撤销的同步计划，检查对象/相机、唯一挂根和 Game RT。任一步失败撤回主场景改动与挂载、复挂 temp 并恢复 UI。已成功写盘的版本仍有效，同步状态单独保留以便重试。
3. 确认主树可用后，明确调用 `T3D_SCENE_MGR.unloadScene(tempScene)`，**不能无参卸载**：Editor 分支无参版本卸载的是 current 的 runtime，此时会卸掉主场景。检查返回值，按组件先于 GameObject 的顺序完成对应延迟销毁，验证临时注册、相机、队列、资源键已移除。注销须匹配所属场景与实例，不能因同 order 或同 UUID 误删主树登记。
4. 卸载失败且临时树完整时回退；若已部分销毁，按恢复快照重建，不能复用失效指针。无法重建则冻结编辑并交 ED-10 恢复，禁止假报成功或卸载仍被引用的业务 DLL。成功才结束会话、恢复主文档及有效选集；卸载后通知错误单独报告，不反复执行已提交的同步。

## 4. `savePrefabMode()`：身份稳定且失败不丢现场

1. **双向身份表**。从源模板纯数据快照建立 `(对象种类, 模板 UUID) ↔ 编辑 UUID`，覆盖 GameObject、Transform 和每个组件。工作树使用独立编辑 UUID；保存时将存续对象映射回原模板 UUID，不按名称、下标或类型首项匹配。新增对象首次分配模板键后在会话内稳定，删除保留可供 Undo 复原的映射；重命名、重排、改父不换键。资产 UUID、`BasePrefabUUID` 与其他资产引用保持不变。
2. **离线候选**。只采集编辑根子树，排除 temp 场景根、宿主节点及编辑辅助对象；重建 `RootGameObjectUUID`、扁平表、组件归属和内部引用，子链使用 Transform UUID。根据引用语义重映射，不批量替换任意 UUID。拒绝重复键、越界引用、缺失类型或未支持的嵌套/Variant 合并。候选、源缓存、主场景实例和工作树不得共享可变节点或重复注册；无安全隔离实现时拒绝写回。
3. **预检和写入**。核验源 UUID、路径、版本和写权限；在替换旧模板前采集实例覆盖并预检 §5。通过 ED-09 档案事务暂存 `.tprefab`、验证可读与身份、保留匹配的 `.meta`，对映射、缓存与文件准备前像。禁止在保存前对活动模板直接 `setRootGameObject(editRoot)`，也不能让候选走自动入缓存路径。
4. **提交**。在可补偿窗口发布文件与独立的模板数据，保持原 `PrefabPtr` 身份和 UUID/路径索引一致，确认模板在卸载 temp 后仍可实例化。完成后更新成功基线、模板映射和待同步版本，ED-10 仅确认本次写出的 Prefab 版本；后续编辑仍 dirty，Undo 和选择保留。自动保存、Ctrl+S 与退出前保存共享此路径。
5. **失败**。反向恢复文件、映射、缓存与上一次成功基线，释放候选；保留会话、编辑树、当前改动、主树挂起关系和 UI，返回具体错误。补偿也失败时保留日志与恢复副本并锁定继续写入。不能清除覆盖、切到主场景或发出保存成功事件。

## 5. 模板结构与 Override 同步

- **以旧模板为基线**。对主场景中 `PrefabInstance::getSourcePrefabUUID()` 匹配的实例逐个捕获属性、层级、外部引用、显式 `Modifications` 与模板映射。`PrefabOverrideUtil::collectOverrides` 仅比较映射中的可写属性，可能跳过缺项，不能作为结构差异表；需单独记录本地新增、删除、移动及组件变化。首次写回前固定“主实例当前对应的旧模板”，多次保存合并到最新成功版本，不将中间版本差异误判成本地覆盖。
- **按稳定模板键做三方合并**。比较旧模板、新模板、实例本地修改。存续节点与组件保留实例 UUID 和外部连接；新增项每个实例分配独立身份，补齐引用；先建立新增父级和移动存续子项，再从叶到根删除，按最终顺序恢复兄弟和组件。保留本地新增与合法覆盖。被删目标仍有覆盖/外部依赖、双方改父冲突、类型不兼容或结构覆盖无法可靠表达时报告实例、模板键和路径，未解决前不得静默丢弃或局部提交。
- **重建后再应用**。更新无覆盖属性，以 `setTemplateToInstanceMap` 同步运行时映射和 `MappedTemplateUUIDs`/`MappedInstanceUUIDs`；检查双数组等长、唯一、归属和完整性，重开后调用 `rebuildRuntimeMapFromSerializedUUIDs()` 校验。按具体模板对象 UUID 与反射属性名重放 `Modifications`。`applyModifications` 可能部分成功，外围必须能回滚整个批次；不能把丢失键当成功。
- **同步和 Undo**。宿主通过 `EditorEditService` 将全部受影响实例组织为一次主文档编辑，Core 仅保障单次挂载、摘除和映射更新的一致性。隔离编辑在返回主场景前同步；单项 Apply 在主文档内复用候选、文件事务与同步，成功才清来源实例的对应覆盖，其他实例覆盖不动。Revert 只改实例及该条覆盖。实际可序列化变化由 ED-02 记录一笔主文档事务，ED-10 更新其 dirty；主场景 Undo 不跨文档回写模板。同步成功才发送 `kEvtPrefabInstanceChanged`，无变化不清原栈。

## 6. 验收

### 6.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 副本联调验证）

1. **自动化单测（`XXTests`）**：
   - 新增无头单测目标 `CorePrefabModeTests`（置于 `source/Tests/CorePrefabMode/`，链接 `T3DCoreEditor`），自动化覆盖 §6 第 1–4 项（`currentScene`/`runtimeScene` 唯一业务根不变量、进入/保存/卸载故障注入留场、双向模板身份稳定、三方合并与双数组往返校验）；同步回归双变体 Core 生命周期与 Undo 单测：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target CoreObjectLifecycleTests CoreEditorObjectLifecycleTests CorePrefabModeTests EditorUndoRedoTests
     .\source\bin\Windows\Debug\CoreObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\CoreEditorObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\CorePrefabModeTests.exe
     .\source\bin\Windows\Debug\EditorUndoRedoTests.exe
     ```
2. **`D:\private\TestProj` 副本编辑器联调验证**：
   - 复制 `D:\private\TestProj` 为 `D:\private\TestProj_Verify`，启动编辑器创建 1 个 `.tprefab` 与 2 个带不同覆盖的实例，联调 `enterPrefabMode` / `savePrefabMode` / `exitPrefabMode` 与 `ProjectManager::saveProject()` 脏状态路由：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj_Verify -o
     ```

### 6.2 验收场景清单

1. 主场景未命名、含历史和选集时反复进入/返回；注入临时创建、克隆、登记、挂根、RT、卸载失败，检查 `currentScene`、`runtimeScene`、唯一业务根、相机与缓存，无串场和双重更新。
2. 手动保存、自动保存、`exitPrefabMode(true)` 分别注入只读、写满、外部改动、缓存发布失败。失败仍能继续编辑并重试，原资产与主场景不变；保存成功不退出，退出后源模板可再次实例化。
3. 两个实例分别覆盖不同字段，新增/删除组件、改父、重排、同名节点重命名，连续保存再放弃最后未保存改动。验证旧键与存续实例 UUID 不变、双数组和覆盖重开可复原、冲突整批回退、Undo 不跨文档。
4. 检查 `ProjectManager::saveProject()` 对场景 clean 但 Prefab dirty、反向组合和保存失败均正确路由；工程关闭取消不销毁会话。Editor/Runtime 双构建、已有 Prefab 读写与实例化回归通过后再开放 ED-22 阶段 B。
