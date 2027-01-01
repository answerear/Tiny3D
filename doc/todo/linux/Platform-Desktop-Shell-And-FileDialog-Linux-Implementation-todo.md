# Platform 系统服务、文件对话框、路径与回收站、受控进程与文件拖放 — Linux 实现计划

> **对应接口设计**：`doc/todo/platform/Platform-Desktop-Shell-And-FileDialog-Interface-Design-todo.md`  
> **归属模块**：`source/Platform/{Include,Source}/Adapter/Linux/` 及与 macOS 共用的 `Adapter/Unix/`
> **编码规范**：所有新增/修改的 `.h` / `.cpp` 均使用 **UTF-8（无 BOM）** 编码；新接口用参数数组和 `execve`，禁止 `system()`、`popen()` 或隐式 Shell 回退。
> **预估工作量**：原 0.8 人日不含受控进程及新增测试，需另估。
> **文档状态**：待实施

---

## 1. 新增与修改文件清单

| 文件路径 | 性质 | 职责 |
|----------|------|------|
| `source/Platform/Include/Adapter/Linux/T3DLinuxSystemServices.h` | 新增 | `LinuxSystemServices : public ISystemServices` |
| `source/Platform/Source/Adapter/Linux/T3DLinuxSystemServices.cpp` | 新增 | Linux 系统服务实现（`xdg-open`、D-Bus `FileManager1`） |
| `source/Platform/Include/Adapter/Linux/T3DLinuxFileDialog.h` | 新增 | `LinuxFileDialog : public IPlatformFileDialog` |
| `source/Platform/Source/Adapter/Linux/T3DLinuxFileDialog.cpp` | 新增 | Linux 桌面文件对话框实现（优先 `zenity` / `kdialog` 探测，零强制 GTK 编译期依赖） |
| `source/Platform/Include/Adapter/Linux/T3DLinuxDir.h` & `Source/Adapter/Linux/T3DLinuxDir.cpp` | 修改 | 实现 `isCaseSensitiveFileSystem()`、`resolveExecutablePath()` 与 Freedesktop 回收站（`gio trash` / `kioclient5`） |
| `source/Platform/Include/Adapter/Unix/T3DPosixProcess.h` & `Source/Adapter/Unix/T3DPosixProcess.cpp` | 修改（与 macOS 共用） | 扩展 `PosixProcess`，实现公共设计 §5.2，不新增 `LinuxProcess` |
| `source/Platform/Include/Adapter/Linux/T3DLinuxFactory.h` & `Source/Adapter/Linux/T3DLinuxFactory.cpp` | 修改 | 实现两个新增工厂方法并补接已有 `createPlatformProcess()` |
| `source/Platform/CMakeLists.txt` | 核对 | 已有 Linux 和 Unix 分组，确保共享源只编译一次 |

---

## 2. `LinuxSystemServices` 实现细节

所有外部工具调用均直接复用 `Process::startDetached` 与受控 `Process`（不单独维护 POSIX 派生代码，不直接引入 `<unistd.h>` / `<sys/wait.h>` / `<spawn.h>`）。

### 2.1 各方法具体实现

1. **`openUrl(const String &url)`** 与 **`openFile(const String &path)`**：
   - 直接调用 `Process::startDetached("xdg-open", {target})`（由 `PosixProcess` 按有效 `PATH` 解析 `xdg-open`）。
2. **`revealInFileManager(const String &path)`**：
   - **优先方案（支持高亮选中精确文件）**：若系统存在 `dbus-send`（Freedesktop 标准 `org.freedesktop.FileManager1.ShowItems`，GNOME Nautilus / KDE Dolphin / Nemo / Thunar 均支持）：
     - 将绝对路径做最小 percent-encoding 转为 `file://<encodedPath>`；
     - 用受控 `Process` 将 `--session`、`--print-reply`、目标服务、对象路径、`ShowItems` 方法及两个参数逐项交给 `dbus-send`，设定有限等待并检查应答；
   - **回退方案**：若 D-Bus 调用失败，取文件所在父目录 `parentDir`，调用 `Process::startDetached("xdg-open", {parentDir})`。

