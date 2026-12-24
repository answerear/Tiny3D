# Platform 桌面 Shell、系统文件对话框与路径解析 — Linux 实现计划

> **对应接口设计**：`doc/todo/platform/Platform-Desktop-Shell-And-FileDialog-Interface-Design-todo.md`  
> **归属模块**：`source/Platform/Include/Adapter/Linux/` & `source/Platform/Source/Adapter/Linux/`  
> **编码规范**：所有新增/修改的 `.h` / `.cpp` 均使用 **UTF-8 BOM** 编码；所有外部工具调用一律使用 `fork` + `execvp` 参数数组，**严禁使用 `system()` / `popen()` 拼接 Shell 字符串**以杜绝路径空格与命令注入漏洞。  
> **预估工作量**：0.8 人日  
> **文档状态**：待实施

---

## 1. 新增与修改文件清单

| 文件路径 | 性质 | 职责 |
|----------|------|------|
| `source/Platform/Include/Adapter/Linux/T3DLinuxDesktopShell.h` | 新增 | `LinuxDesktopShell : public IDesktopShell` |
| `source/Platform/Source/Adapter/Linux/T3DLinuxDesktopShell.cpp` | 新增 | Linux Desktop Shell 实现（`xdg-open`、D-Bus `FileManager1`、`gio trash`、`setsid` + `execvp`） |
| `source/Platform/Include/Adapter/Linux/T3DLinuxFileDialog.h` | 新增 | `LinuxFileDialog : public IPlatformFileDialog` |
| `source/Platform/Source/Adapter/Linux/T3DLinuxFileDialog.cpp` | 新增 | Linux 桌面文件对话框实现（优先 `zenity` / `kdialog` 探测，零强制 GTK 编译期依赖） |
| `source/Platform/Include/Adapter/Linux/T3DLinuxDir.h` & `Source/.../T3DLinuxDir.cpp` | 修改 | 实现 `isCaseSensitiveFileSystem()` 与 `resolveExecutablePath()` |
| `source/Platform/Include/Adapter/Linux/T3DLinuxFactory.h` & `Source/.../T3DLinuxFactory.cpp` | 修改 | 实现 `createPlatformDesktopShell()` 与 `createPlatformFileDialog()` |
| `source/Platform/CMakeLists.txt` | 修改 | Linux 分支加入新增文件 |

---

## 2. `LinuxDesktopShell` 实现细节

头文件依赖（仅 `.cpp`）：`<unistd.h>`、`<sys/types.h>`、`<sys/wait.h>`、`<fcntl.h>`、`<spawn.h>`。

### 2.1 通用安全启动辅助 `spawnDetachedArgv(const TArray<String> &argv, const String &workingDir)`
- 使用**双 fork（或 `setsid()`）**彻底避免僵尸进程：
  1. 第一次 `fork()`；父进程 `waitpid(child1, ...)` 立刻回收中间子进程；
  2. 中间子进程调用 `setsid()` 脱离终端会话，将 `stdin/stdout/stderr` 重定向到 `/dev/null`，若 `workingDir` 非空则 `chdir()`；
  3. 第二次 `fork()` 后孙进程直接调用 `execvp(argv[0], c_argv)`，失败时 `_exit(127)`；中间子进程立刻 `_exit(0)`。
- **优势**：零僵尸进程、不依赖编辑器主循环回收、绝不经过 `/bin/sh` 解析。

### 2.2 各方法具体实现

1. **`openUrl(const String &url)`** 与 **`openFile(const String &path)`**：
   - 构造 `argv = { "xdg-open", target }`，调用 `spawnDetachedArgv(argv, "")`。
2. **`revealInFileManager(const String &path)`**：
   - **优先方案（支持高亮选中精确文件）**：若系统存在 `dbus-send`（Freedesktop 标准 `org.freedesktop.FileManager1.ShowItems`，GNOME Nautilus / KDE Dolphin / Nemo / Thunar 均支持）：
     - 将绝对路径做最小 percent-encoding 转为 `file://<encodedPath>`；
     - 调用 `dbus-send --session --dest=org.freedesktop.FileManager1 --type=method_call /org/freedesktop/FileManager1 org.freedesktop.FileManager1.ShowItems array:string:"file://..." string:""`；
   - **回退方案**：若 D-Bus 调用失败，取文件所在父目录 `parentDir`，调用 `xdg-open <parentDir>`。
3. **`moveToTrash(const String &path)`**：
   - **优先方案**：探测 `gio` 命令，同步执行 `execvp("gio", {"gio", "trash", path})` 并检查退出码是否为 `0`；
   - **次选方案**：若无 `gio`，尝试 `kioclient5 move <path> trash:/`（KDE 环境）；
   - 均不可用时返回 `T3D_ERR_NOT_SUPPORT`（由调用侧按约定给出明确提示或确认后回退普通删除，绝不静默永久删除！）。
