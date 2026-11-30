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

#ifndef __T3D_LINUX_FS_MONITOR_H__
#define __T3D_LINUX_FS_MONITOR_H__


#include "T3DNoncopyable.h"
#include "Adapter/T3DFSMonitorInterface.h"
#include "Memory/T3DMemory.h"
#include <sys/inotify.h>


namespace Tiny3D
{
    /**
     * \brief 用 inotify 递归监视目录，并把事件映射成 FSMonitorAction 回调
     */
    class LinuxFSMonitor : public IFSMonitor, public Noncopyable
    {
    public:
        /// 构造时把 inotify fd 置为 -1
        LinuxFSMonitor();

        /// 析构时调用 stopWatching()
        ~LinuxFSMonitor() override;

        /**
         * \brief 创建非阻塞 inotify，并对 path 递归添加监视
         * \param [in] path : 起始目录，同时写入 mPath
         * \param [in] excludeExts : 要排除的扩展名，保存后供 isExcludedExt 使用
         * \param [in] excludeFolders : 要排除的目录名，保存后供 isExcludedFolder 使用
         * \param [in] onChanged : 变化回调，保存到 mOnChanged
         * \return inotify_init1(IN_NONBLOCK) 失败返回 T3D_ERR_FAIL，否则返回 T3D_OK
         * \remarks 不关闭已有的 inotify fd。addWatchRecursive 是否成功不影响返回值
         */
        TResult startWatching(const String &path, const FSMonitorExts &excludeExts, const FSMonitorExcludes &excludeFolders, const FSMonitorOnChanged &onChanged) override;

        /**
         * \brief 非阻塞取出 inotify 事件并回调
         * \return mInotifyFd 小于 0 时返回 T3D_ERR_FAIL。poll 超时、poll 失败或 read 无数据时返回 T3D_OK。处理完本次读到的事件后也返回 T3D_OK
         * \remarks poll 超时为 0。名为空或监视描述符不在表中的事件被忽略。目录用 isExcludedFolder(事件名) 过滤，文件用 isExcludedExt 过滤。
         *          IN_CREATE 映射为 FSMonitorAction::kAdded，同时是目录时再对全路径 addWatchRecursive；IN_DELETE 为 kRemoved；IN_MODIFY 为 kModifed；
         *          IN_MOVED_FROM 为 kRenamedOld；IN_MOVED_TO 为 kRenamedNew。多个标志同时置位时按该 if-else 只取先匹配的一个。
         *          动作为 kNone 或 mOnChanged 为空时不调用。全路径为监视目录、"/" 与事件名拼接
         */
        TResult poll() override;

        /**
         * \brief 移除全部监视并关闭 inotify
         * \return 始终返回 T3D_OK
         * \remarks fd 大于等于 0 时对每个 watch 调用 inotify_rm_watch，清空描述符表，close 并把 fd 置为 -1。无论是否在监视，都清空 mPath 和 mOnChanged。不清除排除列表
         */
        TResult stopWatching() override;

        /// 返回 mPath 的引用。尚未 startWatching 或已经 stopWatching 时为空串
        const String &getPath() const override;

    protected:
        /**
         * \brief 为目录及其未排除的子目录添加 inotify 监视
         * \param [in] path : 目录路径
         * \remarks 监视 IN_CREATE、IN_DELETE、IN_MODIFY、IN_MOVED_FROM、IN_MOVED_TO。wd 大于等于 0 时记入 mWatchDescriptors。
         *          opendir 失败则返回，此时本目录的监视可能已经加上。跳过 "."、".."、非 DT_DIR，以及 isExcludedFolder 为 true 的子目录
         */
        void addWatchRecursive(const String &path);

        /**
         * \brief 判断文件名扩展名是否在排除表中
         * \param [in] filename : 文件名
         * \return 没有 '.' 时返回 false。否则取最后一个 '.' 及其后的子串（含点），与 mExcludeExts 中任一项全等则返回 true
         */
        bool isExcludedExt(const String &filename) const;

        /**
         * \brief 判断目录名是否在排除表中
         * \param [in] folder : 目录名，按字符串全等比较，不拼全路径
         * \return 与 mExcludeFolders 中任一项全等时返回 true，否则返回 false
         */
        bool isExcludedFolder(const String &folder) const;

        int                         mInotifyFd;
        String                      mPath;
        FSMonitorExts               mExcludeExts;
        FSMonitorExcludes           mExcludeFolders;
        FSMonitorOnChanged          mOnChanged;
        TMap<int, String>           mWatchDescriptors;
    };
}


#endif  /*__T3D_LINUX_FS_MONITOR_H__*/
