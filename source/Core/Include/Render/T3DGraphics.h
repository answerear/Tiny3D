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

#ifndef __T3D_GRAPHICS_H__
#define __T3D_GRAPHICS_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include "Render/T3DRenderConstant.h"


namespace Tiny3D
{
    /**
     * \brief 管线无关的高层即刻图形绘制与纹理操作门面单例（对标 Unity Graphics）
     * \remarks 由 Agent 在引擎启动（initManagers）时创建、引擎关闭（~Agent）及切换渲染器时销毁资源，
     *          生命周期与引擎共生死。与 RenderPipeline 平行同级，直接坐落在 RHIContext 与 Material/Texture 之上，
     *          使应用层与 Sample 彻底隔离具体管线子类（如 ForwardRenderPipeline）及底层 RHIContext。
     */
    class T3D_ENGINE_API Graphics
        : public Object
        , public Singleton<Graphics>
    {
    public:
        /**
         * \brief 创建 Graphics 单例实例（仅由 Agent 启动阶段调用）
         * \return 新建对象的智能指针
         * \remarks Singleton 构造函数断言当前尚无实例
         */
        static GraphicsPtr create();

        /// 析构
        ~Graphics() override;

        /**
         * \brief 释放 Graphics 持有的全屏顶点缓冲与顶点声明等 GPU 资源
         * \remarks 由 Agent 在销毁或切换活动 RHI 渲染器前调用；支持重复调用并在下次 blit 时惰性重建
         */
        void destroy();

        /**
         * \brief 将 src 拷贝或经 material 全屏 Pass 绘制到 dst
         * \param [in] src : 源纹理。material == nullptr 时不可为 nullptr；
         *                   material != nullptr 时允许为 nullptr，非空时绑定至材质的 _MainTex
         * \param [in] dst : 目标 RenderTexture，不可为 nullptr
         * \param [in] material : 可选全屏材质；nullptr 表示整张拷贝，非空时执行材质当前 Technique 的 ForwardBase Pass
         * \return 成功返回 T3D_OK；非帧录制阶段返回 T3D_ERR_FAIL；参数无效返回 T3D_ERR_INVALID_PARAM；无活动 RHI 上下文返回 T3D_ERR_INVALID_POINTER
         * \remarks 必须在有效帧录制阶段（onRenderImage / Application::onRender 等）调用。
         *          不依赖 RenderPipeline，也不受场景相机 Reversed-Z 或编辑器线框覆盖状态影响。
         */
        TResult blit(Texture *src, RenderTexture *dst, Material *material = nullptr);

        /**
         * \brief GPU 侧同格式精确纹理拷贝（转发至 src->copyTo(dst, ...)）
         * \param [in] src : 源纹理，不可为 nullptr
         * \param [in] dst : 目标纹理，不可为 nullptr
         * \param [in] srcSubresource : 源子资源范围，默认整张纹理
         * \param [in] dstSubresource : 目标子资源范围，默认整张纹理
         * \param [in] srcBox : 源子区域三维盒，全 0 表示整层
         * \param [in] dstX : 目标 X 纹素偏移
         * \param [in] dstY : 目标 Y 纹素偏移
         * \param [in] dstZ : 目标 Z 纹素偏移
         * \return 成功返回 T3D_OK；参数无效返回 T3D_ERR_INVALID_PARAM
         */
        TResult copyTexture(Texture *src, Texture *dst,
            const TextureSubresource &srcSubresource = TextureSubresource(),
            const TextureSubresource &dstSubresource = TextureSubresource(),
            const TextureBox &srcBox = TextureBox(),
            uint32_t dstX = 0, uint32_t dstY = 0, uint32_t dstZ = 0);

        /**
         * \brief 按材质当前 Technique 的 Compute Pass 绑定 CB/SRV/Sampler/UAV 并派发线程组
         * \param [in] material : 包含 Compute Pass 的材质，不可为 nullptr
         * \param [in] widthOrGroupsX : X 维尺寸（sizeInPixels 为 true 时为目标宽/元素数，否则为线程组数）
         * \param [in] heightOrGroupsY : Y 维尺寸（默认 1）
         * \param [in] depthOrGroupsZ : Z 维尺寸（默认 1）
         * \param [in] sizeInPixels : 为 true 时自动读取 Compute Shader 的 threadGroupSize (gx, gy, gz)
         *                            并按 ceil(w/gx, h/gy, d/gz) 换算线程组数；为 false 时直接按线程组数派发
         * \return 成功返回 T3D_OK；非帧录制阶段返回 T3D_ERR_FAIL；参数或材质无效返回 T3D_ERR_INVALID_PARAM；无活动 RHI 上下文返回 T3D_ERR_INVALID_POINTER
         * \remarks 派发完成后自动执行 uavBarrier 并解绑本次占用的 CS UAV / SRV / Compute Shader，
         *          彻底规避跨 Pass 的 D3D11 SRV/UAV 绑定冲突与 GL4 内存可见性问题。
         */
        TResult dispatchCompute(Material *material,
            uint32_t widthOrGroupsX, uint32_t heightOrGroupsY = 1, uint32_t depthOrGroupsZ = 1,
            bool sizeInPixels = true);

    protected:
        /// 默认构造（受保护，禁止外部直接实例化）
        Graphics() = default;

        /// 惰性创建全屏三角形顶点缓冲（3 顶点覆盖 NDC [-1, 1]）
        TResult ensureFullscreenVB();

        /// 使用全屏三角形与材质的 ForwardBase Pass 将可选 src 绘制到 dst
        TResult drawFullscreen(RHIContext *ctx, Material *material, Texture *src, RenderTexture *dst);

    protected:
        /// 全屏三角形顶点缓冲（供带材质 blit 使用，destroy 时释放）
        VertexBufferPtr         mFullscreenVB {nullptr};
        /// 全屏 blit 顶点声明（与当前顶点着色器变体绑定并在变体变化时重建）
        VertexDeclarationPtr    mBlitVertexDecl {nullptr};
        /// 创建当前 mBlitVertexDecl 时对应的顶点着色器变体
        ShaderVariant          *mBlitVertexDeclShader {nullptr};
    };

    #define T3D_GRAPHICS    (Graphics::getInstance())

    T3D_EXTERN_SINGLETON(Graphics)
}


#endif  /*__T3D_GRAPHICS_H__*/
