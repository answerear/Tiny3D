# ED-07 设计与实现计划：Console 日志面板（`UIConsoleWindow`）

> **对应任务**：`ED-07`（深化旧草案 `doc/todo/T5-2-Editor-Console-Window-Plan-todo.md`）  
> **覆盖缺失菜单/窗口能力**：
> - `Window -> Panels -> Console`（`ID_MENU_ITEM_CONSOLE_WINDOW`：菜单开关已存在，但面板内容完全为空壳，需补齐完整实时日志面板）  
> **涉及模块**：`source/Log/`（轻量线程安全 Sink 扩展）、`source/Editor/TinyEditor/`  
> **协同**：ED-01 统一菜单命令；ED-00 提供外部打开能力；ED-17 `EditorTaskManager` 协调后台任务退出，不接管日志队列。
>
> **文档状态**：待实施

---

## 1. 现状分析与源码核验

1. **窗口空壳现状**：
   - `source/Editor/TinyEditor/UIMainWindow.cpp:128-134` 已实例化 `UIConsoleWindow` 并接入 Docking 布局与 `Window -> Panels -> Console` 菜单；
   - `source/Editor/TinyEditor/UIConsoleWindow.h/.cpp` 仅有一个空的 `void UIConsoleWindow::onGUI() {}`。
2. **`T3DLog` 模块机制核验**（`source/Log/Include/T3DLogger.h`）：
   - `Logger` 继承 `Allocator` + `Singleton<Logger>`（`T3D_LOGGER`）；
   - 日志级别枚举为 `E_LEVEL_OFF`、`E_LEVEL_FATAL`、`E_LEVEL_CRITICAL`、`E_LEVEL_ERROR`、`E_LEVEL_WARNING`、`E_LEVEL_INFO`、`E_LEVEL_DEBUG`；
   - `T3DLogger.cpp:324-369` 中 `trace` 先按 `mIsForced` / `mStrategy.eLevel` 过滤，再 `vsnprintf` 到 2048 字节栈缓冲，取短文件名、构造 `LogItem`，可选打印控制台，再持 `mCSItemCache` 入异步刷盘链表。新面板接收通过过滤的日志，不绕过阈值，不承诺无截断、与文件逐行一致或回放注册前日志。
   - `CppBuildSystem`、主线程及 RHI 等可并发产生日志。构建失败可能是一次 `EDITOR_LOG_ERROR` 输出多行汇总，不是逐行编译器流；`filename` 是日志调用点，不保证是诊断涉及的源码或绝对路径。
3. **窗口与命令**：`UIDockingWindow::onGUIBegin()` 在 `Begin` 返回 false 时跳过内容；面板隐藏或标签未激活时不能依赖 `onGUI()` 排空日志。`ID_MENU_ITEM_CONSOLE_WINDOW` 显式关联 `ID_CMD_WINDOW_CONSOLE`，复用 ED-21 的全局面板显隐命令，按 ED-01 调用 `canExecute/execute`；勾选读取实际可见状态，不二次注册、不重复切换。

---

## 2. 跨模块接口设计：`Logger` 线程安全 Sink（`source/Log/`）

> 以下为拟新增契约。`source/Log/` 不依赖编辑器；编辑器提供独立 `ConsoleSink`，既不是窗口本身，也不捕获窗口、ImGui 上下文或应用裸指针。

### 2.1 新增结构与方法（`source/Log/Include/T3DLogger.h`）

- 在 `Logger` 内定义 `LogEntryView`：`Level`、tag、格式化正文、原始路径参数、短文件名、行号、线程标识、时间戳和单调递增 `uint64_t seqId`。字符串仅在同步调用期间借用；不得持有格式化栈缓冲、`LogItem*` 或调用方的字符串指针。
- `addSink(std::shared_ptr<ILogSink>) -> SinkToken` 注册一次，`removeSink(token)` 幂等。注册表与派发快照均持有订阅槽的强引用，槽持有 Sink；失效令牌不能注销后来注册的槽。`ILogSink::onLog(const LogEntryView&)` 仅向独立共享状态写入值副本。
- 提供读取已分配最大序号的接口，读取和发号与派发快照取自同一同步域，用于 Clear。序号定义接收顺序，不代表异步刷盘顺序。

### 2.2 并发与防死锁红线（极关键）

1. `trace` 在过滤、格式化后、进入 `mCSItemCache` 前派发，不依赖 `mIsOutputConsole`。在独立 `mCSSinks` 下发号并取强引用快照，释放锁后再调用；不在注册表锁内析构最后一个引用。只复制 `(cb, void* userData)` 再解锁不安全：另一线程可在回调开始前注销并析构目标，造成在途回调 UAF。
2. 槽有关闭标志和在途计数。进入回调前在槽锁下检查开放并取得在途租约，离锁调用，RAII 归还并通知等待者。注销先禁入并移出注册表，不持注册表锁、槽锁或队列锁等待回调；回调内自注销只禁入、移除，不等待自己。需要销毁模块时由拥有者在回调外 `drain` 等待在途归零并让快照释放。禁止 Sink 回写日志，派发加线程局部重入保护；递归日志仅跳过 Sink，不破坏原输出。
3. `EditorApp` 在引擎日志可用后、工程加载前建立模型并订阅一次，面板只访问主线程模型。关窗仅隐藏；正常 `shutdown()` 在 `mMainWindow->destroy()` 前、启动失败的 `go()` 清理路径在销毁引擎前，都要执行同一幂等关闭流程：队列锁下置 `closed` → 解锁注销并排空在途 → 丢弃剩余批次、释放订阅及模型。已取快照者不得再入队。后台任务由各拥有者及 ED-17 收尾，日志生产线程及快照退出后才能销毁 Logger 或卸载回调代码；不把刷盘线程池的 `shutdown()` 当作注销屏障。

