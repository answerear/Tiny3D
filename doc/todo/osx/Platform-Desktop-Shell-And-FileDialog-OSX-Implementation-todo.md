# Platform 系统服务、文件对话框、路径与回收站、受控进程与文件拖放 — macOS (OSX) 实现计划

> **对应接口设计**：`doc/todo/platform/Platform-Desktop-Shell-And-FileDialog-Interface-Design-todo.md`  
> **归属模块**：`source/Platform/{Include,Source}/Adapter/OSX/` 及与 Linux 共用的 `Adapter/Unix/`
> **编码规范**：所有新增/修改的 `.h` / `.cpp` / `.mm` 均使用 **UTF-8（无 BOM）** 编码；Objective-C++ 使用 `.mm`，Cocoa/AppKit 头文件仅在 `.mm` 中 `#import`。
> **预估工作量**：原 0.8 人日不含受控进程及新增测试，需另估。
> **文档状态**：待实施

---

## 1. 新增与修改文件清单

| 文件路径 | 性质 | 职责 |
|----------|------|------|
| `source/Platform/Include/Adapter/OSX/T3DOSXSystemServices.h` | 新增 | `OSXSystemServices : public ISystemServices` |
| `source/Platform/Source/Adapter/OSX/T3DOSXSystemServices.mm` | 新增 | Cocoa `NSWorkspace` 实现 |
| `source/Platform/Include/Adapter/OSX/T3DOSXFileDialog.h` | 新增 | `OSXFileDialog : public IPlatformFileDialog` |
| `source/Platform/Source/Adapter/OSX/T3DOSXFileDialog.mm` | 新增 | Cocoa `NSOpenPanel` / `NSSavePanel` 实现 |
| `source/Platform/Include/Adapter/OSX/T3DOSXDir.h` & `Source/Adapter/OSX/T3DOSXDir.mm` | 修改 | 实现 `isCaseSensitiveFileSystem()`、`resolveExecutablePath()`（支持 `.app` Bundle 优先探测）与 `NSFileManager` 回收站 |
| `source/Platform/Include/Adapter/Unix/T3DPosixProcess.h` & `Source/Adapter/Unix/T3DPosixProcess.cpp` | 修改（与 Linux 共用） | 实现公共设计 §5.2 的 `PosixProcess` 扩展，不新增 `OSXProcess` |
| `source/Platform/Include/Adapter/OSX/T3DOSXFactory.h` & `Source/Adapter/OSX/T3DOSXFactory.cpp` | 修改 | 新增系统服务、对话框工厂，沿用 `createPlatformProcess()` |
| `source/Platform/CMakeLists.txt` | 核对 | 已有 OSX `.mm` 与 Unix `.cpp` 分组，确认链接 `AppKit`、`Foundation`、`UniformTypeIdentifiers`（macOS 11+） |

---

## 2. `OSXSystemServices` 实现细节（`.mm`）

仅在 `T3DOSXSystemServices.mm` 中 `#import <Cocoa/Cocoa.h>`，全程包裹 `@autoreleasepool { ... }` 防止内存驻留：

1. **`openUrl(const String &url)`**：
   - `NSString *nsUrl = [NSString stringWithUTF8String:url.c_str()];`
   - `NSURL *target = [NSURL URLWithString:nsUrl];`
   - `BOOL ok = (target != nil) && [[NSWorkspace sharedWorkspace] openURL:target];`
   - 返回 `ok ? T3D_OK : T3D_ERR_FAIL`。
2. **`openFile(const String &path)`**：
   - `NSURL *fileUrl = [NSURL fileURLWithPath:[NSString stringWithUTF8String:path.c_str()]];`
   - `BOOL ok = [[NSWorkspace sharedWorkspace] openURL:fileUrl];`
   - 返回 `ok ? T3D_OK : T3D_ERR_FAIL`。
3. **`revealInFileManager(const String &path)`**：
   - `NSURL *fileUrl = [NSURL fileURLWithPath:[NSString stringWithUTF8String:path.c_str()]];`
   - `[[NSWorkspace sharedWorkspace] activateFileViewerSelectingURLs:@[fileUrl]];`（macOS 原生 Finder 定位并高亮选中目标文件或文件夹）；
   - 返回 `T3D_OK`。

### 2.1 `PosixProcess` 受控启动、回收与脱离启动

