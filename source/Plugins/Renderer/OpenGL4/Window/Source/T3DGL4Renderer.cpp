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


#include "T3DGL4Renderer.h"
#include "T3DGL4Context.h"
#include "T3DGL4Error.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    GL4RendererPtr GL4Renderer::create()
    {
        return T3D_NEW GL4Renderer();
    }

    //--------------------------------------------------------------------------

    GL4Renderer::GL4Renderer()
    {
        mName = OPENGL4;
    }

    //--------------------------------------------------------------------------

    GL4Renderer::~GL4Renderer()
    {
        cleanup();
    }

    //--------------------------------------------------------------------------

    TResult GL4Renderer::init()
    {
        TResult ret = T3D_OK;

        do
        {
            mContext = GL4Context::create();
            if (mContext == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "Create GL4 context failed !");
                ret = T3D_ERR_GL4_CREATE_CONTEXT;
                break;
            }
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult GL4Renderer::destroy()
    {
        TResult ret = T3D_OK;

        do
        {
            // RHI 线程此时已停止，先绑定 dummy context 再清空缓存的管线状态与
            // mCurrentRenderTarget 等引用，确保 RenderWindow / RenderTarget 及 GPU 资源
            // 在 mContext 存活期间按正确顺序释放。
            // 实际 mContext 销毁仍推迟到 ~GL4Renderer()（unloadPlugins 阶段）。
            if (mContext != nullptr)
            {
                GL4Context *glCtx = static_cast<GL4Context *>(mContext.get());
                glCtx->makeDummyCurrent();
                glCtx->reset();
            }
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    void GL4Renderer::getEditorInfo(void *info, RenderWindow *window)
    {
        // TODO: 填充编辑器需要的 GL 上下文信息
    }

    //--------------------------------------------------------------------------

    void GL4Renderer::cleanup()
    {
        // SmartPtr::operator= 先 release 再写入 nullptr；若 ~GL4Context() 期间有子对象
        // （如 GL4RenderWindow 或 releaseGLObjects）经 GL4Renderer::getContext() 回头取 mContext，
        // 会把引用计数从 0 拉回 1 再降回 0 触发二次 delete。先用局部强引用摘除 mContext 再释放。
        RHIContextPtr ctx = mContext;
        mContext = nullptr;
        ctx = nullptr;
    }

    //--------------------------------------------------------------------------
}
