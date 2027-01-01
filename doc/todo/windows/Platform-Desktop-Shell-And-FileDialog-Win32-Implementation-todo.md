# Platform 系统服务、文件对话框、路径与回收站、受控进程与文件拖放 — Windows (Win32) 实现计划

> **对应接口设计**：`doc/todo/platform/Platform-Desktop-Shell-And-FileDialog-Interface-Design-todo.md`  
> **归属模块**：`source/Platform/Include/Adapter/Windows/` & `source/Platform/Source/Adapter/Windows/`  
> **编码规范**：所有新增/修改的 `.h` / `.cpp` 均使用 **UTF-8（无 BOM）** 编码（MSVC 已通过顶层 `source/CMakeLists.txt` 启用 `/utf-8`）；路径与字符串全部经 `T3D_LOCALE.UTF8ToUnicode` / `UnicodeToUTF8` 完成 UTF-8 ↔ UTF-16 转换，严禁使用 ANSI 版本 Win32 API。  
> **预估工作量**：原 0.8 人日不含受控进程及新增测试，需另估。
> **文档状态**：待实施

---

## 1. 新增与修改文件清单

| 文件路径 | 性质 | 职责 |
|----------|------|------|
| `source/Platform/Include/Adapter/Windows/T3DWin32SystemServices.h` | 新增 | `Win32SystemServices : public ISystemServices` |
| `source/Platform/Source/Adapter/Windows/T3DWin32SystemServices.cpp` | 新增 | Win32 系统服务实现（`ShellExecuteW`、`SHOpenFolderAndSelectItems`） |
| `source/Platform/Include/Adapter/Windows/T3DWin32FileDialog.h` | 新增 | `Win32FileDialog : public IPlatformFileDialog` |
| `source/Platform/Source/Adapter/Windows/T3DWin32FileDialog.cpp` | 新增 | Windows COM 现代文件对话框实现（`::IFileOpenDialog` / `::IFileSaveDialog`） |
| `source/Platform/Include/Adapter/Windows/T3DWin32Dir.h` & `Source/Adapter/Windows/T3DWin32Dir.cpp` | 修改 | 两套目录实现均覆盖路径解析、比较策略与 COM `::IFileOperation` 回收站 |
| `source/Platform/Include/Adapter/Windows/T3DWin32Process.h` & `Source/Adapter/Windows/T3DWin32Process.cpp` | 修改 | 扩展 `Win32Process`，实现公共设计 §5.2 的受控启动、取输出、回收与独立脱离启动 |
| `source/Platform/Include/Adapter/Windows/T3DWin32Factory.h` & `Source/Adapter/Windows/T3DWin32Factory.cpp` | 修改 | 新增系统服务、对话框工厂，沿用 `createPlatformProcess()` |
| `source/Platform/CMakeLists.txt` | 核对 | 现有 Windows 分组收录新增文件，确认链接 `ole32`、`shell32`、`shlwapi` |

---

## 2. `Win32SystemServices` 实现细节

头文件依赖（仅限 `.cpp` 内引入，绝不泄漏到公开头）：`<windows.h>`、`<shellapi.h>`、`<shlobj.h>`。

### 2.1 COM 初始化 RAII 守卫（文件内部局部类）
在 `T3DWin32SystemServices.cpp`、`T3DWin32FileDialog.cpp` 与 `T3DWin32Dir.cpp` 内部使用局部 RAII 守卫 `ScopedComInit`（或提取为 Windows 适配器内部头复用）：
```cpp
class ScopedComInit
{
public:
    ScopedComInit()
    {
        HRESULT hr = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        mShouldUninit = (hr == S_OK || hr == S_FALSE);
    }
    ~ScopedComInit()
    {
        if (mShouldUninit) ::CoUninitialize();
    }
private:
    bool mShouldUninit {false};
};
```
> 注意：若主线程已被 SDL/其他库以 `COINIT_MULTITHREADED` 初始化，`CoInitializeEx` 返回 `RPC_E_CHANGED_MODE`，此时 `mShouldUninit` 必须为 `false`，不可错调 `CoUninitialize()`。

### 2.2 各方法具体实现

