# Platform 系统服务、文件对话框、路径与回收站、受控进程与文件拖放设计

> **任务编号**：`ED-00`（`ED-11` / `ED-09` / `ED-19` / `ED-20` / `ED-03` / `ED-21` / `ED-17` 的统一前置基础设施）
> **归属模块**：`source/Platform/`（由 `platform-implementer` 落地）  
> **文档分工**：
> - **本文档（`doc/todo/platform/`）**：公共接口、门面、工厂接入、进程及事件生命周期、编辑器调用与验收的唯一契约；各桌面文档只补实现与专项测试。
> - **Windows 实现**：`doc/todo/windows/Platform-Desktop-Shell-And-FileDialog-Win32-Implementation-todo.md`
> - **macOS 实现**：`doc/todo/osx/Platform-Desktop-Shell-And-FileDialog-OSX-Implementation-todo.md`
> - **Linux 实现**：`doc/todo/linux/Platform-Desktop-Shell-And-FileDialog-Linux-Implementation-todo.md`
> - **Android / iOS**：仅新增系统服务、对话框工厂返回 `nullptr`（后续移动端可按需在 `ISystemServices` 中补齐 `openUrl`），`UnixDir::moveToTrash` 默认返回 `T3D_ERR_NOT_SUPPORT`；不移除既有进程和事件能力。
> **预估工作量**：原接口与门面层 0.5 人日不含受控进程、拖放及调用方迁移，需另估。
> **文档状态**：待实施

---

## 1. 设计原则与架构铁律

1. **上层零平台分支**：`TinyEditor`、`TinyImGui`、`TinyLauncher` 不按 OS 分支调用系统打开/文件管理器、回收站、文件对话框、进程/管道、文件拖放 API 或拼接可执行文件后缀；不为此引入原生头文件、访问平台句柄或管理事件内存。
2. **严格对齐 `T3DPlatform` 既有架构模式**：
   遵循 `IZipAssetManager`/`ZipAssetManager` 的 **Interface → Wrapper → `IFactory` → Adapter** 分层。只有新增的两项全局服务使用 Singleton；复用已有 `Dir`、`Process` 和应用事件分发链。
   ```
   上层 (TinyEditor / TinyImGui / TinyLauncher)
      │  仅 #include <T3DPlatformLib.h>
      │  严禁 include Adapter/* 头文件
      ▼
   Wrapper（通过 IFactory 创建对应实现）
      ├── SystemServices (T3D_SYSTEM_SERVICES) ──► ISystemServices
      ├── FileDialog     (T3D_FILE_DIALOG)     ──► IPlatformFileDialog
      ├── Dir            (静态门面扩展)         ──► IDir
      ├── Process        (实例 + 静态脱离启动)  ──► IProcess
      └── WindowApplication (已有事件链)        ──► IApplication
   ```
3. **全链路 UTF-8 约定**：路径、URL、标题、过滤器、参数、环境及日志文本均为 **UTF-8**；原生编码转换只在适配器内进行。
4. **编码规范**：`source/Platform/` 下所有新增和修改的 C++ 源码文件均使用 **UTF-8（无 BOM）** 编码（MSVC 已统一启用 `/utf-8`）；Singleton Wrapper 仅使用普通成员变量，不引入额外散落的 `static` 状态变量。

---

## 2. 编辑器侧跨平台能力下沉总览

下表汇总所有需要从编辑器与 UI 层下沉到 `T3DPlatform` 的能力及对应消费场景：

