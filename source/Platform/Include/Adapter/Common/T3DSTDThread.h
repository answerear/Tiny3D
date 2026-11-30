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

#ifndef __T3D_STD_THREAD_H__
#define __T3D_STD_THREAD_H__


#include "T3DNoncopyable.h"
#include "Adapter/T3DThreadInterface.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief IThread 的占位实现；各操作都不创建或操作线程
     */
    class STDThread : public IThread
    {
    public:
        /// 默认构造，函数体为空
        STDThread();

        /// 析构，函数体为空
        ~STDThread() override;

        /**
         * \brief 当前实现不启动线程
         * \param [in] routine : 未使用
         * \param [in] parameter : 未使用
         * \param [in] stackSize : 未使用
         * \return 固定返回 T3D_OK
         */
        TResult start(ThreadRoutine routine, void *parameter, uint32_t stackSize) override;

        /**
         * \brief 当前实现不挂起线程
         * \return 固定返回 T3D_OK
         */
        TResult suspend() override;

        /**
         * \brief 当前实现不恢复线程
         * \return 固定返回 T3D_OK
         */
        TResult resume() override;

        /**
         * \brief 当前实现不终止线程
         * \param [in] wait : 未使用
         * \param [in] runnable : 未使用
         * \return 固定返回 T3D_OK
         */
        TResult terminate(bool wait, Runnable *runnable) override;

        /**
         * \brief 当前实现不等待线程结束
         * \return 固定返回 T3D_OK
         */
        TResult wait() override;

        /**
         * \brief 返回线程 ID
         * \return 固定返回 0
         */
        ulong_t getID() const override;
    };
}

#endif  /*__T3D_STD_THREAD_H__*/
