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

#include "Adapter/OSX/T3DOSXMemManager.h"
#include "T3DMacro.h"
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cxxabi.h>
#include <dlfcn.h>
#include <execinfo.h>


namespace Tiny3D
{
    namespace
    {
        size_t roundUpPowerOfTwo(size_t value)
        {
            size_t result = alignof(void *);
            while (result < value && result < (size_t(1) << 20))
            {
                result <<= 1;
            }
            return result;
        }
    }

    //==========================================================================
    // OSXMemManager
    //==========================================================================

    void *OSXMemManager::allocate(size_t size, uint32_t alignment, bool isArray)
    {
        (void)isArray;

        if (size == 0)
        {
            size = 1;
        }

        if (alignment <= 1)
        {
            return malloc(size);
        }

        size_t align = alignment;
        if (align < sizeof(void *))
        {
            align = sizeof(void *);
        }

        void *ptr = nullptr;
        if (posix_memalign(&ptr, align, size) != 0)
        {
            return nullptr;
        }

        return ptr;
    }

    void OSXMemManager::deallocate(uint8_t *addr, uint32_t alignment, bool isArray)
    {
        (void)alignment;
        (void)isArray;
        free(addr);
    }

    void OSXMemManager::exit()
    {
    }

    //==========================================================================
    // OSXDebugMemManager
    //==========================================================================

    OSXDebugMemManager::OSXDebugMemManager()
    {
        pthread_mutex_init(&mMutex, nullptr);
    }

    OSXDebugMemManager::~OSXDebugMemManager()
    {
        pthread_mutex_lock(&mMutex);
        mDestroyed = true;
        printInfo();
        freeLeakMem();
        pthread_mutex_unlock(&mMutex);
        pthread_mutex_destroy(&mMutex);
    }

    void OSXDebugMemManager::exit()
    {
    }

    void *OSXDebugMemManager::allocate(size_t size, uint32_t alignment, bool isArray)
    {
        const size_t allocSize = (size == 0) ? 1 : size;
        const size_t effectiveAlign = (alignment <= 1)
            ? alignof(std::max_align_t)
            : roundUpPowerOfTwo(alignment);

        const size_t headerReserve = sizeof(Block) + sizeof(Block *) + sizeof(uint32_t);
        const size_t totalSize = headerReserve + effectiveAlign + allocSize + sizeof(uint32_t);

        uint8_t *rawAddr = static_cast<uint8_t *>(malloc(totalSize));
        if (rawAddr == nullptr)
        {
            return nullptr;
        }

        Block *block = reinterpret_cast<Block *>(rawAddr);
        block->rawPtr = rawAddr;
        block->size = size;
        block->allocSize = allocSize;
        block->isArray = isArray;
        block->isAlignment = (alignment > 0);
        block->prev = nullptr;
        block->next = nullptr;

        int frames = ::backtrace(block->address, kMaxCallStacks);
        block->callStackCount = (frames > 0) ? static_cast<uint16_t>(frames) : 0;

        const uintptr_t minUser = reinterpret_cast<uintptr_t>(rawAddr) + headerReserve;
        const uintptr_t alignedUser = (minUser + effectiveAlign - 1) & ~(effectiveAlign - 1);
        uint8_t *userAddr = reinterpret_cast<uint8_t *>(alignedUser);

        const uint32_t beginMask = kBeginMask;
        const uint32_t endMask = kEndMask;
        memcpy(userAddr - sizeof(uint32_t), &beginMask, sizeof(beginMask));
        memcpy(userAddr - sizeof(uint32_t) - sizeof(Block *), &block, sizeof(block));
        memcpy(userAddr + allocSize, &endMask, sizeof(endMask));

        pthread_mutex_lock(&mMutex);
        if (!mDestroyed)
        {
            insertBlock(block);

            mNewCallsCount++;
            mNumBlocks++;
            mNumBytes += size;

            if (mNumBytes > mMaxNumBytes)
            {
                mMaxNumBytes = mNumBytes;
            }

            if (mNumBlocks > mMaxNumBlocks)
            {
                mMaxNumBlocks = mNumBlocks;
            }

            size_t twoPowerI = 1;
            uint32_t i = 0;
            for (i = 0; i <= kRecordNum - 2; ++i, twoPowerI <<= 1)
            {
                if (size <= twoPowerI)
                {
                    mSizeRecord[i]++;
                    break;
                }
            }

            if (i == kRecordNum - 1)
            {
                mSizeRecord[i]++;
            }
        }
        pthread_mutex_unlock(&mMutex);

        return userAddr;
    }

