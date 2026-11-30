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

#ifndef __T3D_RHI_RENDERER_H__
#define __T3D_RHI_RENDERER_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"


namespace Tiny3D
{
    /**
     * \brief RHI 渲染器抽象基类，负责后端上下文初始化与销毁、着色语言映射及 RHIContext 访问
     */
    class T3D_ENGINE_API RHIRenderer : public Object
    {
    public:
        /// Null 渲染器插件名称常量（"NullRenderer"）
        static const char * const NULLRENDERER;
        /// Reference3D 渲染器插件名称常量（"Reference3D"）
        static const char * const REFERENCE3D;
        /// Direct3D 9 渲染器插件名称常量（"Direct3D9"）
        static const char * const DIRECT3D9;
        /// Direct3D 11 窗口模式渲染器插件名称常量（"Direct3D11"）
        static const char * const DIRECT3D11;
        /// Direct3D 11 控制台模式渲染器插件名称常量（"Direct3D11 Console"）
        static const char * const DIRECT3D11_CONSOLE;
        /// OpenGL 4 控制台模式渲染器插件名称常量（"OpenGL 4 Console"）
        static const char * const OPENGL4_CONSOLE;
        /// Direct3D 12 渲染器插件名称常量（"Direct3D12"）
        static const char * const DIRECT3D12;
        /// OpenGL 4 渲染器插件名称常量（"OpenGL 4"）
        static const char * const OPENGL4;
        /// OpenGL ES 2 渲染器插件名称常量（"OpenGL ES 2"）
        static const char * const OPENGLES2;
        /// OpenGL ES 3 渲染器插件名称常量（"OpenGL ES 3"）
        static const char * const OPENGLES3;
        /// Vulkan 渲染器插件名称常量（"Vulkan"）
        static const char * const VULKAN;
        /// Vulkan 控制台模式渲染器插件名称常量（"Vulkan Console"）
        static const char * const VULKAN_CONSOLE;
        /// Metal 渲染器插件名称常量（"Metal"）
        static const char * const METAL;

        /**
         * \brief 初始化渲染器并创建后端 RHIContext 写入 mContext
         * \return 调用成功返回 T3D_OK；创建失败时由后端返回对应错误码
         * \remarks D3D11、OpenGL4 与 OpenGLES3 在创建上下文返回 nullptr 时分别返回
         *          T3D_ERR_D3D11_CREATE_FAILED、T3D_ERR_GL4_CREATE_CONTEXT 与
         *          T3D_ERR_GLES3_CREATE_CONTEXT；Vulkan 当前未判空，直接返回 T3D_OK
         */
        virtual TResult init() = 0;

        /**
         * \brief 在停用或卸载渲染器前执行清理准备（实际 mContext 释放推迟至派生类析构）
         * \return 调用成功返回 T3D_OK
         * \remarks D3D11、OpenGL4 与 OpenGLES3 的实现均为空操作并直接返回 T3D_OK；
         *          Vulkan 会在 mContext 与 VkDevice 有效时先调用 vkDeviceWaitIdle，
         *          再调用 mContext->reset() 清空缓存状态引用，但仍保留 mContext 至析构
         */
        virtual TResult destroy() = 0;

        /**
         * \brief 填充编辑器集成所需的渲染器与窗口底层信息
         * \param [out] info : 输出缓冲指针，具体结构体类型由后端约定（D3D11 编辑器模式下按 EditorInfoDX11* 写入）
         * \param [in] window : 关联的 RenderWindow 指针；D3D11 在 T3D_EDITOR 下会直接解引用以获取 D3DRTView，不可为 nullptr
         * \remarks 仅 D3D11 在定义 T3D_EDITOR 且 mContext 非空时写入 info（同时依赖 T3D_AGENT.getDefaultRenderWindow() 非空）；
         *          OpenGL4、OpenGLES3 与 Vulkan 当前均为空实现
         */
        virtual void getEditorInfo(void *info, RenderWindow *window) = 0;

        /// 返回当前渲染器名称 mName 的常引用
        const String &getName() const { return mName; }

        /**
         * \brief 根据当前渲染器名称映射对应的着色器目标语言
         * \return OpenGL 4 系列返回 kGLSL，OpenGL ES 2/3 返回 kESSL，
         *         Vulkan 系列返回 kSPIRV，Metal 返回 kMSL，其余名称默认返回 kHLSL
         */
        SHADER_LANGUAGE getShadingLanguage() const;

        /**
         * \brief 获取本渲染器持有的 RHI 上下文 mContext
         * \return 返回 mContext；未调用 init()、初始化失败或已执行派生类 cleanup() 时为 nullptr
         */
        RHIContextPtr getContext() { return mContext; }

    protected:
        /// 渲染器名称，由派生类构造函数初始化为对应静态名称常量
        String                  mName {};
        /// 本渲染器创建的 RHI 上下文实例
        RHIContextPtr           mContext {nullptr};
    };
}


#endif    /*__T3D_RHI_RENDERER_H__*/
