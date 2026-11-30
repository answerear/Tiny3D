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


#pragma once


#include "ImGuiTiny3DPrerequisites.h"


namespace Tiny3D
{
    namespace Editor
    {
        /**
         * \brief 用 SDL2 平台后端与引擎 RHI 渲染 ImGui 的 ImGuiImpl
         * \remarks 活动渲染器名称为 DIRECT3D11 或 DIRECT3D11_CONSOLE 时编译内嵌 HLSL，否则编译内嵌 GLSL。
         *          仅当活动 RHI 的 getNativeContext() 非空时置 RendererHasViewports 并注册 multi-viewport 回调；
         *          否则清除 ViewportsEnable
         */
        class ImGuiImplTiny3D : public ImGuiImpl
        {
        public:
            /**
             * \brief 默认构造。窗口、渲染目标与 RHI 资源保持为空，不初始化 ImGui 后端
             */
            ImGuiImplTiny3D();

            /**
             * \brief 释放缓冲、着色器、状态与字体纹理；mInitialized 为 true 时先清空 Renderer 回调并关闭 SDL2 平台层
             * \note 仅 mInitialized 为 true 时：先把 Renderer_CreateWindow、DestroyWindow、RenderWindow、
             *       SetWindowSize、SwapBuffers 置空，再清 BackendRendererUserData 与 RendererHasViewports，
             *       然后调用 ImGui_ImplSDL2_Shutdown。上述资源指针无论是否已初始化都会置空。
             *       不 delete mSDLWindow 与 mRenderWindow
             */
            ~ImGuiImplTiny3D() override;

            /**
             * \brief 绑定主窗口，按原生 context 初始化 SDL2 平台层，并创建着色器、渲染状态与字体纹理
             * \param [in] initData : 按 RenderWindow* 使用，SDL 窗口取其 getNativeObject()。实现直接 static_cast 后解引用，不检查空指针
             * \note 先把 this 写入 ImGuiIO::BackendRendererUserData。getNativeContext() 非空时先 SDL_GL_MakeCurrent
             *       再 ImGui_ImplSDL2_InitForOpenGL，并置 RendererHasViewports、调用 initMultiViewportSupport；
             *       否则 ImGui_ImplSDL2_InitForOther 并清除 ViewportsEnable。结束时 mInitialized 置 true。
             *       不检查 getActiveRHIContext() 是否为空，也不检查着色器编译是否成功
             */
            void init(void *initData) override;

            /**
             * \brief 改写主窗口与 SDL 窗口指针，并丢弃已有 RenderTarget
             * \param [in] initData : 按 RenderWindow* 使用，SDL 窗口取其 getNativeObject()。实现直接 static_cast 后解引用，不检查空指针
             * \note 将 mRenderTarget 置空，使之后 preRender 重新创建。不重新初始化 ImGui 后端
             */
            void refreshInfo(void *initData) override;

            /**
             * \brief 将事件按 SDL_Event* 交给 ImGui_ImplSDL2_ProcessEvent
             * \param [in] event : 转为 SDL_Event* 后传入。本函数不检查空指针，也不使用 ProcessEvent 的返回值
             */
            void processEvents(void *event) override;

            /**
             * \brief 调用 ImGui_ImplSDL2_NewFrame 开始新的一帧
             */
            void update() override;

            /**
             * \brief 重置当前 RHI 上下文，绑定主窗口 RenderTarget，并用固定颜色清屏
             * \note mRenderTarget 为空时用 mRenderWindow 调用 RenderTarget::create。清屏调用 clearColor，
             *       颜色为 ColorRGB(0.45, 0.55, 0.60)。不检查上下文或窗口是否为空
             */
            void preRender() override;

            /**
             * \brief 绘制主窗口 ImGui 数据；若开启 Viewports，再渲染平台窗口并恢复原生上下文
             * \note ImGui::GetDrawData() 为空或 TotalVtxCount 为 0 时直接返回。绘制后总是 reset 当前 RHI 上下文。
             *       ViewportsEnable 置位时再调用 UpdatePlatformWindows、RenderPlatformWindowsDefault、
             *       restoreNativeContext 与 reset
             */
            void postRender() override;

