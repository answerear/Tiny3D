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

#ifndef __T3D_ANDROID_MEMORY_MANAGER_H__
#define __T3D_ANDROID_MEMORY_MANAGER_H__


#include "T3DMemoryManager.h"
#include <pthread.h>

namespace Tiny3D
{
    /**
     * \brief Android 内存管理器，分配与释放直接转调全局 operator new / operator delete
     */
    class AndroidMemManager : public MemoryManager
    {
    public:
        /**
         * \brief 构造，函数体为空
         */
        AndroidMemManager();

        /// 禁止拷贝构造
        AndroidMemManager(const AndroidMemManager &) = delete;

        /// 禁止移动构造
        AndroidMemManager(AndroidMemManager &&) = delete;

        /**
         * \brief 析构，函数体为空
         */
        ~AndroidMemManager() override;

        /// 禁止拷贝赋值
        AndroidMemManager &operator=(const AndroidMemManager &) = delete;

        /// 禁止移动赋值
        AndroidMemManager &operator=(AndroidMemManager &&) = delete;

        /**
         * \brief 分配一块内存
         * \param [in] size : 字节数，传给 ::operator new
         * \param [in] alignment : 未使用
         * \param [in] isArray : 未使用
         * \return ::operator new(size) 的指针
         */
        void *allocate(size_t size, uint32_t alignment, bool isArray) override;

        /**
         * \brief 释放 allocate 返回的内存
         * \param [in] addr : 传给 ::operator delete
         * \param [in] alignment : 未使用
         * \param [in] isArray : 未使用
         */
        void deallocate(uint8_t *addr, uint32_t alignment, bool isArray) override;

        /**
         * \brief 退出，函数体为空
         */
        void exit() override;
    };

    /**
     * \brief 带泄漏链表、首尾魔数与调用栈的 Android 调试内存管理器
     */
    class AndroidDebugMemManager : public MemoryManager
    {
    public:
        /**
         * \brief 构造并 pthread_mutex_init 泄漏链表锁
         */
        AndroidDebugMemManager();

        /// 禁止拷贝构造
        AndroidDebugMemManager(const AndroidDebugMemManager &) = delete;

        /// 禁止移动构造
        AndroidDebugMemManager(AndroidDebugMemManager &&) = delete;

        /**
         * \brief 打印泄漏信息、释放残留块并销毁互斥量
         */
        ~AndroidDebugMemManager() override;

        /// 禁止拷贝赋值
        AndroidDebugMemManager &operator=(const AndroidDebugMemManager &) = delete;

        /// 禁止移动赋值
        AndroidDebugMemManager &operator=(AndroidDebugMemManager &&) = delete;

        /**
         * \brief 分配带 Block 头、首尾魔数和调用栈的调试块
         * \param [in] size : 用户区字节数；为 0 时返回 nullptr
         * \param [in] alignment : 仅记录 alignment > 0，不按该值对齐地址
         * \param [in] isArray : 记入 Block::isArray
         * \return 用户区指针；malloc 失败时为 nullptr
         * \note 布局为 Block、kBeginMask、用户区、kEndMask。用 _Unwind_Backtrace 最多抓 kMaxCallStacks 帧。
         *       持锁把块尾插进链表，并更新分配次数、当前/峰值字节与块数，以及按 2 的幂的大小直方图。
         */
        void *allocate(size_t size, uint32_t alignment, bool isArray) override;

        /**
         * \brief 校验魔数后从泄漏链表摘除并 free
         * \param [in] addr : allocate 返回的用户区指针；为 nullptr 时直接返回
         * \param [in] alignment : 与分配时一样，仅用 alignment > 0 对比 Block::isAlignment
         * \param [in] isArray : 用 T3D_ASSERT 对比 Block::isArray
         * \note 回退到 Block 后断言首魔数、尾魔数、数组标记与对齐标记。持锁摘除链表、更新计数后 free 整块。
         */
        void deallocate(uint8_t *addr, uint32_t alignment, bool isArray) override;

        /**
         * \brief 退出，函数体为空
         */
        void exit() override;
        
    private:
        /**
         * \brief 调试块使用的魔数、直方图档数与调用栈帧数上限
         * \note kMaxPathLen 在现有 allocate / printInfo 中未被读取。
         */
        enum : uint32_t
        {
            kBeginMask = 0xDEADC0DE,
            kEndMask = 0xDEADC0DE,
            kRecordNum = 32,
            kMaxCallStacks = 32,
            kMaxPathLen = 256,
        };
        
        /**
         * \brief 一次调试分配的记录：用户大小、调用栈、数组/对齐标记以及双向链表指针
         */
        struct Block
        {
            size_t size {0};
            void *address[kMaxCallStacks] {nullptr};
            uint16_t callStackCount {0};
            bool isArray {false};
            bool isAlignment {false};
            Block *prev {nullptr};
            Block *next {nullptr};
        };

        /**
         * \brief 把块尾插到泄漏链表；链表空时头尾都指向该块
         * \param [in] block : 要链入的块；函数内不判断空指针
         */
        void insertBlock(Block *block);

        /**
         * \brief 从双向链表摘除块，并修正头尾
         * \param [in] block : 待摘除的块
         */
        void removeBlock(Block *block);

        /**
         * \brief 释放链表上残留的块并清空头尾
         * \note 不修改分配计数与字节统计。
         */
        void freeLeakMem();

        /**
         * \brief 用 logcat tag "Tiny3D" 打印峰值、泄漏量、new/delete 次数、块大小分布和调用栈
         * \note 有残留块时按链表逐块打印 size、isArray，并用 dladdr 解析 address 中的符号。
         */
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

        pthread_mutex_t mMutex;
    };
}


#endif  /*__T3D_ANDROID_MEMORY_MANAGER_H__*/