1. 复用 `Adapter/Unix/T3DPosixProcess.cpp` 的单次 `fork` + `execve` 路径。父端根据有效环境的 `PATH` 或指定的完整路径解析工具，准备 UTF-8 `argv`、`envp` 及工作目录，不使用旧字符串解析器。Bundle 工具必须执行内部二进制，不通过 `open`、`NSWorkspace` 或 Shell 间接启动，否则等待和取消的对象会变成启动器。
2. macOS 不依赖 Linux 的 `pipe2`：用 `pipe` + `fcntl(FD_CLOEXEC)` 建立启动错误管道与所需数据管道，串行保护创建、设置标志和派生阶段以免并发继承。子进程在 `execve` 前仅执行异步信号安全操作（`setpgid`、`chdir`、`dup2`、`close` 等），不得进入 Foundation、分配内存或调用日志系统。失败通过独立管道写回阶段和 `errno` 后 `_exit`，父端回收；成功执行自动关闭写端，真实退出 127 仍是工具结果。
3. 父端关闭冗余写端，独立 I/O 线程 `poll` 非阻塞读端并发排空 stdout / stderr，增量解码供 `takeOutput` 取走，不依赖 AppKit 主循环。用单调时钟及 `waitpid` 处理短等待、`EINTR` 和退出状态，信号退出按 `128 + 信号号` 记录。取消或任务总超时向已确认的独立进程组发 `SIGTERM`，宽限期后按需 `SIGKILL`；回收直属子进程、限时收尾读端并关闭描述符，保留退出码与尾部日志。
4. **独立脱离启动（`startDetached`，与 Linux 共用 `T3DPosixProcess.cpp`）**：传入 §4 解析出的 Bundle 内可执行文件、裸二进制或按有效 `PATH` 解析的命令，不能把 `.app` 目录交给执行接口，也不以 `NSWorkspace` 打开已有应用或异步提交成功替代新进程创建。复用第 1、2 条的路径解析、UTF-8 `argv` 准备与 `pipe + fcntl(FD_CLOEXEC)`（串行保护）启动错误管道，执行双 `fork()`：中间子进程 `setsid()`、将标准流重定向到 `/dev/null`、按需 `chdir()` 后第二次 `fork()`，孙进程仅做异步信号安全操作后直接 `execve()`，中间进程关闭写端并 `_exit`。任何准备、第二次派生或执行失败均经错误管道回传阶段和 `errno`；父进程关闭写端、`waitpid` 回收中间进程并检查错误管道，确认孙进程成功执行后返回 `T3D_OK`。孙进程由 `launchd` 托管独立存活，无僵尸进程，不纳入受控任务进程组。

---

## 3. `OSXFileDialog` 实现细节（`.mm`）

仅在 `T3DOSXFileDialog.mm` 中 `#import <Cocoa/Cocoa.h>` 与 `#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>`（配合 `@available(macOS 11.0, *)` 兼容旧版 SDK）。

### 3.1 主线程安全保证
AppKit 的 `NSOpenPanel` / `NSSavePanel` **必须在主线程运行**：
- 在 `.mm` 中封装辅助宏/块：若 `[NSThread isMainThread]` 直接执行，否则 `dispatch_sync(dispatch_get_main_queue(), ...)` 切回主线程，避免后台误调用触发 macOS 崩溃断言。

### 3.2 过滤器与选项转换
1. **`parseExtensions(const TArray<FileDialogFilter> &filters)`**：
   - 解析 `"*.png;*.jpg;*.tga"` → 去掉前导 `*.`，收集纯扩展名 `["png", "jpg", "tga"]`（若出现 `*.*` 或 `*` 则不设扩展名限制）；
   - macOS 11+：使用 `[UTType typeWithFilenameExtension:ext]` 构造 `NSArray<UTType *> *` 赋给 `panel.allowedContentTypes`；
   - macOS 10.15 及以下：回退 `panel.allowedFileTypes`。
2. **通用选项**：
   - `if (!options.title.empty()) panel.title = ...;`
   - `if (!options.initialDir.empty() && Dir::exists(options.initialDir)) panel.directoryURL = [NSURL fileURLWithPath:...];`
   - `if (!options.defaultName.empty()) savePanel.nameFieldStringValue = ...;`（仅 `NSSavePanel`）。
3. **CWD 保护**：`NSOpenPanel` / `NSSavePanel` 本身不会修改进程 `getcwd()`，天然满足门面层 CWD 不可变契约。

### 3.3 四个对话框方法实现

| 方法 | Cocoa 面板类 | 关键属性设置 |
|------|--------------|--------------|
| `openFile` | `[NSOpenPanel openPanel]` | `canChooseFiles = YES`, `canChooseDirectories = NO`, `allowsMultipleSelection = NO`；返回 `panel.URL.path.UTF8String` |
| `openFiles` | `[NSOpenPanel openPanel]` | `canChooseFiles = YES`, `canChooseDirectories = NO`, `allowsMultipleSelection = YES`；遍历 `panel.URLs` |
| `saveFile` | `[NSSavePanel savePanel]` | `canCreateDirectories = YES`, `nameFieldStringValue = defaultName`, 设置 `allowedContentTypes`（由 `defaultExt` 或 `filters` 推导）；返回 `panel.URL.path.UTF8String` |
| `openFolder` | `[NSOpenPanel openPanel]` | `canChooseFiles = NO`, `canChooseDirectories = YES`, `canCreateDirectories = YES`, `allowsMultipleSelection = NO` |

