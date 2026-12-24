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

#ifndef __T3D_METAL_CONSOLE_RENDERER_H__
#define __T3D_METAL_CONSOLE_RENDERER_H__


#include "T3DMetalConsolePrerequisites.h"


namespace Tiny3D
{
    /**
     * \brief Metal 无头离线渲染器（Console）
     * \remarks 使用独立插件名 MetalRendererConsole，复用 RHIRenderer::METAL 名称以映射到 SHADER_LANGUAGE::kMSL，
     *          与 Runtime 分进程加载，不依赖 Cocoa / Metal.framework / MTLDevice。
     */
    class MetalConsoleRenderer
        : public RHIRenderer
        , public Singleton<MetalConsoleRenderer>
    {
    public:
        static MetalConsoleRendererPtr create();

        ~MetalConsoleRenderer() override;

        TResult init() override;

        TResult destroy() override;

        void getEditorInfo(void *info, RenderWindow *window) override;

    protected:
        MetalConsoleRenderer();

        void cleanup();
    };
}


#endif  /*__T3D_METAL_CONSOLE_RENDERER_H__*/
