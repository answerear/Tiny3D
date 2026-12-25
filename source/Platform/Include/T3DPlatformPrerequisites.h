/*******************************************************************************
 * MIT License
 *
 * Copyright (c) 2024 Answer Wong
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 ******************************************************************************/

#ifndef __T3D_PLATFORM_PREREQUISITES_H__
#define __T3D_PLATFORM_PREREQUISITES_H__


#if defined T3DPLATFORM_EXPORT
    /// 已定义 T3DPLATFORM_EXPORT 时展开为 T3D_EXPORT_API
    #define T3D_PLATFORM_API    T3D_EXPORT_API
#else
    /// 未定义 T3DPLATFORM_EXPORT 时展开为 T3D_IMPORT_API
    #define T3D_PLATFORM_API    T3D_IMPORT_API
#endif


#include "T3DType.h"


namespace Tiny3D
{
    class System;
    class Application;
    class Window;
    class TimerManager;
    class ITimerListener;
    class DateTime;
    class Console;
    class DeviceInfo;
    class Dir;
    class DataStream;
    class FileDataStream;
    class MemoryDataStream;
    class Locale;
    class Process;
    class Socket;
    class TCPConnection;
    class TCPListener;
    class ZipAssetManager;
    class SystemServices;
    class FileDialog;

    /**
     * \brief 进程枚举回调。参数依次是进程 ID 和进程名
     * \return Win32Platform 与 OSXPlatform 在回调返回 true 时停止枚举。OSXPlatform 与 AndroidPlatform 在回调为空时直接返回，Win32Platform 调用前不检查空回调。AndroidPlatform 在回调返回 false 时停止枚举
     */
    using OnTraverseProcess = TFunction<bool(ulong_t pid, const String &pname)>;

    /**
     * \brief 定时器到期回调。参数依次是定时器 ID 和 dt
     * \remarks TimerService::update 把 dt 设为当前毫秒时间减去该 Timer 的 timestamp。startTimer 把 timestamp 设为当时的 currentMSecsSinceEpoch。循环定时器重新入队时拷贝原 Timer，不改 timestamp。pollEvents 把存活事件的 timerID 与这个 dt 传给回调。
     */
    using TimerCallback = TFunction<void(ID timerID, uint32_t dt)>;

    /**
     * \brief 文件系统监控事件类别，底层类型为 uint32_t
     */
    enum class FSMonitorAction : uint32_t
    {
        /// 值为 0。映射系统事件前的初值。对不上增删改或重命名时保持该值，Win32、OSX 与 Linux 的监控实现不会把它送进变化回调
        kNone = 0,
        /// Windows 的 FILE_ACTION_ADDED、Linux 的 IN_CREATE、OSX 的 kFSEventStreamEventFlagItemCreated 映射为此值
        kAdded,
        /// Windows 的 FILE_ACTION_REMOVED、Linux 的 IN_DELETE、OSX 的 kFSEventStreamEventFlagItemRemoved 映射为此值
        kRemoved,
        /// Windows 的 FILE_ACTION_MODIFIED、Linux 的 IN_MODIFY 映射为此值。OSX 在条目修改、inode 元数据修改或扩展属性修改标志置位时也映射为此值
        kModifed,
        /// Windows 的 FILE_ACTION_RENAMED_OLD_NAME、Linux 的 IN_MOVED_FROM 映射为此值。OSX 在重命名标志置位且 access(path, F_OK) 非 0 时映射为此值
        kRenamedOld,
        /// Windows 的 FILE_ACTION_RENAMED_NEW_NAME、Linux 的 IN_MOVED_TO 映射为此值。OSX 在重命名标志置位且 access(path, F_OK) 为 0 时映射为此值
        kRenamedNew,
    };
        
    /// 监控时要排除的扩展名字符串列表。startWatching 将其保存。Win32 在 Dir::parsePath 得到的 ext 出现在列表中时跳过该事件；OSX 与 Linux 调用 isExcludedExt
    using FSMonitorExts = TList<String>;
    /// 监控时要排除的名称字符串列表。startWatching 将其保存。Win32 在 Dir::parsePath 得到的 title 出现在列表中时跳过该事件；OSX 与 Linux 调用 isExcludedFolder
    using FSMonitorExcludes = TList<String>;
    /**
     * \brief 文件系统变化回调。第一个参数是路径，第二个参数是 FSMonitorAction
     * \remarks Win32FSMonitor、OSXFSMonitor、LinuxFSMonitor 在过滤之后调用它。
     */
    using FSMonitorOnChanged = TFunction<void(const String&, FSMonitorAction)>;
}
 

#endif  /*__T3D_PLATFORM_PREREQUISITES_H__*/