| 下沉能力 | Platform 门面 API | 主要消费场景（编辑器菜单/功能） | 顺带消除的现有泄漏 |
|----------|-------------------|-------------------------------|-------------------|
| 打开浏览器 URL | `T3D_SYSTEM_SERVICES.openUrl(url)` | `ED-03`：`Help -> User Manual`、`About` 仓库链接 | 新增 |
| 系统默认关联打开文件/目录 | `T3D_SYSTEM_SERVICES.openFile(path)` | `ED-03`：`Help -> API Document`（`.chm`/`.html`）；`ED-09`：`Assets -> Open` | 消除 `ExternalIDELauncher.cpp` 的 `#include <shellapi.h>` / `ShellExecuteW` |
| 文件管理器定位并高亮选中 | `T3D_SYSTEM_SERVICES.revealInFileManager(path)` | `ED-09`：`Assets -> Show in Explorer` | 新增 |
| 安全移入系统回收站 | `Dir::moveToTrash(path)` | `ED-09`：`Assets -> Delete`（删除资产及 `.meta`） | 新增 |
| 独立启动 | `Process::startDetached(exe, args, workDir)` | `ED-20` 启动 `TinyPlayer`；`ED-21` 启动 `TinyLauncher` / 新 `TinyEditor`；外部 IDE | 不再通过销毁临时 `Process` 模拟脱离；启动成功不表示工程就绪 |
| 受控子进程 | `Process::start(const ProcessStartInfo &)` | `ED-17` 的 `EditorTaskManager` 调度 `ED-19` 转换、`ED-20` 构建及 CMake、vswhere 等工具 | 替换命令字符串、`CreateProcessA` / `popen` 和编辑器自管管道 |
| 系统文件拖入 | 既有 `APP_DROPFILE` / `AppDropEvent` | `EditorApp::processEvents` 复制路径，交给 `ED-19` 导入 | 不新增平台专用拖放接口，平台统一释放 |
| 系统打开/多选/保存/选目录对话框 | `T3D_FILE_DIALOG.openFile / openFiles / saveFile / openFolder` | `ED-11`：`Open Scene` / `Save As`；`ED-19`：`Import New Asset...` 多选导入；`ED-20`：`Build Settings` 选导出目录 | 彻底消除 `TinyImGui/Source/ImOpenFileDialog.cpp` 中所有 Win32 API、ANSI 260 字节上限与 CWD 篡改缺陷 |
| 解析平台可执行文件路径 | `Dir::getExecutablePath(baseDir, appName)` | `ED-19`：调 `mconv`/`imgconv`/`scc`；`ED-20`：调 `TinyPlayer`；`ED-21`：调 `TinyLauncher` / `TinyEditor` | 消除 `ProjectManager.cpp` 拼平台后缀和 `LocalProjectsView.cpp` 写死 `TinyEditor.exe` |
| 平台路径等价比较 | `Dir::pathsEqual(lhs, rhs)` / `Dir::isCaseSensitiveFileSystem()` | 外部 IDE 路径比较、资产路径去重 | 消除 `ExternalIDELauncher.cpp` 的大小写比较分支 |

> **提示**：环境变量读取已由 `T3DPlatform` 现有 `Environment::get(name)` / `Environment::has(name)`（`source/Platform/Include/SharedLibrary/T3DEnvironment.h`）提供，`ExternalIDELauncher::findVswhere()` 应直接改用 `Environment::get("ProgramFiles(x86)")`，不再调用 Win32 `GetEnvironmentVariableA`。

---

## 3. 接口一：`ISystemServices` 与 `SystemServices`（`T3D_SYSTEM_SERVICES`）

### 3.1 纯虚接口：`source/Platform/Include/Adapter/T3DSystemServicesInterface.h`

```cpp
#ifndef __T3D_SYSTEM_SERVICES_INTERFACE_H__
#define __T3D_SYSTEM_SERVICES_INTERFACE_H__

#include "T3DPlatformPrerequisites.h"
#include "T3DType.h"
#include "T3DMacro.h"
#include "Memory/T3DMemory.h"

namespace Tiny3D
{
    /**
     * \brief 操作系统外部打开与文件管理器定位服务的平台适配器接口
     * \remarks 所有路径与 URL 均约定为 UTF-8 编码。
     *          移动端（Android / iOS）当前工厂返回 nullptr，由 SystemServices 返回 T3D_ERR_NOT_SUPPORT；
     *          后续移动端按需实现适配器时可支持 openUrl，其余桌面能力返回 T3D_ERR_NOT_SUPPORT。
     */
    class ISystemServices : public Allocator
    {
        T3D_DECLARE_INTERFACE(ISystemServices);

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
    };
}

#endif  /*__T3D_SYSTEM_SERVICES_INTERFACE_H__*/
```

