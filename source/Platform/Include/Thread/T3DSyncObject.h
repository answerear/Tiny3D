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

#ifndef __T3D_SYNC_OBJECT_H__
#define __T3D_SYNC_OBJECT_H__


#include "T3DCommonErrorDef.h"
#include "T3DType.h"
#include "T3DMacro.h"
#include "T3DNoncopyable.h"
#include "T3DPlatformPrerequisites.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    class ICriticalSection;
    class IMutex;
    class IRecursiveMutex;
    class ISemaphore;
    class IEvent;
    class IWaitCondition;

    //--------------------------------------------------------------------------

    /**
     * \brief 可加锁同步对象的抽象接口
     * \remarks CriticalSection、Mutex、RecursiveMutex、Semaphore 在 mImpl 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则把 lock、tryLock、unlock 转给平台接口。Event 与 WaitCondition 不继承本类
     */
    class T3D_PLATFORM_API ISyncObject : public Allocator
    {
    public:
        /// 默认析构
        virtual ~ISyncObject() = default;

        /**
         * \brief 阻塞直到获得同步对象
         * \return 由派生类决定。上述四个包装类在 mImpl 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回平台 lock 的结果
         */
        virtual TResult lock() = 0;

        /**
         * \brief 按 timeout 尝试获得同步对象
         * \param [in] timeout : 原样传给平台 tryLock。各平台对 0、(uint32_t)-1 和其它毫秒值的处理不同
         * \return 由派生类决定
         */
        virtual TResult tryLock(uint32_t timeout) = 0;

        /**
         * \brief 释放同步对象
         * \return 由派生类决定。包装类在 mImpl 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回平台 unlock 的结果
         */
        virtual TResult unlock() = 0;
    };

    //--------------------------------------------------------------------------

    /**
     * \brief 平台临界区的包装。构造时创建平台实现，析构时释放
     */
    class T3D_PLATFORM_API CriticalSection : public ISyncObject
    {
    public:
        /**
         * \brief 调用 createPlatformCriticalSection，把返回指针存入 mImpl
         * \remarks 不检查工厂返回值。返回空时 mImpl 保持为空
         */
        CriticalSection();

        /**
         * \brief 接管 other 的平台实现指针，并把 other 的指针置空
         * \param [in,out] other : 被移出的对象
         * \remarks 成员初值为 nullptr。仅当它与 other.mImpl 不同时才接管，因此 other 已空时两边都保持 nullptr
         */
        CriticalSection(CriticalSection &&other) noexcept;

        /**
         * \brief 接管 other 的平台实现指针，并把 other 的指针置空
         * \param [in,out] other : 被移出的对象
         * \return *this
         * \remarks 两边指针相同时不修改。指针不同时直接覆盖本对象原指针，此函数内不释放原来的平台实现
         */
        CriticalSection &operator=(CriticalSection &&other) noexcept;

        /// 禁止拷贝构造
        CriticalSection(const CriticalSection &other) = delete;
        /// 禁止拷贝赋值
        CriticalSection &operator=(const CriticalSection &other) = delete;
        
        /**
         * \brief 释放平台实现。mImpl 为空时 T3D_SAFE_DELETE 不删除
         */
        ~CriticalSection() override;

        /**
         * \brief 进入临界区
         * \return mImpl 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回平台 lock 的结果。Win32 的 EnterCriticalSection 与 Posix 的 pthread_mutex_lock 之后都返回 T3D_OK
         */
        TResult lock() override;

        /**
         * \brief 把 timeout 原样交给平台 tryLock
         * \param [in] timeout : 传给平台 tryLock
         * \return mImpl 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回平台 tryLock 的结果
         * \remarks Win32：(uint32_t)-1 只 TryEnterCriticalSection 一次，失败返回 T3D_ERR_TIMEOUT；其它值循环尝试，间隔 Sleep(1)，GetTickCount 差值达到 timeout 则返回 T3D_ERR_TIMEOUT。
         *          OSX：0 为 pthread_mutex_trylock，非 0 返回 T3D_ERR_TIMEOUT；非 0（含 -1）则 pthread_mutex_lock 后直接返回 T3D_OK，不把该值当作等待时长。
         *          Android：0 为 trylock，失败返回 T3D_ERR_TIMEOUT；(uint32_t)-1 为 pthread_mutex_lock 后返回 T3D_OK；其它值为 pthread_mutex_timedlock，ETIMEDOUT 返回 T3D_ERR_TIMEOUT，返回 0 为 T3D_OK，其余失败返回 T3D_ERR_FAIL
         */
        TResult tryLock(uint32_t timeout) override;

        /**
         * \brief 离开临界区
         * \return mImpl 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回平台 unlock 的结果。Win32 的 LeaveCriticalSection 与 Posix 的 pthread_mutex_unlock 之后都返回 T3D_OK
         */
        TResult unlock() override;

    protected:
        ICriticalSection *mImpl = nullptr;
    };

    //--------------------------------------------------------------------------

    /**
     * \brief 平台互斥量的包装。构造时创建平台实现，析构时释放
     */
    class T3D_PLATFORM_API Mutex : public ISyncObject
    {
    public:
        /**
         * \brief 调用平台工厂 createPlatformMutex，把返回的指针存入 mImpl
         */
        Mutex();

        /**
         * \brief 接管 other 的平台实现指针，并把 other 的指针置空
         * \param [in,out] other : 被移出的对象
         * \remarks 构造时本对象指针为 nullptr。仅当它与 other 的指针不同时才接管，因此 other 已空时两边都保持 nullptr
         */
        Mutex(Mutex &&other) noexcept;

        /**
         * \brief 接管 other 的平台实现指针，并把 other 的指针置空
         * \param [in,out] other : 被移出的对象
         * \return *this
         * \remarks 两边指针相同时不修改。指针不同时直接覆盖本对象原指针，此函数内不释放原平台实现
         */
        Mutex &operator=(Mutex &&other) noexcept;

        /// 禁止拷贝构造
        Mutex(const Mutex &other) = delete;
        /// 禁止拷贝赋值
        Mutex &operator=(const Mutex &other) = delete;
        
        /**
         * \brief 释放平台实现。mImpl 为空时不删除
         */
        ~Mutex() override;

        /**
         * \brief 获得互斥量
         * \return mImpl 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回平台 lock 的结果。Win32 的 lock 即 tryLock((uint32_t)-1)；Posix 的 lock 在 pthread_mutex_lock 后返回 T3D_OK
         */
        TResult lock() override;

        /**
         * \brief 把 timeout 原样交给平台 tryLock
         * \param [in] timeout : 传给平台 tryLock
         * \return mImpl 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回平台 tryLock 的结果
         * \remarks Win32：WaitForSingleObject。(uint32_t)-1 为无限等待；句柄为空返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED；等到返回 T3D_OK，否则返回 T3D_ERR_TIMEOUT。
         *          OSX：0 为 pthread_mutex_trylock，失败返回 T3D_ERR_TIMEOUT；非 0（含 -1）则一直阻塞并返回 T3D_OK。
         *          Android：0 为 trylock；-1 为一直锁；其它值为 pthread_mutex_timedlock，超时返回 T3D_ERR_TIMEOUT，其它失败返回 T3D_ERR_FAIL
         */
        TResult tryLock(uint32_t timeout) override;

        /**
         * \brief 释放互斥量
         * \return mImpl 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回平台 unlock 的结果
         * \remarks Win32：句柄为空返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED；ReleaseMutex 成功返回 T3D_OK，失败返回 T3D_ERR_TIMEOUT。Posix 在 pthread_mutex_unlock 后返回 T3D_OK
         */
        TResult unlock() override;

    protected:
        IMutex *mImpl = nullptr;
    };

    //--------------------------------------------------------------------------

    /**
     * \brief 平台递归互斥量的包装。同一线程可以再次 lock
     */
    class T3D_PLATFORM_API RecursiveMutex : public ISyncObject
    {
    public:
        /**
         * \brief 调用平台工厂 createPlatformRecursiveMutex，把返回的指针存入 mImpl
         */
        RecursiveMutex();

        /**
         * \brief 接管 other 的平台实现指针，并把 other 的指针置空
         * \param [in,out] other : 被移出的对象
         * \remarks 构造时本对象指针为 nullptr。仅当它与 other 的指针不同时才接管，因此 other 已空时两边都保持 nullptr
         */
        RecursiveMutex(RecursiveMutex &&other) noexcept;

        /**
         * \brief 接管 other 的平台实现指针，并把 other 的指针置空
         * \param [in,out] other : 被移出的对象
         * \return *this
         * \remarks 两边指针相同时不修改。指针不同时直接覆盖本对象原指针，此函数内不释放原平台实现
         */
        RecursiveMutex &operator=(RecursiveMutex &&other) noexcept;

        /// 禁止拷贝构造
        RecursiveMutex(const RecursiveMutex &other) = delete;
        /// 禁止拷贝赋值
        RecursiveMutex &operator=(const RecursiveMutex &other) = delete;
        
        /**
         * \brief 释放平台实现。mImpl 为空时不删除
         */
        ~RecursiveMutex() override;

        /**
         * \brief 获得递归互斥量
         * \return mImpl 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回平台 lock 的结果。Win32 的 lock 即 tryLock((uint32_t)-1)；Posix 使用 PTHREAD_MUTEX_RECURSIVE，lock 后返回 T3D_OK
         */
        TResult lock() override;

        /**
         * \brief 把 timeout 原样交给平台 tryLock
         * \param [in] timeout : 传给平台 tryLock
         * \return mImpl 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回平台 tryLock 的结果
         * \remarks Win32：调用线程已是持有者时只把持有计数加 1 并返回 T3D_OK；否则 WaitForSingleObject，(uint32_t)-1 为无限等待，句柄为空返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED，未等到返回 T3D_ERR_TIMEOUT。
         *          OSX：0 为 trylock，失败返回 T3D_ERR_TIMEOUT；非 0（含 -1）则一直阻塞并返回 T3D_OK。
         *          Android：0 为 trylock；-1 为一直锁；其它值为 timedlock，超时返回 T3D_ERR_TIMEOUT，其它失败返回 T3D_ERR_FAIL
         */
        TResult tryLock(uint32_t timeout) override;

        /**
         * \brief 释放一次递归互斥量
         * \return mImpl 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回平台 unlock 的结果
         * \remarks Win32：句柄为空返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED；调用线程不是持有者时返回 T3D_ERR_FAIL；持有计数减到 0 才 ReleaseMutex。Posix 在 pthread_mutex_unlock 后返回 T3D_OK
         */
        TResult unlock() override;

    protected:
        IRecursiveMutex *mImpl = nullptr;
    };

    //--------------------------------------------------------------------------

    /**
     * \brief 平台信号量的包装。lock 消耗一个计数，unlock 归还一个计数
     * \remarks Win32 工厂创建的信号量初始计数为 1、最大计数为 MAXLONG。OSX 与 Android 使用默认初始计数 0、最大计数 1
     */
    class T3D_PLATFORM_API Semaphore : public ISyncObject
    {
    public:
        /**
         * \brief 调用平台工厂 createPlatformSemaphore，把返回的指针存入 mImpl
         */
        Semaphore();

        /**
         * \brief 接管 other 的平台实现指针，并把 other 的指针置空
         * \param [in,out] other : 被移出的对象
         * \remarks 构造时本对象指针为 nullptr。仅当它与 other 的指针不同时才接管，因此 other 已空时两边都保持 nullptr
         */
        Semaphore(Semaphore &&other) noexcept;

        /**
         * \brief 接管 other 的平台实现指针，并把 other 的指针置空
         * \param [in,out] other : 被移出的对象
         * \return *this
         * \remarks 两边指针相同时不修改。指针不同时直接覆盖本对象原指针，此函数内不释放原平台实现
         */
        Semaphore &operator=(Semaphore &&other) noexcept;

        /// 禁止拷贝构造
        Semaphore(const Semaphore &other) = delete;
        /// 禁止拷贝赋值
        Semaphore &operator=(const Semaphore &other) = delete;
        
        /**
         * \brief 释放平台实现。mImpl 为空时不删除
         */
        ~Semaphore() override;

        /**
         * \brief 使信号量计数减 1。计数为 0 时阻塞到有可用计数
         * \return mImpl 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回平台 lock 的结果。Win32 的 lock 即 tryLock((uint32_t)-1)。Posix 在计数变为非 0 后减 1 并返回 T3D_OK
         */
        TResult lock() override;

        /**
         * \brief 把 timeout 原样交给平台 tryLock
         * \param [in] timeout : 传给平台 tryLock
         * \return mImpl 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回平台 tryLock 的结果
         * \remarks Win32：WaitForSingleObject。(uint32_t)-1 为无限等待；句柄为空返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED；等到返回 T3D_OK，否则返回 T3D_ERR_TIMEOUT。
         *          OSX：(uint32_t)-1 走 lock；其它值只在当前计数大于 0 时减 1 并返回 T3D_OK，否则立即返回 T3D_ERR_TIMEOUT。
         *          Android：(uint32_t)-1 走 lock；0 为立即尝试；其它值用条件变量计时等待，超时返回 T3D_ERR_TIMEOUT
         */
        TResult tryLock(uint32_t timeout) override;

        /**
         * \brief 使信号量计数加 1
         * \return mImpl 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回平台 unlock 的结果
         * \remarks Win32：句柄为空返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED；ReleaseSemaphore 成功返回 T3D_OK，失败返回 T3D_ERR_FAIL。
         *          Posix：计数小于最大值时加 1 并唤醒一个等待者，然后返回 T3D_OK；已达最大值时不加计数，仍返回 T3D_OK
         */
        TResult unlock() override;

    protected:
        ISemaphore *mImpl = nullptr;
    };

    //--------------------------------------------------------------------------

    /**
     * \brief 平台事件的包装。构造时创建平台实现，析构时释放
     * \remarks Win32 创建自动复位、初始未触发的事件。OSX 与 Android 使用 PosixEvent
     */
    class T3D_PLATFORM_API Event
    {
    public:
        /**
         * \brief 调用平台工厂 createPlatformEvent，把返回的指针存入 mImpl
         */
        Event();

        /**
         * \brief 接管 other 的平台实现指针，并把 other 的指针置空
         * \param [in,out] other : 被移出的对象
         * \remarks 构造时本对象指针为 nullptr。仅当它与 other 的指针不同时才接管，因此 other 已空时两边都保持 nullptr
         */
        Event(Event &&other) noexcept;

        /**
         * \brief 接管 other 的平台实现指针，并把 other 的指针置空
         * \param [in,out] other : 被移出的对象
         * \return *this
         * \remarks 两边指针相同时不修改。指针不同时直接覆盖本对象原指针，此函数内不释放原平台实现
         */
        Event &operator=(Event &&other) noexcept;

        /// 禁止拷贝构造
        Event(const Event &other) = delete;
        /// 禁止拷贝赋值
        Event &operator=(const Event &other) = delete;
        
        /**
         * \brief 释放平台实现。mImpl 为空时不删除
         */
        virtual ~Event();

        /**
         * \brief 等待 trigger 将事件置为已触发
         * \param [in] timeout : 传给平台 wait，默认 (uint32_t)-1。Win32 与 Posix 都把该值当作一直等待，其它值按毫秒计时
         * \return mImpl 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回平台 wait 的结果。
         *         Win32 在等到 WAIT_OBJECT_0 时返回 T3D_OK，句柄为空返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED，其它等待结果返回 T3D_ERR_TIMEOUT。
         *         Posix 在等到触发时返回 T3D_OK；pthread_cond_timedwait 返回 ETIMEDOUT 且仍未触发时返回 T3D_ERR_TIMEOUT
         * \remarks PosixEvent::wait 无论成功还是超时，返回前都会把触发标记清为 false
         */
        TResult wait(uint32_t timeout = -1);

        /**
         * \brief 将事件置为已触发并唤醒等待者
         * \return mImpl 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回平台 trigger 的结果
         * \remarks Win32：句柄为空返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED，SetEvent 失败返回 T3D_ERR_FAIL，成功返回 T3D_OK。Posix 置标记并 signal 后返回 T3D_OK
         */
        TResult trigger();

        /**
         * \brief 将事件置回未触发
         * \return mImpl 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回平台 reset 的结果
         * \remarks Win32：句柄为空返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED，ResetEvent 失败返回 T3D_ERR_FAIL，成功返回 T3D_OK。Posix 清除标记后返回 T3D_OK
         */
        TResult reset();

    protected:
        IEvent *mImpl = nullptr;
    };

    //--------------------------------------------------------------------------

    /**
     * \brief 平台条件变量的包装。wait 在对象内部的互斥量上等待
     * \remarks OSX 与 Android 工厂返回 PosixWaitCondition
     */
    class T3D_PLATFORM_API WaitCondition
    {
    public:
        /**
         * \brief 调用平台工厂 createPlatformWaitCondition，把返回的指针存入 mImpl
         */
        WaitCondition();

        /**
         * \brief 接管 other 的平台实现指针，并把 other 的指针置空
         * \param [in,out] other : 被移出的对象
         * \remarks 构造时本对象指针为 nullptr。仅当它与 other 的指针不同时才接管，因此 other 已空时两边都保持 nullptr
         */
        WaitCondition(WaitCondition &&other) noexcept;

        /**
         * \brief 接管 other 的平台实现指针，并把 other 的指针置空
         * \param [in,out] other : 被移出的对象
         * \return *this
         * \remarks 两边指针相同时不修改。指针不同时直接覆盖本对象原指针，此函数内不释放原平台实现
         */
        WaitCondition &operator=(WaitCondition &&other) noexcept;

        /// 禁止拷贝构造
        WaitCondition(const WaitCondition &other) = delete;
        /// 禁止拷贝赋值
        WaitCondition &operator=(const WaitCondition &other) = delete;
        
        /**
         * \brief 释放平台实现。mImpl 为空时不删除
         */
        virtual ~WaitCondition();

        /**
         * \brief 在对象内部的互斥量上等待唤醒
         * \param [in] timeout : 传给平台 wait，默认 (uint32_t)-1。Win32 与 Posix 都把该值当作一直等待，其它值按毫秒计时
         * \return mImpl 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回平台 wait 的结果。
         *         Win32 在 SleepConditionVariableCS 成功时返回 T3D_OK，失败或超时返回 T3D_ERR_TIMEOUT。
         *         Posix 在 (uint32_t)-1 时 pthread_cond_wait 后返回 T3D_OK；其它值在 ETIMEDOUT 时返回 T3D_ERR_TIMEOUT，其余结果返回 T3D_OK
         */
        TResult wait(uint32_t timeout = -1);

        /**
         * \brief 唤醒一个等待者
         * \return mImpl 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回平台 wakeOne 的结果。Win32 与 Posix 的实现返回 T3D_OK
         */
        TResult wakeOne();

        /**
         * \brief 唤醒全部等待者
         * \return mImpl 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回平台 wakeAll 的结果。Win32 与 Posix 的实现返回 T3D_OK
         */
        TResult wakeAll();

    protected:
        IWaitCondition *mImpl = nullptr;
    };

    //--------------------------------------------------------------------------

    /**
     * \brief 在作用域内锁定 ISyncObject，离开作用域时解锁
     */
    class T3D_PLATFORM_API ScopeLock : public Noncopyable
    {
    public:
        /**
         * \brief 断言 syncObj 非空并调用其 lock
         * \param [in] syncObj : 要锁定的对象
         * \remarks 不检查 lock 的返回值
         */
        ScopeLock(ISyncObject *syncObj)
            : mSyncObject(syncObj)
        {
            T3D_ASSERT(mSyncObject != nullptr);
            mSyncObject->lock();
        }
        
        /**
         * \brief 调用 unlock
         */
        ~ScopeLock()
        {
            unlock();
        }

        /**
         * \brief 若仍持有同步对象则 unlock，成功后把指针置空
         * \return 指针已为空时返回 T3D_OK；否则返回 unlock 的结果。只有该结果为 T3D_OK 时才清空指针
         */
        TResult unlock()
        {
            TResult ret = T3D_OK;
            if (mSyncObject != nullptr)
            {
                ret = mSyncObject->unlock();
                if (ret == T3D_OK)
                {
                    mSyncObject = nullptr;
                }
            }
            return ret;
        }
        
    private:
        ISyncObject *mSyncObject = nullptr;
    };

    //--------------------------------------------------------------------------
}

#endif  /*__T3D_SYNC_OBJECT_H__*/
