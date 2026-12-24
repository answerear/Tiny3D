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

#include "T3DMetalConsoleRenderer.h"
#include "T3DMetalConsoleContext.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    MetalConsoleRendererPtr MetalConsoleRenderer::create()
    {
        return T3D_NEW MetalConsoleRenderer();
    }

    //--------------------------------------------------------------------------

    MetalConsoleRenderer::MetalConsoleRenderer()
    {
        // 不改 Core，复用 RHIRenderer::METAL 名称以映射到 SHADER_LANGUAGE::kMSL
        mName = METAL;
    }

    //--------------------------------------------------------------------------

    MetalConsoleRenderer::~MetalConsoleRenderer()
    {
        cleanup();
    }

    //--------------------------------------------------------------------------

    TResult MetalConsoleRenderer::init()
    {
        TResult ret = T3D_OK;

        do
        {
            MetalConsoleContextPtr ctx = MetalConsoleContext::create();
            if (ctx == nullptr)
            {
                ret = T3D_ERR_INVALID_POINTER;
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER_CONSOLE,
                    "Failed to create MetalConsoleContext !");
                break;
            }

            ret = ctx->init();
            if (T3D_FAILED(ret))
            {
                break;
            }

            mContext = ctx;
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult MetalConsoleRenderer::destroy()
    {
        if (mContext != nullptr)
        {
            mContext->reset();
            mContext = nullptr;
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void MetalConsoleRenderer::getEditorInfo(void *info, RenderWindow *window)
    {
        (void)info;
        (void)window;
    }

    //--------------------------------------------------------------------------

    void MetalConsoleRenderer::cleanup()
    {
        mContext = nullptr;
    }
}
