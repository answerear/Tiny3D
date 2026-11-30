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

#ifndef __T3D_LINUX_DEVICE_INFO_H__
#define __T3D_LINUX_DEVICE_INFO_H__


#include "Adapter/T3DDeviceInfoInterface.h"
#include "T3DNoncopyable.h"


namespace Tiny3D
{
    /**
     * \brief Linux 设备信息。构造时从 uname、/proc 与 X11 收集并缓存
     */
    class LinuxDeviceInfo : public IDeviceInfo, public Noncopyable
    {
    public:
        /**
         * \brief 数值字段置 0、字符串置空后调用 collectSystemInfo
         */
        LinuxDeviceInfo();

        /// 析构，函数体为空
        virtual ~LinuxDeviceInfo();

        /// 返回 E_PLATFORM_LINUX
        virtual uint32_t getPlatform() const override;

        /// 返回 mSWVersion。未经 setSoftwareVersion 时为空串
        virtual const String &getSoftwareVersion() const override;

        /**
         * \brief 把 version 写入软件版本字符串
         * \param [in] version : 版本文本。未判断是否为 nullptr，直接赋给 mSWVersion
         */
        virtual void setSoftwareVersion(const char *version) override;

        /// 返回 /proc/version 的第一行。fopen 失败时为空串，读到的内容可含换行
        virtual const String &getOSVersion() const override;

        /// 返回 uname 的 release。uname 失败时为空串
        virtual const String &getDeviceVersion() const override;

        /// 返回构造时缓存的屏幕像素宽度
        virtual int32_t getScreenWidth() const override;

        /// 返回构造时缓存的屏幕像素高度
        virtual int32_t getScreenHeight() const override;

        /// 返回构造时按水平方向算出的 DPI。毫米宽度为 0 时保持初值 0
        virtual float getScreenDPI() const override;

        /// 返回 /proc/cpuinfo 中最后一次 "model name" 经 trim 后的文本。读不到时为空串
        virtual const String &getCPUType() const override;

        /// 返回 /proc/cpuinfo 中最后一次 "cpu cores" 经 trim 后 atoi 的结果。读不到时为 0
        virtual int32_t getCPUCores() const override;

        /// 返回 uname 的 machine。uname 失败时为空串
        virtual const String &getCPUArchitecture() const override;

        /// 返回 MemTotal 的 KB 数值除以 1024 的结果。未能读取时为 0
        virtual uint64_t getSystemRAM() const override;

        /// 返回 product_uuid 去掉末字符后的文本。文件打不开时为空串
        virtual const String &getDeviceID() const override;

    private:
        /**
         * \brief 收集并缓存全部设备信息
         * \remarks uname 成功时 mHWVersion 取 release，mCPUArchitecture 取 machine。随后依次调用 collectOSInfo、collectCPUInfo、collectRAMInfo、collectDeviceInfo、collectScreenInfo
         */
         void collectSystemInfo();

        /**
         * \brief 读取 /proc/version 的第一行到 mOSVersion
         * \remarks fopen 失败则不修改。内容来自 fgets，可含换行
         */
         void collectOSInfo();

        /**
         * \brief 扫描 /proc/cpuinfo，更新 CPU 型号和核数
         * \remarks 含 "model name" 的行经 trim 写入 mCPUType；含 "cpu cores" 的行 trim 后 atoi 写入 mCPUCores。多次出现时保留最后一次。fopen 失败则不修改
         */
         void collectCPUInfo();

        /**
         * \brief 从 /proc/meminfo 的 MemTotal 行计算内存并写入 mSystemRAM
         * \remarks trim 后取 "KB" 之前的子串做 atoi，再除以 1024。找不到该行或 fopen 失败则不修改
         */
         void collectRAMInfo();

        /**
         * \brief 从 /sys/class/dmi/id/product_uuid 读一行作为设备 ID
         * \remarks 读到后按长度减一删除末字符，未判断字符串是否为空。fopen 失败则不修改 mDeviceID
         */
         void collectDeviceInfo();

        /**
         * \brief 用 X11 默认显示的 screen 0 填写屏幕宽高和 DPI
         * \remarks XOpenDisplay(nullptr) 的返回值未判空。宽高为像素。水平毫米宽度非 0 时 mScreenDPI 为像素宽 * 25.4 / 毫米宽。垂直毫米宽度被读出但未使用
         */
         void collectScreenInfo();

        /**
         * \brief 取第一个 ':' 之后、去掉前导空格、直到换行符之前的文本
         * \param [in] text : 源字符串。从第一个 ':' 之后复制，直到 '\n'；循环不看字符串长度
         * \return 截取出的子串。没有 ':' 时 find 得到 npos，起始下标变成 0，不会走空结果分支
         */
         String trim(const String &text);

    private:
        String  mOSVersion;
        String  mSWVersion;
        String  mHWVersion;
        String  mCPUType;
        String  mCPUArchitecture;
        String  mDeviceID;

        int32_t     mCPUCores;
        uint32_t    mSystemRAM;
        int32_t     mScreenWidth;
        int32_t     mScreenHeight;
        float       mScreenDPI;
    };
}


#endif  /*__T3D_LINUX_DEVICE_INFO_H__*/