### 2.2 `PosixProcess` 受控启动、回收与脱离启动（与 macOS 共用）

1. **直接子进程**：`start(const ProcessStartInfo &info)` 在父进程准备稳定的 UTF-8 `argv`、`envp` 和解析后的绝对路径，按子进程有效 `PATH` 查找裸工具名。单次 `fork`，不走脱离启动的双 `fork` 路径，不调用旧 `parseCommandLineArgs`。子进程只做异步信号安全操作：建立独立进程组 `setpgid(0, 0)`，按需 `chdir`、`dup2`、关闭无关描述符后 `execve`。
2. **启动确认**：Linux 用 `pipe2(O_CLOEXEC)` 建立独立错误管道，子端准备或执行失败写入阶段与 `errno` 后 `_exit(127)`；父端关闭写端，收到错误则 `waitpid` 回收并返回启动失败。正常 `execve` 关闭写端，确认无错误后进入运行态；读取异常也要清理，不把真实工具退出 127 当启动失败。
3. **输出**：按需建立两条数据管道，仅将父端读描述符设为非阻塞，尽早关闭各自不用的端点。独立 I/O 线程用 `poll` 公平排空两路，处理 `EINTR`、`EAGAIN`、`POLLHUP` 后残余数据及 EOF，按流解码并缓存供 `takeOutput` 使用。对后代持有的写端设置收尾期限，超限关闭并标记截断。
4. **回收**：使用单调时钟和 `waitpid(pid, ..., WNOHANG)` 实现轮询，`EINTR` 重试，按 `WIFEXITED` / `WIFSIGNALED` 缓存退出码或 `128 + 信号号`。取消或总超时仅向本任务已确认的进程组发 `SIGTERM`，宽限期后必要时 `SIGKILL`；由唯一所有者收割直属子进程，结束读线程并关闭所有描述符。禁止误杀编辑器进程组或回收其他任务的子进程。
5. **独立脱离启动（`startDetached`）**：复用第 1、2 条的路径解析、参数数组准备和带 `O_CLOEXEC` 的启动错误管道（Linux 用 `pipe2(O_CLOEXEC)`，macOS 用串行保护的 `pipe + fcntl(FD_CLOEXEC)`）。第一次 `fork()` 后，中间子进程 `setsid()`、重定向标准流到 `/dev/null`，按需 `chdir()`，再做第二次 `fork()`；孙进程直接 `execve()`，中间进程关闭写端并 `_exit`。任何准备、第二次派生或执行失败均通过管道回传阶段和 `errno`。父进程关闭自己的写端，`waitpid` 回收中间进程并检查启动管道；不能仅凭第一次 `fork` 或中间进程退出 0 报成功。不等待目标程序结束，不写入当前实例状态，不纳入受控进程组。

---

## 3. `LinuxFileDialog` 实现细节

为保持 `T3DPlatform` 在无 GTK 开发头文件的 Linux 发行版与 CI 容器中也能零额外依赖顺利编译，采用**运行时探测 `zenity`（GNOME/通用） → 回退 `kdialog`（KDE）**的纯 POSIX 管道方案（后续若引入 `libportal` / GTK3 可在同适配器内无缝升级，外部接口不变）：

### 3.1 复用受控执行：`runDialogCommand(const TArray<String> &argv, String &stdoutOut)`
- 将 `argv[0]` 与后续元素分别填入 `ProcessStartInfo::exePath` 和 `args`，开启 stdout 捕获，等待过程中取输出，结束后再取尾部。stderr 只用于诊断，不得混入路径；截断或失败返回空结果。
- 仅工具缺失时探测下一个工具；正常退出 0 才解析输出（去掉末尾 `\n`）。用户取消不再弹第二个对话框。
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
   - `moveToTrash(const String &path)`：
     - **优先方案**：用受控 `Process` 启动 `gio`，`args = {"trash", path}`，等待并检查退出码是否为 `0`；
     - **次选方案**：若 `gio` 缺失（返回 `T3D_ERR_FILE_NOT_EXIST`），尝试用受控 `Process` 启动 `kioclient5`，`args = {"move", path, "trash:/"}`（KDE 环境）；
     - 两个工具均不可用时返回 `T3D_ERR_NOT_SUPPORT`，已执行但失败则报告错误，不回退永久删除。
