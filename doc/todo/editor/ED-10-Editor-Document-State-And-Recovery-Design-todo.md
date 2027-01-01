# ED-10 设计与实现计划：编辑文档状态、保存守卫与恢复

> **定位**：阶段 A 提供身份、状态和保存协议；后续接入实际文档适配器。ED-01 负责命令，ED-02 负责历史，ED-17 负责任务。本文不另设命令、撤销或调度系统。

## 1. 为什么不能只维护场景脏标记

`ProjectManager.cpp:747-782` 的 `saveProject()` 以场景是否修改为条件，保存 runtime 后还可能调用 `exitPrefabMode(true)`，没有独立处理 Prefab 保存结果。`PlayModeController.cpp:320-357` 通过此路径保存并按 UUID 重载。单个布尔值无法表达「主场景挂起且有修改，Prefab 保存失败，另有材质草稿」。

拟新增 `source/Editor/TinyEditor/Documents/EditorDocumentManager.{h,cpp}`、`EditorDocumentTypes.h`、`DocumentRecoveryStore.{h,cpp}`。`EditorDocumentManager : public Allocator, public Singleton<EditorDocumentManager>` 由 `EditorApp::startup()` 在面板接入前创建，退出时在任务收尾、文档释放后销毁。状态是主线程普通成员，不把当前文档存在静态全局变量中。

## 2. 身份、版本和脏状态

- **工程代次**：每次工程会话唯一，即使路径相同也不能复用。由本文维护，ED-17 只捕获、校验。关闭尝试时先阻止新修改，不因用户取消而丢掉原会话。
- **文档键**：`{projectEpoch, documentID}`。未命名文档也分配 ID；文档重建或重新挂载递增 `instanceEpoch`。保存目标另记 `{kind, assetUUID?, relativePath?, diskRevision}`，路径不是身份。相同资产重复打开复用同一文档。工程设置按工程和类型唯一。`StartupSceneUUID` 不代表当前场景。
- **版本**：`revision` 是每次已提交内容变化递增的序号，Undo/Redo 也递增，用于拒绝旧任务。另记 ED-02 历史 `stateID`、非历史写入代次、最近实际落盘的状态及文件指纹。不能把递增序号或栈长度当作内容相等依据。
- **dirty**：未命名、无持久保存点、历史未回到保存状态、非历史代次不同、恢复副本尚未保存时为真。纯选中、视角、Inspector 折叠及动画预览不计入。冲突、正在保存、挂起、只读和恢复失败是独立状态；即使内容干净，有冲突也不能直接覆盖。`isSceneModified()`、标题 `*`、`kEvtModifyScene` 是投影，不能反向清除其他文档。
- **上下文**：活动编辑图只有一个（场景或 Prefab），资产/设置可保留多个草稿。ED-22 负责选择；浏览 Project 不自动切换保存目标。面板取得编辑焦点时显式声明目标，主菜单展开时冻结原目标。失效时拒绝，不退回另一个文档。主场景进入 Prefab 时保留独立历史、选择和视口。

### 2.1 拟新增接口及职责

以下为接口草案，类型定义归 `EditorDocumentTypes.h`。`DocumentToken` 包含文档键、实例代次和版本；禁止跨帧保留文档记录地址。

```cpp
DocumentToken capture(DocumentID id) const;
bool isCurrent(const DocumentToken &token) const;
void reportEdit(DocumentID id, const ContentState &state);
SaveRequest requestSave(const DocumentToken &token, SaveIntent intent);
GuardRequest guardTransition(const TransitionPlan &plan);
void onSaveCompleted(const SaveReceipt &receipt);
```

`requestSave` / `guardTransition` 返回拒绝原因或请求票据；调用方只在收到同一票据的成功回执后继续。每种文档适配器实现 `validate`、`captureSnapshot`、`stageSave`、`commit`、`rollback`、`restore`。涉及 Core、RTTR、缓存及 UI 的阶段只能在主线程执行，工作线程仅接收不可变值。所有文档接入同一保存入口，不允许菜单和快捷键各写一次文件。

## 3. 保存目标与提交

