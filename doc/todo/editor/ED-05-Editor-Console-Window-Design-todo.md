# ED-05 设计与实现计划：Console 日志面板（`UIConsoleWindow`）

> **对应任务**：`ED-05`（深化旧草案 `doc/todo/T5-2-Editor-Console-Window-Plan-todo.md`）  
> **覆盖缺失菜单/窗口能力**：
> - `Window -> Panels -> Console`（`ID_MENU_ITEM_CONSOLE_WINDOW`：菜单开关已存在，但面板内容完全为空壳，需补齐完整实时日志面板）  
> **涉及模块**：`source/Log/`（轻量线程安全 Sink 扩展）、`source/Editor/TinyEditor/`  
> **预估工作量**：1.5 人日  
> **文档状态**：待实施

---

## 1. 现状分析与源码核验

1. **窗口空壳现状**：
   - `source/Editor/TinyEditor/UIMainWindow.cpp:128-134` 已实例化 `UIConsoleWindow` 并接入 Docking 布局与 `Window -> Panels -> Console` 菜单；
   - `source/Editor/TinyEditor/UIConsoleWindow.h/.cpp` 仅有一个空的 `void UIConsoleWindow::onGUI() {}`。
2. **`T3DLog` 模块机制核验**（`source/Log/Include/T3DLogger.h`）：
   - `Logger` 继承 `Allocator` + `Singleton<Logger>`（`T3D_LOGGER`）；
   - 日志级别枚举为 `E_LEVEL_OFF`、`E_LEVEL_FATAL`、`E_LEVEL_CRITICAL`、`E_LEVEL_ERROR`、`E_LEVEL_WARNING`、`E_LEVEL_INFO`、`E_LEVEL_DEBUG`；
   - `Logger::trace(level, filename, line, tag, fmt, ...)` 在任意线程调用：先 `vsnprintf` 到 2048 字节栈缓冲，可选打印控制台，再加锁 `mCSItemCache` 将 `LogItem` 挂入异步刷盘链表；
   - `CppBuildSystem` 后台编译线程、引擎主线程、RHI 线程均会并发调用 `T3D_LOG_*` / `EDITOR_LOG_*`。

---

## 2. 跨模块接口设计：`Logger` 线程安全 Sink（`source/Log/`）

> **跨领域协作提示**：`source/Log/` 属于底层日志库，严禁反向依赖编辑器；只需提供约 35 行的纯回调 Sink 机制（建议交由 `platform-implementer` / `core-implementer` 落地或按本接口审阅）。

### 2.1 新增结构与方法（`source/Log/Include/T3DLogger.h`）

```cpp
struct LogEntryView
{
    Level       level       {E_LEVEL_INFO};
    const char *tag         {nullptr};
    const char *message     {nullptr};   ///< 格式化后的纯正文（不含时间/级别前缀）
    const char *filepath    {nullptr};   ///< 原始 __FILE__ 完整路径（用于点击跳转外部 IDE！）
    const char *filename    {nullptr};   ///< 仅文件名（用于列表简洁显示）
    int32_t     line        {0};
    uint64_t    threadId    {0};
    int64_t     timestampMs {0};
};

using LogSinkCallback = void (*)(const LogEntryView &entry, void *userData);
```

在 `Logger` 类中增加：
```cpp
/// 注册日志监听回调（线程安全）；同一个 (cb, userData) 重复注册时幂等忽略
void addSink(LogSinkCallback cb, void *userData);

/// 注销日志监听回调（线程安全）
void removeSink(LogSinkCallback cb, void *userData);
```

### 2.2 并发与防死锁红线（极关键）

1. **独立临界区 `mCSSinks`**：不要复用 `mCSItemCache`，避免刷盘与 UI 注销竞争；
2. **绝不持锁回调**：在 `Logger::trace()` 中，先持 `mCSSinks` 把当前注册的 `(cb, userData)` 拷贝到一个局部小数组（通常只有 1~2 个元素），**释放 `mCSSinks` 之后**再逐个调用 `cb(entryView, userData)`！否则若回调中意外触发了日志或 `removeSink()`，会直接重入死锁。
3. **过滤前还是过滤后派发**：在 `if (!mIsForced && level > mStrategy.eLevel) return;` 过滤之后、入刷盘队列之前派发，保证编辑器 Console 看到的日志与日志文件严格一致；即使 `mIsOutputConsole == false` 也能收到。
4. **生命周期配对**：`UIConsoleWindow` 在 `onCreate()`（或构造函数）注册 Sink，必须在 `~UIConsoleWindow()`（或 `EditorApp::shutdown()` 先于 `T3D_LOGGER.shutdown()`）调用 `T3D_LOGGER.removeSink(...)`，防止退出阶段后台线程回调到已析构窗口！

---

## 3. `UIConsoleWindow` 架构与核心功能设计

文件：`source/Editor/TinyEditor/UIConsoleWindow.h` & `.cpp`

### 3.1 数据结构（双缓冲 + 环形上限 + 无锁争用 UI 绘制）

```cpp
struct ConsoleLogEntry
{
    uint64_t       seqId       {0};
    Logger::Level  level       {Logger::E_LEVEL_INFO};
    String         tag         {};
    String         message     {};
    String         filepath    {};   ///< 原始源文件路径，双击可跳 ExternalIDELauncher
    String         filename    {};
    int32_t        line        {0};
    String         timeStr     {};   ///< "HH:MM:SS.mmm"
    uint64_t       collapseKey {0};  ///< hash(level, tag, message, filename, line)
};

struct CollapsedGroup
{
    size_t   latestEntryIndex {0};   ///< 指向 mEntries 中最新一条索引
    uint32_t count            {1};
};
```

