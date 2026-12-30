# `T3DPlatform` macOS（OSX）平台完成度审计与收口改造指南

> **审计日期**：2026-12-22（基于当前主干 `source/Platform/` 源码逐行核验）
>
> **范围说明**：本文档聚焦 **`T3DPlatform` 在 macOS（OSX）平台的实现质量、缺陷修复与跨平台语义对齐**（含 OSX 专有适配层 `Adapter/OSX/` 及 macOS 直接复用的 `Adapter/Unix/`、`Adapter/Desktop/`、`Adapter/Common/`、`Network/`、`Memory/` 公共代码）。
>
> **关联文档**：
> - 构建与双架构（`x86_64` / `arm64` / Universal）改造已收口，详见 [Apple-Universal-Support-Plan-todo.md](./Apple-Universal-Support-Plan-todo.md)
> - 动态库抽象下沉详见 [Platform-SharedLibrary-Abstraction-todo.md](../Platform-SharedLibrary-Abstraction-todo.md)
> - 文件监控上层协同详见 [MetaFS-Monitor-Fixes-todo.md](../MetaFS-Monitor-Fixes-todo.md)

---

## 0. 现状审计基线与问题总览

### 0.1 总体完成度结论

- **接口覆盖度：100%（20 / 20）**——`OSXFactory` 已实现 `IFactory` 全部纯虚接口，且 `libT3DPlatform.dylib` 已完成 `x86_64` / `arm64` / Universal Binary 构建验收。
- **真实生产就绪度：约 80%～85%**——主干运行链路已跑通，但与 Windows / Android 对标存在 **4 项 P0 级崩溃或功能失效 Bug**、**5 项 P1 级语义残缺/功能降级** 以及 **4 项 P2 级诊断缺失与构建/文档清理项**。

### 0.2 各子模块状态矩阵

| 子模块 | OSX 实际实现 | 当前状态 | 关键问题编号 |
|---|---|---|---|
| **工厂 (`IFactory`)** | `OSXFactory` | ✅ 完整 | `OP-12`（`new` vs `T3D_NEW` 风格统一） |
| **平台服务 (`IPlatform`)** | `OSXPlatform` | ✅ 完整 | 无阻塞项 |
| **应用与窗口 (`IApplication`/`IWindow`)** | `SDLApplication` + `SDLDesktopWindow` | ✅ 基本完整 | Retina DPI 由渲染后端 `MetalWindow` 承接 |
| **动态库与环境 (`ISharedLibrary`/`Environment`)** | `UnixSharedLibrary` + `Environment` | ✅ 完整 | 无阻塞项 |
| **时间与定时器 (`ITime`/`ITimerService`)** | `UnixTime` + `TimerService` | ✅ 完整 | `T3DUnixTime.cpp:20` 误写头文件保护宏（无编译影响） |
| **编码转换 (`ILocale`)** | `PosixLocale` | ✅ 基本完整 | 无阻塞项 |
| **打包资源 (`IZipAssetManager`)** | `OSXAssetManager` | ✅ 合理占位 | 与 `Win32AssetManager` 一致（桌面端无需 APK 解包） |
| **文件监控 (`IFSMonitor`)** | `OSXFSMonitor` (FSEvents) | ❌ P0 崩溃 | `OP-01`（UAF 崩溃、锁内回调死锁、目录过滤失效） |
| **设备信息 (`IDeviceInfo`)** | `OSXDeviceInfo` | ❌ P0 风险 | `OP-02`（`nil` 崩溃）、`OP-07`（空实现/前导空格/ARM64 子类型/MRC） |
| **网络 (`Socket`)** | `T3DSocket` (POSIX 共享) | ❌ P0 失效 | `OP-03`（`select` 优先级 Bug、`<sys/Socket.h>` 大小写） |
| **目录与文件 (`IDir`)** | `OSXDir` + `UnixDir` | ❌ P0 风险 | `OP-04`（未初始化指针/空解引用/递归遍历）、`OP-08`（`st_birthtime`/`.app` 路径策略） |
| **同步原语 (`ISyncObject`)** | `OSX*` + `Posix*` | ⚠️ P1 语义残缺 | `OP-05`（`Mutex`/`Semaphore` 有限超时均未实现） |
| **子进程 (`IProcess`)** | `PosixProcess` | ⚠️ P1 功能简陋 | `OP-06`（不支持含空格路径与引号参数） |
| **线程 (`IThread`)** | `OSXThread` + `PosixThread` | ⚠️ P1 局限 | `OP-09`（运行期 `suspend()` 无效、ARM64 亲和性不支持） |
| **内存管理 (`MemoryManager`)** | `OSXMemManager` | ⚠️ P2 缺诊断 | `OP-10`（缺对标 Win32/Android 的 `DebugMemManager`） |
| **控制台 / 宏 / CMake / 文档** | `OSXConsole`、`T3DMacro.h`、`CMakeLists.txt` | ⚠️ P2 杂项 | `OP-11`、`OP-12`、`OP-13` |

### 0.3 问题清单（按优先级分级）