### 3.2 门面包装类：`source/Platform/Include/System/T3DSystemServices.h` & `Source/System/T3DSystemServices.cpp`

```cpp
#ifndef __T3D_SYSTEM_SERVICES_H__
#define __T3D_SYSTEM_SERVICES_H__

#include "T3DSingleton.h"
#include "T3DPlatformPrerequisites.h"
#include "Memory/T3DMemory.h"

namespace Tiny3D
{
    class ISystemServices;

    /**
     * \brief 平台无关的系统外部打开与文件管理器定位服务单例
     */
    class T3D_PLATFORM_API SystemServices : public Allocator, public Singleton<SystemServices>
    {
    public:
        SystemServices();
        virtual ~SystemServices();

        bool isSupported() const { return mImpl != nullptr; }

        TResult openUrl(const String &url);
        TResult openFile(const String &path);
        TResult revealInFileManager(const String &path);

    protected:
        ISystemServices *mImpl {nullptr};
    };

    #define T3D_SYSTEM_SERVICES     (Tiny3D::SystemServices::getInstance())

    T3D_EXTERN_SINGLETON(SystemServices)
}

#endif  /*__T3D_SYSTEM_SERVICES_H__*/
```

### 3.3 `SystemServices` 门面层统一契约（各平台无需重复实现）
- 构造时 `mImpl = T3D_PLATFORM_FACTORY.createPlatformSystemServices();`；析构时 `T3D_SAFE_DELETE(mImpl);`；
- 任意方法调用时若 `mImpl == nullptr` → 统一返回 `T3D_ERR_NOT_SUPPORT`；
- 若核心参数 `url` / `path` 为空 → 统一返回 `T3D_ERR_INVALID_PARAM`；
- `openUrl`：严格校验前缀为 `http://` 或 `https://`（忽略大小写），拒绝 `file://`、任意可执行路径或控制字符，防范命令注入；
- `openFile` / `revealInFileManager`：目标不存在返回 `T3D_ERR_FILE_NOT_EXIST`。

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

### 4.2 门面包装类：`source/Platform/Include/Dialog/T3DFileDialog.h` & `Source/Dialog/T3DFileDialog.cpp`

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

## 5. 复用既有路径、进程与事件接口

### 5.1 接口三：`IDir` / `Dir` 跨平台路径增强与回收站

1. **`IDir` 新增 3 个纯虚方法**（桌面实现见各自文档；`UnixDir` 为移动派生类提供默认实现：区分大小写、按原生分隔符拼接裸文件名、`moveToTrash` 默认返回 `T3D_ERR_NOT_SUPPORT`）：
   ```cpp
   /// 当前平台默认文件系统是否大小写敏感（Windows/macOS APFS 默认 false，Linux true）
   virtual bool isCaseSensitiveFileSystem() const = 0;

   /// 按平台惯例解析基目录下的可执行文件完整路径
   /// 例：baseDir="/bin", appName="scc"
   ///  - Windows → "/bin\\scc.exe"
   ///  - macOS   → 优先探测 "/bin/scc.app/Contents/MacOS/scc"，不存在则回退 "/bin/scc"
   ///  - Linux   → "/bin/scc"
   virtual String resolveExecutablePath(const String &baseDir, const String &appName) const = 0;

   /// 将指定文件或目录移入系统回收站（而非直接永久删除）；不支持的环境返回 T3D_ERR_NOT_SUPPORT
   virtual TResult moveToTrash(const String &path) = 0;
   ```
