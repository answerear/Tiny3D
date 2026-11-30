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

#ifndef __T3D_IOS_DEVICE_INFO_H__
#define __T3D_IOS_DEVICE_INFO_H__


#include "Adapter/T3DDeviceInfoInterface.h"
#include "T3DNoncopyable.h"


namespace Tiny3D
{
    /**
     * \brief 构造时用 UIKit、sysctl 与 Keychain 收集 iOS 设备信息
     */
    class iOSDeviceInfo : public IDeviceInfo, public Noncopyable
    {
    public:
        /**
         * \brief 依次调用 collectOSInfo、collectCPUInfo、collectRAMInfo、collectDeviceInfo、collectScreenInfo
         */
        iOSDeviceInfo();

        /// 析构，函数体为空
        virtual ~iOSDeviceInfo();

        /**
         * \brief 返回平台枚举
         * \return 固定返回 E_PLATFORM_IOS
         */
        virtual uint32_t getPlatform() const override;

        /// 返回构造时收集的 CFBundleVersion
        virtual const String &getSoftwareVersion() const override;

        /**
         * \brief 空实现，不修改已收集的软件版本
         * \param [in] version : 未使用
         */
		virtual void setSoftwareVersion(const char *version) override;

        /// 返回 systemName 与 systemVersion，中间有一个空格
        virtual const String &getOSVersion() const override;

        /// 返回 uname machine 对照内置表得到的机型；未命中时为空串
        virtual const String &getDeviceVersion() const override;

        /// 返回主屏 bounds 乘 scale 后的宽度
        virtual int32_t getScreenWidth() const override;

        /// 返回主屏 bounds 乘 scale 后的高度
        virtual int32_t getScreenHeight() const override;

        /// 返回按界面 idiom 估算的 DPI：Pad 为 132*scale，Phone 为 163*scale，其他为 160*scale
        virtual float getScreenDPI() const override;

        /// 返回由 hw.cputype 与 hw.cpusubtype 拼出的字符串
        virtual const String &getCPUType() const override;

        /// 返回与 getCPUType() 相同的架构字符串
        virtual const String &getCPUArchitecture() const override;

        /// 返回 NSProcessInfo 的 processorCount
        virtual int32_t getCPUCores() const override;

        /**
         * \brief 返回构造时收集的物理内存
         * \return 单位为 MB（physicalMemory / (1024 * 1024) 截成 uint32_t 后再返回）
         */
        virtual uint64_t getSystemRAM() const override;

        /// 返回 Keychain 中的 uuid；没有时为 identifierForVendor 的 UUID
        virtual const String &getDeviceID() const override;

    private:
        /**
         * \brief 软件版本取 CFBundleVersion；系统版本取 systemName 与 systemVersion，中间加空格
         * \remarks 仅在对应字符串为空时填充。未判断 CFBundleVersion 是否为 nil
         */
        void collectOSInfo();

        /**
         * \brief 填充 CPU 类型、架构与核数
         * \remarks mCPUType 与 mCPUArchitecture 写成同一段 cputype/cpusubtype 文本。未识别类型写成 "Unknown : " 加类型值，CPU_SUBTYPE_ARM64_ALL 不追加后缀，其他未识别子类型追加括号中的子类型值。核数为 processorCount。sysctlbyname 的返回值未检查
         */
        void collectCPUInfo();

        /**
         * \brief mSystemRAM 为 0 时把 physicalMemory 换算成 MB 写入
         */
        void collectRAMInfo();

        /**
         * \brief 用 uname 的 machine 对照内置型号表，并从 Keychain 读取或生成设备 ID
         * \remarks 型号未命中时 mHWVersion 保持空，且未检查 uname 返回值。设备 ID 读取 service 为 getAccessGroup()、键为 "uuid" 的项；为空则使用 identifierForVendor 的 UUID 并写回 Keychain
         */
        void collectDeviceInfo();

        /**
         * \brief 用主屏 bounds 乘 scale 得到宽高，并按 idiom 估算 DPI
         * \remarks 响应 scale 选择子时使用 UIScreen.scale，否则 scale 为 1。Pad 的 DPI 为 132*scale，Phone 为 163*scale，其他为 160*scale
         */
        void collectScreenInfo();

        String  mOSVersion;
        String  mSWVersion;
        String  mHWVersion;

        String  mCPUType;
        String  mCPUArchitecture;
        String	mDeviceID;
		
        int32_t		mCPUCores;
        uint32_t	mSystemRAM;

        int32_t mScreenWidth;
        int32_t mScreenHeight;
        float   mScreenDPI;
    };
}


#endif  /*__T3D_IOS_DEVICE_INFO_H__*/
