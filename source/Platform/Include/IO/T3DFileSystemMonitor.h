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

#ifndef __T3D_FILESYSTEM_MONITOR_H__
#define __T3D_FILESYSTEM_MONITOR_H__


#include "T3DMacro.h"
#include "T3DPlatformPrerequisites.h"
#include "T3DNoncopyable.h"
#include "Thread/T3DRunnable.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    class IFSMonitor;
    class Mutex;
    
    /**
     * \brief 目录监视门面。构造时创建平台 IFSMonitor，并用静态表登记正在监视的实例
     */
    class T3D_PLATFORM_API FileSystemMonitor : public Allocator, public Noncopyable
    {
    public:
        /**
         * \brief 向平台工厂要一个 IFSMonitor 并保存到 mMonitor
         * \remarks 工厂返回空时 mMonitor 为 nullptr，startMonitor 与 stopMonitor 会返回 T3D_ERR_NOT_IMPLEMENT
         */
        FileSystemMonitor();
        
        /**
         * \brief 先 stopMonitor，再释放 mMonitor
         */
        ~FileSystemMonitor() override;

        /**
         * \brief 开始监视 path，成功后把 this 登记进静态表
         * \param [in] path : 传给平台 startWatching，并在成功时作为静态表的键
         * \param [in] excludeExts : 原样传给平台监视器的扩展名排除列表
         * \param [in] excludeFolders : 原样传给平台监视器的名称排除列表
         * \param [in] onChanged : 原样传给平台监视器的变更回调
         * \return mMonitor 为空时返回 T3D_ERR_NOT_IMPLEMENT。否则返回平台 startWatching 的结果
         * \remarks 结果为 T3D_OK 时以 path 为键 emplace。表里已有相同 path 时不替换原来的指针
         */
        TResult startMonitor(const String &path, const FSMonitorExts &excludeExts, const FSMonitorExcludes &excludeFolders, const FSMonitorOnChanged &onChanged);

        /**
         * \brief 停止监视，成功后按平台记录的路径从静态表移除
         * \return mMonitor 为空时返回 T3D_ERR_NOT_IMPLEMENT。否则返回平台 stopWatching 的结果
         * \remarks 结果为 T3D_OK 时用 mMonitor->getPath() 作为键 erase，不用 startMonitor 当时传入的 path
         */
        TResult stopMonitor();

        /**
         * \brief 让平台监视器取出已捕获的变更
         * \remarks mMonitor 为空时不做事。mMonitor 非空时调用其 poll，并忽略返回值
         */
        void update();

        /**
         * \brief 对静态表里的每个监视器调用 update
         * \remarks 先复制静态表快照再遍历，且每次调用前确认条目仍有效，允许在回调内安全调用 stopMonitor 或 startMonitor
         */
        static void poll();

    protected:
        /// 监视路径到 FileSystemMonitor 的映射
        using Monitors = TMap<String, FileSystemMonitor*>;
        
        /// startMonitor 成功时 emplace，stopMonitor 成功时按平台记录的路径 erase
        static Monitors msMonitors;

        /// 构造时创建的平台监视器。工厂失败时为 nullptr，析构时释放
        IFSMonitor *mMonitor {nullptr};
    };
}


#endif  /*__T3D_FILESYSTEM_MONITOR_H__*/