2. **`Dir` 静态门面新增**：
   ```cpp
   static bool isCaseSensitiveFileSystem();
   static String getExecutablePath(const String &baseDir, const String &appName);
   static String getAppExecutablePath(const String &appName); // 便捷重载：以 Dir::getAppPath() 为 baseDir
   static bool pathsEqual(const String &lhs, const String &rhs);
   static TResult moveToTrash(const String &path);
   ```
   `getExecutablePath` 委托 `IDir::resolveExecutablePath`，返回候选路径，不保证可运行。`pathsEqual` 先按平台规则规范分隔符和路径，再依据 `isCaseSensitiveFileSystem()` 比较；不据此判断符号链接的文件身份。`moveToTrash` 在门面层统一校验：`path` 为空返回 `T3D_ERR_INVALID_PARAM`，目标不存在返回 `T3D_ERR_FILE_NOT_EXIST`，平台 `IDir` 未创建返回 `T3D_ERR_NOT_SUPPORT`；任何平台实现均**不得**自行回退为永久删除。

### 5.2 接口四：扩展已有 `IProcess` / `Process`，不另建进程单例

**现状**：`Process::start(exePath, cmdLine)` 接收整串命令。Windows 将 UTF-8 转 ANSI；POSIX 按空格等空白切分（当前实现支持部分引号和转义），且 `fork` 成功就返回，无法区分 `exec` 失败与工具退出 127。`CppBuildSystem::runCommand` 又直接用 `CreateProcessA` / `popen`。保留旧重载兼容既有调用；以下契约针对新重载，禁止将数组拼成字符串再转发旧接口。

```cpp
// Include/Process/T3DProcess.h，Tiny3D 命名空间
struct ProcessStartInfo
{
    String exePath;
    TArray<String> args;
    String workingDir;
    bool inheritEnvironment {true};
    TMap<String, String> environment;
    bool captureStdout {false};
    bool captureStderr {false};
};

struct ProcessOutput
{
    String stdoutText;
    String stderrText;
    bool truncated {false};
};

// Process 的实例方法；IProcess 对应增加同签名纯虚方法，前向声明上述结构
TResult start(const ProcessStartInfo &info);
TResult takeOutput(ProcessOutput &out);

// 独立脱离启动的静态门面；IProcess 对应增加同签名纯虚方法
static TResult startDetached(const String &exePath,
                             const TArray<String> &args = {},
                             const String &workingDir = String());

// 沿用已有方法
TResult wait(uint32_t timeout = -1);
TResult terminate(int32_t exitCode);
uint32_t getExitCode() const;
```

