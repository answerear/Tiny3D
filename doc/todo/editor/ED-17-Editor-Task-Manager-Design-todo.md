# ED-17 设计与实现计划：编辑器任务、互斥与取消

> **目标**：统一编辑器任务的受理、进度、取消、提交与退出收尾。业务模块决定做什么、如何校验与回滚；`EditorTaskManager` 决定何时允许执行和在哪个线程执行。不是第二套命令系统或通用引擎线程池。

## 1. 现状与接入边界

`CppBuildSystem.cpp:767-832` 已有 `buildAsync`、线程和轮询；`PlayModeController.cpp` 在构建后和模式切换时投递 `postFrameEndTask`。`isBuildInFlight()` 不能描述导入、Undo、文档保存、插件替换或工程关闭之间的冲突。现有 Windows `CreateProcessA` 和 POSIX `popen` 处理路径按 [ED-00 §5.2](../platform/Platform-Desktop-Shell-And-FileDialog-Interface-Design-todo.md) 迁移。

拟新增 `source/Editor/TinyEditor/Tasks/EditorTaskManager.{h,cpp}`、`EditorTaskTypes.h`、`EditorProcessTask.{h,cpp}`。管理器继承 `Allocator` 与 `Singleton<EditorTaskManager>`，普通成员保存队列、票据和执行器。`EditorApp::startup()` 在业务提交任务之前创建；`shutdown()` 在场景、插件、日志和 Platform 释放前完成停止与回收。任何工具运行都使用 Platform，编辑器没有 OS 分支。

## 2. 公开契约（拟新增）

```cpp
TaskAdmission check(const TaskSpec &spec) const;
TaskAdmission submit(TaskSpec spec);
bool requestCancel(TaskID id);
TaskSnapshot snapshot(TaskID id) const;
void pumpMainThread();
void beginDrain(ProjectEpoch epoch);
bool isDrained(ProjectEpoch epoch) const;
```

- `TaskSpec`：种类、请求者、优先级、读写集合、排队策略、截止时间、取消策略、输入快照、主线程准备/校验/提交/补偿处理。纯主线程事务不必创建工作线程。任务只引用宿主拥有的处理器；插件不能注册会越过本次 DLL 生命周期的闭包。
- `TaskAdmission`：拒绝及原因、合并到已有票据，或受理并返回新票据。ED-01 `canExecute` 用无副作用 `check` 预查，`execute` 调业务入口重新 `submit`，检查与占用须由同一主线程串行裁决。受理不等于任务成功。
- `TaskTicket`：单调任务 ID、ED-10 工程代次、可选文档 ID、实例代次与 revision、插件代次、业务请求序号。场景回放另带 ED-02 历史游标和状态，发布另带构建配置及输入版本。不得只比较文件名或工程路径。
- `TaskSnapshot`：稳定任务名、阶段、已完成/总量（未知时显示不定进度）、当前项、是否可取消、日志关联 ID。工作线程只提交值消息；主线程在 `EditorApp::engineUpdate()` 的固定位置消费，窗口关闭或折叠不影响回收。
- `TaskResult`：任务 ID、终态、实际 `TResult`、失败阶段、可选工具退出码、诊断和已提交产物。每张票据只能发布一次终态；失效会话只做清理与诊断，不调用已销毁请求者，不修改新 UI。

## 3. 执行阶段与线程边界

1. **准备**：主线程收集对话框结果、文档守卫和快照；有交互需求先返回等待用户的业务状态，不占写锁等弹窗。任务依赖用前驱票据表达，依赖失败不启动后续阶段。禁止在持有工程独占权时再等待同工程 Save 子任务。
2. **排队**：一次申请完整的读写集合；不满足时按声明排队、合并或拒绝，不持有部分资源等待升级。普通任务同优先级按提交顺序，写者等待时不继续放入相冲突的新读者。队列有上限，溢出显式拒绝；搜索和监控可按键只保留最新版本。
3. **执行**：工作线程只做不可变值的过滤、文件读取、暂存写入和工具调用，不访问活动 Scene、RTTR、资源缓存、ImGui 或面板指针。工具工作区按票据隔离。未知工作量不虚报 100%；进度可合并，终态不可丢。
4. **待提交**：后台完成不等于发布。`pumpMainThread()` 过滤过期结果，主线程复核取消、身份、输入指纹、版本与模式。涉及图、插件、资源或资产树的变化统一经 `T3D_AGENT.postFrameEndTask` 串行提交；该回调只捕获值票据和宿主弱生命周期标记，执行时再次核验。一个业务事务只投递一次，不在各子操作重复排帧末任务。
5. **提交或回滚**：进入不可中断区前为最后取消点。提交期间不允许再次进入同域写操作；失败由所有者按逆序补偿，补偿失败冻结受影响文档并交 ED-10 恢复。涉及 GPU 的替换仍须满足 Core 渲染安全点，不能把帧末等同于 GPU 完成。
6. **结束**：完成清理、按票据释放自身占用、记录终态，再在主线程通知有效订阅者。通知可以提交后续任务，不得在锁内执行回调。清理旧请求时不能清除新任务的忙状态。

## 4. 互斥和业务适配

以工程为根，子域包括文档、资产 UUID、规范目录树、工具工作目录、插件和输出目录。读读共享，重叠范围有写则互斥；目录与其后代视为重叠。不存在的目标按规范化父目录与目标名保留。首版无法确定完整写集合时使用较粗的工程写许可。

