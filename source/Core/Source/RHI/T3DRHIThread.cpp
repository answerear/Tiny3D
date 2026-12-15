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


#include "RHI/T3DRHIThread.h"
#include "Kernel/T3DAgent.h"
#include "RHI/T3DRHICommand.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    RHIThreadPtr RHIThread::create()
    {
        return T3D_NEW RHIThread();
    }
    
    //--------------------------------------------------------------------------

    RHIThread::RHIThread()
    {
        
    }

    //--------------------------------------------------------------------------

    RHIThread::~RHIThread()
    {
        for (int32_t i = 0; i < kMaxCommandLists; ++i)
        {
            for (RHICommand *cmd : mCommandLists[i])
            {
                cmd->~RHICommand();
            }
            mCommandLists[i].clear();
            mArenas[i].release();
        }
    }

    //--------------------------------------------------------------------------

    bool RHIThread::init()
    {
        mHanldeCommandListIdx = 0;
        mEnqueueCommandListIdx = (mHanldeCommandListIdx + 1) % kMaxCommandLists;
        for (int32_t i = 0; i < kMaxCommandLists; ++i)
        {
            mCommandLists[i].reserve(4096);
        }
        mIsRunning = true;
        return true;
    }

    //--------------------------------------------------------------------------

    void *RHIThread::CommandArena::allocate(size_t size, size_t alignment)
    {
        if (alignment == 0)
        {
            alignment = alignof(std::max_align_t);
        }

        while (mCurrentBlockIdx < mBlocks.size())
        {
            Block &block = mBlocks[mCurrentBlockIdx];
            const uintptr_t base = reinterpret_cast<uintptr_t>(block.data);
            const uintptr_t cur = base + block.used;
            const uintptr_t aligned = (cur + alignment - 1) & ~(static_cast<uintptr_t>(alignment) - 1);
            const size_t nextUsed = static_cast<size_t>(aligned - base) + size;
            if (nextUsed <= block.capacity)
            {
                block.used = nextUsed;
                return reinterpret_cast<void*>(aligned);
            }
            ++mCurrentBlockIdx;
        }

        const size_t minRequired = size + alignment;
        const size_t blockCap = (minRequired > kDefaultBlockSize) ? minRequired : kDefaultBlockSize;
        uint8_t *mem = new uint8_t[blockCap];

        Block block;
        block.data = mem;
        block.capacity = blockCap;

        const uintptr_t base = reinterpret_cast<uintptr_t>(block.data);
        const uintptr_t aligned = (base + alignment - 1) & ~(static_cast<uintptr_t>(alignment) - 1);
        block.used = static_cast<size_t>(aligned - base) + size;

        mBlocks.push_back(block);
        mCurrentBlockIdx = mBlocks.size() - 1;
        return reinterpret_cast<void*>(aligned);
    }

    //--------------------------------------------------------------------------

    void RHIThread::CommandArena::reset()
    {
        for (auto &block : mBlocks)
        {
            block.used = 0;
        }
        mCurrentBlockIdx = 0;
    }

    //--------------------------------------------------------------------------

    void RHIThread::CommandArena::release()
    {
        for (auto &block : mBlocks)
        {
            delete[] block.data;
            block.data = nullptr;
            block.capacity = 0;
            block.used = 0;
        }
        mBlocks.clear();
        mCurrentBlockIdx = 0;
    }

    //--------------------------------------------------------------------------

    void *RHIThread::allocateCommandMemory(size_t size, size_t alignment)
    {
        return mArenas[mEnqueueCommandListIdx].allocate(size, alignment);
    }

    //--------------------------------------------------------------------------

    void RHIThread::exchange()
    {
        const int64_t startUs = DateTime::currentMicroSeconds();
        auto &cmdList = mCommandLists[mHanldeCommandListIdx];
        for (RHICommand *cmd : cmdList)
        {
            cmd->~RHICommand();
        }
        cmdList.clear();
        mArenas[mHanldeCommandListIdx].reset();
        mLastCommandClearUs = DateTime::currentMicroSeconds() - startUs;
        mHanldeCommandListIdx = mEnqueueCommandListIdx;
        mEnqueueCommandListIdx = (mHanldeCommandListIdx + 1) % kMaxCommandLists;
    }

    //--------------------------------------------------------------------------

    void RHIThread::resume()
    {
        exchange();
        mEvent.trigger();
    }

    //--------------------------------------------------------------------------

    TResult RHIThread::run()
    {
        while (true)
        {
            // 线程等待
            mEvent.wait();

            if (!mIsRunning)
                break;

            // 在 RHI 线程上执行一次性初始化（如绑定 GL context）
            if (mThreadInitCallback)
            {
                mThreadInitCallback();
                mThreadInitCallback = nullptr;
            }
            
            // 循环执行 RHI 命令
            const auto &cmdList = mCommandLists[mHanldeCommandListIdx];
            const int64_t execStartUs = DateTime::currentMicroSeconds();
            for (auto &command : cmdList)
            {
                command->execute();
            }
            mLastExecutedCommandCount.store(static_cast<uint32_t>(cmdList.size()), std::memory_order_relaxed);
            mLastExecuteUs.store(DateTime::currentMicroSeconds() - execStartUs, std::memory_order_release);
            
            T3D_AGENT.resumeEngineThread();
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void RHIThread::stop()
    {
        mIsRunning = false;
        mEvent.trigger();
    }
    
    //--------------------------------------------------------------------------

    void RHIThread::exit()
    {

    }
    
    //--------------------------------------------------------------------------

    TResult RHIThread::addCommand(RHICommand *command)
    {
        mCommandLists[mEnqueueCommandListIdx].push_back(command);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    T3D_INSTANTIATE_SINGLETON(RHIThread)
}