1. **启动输入**：`exePath` 不带引号，优先传绝对路径；也允许裸工具名（如 `cmake`、`xdg-open`），仅从子进程有效 `PATH` 的绝对目录解析，找不到即失败。`args` 不含 `argv[0]`，每项一个原始参数，保留空串、空格、引号、反斜杠和特殊字符，不预转义、不经 Shell。`workingDir` 为绝对目录或空串（继承）。环境在启动时复制，`inheritEnvironment=false` 从空环境开始，按系统键名规则覆盖，空值仍为已设置。不得临时修改父进程 CWD 或环境；非法 UTF-8、嵌入 NUL、空环境键或键含 `=` 返回 `T3D_ERR_INVALID_PARAM`。
2. **启动结果**：一个实例同时只允许一个受控任务。`start` 仅在系统确认启动后返回 `T3D_OK`，不等待工具退出。空 `exePath` 返回 `T3D_ERR_INVALID_PARAM`，目标缺失返回 `T3D_ERR_FILE_NOT_EXIST`；目录设置、权限、管道、创建或执行失败返回 `T3D_ERR_PROCESS_CREATED`，记录失败阶段与系统原因并回收已创建的资源，不生成虚假退出码。运行中重复启动返回 `T3D_ERR_FAIL`，不破坏原任务。
3. **输出**：从启动起独立、并发排空已启用的 stdout / stderr，禁止先等待退出或读完一路才读另一路。各流按原序增量解码 UTF-8，保留跨块字符，非法序列替换并记录；不承诺跨流顺序。`takeOutput` 非阻塞地取走两路未读文本并清空本批，无新数据或未捕获时返回 `T3D_OK` 和空文本，读取出错返回 `T3D_ERR_FAIL`。每路有界缓存，溢出标记 `truncated` 并继续排空；关键结果被截断不得当成完整数据。终态后仍能取最后一批。
4. **等待与退出码**：`wait(0)` 非阻塞轮询，正值为毫秒，`(uint32_t)-1` 无限等待。单次 `T3D_ERR_TIMEOUT` 只表示尚未结束，不能丢弃实例；`T3D_OK` 表示已回收、输出已收尾，不等于工具成功。仅此后读取缓存的 `getExitCode()`；正常退出 0 为成功，非零（包括 127）为工具失败。等待系统错误单独上报，不当成超时。
5. **取消和超时回收**：任务所有者串行调用进程方法，以短时 `wait` 检查取消请求和任务总截止时间。取消、到期或关闭时调用 `terminate(exitCode)`，终止该任务及受控后代，确认退出、回收并结束读端，再取尾部日志；新重载下成功终止后 `wait` 可重复确认终态。自然退出竞态保留实际退出码，终止失败须报告并继续负责回收。后代持有管道时限制收尾时长，必要时标记截断。析构对未回收的新式受控任务兜底清理，不改变旧重载的析构语义。任务层分别记录启动失败、等待失败、非零退出、取消、总超时，不用合成退出码反推原因。
6. **独立脱离启动（`startDetached`）**：作为 `Process` 的静态门面（不混入 `ProcessStartInfo`，避免受控实例状态机分裂）。门面内部按需调用 `T3D_PLATFORM_FACTORY.createPlatformProcess()` 创建临时 `IProcess`，执行 `startDetached` 后立即释放，不引入散落 `static` 状态变量；工厂返回 `nullptr` 或未支持的移动端返回 `T3D_ERR_NOT_SUPPORT`。`exePath`、`args`、`workingDir` 遵守第 1、2 条的传值、校验与错误码规则（应用层启动器优先传 `Dir::getExecutablePath` 解析出的绝对路径，也允许按有效 `PATH` 解析裸命令名）。只在系统确认启动后返回 `T3D_OK`，随后彻底脱离父进程，不提供等待、输出、退出码或取消，不加入受控任务进程组/Job 终止范围，不随父进程退出而终止；`T3D_OK` 不代表应用就绪、任务完成或工程已打开（见 §7）。

### 5.3 既有文件拖放事件的所有权

- 复用 `Application/T3DAppEvents.h` 的 `APP_DROPFILE`、`AppEvent::drop`（`AppDropEvent`），不改布局、不新增事件源。`drop.file` 为本次同步派发期间借用的只读 UTF-8 指针；拷贝 `AppEvent` 本身不会复制路径。
- `SDLApplication::pollEvents` 在取出事件后立刻建立作用域清理，按原顺序调用 `notifyEventListeners` 和 `processEvents`。派发结束由 Platform 对 `APP_DROPFILE` / `APP_DROPTEXT` 的非空载荷统一 `SDL_free` **恰好一次**，覆盖忽略、提前退出和 `break`；`APP_DROPBEGIN` / `APP_DROPCOMPLETED` 无文件载荷。监听器、窗口层及编辑器均不释放。
- `EditorApp::processEvents(const AppEvent &event)` 按 `windowID` 筛选目标窗口，仅对 `APP_DROPFILE` 的非空、非空串路径立即深拷贝为 `String`。多文件按事件顺序收集副本，走与文件对话框相同的导入校验和任务队列；不得缓存指针、跨线程传递浅拷贝或在回调内阻塞等待导入。三端均不另写原生拖放分支。

---

## 6. `IFactory`、`Platform` 与 `T3DPlatformLib.h` 集成规范

