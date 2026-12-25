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

#ifndef __T3D_PLATFORM_H__
#define __T3D_PLATFORM_H__


#include "T3DSingleton.h"
#include "T3DPlatformPrerequisites.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    class IPlatform;
    class IFactory;
    class ThreadSingleton;
    class ThreadManager;
    class ZipAssetManager;
    class SystemServices;
    class FileDialog;
    
    /**
     * \brief 平台单例。构造时创建工厂和平台实现，以及线程、控制台、区域、设备、定时器、Zip 资源管理器
     * \remarks 析构用 T3D_SAFE_DELETE 依次释放定时器、设备信息、控制台、区域、Zip 资源管理器、线程管理器，再调用 DateTime::exit 与 Dir::exit，最后释放平台实现和工厂。mThreadSingleton 在本类的构造和析构里都没有被赋值或释放。
     */
    class T3D_PLATFORM_API Platform : public Allocator, public Singleton<Platform>
    {
    public:
        /**
         * \brief 创建平台工厂与平台实现，并构造各管理器
         * \remarks 先调用 createPlatformFactory()，再调用其 createPlatform()，两者的返回值都不做空检查。接着调用 Dir::getNativeSeparator()。然后用 T3D_NEW 创建 ThreadManager、Console、Locale、DeviceInfo、TimerManager、ZipAssetManager。
         */
        Platform();

        /**
         * \brief 按定时器、设备信息、控制台、区域、Zip 资源管理器、线程管理器的顺序释放，再退出 DateTime 与 Dir，最后释放平台实现和工厂
         */
        ~Platform();

        /**
         * \brief 保证缓存目录存在，然后初始化定时器管理器
         * \return 返回值初值为 T3D_OK。缓存目录不存在且 Dir::makeDir 失败时直接 break，返回值仍是 T3D_OK。否则返回 mTimerMgr->init() 的结果。TimerManager::init 在服务对象为空时返回 T3D_ERR_INVALID_POINTER，否则返回 TimerService::init()，该实现把 mIsRunning 设为 true、启动轮询线程并返回 T3D_OK
         */
        int32_t init();

        /**
         * \brief 轮询定时器事件和文件系统监控
         * \remarks 依次调用 mTimerMgr->pollEvents() 与 FileSystemMonitor::poll()，不检查 mTimerMgr。
         */
        void poll();

        /**
         * \brief 调用 mPlatform->memoryBarrier()，不检查 mPlatform
         * \remarks Win32Platform 执行 _mm_sfence()。AndroidPlatform 与 OSXPlatform 执行 __sync_synchronize()。
         */
        void memoryBarrier();

        /**
         * \brief 返回平台工厂引用
         * \return *mPlatformFactory。不检查该指针是否为空
         */
        IFactory &getPlatformFactory()
        {
            return (*mPlatformFactory);
        }

        /**
         * \brief 返回构造时 createPlatform() 得到的平台实现指针
         * \return mPlatform。本函数不检查空指针
         */
        IPlatform *getPlatformImpl()
        {
            return mPlatform;
        }

    private:
        IFactory        *mPlatformFactory {nullptr};
        IPlatform       *mPlatform {nullptr};
        ThreadManager   *mThreadMgr {nullptr};
        TimerManager    *mTimerMgr {nullptr};
        Console         *mConsole {nullptr};
        Locale          *mLocale {nullptr};
        DeviceInfo      *mDeviceInfo {nullptr};
        ThreadSingleton *mThreadSingleton {nullptr};
        ZipAssetManager *mAssetMgr {nullptr};
        SystemServices  *mSystemServices {nullptr};
        FileDialog      *mFileDialog {nullptr};
    };

    /// 展开为 (Platform::getInstance())。getInstance 对 m_pInstance 解引用
    #define T3D_PLATFORM            (Platform::getInstance())
    /// 展开为 (T3D_PLATFORM.getPlatformFactory())
    #define T3D_PLATFORM_FACTORY    (T3D_PLATFORM.getPlatformFactory())

    T3D_EXTERN_SINGLETON(Platform)
}


#endif  /*__T3D_PLATFORM_H__*/