        private:
            /**
             * \brief 按当前渲染器选择内嵌 HLSL 或 GLSL，建成着色器链并编译顶点与像素阶段
             * \note 渲染器名称为 DIRECT3D11 或 DIRECT3D11_CONSOLE 时用 HLSL，否则用 GLSL。
             *       依次创建 ShaderVariant、Pass、Technique 与名为 "ImGui-Shader" 的 Shader，再编译顶点着色器；
             *       顶点编译失败则记错误日志并返回，不再编译像素着色器。像素编译失败同样只记日志并返回。
             *       不检查 getActiveRHIRenderer() 是否为空
             */
            void createShaders();

            /**
             * \brief 创建 ImGui 绘制用的混合、深度模板、光栅化与采样状态
             * \note 颜色混合为 SrcAlpha / OneMinusSrcAlpha，alpha 为 One / OneMinusSrcAlpha；
             *       关闭深度测试、深度写入和模板；无背面剔除、实心填充并启用裁剪矩形；
             *       采样为线性过滤、Wrap 寻址、无 mip
             */
            void createRenderStates();

            /**
             * \brief 读取 ImGui 字体图集的 RGBA32 像素，建成 PixelBuffer2D 并登记为字体纹理
             * \note 用 new 分配 PixelBuffer2DDesc（格式 R8G8B8A8、1 级 mip、shaderReadable），
             *       拷入像素后以静态显存、CPU 不可访问交给 loadPixelBuffer2D。
             *       再 registerTexture，并把返回的 ImTextureID 设给 io.Fonts。
             *       不检查 GetTexDataAsRGBA32 的像素指针与宽高
             */
            void createFontTexture();

            /**
             * \brief 顶点或索引缓冲容量不足时按余量重建，并在常量缓冲尚未创建时建立投影矩阵缓冲
             * \param [in] totalVtxCount : 本帧顶点数；需要新建时容量为该值加 5000
             * \param [in] totalIdxCount : 本帧索引数；需要新建时容量为该值加 10000
             * \note 顶点与索引缓冲为动态、CPU 可写、MemoryType::kBoth；索引宽度按 sizeof(ImDrawIdx) 为 2 时用 16 位，否则 32 位。
             *       常量缓冲名为 "ImGuiProjMtx"，大小为 16 个 float，仅 mConstantBuffer 为空时创建一次
             */
            void createBuffers(int totalVtxCount, int totalIdxCount);

            /**
             * \brief 设置整幅视口、ImGui 管线状态，并把正交投影写入常量缓冲后绑定顶点与索引缓冲
             * \param [in] drawData : 用 DisplayPos 与 DisplaySize 生成投影矩阵。本函数不检查空指针
             * \note 视口使用比例值：左、上为 0，宽、高为 1。图元为三角形列表。顶点声明仅在 mVertexDecl 为空时创建一次：
             *       float2 位置、float2 纹理坐标、归一化 ubyte4 颜色
             */
            void setupRenderState(ImDrawData *drawData);

            /**
             * \brief 上传主窗口 ImDrawData，并按命令列表绘制到 mRenderTarget
             * \param [in] drawData : 本帧绘制数据。DisplaySize 的 x 或 y 小于等于 0 时直接返回。本函数不检查 drawData 是否为空
             * \note 先 reset 当前 RHI 上下文，再在 mRenderTarget 非空时重新绑定。
             *       纹理 ID 按 PixelBuffer2D* 解释，为空时改用字体纹理；两者皆空则不绑定像素纹理。
             *       UserCallback 为 ImDrawCallback_ResetRenderState 时重新 setupRenderState，其他回调原样执行。
             *       钳制到帧缓冲后宽或高小于等于 0 的命令被跳过
             */
            void renderDrawData(ImDrawData *drawData);

            /**
             * \brief 上传次级 viewport 的 ImDrawData，经 resetRenderTarget 画到默认帧缓冲
             * \param [in] drawData : 为空、TotalVtxCount 为 0，或 DisplaySize 的 x 或 y 小于等于 0 时直接返回
             * \note 不绑定 mRenderTarget。纹理、UserCallback 与裁剪跳过的处理与 renderDrawData 相同
             */
            void renderViewportDrawData(ImDrawData *drawData);

