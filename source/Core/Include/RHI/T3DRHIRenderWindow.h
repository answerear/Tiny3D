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


#ifndef __T3D_RHI_RENDER_WINDOW_H__
#define __T3D_RHI_RENDER_WINDOW_H__


#include "RHI/T3DRHIRenderTarget.h"
#include "Render/T3DMultisamplerDesc.h"


namespace Tiny3D
{
    /**
     * \brief RHI 层渲染窗口抽象基类，封装系统窗口关联的交换链或默认帧缓冲及 MSAA 参数
     */
    class T3D_ENGINE_API RHIRenderWindow : public RHIRenderTarget
    {
    public:
        /**
         * \brief 返回本资源的 RHI 类型标识
         * \return 固定返回 ResourceType::kRenderWindow
         */
        ResourceType getResourceType() const override { return ResourceType::kRenderWindow; }

        /**
         * \brief 交换或呈现窗口前后缓冲，将当前帧内容输出到窗口表面
         * \return 调用成功（或呈现命令成功入队）返回 T3D_OK；失败时由具体后端返回对应错误码
         * \remarks D3D11（含 MSAA resolve 与 DXGI Present）、OpenGL4（含代理 FBO 拷贝与 SwapBuffers/glXSwapBuffers）
         *          及 OpenGLES3（eglSwapBuffers）均通过 ENQUEUE_UNIQUE_COMMAND 提交，开启 RHI 线程时返回入队结果，
         *          OpenGLES3 在上下文为空时直接返回 T3D_ERR_GLES3_SWAP_BUFFERS；
         *          Vulkan 直接在调用路径执行 vkQueuePresentKHR 并返回 T3D_OK
         */
        virtual TResult swapBuffers() = 0;

        /**
         * \brief 调整窗口关联的交换链、视口或附带深度/代理缓冲尺寸
         * \param [in] w : 新的窗口宽度（像素）
         * \param [in] h : 新的窗口高度（像素）
         * \return 调用成功（或调整命令成功入队）返回 T3D_OK；失败时由具体后端返回对应错误码
         * \remarks D3D11、OpenGL4 与 OpenGLES3 通过 ENQUEUE_UNIQUE_COMMAND 提交调整操作
         *          （OpenGLES3 在上下文为空时返回 T3D_ERR_GLES3_RESIZE_BUFFERS；D3D11 解绑引用并 ResizeBuffers 后按 mMSAA 重建视图与缓冲；
         *          OpenGL4 与 OpenGLES3 先更新内部宽高，再经队列更新代理颜色附件或 glViewport）；
         *          Vulkan 同步等待设备空闲后销毁旧交换链与帧缓冲，再按新尺寸重建
         */
        virtual TResult resize(uint32_t w, uint32_t h) = 0;

        /**
         * \brief 获取窗口实际生效的 MSAA 描述 mMSAA
         * \return mMSAA 常引用；Count 为 0 表示后端未回填实际采样参数（构造函数默认值）
         * \remarks D3D11 与 OpenGL4 在创建窗口时回填实际采样参数；OpenGLES3 与 Vulkan 当前未写入该字段
         */
        const MultisamplerDesc &getMSAADesc() const { return mMSAA; }

    protected:
        /// 受保护构造，将 mMSAA.Count 初始化为 0，由后端派生类实例化
        RHIRenderWindow();

        /// 受保护析构
        ~RHIRenderWindow() override;

        /// 窗口实际使用的 MSAA 参数，构造时 Count 置 0；D3D11 与 OpenGL4 会在窗口创建时回填实际值
        MultisamplerDesc    mMSAA {};
    };
}


#endif  /*__T3D_RHI_RENDER_WINDOW_H__*/
