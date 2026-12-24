# Platform 桌面 Shell、系统文件对话框与路径解析抽象层设计

> **任务编号**：`ED-00`（编辑器缺失菜单功能 `ED-04` / `ED-06` / `ED-11` / `ED-12` / `ED-13` / `ED-14` 的统一前置基础设施）  
> **归属模块**：`source/Platform/`（由 `platform-implementer` 落地）  
> **文档分工**：
> - **本文档（`doc/todo/platform/`）**：平台无关的纯虚接口、门面 Wrapper（Singleton）、`IFactory` / `Platform` 接入规范与编辑器去平台化调用约定；
> - **Windows 实现**：`doc/todo/windows/Platform-Desktop-Shell-And-FileDialog-Win32-Implementation-todo.md`
> - **macOS 实现**：`doc/todo/osx/Platform-Desktop-Shell-And-FileDialog-OSX-Implementation-todo.md`
> - **Linux 实现**：`doc/todo/linux/Platform-Desktop-Shell-And-FileDialog-Linux-Implementation-todo.md`
> - **Android / iOS**：工厂返回 `nullptr`，门面层统一安全降级返回 `T3D_ERR_NOT_SUPPORT` 或空值。  
> **预估工作量**：接口与门面层 0.5 人日 + 各桌面平台适配器按需并行推进  
> **文档状态**：待实施

---

## 1. 设计原则与架构铁律

1. **上层零平台分支**：`TinyEditor`、`TinyImGui`、`TinyLauncher` 等编辑器/工具层**严禁**出现 `#if defined(T3D_OS_*)` 来直接调用 OS Shell、系统文件对话框或拼接平台可执行文件后缀，也禁止直接 include `<windows.h>` / `<shellapi.h>` / `<commdlg.h>` / `<shlobj.h>` / Cocoa 头文件。
2. **严格对齐 `T3DPlatform` 既有架构模式**：
   遵循与 `IConsole`/`Console`、`ILocale`/`Locale`、`IZipAssetManager`/`ZipAssetManager` 完全一致的 **Interface → Wrapper (`Singleton`) → `IFactory` → 平台 `Adapter`** 分层：
   ```
   上层 (TinyEditor / TinyImGui / TinyLauncher)
      │  仅 #include <T3DPlatformLib.h>
      │  严禁 include Adapter/* 头文件
      ▼
   Wrapper (Singleton, 随 Platform::Platform() 构造、~Platform() 析构)
      ├── DesktopShell (T3D_DESKTOP_SHELL) ──► IDesktopShell (纯虚接口)
      ├── FileDialog   (T3D_FILE_DIALOG)   ──► IPlatformFileDialog (纯虚接口)
      └── Dir          (静态门面扩展)       ──► IDir (纯虚接口扩展)
   ```
3. **全链路 UTF-8 约定**：所有穿过 Platform 公共接口的 `String` 路径、URL、标题、过滤器名称均强制为 **UTF-8** 编码；各平台适配器在内部负责转为 UTF-16（Windows）或 `NSString`（macOS）。
4. **编码规范**：`source/Platform/` 下所有新增和修改的 C++ 源码文件均使用 **UTF-8 BOM** 编码；Singleton Wrapper 仅使用普通成员变量，不引入额外散落的 `static` 状态变量。

---

## 2. 编辑器侧跨平台能力下沉总览

下表汇总所有需要从编辑器与 UI 层下沉到 `T3DPlatform` 的能力及对应消费场景：

