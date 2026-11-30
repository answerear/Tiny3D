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

#ifndef __T3D_ANDROID_FS_MONITOR_H__
#define __T3D_ANDROID_FS_MONITOR_H__


#include "T3DNoncopyable.h"
#include "Adapter/T3DFSMonitorInterface.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief Android 文件系统监视占位实现，只记录路径，不产生变更回调
     */
    class AndroidFSMonitor : public IFSMonitor, public Noncopyable
    {
    public:
        /**
         * \brief 默认构造，mPath 为空
         */
        AndroidFSMonitor() = default;

        /**
         * \brief 默认析构
         */
        ~AndroidFSMonitor() override = default;

        /**
         * \brief 记下要监视的路径
         * \param [in] path : 写入 mPath
         * \param [in] excludeExts : 未读取
         * \param [in] excludeFolders : 未读取
         * \param [in] onChanged : 未读取
         * \return T3D_OK
         */
        TResult startWatching(const String &path, const FSMonitorExts &excludeExts, const FSMonitorExcludes &excludeFolders, const FSMonitorOnChanged &onChanged) override;

        /**
         * \brief 轮询监视
         * \return T3D_OK，不投递变更
         */
        TResult poll() override;

        /**
         * \brief 清空已记录的路径
         * \return 清空 mPath 后返回 T3D_OK
         */
        TResult stopWatching() override;

        /// 返回 startWatching 记下的路径；stopWatching 之后为空串
        const String &getPath() const override;

    protected:
        String mPath;
    };
}


#endif  /*__T3D_ANDROID_FS_MONITOR_H__*/
