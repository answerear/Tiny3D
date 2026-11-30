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

#ifndef __T3D_THREAD_MANAGER_H__
#define __T3D_THREAD_MANAGER_H__


#include "T3DType.h"
#include "T3DMacro.h"
#include "T3DPlatformPrerequisites.h"
#include "T3DRunnableThread.h"
#include "T3DSingleton.h"
#include "Thread/T3DSyncObject.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    class RunnableThread;

    /**
     * \brief 按线程 ID 登记 RunnableThread 的单例
     * \remarks addThread、removeThread、foreachThread 持有 mThreadsCS。numOfThreads 直接读 mThreads.size()，不加锁。
     *          表内保存的是裸指针，析构映射时不 delete 这些 RunnableThread
     */
    class T3D_PLATFORM_API ThreadManager : public Allocator, public Singleton<ThreadManager>
    {
    public:
        /// 默认构造。不向 mThreads 插入项
        ThreadManager() = default;

        /// 默认析构。销毁 mThreads 时不 delete 其中的 RunnableThread 指针
        ~ThreadManager() = default;

        /**
         * \brief 在临界区内按 threadID 登记线程。该 ID 已存在时不插入
         * \param [in] threadID : 登记表的键
         * \param [in] thread : 对应的 RunnableThread。本函数以 T3D_ASSERT 要求其非空，断言之后不再判空
         */
        void addThread(ulong_t threadID, RunnableThread *thread);

        /**
         * \brief 在临界区内按 thread->getID() 从登记表删除
         * \param [in] thread : 用来取线程 ID 的对象。不检查空指针，为空时会在 getID 处解引用
         */
        void removeThread(RunnableThread *thread);

        /// 返回 mThreads.size()。不锁 mThreadsCS
        size_t numOfThreads() const { return mThreads.size(); }

        /**
         * \brief 调用 foreachThread，传入的回调体为空，不读取线程 ID 或线程指针
         */
        void update();

        /**
         * \brief 持有 mThreadsCS，先把 mThreads 复制到局部表，再对副本逐项调用 func
         * \param [in] func : 参数为线程 ID 和 RunnableThread 指针。整个循环结束前不释放临界区，回调期间表仍被锁住
         */
        void foreachThread(TFunction<void(ulong_t,RunnableThread*)> func);

    protected:
        using Threads = TMap<ulong_t, RunnableThread*>;
        using ThreadsItr = Threads::iterator;
        using ThreadsConstItr = Threads::const_iterator;
        using ThreadsValue = Threads::value_type;

        Threads         mThreads;
        CriticalSection mThreadsCS;
    };

    /// 展开为 (ThreadManager::getInstance())。Singleton::getInstance 对 m_pInstance 解引用，构造前和析构后该指针为空
    #define T3D_THREAD_MGR  (ThreadManager::getInstance())

    T3D_EXTERN_SINGLETON(ThreadManager)
}

#endif  /*__T3D_THREAD_MANAGER_H__*/