| 编号 | 级别 | 涉及文件与行号（2026-12-22 快照） | 问题描述 |
|---|---|---|---|
| **OP-01** | **P0** | `source/Platform/Source/IO/T3DFileSystemMonitor.cpp:85-89`<br>`source/Platform/Source/Adapter/OSX/T3DOSXFSMonitor.cpp:153-162, 185, 271-282` | 1) `stopWatching()` 清空 `mPath` 导致 `msMonitors.erase(mMonitor->getPath())` 失效，析构后 `poll()` 触发 **Use-After-Free 崩溃**；<br>2) `poll()` 持锁调用外部回调 `mOnChanged`，重入即死锁；<br>3) `isExcludedFolder()` 只比最后一级 `title`，无法过滤排除目录下的子文件。 |
| **OP-02** | **P0** | `source/Platform/Source/Adapter/OSX/T3DOSXDeviceInfo.mm:319, 326-341` | 1) `ret == nil` 时 `[ret UTF8String]` 为 `nullptr`，`mDeviceID = nullptr` 触发 UB/崩溃；<br>2) 无头/CI 环境下 `[NSScreen mainScreen] == nil` 未判空。 |
| **OP-03** | **P0** | `source/Platform/Source/Network/T3DSocket.cpp:639`<br>`source/Platform/Include/Network/T3DSocketType.h:72` | 1) `if (handle = socket->prepareFdSet(...) != (int32_t)INVALID_SOCKET)` 运算符优先级错误导致 `maxHandle` 恒为 1，`select()` 在 macOS 上失效；<br>2) `#include <sys/Socket.h>` 大写 `S` 在大小写敏感卷上无法编译。 |
| **OP-04** | **P0** | `source/Platform/Source/Adapter/Unix/T3DUnixDir.cpp:31-38, 61-80, 149`<br>`source/Platform/Source/Adapter/OSX/T3DOSXDir.mm:47, 64, 82` | 1) `UnixDir` 构造未初始化 `m_pDir`/`m_pDirent`/`m_bExtractName`，析构未 `close()`；<br>2) `OSXDir::get*Time()` 与 `UnixDir::getLength()` 未对 `m_pDirent == nullptr` 判空；<br>3) `UnixDir::findNextFile()` 递归过滤目录项存在栈溢出与边界隐患。 |
| **OP-05** | **P1** | `source/Platform/Source/Adapter/OSX/T3DOSXSyncObject.cpp:32-42, 64-80`<br>`source/Platform/Include/Adapter/Unix/T3DPosixSyncObject.h` | 1) `OSXCriticalSection`/`OSXMutex`/`OSXRecursiveMutex::tryLock(timeout)` 在 `timeout > 0` 时直接死等，完全忽略有限超时；<br>2) `OSXSemaphore::tryLock(timeout)` 有限超时不等待直接返回 `T3D_ERR_TIMEOUT`（可复用 `pthread_cond_timedwait` 方案对齐 `AndroidSemaphore`）。 |
| **OP-06** | **P1** | `source/Platform/Source/Adapter/Unix/T3DPosixProcess.cpp:85-102, 159-185, 219-227` | 1) `start()` 仅按空格拆分 `cmdLine`，**不支持引号包裹的含空格路径/参数**；<br>2) `wait()` 固定 10ms 轮询且循环边界在 `timeout == 0` 时语义不清；<br>3) `terminate()` 直接 `SIGKILL` 未给子进程清理机会。 |
| **OP-07** | **P1** | `source/Platform/Source/Adapter/OSX/T3DOSXDeviceInfo.mm:65-89, 108-252, 274, 291, 354` | 1) `setSoftwareVersion()` 为空实现；<br>2) `mHWVersion` 带前导空格；<br>3) `hw.cpusubtype` 未按 `cpu_type_t` 分流导致 Apple Silicon 误判为 x86 子类型；<br>4) MRC 写法（`NSAutoreleasePool`/`release`）与 `T3DOSXPlatform.mm`（`@autoreleasepool`）不统一；<br>5) `mSystemRAM` 字段类型 `uint32_t` 与返回类型 `uint64_t` 不一致。 |
| **OP-08** | **P1** | `source/Platform/Source/Adapter/OSX/T3DOSXDir.mm:40-54, 92-125`<br>`source/Platform/Source/Adapter/Unix/T3DUnixDir.cpp:219-227` | 1) `getCreationTime()` 读 `st_ctime` 而非 macOS 原生 `st_birthtime`；<br>2) `getCachePath()` / `getWritablePath()` 写入 `.app/Contents/MacOS/` 内部，在打包分发/签名/只读安装目录下不可写。 |
| **OP-09** | **P1** | `source/Platform/Source/Adapter/Unix/T3DPosixThread.cpp:110-128, 281-303`<br>`source/Platform/Source/Adapter/OSX/T3DOSXThread.cpp:33-59` | 1) `PosixThread::suspend()` 对已运行线程无效（`checkSuspend()` 只在入口调一次）；<br>2) `OSXThread::setAffinityMask()` 在 Apple Silicon 上内核不支持 `THREAD_AFFINITY_POLICY` 且忽略返回值。 |
| **OP-10** | **P2** | `source/Platform/Include/Adapter/OSX/T3DOSXMemManager.h`<br>`source/Platform/Source/Adapter/OSX/T3DOSXMemManager.cpp`<br>`source/Platform/Source/Memory/T3DMemoryManager.cpp:56-57` | `T3D_DEBUG` 下缺失对标 Windows/Android 的 `OSXDebugMemManager`（越界哨兵、统计、调用栈泄漏追踪）。 |
| **OP-11** | **P2** | `source/Platform/Include/T3DMacro.h:81, 102` | 非 Windows 分支将 `FORCEINLINE` 错定义为 MSVC 关键字 `__forceinline`，Clang/GCC 下启用即编译报错。 |
| **OP-12** | **P2** | `source/Platform/CMakeLists.txt:99, 116, 149, 174, 212-219`<br>`source/Platform/Source/Adapter/OSX/T3DOSXFactory.cpp`<br>`source/Platform/Source/Adapter/OSX/T3DOSXConsole.cpp` | 1) `CMakeLists.txt` 重复收集 `Adapter/Desktop` 且未显式链接 `CoreServices`；<br>2) `OSXFactory` 混用 `new` 与 `Win32Factory` 的 `T3D_NEW` 风格；<br>3) `OSXConsole::print` 可补 `fflush(stdout)` 避免无换行/崩溃前丢输出。 |
| **OP-13** | **P2** | `doc/todo/Tiny3D-Capability-Status-todo.md`<br>`doc/Tiny3D-Architecture.md` | 文档滞后于最新代码状态（Universal 已落地但全景表仍写锁死 x86_64；架构图未列 `SharedLibrary`/`Environment` 等模块）。 |

---

## 1. 改造设计原则与约束

1. **严格守住跨平台共享层边界**：`Adapter/Unix/` 同时被 macOS、Android、Linux、iOS 复用。修改 `T3DUnixDir`、`T3DPosixSyncObject`、`T3DPosixProcess`、`T3DSocket` 时，只使用标准 POSIX/C++17 API，避免引入 macOS 专属头文件，保证 Android 与后续 Linux 构建不受破坏。
2. **禁止在互斥锁内调用外部回调**：事件队列统一采用「锁内 `std::deque::swap` 到局部队列 → 解锁 → 遍历派发」模式，根除重入死锁。
3. **有限超时一律使用单调时钟语义**：优先用 `std::chrono::steady_clock` 或 `CLOCK_MONOTONIC` 计算截止时间（`pthread_cond_timedwait` 在 macOS 上固定以 `CLOCK_REALTIME` 为基准，计算 deadline 时注意溢出与 `tv_nsec` 归一化）。
4. **保持 `.mm` 文件 ARC/MRC 兼容**：统一用 `@autoreleasepool { ... }` 替代 `NSAutoreleasePool`，并对需要手动释放的 CoreFoundation 对象走 `CFRelease`、对 ObjC 对象用 `__has_feature(objc_arc)` 保护或直接桥接读取，确保无论是否开启 `-fobjc-arc` 都能零警告编译。
5. **路径变更向后兼容**：`OSXDir::getCachePath()` / `getWritablePath()` 若迁移到 `~/Library/...`，需先确认现有 Sample/Tool 是否依赖相对可执行文件目录查找日志或缓存，避免破坏自动化测试脚本。

