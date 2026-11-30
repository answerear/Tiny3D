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

#ifndef __T3D_WIN32_FS_MONITOR_H__
#define __T3D_WIN32_FS_MONITOR_H__


#include <windows.h>
#include "Adapter/T3DFSMonitorInterface.h"
#include "T3DRunnable.h"
#include "T3DSyncObject.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 基于 ReadDirectoryChangesW 异步 I/O 与后台监控线程的 Windows 文件系统监控器
     */
    class Win32FSMonitor
        : public IFSMonitor
        , public Runnable
    {
    public:
        /**
         * \brief 构造监控器并创建用于保护变更队列的 Mutex
         */
        Win32FSMonitor();

        /**
         * \brief 析构监控器，释放互斥量与监控线程对象并关闭原生句柄
         */
        ~Win32FSMonitor() override;

        /**
         * \brief 保存监控配置并启动名为 "FileSystemMonitorThread" 的后台监控线程
         * \param [in] path : 要监控的根目录路径（UTF-8）
         * \param [in] excludeExts : 需要忽略的文件扩展名列表（按 Dir::parsePath 解析出的 ext 匹配）
         * \param [in] excludeFolders : 需要忽略的条目名列表（按 Dir::parsePath 解析出的 title 匹配）
         * \param [in] onChanged : 检测到目录变化时在 poll() 中触发的回调函数
         * \return 返回 mThread->start() 的结果（线程及目录句柄初始化成功时返回 T3D_OK）
         */
        TResult startWatching(const String &path, const FSMonitorExts &excludeExts, const FSMonitorExcludes &excludeFolders, const FSMonitorOnChanged &onChanged) override;

        /**
         * \brief 在调用线程中按先进先出顺序消费已入队的变更事件并触发回调
         * \return 固定返回 T3D_OK
         */
        TResult poll() override;

        /**
         * \brief 停止监控并等待后台线程结束（内部调用 stop()）
         * \return 固定返回 T3D_OK
         */
        TResult stopWatching() override;

        /// 获取当前配置的监控根路径
        const String &getPath() const override { return mPath;}

    protected:
        /**
         * \brief 关闭异步重叠事件句柄与目录句柄并将两者置为 nullptr
         */
        void close();

        /**
         * \brief 后台线程初始化回调：以 FILE_LIST_DIRECTORY 与重叠 I/O 模式打开监控目录并创建事件句柄
         * \return 目录句柄打开成功返回 true；失败时清空路径、排除列表与回调并返回 false
         */
        bool init() override;

        /**
         * \brief 后台监控线程主循环：持续调用 ReadDirectoryChangesW 监听增删改及重命名事件并过滤入队
         * \return 退出循环后固定返回 T3D_OK
         * \remarks 仅监听 FILE_NOTIFY_CHANGE_FILE_NAME、FILE_NOTIFY_CHANGE_DIR_NAME 与 FILE_NOTIFY_CHANGE_LAST_WRITE；仅当 mOnChanged 非空且映射动作不为 FSMonitorAction::kNone 时加锁入队
         */
        TResult run() override;

        /**
         * \brief 将运行标志置为 false、调用 CancelIoEx 取消异步读目录请求，并阻塞等待监控线程退出
         */
        void stop() override;

        /**
         * \brief 后台线程退出回调，内部调用 close() 清理句柄
         */
        void exit() override;
        
    protected:
        /// 被监控目录的 Win32 文件句柄
        HANDLE mDirHandle {nullptr};
        /// 未使用的停止事件句柄（当前实现通过 CancelIoEx 中断读操作）
        HANDLE mStopEvent {nullptr};
        /// 用于 ReadDirectoryChangesW 异步读取的重叠 I/O 结构
        OVERLAPPED mOverlapped {};
        
        /// 线程是否在运行
        bool mIsRunning {false};
        /// 监控线程
        RunnableThread *mThread {nullptr};
        /// 用于异步线程在主线程回调
        ChangedItemQueue mChangedItemsQ {};
        /// 回调队列互斥量
        Mutex *mChangedQMutex {};
        
        /// 要监控的路径
        String mPath {};
        /// 排除监控的文件扩展名列表
        FSMonitorExts mExcludeExts {};
        /// 排除监控文件夹列表
        FSMonitorExcludes mExcludeFolders {};
        /// 变化回调
        FSMonitorOnChanged mOnChanged {nullptr};
    };
}


#endif  /*__T3D_WIN32_FS_MONITOR_H__*/
