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

#ifndef __T3D_ANDROID_DEVICE_INFO_H__
#define __T3D_ANDROID_DEVICE_INFO_H__


#include "Adapter/T3DDeviceInfoInterface.h"
#include "T3DNoncopyable.h"


namespace Tiny3D
{
    /**
     * \brief 通过 JNI 与 /proc 懒加载并缓存 Android 设备信息
     */
    class AndroidDeviceInfo : public IDeviceInfo, public Noncopyable
    {
    public:
        /**
         * \brief 把版本、CPU、内存、屏幕与设备 ID 置为空或 0，并标记未初始化
         */
        AndroidDeviceInfo();

        /**
         * \brief 析构，函数体为空
         */
        virtual ~AndroidDeviceInfo();

        /**
         * \brief 返回平台枚举，不触发信息收集
         * \return E_PLATFORM_ANDROID
         */
        virtual uint32_t getPlatform() const override;

        /**
         * \brief 返回软件版本字符串
         * \return ensureInitialized 之后的 mSWVersion；JNI 未取到时为空串
         */
        virtual const String &getSoftwareVersion() const override;

        /**
         * \brief 设置软件版本
         * \param [in] version : 未读取
         * \note 函数体为空，不修改 mSWVersion。
         */
        virtual void setSoftwareVersion(const char *version) override;

        /**
         * \brief 返回操作系统版本字符串
         * \return ensureInitialized 之后的 mOSVersion；JNI 未取到时为空串
         */
        virtual const String &getOSVersion() const override;

        /**
         * \brief 返回设备名称
         * \return ensureInitialized 之后的 mHWVersion（JNI GetDeviceName）；未取到时为空串
         */
        virtual const String &getDeviceVersion() const override;

        /**
         * \brief 返回屏幕宽度
         * \return ensureInitialized 之后的 mScreenWidth；JNI 失败或异常时为 0
         */
        virtual int32_t getScreenWidth() const override;

        /**
         * \brief 返回屏幕高度
         * \return ensureInitialized 之后的 mScreenHeight；JNI 失败或异常时为 0
         */
        virtual int32_t getScreenHeight() const override;

        /**
         * \brief 返回屏幕 DPI
         * \return ensureInitialized 之后的 mScreenDPI；JNI 失败或异常时为 0
         */
        virtual float getScreenDPI() const override;

        /**
         * \brief 返回 CPU 类型字符串
         * \return ensureInitialized 之后的 mCPUType（/proc/cpuinfo 的 Processor 或 model name 行）；未解析到时为空串
         */
        virtual const String &getCPUType() const override;

        /**
         * \brief 返回 CPU 架构字符串
         * \return ensureInitialized 之后的 mCPUArchitecture（uname 的 machine）；uname 失败时为空串
         */
        virtual const String &getCPUArchitecture() const override;

        /**
         * \brief 返回 CPU 核数
         * \return ensureInitialized 之后的 mCPUCores；JNI 失败或异常时为 0
         */
        virtual int32_t getCPUCores() const override;

        /**
         * \brief 返回系统内存容量
         * \return ensureInitialized 之后的 mSystemRAM，单位为 MB（MemTotal 的 KB 值除以 1024）；未解析到时为 0
         */
        virtual uint64_t getSystemRAM() const override;

        /**
         * \brief 返回设备 ID
         * \return ensureInitialized 之后的 mDeviceID（JNI GetDeviceID）；未取到时为空串
         */
        virtual const String &getDeviceID() const override;

    private:
        /**
         * \brief 依次收集操作系统、CPU、内存、设备与屏幕信息
         */
        void collectSystemInfo();

        /**
         * \brief 通过 JNI Tiny3DGlobal.GetSoftwareVersion 与 GetOSVersion 填写 mSWVersion、mOSVersion
         * \note JNIEnv 为空、方法找不到或调用抛异常时，对应字符串保持原值。异常会被 ExceptionClear。
         */
        void collectOSInfo();

        /**
         * \brief 用 uname 填 mCPUArchitecture，用 JNI GetCPUCores 填 mCPUCores，并从 /proc/cpuinfo 解析 mCPUType
         * \note GetCPUCores 抛异常时把 mCPUCores 置 0。cpuinfo 取第一处含 "Processor" 或 "model name" 的行，经 trim 后停止。
         */
        void collectCPUInfo();

        /**
         * \brief 从 /proc/meminfo 的 MemTotal 行解析内存，把 KB 数值除以 1024 写入 mSystemRAM
         */
        void collectRAMInfo();

        /**
         * \brief 通过 JNI GetDeviceName、GetDeviceID 填写 mHWVersion 与 mDeviceID
         * \note JNIEnv 为空、方法找不到或调用抛异常时，对应字符串保持原值。
         */
        void collectDeviceInfo();

        /**
         * \brief 通过 JNI GetScreenWidth、GetScreenHeight、GetScreenDPI 填写屏幕字段
         * \note 某次调用抛异常时，把对应字段置 0 或 0.0f。
         */
        void collectScreenInfo();

        /**
         * \brief 截取首个 ':' 之后、跳过空格、直到换行符之前的文本
         * \param [in] text : 待截取的整行
         * \return 截取结果；找不到 ':' 时从文本开头按同样规则截取
         */
        String trim(const String &text);

        /**
         * \brief 调用 Tiny3DGlobal.GetSoftwareVersion，成功时写入 mSWVersion
         * \note JNIEnv 为空、方法找不到、调用抛异常或字符串为空时不修改 mSWVersion。
         */
        void getSoftwareVersionByJNI();

        /**
         * \brief 首次调用时收集系统信息
         * \note mInitialized 为 false 时先置 true，再 const_cast 调用 collectSystemInfo；之后直接返回。
         */
        void ensureInitialized() const;

    private:
        mutable String  mOSVersion;
        mutable String  mSWVersion;
        mutable String  mHWVersion;
        mutable String  mCPUType;
        mutable String  mCPUArchitecture;
        mutable String  mDeviceID;

        mutable int32_t     mCPUCores;
        mutable uint32_t    mSystemRAM;
        mutable int32_t     mScreenWidth;
        mutable int32_t     mScreenHeight;
        mutable float      mScreenDPI;
        mutable bool       mInitialized;
    };
}


#endif  /*__T3D_ANDROID_DEVICE_INFO_H__*/