---

## 2. 分步改造实施手册

---

### Phase 1（P0）：崩溃与严重 Bug 清零（预估 0.5 天）

#### OP-01：修复 `FileSystemMonitor` UAF 崩溃与 `OSXFSMonitor` 死锁/过滤缺陷

**改动文件**：
- `source/Platform/Source/IO/T3DFileSystemMonitor.cpp:79-93`
- `source/Platform/Source/Adapter/OSX/T3DOSXFSMonitor.cpp:147-190, 258-282`

**具体步骤**：

1. **修复 `FileSystemMonitor::stopMonitor()` UAF 根因**（先缓存 `path` 再调用 `stopWatching()`，并顺带在 `startMonitor()` 重复启动时清理旧映射）：
   ```cpp
   // source/Platform/Source/IO/T3DFileSystemMonitor.cpp
   TResult FileSystemMonitor::stopMonitor()
   {
       TResult ret = T3D_ERR_NOT_IMPLEMENT;

       if (mMonitor != nullptr)
       {
           const String watchedPath = mMonitor->getPath();
           ret = mMonitor->stopWatching();
           if (T3D_SUCCEEDED(ret) && !watchedPath.empty())
           {
               msMonitors.erase(watchedPath);
           }
       }

       return ret;
   }
   ```
   > 双重保险：同时检查 `startMonitor()`，若同一实例此前已监视另一路径，先从 `msMonitors` 移除旧 key。

2. **修复 `OSXFSMonitor::poll()` 锁内派发死锁**（`T3DOSXFSMonitor.cpp:147-165`）：
   ```cpp
   TResult OSXFSMonitor::poll()
   {
       if (mStream != nullptr)
       {
           FSEventStreamFlushAsync(static_cast<FSEventStreamRef>(mStream));
       }

       ChangedItemQueue pending;
       FSMonitorOnChanged callback;
       if (mChangedQMutex != nullptr)
       {
           ScopeLock lock(mChangedQMutex);
           pending.swap(mChangedItemsQ);
           callback = mOnChanged;
       }

       if (callback != nullptr)
       {
           for (const auto &item : pending)
           {
               callback(item.filePath, item.action);
           }
       }

       return T3D_OK;
   }
   ```
   > 注意：`startWatching()` / `stopWatching()` 修改 `mOnChanged`、`mExcludeExts`、`mExcludeFolders` 时也应在 `FSEventStreamStop` + `FSEventStreamInvalidate` 之后（确保后台 dispatch queue 不再回调）或在 `mChangedQMutex` 保护下进行，避免与 FSEvents 回调线程产生数据竞争。

3. **修复 `OSXFSMonitor::isExcludedFolder()` 仅匹配末级文件名的问题**（`T3DOSXFSMonitor.cpp:271-282`）：
   - 按路径分隔符 `'/'` 逐段检查（从被监视根路径 `mPath` 之后的相对路径段开始，避免 `mPath` 上级目录名误命中）：
   ```cpp
   bool OSXFSMonitor::isExcludedFolder(const String &fullPath) const
   {
       if (mExcludeFolders.empty() || fullPath.empty())
       {
           return false;
       }

       // 仅检查监视根目录以下的相对路径分量
       size_t start = 0;
       if (!mPath.empty() && fullPath.compare(0, mPath.size(), mPath) == 0)
       {
           start = mPath.size();
           while (start < fullPath.size() && fullPath[start] == '/')
           {
               ++start;
           }
       }

       size_t pos = start;
       while (pos < fullPath.size())
       {
           const size_t slash = fullPath.find('/', pos);
           const size_t len = (slash == String::npos) ? (fullPath.size() - pos) : (slash - pos);
           if (len > 0)
           {
               const String segment = fullPath.substr(pos, len);
               if (std::find(mExcludeFolders.begin(), mExcludeFolders.end(), segment) != mExcludeFolders.end())
               {
                   return true;
               }
           }
           if (slash == String::npos)
           {
               break;
           }
           pos = slash + 1;
       }

       return false;
   }
   ```
   - `enqueueEvents` 中还应注意 `FSEventStream` 在目录刚启动或发生覆盖写时可能携带 `kFSEventStreamEventFlagItemIsFile` / `kFSEventStreamEventFlagItemIsDir` 及多标志位同时置位（如 `Created | Modified`、`Renamed | Modified`），现有优先级（Renamed → Removed → Created → Modified）在 `MetaFS` 的 F5 兜底策略下可工作，但在 Phase 3 验收时务必对「创建 / 修改 / 删除 / 同目录重命名 / 覆盖式 rename」五种操作做一次实测录包验证。

---

#### OP-02：修复 `OSXDeviceInfo` 空指针与无头环境崩溃

**改动文件**：`source/Platform/Source/Adapter/OSX/T3DOSXDeviceInfo.mm:295-341`

**具体步骤**：

1. **`collectDeviceInfo()` 判空 `ret` 与 `[ret UTF8String]`**（第 319-320 行）：
   ```objc
   if (ret != nil)
   {
       const char *utf8 = [ret UTF8String];
       if (utf8 != nullptr)
       {
           mDeviceID = utf8;
       }
   #if !__has_feature(objc_arc)
       [ret release];
   #endif
   }
   ```
2. **`collectScreenInfo()` 判空 `[NSScreen mainScreen]` 与 `NSDeviceResolution`**（第 324-341 行）：
   ```objc
   void OSXDeviceInfo::collectScreenInfo()
   {
       @autoreleasepool
       {
           NSScreen *mainScreen = [NSScreen mainScreen];
           if (mainScreen == nil)
           {
               NSArray<NSScreen *> *screens = [NSScreen screens];
               mainScreen = (screens.count > 0) ? screens.firstObject : nil;
           }
           if (mainScreen == nil)
           {
               mScreenWidth = 0;
               mScreenHeight = 0;
               mScreenDPI = 72.0f;
               return;
           }

           NSRect screenRect = mainScreen.frame;
           CGFloat scale = 1.0;
           if ([mainScreen respondsToSelector:@selector(backingScaleFactor)])
           {
               scale = [mainScreen backingScaleFactor];
           }

           NSValue *value = [mainScreen.deviceDescription objectForKey:NSDeviceResolution];
           if (value != nil)
           {
               NSSize size = NSZeroSize;
               [value getValue:&size size:sizeof(size)];
               mScreenDPI = static_cast<float>(size.width);
           }
           else
           {
               mScreenDPI = 72.0f;
           }

           mScreenWidth = static_cast<int32_t>(scale * screenRect.size.width);
           mScreenHeight = static_cast<int32_t>(scale * screenRect.size.height);
       }
   }
   ```