| 下沉能力 | Platform 门面 API | 主要消费场景（编辑器菜单/功能） | 顺带消除的现有泄漏 |
|----------|-------------------|-------------------------------|-------------------|
| 打开浏览器 URL | `T3D_DESKTOP_SHELL.openUrl(url)` | `ED-13`：`Help -> User Manual`、`About` 仓库链接 | 新增 |
| 系统默认关联打开文件/目录 | `T3D_DESKTOP_SHELL.openFile(path)` | `ED-13`：`Help -> API Document`（`.chm`/`.html`）；`ED-06`：`Assets -> Open` | 消除 `ExternalIDELauncher.cpp:33` 的 `#include <shellapi.h>` / `ShellExecuteW` |
| 文件管理器定位并高亮选中 | `T3D_DESKTOP_SHELL.revealInFileManager(path)` | `ED-06`：`Assets -> Show in Explorer` | 新增 |
| 安全移入系统回收站 | `T3D_DESKTOP_SHELL.moveToTrash(path)` | `ED-06`：`Assets -> Delete`（删除资产及 `.meta`） | 新增 |
| 启动独立外部进程（脱离父进程） | `T3D_DESKTOP_SHELL.launchDetached(exe, args, workDir)` | `ED-12`：`Build And Run` 启动 `TinyPlayer`；`ED-14`：`File -> New/Open Project` 拉起 `TinyLauncher`；打开外部 IDE | 补齐现有 `Process`（仅面向受控子进程）的脱离启动能力 |
| 系统打开/多选/保存/选目录对话框 | `T3D_FILE_DIALOG.openFile / openFiles / saveFile / openFolder` | `ED-04`：`Open Scene` / `Save As`；`ED-11`：`Import New Asset...` 多选导入；`ED-12`：`Build Settings` 选导出目录 | 彻底消除 `TinyImGui/Source/ImOpenFileDialog.cpp` 中所有 Win32 API、ANSI 260 字节上限与 CWD 篡改缺陷 |
| 解析平台可执行文件路径 | `Dir::getExecutablePath(baseDir, appName)` | `ED-11`：调 `mconv`/`imgconv`/`scc`；`ED-12`：调 `TinyPlayer`；`ED-14`：调 `TinyLauncher` | 消除 `ProjectManager.cpp:1009` 手写 `#if T3D_OS_WINDOWS/LINUX/OSX` 拼 `.exe` / `.app/Contents/MacOS/` |
| 平台路径等价比较 | `Dir::pathsEqual(lhs, rhs)` / `IDir::isCaseSensitive()` | 外部 IDE 路径比较、资产路径去重 | 消除 `ExternalIDELauncher.cpp:151` 的 `#if defined(T3D_OS_WINDOWS)` 大小写比较分支 |

> **提示**：环境变量读取已由 `T3DPlatform` 现有 `Environment::get(name)` / `Environment::has(name)`（`source/Platform/Include/SharedLibrary/T3DEnvironment.h`）提供，`ExternalIDELauncher::findVswhere()` 应直接改用 `Environment::get("ProgramFiles(x86)")`，不再调用 Win32 `GetEnvironmentVariableA`。

---

## 3. 接口一：`IDesktopShell` 与 `DesktopShell`（`T3D_DESKTOP_SHELL`）

### 3.1 纯虚接口：`source/Platform/Include/Adapter/T3DDesktopShellInterface.h`

