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

#ifndef __T3D_OSX_MEMORY_MANAGER_H__
#define __T3D_OSX_MEMORY_MANAGER_H__


#include "T3DMemoryManager.h"


namespace Tiny3D
{
    /**
     * \brief 用 malloc / posix_memalign 与 free 实现的内存管理器
     */
    class OSXMemManager : public MemoryManager
    {
    public:
        /// 默认构造
        OSXMemManager() = default;

        /// 禁止拷贝构造
        OSXMemManager(const OSXMemManager &) = delete;

        /// 禁止移动构造
        OSXMemManager(OSXMemManager &&) = delete;

        /// 默认析构
        ~OSXMemManager() override = default;

        /// 禁止拷贝赋值
        OSXMemManager &operator=(const OSXMemManager &) = delete;

        /// 禁止移动赋值
        OSXMemManager &operator=(OSXMemManager &&) = delete;

        /**
         * \brief 分配堆内存
         * \param [in] size : 字节数；0 会改成 1
         * \param [in] alignment : 对齐字节。小于等于 1 时用 malloc。大于 1 时若小于 sizeof(void*) 则提升到 sizeof(void*)，再 posix_memalign
         * \param [in] isArray : 未使用
         * \return posix_memalign 失败返回 nullptr。alignment 小于等于 1 时返回 malloc 的结果
         */
        void *allocate(size_t size, uint32_t alignment, bool isArray) override;

        /**
         * \brief 用 free 释放 allocate 得到的地址
         * \param [in] addr : 传给 free 的地址
         * \param [in] alignment : 未使用
         * \param [in] isArray : 未使用
         */
        void deallocate(uint8_t *addr, uint32_t alignment, bool isArray) override;

        /// 空实现
        void exit() override;
    };
}


#endif  /*__T3D_OSX_MEMORY_MANAGER_H__*/