---

#### OP-03：修复 `T3DSocket` 的 `select` 优先级 Bug 与头文件大小写

**改动文件**：
- `source/Platform/Include/Network/T3DSocketType.h:72`
- `source/Platform/Source/Network/T3DSocket.cpp:639`

**具体步骤**：

1. **`T3DSocketType.h:72`**：将 `#include <sys/Socket.h>` 改为小写 `#include <sys/socket.h>`。
2. **`T3DSocket.cpp:639`**：补齐赋值括号：
   ```cpp
   if ((handle = socket->prepareFdSet(readfds, writefds, errorfds)) != (int32_t)INVALID_SOCKET)
   ```
3. **顺手检查 `T3DSocket.cpp:536-543`**：`getSocketError()` 在 `getsockopt` 成功（`ret == 0`）时应该返回 `iSockErr` 而不是 `0`，当前写法 `if (ret == SOCKET_ERROR) return iSockErr; return 0;` 逻辑是反的，导致非阻塞 `connect()` 即使远端拒绝连接（`ECONNREFUSED`）也会被误判成连接成功！建议一并修正为：
   ```cpp
   uint32_t Socket::getSocketError() const
   {
       int iSockErr = 0;
       socklen_t iSockErrLen = sizeof(iSockErr);
       int32_t ret = ::getsockopt(mSocket, SOL_SOCKET, SO_ERROR, (char *)&iSockErr, &iSockErrLen);
       if (ret == SOCKET_ERROR)
       {
           return T3DGetError();
       }
       return static_cast<uint32_t>(iSockErr);
   }
   ```

---

#### OP-04：修复 `UnixDir` / `OSXDir` 未初始化指针、空指针解引用与递归遍历

**改动文件**：
- `source/Platform/Source/Adapter/Unix/T3DUnixDir.cpp:31-80, 147-155`
- `source/Platform/Source/Adapter/OSX/T3DOSXDir.mm:40-90`
- `source/Platform/Include/Adapter/OSX/T3DOSXDir.h:86`

**具体步骤**：

1. **`UnixDir` 构造初始化成员 & 析构释放 `DIR*`**（`T3DUnixDir.cpp:31-38`）：
   ```cpp
   UnixDir::UnixDir()
       : m_pDir(nullptr)
       , m_pDirent(nullptr)
       , m_bExtractName(false)
   {
   }

   UnixDir::~UnixDir()
   {
       close();
   }
   ```
2. **`findFile()` 重入防护 & `findNextFile()` 递归改 `while` 循环**（`T3DUnixDir.cpp:41-81`）：
   ```cpp
   bool UnixDir::findFile(const String &strPath)
   {
       close();
       m_strRoot.clear();
       m_strExt.clear();

       if (strPath.empty())
       {
           return false;
       }

       extractRoot(strPath, m_strRoot);
       extractExt(strPath, m_strExt);
       if (m_strRoot.empty())
       {
           m_strRoot = "./";
       }

       m_pDir = opendir(m_strRoot.c_str());
       m_bExtractName = false;
       if (m_pDir == nullptr)
       {
           return false;
       }

       return findNextFile();
   }

   bool UnixDir::findNextFile()
   {
       if (m_pDir == nullptr)
       {
           return false;
       }

       while ((m_pDirent = readdir(m_pDir)) != nullptr)
       {
           m_bExtractName = false;

           if (!isDirectory() && !m_strExt.empty() && m_strExt != "*")
           {
               String strName = m_pDirent->d_name;
               String strExt;
               if (!extractExt(strName, strExt) || strExt != m_strExt)
               {
                   continue;
               }
           }

           return true;
       }

       m_bExtractName = false;
       return false;
   }
   ```
3. **`UnixDir::getLength()` 与 `OSXDir::getCreationTime/LastAccessTime/LastWriteTime()` 全部补判空**：
   - 在函数入口添加 `if (m_pDir == nullptr || m_pDirent == nullptr) return 0;`。
4. **`T3DOSXDir.h:86`**：将错误的末尾注释 `/*__T3D_UNIX_DIR_H__*/` 修正为 `/*__T3D_OSX_DIR_H__*/`。

---

### Phase 2（P1）：跨平台语义对齐与核心短板补齐（预估 1.5～2 天）

#### OP-05：补齐 `OSXSyncObject` 有限超时语义

**现状分析**：macOS 的 `<pthread.h>` **不提供** `pthread_mutex_timedlock()`，导致当初 `T3DOSXSyncObject.cpp` 走了捷径：
- `OSXCriticalSection` / `OSXMutex` / `OSXRecursiveMutex` 在 `timeout > 0` 时直接死等；
- `OSXSemaphore` 实际底层是 `pthread_mutex_t + pthread_cond_t`（完全支持 `pthread_cond_timedwait`），却没写等待循环，直接返回 `T3D_ERR_TIMEOUT`。

**改动文件**：
- `source/Platform/Source/Adapter/OSX/T3DOSXSyncObject.cpp`
- `source/Platform/Include/Adapter/OSX/T3DOSXSyncObject.h`
- （可选抽取公共辅助函数到 `source/Platform/Source/Adapter/Unix/T3DPosixSyncObject.cpp`，让 `OSXSemaphore` 与 `AndroidSemaphore` 共享 `PosixSemaphore::tryLock`）

**具体方案**：

1. **`OSXSemaphore::tryLock(uint32_t timeout)`**：直接复用 `pthread_cond_timedwait`（与 `AndroidSemaphore::tryLock` 语义 100% 一致）：
   ```cpp
   TResult OSXSemaphore::tryLock(uint32_t timeout)
   {
       if (timeout == (uint32_t)-1)
       {
           return lock();
       }

       pthread_mutex_lock(&mMutex);

       if (timeout == 0)
       {
           if (mCount > 0)
           {
               --mCount;
               pthread_mutex_unlock(&mMutex);
               return T3D_OK;
           }
           pthread_mutex_unlock(&mMutex);
           return T3D_ERR_TIMEOUT;
       }

       struct timespec ts {};
       clock_gettime(CLOCK_REALTIME, &ts);
       ts.tv_sec += timeout / 1000;
       ts.tv_nsec += (timeout % 1000) * 1000000L;
       if (ts.tv_nsec >= 1000000000L)
       {
           ts.tv_sec += 1;
           ts.tv_nsec -= 1000000000L;
       }

       while (mCount == 0)
       {
           const int ret = pthread_cond_timedwait(&mCond, &mMutex, &ts);
           if (ret == ETIMEDOUT)
           {
               if (mCount > 0)
               {
                   break;
               }
               pthread_mutex_unlock(&mMutex);
               return T3D_ERR_TIMEOUT;
           }
           else if (ret != 0 && ret != EINTR)
           {
               pthread_mutex_unlock(&mMutex);
               return T3D_ERR_FAIL;
           }
       }

       --mCount;
       pthread_mutex_unlock(&mMutex);
       return T3D_OK;
   }
   ```
   > 若希望更干净，可直接把该实现下沉到 `PosixSemaphore::tryLock()`，这样 `OSXSemaphore`、`AndroidSemaphore` 及未来的 `LinuxSemaphore`/`iOSSemaphore` 全部共用一份代码。

