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

#ifndef __T3D_WIN32_MEMORY_MANAGER_H__
#define __T3D_WIN32_MEMORY_MANAGER_H__


#include "T3DMemoryManager.h"
#include <windows.h>

#include "../../../../Utils/Include/T3DVariant.h"

namespace Tiny3D
{
    /**
     * \brief Windows 平台常规内存管理器，直接委托系统全局 new/delete 分配与释放
     */
    class Win32MemManager : public MemoryManager
    {
    public:
        /// 默认构造
        Win32MemManager();

        /// 禁止拷贝构造
        Win32MemManager(const Win32MemManager &) = delete;

        /// 禁止移动构造
        Win32MemManager(Win32MemManager &&) = delete;

        /// 默认析构
        ~Win32MemManager() override;

        /// 禁止拷贝赋值
        Win32MemManager &operator=(const Win32MemManager &) = delete;

        /// 禁止移动赋值
        Win32MemManager &operator=(Win32MemManager &&) = delete;

        /**
         * \brief 分配指定字节数的内存块
         * \param [in] size : 请求分配的字节数
         * \param [in] alignment : 对齐字节数（当前实现中忽略）
         * \param [in] isArray : 是否数组分配（当前实现中忽略）
         * \return 调用 ::operator new(size) 返回的内存指针
         */
        void *allocate(size_t size, uint32_t alignment, bool isArray) override;

        /**
         * \brief 释放先前由 allocate 分配的内存块
         * \param [in] addr : 待释放的内存地址
         * \param [in] alignment : 对齐字节数（当前实现中忽略）
         * \param [in] isArray : 是否数组释放（当前实现中忽略）
         */
        void deallocate(uint8_t *addr, uint32_t alignment, bool isArray) override;

        /**
         * \brief 退出清理接口（当前为空实现）
         */
        void exit() override;
    };

    /**
     * \brief 带内存越界哨兵校验、调用栈追踪与泄漏统计报告的 Windows 调试内存管理器
     */
    class DebugMemManager : public MemoryManager
    {
    public:
        /**
         * \brief 构造调试内存管理器，加载 dbghelp.dll 并初始化内部互斥临界区
         */
        DebugMemManager();

        /// 禁止拷贝构造
        DebugMemManager(const DebugMemManager &) = delete;

        /// 禁止移动构造
        DebugMemManager(DebugMemManager &&) = delete;

        /**
         * \brief 析构调试内存管理器：打印内存统计与泄漏信息、卸载 dbghelp.dll、释放未回收内存节点并销毁临界区
         */
        ~DebugMemManager() override;

        /// 禁止拷贝赋值
        DebugMemManager &operator=(const DebugMemManager &) = delete;

        /// 禁止移动赋值
        DebugMemManager &operator=(DebugMemManager &&) = delete;

        /**
         * \brief 分配带 Block 元数据、首尾哨兵掩码及调用栈信息的调试内存块
         * \param [in] size : 请求分配的字节数
         * \param [in] alignment : 对齐字节数；大于 0 时在块元信息中标记为对齐分配（当前未按 alignment 偏移地址）
         * \param [in] isArray : 是否数组分配，记录到块元信息供释放时断言校验
         * \return 成功返回用户可用数据区起始指针；size 为 0 或 malloc 失败时返回 nullptr
         * \remarks 分配过程通过 RtlCaptureStackBackTrace 捕获最多 kMaxCallStacks 层栈帧，并在全局临界区保护下加入跟踪链表与更新统计信息
         */
        void *allocate(size_t size, uint32_t alignment, bool isArray) override;

        /**
         * \brief 校验哨兵掩码及分配属性后从跟踪链表移除并释放调试内存块
         * \param [in] addr : allocate 返回的用户数据区指针；为 nullptr 时直接返回
         * \param [in] alignment : 对齐字节数，释放时通过 T3D_ASSERT 校验是否与分配时一致
         * \param [in] isArray : 是否数组释放，释放时通过 T3D_ASSERT 校验是否与分配时一致
         * \remarks 通过 T3D_ASSERT 校验首尾哨兵 kBeginMask / kEndMask 及统计计数，随后在临界区保护下移出链表并调用 free
         */
        void deallocate(uint8_t *addr, uint32_t alignment, bool isArray) override;

