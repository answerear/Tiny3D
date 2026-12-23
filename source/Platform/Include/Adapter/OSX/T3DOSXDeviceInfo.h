/*******************************************************************************
 * This file is part of Tiny3D (Tiny 3D Graphic Rendering Engine)
 * Copyright (C) 2015-2017  Answer Wong
 * For latest info, see https://github.com/asnwerear/Tiny3D
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 ******************************************************************************/

#ifndef __T3D_OSX_DEVICE_INFO_H__
#define __T3D_OSX_DEVICE_INFO_H__


#include "Adapter/T3DDeviceInfoInterface.h"
#include "T3DNoncopyable.h"


namespace Tiny3D
{
    /**
     * \brief 构造时用 sysctl 与 AppKit 收集 macOS 设备信息
     */
    class OSXDeviceInfo : public IDeviceInfo, public Noncopyable
    {
    public:
        /**
         * \brief 依次调用 collectOSInfo、collectCPUInfo、collectRAMInfo、collectDeviceInfo、collectScreenInfo
         */
        OSXDeviceInfo();

        /// 析构，函数体为空
        virtual ~OSXDeviceInfo();

        /**
         * \brief 返回平台枚举
         * \return 固定返回 E_PLATFORM_OSX
         */
        virtual uint32_t getPlatform() const override;

        /// 返回构造时收集的 CFBundleVersion；未取到则为空串
        virtual const String &getSoftwareVersion() const override;

        /**
         * \brief 设置软件版本号
         * \param [in] version : 软件版本字符串；为 nullptr 时置为空串
         */
		virtual void setSoftwareVersion(const char *version) override;

        /// 返回构造时收集的 operatingSystemVersionString
        virtual const String &getOSVersion() const override;

        /// 返回构造时收集的 HW_MODEL 字符串
        virtual const String &getDeviceVersion() const override;

        /// 返回主屏点数乘 backingScaleFactor 后的宽度
        virtual int32_t getScreenWidth() const override;

        /// 返回主屏点数乘 backingScaleFactor 后的高度
        virtual int32_t getScreenHeight() const override;

        /// 返回 NSDeviceResolution 的 width，不乘 scale
        virtual float getScreenDPI() const override;

        /// 返回 machdep.cpu.brand_string；未取到则为空串
        virtual const String &getCPUType() const override;

        /// 返回由 hw.cputype 与 hw.cpusubtype 拼出的架构字符串
        virtual const String &getCPUArchitecture() const override;

        /// 返回 hw.physicalcpu
        virtual int32_t getCPUCores() const override;

        /**
         * \brief 返回构造时收集的物理内存
         * \return 单位为 MB（HW_MEMSIZE / (1024 * 1024) 截成 uint32_t 后再返回）
         */
        virtual uint64_t getSystemRAM() const override;

        /// 返回 IOPlatformUUID；取不到时仍会把当时的 UTF8 指针写入该字符串
        virtual const String &getDeviceID() const override;

    private:
        /**
         * \brief 在对应字符串为空时填充软件版本与系统版本
         * \remarks 软件版本取 main bundle 的 CFBundleVersion，bundle 或键不存在则跳过。系统版本取 operatingSystemVersionString
         */
        void collectOSInfo();

        /**
         * \brief 在字段为空或核数为 0 时填充 CPU 品牌、架构与物理核数
         * \remarks 品牌来自 machdep.cpu.brand_string，buflen 非 0 时写入。架构由 cputype 与 cpusubtype 拼成，未识别类型写成 "Unknown : " 加类型值，未识别子类型追加括号中的子类型值。核数来自 hw.physicalcpu。三处 sysctlbyname 的返回值都未检查
         */
        void collectCPUInfo();

        /**
         * \brief mSystemRAM 为 0 时用 HW_MEMSIZE 换算成 MB 写入
         * \remarks 总字节数除以 1024 * 1024 后截成 uint32_t。未检查 sysctl 返回值
         */
        void collectRAMInfo();

        /**
         * \brief 填充机型字符串与 IOPlatformUUID
         * \remarks 机型来自 HW_MODEL；buflen 非 0 时写成前导空格再接型号。设备 ID 来自 IOPlatformExpertDevice 的 IOPlatformUUID；取不到时 ret 仍为 nil，并执行 mDeviceID = [ret UTF8String]
         */
        void collectDeviceInfo();

        /**
         * \brief 用主屏幕 frame、backingScaleFactor 与 NSDeviceResolution 填充宽高和 DPI
         * \remarks 宽高为点数乘 scale。响应 backingScaleFactor 时使用该值，否则 scale 为 1。DPI 取 NSDeviceResolution 的 width
         */
        void collectScreenInfo();

        String  mOSVersion;
        String  mSWVersion;
        String  mHWVersion;

        String  mCPUType;
        String  mCPUArchitecture;
        String  mDeviceID;

        int32_t     mCPUCores;
        uint64_t    mSystemRAM;

        int32_t mScreenWidth;
        int32_t mScreenHeight;
        float   mScreenDPI;
    };
}


#endif  /*__T3D_OSX_DEVICE_INFO_H__*/