2. **`OSXCriticalSection` / `OSXMutex` / `OSXRecursiveMutex::tryLock(uint32_t timeout)`**：
   - **方案 A（最小改动，推荐先落地，与 `Win32CriticalSection::tryLock` 思路一致）**：在 `posixTryLock` 中用 `std::chrono::steady_clock` 计算 deadline，循环 `pthread_mutex_trylock` + 退避休眠（前期 `sched_yield()` / 100us，后续 1ms），直到获取锁或超时返回 `T3D_ERR_TIMEOUT`；`timeout == (uint32_t)-1` 时走 `pthread_mutex_lock` 阻塞等待。
   ```cpp
   static TResult posixTryLock(pthread_mutex_t *mutex, uint32_t timeout)
   {
       if (timeout == (uint32_t)-1)
       {
           return (pthread_mutex_lock(mutex) == 0) ? T3D_OK : T3D_ERR_FAIL;
       }

       if (pthread_mutex_trylock(mutex) == 0)
       {
           return T3D_OK;
       }

       if (timeout == 0)
       {
           return T3D_ERR_TIMEOUT;
       }

       const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout);
       uint32_t spin = 0;
       while (std::chrono::steady_clock::now() < deadline)
       {
           if (spin < 16)
           {
               sched_yield();
               ++spin;
           }
           else
           {
               usleep(1000);
           }

           if (pthread_mutex_trylock(mutex) == 0)
           {
               return T3D_OK;
           }
       }

       return (pthread_mutex_trylock(mutex) == 0) ? T3D_OK : T3D_ERR_TIMEOUT;
   }
   ```
   - **方案 B（零轮询替代）**：将 `OSXMutex` / `OSXRecursiveMutex` 底层改为 `std::timed_mutex` / `std::recursive_timed_mutex`（C++17 libc++ 在 macOS 内部以 `mutex + condition_variable` 实现，支持真正的无轮询 `try_lock_for`），不再继承 `PosixMutex` 而直接实现 `IMutex`/`IRecursiveMutex`。

---

#### OP-06：升级 `PosixProcess` 参数解析与进程生命周期

**改动文件**：`source/Platform/Source/Adapter/Unix/T3DPosixProcess.cpp:67-235`

**具体步骤**：

1. **支持引号与转义的命令行参数解析器**（替换第 80-103 行的空格 `find(' ')` 逻辑）：
   - 支持双引号 `"..."`、单引号 `'...'`、以及双引号/常规态下的反斜杠转义（如 `\"`、`\\`、`\ `），同时支持 `""` 空参数。
   ```cpp
   static void parseCommandLineArgs(const String &cmdLine, std::vector<String> &outArgs)
   {
       String current;
       bool inToken = false;
       bool inSingleQuote = false;
       bool inDoubleQuote = false;

       for (size_t i = 0; i < cmdLine.size(); ++i)
       {
           const char c = cmdLine[i];
           if (inSingleQuote)
           {
               if (c == '\'')
               {
                   inSingleQuote = false;
               }
               else
               {
                   current.push_back(c);
               }
           }
           else if (inDoubleQuote)
           {
               if (c == '\\' && i + 1 < cmdLine.size() &&
                   (cmdLine[i + 1] == '"' || cmdLine[i + 1] == '\\'))
               {
                   current.push_back(cmdLine[++i]);
               }
               else if (c == '"')
               {
                   inDoubleQuote = false;
               }
               else
               {
                   current.push_back(c);
               }
           }
           else
           {
               if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
               {
                   if (inToken)
                   {
                       outArgs.push_back(current);
                       current.clear();
                       inToken = false;
                   }
               }
               else if (c == '\'')
               {
                   inSingleQuote = true;
                   inToken = true;
               }
               else if (c == '"')
               {
                   inDoubleQuote = true;
                   inToken = true;
               }
               else if (c == '\\' && i + 1 < cmdLine.size())
               {
                   current.push_back(cmdLine[++i]);
                   inToken = true;
               }
               else
               {
                   current.push_back(c);
                   inToken = true;
               }
           }
       }

       if (inToken)
       {
           outArgs.push_back(current);
       }
   }
   ```
2. **修复 `wait(uint32_t timeout)` 的 `timeout == 0` 与 `EINTR` 处理**（第 150-198 行）：
   - `timeout == (uint32_t)-1` 时循环处理 `waitpid == -1 && errno == EINTR`。
   - 有限超时使用 `std::chrono::steady_clock` 计量截止时间，且先做一次 `waitpid(mPid, &status, WNOHANG)`（保证 `timeout == 0` 能正确探测已退出子进程），再按 5ms 间隔检查直至超时。
   - 若子进程因信号终止（`WIFSIGNALED(status)`），设置 `mExitCode = 128 + WTERMSIG(status)`。
3. **析构防僵尸进程**：`~PosixProcess()` 中若 `mRunning && mPid > 0`，调用一次非阻塞 `waitpid(mPid, &status, WNOHANG)` 回收已退出子进程（不强杀未退出进程，与 `Win32Process` 关闭句柄行为对齐）。
4. **`mName` 对齐 `Win32Process`**：`Win32Process::start` 通过 `Dir::parsePath(exePath, path, mProcessName)` 只存可执行文件名，核对调用方是否期望纯文件名还是完整路径后保持双端一致。

---

#### OP-07：`OSXDeviceInfo` 全面收口（Apple Silicon 与 ARC 兼容）

**改动文件**：
- `source/Platform/Include/Adapter/OSX/T3DOSXDeviceInfo.h`
- `source/Platform/Source/Adapter/OSX/T3DOSXDeviceInfo.mm`

**具体步骤**：