1. **File → Save / Ctrl+S**（`ID_MENU_ITEM_SAVE`）：保存当前明确编辑目标。隔离模式固定保存 Prefab，不退出、不保存挂起主场景；其他草稿只通过各自的显式保存入口处理。非隔离时场景未命名转 ED-11 Save As；资产/设置编辑器有明确活动草稿时走自己的适配器，显示具体目标。只读预览不隐式保存别的文档。输入框穿透保存前先让活动编辑控件完成校验并结束当前连续编辑，不能写入尚未提交的半个值。
2. **Save As**（`ID_MENU_ITEM_SAVE_AS`）：首期仅场景。相同路径及身份为 Save；新路径按 ED-11 建新资产 UUID、文档身份和历史基线；已存在的其他目标拒绝。失败不变更原身份。
3. **Save Project**（`ID_MENU_ITEM_SAVE_PROJECT`）：仅 ED-20 工程设置及派生配置，不等于保存场景或 Save All。ED-18 材质、纹理导入参数分别按资产适配器处理，需要 Reimport 的变更须明确确认，不得暗中触发覆盖。
4. **Save All**（拟增 `ID_MENU_ITEM_SAVE_ALL`，默认无键位）：列出将写出的文档与只读、冲突、未命名项。先收集路径和确认，再按依赖排序保存；例如先资产、再引用它的场景、最后工程设置。挂起主场景不能直接写临时 runtime，需要同步 Prefab 后退出隔离才能保存的项应明确阻塞或征得同意后退出。每项独立提交，失败停止并列出已成功和剩余项，不承诺跨文档原子回滚。

按 ED-01 方式 A，上述四个菜单 ID 分别关联 `ID_CMD_FILE_SAVE`、`ID_CMD_FILE_SAVE_AS`、`ID_CMD_FILE_SAVE_PROJECT`、`ID_CMD_FILE_SAVE_ALL`。前两项与 ED-11 共用，第三项与 ED-20 共用；切换编辑目标只改变 Save 的业务路由，不更换 `File.Save` 或重复注册。

在 `UIEditorWidgetID.h` 增加 Save All 控件 ID，在 `EditorCommandID.h` 声明命令 ID，以 `File.SaveAll` 注册一次，并更新 `UIMainWindow`、`Language.h` 和语言资源。仅在存在待保存文档且没有全局阻塞时启用。Play、模式切换和恢复失败时禁止从任一入口写回运行时内容；编辑器自身的恢复副本不替代正常保存。

### 3.1 单文档保存事务

1. 重新验证目标、工程、模式、保存权限、版本和 ED-17 写许可；同版本重复保存合并，处于结构修改中时等待或拒绝。取本次内容快照、历史状态和磁盘基线。
2. 委托 ED-11/09/18/20/22 在非监控暂存区写入、回读并验证类型、UUID、依赖和伴生文件。提交前再次比对磁盘版本与票据；有变化则放弃候选，进入冲突处理。主线程帧末发布，写入多文件按 ED-09 事务日志和备份恢复。文件替换、路径操作只使用 Platform 接口；不假定多个文件可一次原子替换。
3. 只有适配器确认文件、映射和必要的内存状态一致后，才发布 `SaveReceipt{ticket, token, savedState, newDiskRevision, result}`。同一文档保存期间又有编辑时，若尚未提交则取消旧候选；已落盘的旧版本只更新其真实磁盘基线，不清当前 dirty、不继续关闭。已过期工程/实例回执不得改新会话。失败、放弃和取消均不调用 `markClean()`。

## 4. 统一守卫与外部冲突

- New/Open/Recent、双击场景、退出 Prefab、关闭/切工程、窗口关闭和菜单 Exit 使用同一 `TransitionPlan`。先结束预览，列出所有受影响文档及在途任务，按文档选择 Save / Don't Save / Cancel。只允许一个活动守卫；重复请求不叠框也不重复执行。`EditorApp::exitApp()` 不得在异步保存受理时提前设退出标志。
- **Don't Save** 仅授权本次成功切换时丢弃，不立刻清脏、删历史或释放对象。任一取消、目标无效、保存失败或新编辑出现，阻止原操作；已成功写盘项保持实际保存状态。Prefab 退出同步可能重新弄脏主场景，须在最终关闭前复核。工程切换还须通过 ED-21 Ready 握手。
- **Play、插件替换、发布** 依赖可读的最新磁盘版本，受影响文档只能保存或取消。进入前固定编辑场景 UUID 和回退点，退出按 ED-11 还原，不能从运行时写回。失败冻结受影响文档并提供恢复，不切到启动场景掩盖错误。
- **外部变化**：ED-11 按事务 ID、目标及预期指纹合并自身写入；不能用时间窗口吞掉真实外部修改。干净资产可按重载协议更新；场景/Prefab 需显式确认。脏文档展示磁盘与本地版本，可保留草稿、导出恢复副本或确认丢弃并重读。外部删除/重命名先按 UUID 重定位，无法确认时禁止覆盖同名新文件。冲突未解阻止依赖操作。