1. **`source/Platform/Include/Adapter/T3DFactoryInterface.h`**：
   - 前向声明 `class ISystemServices;`、`class IPlatformFileDialog;`；
   - 在 `IFactory` 中新增：
     ```cpp
     virtual ISystemServices *createPlatformSystemServices() = 0;
     virtual IPlatformFileDialog *createPlatformFileDialog() = 0;
     ```
2. **各平台 Factory 职责**：
   - `Win32Factory` / `OSXFactory` / `LinuxFactory`：分别构造对应桌面平台 Adapter（详见对应平台文档）；
   - `AndroidFactory` / `iOSFactory`：两个新增工厂方法当前均返回 `nullptr`（后续移动端按需补齐 `ISystemServices::openUrl` 时再接入对应适配器）。
   - `Process` 仍由实例构造时调用已有 `createPlatformProcess()`。Windows、macOS 沿用原实现，Linux 补接 `PosixProcess`。保留 Android 的 `PosixProcess` 旧能力；iOS 缺失的进程工厂补空实现。未支持新重载的移动端返回 `T3D_ERR_NOT_SUPPORT`，不得退回字符串执行。
3. **`source/Platform/Include/T3DPlatform.h` & `Source/T3DPlatform.cpp`**：
   - 新增私有成员：`SystemServices *mSystemServices {nullptr};`、`FileDialog *mFileDialog {nullptr};`；
   - 构造顺序：置于 `mLocale = T3D_NEW Locale();` **之后**（Windows 实现依赖 `T3D_LOCALE` 做 UTF-8/UTF-16 转换）；
   - 析构顺序：置于 `T3D_SAFE_DELETE(mLocale);` **之前**。
4. **`source/Platform/Include/T3DPlatformLib.h`**：
   新增公开导出头文件：
   ```cpp
   #include <System/T3DSystemServices.h>
   #include <Dialog/T3DFileDialog.h>
   ```
   已导出 `Process/T3DProcess.h`、`Application/T3DAppEvents.h`、`IO/T3DDir.h` 及错误定义；不公开具体适配器。两项单例在各自 `.cpp` 中用 `T3D_INSTANTIATE_SINGLETON` 实例化。
5. **`source/Platform/CMakeLists.txt`**：
   新增 `Include/System/*.h`、`Source/System/*.cpp` 与 `Include/Dialog/*.h`、`Source/Dialog/*.cpp` 分组；各平台具体 Adapter 源文件接入方式见对应平台实现文档。

---

## 7. 编辑器与 UI 层的去平台化同步改造

当接口层与目标桌面平台适配器就绪后，同步迁移以下调用点：

1. **`source/Editor/TinyImGui/Source/ImOpenFileDialog.cpp`**：
   - 彻底删除全部 `#if defined(T3D_OS_*)` 与 `<windows.h>` / `<commdlg.h>` / `<shlobj.h>` / `<shellapi.h>`；
   - 内部改为一行转发给 `T3D_FILE_DIALOG.openFolder(...)` / `openFile(...)`；新代码统一直接调用 `T3D_FILE_DIALOG`。
2. **`source/Editor/TinyEditor/ExternalIDELauncher.cpp`**：
   - `openWithShell()` 改调 `T3D_SYSTEM_SERVICES.openFile(slnPath)`；
   - `pathsEqual()` 改调 `Dir::pathsEqual(a, b)`；
   - `findVswhere()` 改调 `Environment::get("ProgramFiles(x86)")`，`discoverVisualStudio` 用受控进程逐项传参并读取 stdout；显式启动 IDE 用 `Process::startDetached(editorPath, {slnPath})`。