```cpp
#ifndef __T3D_DESKTOP_SHELL_INTERFACE_H__
#define __T3D_DESKTOP_SHELL_INTERFACE_H__

#include "T3DPlatformPrerequisites.h"
#include "T3DType.h"
#include "T3DMacro.h"
#include "Memory/T3DMemory.h"

namespace Tiny3D
{
    /**
     * \brief 桌面操作系统 Shell 能力的平台适配器接口
     * \remarks 所有路径、URL 与命令行参数均约定为 UTF-8 编码。
     *          移动端（Android / iOS）工厂返回 nullptr，由 DesktopShell 返回 T3D_ERR_NOT_SUPPORT。
     */
    class IDesktopShell : public Allocator
    {
        T3D_DECLARE_INTERFACE(IDesktopShell);

    public:
        /**
         * \brief 用系统默认浏览器打开 URL（Wrapper 层已校验仅允许 http:// 或 https://）
         */
        virtual TResult openUrl(const String &url) = 0;

        /**
         * \brief 用系统默认关联应用打开本地文件或目录
         */
        virtual TResult openFile(const String &path) = 0;

        /**
         * \brief 在系统文件管理器中打开所在目录并高亮选中该文件或目录
         */
        virtual TResult revealInFileManager(const String &path) = 0;

        /**
         * \brief 将指定文件或目录移入系统回收站（而非直接永久删除）
         */
        virtual TResult moveToTrash(const String &path) = 0;

        /**
         * \brief 以脱离父进程的方式启动独立外部可执行文件（无需 wait，不随编辑器退出而终止）
         * \param [in] exePath    : 可执行文件完整路径（UTF-8）
         * \param [in] args       : 参数数组（由平台适配器安全转义/直传 argv，禁止手工拼命令行防注入）
         * \param [in] workingDir : 工作目录（空串则继承当前或使用可执行文件所在目录）
         */
        virtual TResult launchDetached(const String &exePath,
                                       const TArray<String> &args,
                                       const String &workingDir) = 0;
    };
}

#endif  /*__T3D_DESKTOP_SHELL_INTERFACE_H__*/
```

### 3.2 门面包装类：`source/Platform/Include/Shell/T3DDesktopShell.h` & `Source/Shell/T3DDesktopShell.cpp`

```cpp
#ifndef __T3D_DESKTOP_SHELL_H__
#define __T3D_DESKTOP_SHELL_H__

#include "T3DSingleton.h"
#include "T3DPlatformPrerequisites.h"
#include "Memory/T3DMemory.h"

namespace Tiny3D
{
    class IDesktopShell;

    /**
     * \brief 平台无关的桌面 Shell 服务单例
     */
    class T3D_PLATFORM_API DesktopShell : public Allocator, public Singleton<DesktopShell>
    {
    public:
        DesktopShell();
        virtual ~DesktopShell();

        bool isSupported() const { return mImpl != nullptr; }

        TResult openUrl(const String &url);
        TResult openFile(const String &path);
        TResult revealInFileManager(const String &path);
        TResult moveToTrash(const String &path);
        TResult launchDetached(const String &exePath,
                               const TArray<String> &args = {},
                               const String &workingDir = String());

    protected:
        IDesktopShell *mImpl {nullptr};
    };

    #define T3D_DESKTOP_SHELL   (Tiny3D::DesktopShell::getInstance())

    T3D_EXTERN_SINGLETON(DesktopShell)
}

#endif  /*__T3D_DESKTOP_SHELL_H__*/
```

### 3.3 `DesktopShell` 门面层统一契约（各平台无需重复实现）
- 构造时 `mImpl = T3D_PLATFORM_FACTORY.createPlatformDesktopShell();`；析构时 `T3D_SAFE_DELETE(mImpl);`；
- 任意方法调用时若 `mImpl == nullptr` → 统一返回 `T3D_ERR_NOT_SUPPORT`；
- 若核心参数 `url` / `path` / `exePath` 为空 → 统一返回 `T3D_ERR_INVALID_PARAM`；
- `openUrl`：严格校验前缀为 `http://` 或 `https://`（忽略大小写），拒绝 `file://`、任意可执行路径或控制字符，防范命令注入；
- `openFile` / `revealInFileManager` / `moveToTrash` / `launchDetached`：先校验 `Dir::exists(path)`，目标不存在时统一返回 `T3D_ERR_FILE_NOT_EXIST`。

---

## 4. 接口二：`IPlatformFileDialog` 与 `FileDialog`（`T3D_FILE_DIALOG`）

### 4.1 纯虚接口与参数结构：`source/Platform/Include/Adapter/T3DFileDialogInterface.h`

> **命名说明**：接口命名为 `IPlatformFileDialog` 而非 `IFileDialog`，彻底避免在 Windows 适配器实现中与 `<shobjidl.h>` 的全局 COM 接口 `::IFileDialog` 产生命名二义性。