#### 高性能线程隔离策略（避免每帧绘制持锁阻塞后台编译线程）
- Sink 回调在任意线程触发：仅短暂加 `std::mutex mPendingMutex`，把新构造的 `ConsoleLogEntry` `push_back` 到 `TArray<ConsoleLogEntry> mPendingEntries` 后立即解锁；
- 主线程每帧 `UIConsoleWindow::onGUI()` 开头：加锁 `std::swap(localBatch, mPendingEntries)` 立刻解锁，随后无锁将 `localBatch` 合并进主线程私有的环形缓冲 `mEntries`（默认上限 `mMaxEntries = 10000`，超出从头部淘汰并标记索引重建）；
- 同步维护实时计数 `mInfoCount`、`mWarningCount`、`mErrorCount`（其中 `FATAL / CRITICAL / ERROR` 统一归入 Error 计数，`INFO / DEBUG` 归入 Info 计数，或额外提供 `Debug` 过滤开关）。

### 3.2 界面布局与功能明细（对齐 Unity Console）

#### 1) 顶部工具栏（Toolbar）
- **`Clear`**：清空 `mEntries`、`mCollapsed`、`mVisibleIndices`、选中项与三类计数；
- **`Collapse`**（Toggle 按钮）：开启时按 `collapseKey` 合并完全相同的日志，在行右侧显示圆角数字徽标（如 `[99+]` 或 `[42]`）；
- **`Clear on Play`**（Toggle 按钮，默认开启）：监听进入 Play Mode 事件（或在 `PlayModeController::play()` 派发 `kEvtEnterPlayMode` 时调用 `clear()`）；
- **`Auto Scroll`**（Toggle 按钮，默认开启）：有新日志且原本在底部时自动滚至最新一条；用户向上滚轮查看历史时自动暂停跟随，拉回底部自动恢复；
- **搜索框（`ImGuiTextFilter`）**：支持实时按 `message`、`tag`、`filename` 模糊过滤（支持 `-exclude` 语法，ImGui 原生支持）；
- **右侧等级过滤按钮（带实时计数与语义色图标）**：
  - `[Info (N)]`（灰白色，涵盖 `INFO`；可选旁挂 `Debug` 开关）
  - `[Warning (M)]`（琥珀黄 `#E6B800`）
  - `[Error (K)]`（警示红 `#E05252`，涵盖 `ERROR` / `CRITICAL` / `FATAL`）

#### 2) 中部虚拟化滚动日志列表（Log List）
- 使用 `ImGui::BeginChild("##ConsoleList", ImVec2(0, listHeight), ...)` 配合 **`ImGuiListClipper`**：
  - 即使累积 10,000 条日志，每帧也仅渲染屏幕可见的 15~30 行，保持满帧；
- 每行展示：`[图标] [HH:MM:SS] [Tag] 第一行摘要` +（Collapse 模式右侧徽标 `count`）；
- **交互**：
  - 单击：选中该行，底部详情区实时展示完整多行正文；
  - 双击（若 `filepath` 存在且磁盘文件存在）：调用 `ExternalIDELauncher` 打开对应源文件（可定位到文件，VS / VS Code 支持带行号打开）；
  - 右键日志行弹出菜单：`Copy Message`、`Copy Full Entry`、`Open Source File`、`Filter by Tag "<tag>"`。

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
| `source/Log/Include/T3DLogger.h` & `Source/T3DLogger.cpp` | 修改（跨领域小改动） | 新增 `LogEntryView`、`addSink`/`removeSink` 及无锁回调派发 |
| `source/Editor/TinyEditor/UIConsoleWindow.h` / `.cpp` | 修改 | 实现完整 Console 面板（工具栏、双缓冲接入、虚拟列表、折叠、筛选、详情区与源码跳转） |
| `source/Editor/TinyEditor/EditorEventDefine.h` & `PlayModeController.cpp` | 微调 | 若需要 `Clear on Play`，补充 `kEvtEnterPlayMode` 事件（或由 `UIMainWindow` 在 Play 时调用 `mConsoleWnd->onEnterPlayMode()`） |
| `source/Editor/TinyEditor/EditorApp.cpp` | 核查 | 确保 `UIConsoleWindow` 注销 Sink 早于 `T3D_LOGGER.shutdown()` |

---

## 5. 验收测试清单

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | 启动编辑器打开工程、执行 `Assets -> Compile C++`、故意制造一次编译错误 | Console 实时按毫秒级流出后台线程的编译日志，错误行呈红色高亮且 Error 计数正确递增，主线程无卡顿、无死锁 |
| **V2** | 切换 Info / Warning / Error 过滤按钮与搜索框输入关键字 | 列表毫秒级响应过滤，计数实时准确 |
| **V3** | 在 Update 中每帧打印同一条日志持续 5 秒后开启 `Collapse` | 重复日志瞬间折叠为 1 行并实时累加右侧计数徽标；关闭 `Collapse` 恢复按时间展开 |
| **V4** | 写入 5,000+ 条日志并快速拖拽滚动条 | 帧率稳定不掉帧（`ImGuiListClipper` 生效），不触发 OOM，超出上限自动从旧条目平滑淘汰 |
| **V5** | 勾选 `Clear on Play` 后点击 `Play` | 进入 Play 态瞬间自动清空旧日志；双击带源码路径的日志行可用外部 IDE 打开对应文件 |
| **V6** | 在有后台日志写入时关闭 `TinyEditor` | Sink 安全注销，退出过程零崩溃、零断言 |
