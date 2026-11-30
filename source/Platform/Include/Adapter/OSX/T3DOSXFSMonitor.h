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

#ifndef __T3D_OSX_FS_MONITOR_H__
#define __T3D_OSX_FS_MONITOR_H__


#include "T3DNoncopyable.h"
#include "Adapter/T3DFSMonitorInterface.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    class Mutex;

    /**
     * \brief 用 FSEvents 监视目录，变化先入队，由 poll 回调
     */
    class OSXFSMonitor : public IFSMonitor, public Noncopyable
    {
    public:
        /**
         * \brief 分配保护变化队列的 Mutex
         */
        OSXFSMonitor();

        /**
         * \brief 停止监视并释放队列互斥量
         */
        ~OSXFSMonitor() override;

        /**
         * \brief 开始监视目录
         * \param [in] path : 监视路径；为空返回 T3D_ERR_INVALID_PARAM
         * \param [in] excludeExts : 要忽略的扩展名，与路径解析出的扩展名全字匹配
         * \param [in] excludeFolders : 要忽略的名称，与路径解析出的 title 全字匹配
         * \param [in] onChanged : poll 时对每条变化调用；可为 nullptr，此时 poll 只冲刷流、不派发
         * \return 调用成功返回 T3D_OK。path 为空返回 T3D_ERR_INVALID_PARAM。CF 字符串、路径数组、事件流创建或 FSEventStreamStart 失败返回 T3D_ERR_FS_MONITOR_CREATED，并清空路径、排除项与回调
         * \remarks 会先 stopWatching。成功时以文件事件、不合并、0.25 秒延迟，从当前时刻起在全局 utility 队列上启动流
         */
        TResult startWatching(const String &path, const FSMonitorExts &excludeExts, const FSMonitorExcludes &excludeFolders, const FSMonitorOnChanged &onChanged) override;

        /**
         * \brief 冲刷事件流并把队列里的变化交给回调
         * \return 固定返回 T3D_OK
         * \remarks 流非空时调用 FSEventStreamFlushAsync。回调与互斥量都非空时，在锁内逐条调用回调并弹出队列
         */
        TResult poll() override;

        /**
         * \brief 停止事件流并清空监视状态
         * \return 固定返回 T3D_OK
         * \remarks 流非空时 Stop、解除队列、Invalidate 并 Release。互斥量非空时清空变化队列。路径、排除项与回调一并清空
         */
        TResult stopWatching() override;

        /**
         * \brief 返回当前监视路径
         * \return 未在监视或启动失败时为空串
         */
        const String &getPath() const override;

        /**
         * \brief 把 FSEvents 回调里的路径按标志转成动作并入队
         * \param [in] numEvents : 事件条数
         * \param [in] paths : 路径数组；为 nullptr，或 flags、互斥量为 nullptr 时直接返回
         * \param [in] flags : 与 paths 对应的 FSEvent 标志
         * \remarks 跳过空路径。任一排除表非空时，扩展名或 title 命中则跳过。重命名且路径仍存在为 kRenamedNew，否则 kRenamedOld；否则按删除、创建、修改（含 inode 元数据与 xattr）映射。动作为 kNone 的不入队。重命名优先于同条事件上的其他标志
         */
        void enqueueEvents(size_t numEvents, char **paths, const uint32_t *flags);

    protected:

        /**
         * \brief 判断路径扩展名是否在排除表中
         * \param [in] filename : 完整路径
         * \return Dir::parsePath 失败或扩展名为空时返回 false；否则扩展名在 mExcludeExts 中返回 true
         */
        bool isExcludedExt(const String &filename) const;

        /**
         * \brief 判断路径的 title 是否在排除表中
         * \param [in] folder : 完整路径
         * \return Dir::parsePath 失败或 title 为空时返回 false；否则 title 在 mExcludeFolders 中返回 true
         */
        bool isExcludedFolder(const String &folder) const;

        void *                mStream {nullptr};
        Mutex *               mChangedQMutex {nullptr};
        ChangedItemQueue      mChangedItemsQ {};
        String                mPath;
        FSMonitorExts         mExcludeExts;
        FSMonitorExcludes     mExcludeFolders;
        FSMonitorOnChanged    mOnChanged {nullptr};
    };
}


#endif  /*__T3D_OSX_FS_MONITOR_H__*/