```cpp
#ifndef __T3D_FILE_DIALOG_INTERFACE_H__
#define __T3D_FILE_DIALOG_INTERFACE_H__

#include "T3DPlatformPrerequisites.h"
#include "T3DType.h"
#include "T3DMacro.h"
#include "Memory/T3DMemory.h"

namespace Tiny3D
{
    /**
     * \brief 平台无关的文件类型过滤器
     * \example FileDialogFilter{ "Tiny3D Scene", "*.tscene" }
     * \example FileDialogFilter{ "Image Files", "*.png;*.jpg;*.tga;*.hdr" }
     */
    struct FileDialogFilter
    {
        String name    {}; ///< 显示名，如 "Tiny3D Scene"
        String pattern {}; ///< 分号分隔的通配符，如 "*.png;*.jpg" 或 "*.*"
    };

    /**
     * \brief 系统文件 / 文件夹对话框通用配置（所有字段均为 UTF-8）
     */
    struct FileDialogOptions
    {
        String                   title       {}; ///< 对话框标题（空则使用系统默认）
        String                   initialDir  {}; ///< 初始打开目录（UTF-8）
        String                   defaultName {}; ///< 默认文件名（主要用于 saveFile）
        String                   defaultExt  {}; ///< 自动补全的默认扩展名，不含点号，如 "tscene"
        TArray<FileDialogFilter> filters     {}; ///< 过滤器列表（空则默认所有文件）
        void                    *ownerWindow {nullptr}; ///< 可选：父窗口原生句柄（暂可为 nullptr）
    };

    /**
     * \brief 系统文件 / 文件夹对话框平台适配器接口
     */
    class IPlatformFileDialog : public Allocator
    {
        T3D_DECLARE_INTERFACE(IPlatformFileDialog);

    public:
        /// 选择单个已存在的文件；取消或失败返回空串
        virtual String openFile(const FileDialogOptions &options) = 0;

        /// 选择一个或多个已存在的文件；取消或失败返回空数组
        virtual TArray<String> openFiles(const FileDialogOptions &options) = 0;

        /// 选择保存文件路径（含覆盖确认与默认扩展名补全）；取消或失败返回空串
        virtual String saveFile(const FileDialogOptions &options) = 0;

        /// 选择目录；取消或失败返回空串
        virtual String openFolder(const FileDialogOptions &options) = 0;
    };
}

#endif  /*__T3D_FILE_DIALOG_INTERFACE_H__*/
```

### 4.2 门面包装类：`source/Platform/Include/Shell/T3DFileDialog.h` & `Source/Shell/T3DFileDialog.cpp`

```cpp
#ifndef __T3D_FILE_DIALOG_H__
#define __T3D_FILE_DIALOG_H__

#include "T3DSingleton.h"
#include "T3DPlatformPrerequisites.h"
#include "Adapter/T3DFileDialogInterface.h"
#include "Memory/T3DMemory.h"

namespace Tiny3D
{
    /**
     * \brief 平台无关的系统文件/文件夹对话框单例
     */
    class T3D_PLATFORM_API FileDialog : public Allocator, public Singleton<FileDialog>
    {
    public:
        FileDialog();
        virtual ~FileDialog();

        bool isSupported() const { return mImpl != nullptr; }

        String openFile(const FileDialogOptions &options = {});
        TArray<String> openFiles(const FileDialogOptions &options = {});
        String saveFile(const FileDialogOptions &options = {});
        String openFolder(const FileDialogOptions &options = {});

    protected:
        IPlatformFileDialog *mImpl {nullptr};
    };

    #define T3D_FILE_DIALOG     (Tiny3D::FileDialog::getInstance())

    T3D_EXTERN_SINGLETON(FileDialog)
}

#endif  /*__T3D_FILE_DIALOG_H__*/
```

