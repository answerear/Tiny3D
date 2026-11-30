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

#ifndef __T3D_DEVICE_INFO_INTERFACE_H__
#define __T3D_DEVICE_INFO_INTERFACE_H__


#include "T3DPlatformPrerequisites.h"
#include "T3DType.h"
#include "T3DMacro.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 已采集的设备与系统信息。字符串引用在对象存活期间有效
     * \remarks Android 的多数查询在第一次调用时才采集；Windows 与 Linux 在构造时采集
     */
    class IDeviceInfo : public Allocator
    {
        T3D_DECLARE_INTERFACE(IDeviceInfo);

    public:
        /**
         * \brief 当前平台类型
         * \return EPlatform 取值：已有实现分别返回 E_PLATFORM_WIN32、E_PLATFORM_OSX、E_PLATFORM_LINUX、E_PLATFORM_IOS、E_PLATFORM_ANDROID
         */
        virtual uint32_t getPlatform() const = 0;

        /**
         * \brief 已保存的软件版本字符串
         * \return 版本字符串引用。未设置时为空串
         */
        virtual const String &getSoftwareVersion() const = 0;

        /**
         * \brief 设置软件版本字符串
         * \param [in] version : 版本文本。Windows 与 Linux 会保存，供 getSoftwareVersion 返回
         */
        virtual void setSoftwareVersion(const char *version) = 0;

        /**
         * \brief 已采集的操作系统版本字符串
         * \return 版本字符串引用
         */
        virtual const String &getOSVersion() const = 0;

        /**
         * \brief 已采集的设备型号字符串
         * \return 型号字符串引用
         */
        virtual const String &getDeviceVersion() const = 0;

        /**
         * \brief 已采集的屏幕宽度（像素）
         * \return 宽度
         */
        virtual int32_t getScreenWidth() const = 0;

        /**
         * \brief 已采集的屏幕高度（像素）
         * \return 高度
         */
        virtual int32_t getScreenHeight() const = 0;

        /**
         * \brief 已采集的屏幕 DPI
         * \return DPI。Windows 取水平方向的 LOGPIXELSX
         */
        virtual float getScreenDPI() const = 0;

        /**
         * \brief 已采集的 CPU 类型字符串
         * \return 类型字符串引用
         */
        virtual const String &getCPUType() const = 0;

        /**
         * \brief 已采集的 CPU 架构字符串
         * \return 架构字符串引用
         */
        virtual const String &getCPUArchitecture() const = 0;

        /**
         * \brief 已采集的 CPU 核数
         * \return 核数
         */
        virtual int32_t getCPUCores() const = 0;

        /**
         * \brief 已采集的系统内存总量
         * \return 内存大小，单位 MB。Windows、macOS、iOS 用物理内存字节数除以 1024*1024；Linux 与 Android 用 MemTotal 的 KB 数除以 1024
         */
        virtual uint64_t getSystemRAM() const = 0;

        /**
         * \brief 已采集的设备 ID
         * \return 设备 ID 字符串引用
         */
        virtual const String &getDeviceID() const = 0;
    };
}


#endif  /*__T3D_DEVICE_INFO_INTERFACE_H__*/