---

## 3. `UIConsoleWindow` 架构与核心功能设计

文件：`source/Editor/TinyEditor/UIConsoleWindow.h` & `.cpp`

### 3.1 数据结构（有界接收队列 + 主线程历史）

```cpp
struct ConsoleLogEntry
{
    uint64_t       seqId       {0};
    Logger::Level  level       {Logger::E_LEVEL_INFO};
    String         tag         {};
    String         message     {};
    String         filepath    {};   ///< 原始调用点，打开前检查
    String         filename    {};
    int32_t        line        {0};
    String         timeStr     {};   ///< "HH:MM:SS.mmm"
    uint64_t       threadId    {0};
    uint64_t       collapseKey {0};  ///< hash(level, tag, message, filepath, line)
};

struct CollapsedGroup
{
    uint64_t latestSeqId {0};       ///< 不保留环形缓冲中会复用的地址或下标
    uint32_t count            {1};
};
```

#### 线程隔离与过载
- 生产者只复制有长度上限的字段和原始时间戳，短锁内复查 `closed` 与清空水位后入队，不调用 ImGui、不阻塞等容量。待处理队列同时限制条数和字节数（建议 4096 条 / 8 MiB），超限淘汰旧记录，单条过大则截断并标识；单独累计丢弃数并在面板提示，不再写日志。应用后台暂停更新时仍有界。
- `EditorApp::engineUpdate()` 每帧独立于窗口显隐，在窗口更新前取有限批次（如最多 512 条），解锁后在主线程格式化时间、按序号合并迟到记录。限制本地批次和历史（默认 10000 条，另限字节），禁止再挂无界待绘制队列。面板关闭、折叠、非活动标签都继续消费；渲染只读模型。
- 淘汰、清空、迟到插入后同步修正折叠索引、可见行、选中序号与详情；折叠先按哈希分桶再比完整键。三类计数按保留的原始记录统计，不随折叠和过滤变化；`FATAL / CRITICAL / ERROR` 归 Error，`INFO / DEBUG` 归 Info。

### 3.2 界面布局与功能明细（对齐 Unity Console）

#### 1) 顶部工具栏（Toolbar）
- **`Clear`**：主线程读取 Logger 已发号上界 `S` 作为线性化点；在队列锁下提高 `clearedThrough` 到 `S`，移除 `seqId <= S` 的待处理项并重置过载统计。主线程历史、已取出的本地批次及以后到达的在途回调一律过滤 `<= S`，保留 `> S`；重建折叠、可见行和计数，清掉过期选择与详情。不得清空整个交换队列误删新日志。
- **`Collapse`**（Toggle 按钮）：开启时按 `collapseKey` 合并完全相同的日志，在行右侧显示圆角数字徽标（如 `[99+]` 或 `[42]`）；
- **`Clear on Play`**（默认开启）：在 `PlayModeController::doPlay()` 通过构建、加载和保存检查，实际 `enterPlayMode()` 后、`awakeRuntimeBehaviours()` 前同步通知模型执行同一屏障；需新增通知，不能在 `play()` 请求或构建失败时清空，也不能延迟到下一次绘制才取水位。
- **`Auto Scroll`**（Toggle 按钮，默认开启）：有新日志且原本在底部时自动滚至最新一条；用户向上滚轮查看历史时自动暂停跟随，拉回底部自动恢复；
- **搜索框（`ImGuiTextFilter`）**：支持实时按 `message`、`tag`、`filename` 模糊过滤（支持 `-exclude` 语法，ImGui 原生支持）；
- **右侧等级过滤按钮（带实时计数与语义色图标）**：
  - `[Info (N)]`（灰白色，涵盖 `INFO` 和 `DEBUG`）
  - `[Warning (M)]`（琥珀黄 `#E6B800`）
  - `[Error (K)]`（警示红 `#E05252`，涵盖 `ERROR` / `CRITICAL` / `FATAL`）

#### 2) 中部虚拟化滚动日志列表（Log List）
- 使用 `ImGui::BeginChild("##ConsoleList", ImVec2(0, listHeight), ...)` 配合 **`ImGuiListClipper`**：
  - 使用等高摘要行，只绘制可见范围；多行正文放入详情区；
