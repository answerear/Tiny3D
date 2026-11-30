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

#ifndef __T3D_DEVICE_INFO_H__
#define __T3D_DEVICE_INFO_H__


#include "T3DSingleton.h"
#include "T3DPlatformPrerequisites.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    class IDeviceInfo;

    /**
     * \brief 设备与系统信息的单例入口，把查询转发给平台 IDeviceInfo
     * \remarks 构造时调用 T3D_PLATFORM_FACTORY.createPlatformDeviceInfo() 并保存指针，不检查是否为 nullptr。
     *          mDeviceInfo 为空时，各查询返回固定回退值，不访问平台对象。
     *          Windows、Linux、macOS 与 iOS 的实现在自己的构造函数里采集；Android 在首次查询时才采集。
     */
    class T3D_PLATFORM_API DeviceInfo : public Allocator, public Singleton<DeviceInfo>
    {
    public:
        /// 未知平台，值等于 E_PLATFORM_UNKNOWN。mDeviceInfo 为空时 getPlatform 返回它
        static const uint32_t PLATFORM_UNKNOWN;
        /// Windows 平台，值等于 E_PLATFORM_WIN32
        static const uint32_t PLATFORM_WINDOWS;
        /// macOS 平台，值等于 E_PLATFORM_OSX
        static const uint32_t PLATFORM_MACOSX;
        /// Linux 平台，值等于 E_PLATFORM_LINUX
        static const uint32_t PLATFORM_LINUX;
        /// iOS 平台，值等于 E_PLATFORM_IOS
        static const uint32_t PLATFORM_IOS;
        /// Android 平台，值等于 E_PLATFORM_ANDROID
        static const uint32_t PLATFORM_ANDROID;

        /// 未知平台名称字面量 "Unknown"
        static const char* Unknown;
        /// Windows 平台名称字面量 "Windows"
        static const char* Windows;
        /// macOS 平台名称字面量 "Mac OSX"
        static const char* MacOSX;
        /// Linux 平台名称字面量 "Linux"
        static const char* Linux;
        /// iOS 平台名称字面量 "iOS"
        static const char* iOS;
        /// Android 平台名称字面量 "Android"
        static const char* Android;

    public:
        /**
         * \brief 调用 T3D_PLATFORM_FACTORY.createPlatformDeviceInfo()，把返回指针存入 mDeviceInfo
         * \remarks 成员先初始化为 nullptr，再赋值。不检查工厂返回值是否为 nullptr
         */
        DeviceInfo();

        /**
         * \brief 释放 mDeviceInfo
         * \remarks 经 T3D_SAFE_DELETE：非空时 delete 并置为 nullptr，为空则不做事
         */
        virtual ~DeviceInfo();

        /**
         * \brief 返回当前平台类型
         * \return mDeviceInfo 非空时返回其 getPlatform()；为空时返回 PLATFORM_UNKNOWN。
         *         已有实现分别返回 PLATFORM_WINDOWS、PLATFORM_MACOSX、PLATFORM_LINUX、PLATFORM_IOS、PLATFORM_ANDROID
         */
        uint32_t getPlatform() const;

        /**
         * \brief 按平台类型返回固定名称
         * \return mDeviceInfo 为空，或其 getPlatform() 不是五个已知平台常量时，返回由 Unknown 构造的 String（"Unknown"）。
         *         否则按 PLATFORM_WINDOWS、PLATFORM_MACOSX、PLATFORM_LINUX、PLATFORM_IOS、PLATFORM_ANDROID
         *         分别返回 "Windows"、"Mac OSX"、"Linux"、"iOS"、"Android"
         */
        String getPlatformString() const;

        /**
         * \brief 按值返回软件版本字符串
         * \return mDeviceInfo 非空时返回其 getSoftwareVersion()；为空时返回空串
         * \note Windows 在版本串仍为空时从当前模块文件版本采集，格式为「主.次.构建」，setSoftwareVersion 会覆盖它。
         *       Linux 不采集，只返回 setSoftwareVersion 写入的内容，未写过则为空串。
         *       macOS 与 iOS 在仍为空时取主 bundle 的 CFBundleVersion。
         *       Android 在首次查询时经 JNI GetSoftwareVersion 采集。
         *       macOS、iOS 与 Android 的 setSoftwareVersion 为空实现，不会改写已采集的值
         */
        String getSoftwareVersion() const;

        /**
         * \brief 把软件版本字符串转发给平台设备信息
         * \param [in] version : 版本文本。本类不检查是否为 nullptr，原样转发
         * \note mDeviceInfo 为空时直接返回。Windows 与 Linux 把 version 赋给已保存的版本串。
         *       macOS、iOS 与 Android 的重写体为空，不修改已采集的版本
         */
        void setSoftwareVersion(const char *version);

        /**
         * \brief 按值返回平台已采集的操作系统版本字符串
         * \return mDeviceInfo 非空时返回其 getOSVersion()；为空时返回空串
         */
        String getOSVersion() const;

        /**
         * \brief 按值返回平台保存的设备版本字符串
         * \return mDeviceInfo 非空时返回其 getDeviceVersion()；为空时返回空串
         * \note Windows 写入操作系统的主.次.构建号；Linux 写入 uname 的 release；
         *       Android 来自 JNI GetDeviceName；iOS 按硬件标识映射机型名；
         *       macOS 在字符串仍为空时用 sysctl HW_MODEL，并在机型前加一个空格
         */
        String getDeviceVersion() const;

        /**
         * \brief 把若干设备字段拼成多行文本
         * \return 始终返回拼接结果。各行以 std::endl 结束，内容依次为
         *         "Operating System : "、"Device Version : "、"Device ID : "、
         *         "CPU Type : "、"CPU Architecture : "、"CPU Cores : "、
         *         "System RAM : " 加数值再紧接 "MB"、
         *         "Screen Size : " 加宽、"x"、高、"Screen DPI : " 加 DPI。
         *         字段来自本类对应 getter，因此 mDeviceInfo 为空时用那些 getter 的回退值。
         *         不包含平台名称和软件版本
         */
        String getSystemInfo() const;

        /**
         * \brief 返回平台记录的屏幕宽度
         * \return mDeviceInfo 非空时返回其 getScreenWidth()；为空时返回 0
         * \note Windows 为 GetSystemMetrics(SM_CXSCREEN)，Linux 为 X11 DisplayWidth，
         *       macOS 为主屏 frame 宽乘以 backingScaleFactor，iOS 为主屏 bounds 宽乘以 scale。
         *       Android 经 JNI GetScreenWidth 取 DisplayMetrics.widthPixels（像素），取不到或异常时为 0
         */
        int32_t getScreenWidth() const;

        /**
         * \brief 返回平台记录的屏幕高度
         * \return mDeviceInfo 非空时返回其 getScreenHeight()；为空时返回 0
         * \note Windows 为 GetSystemMetrics(SM_CYSCREEN)，Linux 为 X11 DisplayHeight，
         *       macOS 为主屏 frame 高乘以 backingScaleFactor，iOS 为主屏 bounds 高乘以 scale。
         *       Android 经 JNI GetScreenHeight 取 DisplayMetrics.heightPixels（像素），取不到或异常时为 0
         */
        int32_t getScreenHeight() const;

        /**
         * \brief 返回平台记录的屏幕 DPI
         * \return mDeviceInfo 非空时返回其 getScreenDPI()；为空时返回 0.0f
         * \note Windows 取 LOGPIXELSX（水平方向）。Linux 在屏幕毫米宽非 0 时用像素宽乘以 25.4 再除以毫米宽，否则保持 0。
         *       macOS 取 NSDeviceResolution 的 width。iOS 按 Pad、Phone 或其他分别用 132、163、160 再乘以 scale。
         *       Android 经 JNI GetScreenDPI 取 DisplayMetrics.densityDpi，取不到或异常时为 0.0f
         */
        float getScreenDPI() const;

        /**
         * \brief 按值返回平台已采集的 CPU 类型字符串
         * \return mDeviceInfo 非空时返回其 getCPUType()；为空时返回空串
         */
        String getCPUType() const;

        /**
         * \brief 按值返回平台已采集的 CPU 架构字符串
         * \return mDeviceInfo 非空时返回其 getCPUArchitecture()；为空时返回空串
         */
        String getCPUArchitecture() const;

        /**
         * \brief 返回平台记录的 CPU 核数
         * \return mDeviceInfo 非空时原样返回其 getCPUCores()，不做修正，平台侧可能返回 0；为空时返回 1
         */
        int32_t getCPUCores() const;

        /**
         * \brief 返回系统内存总量，单位 MB
         * \return mDeviceInfo 非空时返回其 getSystemRAM()；为空时返回 0
         * \note getSystemInfo 会在该数值后紧接字面量 "MB"。
         *       Windows、macOS 与 iOS 用物理内存字节数除以 1024*1024；
         *       Linux 与 Android 用 /proc/meminfo 的 MemTotal（KB）除以 1024
         */
        uint64_t getSystemRAM() const;

        /**
         * \brief 按值返回平台已采集的设备 ID 字符串
         * \return mDeviceInfo 非空时返回其 getDeviceID()；为空时返回空串
         */
        String getDeviceID() const;

    protected:
        /// 平台设备信息。构造时由工厂创建，析构时经 T3D_SAFE_DELETE 释放
        IDeviceInfo *mDeviceInfo;
    };

    /// 展开为 DeviceInfo::getInstance()。getInstance 对实例指针解引用
    #define T3D_DEVICE_INFO     DeviceInfo::getInstance()

    T3D_EXTERN_SINGLETON(DeviceInfo)
}


#endif  /*__T3D_DEVICE_INFO_H__*/