1. **实现 `setSoftwareVersion(const char *version)`**（`T3DOSXDeviceInfo.mm:354`）：
   ```objc
   void OSXDeviceInfo::setSoftwareVersion(const char *version)
   {
       mSWVersion = (version != nullptr) ? version : "";
   }
   ```
2. **去掉 `mHWVersion` 前导空格**（第 290-291 行）：
   ```objc
   if (sysctl(mib, 2, buf, &buflen, nullptr, 0) == 0 && buflen > 0)
   {
       buf[sizeof(buf) - 1] = '\0';
       mHWVersion = String(buf);
   }
   ```
   > 顺手给 `machdep.cpu.brand_string` 也检查 `sysctlbyname(...) == 0` 且对 `buf[sizeof(buf) - 1] = '\0'` 兜底，避免返回失败时读取未初始化栈内存！
3. **按 `cpu_type_t` 分流 `hw.cpusubtype`**（第 115-251 行）：
   - 先按 `type` 分别解析对应架构的 `subtype`，彻底消除 `CPU_SUBTYPE_ARM64_ALL (0)` / `CPU_SUBTYPE_ARM64_V8 (1)` / `CPU_SUBTYPE_ARM64E (2)` 与 `CPU_SUBTYPE_386` / `CPU_SUBTYPE_486` 等常量值冲突：
   ```objc
   if (CPU_TYPE_ARM64 == type)
   {
       ss << "ARM64";
       switch (subtype)
       {
       case CPU_SUBTYPE_ARM64_ALL: ss << " (all)"; break;
       case CPU_SUBTYPE_ARM64_V8:  ss << "v8";     break;
   #ifdef CPU_SUBTYPE_ARM64E
       case CPU_SUBTYPE_ARM64E:    ss << "e";      break;
   #endif
       default:                    ss << "(" << subtype << ")"; break;
       }
   }
   else if (CPU_TYPE_X86_64 == type)
   {
       ss << "x86_64";
       ...
   }
   ```
4. **统一 `@autoreleasepool` 消除 MRC 依赖**（第 65, 88, 319-320 行）：
   - 将 `collectOSInfo()` 中的 `[[NSAutoreleasePool alloc] init]` / `[pool release]` 替换为 `@autoreleasepool { ... }`；
   - `collectDeviceInfo()` 中 `CFStringRef` 直接 `(__bridge NSString *)`（ARC）或 `(NSString *)`（MRC）读取 UTF8 后 `CFRelease(serialNumberAsCFString)`，无需额外 `copy` + `release`。
5. **`mSystemRAM` 字段类型改为 `uint64_t`**（`T3DOSXDeviceInfo.h:132`），与 `getSystemRAM()` 返回值类型一致。

---

#### OP-08：`OSXDir` 时间戳修正与 `.app` Bundle 路径策略

**改动文件**：
- `source/Platform/Source/Adapter/OSX/T3DOSXDir.mm`
- `source/Platform/Include/Adapter/OSX/T3DOSXDir.h`

**具体步骤**：

1. **`getCreationTime()` 改用 macOS 原生 `st_birthtime`**（`T3DOSXDir.mm:40-54`），同时覆写带路径参数的 `getCreationTime(const String &filename)`（否则会落到 `UnixDir::getCreationTime(filename)` 继续返回 `st_ctime`）：
   ```objc
   long_t OSXDir::getCreationTime() const
   {
       if (m_pDir == nullptr || m_pDirent == nullptr)
       {
           return 0;
       }
       return getCreationTime(m_strRoot + String(m_pDirent->d_name));
   }

   long_t OSXDir::getCreationTime(const String &filename) const
   {
       struct stat s {};
       if (stat(filename.c_str(), &s) != 0)
       {
           return 0;
       }
   #if defined(_DARWIN_FEATURE_64_BIT_INODE) || defined(__APPLE__)
       return (s.st_birthtimespec.tv_sec > 0)
           ? static_cast<long_t>(s.st_birthtimespec.tv_sec)
           : static_cast<long_t>(s.st_ctime);
   #else
       return static_cast<long_t>(s.st_ctime);
   #endif
   }
   ```
2. **`.app` Bundle 下 `getCachePath()` / `getWritablePath()` 路径策略改造**：
   - **现状**：`getCachePath()` = `getAppPath() + "/Caches"`，`getWritablePath()` = `getAppPath() + "/Save"`。当可执行文件运行在 `/Applications/Foo.app/Contents/MacOS/Foo` 或已签名 `.app` 中时，写入 `.app` 内部会失败或破坏签名。
   - **推荐实现**（对标 `Win32Dir::getCachePath()` 使用 `CSIDL_LOCAL_APPDATA/<Company>/<AppName>` 的做法）：
     - 若设置了 `Dir::getCompany()` 或 `Dir::getAppName()`，或当前可执行文件位于不可写/签名 `.app` 内，使用 Foundation API：
       - `getCachePath()`：`NSSearchPathForDirectoriesInDomains(NSCachesDirectory, NSUserDomainMask, YES)` → `~/Library/Caches/<Company>/<AppName>`（并逐级 `makeDirs`）；
       - `getWritablePath()`：`NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES)` → `~/Library/Application Support/<Company>/<AppName>/Save`。
     - 若未设置 Company/AppName 且处于仓库 `source/bin/OSX/` 开发目录（兼容当前日志脚本直接到 `.app/Contents/MacOS/Caches/Log/` 读日志的习惯），可先保留开关或仅在 `NSSearchPath` 不可用时回退 `getAppPath() + "/Caches"`。
     - **实施前确认点**：核查 `source/Log/`、`source/Samples/`、`source/Editor/` 对 `Dir::getCachePath()` 的日志落盘预期，避免切路径后既有脚本找不到日志目录。

---

#### OP-09：`PosixThread` / `OSXThread` 契约明确与 Apple Silicon 适配

**改动文件**：
- `source/Platform/Source/Adapter/OSX/T3DOSXThread.cpp`
- `source/Platform/Include/Adapter/OSX/T3DOSXThread.h`
- `source/Platform/Include/Adapter/Unix/T3DPosixThread.h`

**具体步骤**：

1. **`OSXThread::setAffinityMask()`**（`T3DOSXThread.cpp:33-60`）：
   - 在 Apple Silicon（`__arm64__` / `__aarch64__`）上，Mach 内核不再支持 `THREAD_AFFINITY_POLICY`（返回 `KERN_NOT_SUPPORTED`）。应显式检查 `kern_return_t kr = thread_policy_set(...)`，静默容忍 `KERN_NOT_SUPPORTED`，并在头文件注释中明确注明 Intel 生效、Apple Silicon 由内核 QoS 调度器接管（后续可按需接入 `pthread_set_qos_class_self_np` 区分 P-Core / E-Core）。