1. **`openUrl(const String &url)`** 与 **`openFile(const String &path)`**：
   - 将 UTF-8 转为 `std::wstring`（`T3D_LOCALE.UTF8ToUnicode`）；
   - 调用 `HINSTANCE h = ::ShellExecuteW(nullptr, L"open", wTarget.c_str(), nullptr, nullptr, SW_SHOWNORMAL);`；
   - 按 Win32 规范：`reinterpret_cast<INT_PTR>(h) > 32` 视为成功返回 `T3D_OK`，否则返回 `T3D_ERR_FAIL`。
2. **`revealInFileManager(const String &path)`**：
   - 将路径规范化为反斜杠 `\` 后转 UTF-16；
   - 优先使用原生 Shell API（**不拼命令行**，彻底免疫路径含逗号、空格、引号导致的 `/select,` 解析失败）：
     ```cpp
     ScopedComInit com;
     PIDLIST_ABSOLUTE pidl = nullptr;
     if (SUCCEEDED(::SHParseDisplayName(wPath.c_str(), nullptr, &pidl, 0, nullptr)) && pidl != nullptr)
     {
         HRESULT hr = ::SHOpenFolderAndSelectItems(pidl, 0, nullptr, 0);
         ::CoTaskMemFree(pidl);
         if (SUCCEEDED(hr)) return T3D_OK;
     }
     ```
   - 仅当 `SHOpenFolderAndSelectItems` 失败时，回退 `ShellExecuteW(nullptr, L"open", L"explorer.exe", (L"/select,\"" + wPath + L"\"").c_str(), nullptr, SW_SHOWNORMAL)`。

### 2.3 `Win32Process` 受控启动、回收与脱离启动

1. **参数与环境**：新增 `start(const ProcessStartInfo &info)` 不走旧 `UTF8ToANSI` 路径。按有效 `PATH` 解析裸工具名（含 `.exe` 补全），向 `CreateProcessW` 传绝对路径、可写 UTF-16 命令行和 `lpCurrentDirectory`。按 Microsoft CRT 规则单独引用 `argv[0]` 和每个参数，空串编码为 `""`；双引号前的 n 个反斜杠编码为 2n+1 个，结束引号前的尾部反斜杠翻倍。用 `GetEnvironmentStringsW` 获取继承快照，按不区分大小写的键覆盖、排序，构造双 NUL 结尾的环境块并指定 `CREATE_UNICODE_ENVIRONMENT`。
2. **可控生命周期**：每个任务创建独立 Job Object，设置 `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`。用 `CREATE_SUSPENDED` 创建子进程，加入 Job 后才 `ResumeThread`；后台命令行工具可加 `CREATE_NO_WINDOW`。任一步失败均终止并等待已创建的子进程、关闭句柄，不允许无监管地继续运行。
3. **输出管道**：按需分别建立 stdout / stderr 管道。用 `STARTUPINFOEXW`、`STARTF_USESTDHANDLES` 和 `PROC_THREAD_ATTRIBUTE_HANDLE_LIST` 只允许所需标准句柄继承，读端不可继承，未用的标准句柄指向有效设备。父端创建后立即关闭子端副本，两路读线程并发 `ReadFile`，按流增量解码并供 `takeOutput` 取走。优先让工具输出 UTF-8；仅对明确使用本地代码页的工具在适配器内转码。
4. **等待与清理**：`WaitForSingleObject` 分开处理 `WAIT_TIMEOUT`、`WAIT_FAILED` 与已退出。退出后在关闭句柄前缓存 `GetExitCodeProcess` 结果，不能只用 `STILL_ACTIVE` 判断存活。取消或总超时通过 `TerminateJobObject` 清理受控后代，等待并收尾读线程；残留写端造成阻塞时有界取消读取并标记截断。进程、线程、Job、管道及属性列表按所有权释放，保留终态供重复查询。
5. **独立脱离启动（`startDetached`）**：在 `T3DWin32Process.cpp` 内直接复用第 1 条的 UTF-8/NUL 校验、`PATH` 解析与 Microsoft CRT 宽字符参数编码辅助函数，构造独立可写的宽字符命令行，`lpApplicationName` 单独传未加引号的解析后路径；调用 `::CreateProcessW(wExePath.c_str(), cmdBuf.data(), nullptr, nullptr, FALSE, DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP, nullptr, wWorkDirOrNull, &si, &pi)`。创建失败立即保存 `GetLastError()` 并返回错误；成功后关闭 `pi.hThread` 与 `pi.hProcess`，不写入当前实例成员，不加入构建任务的 Job。若宿主 Job 强制随父退出，需先确认可脱离，否则报告不支持；新进程组本身不能解除 Job 约束。

---

## 3. `Win32FileDialog` 实现细节

头文件依赖（仅 `.cpp`）：`<windows.h>`、`<shobjidl.h>`。  
由于接口已命名为 `Tiny3D::IPlatformFileDialog`，内部可直接清晰使用全局 COM 接口 `::IFileOpenDialog` 与 `::IFileSaveDialog`。

### 3.1 公共辅助函数（文件内匿名命名空间）
1. **`applyCommonOptions(::IFileDialog *dlg, const FileDialogOptions &options)`**：
   - 设置标题：`if (!options.title.empty()) dlg->SetTitle(wTitle.c_str());`
   - 设置初始目录：`if (!options.initialDir.empty() && Dir::exists(options.initialDir))`，通过 `SHCreateItemFromParsingName` 创建 `IShellItem` 并调用 `dlg->SetFolder(folderItem)`（注意用 `SetFolder` 强制生效，而非容易被系统历史记忆覆盖的 `SetDefaultFolder`）；
   - 设置过滤器：将 `options.filters` 转换为 `std::vector<COMDLG_FILTERSPEC>`（持久化持有宽字符 `std::wstring` 缓冲直到 `Show()` 返回！），调用 `dlg->SetFileTypes(count, specs.data())`；
   - 设置默认文件名与扩展名：`if (!options.defaultName.empty()) dlg->SetFileName(...)`、`if (!options.defaultExt.empty()) dlg->SetDefaultExtension(...)`；
   - 解析 `HWND owner = static_cast<HWND>(options.ownerWindow);`。
2. **`extractShellItemPath(IShellItem *item)`**：
   - `item->GetDisplayName(SIGDN_FILESYSPATH, &pszPath)` → `T3D_LOCALE.UnicodeToUTF8(pszPath)` → `::CoTaskMemFree(pszPath)`。

### 3.2 四个对话框方法选项标志（必含 `FOS_NOCHANGEDIR`）

| 方法 | COM CLSID / 接口 | 必须设置的 `FILEOPENDIALOGOPTIONS` |
|------|------------------|-----------------------------------|
| `openFile` | `CLSID_FileOpenDialog` / `::IFileOpenDialog` | `FOS_FORCEFILESYSTEM \| FOS_FILEMUSTEXIST \| FOS_PATHMUSTEXIST \| FOS_NOCHANGEDIR` |
| `openFiles` | `CLSID_FileOpenDialog` / `::IFileOpenDialog` | 同上 + `FOS_ALLOWMULTISELECT`，调用 `dlg->GetResults(&items)` 遍历 `IShellItemArray` |
| `saveFile` | `CLSID_FileSaveDialog` / `::IFileSaveDialog` | `FOS_FORCEFILESYSTEM \| FOS_OVERWRITEPROMPT \| FOS_PATHMUSTEXIST \| FOS_NOCHANGEDIR` |
| `openFolder` | `CLSID_FileOpenDialog` / `::IFileOpenDialog` | `FOS_PICKFOLDERS \| FOS_FORCEFILESYSTEM \| FOS_PATHMUSTEXIST \| FOS_NOCHANGEDIR` |

---

## 4. `Win32Dir` 与 `Win32Factory` 扩展

1. **`T3DWin32Dir.cpp`**：
   - `STD_FILESYSTEM` 与原生分支均补齐声明和定义；检查 `exists`、`getAppPath` 等前置查询使用宽字符路径，避免在启动前因 ANSI 转换而误判文件缺失。
   - `isCaseSensitiveFileSystem()`：返回 `false`；
   - `resolveExecutablePath(const String &baseDir, const String &appName)`：
     - 若 `appName` 已以 `.exe` 结尾（不区分大小写）则不重复拼接，否则补 `.exe`；
     - 用 `\` 连接 `baseDir` 与 `exeName` 并返回。
   - `moveToTrash(const String &path)`（仅在 `.cpp` 引入 `<shobjidl.h>`，使用 `ScopedComInit`）：
     - 规范化为反斜杠并转 UTF-16，使用现代 Vista+ COM 接口 `::IFileOperation`（支持超长路径且不受老旧 `SHFileOperationW` `MAX_PATH` 限制）：
       - `CoCreateInstance(CLSID_FileOperation, ...)`；
       - `SetOperationFlags(FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI | FOFX_RECYCLEONDELETE)`；
       - `SHCreateItemFromParsingName(wPath.c_str(), nullptr, IID_PPV_ARGS(&shellItem))`；
       - `DeleteItem(shellItem, nullptr)` → `PerformOperations()`；
       - 检查 `GetAnyOperationsAborted(&aborted)`，成功且未中止返回 `T3D_OK`。
     - 目标卷不支持回收或无法保证可恢复时返回 `T3D_ERR_NOT_SUPPORT`，操作失败返回错误；不回退可能永久删除的 `SHFileOperationW`。
2. **`T3DWin32Factory.cpp`**：
   - `createPlatformSystemServices()` → `return T3D_NEW Win32SystemServices();`
   - `createPlatformFileDialog()` → `return T3D_NEW Win32FileDialog();`
   - `createPlatformProcess()` 继续创建 `Win32Process`。文件拖入复用公共设计 §5.3，不注册第二套 `WM_DROPFILES` 处理器。

---

## 5. Windows 专项验收清单

### 5.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 实机验证）

1. **自动化单测（`XXTests`）**：
   - 构建并运行 `PlatformDesktopTests`（含 W2 临时文件回收站、W4 独立脱离进程、W5 路径比较与 `.exe` 补全、W6 UTF-16 参数/环境回显、W7 双流并发与 Job Object 进程树回收）：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target PlatformDesktopTests
     .\source\bin\Windows\Debug\PlatformDesktopTests.exe
     ```