3. **`ED-19` / `ED-20`**：`ProjectManager.cpp` 用 `Dir::getAppExecutablePath("scc")` 替换平台拼路径与命令字符串。`mconv` / `imgconv` / `scc`、构建与打包均走受控任务；仅在构建成功后用 `Process::startDetached` 运行 `TinyPlayer`。`EditorApp.cpp` 接收外部拖入按 §5.3 执行。
4. **`ED-17` / `EditorTaskManager`**：工作线程持有每个任务的 `Process`，按 §5.2 轮询、取日志、处理取消/超时并回收，主线程只接收进度与终态。`CppBuildSystem.h/.cpp` 从生成 CMake 配置、构建参数开始就传 `ProcessStartInfo`，替换两套 `runCommand(cmdLine, ...)` 及其调用者，不再拼引号、`cd`、`2>&1` 或使用 `CreateProcessA` / `popen`；任一步失败不启动后续阶段。
5. **`ED-21` 工程切换**：独立启动或唤起 `TinyLauncher`，由启动方通过 `Dir::getAppExecutablePath("TinyEditor")` 与 `Process::startDetached` 拉起新编辑器。保留解析器已有的 `{"-p", path, "-n", name, "-c" 或 "-o"}` 参数形式，扩展启动参数或现有 `NetworkManager` IPC 传递本次切换请求 ID。
   - 原编辑器先处理未保存更改，在发起请求前登记等待状态，期间保持当前工程可用。新编辑器完成目标工程加载及主窗口初始化后，通过应用层 IPC 回报 `Ready(请求 ID, 目标工程, 新实例 ID)`；经 Launcher 中转时须将结果送回原实例。
   - 原编辑器仅在匹配本次请求、工程和新实例且确认可关闭后退出。创建进程、Launcher 应答、发现 PID 或建立连接均不等于就绪。启动失败、取消、加载失败、断连或超时均保留原工程并提示；忽略迟到、重复或不匹配的回执。Platform 不解释工程协议。

---

## 8. 跨平台接口层文件清单与验收

| 文件路径 | 类型 | 说明 |
|----------|------|------|
| `source/Platform/Include/Adapter/T3DSystemServicesInterface.h` | 新增 | `ISystemServices` 纯虚接口 |
| `source/Platform/Include/Adapter/T3DFileDialogInterface.h` | 新增 | `FileDialogFilter`、`FileDialogOptions`、`IPlatformFileDialog` |
| `source/Platform/Include/System/T3DSystemServices.h` & `Source/System/T3DSystemServices.cpp` | 新增 | `SystemServices` (`T3D_SYSTEM_SERVICES`) 单例门面与公共校验 |
| `source/Platform/Include/Dialog/T3DFileDialog.h` & `Source/Dialog/T3DFileDialog.cpp` | 新增 | `FileDialog` (`T3D_FILE_DIALOG`) 单例门面 |
| `source/Platform/Include/Adapter/T3DDirInterface.h`、`Include/IO/T3DDir.h`、`Source/IO/T3DDir.cpp`、`Include/Adapter/Unix/T3DUnixDir.h`、`Source/Adapter/Unix/T3DUnixDir.cpp` | 修改 | §5.1 三个虚方法、五个静态方法（含 `moveToTrash`）及 Unix 默认实现 |
| `source/Platform/Include/Adapter/T3DProcessInterface.h`、`Include/Process/T3DProcess.h`、`Source/Process/T3DProcess.cpp` | 修改 | §5.2 结构体、受控启动重载、取输出、静态 `startDetached` 与既有方法契约；具体实现见三端文档，Unix 代码共享 |
| `source/Platform/Include/Application/T3DAppEvents.h`、`Source/Adapter/Common/T3DSDLApplication.cpp` | 修改 | 更新借用期注释，在公共事件泵统一释放载荷 |
| `source/Platform/Include/T3DPlatformErrorDef.h`、`source/Platform/CMakeLists.txt` | 修改 | 在 `PlatformErrorCode` 末尾新增原文引用但尚未定义的 `T3D_ERR_NOT_SUPPORT`，不重排旧值；接入 System / Dialog 分组 |
| `source/Platform/Include/Adapter/T3DFactoryInterface.h`、`Include/T3DPlatform.h`、`Source/T3DPlatform.cpp`、`Include/T3DPlatformLib.h` | 修改 | 工厂接入、单例生命周期管理与统一导出 |
| `source/Platform/{Include,Source}/Adapter/Android/T3DAndroidFactory.{h,cpp}`、`{Include,Source}/Adapter/iOS/T3DiOSFactory.{h,cpp}` | 修改 | 移动端工厂按 §6 降级 |
| `source/Editor/TinyImGui/Source/ImOpenFileDialog.cpp`、`TinyEditor/ExternalIDELauncher.cpp`、`TinyEditor/ProjectManager.cpp`、`TinyEditor/CppBuildSystem.h/.cpp` | 迁移 | 对话框、路径、工具执行和 IDE 启动 |
| `source/Editor/TinyEditor/EditorApp.cpp`、`TinyLauncher/LocalProjectsView.cpp`、两端 `NetworkManager.h/.cpp`、`ED-17` 的 `EditorTaskManager` | 编辑器配套 | 路径副本、启动参数、就绪握手及任务生命周期；不在 Platform 内实现业务逻辑 |