            /**
             * \brief 向 ImGuiPlatformIO 注册四个 Renderer 回调
             * \note 设置 Renderer_CreateWindow、Renderer_DestroyWindow、Renderer_RenderWindow、Renderer_SetWindowSize
             */
            void initMultiViewportSupport();

            /**
             * \brief 以纹理裸指针为 ImTextureID 写入 mTextureMap，并返回该 ID
             * \param [in] texture : 要登记的纹理。键与返回值都是 texture.get()，不检查是否为空
             * \return texture.get() 转成的 ImTextureID；同时以该值作键保存一份智能指针
             */
            ImTextureID registerTexture(const PixelBuffer2DPtr &texture);

            /**
             * \brief 按 ImTextureID 在 mTextureMap 中查找纹理
             * \param [in] texID : registerTexture 返回的键
             * \return 找到时返回表中的智能指针；没有该键时返回空指针
             */
            PixelBuffer2DPtr findTexture(ImTextureID texID) const;

            /**
             * \brief multi-viewport 的 Renderer_CreateWindow 回调；函数体为空
             * \param [in] vp : ImGui 传入的 viewport，本实现未使用
             * \note 次级窗口与其 GL context 由 SDL2 平台回调创建，此处不创建渲染资源
             */
            static void ImGui_Renderer_CreateWindow(ImGuiViewport *vp);

            /**
             * \brief multi-viewport 的 Renderer_DestroyWindow 回调；函数体为空
             * \param [in] vp : ImGui 传入的 viewport，本实现未使用
             * \note GL context 由 SDL2 平台回调销毁，此处不释放渲染资源
             */
            static void ImGui_Renderer_DestroyWindow(ImGuiViewport *vp);

            /**
             * \brief multi-viewport 的 Renderer_RenderWindow 回调，绘制该 viewport 的 DrawData
             * \param [in] vp : 提供 DrawData。BackendRendererUserData 非空时使用 vp->DrawData，不检查 vp 是否为空
             * \param [in] render_arg : 本实现未使用
             * \note 从 ImGuiIO::BackendRendererUserData 取回本对象；该指针为空则不绘制。
             *       调用时平台层已把 GL context 切到子窗口
             */
            static void ImGui_Renderer_RenderWindow(ImGuiViewport *vp, void *render_arg);

            /**
             * \brief multi-viewport 的 Renderer_SetWindowSize 回调；函数体为空
             * \param [in] vp : 本实现未使用
             * \param [in] size : 本实现未使用
             * \note 视口在 renderViewportDrawData 所调用的 setupRenderState 中设置
             */
            static void ImGui_Renderer_SetWindowSize(ImGuiViewport *vp, ImVec2 size);

            // 内嵌着色器源码
            static const char *sImGuiVS_HLSL;
            static const char *sImGuiPS_HLSL;
            static const char *sImGuiVS_GLSL;
            static const char *sImGuiPS_GLSL;

            // 平台层
            SDL_Window         *mSDLWindow {nullptr};
            RenderWindow       *mRenderWindow {nullptr};
            RenderTargetPtr     mRenderTarget;

            // RHI 资源
            VertexBufferPtr         mVertexBuffer;
            IndexBufferPtr          mIndexBuffer;
            ConstantBufferPtr       mConstantBuffer;
            VertexDeclarationPtr    mVertexDecl;

            // 材质层级：Shader → Technique → Pass → ShaderVariant
            ShaderPtr               mImGuiShader;
            TechniquePtr            mImGuiTechnique;
            PassPtr                 mImGuiPass;
            ShaderVariantPtr        mVertexShader;
            ShaderVariantPtr        mPixelShader;
            BlendStatePtr           mBlendState;
            DepthStencilStatePtr    mDepthStencilState;
            RasterizerStatePtr      mRasterizerState;
            SamplerStatePtr         mSamplerState;
            PixelBuffer2DPtr        mFontTexture;

            // ImTextureID -> PixelBuffer2DPtr 映射，避免从裸指针构造智能指针
            TMap<ImTextureID, PixelBuffer2DPtr> mTextureMap;

            // 缓冲容量追踪
            int mVertexBufferSize {0};
            int mIndexBufferSize {0};

            bool mInitialized {false};
        };
    }
}
