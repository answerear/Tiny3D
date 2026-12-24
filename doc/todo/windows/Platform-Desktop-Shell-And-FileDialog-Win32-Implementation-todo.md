# Platform 桌面 Shell、系统文件对话框与路径解析 — Windows (Win32) 实现计划

> **对应接口设计**：`doc/todo/platform/Platform-Desktop-Shell-And-FileDialog-Interface-Design-todo.md`  
> **归属模块**：`source/Platform/Include/Adapter/Windows/` & `source/Platform/Source/Adapter/Windows/`  
> **编码规范**：所有新增/修改的 `.h` / `.cpp` 均使用 **UTF-8 BOM** 编码；路径与字符串全部经 `T3D_LOCALE.UTF8ToUnicode` / `UnicodeToUTF8` 完成 UTF-8 ↔ UTF-16 转换，严禁使用 ANSI 版本 Win32 API。  
> **预估工作量**：0.8 人日  
> **文档状态**：待实施

---

## 1. 新增与修改文件清单

| 文件路径 | 性质 | 职责 |
|----------|------|------|
| `source/Platform/Include/Adapter/Windows/T3DWin32DesktopShell.h` | 新增 | `Win32DesktopShell : public IDesktopShell` |
| `source/Platform/Source/Adapter/Windows/T3DWin32DesktopShell.cpp` | 新增 | Win32 Shell 实现（`ShellExecuteW`、`SHOpenFolderAndSelectItems`、`IFileOperation`、`CreateProcessW`） |
| `source/Platform/Include/Adapter/Windows/T3DWin32FileDialog.h` | 新增 | `Win32FileDialog : public IPlatformFileDialog` |
| `source/Platform/Source/Adapter/Windows/T3DWin32FileDialog.cpp` | 新增 | Windows COM 现代文件对话框实现（`::IFileOpenDialog` / `::IFileSaveDialog`） |
| `source/Platform/Include/Adapter/Windows/T3DWin32Dir.h` & `Source/.../T3DWin32Dir.cpp` | 修改 | 实现 `isCaseSensitiveFileSystem()` 与 `resolveExecutablePath()` |
| `source/Platform/Include/Adapter/Windows/T3DWin32Factory.h` & `Source/.../T3DWin32Factory.cpp` | 修改 | 实现 `createPlatformDesktopShell()` 与 `createPlatformFileDialog()` |
| `source/Platform/CMakeLists.txt` | 修改 | Windows 分支加入新增文件，确认链接 `ole32`、`shell32`、`shlwapi` |

---

## 2. `Win32DesktopShell` 实现细节

头文件依赖（仅限 `.cpp` 内引入，绝不泄漏到公开头）：`<windows.h>`、`<shellapi.h>`、`<shlobj.h>`、`<shobjidl.h>`。

### 2.1 COM 初始化 RAII 守卫（文件内部局部类）
在 `T3DWin32DesktopShell.cpp` 与 `T3DWin32FileDialog.cpp` 内部定义局部 RAII 守卫 `ScopedComInit`：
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
3. **`moveToTrash(const String &path)`**：
   - 优先使用现代 Vista+ COM 接口 `::IFileOperation`（支持超长路径且不会受老旧 `SHFileOperationW` MAX_PATH 限制）：
     - `CoCreateInstance(CLSID_FileOperation, ...)`；
     - `SetOperationFlags(FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI | FOFX_RECYCLEONDELETE)`；
     - `SHCreateItemFromParsingName(wPath.c_str(), nullptr, IID_PPV_ARGS(&shellItem))`；
     - `DeleteItem(shellItem, nullptr)` → `PerformOperations()`；
     - 检查 `GetAnyOperationsAborted(&aborted)`，成功且未中止返回 `T3D_OK`。
   - 兜底兼容：若 COM 创建失败，回退 `SHFileOperationW`（`FO_DELETE` + `FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT`，构造以**双 `\0`** 结尾的宽字符串缓冲）。
4. **`launchDetached(const String &exePath, const TArray<String> &args, const String &workingDir)`**：
   - 严格按 Windows `CommandLineToArgvW` 逆规则（反斜杠 + 双引号转义）将 `exePath` 与 `args` 拼接为宽字符命令行缓冲（可变 `std::vector<wchar_t>`，因为 `CreateProcessW` 要求 `lpCommandLine` 可写）；
   - 调用 `::CreateProcessW(wExePath.c_str(), cmdBuf.data(), nullptr, nullptr, FALSE, DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP, nullptr, wWorkDirOrNull, &si, &pi)`；
   - 启动成功后立刻关闭 `pi.hThread` 与 `pi.hProcess`（脱离父进程生命周期），返回 `T3D_OK`。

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
   - `isCaseSensitiveFileSystem()`：返回 `false`；
   - `resolveExecutablePath(const String &baseDir, const String &appName)`：
     - 若 `appName` 已以 `.exe` 结尾（不区分大小写）则不重复拼接，否则补 `.exe`；
     - 用 `\` 连接 `baseDir` 与 `exeName` 并返回。
2. **`T3DWin32Factory.cpp`**：
   - `createPlatformDesktopShell()` → `return T3D_NEW Win32DesktopShell();`
   - `createPlatformFileDialog()` → `return T3D_NEW Win32FileDialog();`

---

## 5. Windows 专项验收清单

| 编号 | 测试项 | 预期结果 |
|------|--------|----------|
| **W1** | 含中文路径与空格的 `.chm` / `.tscene` 调用 `openFile` 与 `revealInFileManager` | 准确打开文件；资源管理器打开对应文件夹并高亮精确选中目标文件（含逗号文件名也不误切参数） |
| **W2** | 调用 `moveToTrash` 删除单个文件及非空目录 | 原路径消失，打开 Windows 回收站可见对应文件/目录并能一键还原 |
| **W3** | 调用 `openFile` / `openFiles` / `saveFile` / `openFolder`（初始目录含中文） | 每次均准确落入指定初始目录、返回完整 UTF-8 路径、`saveFile` 自动补全 `.tscene` 且覆盖已存在文件时弹确认框；**对话框关闭前后 `Dir::getCurrentPath()` 字节级一致** |
| **W4** | 调用 `launchDetached` 启动 `TinyPlayer`（带含空格的工程路径参数），随后关闭编辑器 | `TinyPlayer` 独立正常运行，不随编辑器退出被连带终止 |
| **W5** | `Dir::getAppExecutablePath("scc")` 与 `Dir::pathsEqual("C:/A/b.exe", "c:\\a\\B.EXE")` | 前者返回 `<AppPath>\scc.exe`，后者返回 `true` |
