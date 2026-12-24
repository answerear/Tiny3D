# Platform 桌面 Shell、系统文件对话框与路径解析 — macOS (OSX) 实现计划

> **对应接口设计**：`doc/todo/platform/Platform-Desktop-Shell-And-FileDialog-Interface-Design-todo.md`  
> **归属模块**：`source/Platform/Include/Adapter/OSX/` & `source/Platform/Source/Adapter/OSX/`  
> **编码规范**：Objective-C++ 源文件统一 `.mm` 扩展名并使用 **UTF-8 BOM** 编码；所有 Cocoa/AppKit 头文件仅在 `.mm` 中 `#import`，严禁泄漏到 `.h` 头文件。  
> **预估工作量**：0.8 人日  
> **文档状态**：待实施

---

## 1. 新增与修改文件清单

| 文件路径 | 性质 | 职责 |
|----------|------|------|
| `source/Platform/Include/Adapter/OSX/T3DOSXDesktopShell.h` | 新增 | `OSXDesktopShell : public IDesktopShell` |
| `source/Platform/Source/Adapter/OSX/T3DOSXDesktopShell.mm` | 新增 | Cocoa `NSWorkspace` / `NSFileManager` / `NSTask` 实现 |
| `source/Platform/Include/Adapter/OSX/T3DOSXFileDialog.h` | 新增 | `OSXFileDialog : public IPlatformFileDialog` |
| `source/Platform/Source/Adapter/OSX/T3DOSXFileDialog.mm` | 新增 | Cocoa `NSOpenPanel` / `NSSavePanel` 实现 |
| `source/Platform/Include/Adapter/OSX/T3DOSXDir.h` & `Source/.../T3DOSXDir.mm` | 修改 | 实现 `isCaseSensitiveFileSystem()` 与 `resolveExecutablePath()`（支持 `.app` Bundle 优先探测） |
| `source/Platform/Include/Adapter/OSX/T3DOSXFactory.h` & `Source/.../T3DOSXFactory.cpp` | 修改 | 实现 `createPlatformDesktopShell()` 与 `createPlatformFileDialog()` |
| `source/Platform/CMakeLists.txt` | 修改 | macOS 分支加入 `.mm` 文件，确认链接 `AppKit`、`Foundation`、`UniformTypeIdentifiers`（macOS 11+） |

---

## 2. `OSXDesktopShell` 实现细节（`.mm`）

仅在 `T3DOSXDesktopShell.mm` 中 `#import <Cocoa/Cocoa.h>`，全程包裹 `@autoreleasepool { ... }` 防止内存驻留：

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
4. **`moveToTrash(const String &path)`**：
   - `NSURL *fileUrl = [NSURL fileURLWithPath:[NSString stringWithUTF8String:path.c_str()]];`
   - `NSError *error = nil;`
   - `BOOL ok = [[NSFileManager defaultManager] trashItemAtURL:fileUrl resultingItemURL:nil error:&error];`
   - 返回 `ok ? T3D_OK : T3D_ERR_FAIL`。
5. **`launchDetached(const String &exePath, const TArray<String> &args, const String &workingDir)`**：
   - 若目标是 `.app` Bundle 目录，使用 `[[NSWorkspace sharedWorkspace] openApplicationAtURL:configuration:completionHandler:]`（macOS 10.15+）传入 `configuration.arguments`；
   - 若目标是普通 Mach-O 二进制可执行文件，使用 `NSTask`（设置 `executableURL`、`arguments`、`currentDirectoryURL`，并将 `standardInput/Output/Error` 设为 `[NSFileHandle fileHandleWithNullDevice]` 后调用 `launchAndReturnError:`，不调 `waitUntilExit`），或使用 `posix_spawn` + `setsid` 脱离父进程会话。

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
2. **`T3DOSXFactory.cpp`**：
   - `createPlatformDesktopShell()` → `return T3D_NEW OSXDesktopShell();`
   - `createPlatformFileDialog()` → `return T3D_NEW OSXFileDialog();`

---

## 5. macOS 专项验收清单

| 编号 | 测试项 | 预期结果 |
|------|--------|----------|
| **M1** | `openUrl` / `openFile` / `revealInFileManager`（含中文文件名） | 默认浏览器打开 URL；默认应用打开文档；Finder 激活并准确选中目标文件 |
| **M2** | `moveToTrash` 删除测试文件与文件夹 | 目标进入 macOS 废纸篓，可在废纸篓中“放回原处” |
| **M3** | `openFile` / `openFiles` / `saveFile` / `openFolder` | `NSOpenPanel`/`NSSavePanel` 正常弹出、初始目录准确、扩展名过滤生效、返回 UTF-8 绝对路径 |
| **M4** | `Dir::getAppExecutablePath("scc")` | 当存在 `scc.app` Bundle 时返回 `.../scc.app/Contents/MacOS/scc`，不存在时回退 `.../scc` |
| **M5** | Apple Silicon (arm64) 与 Intel (x86_64) 编译验证（参考 `Apple-Universal-Support-Plan-todo.md`） | 零 ARC/MRC 泄漏、零弃用 API 编译报错 |