- **ED-02/08**：同一文档最多一笔在途写入，重复 Undo/Redo 忙时拒绝。纯属性同步事务也需许可。多根粘贴共用一张票据，不把每个根拆开提交。
- **ED-11/09/18/19**：保存、重命名、删除、重导按文档和产物组排他；`.meta`、清单、目录后代和映射同属提交范围。监控在成功后合并为一次刷新，失败重建实际状态。相同源和版本的重导可以合并，不同选项必须重新规划。
- **ED-13/22**：进入/退出 Play、场景或 Prefab 切换、插件替换对活动图排他。先经 ED-10 保存并确认身份，再获取排他许可；模式稳定后释放切换许可，长期编辑限制由模式本身表达。替换 DLL 前取消并排空会执行旧类型代码的任务。
- **ED-20**：先解决脏文档，再冻结构建输入版本；Runtime 编译与编辑器编译若共享工作目录则串行。发布期间禁止改写输入集或同一输出，外部变化使快照失效。导出到隔离目录，验证后才替换成品；`Process::startDetached` 启动的 Player 不属于可取消子进程。
- **ED-24/23/10**：只读分析、查询和定时恢复可并行消费已复制的值。恢复快照不与正在提交的修改混读；后台过期时丢弃结果，不能覆盖最新一代。

## 5. 工具、取消和退出

一个工作线程持有一个受控 `Process`。用 `ProcessStartInfo{exePath, args, workingDir, ...}` 独立传参并启用两路捕获。调用 `start(info)` 后短时 `wait`，调用 `takeOutput()` 增量取走两路文本，标注工具、阶段、票据和截断标记送 ED-07。`T3D_ERR_TIMEOUT` 仅表示本次等待未完成；任务总截止时间与单次轮询超时分开。等待成功后取尾部输出和 `getExitCode()`；退出码为零仍要验证产物。不得在 UI 线程阻塞读管道。

- 排队取消直接撤出；运行取消只设令牌，由拥有进程的线程执行 `terminate`、确认回收并处理尾部输出。启动失败、等待失败、非零退出、用户取消、总超时、产物校验失败分别记录。终止失败不得直接销毁监督对象或宣称退出已完成。
- 提交前取消删除本票据暂存内容，不删用户文件。提交开始后禁用 Cancel，等待提交或回滚结束。批量导入仅取消未提交组，已成功的组按 ED-19 清单保留。
- 切工程/退出：先让 ED-10 收集决策并完成必要保存；进入 `beginDrain` 后拒绝新普通请求，取消可取消任务并继续泵主线程和帧末回调。先释放后台持有物并核对 `isDrained`，再撤订阅、使会话失效、销毁业务模块。若取消关闭，恢复接单并重新验证旧文档，不重放已取消任务。不得在主线程 `join` 一个仍等待主线程提交的工作线程。
- 迁移 `CppBuildSystem` 时先把现有 `buildAsync/pollBuildState` 包成单一受管任务，禁止同一构建再启动一条线程；最终抽出同步工作步骤，由任务执行器统一运行。`PlayModeController` 保留模式决策，`isBuildInFlight()` 改为票据状态投影。避免新旧两条完成路径重复加载 DLL。

## 6. 验收

### 6.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 副本实机验证）

1. **自动化单测（`XXTests`）**：
   - 新增无头单测目标 `EditorTaskManagerTests`（置于 `source/Tests/EditorTaskManager/`），以假工具进程与可控并发任务覆盖 §6 第 1–5 项（带中文/空格/空参数工具并发输出防管道死锁、互斥/拒绝/合并规则、四时点取消、过期帧末回调拦截及 `beginDrain` 退出排空），并同步回归 `PlatformDesktopTests`（见 ED-00）与 `EditorUndoRedoTests`：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target EditorTaskManagerTests EditorUndoRedoTests PlatformDesktopTests
     .\source\bin\Windows\Debug\EditorTaskManagerTests.exe
     .\source\bin\Windows\Debug\EditorUndoRedoTests.exe
     .\source\bin\Windows\Debug\PlatformDesktopTests.exe
     ```
2. **`D:\private\TestProj` 实机交互验证（涉及 C++ 构建、目录操作与退出排空，建议用副本）**：
   - 复制 `D:\private\TestProj` 为 `D:\private\TestProj_Verify` 后启动编辑器，利用其内置完整 C++ 业务插件（`Assets/Source/`）实测双击 `Assets -> Compile C++`、构建中执行 Undo/重命名/关闭工程的互斥与取消行为：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj_Verify -o
     ```

### 6.2 验收场景清单

1. 带中文、空格、空参数的工具同时输出大量 stdout/stderr，不阻塞主循环；退出码非零或缺产物不会发布。
2. 双击构建、重复 Undo、重导期间重命名父目录、发布时修改源资产，分别验证拒绝、合并或失效规则及具体原因。
3. 在排队、运行、待提交、提交中四个时点取消，确认终态唯一、无残留子进程或锁，已提交组不被删除。
4. 帧末任务投递后切换文档、重开同路径工程或关闭窗口；旧任务不得动新场景、清新忙状态或回调旧 DLL。
5. 退出时模拟工作线程等待、回滚失败和持续输出。UI 可继续处理进度；无法安全回收时提示并保留现场，不卸载仍被使用的模块。