### 4.3 `FileDialog` 门面层统一契约
- `mImpl == nullptr` 时安全返回 `String()` / `TArray<String>()`；
- **进程当前工作目录（CWD）不可变保证**：无论用户浏览到哪个目录，对话框关闭后进程的 `Dir::getCurrentPath()` **绝对不能被改变**（各平台实现必须显式保障）；
- 所有返回路径均经规范化为 UTF-8 绝对路径。

---

## 5. 接口三：`IDir` / `Dir` 轻量跨平台路径增强

在现有 `source/Platform/Include/Adapter/T3DDirInterface.h` 与 `Include/IO/T3DDir.h` 上补充 2 个高频辅助方法，彻底消灭上层针对 `.exe` / `.app` 与路径大小写的条件编译：

1. **`IDir` 新增 2 个虚方法**（可在 `IDir` 中提供默认实现或在各平台 `Adapter` 实现）：
   ```cpp
   /// 当前平台默认文件系统是否大小写敏感（Windows/macOS APFS 默认 false，Linux true）
   virtual bool isCaseSensitiveFileSystem() const = 0;

   /// 按平台惯例解析基目录下的可执行文件完整路径
   /// 例：baseDir="/bin", appName="scc"
   ///  - Windows → "/bin\\scc.exe"
   ///  - macOS   → 优先探测 "/bin/scc.app/Contents/MacOS/scc"，不存在则回退 "/bin/scc"
   ///  - Linux   → "/bin/scc"
   virtual String resolveExecutablePath(const String &baseDir, const String &appName) const = 0;
   ```
2. **`Dir` 静态门面新增**：
   ```cpp
   static bool isCaseSensitiveFileSystem();
   static String getExecutablePath(const String &baseDir, const String &appName);
   static String getAppExecutablePath(const String &appName); // 便捷重载：以 Dir::getAppPath() 为 baseDir
   static bool pathsEqual(const String &lhs, const String &rhs);
   ```

---

## 6. `IFactory`、`Platform` 与 `T3DPlatformLib.h` 集成规范

1. **`source/Platform/Include/Adapter/T3DFactoryInterface.h`**：
   - 前向声明 `class IDesktopShell;`、`class IPlatformFileDialog;`；
   - 在 `IFactory` 中新增：
     ```cpp
     virtual IDesktopShell *createPlatformDesktopShell() = 0;
     virtual IPlatformFileDialog *createPlatformFileDialog() = 0;
     ```
2. **各平台 Factory 职责**：
   - `Win32Factory` / `OSXFactory` / `LinuxFactory`：分别构造对应桌面平台 Adapter（详见对应平台文档）；
   - `AndroidFactory` / `iOSFactory`：两个工厂方法均返回 `nullptr`。
3. **`source/Platform/Include/T3DPlatform.h` & `Source/T3DPlatform.cpp`**：
   - 新增私有成员：`DesktopShell *mDesktopShell {nullptr};`、`FileDialog *mFileDialog {nullptr};`；
   - 构造顺序：置于 `mLocale = T3D_NEW Locale();` **之后**（Windows 实现依赖 `T3D_LOCALE` 做 UTF-8/UTF-16 转换）；
   - 析构顺序：置于 `T3D_SAFE_DELETE(mLocale);` **之前**。
4. **`source/Platform/Include/T3DPlatformLib.h`**：
   新增公开导出头文件：
   ```cpp
   #include <Shell/T3DDesktopShell.h>
   #include <Shell/T3DFileDialog.h>
   ```
5. **`source/Platform/CMakeLists.txt`**：
   新增 `Include/Shell/*.h` 与 `Source/Shell/*.cpp` 分组；各平台具体 Adapter 源文件接入方式见对应平台实现文档。

---

## 7. 编辑器与 UI 层的去平台化同步改造

当接口层与目标桌面平台适配器就绪后，同步完成以下 3 处去平台化清理：