2. **`T3DLinuxFactory.cpp`**：
   - `createPlatformSystemServices()` → `return T3D_NEW LinuxSystemServices();`
   - `createPlatformFileDialog()` → `return T3D_NEW LinuxFileDialog();`
   - 补齐 `createPlatformProcess()` → `return T3D_NEW PosixProcess();`，并在头文件声明 `override`。当前 Linux 工厂还缺少其他既有纯虚方法，整库编译验收须单独核对该前置条件。
   - 拖放按公共设计 §5.3 走已有 SDL 事件泵，不增加 X11 / Wayland 原生文件回调。

---

## 5. Linux 专项验收清单

### 5.1 验证方式（`XXTests` 单测 + 示例工程实机验证）

1. **自动化单测（`XXTests`）**：
   - 在 Linux 构建目录构建并运行 `PlatformDesktopTests`（覆盖 L2 回收站/缺工具回退、L4 大小写敏感路径比较、L5 无头 CI 工厂接线、L6 `fork+execve` 参数/环境回显、L7 双流 `poll` 与进程组回收）：
     ```bash
     cmake --build build --config Debug --target PlatformDesktopTests
     ./source/bin/Linux/Debug/PlatformDesktopTests
     ```
2. **编辑器实机交互验证**：
   - 在 Linux 桌面环境准备一套示例工程（结构同 `D:\private\TestProj`，如 `~/TestProj_Verify`），以 `./TinyEditor -p ~ -n TestProj_Verify -o` 启动实测 L1、L3、L8（`dbus-send` / `xdg-open`、`zenity`/`kdialog` 文件对话框与文件管理器多文件拖入）。

### 5.2 验收场景矩阵

| 编号 | 测试项 | 预期结果 |
|------|--------|----------|
| **L1** | 含空格、引号及中文路径调用 `T3D_SYSTEM_SERVICES.openUrl` / `openFile` / `revealInFileManager` | 无 Shell 解析错误、无僵尸进程残留；支持 `FileManager1` 的桌面环境下高亮选中目标文件 |
| **L2** | `Dir::moveToTrash` 删除测试文件与目录 | 优先进入 Freedesktop Trash，无 `gio` 时测试 KDE 回退，两个工具均缺失时返回 `T3D_ERR_NOT_SUPPORT` |
| **L3** | `openFile` / `openFiles` / `saveFile` / `openFolder` | `zenity`（或 `kdialog`）准确弹窗、支持多选与中文路径、`saveFile` 自动补齐 `defaultExt` |
| **L4** | `Dir::getAppExecutablePath("scc")` 与 `Dir::pathsEqual("/a/B", "/a/b")` | 前者返回 `<AppPath>/scc`，后者返回 `false`（区分大小写） |
| **L5** | 无桌面环境（Headless CI）编译并验证工厂接线 | 不依赖 GTK/Qt 开发库，`createPlatformProcess()` 返回 `PosixProcess`；记录既有工厂缺项造成的阻塞 |
| **L6** | 回显中文、空串、空格、引号、`$`、反斜杠参数及 CWD、覆盖后的 `PATH` | 逐项原样到达，不经 Shell；父环境不变；区分 `ENOENT`、`EACCES`、`chdir` 失败与真实退出 127 |
| **L7** | 双流大输出、短等待、取消和总超时；子工具派生后代并持有写端 | 无死锁，尾部或截断标记可取；`/proc` 检查受控组无残留、无僵尸，重复运行描述符数量稳定 |
| **L8** | 独立程序启动失败与父进程退出、工程切换就绪超时、文件管理器多文件拖入 | 孙进程执行失败可见，独立启动成功后可存活；未就绪保留原工程，拖入文件派发后仍可按副本导入 |