---

## 4. `OSXDir` 与 `OSXFactory` 扩展

1. **`T3DOSXDir.mm`**：
   - `isCaseSensitiveFileSystem()`：默认返回 `false`（macOS APFS 默认大小写不敏感；可选进阶：对 `getAppPath()` 查 `NSURLVolumeSupportsCaseSensitiveNamesKey`）；
   - `resolveExecutablePath(const String &baseDir, const String &appName)`：
     - 先探测 macOS Bundle 路径：`baseDir + "/" + appName + ".app/Contents/MacOS/" + appName`（对应现有 `ProjectManager.cpp:1013` 的 `scc.app/Contents/MacOS/scc` 惯例）；
     - 若存在则返回该路径；否则回退裸二进制路径 `baseDir + "/" + appName`。
   - `moveToTrash(const String &path)`（包裹 `@autoreleasepool`）：
     - `NSURL *fileUrl = [NSURL fileURLWithPath:[NSString stringWithUTF8String:path.c_str()]];`
     - `NSError *error = nil;`
     - `BOOL ok = [[NSFileManager defaultManager] trashItemAtURL:fileUrl resultingItemURL:nil error:&error];`
     - 返回 `ok ? T3D_OK : T3D_ERR_FAIL`（不回退永久删除）。
2. **`T3DOSXFactory.cpp`**：
   - `createPlatformSystemServices()` → `return T3D_NEW OSXSystemServices();`
   - `createPlatformFileDialog()` → `return T3D_NEW OSXFileDialog();`
   - 已有 `createPlatformProcess()` 继续创建 `PosixProcess`。Finder 拖放由公共设计 §5.3 的 SDL 事件泵处理，不额外注册 AppKit 拖放接收器。

---

## 5. macOS 专项验收清单

### 5.1 验证方式（`XXTests` 单测 + 示例工程实机验证）

1. **自动化单测（`XXTests`）**：
   - 在 macOS 构建目录构建并运行 `PlatformDesktopTests`（自动覆盖 M2 废纸篓、M4 `.app` Bundle 路径解析、M6 `fork+execve` 参数/环境回显、M7 双流非阻塞 `poll` 与进程组回收）：
     ```bash
     cmake --build build --config Debug --target PlatformDesktopTests
     ./source/bin/Darwin/Debug/PlatformDesktopTests
     ```
2. **编辑器实机交互验证**：
   - 在 macOS 拷贝一套示例工程（结构同 `D:\private\TestProj`，如 `~/TestProj_Verify`），以 `./TinyEditor -p ~ -n TestProj_Verify -o` 启动实测 M1、M3、M5、M8（Finder 定位、NSOpenPanel/NSSavePanel、Finder 多文件拖入与 Bundle 内独立重启）。

### 5.2 验收场景矩阵

| 编号 | 测试项 | 预期结果 |
|------|--------|----------|
| **M1** | `T3D_SYSTEM_SERVICES.openUrl` / `openFile` / `revealInFileManager`（含中文文件名） | 默认浏览器打开 URL；默认应用打开文档；Finder 激活并准确选中目标文件 |
| **M2** | `Dir::moveToTrash` 删除测试文件与文件夹 | 目标进入 macOS 废纸篓，可在废纸篓中“放回原处” |
| **M3** | `openFile` / `openFiles` / `saveFile` / `openFolder` | `NSOpenPanel`/`NSSavePanel` 正常弹出、初始目录准确、扩展名过滤生效、返回 UTF-8 绝对路径 |
| **M4** | `Dir::getAppExecutablePath("scc")` | 当存在 `scc.app` Bundle 时返回 `.../scc.app/Contents/MacOS/scc`，不存在时回退 `.../scc` |
| **M5** | Apple Silicon (arm64) 与 Intel (x86_64) 编译验证（参考 `Apple-Universal-Support-Plan-todo.md`） | 零 ARC/MRC 泄漏、零弃用 API 编译报错 |
| **M6** | Bundle 内工具和裸工具回显中文、空参数、引号、反斜杠、工作目录及环境 | `argv` 逐项一致，父进程状态不变；无执行权限、无效目录与程序实际退出 127 可区分 |
| **M7** | 两路同时写入超过管道容量的数据，短等待后继续或取消，另测带后代的任务总超时 | UI 可响应，输出尾部可取或有截断标记，活动监视器及 `lsof` 检查无残留受控进程或描述符增长 |
| **M8** | 用 `Process::startDetached` 拉起 Bundle 内的新编辑器，分别模拟就绪与超时；Finder 多文件拖入后延迟导入 | 新实例独立存活，原实例只在匹配 `Ready` 后退出；拖放路径副本有效，无重复导入或重复释放 |