2. **`PosixThread::suspend()`**：
   - POSIX 标准不支持外部异步强行挂起任意线程（强制用信号极易导致持锁死锁）。在 `T3DPosixThread.h` 和 `T3DThreadInterface.h` 中明确契约：`suspend()` 仅保证对尚未启动/已配合检查挂起点的线程生效（供 `RunnableThread::start` 初始化同步使用），不保证异步冻结正在执行用户代码的线程。

---

### Phase 3（P2）：Debug 内存诊断、构建清理与文档同步（预估 1 天）

#### OP-10：补齐 `OSXDebugMemManager`（对标 Windows / Android）

**改动文件**：
- `source/Platform/Include/Adapter/OSX/T3DOSXMemManager.h`
- `source/Platform/Source/Adapter/OSX/T3DOSXMemManager.cpp`
- `source/Platform/Source/Memory/T3DMemoryManager.cpp:56-57`

**设计要点**：

- 参照 `AndroidDebugMemManager`（`T3DAndroidMemManager.h/.cpp`）的结构，实现 `OSXDebugMemManager`：
  1. 维护双向链表 `Block`（记录 `size`、`isArray`、`alignment`、`callStackCount`、`void *address[32]`）以及首尾魔数 `kBeginMask` / `kEndMask = 0xDEADC0DE`；
  2. 使用 `<execinfo.h>` 的 `::backtrace(block->address, kMaxCallStacks)` 抓取调用栈（macOS 系统自带，无需额外依赖），退出打印时用 `<dlfcn.h>` 的 `::dladdr()` + `<cxxabi.h>` 的 `abi::__cxa_demangle` 解析可读符号名并输出到 `stderr`；
  3. **相比 Android 版本的增强**：正确处理 `alignment > 0` 场景（按对齐要求计算头部偏移，或在 `Block` 中保存原始 `rawPtr` 以便 `free(rawPtr)`，防止对齐分配被退化掉）；
  4. **注意防重入**：`printInfo()` 与 `allocate()`/`deallocate()` 内部不得使用走 `Tiny3D::Allocator` 的容器，仅使用 `pthread_mutex_t`、`malloc`/`free` 和 `fprintf(stderr, ...)`；
  5. 在 `T3DMemoryManager.cpp:56-57` 按 `T3D_DEBUG` 切换：
     ```cpp
     #elif defined (T3D_OS_OSX)
         #if defined (T3D_DEBUG)
             static OSXDebugMemManager instance;
         #else
             static OSXMemManager instance;
         #endif
     ```
  > 注意：`source/CMakeLists.txt` 需确认 Debug 配置下在 macOS 定义了 `DEBUG`（从而使 `T3DMacro.h:64` 激活 `T3D_DEBUG`）。

---

#### OP-11：修复 `T3DMacro.h` 中 `FORCEINLINE` 定义

**改动文件**：`source/Platform/Include/T3DMacro.h:81, 102`

- 将 iOS/OSX/Linux 分支与 Android 分支的：
  ```cpp
  #define FORCEINLINE __forceinline
  ```
  修正为：
  ```cpp
  #define FORCEINLINE inline __attribute__((always_inline))
  ```

---

#### OP-12：`Platform/CMakeLists.txt`、`OSXFactory` 与 `OSXConsole` 杂项清理

**改动文件**：
- `source/Platform/CMakeLists.txt:91-178, 212-219`
- `source/Platform/Source/Adapter/OSX/T3DOSXFactory.cpp`
- `source/Platform/Source/Adapter/OSX/T3DOSXConsole.cpp`

**具体步骤**：

1. **`source/Platform/CMakeLists.txt`**：
   - 第 115-119 行与第 173-177 行已按 `TINY3D_OS_DESKTOP` 统一添加 `Adapter/Desktop`，移除 `TINY3D_OS_WINDOWS` / `TINY3D_OS_MACOSX` / `TINY3D_OS_LINUX` 分支内重复的 `set_project_files(... Adapter/Desktop ...)`（第 94, 99, 104, 143, 149, 159 行）。
   - 在 `elseif (TINY3D_OS_MACOSX)` 中显式查找并链接 `CoreServices`（供 `OSXFSMonitor` 的 `FSEvents` 使用）：
     ```cmake
     find_library(FWK_CORESERVICES CoreServices)
     target_link_libraries(
         ${LIB_NAME}
         ${SDL2_LIBRARY}
         ${SDL2_OSX_FRAMEWORKS}
         ${FWK_CORESERVICES}
         ${CMAKE_DL_LIBS}
         )
     ```
2. **`T3DOSXFactory.cpp`**：将 `new Xxx()` 统一改为 `T3D_NEW Xxx()`，与 `T3DWin32Factory.cpp` 保持风格一致，确保对象纳入 `T3D_NEW` 宏体系。
3. **`T3DOSXConsole.cpp`**：`printf("%s", pText);` 后可按需追加 `fflush(stdout);`（保证工具被父进程管道重定向 stdout 时实时刷出，不因全缓冲卡住日志）。

---

#### OP-13：同步过时文档

**改动文件**：
- `doc/todo/Tiny3D-Capability-Status-todo.md`：
  - 更新 §3.2 平台表及 §6.4（T2 批次）中关于 macOS 预编译库仅 `x86_64` 的过时描述，引用 `Apple-Universal-Support-Plan-todo.md` 验收结论，并补充 `T3DPlatform` OSX 收口项引用本文档。
- `doc/Tiny3D-Architecture.md`：
  - 更新 §3.2 `Platform/` 子系统列表，补齐 `SharedLibrary`、`Environment`、`Locale`、`Process`、`ZipAssetManager` 与 `DeviceInfo`。

---

## 3. 验证与回归验收方案

每完成一个 Phase 后，在 macOS 下执行对应验证（优先在 Universal 或原生 `arm64` Debug 构建下实测）：

### 3.1 编译验证（三架构覆盖）

```bash
# 原生本机架构构建 T3DPlatform + 代表性工具与 Sample
cmake --build source/xcode-osx --config Debug --target T3DPlatform HelloApp -- -jobs 8

# 确认无新增编译器警告（特别是 ObjC / ARC / sysctl / FSEvents 相关）
```

### 3.2 分项功能验证清单