## 5. 自动恢复与失败处理

区分三种保存：普通保存写正式资产；ED-22 Auto Save 是用户明确开启的正式 Prefab 保存；**定时恢复快照永不写正式资产、更新保存点或触发 MetaFS 监控**。

- **内存回退点**：切换和热更前必需，含纯数据对象图、资产身份、历史游标与保存点、选集、锁定对象和视口。由 [ED-02 的 `EditorObjectSnapshot`](ED-02-Editor-Undo-Redo-System-Design-todo.md) 捕获并预检 `PreserveIds` 恢复计划，失败则禁止破坏性卸载。旧实例注销后才通过 [Core 受控初始化与挂载](../core/Core-Editor-Object-Lifecycle-todo.md) 恢复原身份。重建不追加 Undo 记录；核对恢复结果后才恢复历史边界与选集。
- **崩溃恢复**：建议默认每 2 分钟对变更过的稳定编辑态文档制作快照，经 ED-17 写入 `<Project>/Library/EditorRecovery/<session>/<documentID>/`，排除 Assets、发布和导入扫描。临时文件写完校验再发布清单，保留最近两份有效版本；空间不足或不可写时保留旧版并明确提示。Play、动画预览、未结束事务或正在切换时推迟。
- 清单包含格式版本、工程标识、文档类型与原 UUID/路径、基线指纹、内容版本、依赖的类型版本、时间及完整性校验。禁止存放裸指针、动态库类型句柄或回调。只允许读写本工程恢复目录，不信任清单中的绝对输出路径。
- 下次启动先处理未完成文件事务，再列出有效恢复项。用户可预览、恢复为脏的独立副本、保留稍后处理或明确丢弃。先校验依赖和冲突；跨进程不恢复执行中的事务或旧 DLL 历史，副本建立新历史且无保存点。损坏回退上一份，不自动覆盖原文件。正常保存或确认放弃且切换成功后才清理相应版本。

## 6. 分步验收

### 6.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 副本实机验证）

1. **自动化单测（`XXTests`）**：
   - 阶段 A 继续在 `EditorUndoRedoTests` 中验证多文档身份、保存点、旧会话回执失效与 dirty 投影；接入崩溃恢复与外部冲突后新增 `EditorDocumentRecoveryTests`（置于 `source/Tests/EditorDocumentRecovery/`），覆盖 `DocumentRecoveryStore` 定时快照、半写损坏回退上一版本、多文档 `TransitionPlan` 与 `Save All` 部分失败处理：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target EditorUndoRedoTests EditorDocumentRecoveryTests
     .\source\bin\Windows\Debug\EditorUndoRedoTests.exe
     .\source\bin\Windows\Debug\EditorDocumentRecoveryTests.exe
     ```
2. **`D:\private\TestProj` 实机交互验证（涉及保存/冲突/异常退出恢复，使用副本）**：
   - 复制 `D:\private\TestProj` 为 `D:\private\TestProj_Verify` 后启动编辑器，实测主场景 + Prefab / 材质多文档脏状态、`File -> Save / Save All / Save Project`、外部覆盖冲突提示以及模拟异常终止后重启从 `<Project>/Library/EditorRecovery/` 恢复：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj_Verify -o
     ```

### 6.2 分步验收清单

1. **阶段 A**：两个文档各有独立版本和保存点；Undo 回到保存点后仅对应文档清脏；未命名空场景仍为 `Untitled*`。旧会话同路径回执无效。
2. **接入 ED-11/22**：主场景脏时进入 Prefab，连续 Ctrl+S 不退出；模拟磁盘写失败保留临时图。关闭时第二个文档取消，两个工作副本都可继续编辑。
3. **接入 ED-18/20**：材质与场景都脏时 Save 只写目标，Save Project 只写设置。Save All 中途失败列明部分成功，重试不重复覆盖。
4. **冲突与恢复**：保存期间外部替换、加载损坏场景、插件不兼容、快照写到一半中断均不丢原文件；重启只提供可验证版本，恢复不改变启动场景。