1. **`source/Editor/TinyImGui/Source/ImOpenFileDialog.cpp`**：
   - 彻底删除全部 `#if defined(T3D_OS_*)` 与 `<windows.h>` / `<commdlg.h>` / `<shlobj.h>` / `<shellapi.h>`；
   - 内部改为一行转发给 `T3D_FILE_DIALOG.openFolder(...)` / `openFile(...)`；新代码统一直接调用 `T3D_FILE_DIALOG`。
2. **`source/Editor/TinyEditor/ExternalIDELauncher.cpp`**：
   - `openWithShell()` 改调 `T3D_DESKTOP_SHELL.openFile(slnPath)`；
   - `pathsEqual()` 改调 `Dir::pathsEqual(a, b)`；
   - `findVswhere()` 改调 `Environment::get("ProgramFiles(x86)")`（移除 `<windows.h>` / `<shellapi.h>`）。
3. **`source/Editor/TinyEditor/ProjectManager.cpp:1009`**：
   - 替换 `#if defined(T3D_OS_WINDOWS/LINUX/OSX)` 拼接 `scc` 路径的逻辑为一行 `Dir::getAppExecutablePath("scc")`；后续 `ED-11`（`mconv`/`imgconv`/`scc`）、`ED-12`（`TinyPlayer`）、`ED-14`（`TinyLauncher`）全部复用同一调用。

---

## 8. 跨平台接口层文件清单与验收

| 文件路径 | 类型 | 说明 |
|----------|------|------|
| `source/Platform/Include/Adapter/T3DDesktopShellInterface.h` | 新增 | `IDesktopShell` 纯虚接口 |
| `source/Platform/Include/Adapter/T3DFileDialogInterface.h` | 新增 | `FileDialogFilter`、`FileDialogOptions`、`IPlatformFileDialog` |
| `source/Platform/Include/Shell/T3DDesktopShell.h` & `Source/Shell/T3DDesktopShell.cpp` | 新增 | `DesktopShell` (`T3D_DESKTOP_SHELL`) 单例门面与公共校验 |
| `source/Platform/Include/Shell/T3DFileDialog.h` & `Source/Shell/T3DFileDialog.cpp` | 新增 | `FileDialog` (`T3D_FILE_DIALOG`) 单例门面 |
| `source/Platform/Include/Adapter/T3DDirInterface.h`、`Include/IO/T3DDir.h`、`Source/IO/T3DDir.cpp` | 修改 | 增加 `isCaseSensitiveFileSystem`、`resolveExecutablePath`、`pathsEqual` |
| `source/Platform/Include/Adapter/T3DFactoryInterface.h`、`Include/T3DPlatform.h`、`Source/T3DPlatform.cpp`、`Include/T3DPlatformLib.h` | 修改 | 工厂接入、单例生命周期管理与统一导出 |
| `source/Platform/Include/Adapter/Android/T3DAndroidFactory.h` / `.cpp` & `iOS/T3DiOSFactory.h` / `.cpp` | 修改 | 返回 `nullptr` 安全桩，确保移动端编译通过 |
| `source/Editor/TinyImGui/Source/ImOpenFileDialog.cpp`、`TinyEditor/ExternalIDELauncher.cpp`、`TinyEditor/ProjectManager.cpp` | 重构 | 移除已下沉的 OS 原生调用，统一改为调用 `T3DPlatform` |

### 通用验收标准
- `TinyEditor` 与 `TinyImGui` 中检索 `<commdlg.h>` / `<shlobj.h>` / `<shellapi.h>` 零命中；
- `T3D_DESKTOP_SHELL.openUrl("cmd.exe")` 等非 HTTP/HTTPS 字符串在门面层被统一拦截并返回 `T3D_ERR_INVALID_PARAM`；
- Android / iOS 工厂返回 `nullptr` 时调用所有门面方法零崩溃、安全返回 `T3D_ERR_NOT_SUPPORT` 或空串；
- 具体平台功能验收详见各平台实现文档（Windows / macOS / Linux）。
