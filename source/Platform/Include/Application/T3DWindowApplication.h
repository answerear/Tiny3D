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


#ifndef __T3D_WINDOW_APPLICATION_H__
#define __T3D_WINDOW_APPLICATION_H__


#include "Application/T3DApplication.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    class IApplication;

    /**
     * \brief 窗口应用。构造时创建平台 IApplication，事件轮询与释放都转发给它
     */
    class T3D_PLATFORM_API WindowApplication : public Application
    {
    public:
        /**
         * \brief 用 T3D_PLATFORM_FACTORY.createPlatformApplication() 初始化 mApp
         */
        WindowApplication();

        /**
         * \brief 用 T3D_SAFE_DELETE 释放 mApp。mApp 为空时该宏不做事
         */
        ~WindowApplication() override;

        /**
         * \brief 返回窗口应用类型
         * \return Type::kWindowApp
         */
        Type getType() const override { return Type::kWindowApp; }

        /**
         * \brief 先初始化平台应用对象，再调用 Application::init
         * \return mApp 为 nullptr 时返回 T3D_ERR_INVALID_POINTER。mApp->init 失败时返回该结果，否则返回 Application::init 的结果
         */
        TResult init() override;

        /**
         * \brief 让平台应用对象轮询事件；其返回 true 时再调用 T3D_PLATFORM.poll
         * \return mApp 为 nullptr 或 mApp->pollEvents 返回 false 时返回 false，否则返回 true
         */
        bool pollEvents() override;

        /**
         * \brief 把事件交给平台应用对象处理
         * \param [in] event : 待处理事件
         * \return mApp->processEvents 的返回值
         * \note 调用前执行 T3D_ASSERT(mApp != nullptr)
         */
        bool processEvents(const AppEvent &event) override;

        /**
         * \brief 平台应用对象非空时调用其 release，不在这里 delete
         */
        void release() override;

        /**
         * \brief 取平台应用对象的原生应用指针
         * \return mApp 为 nullptr 时返回 nullptr，否则返回 mApp->getNativeAppObject()
         */
        void *getNativeAppObject() const override;

        /**
         * \brief 平台应用对象非空时把 enable 传给它
         * \param [in] enable : 传给 mApp->setRunInBackground。mApp 为 nullptr 时忽略
         */
        void setRunInBackground(bool enable) override;

        /**
         * \brief 询问平台应用对象是否在最小化时跳过后台与前台通知
         * \return mApp 为 nullptr 时返回 true，否则返回 mApp->isRunInBackground()
         */
        bool isRunInBackground() const override;     
    private:
        /// 工厂创建的平台应用对象。析构时 T3D_SAFE_DELETE
        IApplication    *mApp;
    };

    /// 展开为 (Application::getInstance())
    #define T3D_APPLICATION     (Application::getInstance())
}



#endif  /*__T3D_WINDOW_APPLICATION_H__*/
