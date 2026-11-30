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

#ifndef __T3D_WIN32_DEVICE_INFO_H__
#define __T3D_WIN32_DEVICE_INFO_H__


#include "Adapter/T3DDeviceInfoInterface.h"
#include "T3DNoncopyable.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 基于 Windows API 与注册表的 IDeviceInfo 硬件与系统信息实现
     */
    class Win32DeviceInfo : public IDeviceInfo, public Noncopyable
    {
    public:
        /**
         * \brief 构造并初始化默认字段，随后调用 collectSystemInfo() 采集系统与硬件信息
         */
        Win32DeviceInfo();

        /// 默认析构
        virtual ~Win32DeviceInfo();

        /**
         * \brief 获取平台类型标识
         * \return 固定返回 E_PLATFORM_WIN32
         */
        virtual uint32_t getPlatform() const override;

        /// 获取软件版本号字符串缓存
        virtual const String &getSoftwareVersion() const override;

        /**
         * \brief 覆写软件版本号字符串缓存
         * \param [in] version : 以 '\0' 结尾的版本号字符串，内部直接赋值且不做空指针检查
         */
        virtual void setSoftwareVersion(const char *version) override;

        /// 获取操作系统版本描述字符串
        virtual const String &getOSVersion() const override;
        
        /// 获取设备版本字符串（来自 GetVersionEx 的主次版本号与 Build 号）
        virtual const String &getDeviceVersion() const override;

        /// 获取主屏幕宽度（像素，SM_CXSCREEN）
        virtual int32_t getScreenWidth() const override;

        /// 获取主屏幕高度（像素，SM_CYSCREEN）
        virtual int32_t getScreenHeight() const override;

        /// 获取主屏幕水平像素密度（DPI，LOGPIXELSX）
        virtual float getScreenDPI() const override;

        /// 获取 CPU 型号名称字符串
        virtual const String &getCPUType() const override;

        /// 获取 CPU 架构描述字符串
        virtual const String &getCPUArchitecture() const override;

        /// 获取逻辑 CPU 核心数
        virtual int32_t getCPUCores() const override;

        /// 获取系统物理内存总量，单位：MB
        virtual uint64_t getSystemRAM() const override;

        /// 获取设备唯一标识字符串（当前实现为主板 UUID）
        virtual const String &getDeviceID() const override;

    private:
        /**
         * \brief 通过 GetSystemInfo 与 GetVersionEx 识别 Windows 系统名称与 Build 号
         * \return 系统版本描述字符串；GetVersionEx 调用失败时返回空串
         */
        String getOSInfo() const;

        /**
         * \brief 通过 GetAdaptersInfo 读取首个 6 字节以太网适配器的 MAC 地址
         * \return 格式为 "XX-XX-XX-XX-XX-XX" 的 MAC 字符串；未找到或 API 失败时返回空串
         */
        String getMacAddress() const;

        /**
         * \brief 通过匿名管道启动 "wmic csproduct get UUID" 获取主板 UUID
         * \return 去除空白及换行后的主板 UUID 字符串；管道创建、进程启动（等待 500ms）、读取或解析失败时返回空串
         */
        String getMainboardUUID() const;

        /**
         * \brief 读取 CPUID 指令返回的特征标识并格式化为 32 位十六进制字符串
         * \return 在 T3D_OS_X86 宏开启时执行 cpuid 汇编并返回十六进制字符串，否则返回全零串 "00000000000000000000000000000000"
         */
        String getCPUID() const;

        /**
         * \brief 依次调用 collectOSInfo、collectCPUInfo、collectRAMInfo、collectDeviceInfo 与 collectScreenInfo 采集全量设备信息
         */
        void collectSystemInfo();

        /**
         * \brief 采集软件版本号（读取当前可执行文件 VS_FIXEDFILEINFO）与操作系统版本（优先读取注册表，失败回退 getOSInfo）
         */
        void collectOSInfo();

        /**
         * \brief 通过 GetSystemInfo 与注册表 ProcessorNameString 采集 CPU 型号、架构与核心数
         */
        void collectCPUInfo();

        /**
         * \brief 当 mSystemRAM 为 0 时通过 GlobalMemoryStatusEx 采集物理内存总量并换算为 MB
         */
        void collectRAMInfo();

        /**
         * \brief 采集设备版本（GetVersionEx）与设备 ID（由编译期宏开关选择采集方式，当前调用 getMainboardUUID）
         */
        void collectDeviceInfo();

        /**
         * \brief 通过 GetSystemMetrics 与 GetDeviceCaps(LOGPIXELSX) 采集主屏幕宽高像素与水平 DPI
         */
        void collectScreenInfo();

        /// 软件版本号字符串
        String      mSWVersion;
        /// 操作系统版本字符串
        String      mOSVersion;
        /// 设备版本字符串
        String      mHWVersion;
        /// CPU 型号字符串
        String      mCPUType;
        /// CPU 架构描述字符串
        String      mCPUArchitecture;
        /// 设备 ID 字符串
        String      mDeviceID;
        /// 逻辑 CPU 核心数
        int32_t     mCPUCores;
        /// 系统物理内存总量（单位：MB）
        uint64_t    mSystemRAM;
        /// 主屏幕宽度（像素）
        int32_t     mScreenWidth;
        /// 主屏幕高度（像素）
        int32_t     mScreenHeight;
        /// 主屏幕水平 DPI
        float       mScreenDPI;
    };
}


#endif  /*__T3D_WIN32_DEVICE_INFO_H__*/