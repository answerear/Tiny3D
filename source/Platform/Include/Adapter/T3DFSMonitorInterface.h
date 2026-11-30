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

#ifndef __T3D_FS_MONITOR_INTERFACE_H__
#define __T3D_FS_MONITOR_INTERFACE_H__


#include "T3DMacro.h"
#include "T3DPlatformPrerequisites.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 一条文件系统变更：动作和对应路径
     */
    struct FSChangedItem
    {
        /**
         * \brief 用动作和路径构造一条变更
         * \param [in] act : 变更动作
         * \param [in] path : 变更路径
         */
        FSChangedItem(FSMonitorAction act, const String &path)
            : action (act)
            , filePath(path)
        {}
            
        /// 变更动作
        FSMonitorAction action {FSMonitorAction::kAdded};
        /// 变更路径
        String filePath {};
    };
    
    /// 待派发的文件系统变更队列
    using ChangedItemQueue = TList<FSChangedItem>;
    
    /**
     * \brief 监视目录树变更，由 poll 把变更交给回调
     */
    class T3D_PLATFORM_API IFSMonitor : public Allocator
    {
        T3D_DECLARE_INTERFACE(IFSMonitor);

    public:
        /**
         * \brief 开始监视 path，并用排除表滤掉不关心的扩展名和目录名
         * \param [in] path : 要监视的目录
         * \param [in] excludeExts : 不通知的扩展名
         * \param [in] excludeFolders : 不通知的目录名
         * \param [in] onChanged : 变更回调。Windows、Linux 与 macOS 在回调为空时不派发
         * \return 调用成功返回 T3D_OK，无法建立监视时返回错误码
         */
        virtual TResult startWatching(const String &path, const FSMonitorExts &excludeExts, const FSMonitorExcludes &excludeFolders, const FSMonitorOnChanged &onChanged) = 0;
        
        /**
         * \brief 取出已捕获的变更并调用 onChanged
         * \return 派发完成返回 T3D_OK。Linux 实现在监视描述符无效时返回 T3D_ERR_FAIL
         */
        virtual TResult poll() = 0;

        /**
         * \brief 停止监视
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult stopWatching() = 0;

        /**
         * \brief 当前监视的根路径
         * \return startWatching 记下的路径引用
         */
        virtual const String &getPath() const = 0;
    };
}

#endif  /*__T3D_FS_MONITOR_INTERFACE_H__*/