    void OSXDebugMemManager::deallocate(uint8_t *addr, uint32_t alignment, bool isArray)
    {
        if (addr == nullptr)
        {
            return;
        }

        if (mDestroyed)
        {
            return;
        }

        uint32_t beginMask = 0;
        memcpy(&beginMask, addr - sizeof(uint32_t), sizeof(beginMask));
        T3D_ASSERT(beginMask == kBeginMask);

        Block *block = nullptr;
        memcpy(&block, addr - sizeof(uint32_t) - sizeof(Block *), sizeof(block));
        T3D_ASSERT(block != nullptr);

        uint32_t endMask = 0;
        memcpy(&endMask, addr + block->allocSize, sizeof(endMask));
        T3D_ASSERT(endMask == kEndMask);

        pthread_mutex_lock(&mMutex);
        if (!mDestroyed)
        {
            removeBlock(block);

            T3D_ASSERT(block->isArray == isArray);
            T3D_ASSERT(mNumBlocks > 0 && mNumBytes >= block->size);
            const bool isAlignment = (alignment > 0);
            T3D_ASSERT(block->isAlignment == isAlignment);

            mDeleteCallsCount++;
            mNumBlocks--;
            mNumBytes -= block->size;

            void *rawPtr = block->rawPtr;
            pthread_mutex_unlock(&mMutex);
            free(rawPtr);
            return;
        }
        pthread_mutex_unlock(&mMutex);
    }

    void OSXDebugMemManager::insertBlock(Block *block)
    {
        if (mTail != nullptr)
        {
            block->prev = mTail;
            block->next = nullptr;
            mTail->next = block;
            mTail = block;
        }
        else
        {
            block->prev = nullptr;
            block->next = nullptr;
            mHead = block;
            mTail = block;
        }
    }

    void OSXDebugMemManager::removeBlock(Block *block)
    {
        if (block->prev != nullptr)
        {
            block->prev->next = block->next;
        }
        else
        {
            mHead = block->next;
        }

        if (block->next != nullptr)
        {
            block->next->prev = block->prev;
        }
        else
        {
            mTail = block->prev;
        }

        block->prev = nullptr;
        block->next = nullptr;
    }

    void OSXDebugMemManager::freeLeakMem()
    {
        Block *block = mHead;
        while (block != nullptr)
        {
            Block *temp = block;
            block = block->next;
            free(temp->rawPtr);
        }
        mHead = nullptr;
        mTail = nullptr;
    }

    void OSXDebugMemManager::printInfo()
    {
        fprintf(stderr, "#########################  begin print leak mem  ######################\n\n");
        fprintf(stderr, "Max Bytes: %zu\n", mMaxNumBytes);
        fprintf(stderr, "Max Blocks: %u\n", mMaxNumBlocks);
        fprintf(stderr, "Leak Bytes: %zu\n", mNumBytes);
        fprintf(stderr, "The Number of Leak Blocks: %u\n", mNumBlocks);
        fprintf(stderr, "The Number of New Calls: %zu\n", mNewCallsCount);
        fprintf(stderr, "The Number of Delete Calls: %zu\n", mDeleteCallsCount);

        if (mHead != nullptr)
        {
            fprintf(stderr, "\n------------------ Memory Leak: %u ------------------\n", mNumBlocks);
        }
        else
        {
            fprintf(stderr, "\n------------------ No Memory Leak ------------------\n");
        }

        Block *pBlock = mHead;
        unsigned int uiLeakNum = 0;
        while (pBlock != nullptr)
        {
            uiLeakNum++;
            fprintf(stderr, "\n$$$$$$$$$$$$$$$$  Begin Leak %u  $$$$$$$$$$$$$$$$$\n", uiLeakNum);
            fprintf(stderr, "\tSize: %zu\n", pBlock->size);
            fprintf(stderr, "\tIs Array: %d\n", pBlock->isArray ? 1 : 0);

            for (unsigned int i = 0; i < pBlock->callStackCount; ++i)
            {
                Dl_info info {};
                if (dladdr(pBlock->address[i], &info) && info.dli_sname != nullptr)
                {
                    int status = 0;
                    char *demangled = abi::__cxa_demangle(info.dli_sname, nullptr, nullptr, &status);
                    const char *symName = (status == 0 && demangled != nullptr) ? demangled : info.dli_sname;
                    const size_t offset = static_cast<size_t>(
                        static_cast<const char *>(pBlock->address[i]) - static_cast<const char *>(info.dli_saddr));
                    fprintf(stderr, "\t#%u: %p %s + %zu (%s)\n",
                        i, pBlock->address[i], symName, offset,
                        info.dli_fname != nullptr ? info.dli_fname : "unknown");
                    if (demangled != nullptr)
                    {
                        free(demangled);
                    }
                }
                else
                {
                    fprintf(stderr, "\t#%u: %p [unknown]\n", i, pBlock->address[i]);
                }
            }
            fprintf(stderr, "$$$$$$$$$$$$$$$$$ End Leak %u  $$$$$$$$$$$$$$$$$$$\n", uiLeakNum);
            pBlock = pBlock->next;
        }

        fprintf(stderr, "\n#########################  end print leak mem  ######################\n");
        fflush(stderr);
    }
}