2. **`D:\private\TestProj` 实机交互验证（交互式系统对话框、Explorer 定位与拖放）**：
   - 启动编辑器打开 `D:\private\TestProj`（涉及回收站删除与文件拖入测试使用副本 `D:\private\TestProj_Verify`），逐项验证 W1–W8：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj -o
     ```

### 5.2 验收场景矩阵

| 编号 | 测试项 | 预期结果 |
|------|--------|----------|
| **W1** | 含中文路径与空格的 `.chm` / `.tscene` 调用 `T3D_SYSTEM_SERVICES.openFile` 与 `revealInFileManager` | 准确打开文件；资源管理器打开对应文件夹并高亮精确选中目标文件（含逗号文件名也不误切参数） |
| **W2** | 调用 `Dir::moveToTrash` 删除单个文件及非空目录 | 原路径消失，打开 Windows 回收站可见对应文件/目录并能一键还原 |
| **W3** | 调用 `openFile` / `openFiles` / `saveFile` / `openFolder`（初始目录含中文） | 每次均准确落入指定初始目录、返回完整 UTF-8 路径、`saveFile` 自动补全 `.tscene` 且覆盖已存在文件时弹确认框；**对话框关闭前后 `Dir::getCurrentPath()` 字节级一致** |
| **W4** | 调用 `Process::startDetached` 启动 `TinyPlayer`（带含空格的工程路径参数），随后关闭编辑器 | `TinyPlayer` 独立正常运行，不随编辑器退出被连带终止 |
| **W5** | `Dir::getAppExecutablePath("scc")` 与 `Dir::pathsEqual("C:/A/b.exe", "c:\\a\\B.EXE")` | 前者返回 `<AppPath>\scc.exe`，后者返回 `true` |
| **W6** | UTF-16 测试程序回显非常用汉字、空参数、嵌入引号、带空格且以反斜杠结尾的参数、CWD 及 `Path` 覆盖 | 参数逐项一致，父进程 CWD 和环境不变；不存在的程序、无效目录与工具退出 127 可区分 |
| **W7** | 两个任务同时持续写满 stdout 和 stderr，轮询后取消其中一个，另一个正常退出；再测任务总超时 | 两路日志无死锁、尾部可取；只清理目标 Job，反复执行无句柄增长，独立 `TinyPlayer` 不受影响 |
| **W8** | 资源管理器拖入多个中文文件并延迟导入；切换工程时模拟新窗口创建后加载失败 | 路径副本有效、载荷只释放一次；未收到匹配 `Ready` 时原编辑器保留 |