        /**
         * \brief 遍历当前尚未释放的 Block 链表，为每帧调用栈地址解析源码文件与行号
         */
        void exit() override;
        
    private:
        /**
         * \brief 调试内存跟踪内部常量
         */
        enum : uint32_t
        {
            /// 分配块头部哨兵魔数
            kBeginMask = 0xDEADC0DE,
            /// 分配块尾部哨兵魔数
            kEndMask = 0xDEADC0DE,
            /// 按 2 的幂统计分配大小的桶数量
            kRecordNum = 32,
            /// 单个块最多记录的调用栈帧层数
            kMaxCallStacks = 32,
        };
        
        /**
         * \brief 单个调试内存块的元信息与双向链表节点
         */
        struct Block
        {
            /// 申请空间大小
            size_t size {0};
            /// 申请内存时候的调用堆栈信息
            void *address[kMaxCallStacks] {nullptr};
            /// 申请内存时候的文件名
            char callstacks[kMaxCallStacks][MAX_PATH] {};
            /// 申请内存时候文件对应行数
            int32_t line[kMaxCallStacks] {0};
            /// 堆栈层数
            uint16_t callStackCount {0};
            /// 是否数组
            bool isArray {false};
            /// 是否字节对齐
            bool isAlignment {false};
            /// 前一节点
            Block *prev {nullptr};
            /// 后一节点
            Block *next {nullptr};
        };

        /**
         * \brief 将内存块节点追加到双向链表尾部（mHead / mTail）
         * \param [in] block : 待插入的 Block 节点指针
         */
        void insertBlock(Block *block);

        /**
         * \brief 将指定内存块节点从双向链表（mHead / mTail）中摘除
         * \param [in] block : 待移除的 Block 节点指针
         */
        void removeBlock(Block *block);

        /**
         * \brief 通过 DbgHelp 的 SymGetLineFromAddr64 查询指令地址对应的源码文件与行号
         * \param [in] address : 调用栈中的指令地址
         * \param [out] szFile : 接收源码文件路径的缓冲区（容量 MAX_PATH）
         * \param [out] line : 接收源码行号
         * \return 查询成功返回 true，失败返回 false
         */
        bool getFileAndLine(const void *address, char szFile[MAX_PATH], int32_t &line);

        /**
         * \brief 加载 dbghelp.dll（优先可执行文件同目录，其次系统目录）并解析符号与栈回溯函数指针
         * \return 所需 8 个函数指针均解析成功并完成 SymInitialize 时返回 true，否则返回 false
         */
        bool initDbgHelpLib();

        /**
         * \brief 卸载 dbghelp.dll、关闭进程句柄并重置内部 DbgHelp 函数指针为 nullptr
         */
        void freeDbgHelpLib();

        /**
         * \brief 遍历链表并 free 所有尚未释放的 Block 内存块
         */
        void freeLeakMem();

        /**
         * \brief 通过 OutputDebugString 输出峰值内存统计、块大小分布及未释放内存块的调用栈详情
         */
        void printInfo();

        /// 调用 new 次数
        size_t mNewCallsCount {0};
        /// 调用 delete 次数
        size_t mDeleteCallsCount {0};
        /// 内存块链表头
        Block *mHead {nullptr};
        /// 内存块链表尾
        Block *mTail {nullptr};
        /// 内存块数量
        uint32_t mNumBlocks {0};
        /// 最多申请内存块
        uint32_t mMaxNumBlocks {0};
        /// 当前申请的字节数
        size_t mNumBytes {0};
        /// 最多申请字节数
        size_t mMaxNumBytes {0};
        /// 记录在 2 的 n 次方范围内的内存申请次数
        /// 也就是按照 1、2、4、8、16 ... 等划分范围，统计分配内存区块落在某个范围的数量
        uint32_t mSizeRecord[kRecordNum] {0};
    };
}


#endif  /*__T3D_WIN32_MEMORY_MANAGER_H__*/