| 验证项 | 覆盖编号 | 验证方式与预期结果 |
|---|---|---|
| **FSMonitor 生命周期** | `OP-01` | 构造 `FileSystemMonitor` → `startMonitor(tmpDir, {"meta"}, {".git"}, cb)` → 在 `tmpDir` 与 `tmpDir/.git/` 下创建/修改/重命名/删除文件 → `Platform::poll()` 验证 `.git` 下文件被过滤、普通文件收到正确事件 → 在回调内触发 `stopMonitor()` 验证无死锁 → 销毁 `FileSystemMonitor` 后连续执行 10 次 `Platform::poll()`，**无崩溃、无异常** |
| **无头环境 DeviceInfo** | `OP-02`, `OP-07` | 运行 CLI 工具（如 `rpp`、`scc` 或无窗口测试程序），验证 `DeviceInfo` 的 `getDeviceVersion()` 无前导空格、`getCPUArchitecture()` 在 Apple Silicon 正确输出 `ARM64...`（不再出现 `(386)`/`(486)`）、`setSoftwareVersion("1.2.3")` 生效、无 `nil` 崩溃 |
| **Socket 大小写与 `select`** | `OP-03` | 检查 `T3DSocketType.h` 已改 `<sys/socket.h>`；启动本地 loopback TCP 监听与非阻塞客户端连接，`Socket::pollEvents(100000)` 正常触发 `onConnected` / `onRecv`，连接拒绝端口时 `getSocketError()` 返回非 0 错误码 |
| **UnixDir / OSXDir 边界** | `OP-04`, `OP-08` | 未调用 `findFile()` 直接调 `getLength()`/`getCreationTime()` 返回 0 不崩溃；在含 >1000 文件的目录按扩展名过滤正常遍历；校验 `getCreationTime()` 返回值与 `stat -f %B <file>` 一致 |
| **SyncObject 有限超时** | `OP-05` | 线程 A 持有 `Mutex`/`RecursiveMutex`/`CriticalSection` 或 `Semaphore(0, 1)`，线程 B 调用 `tryLock(100)`，实测耗时约 `100ms` 后返回 `T3D_ERR_TIMEOUT`（不再死等，也不再 0ms 立即返回）；线程 A 在 `30ms` 后 `unlock()`，线程 B 在约 `30ms` 内返回 `T3D_OK` |
| **PosixProcess 引号参数** | `OP-06` | 用 `Process::start("/bin/echo", "\"hello world\" 'a b' c")` 启动子进程，`wait(5000)` 返回 `T3D_OK` 且退出码为 `0`；启动 `/bin/sleep 5` 后 `wait(100)` 返回 `T3D_ERR_TIMEOUT`，随后 `terminate(0)` 干净回收无僵尸进程 |
| **Debug 内存泄漏报告** | `OP-10` | Debug 模式故意泄漏一块 `T3D_NEW` 对象，进程退出时终端打印含符号名的调用栈及泄漏字节数；正常释放时报告 `No Memory Leak` |

---

## 4. 执行进度追踪（Checklist）

> **实施与验收日期**：2026-12-22（全部 Phase 1 ～ Phase 3 及实机回归验证 0 失败通过；`T3DPlatform` Debug/Release 及 `01-HelloApp`、`rpp` 均已编译与运行验证通过）

### Phase 1（P0）
- [x] **OP-01**：修复 `FileSystemMonitor::stopMonitor()` UAF 崩溃、`FileSystemMonitor::poll()` 快照遍历防回调内 `stopMonitor()` 触发 `std::map` 迭代器失效、`OSXFSMonitor::poll()` 解锁后回调，以及 `isExcludedFolder()` 逐段路径匹配
- [x] **OP-02**：补齐 `OSXDeviceInfo` 对 `ret == nil` 的空指针保护，并将 `collectScreenInfo()` 切换为 CoreGraphics（`CGMainDisplayID` / `CGDisplayCopyDisplayMode`），彻底避免 CLI/无头/沙盒环境下 `[NSScreen mainScreen]` 触发 `HIServices::_RegisterApplication` 中断
- [x] **OP-03**：修复 `T3DSocket.cpp` `select` 运算符优先级 Bug、`connect()` 放行 POSIX 非阻塞 `T3D_EINPROGRESS`、`getSocketError()` 返回逻辑以及 `T3DSocketType.h` `<sys/socket.h>` 小写
- [x] **OP-04**：修复 `UnixDir` 构造初始化/析构 `close()`、`findNextFile()` 递归改迭代，以及 `OSXDir`/`UnixDir` 对 `m_pDirent` 判空

### Phase 2（P1）
- [x] **OP-05**：补齐 `OSXSemaphore::tryLock`（`pthread_cond_timedwait`）及 `OSXCriticalSection`/`OSXMutex`/`OSXRecursiveMutex` 有限超时实现
- [x] **OP-06**：升级 `PosixProcess::start()` 支持引号与转义参数解析，修正 `wait()` 超时边界与析构回收
- [x] **OP-07**：收口 `OSXDeviceInfo`（`setSoftwareVersion`、去前导空格、按 `cpu_type_t` 分流 `subtype`、受限沙盒下 `hw.ncpu`/`mCPUArchitecture` 回退、统一 `@autoreleasepool`、`uint64_t mSystemRAM`）
- [x] **OP-08**：`OSXDir::getCreationTime` 切到 `st_birthtimespec`，落地 `Dir::getCompany()/getAppName()` 或只读 Bundle 下的 `~/Library/Caches` 与 `~/Library/Application Support/.../Save` 策略
- [x] **OP-09**：`OSXThread::setAffinityMask()` 检查返回值并容忍 Apple Silicon `KERN_NOT_SUPPORTED`，补齐 `PosixThread::suspend()` 跨平台契约注释

### Phase 3（P2）
- [x] **OP-10**：实现 `OSXDebugMemManager`（`backtrace` + `dladdr` + `abi::__cxa_demangle` + 任意 2 的幂对齐支持），接入 `T3DMemoryManager.cpp`，并在 `source/Platform/CMakeLists.txt` 的 macOS Debug 构建中显式定义 `DEBUG` 以激活 `T3D_DEBUG`
- [x] **OP-11**：修正 `T3DMacro.h` 非 Windows 平台的 `FORCEINLINE` 定义为 `inline __attribute__((always_inline))`
- [x] **OP-12**：清理 `source/Platform/CMakeLists.txt` 重复 `Desktop` 收集并显式链接 `CoreServices` 与 `CoreGraphics`，统一 `OSXFactory` 的 `T3D_NEW` 与 `OSXConsole` 的空指针判空/`fflush`
- [x] **OP-13**：同步更新 `Tiny3D-Capability-Status-todo.md` 与 `Tiny3D-Architecture.md`
- [x] **最终验收**：完成第 3 节编译（`T3DPlatform` Debug/Release、`01-HelloApp`、`rpp`）与全部 7 项端到端实机功能回归验证（0 失败、主进程 0 内存泄漏）
