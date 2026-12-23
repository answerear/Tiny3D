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
#include <pthread.h>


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

    /**
     * \brief 带泄漏链表、首尾魔数、对齐支持与 backtrace 调用栈的 macOS 调试内存管理器
     */
    class OSXDebugMemManager : public MemoryManager
    {
    public:
        /// 构造并初始化链表互斥量
        OSXDebugMemManager();

        /// 禁止拷贝构造
        OSXDebugMemManager(const OSXDebugMemManager &) = delete;

        /// 禁止移动构造
        OSXDebugMemManager(OSXDebugMemManager &&) = delete;

        /// 打印泄漏信息、释放残留块并销毁互斥量
        ~OSXDebugMemManager() override;

        /// 禁止拷贝赋值
        OSXDebugMemManager &operator=(const OSXDebugMemManager &) = delete;

        /// 禁止移动赋值
        OSXDebugMemManager &operator=(OSXDebugMemManager &&) = delete;

        /**
         * \brief 分配带 Block 头、首尾魔数、对齐偏移和 backtrace 调用栈的调试内存块
         * \param [in] size : 用户区字节数；为 0 时按 1 字节分配
         * \param [in] alignment : 对齐字节数；大于 1 时按向上取整到 2 的幂进行对齐
         * \param [in] isArray : 记录是否为数组分配
         * \return 对齐后的用户区指针；分配失败返回 nullptr
         */
        void *allocate(size_t size, uint32_t alignment, bool isArray) override;

        /**
         * \brief 校验首尾魔数与元信息，从泄漏链表摘除并释放底层内存块
         * \param [in] addr : allocate 返回的用户区指针；为 nullptr 时直接返回
         * \param [in] alignment : 对齐字节数
         * \param [in] isArray : 是否为数组释放
         */
        void deallocate(uint8_t *addr, uint32_t alignment, bool isArray) override;

        /// 空实现（符号在 printInfo 中通过 dladdr 与 __cxa_demangle 解析）
        void exit() override;

    private:
        enum : uint32_t
        {
            kBeginMask = 0xDEADC0DE,
            kEndMask = 0xDEADC0DE,
            kRecordNum = 32,
            kMaxCallStacks = 32,
        };

        struct Block
        {
            void *rawPtr {nullptr};
            size_t size {0};
            size_t allocSize {0};
            void *address[kMaxCallStacks] {nullptr};
            uint16_t callStackCount {0};
            bool isArray {false};
            bool isAlignment {false};
            Block *prev {nullptr};
            Block *next {nullptr};
        };

        void insertBlock(Block *block);
        void removeBlock(Block *block);
        void freeLeakMem();
        void printInfo();

        size_t mNewCallsCount {0};
        size_t mDeleteCallsCount {0};
        Block *mHead {nullptr};
        Block *mTail {nullptr};
        uint32_t mNumBlocks {0};
        uint32_t mMaxNumBlocks {0};
        size_t mNumBytes {0};
        size_t mMaxNumBytes {0};
        uint32_t mSizeRecord[kRecordNum] {0};
        bool mDestroyed {false};

        pthread_mutex_t mMutex;
    };
}


#endif  /*__T3D_OSX_MEMORY_MANAGER_H__*/