### 通用验收标准

#### 验证方式（`XXTests` 单测 + `D:\private\TestProj` 实机联调）
1. **自动化单测（`XXTests`）**：
   - 新增无头单测目标 `PlatformDesktopTests`（置于 `source/Tests/PlatformDesktop/`，配套轻量测试子程序 `PlatformProcessHelper`），跨平台自动化验收 `SystemServices::openUrl` 门面校验、`Dir::pathsEqual`/`getAppExecutablePath`/`moveToTrash`、`Process::start(ProcessStartInfo)` 参数/CWD/环境回显、双流大输出防死锁、取消/超时/进程树回收及 `Process::startDetached`：
     ```powershell
     # Windows（VS2019 x64 Debug）
     cmake --build source/vs2019-x64 --config Debug --target PlatformDesktopTests
     .\source\bin\Windows\Debug\PlatformDesktopTests.exe
     ```
2. **`D:\private\TestProj` 编辑器端到端联调（Windows；macOS/Linux 使用对应平台示例工程）**：
   - 启动编辑器打开 `D:\private\TestProj`（测试回收站或拖入导入时使用副本 `D:\private\TestProj_Verify`），联调系统文件对话框 CWD 不变、资源管理器定位、打开外部 IDE、`Assets -> Compile C++` 受控进程以及文件拖入：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj -o
     ```

#### 验收条目
- `TinyEditor` 与 `TinyImGui` 中检索 `<commdlg.h>` / `<shlobj.h>` / `<shellapi.h>` 零命中；
- `T3D_SYSTEM_SERVICES.openUrl("cmd.exe")` 等非 HTTP/HTTPS 字符串在门面层被统一拦截并返回 `T3D_ERR_INVALID_PARAM`；
- Android / iOS 新增系统服务和对话框工厂返回 `nullptr` 时相应门面返回 `T3D_ERR_NOT_SUPPORT` 或空值，`Dir::moveToTrash` 默认返回 `T3D_ERR_NOT_SUPPORT`；旧 `Process` 调用仍可编译；
- 三端用同一测试子程序回显参数、CWD 与环境，覆盖中文、空格、空参数、引号、反斜杠、环境继承/清空/覆盖和父进程不变。双流并发输出远超管道容量且跨块拆分 UTF-8，慢消费者不死锁，尾部可取、截断可见；
- 区分不存在、无权限、无效工作目录、正常退出 0 / 127；依次验证短等待超时后继续、取消、总超时、编辑器关闭及带后代进程的回收。独立应用在原编辑器退出后仍可运行；
- `ED-21` 验证正确就绪、错误工程、过期回执和超时；只有匹配就绪才允许关闭原工程。多文件拖放在派发后异步使用副本仍有效，忽略、提前退出及文本拖放均无泄漏或二次释放；
- 具体平台功能验收详见各平台实现文档（Windows / macOS / Linux）。