4. **`launchDetached(const String &exePath, const TArray<String> &args, const String &workingDir)`**：
   - 构造 `argv = [exePath, args...]`，直接调用 `spawnDetachedArgv(argv, workingDir)`。

---

## 3. `LinuxFileDialog` 实现细节

为保持 `T3DPlatform` 在无 GTK 开发头文件的 Linux 发行版与 CI 容器中也能零额外依赖顺利编译，采用**运行时探测 `zenity`（GNOME/通用） → 回退 `kdialog`（KDE）**的纯 POSIX 管道方案（后续若引入 `libportal` / GTK3 可在同适配器内无缝升级，外部接口不变）：

### 3.1 通用管道执行 helper：`runDialogCommand(const TArray<String> &argv, String &stdoutOut)`
- `pipe()` + `fork()` + `execvp()`：子进程将 `stdout` 重定向到管道写端、`stderr` 重定向到 `/dev/null`；父进程循环 `read()` 读完所有输出并 `waitpid()`；
- 退出码为 `0` 表示用户点击确认（去掉末尾 `\n`）；非 `0` 表示用户取消或工具不存在，返回空结果。
- 进程工作目录（CWD）完全不受外部子进程影响，天然满足门面层 CWD 不可变契约。

### 3.2 `zenity` 与 `kdialog` 参数映射

| 方法 | `zenity` 参数 | `kdialog` 回退参数 |
|------|---------------|-------------------|
| `openFile` | `--file-selection`, `--title=<title>`, `--filename=<initialDir>/`, `--file-filter=<name> \| <globs>` | `--getopenfilename`, `<initialDir>`, `<kdialogFilter>`, `--title=<title>` |
| `openFiles` | 同上 + `--multiple`, `--separator=\n`（按 `\n` 拆分结果数组，避免文件名含 `\|` 冲突） | `--getopenfilename`, `--multiple`, `--separate-output`, ... |
| `saveFile` | `--file-selection`, `--save`, `--confirm-overwrite`, `--filename=<initialDir>/<defaultName>`, `--file-filter=...` | `--getsavefilename`, `<initialDir>/<defaultName>`, `<kdialogFilter>` |
| `openFolder` | `--file-selection`, `--directory`, `--filename=<initialDir>/` | `--getexistingdirectory`, `<initialDir>` |

> **扩展名补全细节**：`zenity --save` 不会自动补全 `options.defaultExt`，因此在 `LinuxFileDialog::saveFile()` 收到非空路径后，若 `options.defaultExt` 非空且返回路径不含对应后缀，在返回前自动补齐 `.` + `options.defaultExt`。

---

## 4. `LinuxDir` 与 `LinuxFactory` 扩展

1. **`T3DLinuxDir.cpp`**：
   - `isCaseSensitiveFileSystem()`：返回 `true`（Linux ext4/xfs/btrfs 默认大小写敏感）；
   - `resolveExecutablePath(const String &baseDir, const String &appName)`：返回 `baseDir + "/" + appName`。
2. **`T3DLinuxFactory.cpp`**：
   - `createPlatformDesktopShell()` → `return T3D_NEW LinuxDesktopShell();`
   - `createPlatformFileDialog()` → `return T3D_NEW LinuxFileDialog();`

---

## 5. Linux 专项验收清单

| 编号 | 测试项 | 预期结果 |
|------|--------|----------|
| **L1** | 含空格、引号及中文路径调用 `openUrl` / `openFile` / `revealInFileManager` | 无 Shell 解析错误、无僵尸进程残留；支持 `FileManager1` 的桌面环境下高亮选中目标文件 |
| **L2** | `moveToTrash` 删除测试文件与目录 | 在装有 `gio` 的 Ubuntu/Debian/Fedora 下准确进入 Freedesktop Trash；无 `gio` 时安全返回 `T3D_ERR_NOT_SUPPORT` |
| **L3** | `openFile` / `openFiles` / `saveFile` / `openFolder` | `zenity`（或 `kdialog`）准确弹窗、支持多选与中文路径、`saveFile` 自动补齐 `defaultExt` |
| **L4** | `Dir::getAppExecutablePath("scc")` 与 `Dir::pathsEqual("/a/B", "/a/b")` | 前者返回 `<AppPath>/scc`，后者返回 `false`（区分大小写） |
| **L5** | 无桌面环境（Headless CI）编译 `T3DPlatform` | 零 GTK/Qt 开发库依赖，编译一次通过 |