- 每行展示：`[图标] [HH:MM:SS] [Tag] 第一行摘要` +（Collapse 模式右侧徽标 `count`）；
- **交互**：
  - 单击：选中该行，底部详情区实时展示完整多行正文；
  - 双击打开可解析且存在的源文件。`ExternalIDELauncher` 目前只公开 `openSolution` 等接口，需与 ED-09 共用新增的文件/行号打开入口；不支持行号时经 ED-00 按文件打开，路径缺失时禁用并说明；
  - 右键日志行弹出菜单：`Copy Message`、`Copy Full Entry`、`Open Source File`、`Filter by Tag "<tag>"` 分别关联 `ID_CMD_CONSOLE_COPY_MESSAGE`、`ID_CMD_CONSOLE_COPY_ENTRY`、`ID_CMD_CONSOLE_OPEN_SOURCE`、`ID_CMD_CONSOLE_FILTER_TAG`。与工具栏 `ID_CMD_CONSOLE_CLEAR` 一样注册在 `ID_CONSOLE_WINDOW`。打开菜单时捕获日志序号，记录被清除或淘汰后拒绝旧请求。

#### 3) 可拖拽分栏 + 底部详情区（Detail Pane）
- 在列表区与详情区之间放置 4px 高的 `InvisibleButton("##Splitter")` 支持上下拖拽调整详情区高度；
- 详情区展示：
  - 头部元数据：`Level | Tag | Time | filename(line)` + `[Copy]` + `[Open File]` 按钮；
  - 正文：`ImGui::InputTextMultiline(..., ImGuiInputTextFlags_ReadOnly)`，支持鼠标划选复制任意子串与长日志滚动查看。

### 3.3 与 `UIMainWindow` 底部状态栏联动（可选加分项）
- 在编辑器最底部留 1 条轻量 Status Bar（或于 Console 标签页提示最新一条 Warning/Error 摘要），点击直接聚焦并展开 `Console` 面板，极大提升 C++ 编译报错时的排障效率。

---

## 4. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Log/Include/T3DLogger.h` & `Source/T3DLogger.cpp` | 修改 | 共享订阅槽、序号、水位、锁外派发、安全注销和在途排空 |
| `source/Editor/TinyEditor/ConsoleSink`、`ConsoleModel`、`EditorApp` | 新增 / 修改 | 有界接收、常驻消费、清空屏障、正常和异常退出清理 |
| `UIConsoleWindow`、`UIMainWindow`、`ExternalIDELauncher` | 修改 | 展示、筛选、折叠、详情、复用菜单与源码打开 |
| `PlayModeController.cpp`、`EditorEventDefine.h` | 修改 | 实际进入 Play 时同步通知，不依赖窗口 |

---

## 5. 验收测试清单

### 5.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 实机验证）

1. **自动化单测（`XXTests`）**：
   - 新增无头单测目标 `EditorConsoleTests`（置于 `source/Tests/EditorConsole/`，链接 `T3DLog` 与 `ConsoleSink`/`ConsoleModel`），自动化验证多线程高并发写入、有界队列淘汰与丢弃统计、`Clear` 线性化水位屏障（V4）、`addSink/removeSink` 在途排空与递归日志防死锁（V6）；同步回归 `EditorUndoRedoTests`：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target EditorConsoleTests EditorUndoRedoTests
     .\source\bin\Windows\Debug\EditorConsoleTests.exe
     .\source\bin\Windows\Debug\EditorUndoRedoTests.exe
     ```
2. **`D:\private\TestProj` 实机交互验证**：
   - 打开 `D:\private\TestProj` 实测 V1–V5（利用 `Assets/Source/NewBehaviour.cpp` 触发一次 `Assets -> Compile C++` 编译错误与修复、测试 Play 的 `Clear on Play` 及双击打开源文件；测毕还原 `NewBehaviour.cpp`）：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj -o
     ```

### 5.2 验收场景矩阵

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | 关闭控制台输出，设置级别阈值并触发后台编译失败 | 仅显示通过过滤的日志；多行错误按一次 `trace` 计数，正确着色，原刷盘流程不受影响 |
| **V2** | 搜索、过滤、折叠、滚动并写满历史后继续写 | 虚拟列表只绘制可见行；相同记录折叠，异路径不误合并；淘汰后计数、选择、详情不串行 |
| **V3** | 隐藏 Console 或切到别的标签持续写入，再暂停主线程消费并多线程超量写入 | 有帧更新时仍消费；暂停时条数和字节均有界，恢复后可见丢弃数；反复打开无重复订阅 |
| **V4** | 卡住已发号未入队回调并取出旧批次，执行 Clear，同时写入新记录，随后释放回调 | 旧记录在待处理、已取批次、历史和详情均不重现，新记录不被误删；连续 Clear 同样成立 |
| **V5** | 隐藏面板后分别测试 Play 构建失败、成功及关闭自动清空 | 仅开启选项且成功进入时清一次，保留 Awake 日志；有效调用点可打开，缺失路径有提示 |
| **V6** | 暂停在快照后以及回调执行中，分别注销、自注销、重复注销、启动失败清理或退出 | 无 UAF、死锁、重复回调或递归风暴；关闭后拒绝新入队，在途归零才能释放相关模块，日志库仍能正常关闭 |
