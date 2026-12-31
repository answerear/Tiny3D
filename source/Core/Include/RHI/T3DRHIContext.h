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


#ifndef __T3D_RHI_CONTEXT_H__
#define __T3D_RHI_CONTEXT_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include "T3DConfig.h"
#include "Material/T3DShaderBinding.h"
#include "Render/T3DRenderConstant.h"
#include "RHI/T3DRHICapabilities.h"
#include "RHI/T3DRHIQuery.h"

#include <atomic>
#include <mutex>


namespace Tiny3D
{
    struct RenderWindowDesc;
    struct BlendDesc;
    struct DepthStencilDesc;
    struct RasterizerDesc;
    struct SamplerDesc;

    /**
     * \brief 变换矩阵状态类型枚举，用于标识视图、世界和投影变换矩阵
     */
    enum class TransformState : uint32_t
    {
        kView = 0,      ///< 视图变换矩阵
        kWorld,         ///< 世界变换矩阵
        kProjection,    ///< 投影变换矩阵
    };

    /**
     * \brief RHI 渲染上下文抽象基类，定义资源创建、管线状态绑定、着色器资源绑定、计算派发、绘制、读回、调试标注及 GPU 查询等后端接口
     * \remarks 基类维护视图、投影与联合变换矩阵缓存（mViewMatrix、mProjMatrix、mProjViewMatrix）、投影 Y 翻转标记及后端能力集 mCapabilities
     */
    class T3D_ENGINE_API RHIContext : public Object
    {
    public:
        /// 析构函数
        ~RHIContext() override;

        /**
         * \brief 设置视图矩阵与投影矩阵，并更新投影×视图联合矩阵缓存
         * \param [in] viewMat : 视图变换矩阵
         * \param [in] projMat : 投影变换矩阵
         * \param [in] projDepthZeroToOne : projMat 是否已直接按 [0, 1] 深度范围构造（例如 Reversed-Z 投影）。
         *                                  为 false 时按引擎历史约定视作 OpenGL [-1, 1] 深度范围，[0, 1] 裁剪空间后端会自动重映射；
         *                                  为 true 时 [0, 1] 裁剪空间后端直接使用 projMat，避免 [-1, 1] -> [0, 1] 矩阵乘法导致远平面浮点精度相消
         * \return 调用成功返回 T3D_OK
         * \remarks GL4 / GLES3 在渲染到 FBO 时仍翻转 Y 轴并更新 mProjectionFlipped
         */
        virtual TResult setViewProjectionTransform(const Matrix4 &viewMat, const Matrix4 &projMat, bool projDepthZeroToOne = false) = 0;

        /// 获取缓存的视图变换矩阵 mViewMatrix
        const Matrix4 &getViewMatrix() const { return mViewMatrix; }

        /// 获取缓存的投影变换矩阵 mProjMatrix
        const Matrix4 &getProjMatrix() const { return mProjMatrix; }

        /// 获取缓存的投影×视图联合变换矩阵 mProjViewMatrix
        const Matrix4 &getProjViewMatrix() const { return mProjViewMatrix; }

        /// 获取当前投影矩阵是否已执行 Y 轴翻转
        bool isProjectionFlipped() const { return mProjectionFlipped; }

        /// 当前 RHI 后端裁剪空间是否工作在 [0, 1] 深度区间（D3D11 / Vulkan / Metal 原生为 true；GL4 / GLES3 启用 glClipControl ZERO_TO_ONE 时为 true）
        bool usesZeroToOneDepth() const { return mClipDepthZeroToOne; }

        /// 当前正在渲染的 Pass / 相机是否启用了 Reversed-Z（近 = 1、远 = 0）
        bool isReversedZActive() const { return mReversedZActive; }

        /// 设置当前 Pass 的 Reversed-Z 激活状态；若后端不支持 Reversed-Z（!supportsReversedZ），自动保持 false
        void setReversedZActive(bool active) { mReversedZActive = active && mCapabilities.supportsReversedZ; }

        /**
         * \brief 获取当前后端的能力集描述
         * \return 后端能力集 RHICapabilities 的常引用；各能力位默认初始化为 false 或 0
         */
        const RHICapabilities &getCapabilities() const { return mCapabilities; }

        /**
         * \brief 临时禁用或恢复动态常量缓冲 NO_OVERWRITE 写入能力（仅允许向下禁用，无法超过硬件真实能力）
         * \param [in] disable : 为 true 时将 supportsConstantBufferNoOverwrite 置为 false；
         *                       为 false 时恢复为硬件初始化探测到的真实值
         * \remarks 用于在支持该特性的设备上验证低能力回退与 writeBuffer 前置能力校验；不会强行开启硬件不支持的能力
         */
        void setConstantBufferNoOverwriteDisabledForTesting(bool disable);

        /**
         * \brief 获取深度重映射矩阵，用于将 [-1, 1] 深度范围映射到 [0, 1]
         * \return 深度重映射矩阵的常引用；基类默认返回 Matrix4::IDENTITY
         * \remarks GL4 与 GLES3 后端重写并返回将 Z 轴从 [-1, 1] 映射到 [0, 1] 的矩阵；D3D11 与 Vulkan 后端沿用基类默认值
         */
        virtual const Matrix4& getDepthRemapMatrix() const;

        /**
         * \brief 创建与引擎 RenderWindow 绑定的 RHI 渲染窗口目标
         * \param [in] renderWindow : 引擎渲染窗口对象
         * \return 调用成功返回新建的 RHIRenderTargetPtr；创建失败时返回 nullptr
         */
        virtual RHIRenderTargetPtr createRenderWindow(RenderWindow *renderWindow) = 0;

        /**
         * \brief 为二维像素缓冲创建对应的 RHI 渲染纹理资源
         * \param [in] buffer : 引擎二维像素缓冲对象
         * \return 调用成功返回新建的 RHIPixelBuffer2DPtr；参数校验不通过或底层资源创建失败时返回 nullptr
         * \remarks GLES3 后端目前不支持纹理数组、立方体贴图或多级 mip 渲染纹理
         */
        virtual RHIPixelBuffer2DPtr createRenderTexture(PixelBuffer2D *buffer) = 0;

        /**
         * \brief 重建渲染纹理的底层 GPU 资源以匹配新尺寸
         * \param [in] rt : 目标渲染纹理，调用前其像素缓冲描述须已更新为新尺寸
         * \param [in] width : 新宽度，用于与像素缓冲描述做一致性校验
         * \param [in] height : 新高度，用于与像素缓冲描述做一致性校验
         * \return 基类默认返回 T3D_ERR_NOT_IMPLEMENT；派生类实现调用成功返回 T3D_OK
         * \remarks D3D11、GL4 与 GLES3 后端复用创建阶段校验并采用事务性 build-then-swap 重建，失败时保留原纹理、内容与全部视图；Vulkan 与 Metal 当前返回 T3D_ERR_NOT_IMPLEMENT
         */
        virtual TResult resizeRenderTexture(RenderTexture *rt, uint32_t width, uint32_t height) { return T3D_ERR_NOT_IMPLEMENT; }

        /**
         * \brief 调整渲染目标及其附件的尺寸
         * \param [in] rt : 目标渲染目标；窗口型分派至窗口尺寸调整，纹理型逐个调整颜色与深度模板附件
         * \param [in] width : 新宽度
         * \param [in] height : 新高度
         * \return 基类默认返回 T3D_ERR_NOT_IMPLEMENT；派生类实现调用成功返回 T3D_OK
         * \remarks D3D11、GL4 与 GLES3 后端在 rt 为空或尺寸为 0 时返回 T3D_ERR_INVALID_PARAM，窗口型缺少 RHI 资源时返回 T3D_ERR_INVALID_POINTER；Vulkan 后端当前为空实现并返回 T3D_OK
         */
        virtual TResult resizeRenderTarget(RenderTarget *rt, uint32_t width, uint32_t height) { return T3D_ERR_NOT_IMPLEMENT; }

        /**
         * \brief 设置当前渲染目标
         * \param [in] renderTarget : 目标 RenderTarget
         * \return 调用成功返回 T3D_OK；只读深度模板校验失败等参数非法情况返回 T3D_ERR_INVALID_PARAM
         * \remarks GL4 后端在 renderTarget 为 nullptr 时等价于调用 resetRenderTarget()，Vulkan 后端支持 nullptr，D3D11 与 GLES3 后端假定传入非空指针，解绑应调用 resetRenderTarget()
         */
        virtual TResult setRenderTarget(RenderTarget *renderTarget) = 0;

        /**
         * \brief 重置当前渲染目标绑定并清除 mCurrentRenderTarget
         * \return 调用成功返回 T3D_OK
         * \remarks D3D11 解除管线 RTV/DSV 绑定；GL4 与 GLES3 恢复绑定默认帧缓冲 0 并恢复可写深度模板掩码；Vulkan 仅清空记录的当前渲染目标
         */
        virtual TResult resetRenderTarget() = 0;

        /**
         * \brief 设置视口区域（按当前渲染目标尺寸归一化比例计算像素坐标）
         * \param [in] viewport : 视口参数（归一化位置、宽高及深度范围）
         * \return 调用成功返回 T3D_OK
         * \remarks D3D11 在无当前渲染目标或目标无附件时仅打警告并返回 T3D_OK；GL4 与 GLES3 在无当前渲染目标时回退读取当前 GL 视口尺寸，并在画到默认帧缓冲时翻转 Y 轴；Vulkan 后端当前为空操作（视口在 beginPass 中设置）
         */
        virtual TResult setViewport(const Viewport &viewport) = 0;

        /**
         * \brief 设置裁剪矩形（像素坐标，左上角为原点、Y 轴向下）
         * \param [in] x : 矩形左上角 X 坐标（像素）
         * \param [in] y : 矩形左上角 Y 坐标（像素）
         * \param [in] width : 矩形宽度（像素）
         * \param [in] height : 矩形高度（像素）
         * \return 调用成功返回 T3D_OK
         * \remarks 须配合 RasterizerDesc::ScissorEnable 启用裁剪测试才会生效；GL4 与 GLES3 后端在画到默认帧缓冲时会换算为 OpenGL 左下角原点坐标；Vulkan 后端在当前无活跃 render pass 时先缓存并在绘制前应用
         */
        virtual TResult setScissorRect(int32_t x, int32_t y, uint32_t width, uint32_t height) = 0;
        
        /**
         * \brief 使用指定 RGBA 颜色清除当前渲染目标的全部颜色附件
         * \param [in] color : 清除颜色（保留 Alpha 分量；传入 ColorRGB 时隐式转换为 Alpha = 1.0f）
         * \return 调用成功返回 T3D_OK
         * \remarks D3D11 与 Vulkan 在 mCurrentRenderTarget 为 nullptr 时直接返回 T3D_OK；
         *          GL4 与 GLES3 清除当前绑定帧缓冲并临时屏蔽裁剪测试与各附件写掩码限制；
         *          对无符号整数格式的颜色附件，各后端将各分量按非负截断转换为无符号整数后清除
         */
        virtual TResult clearColor(const ColorRGBA &color) = 0;

        /**
         * \brief 使用指定 RGBA 颜色清除当前渲染目标的单个颜色附件
         * \param [in] attachmentIndex : 颜色附件下标（窗口型仅支持 0；纹理型须小于 getNumOfRenderTextures()）
         * \param [in] color : 清除颜色（保留 Alpha 分量）
         * \return 调用成功返回 T3D_OK；attachmentIndex 越界返回 T3D_ERR_OUT_OF_BOUND；
         *         对应附件资源为空返回 T3D_ERR_INVALID_POINTER
         * \remarks 当前渲染目标为 nullptr 时直接返回 T3D_OK
         */
        virtual TResult clearColor(uint32_t attachmentIndex, const ColorRGBA &color) = 0;

        /**
         * \brief 按数组顺序为当前渲染目标的多个颜色附件分别指定 RGBA 清除色
         * \param [in] colors : 各附件的清除颜色数组（colors[i] 对应附件 i），长度须不超过当前颜色附件总数；为空时直接返回 T3D_OK
         * \return 调用成功返回 T3D_OK；colors.size() 超出颜色附件总数返回 T3D_ERR_OUT_OF_BOUND
         * \remarks 基类默认逐项转发至 clearColor(i, colors[i])；各后端可覆写以合并为单次命令提交
         */
        virtual TResult clearColor(const ColorArray &colors);

        /**
         * \brief 使用指定 RGBA 颜色清除当前渲染目标单个颜色附件的指定像素矩形区域（可选能力）
         * \param [in] attachmentIndex : 颜色附件下标
         * \param [in] color : 清除颜色（保留 Alpha 分量）
         * \param [in] rect : 像素矩形区域（左上角原点、Y 轴向下）；width 或 height 为 0 时为空操作，超出边界自动裁剪
         * \return 调用成功返回 T3D_OK；后端不支持时返回 T3D_ERR_NOT_IMPLEMENT；
         *         attachmentIndex 越界返回 T3D_ERR_OUT_OF_BOUND；rect.x < 0 或 rect.y < 0 返回 T3D_ERR_INVALID_PARAM
         * \remarks 依赖 RHICapabilities::supportsClearColorRect。D3D11 使用 ID3D11DeviceContext1::ClearView；
         *          GL4 与 GLES3 通过临时开启 GL_SCISSOR_TEST + glClearBuffer* 实现
         */
        virtual TResult clearColorRect(uint32_t attachmentIndex, const ColorRGBA &color, const ClearRect &rect);

        /**
         * \brief 使用指定深度值清除当前深度缓冲
         * \param [in] depth : 深度清除值
         * \return 调用成功返回 T3D_OK
         * \remarks 在 D3D11、GL4、GLES3 与 Vulkan 后端中，若 mCurrentRenderTarget 为 nullptr 或当前深度附件为只读（经 RHICapabilities::filterDepthStencilClear 过滤后无可清除部分），则直接返回 T3D_OK
         */
        virtual TResult clearDepth(Real depth) = 0;

        /**
         * \brief 同时清除当前深度缓冲与模板缓冲
         * \param [in] depth : 深度清除值
         * \param [in] stencil : 模板清除值
         * \return 调用成功返回 T3D_OK
         * \remarks D3D11、GL4、GLES3 与 Vulkan 后端会通过 RHICapabilities::filterDepthStencilClear 过滤只读深度或模板位；若 mCurrentRenderTarget 为 nullptr 或两者均不可写，则直接返回 T3D_OK
         */
        virtual TResult clearDepthStencil(Real depth, uint32_t stencil) = 0;

        /**
         * \brief 仅清除当前模板缓冲，不影响颜色与深度缓冲
         * \param [in] stencil : 模板清除值
         * \return 调用成功返回 T3D_OK
         * \remarks 在 D3D11、GL4、GLES3 与 Vulkan 后端中，若 mCurrentRenderTarget 为 nullptr 或模板附件处于只读状态（经 RHICapabilities::filterDepthStencilClear 过滤），则直接返回 T3D_OK
         */
        virtual TResult clearStencil(uint32_t stencil) = 0;

        /**
         * \brief 创建 RHI 颜色混合状态对象
         * \param [in] state : 引擎颜色混合状态对象（须非空）
         * \return 调用成功返回新建的 RHIBlendStatePtr；用到 RHICapabilities::checkBlendDesc 不支持的混合因子或底层创建失败时返回 nullptr
         */
        virtual RHIBlendStatePtr createBlendState(BlendState *state) = 0;

        /**
         * \brief 创建 RHI 深度模板状态对象
         * \param [in] state : 引擎深度模板状态对象（须非空）
         * \return 调用成功返回新建的 RHIDepthStencilStatePtr；底层创建失败时返回 nullptr
         */
        virtual RHIDepthStencilStatePtr createDepthStencilState(DepthStencilState *state) = 0;

        /**
         * \brief 创建 RHI 光栅化状态对象
         * \param [in] state : 引擎光栅化状态对象（须非空）
         * \return 调用成功返回新建的 RHIRasterizerStatePtr；底层创建失败时返回 nullptr
         */
        virtual RHIRasterizerStatePtr createRasterizerState(RasterizerState *state) = 0;

        /**
         * \brief 创建 RHI 纹理采样器状态对象
         * \param [in] state : 引擎纹理采样器状态对象（须非空）
         * \return 调用成功返回新建的 RHISamplerStatePtr；底层创建失败时返回 nullptr
         */
        virtual RHISamplerStatePtr createSamplerState(SamplerState *state) = 0;

        /**
         * \brief 设置当前颜色混合状态
         * \param [in] state : 引擎颜色混合状态对象
         * \return 调用成功返回 T3D_OK；状态关联的 RHI 对象为空（或在 D3D11/GL4/GLES3 中 state 为 nullptr）时返回 T3D_ERR_INVALID_PARAM
         * \remarks D3D11 会同时把 mBlendConstant 作为 BlendFactor 下发；Vulkan 在 state 为 nullptr 时直接返回 T3D_OK，非空时缓存描述符供绘制管线使用
         */
        virtual TResult setBlendState(BlendState *state) = 0;

        /**
         * \brief 设置颜色混合常量，供 BlendFactor::kBlendConstant 与 kOneMinusBlendConstant 使用
         * \param [in] color : 常量颜色（RGB 对应 rgb 分量，Alpha 对应 a 分量）
         * \return 调用成功返回 T3D_OK；基类默认空实现亦返回 T3D_OK
         * \remarks D3D11 会缓存 mBlendConstant 并在保持当前 BlendState 的前提下重新下发；GL4 与 GLES3 调用 glBlendColor；Vulkan 会缓存并在每次绘制前下发；setBlendState 与 reset 不会重置该常量
         */
        virtual TResult setBlendConstant(const ColorRGBA &color) { return T3D_OK; }

        /**
         * \brief 设置当前深度模板状态
         * \param [in] state : 引擎深度模板状态对象（D3D11、GL4 与 GLES3 后端须非空）
         * \return 调用成功返回 T3D_OK
         * \remarks GL4 与 GLES3 后端会结合当前渲染目标的只读深度模板标志收紧写掩码；Vulkan 后端缓存描述符用于图形管线创建
         */
        virtual TResult setDepthStencilState(DepthStencilState *state) = 0;

        /**
         * \brief 设置当前光栅化状态
         * \param [in] state : 引擎光栅化状态对象（D3D11、GL4 与 GLES3 后端须非空）
         * \return 调用成功返回 T3D_OK
         * \remarks GL4 与 GLES3 后端会在 mProjectionFlipped 为 true 时翻转前后剔除面；Vulkan 后端缓存描述符用于图形管线及动态深度偏移设置
         */
        virtual TResult setRasterizerState(RasterizerState *state) = 0;

        /**
         * \brief 创建 RHI 顶点声明对象
         * \param [in] decl : 引擎顶点声明对象（须非空）
         * \return 调用成功返回新建的 RHIVertexDeclarationPtr；底层输入布局或 VAO 创建失败时返回 nullptr
         */
        virtual RHIVertexDeclarationPtr createVertexDeclaration(VertexDeclaration *decl) = 0;

        /**
         * \brief 设置当前顶点声明（输入布局）
         * \param [in] decl : 引擎顶点声明对象（D3D11 与 GLES3 后端须非空；GL4 在传入 nullptr 或无 RHI 资源时解绑当前 VAO；Vulkan 在传入 nullptr 时直接返回 T3D_OK）
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult setVertexDeclaration(VertexDeclaration *decl) = 0;
        
        /**
         * \brief 创建 RHI 顶点缓冲对象
         * \param [in] buffer : 引擎顶点缓冲对象（须非空）
         * \return 调用成功返回新建的 RHIVertexBufferPtr；尺寸为 0、用途非法或底层创建失败时返回 nullptr
         * \remarks 在 D3D11 与 GL4 中，若带有 kGPUUnorderedAccess 访问标志则要求 Usage::kStatic；D3D11 还会按 kGPUShaderResource/kGPUUnorderedAccess 标志创建字节地址缓冲视图
         */
        virtual RHIVertexBufferPtr createVertexBuffer(VertexBuffer *buffer) = 0;

        /**
         * \brief 绑定渲染使用的顶点缓冲数组
         * \param [in] startSlot : 起始顶点输入槽位索引
         * \param [in] buffers : 顶点缓冲对象数组（D3D11/GL4/GLES3 中元素可为 nullptr 表示解绑对应槽位；Vulkan 不允许空元素）
         * \param [in] strides : 各顶点缓冲的顶点步长数组（字节）
         * \param [in] offsets : 各顶点缓冲的起始字节偏移数组
         * \return 调用成功返回 T3D_OK；GL4 在 startSlot + buffers.size() 超过 32 时返回 T3D_ERR_INVALID_PARAM
         */
        virtual TResult setVertexBuffers(uint32_t startSlot, const VertexBuffers &buffers, const VertexStrides &strides, const VertexOffsets &offsets) = 0;

        /// 绑定单个顶点缓冲流（热路径免去 3 个 TArray 构造与拷贝）
        virtual TResult setVertexBuffer(uint32_t slot, VertexBuffer *buffer, uint32_t stride, uint32_t offset);

        /**
         * \brief 创建 RHI 索引缓冲对象
         * \param [in] buffer : 引擎索引缓冲对象（须非空）
         * \return 调用成功返回新建的 RHIIndexBufferPtr；尺寸为 0、用途非法或底层创建失败时返回 nullptr
         * \remarks 在 D3D11 与 GL4 中，若带有 kGPUUnorderedAccess 访问标志则要求 Usage::kStatic；D3D11 还会按 kGPUShaderResource 标志创建只读原始缓冲视图
         */
        virtual RHIIndexBufferPtr createIndexBuffer(IndexBuffer *buffer) = 0;

        /**
         * \brief 绑定渲染使用的索引缓冲
         * \param [in] buffer : 索引缓冲对象，传 nullptr 表示解绑（Vulkan 下传 nullptr 直接返回 T3D_OK）
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult setIndexBuffer(IndexBuffer *buffer) = 0;

        /**
         * \brief 创建 RHI 常量缓冲对象
         * \param [in] buffer : 引擎常量缓冲对象（须非空）
         * \return 调用成功返回新建的 RHIConstantBufferPtr；尺寸为 0、用途非法或底层创建失败时返回 nullptr
         * \remarks D3D11 后端会将常量缓冲字节大小按 16 字节向上对齐
         */
        virtual RHIConstantBufferPtr createConstantBuffer(ConstantBuffer *buffer) = 0;

        /**
         * \brief 创建 RHI 结构化缓冲对象
         * \param [in] buffer : 引擎结构化缓冲对象
         * \return 调用成功返回新建的 RHIStructuredBufferPtr；参数非法、底层创建失败或后端不支持（如 Vulkan、或未开启 supportsStructuredBuffer）时返回 nullptr
         * \remarks 按 buffer->getGPUAccess() 决定是否创建 SRV 与 UAV；带 UAV 访问标志时要求 Usage::kStatic
         */
        virtual RHIStructuredBufferPtr createStructuredBuffer(StructuredBuffer *buffer) = 0;

        /**
         * \brief 创建 RHI 一维像素缓冲对象
         * \param [in] buffer : 引擎一维像素缓冲对象（须非空）
         * \return 调用成功返回新建的 RHIPixelBuffer1DPtr；参数或格式非法、或底层创建失败时返回 nullptr
         * \remarks GLES3 后端使用高度为 1 的二维纹理模拟；Vulkan 后端当前仅返回占位对象
         */
        virtual RHIPixelBuffer1DPtr createPixelBuffer1D(PixelBuffer1D *buffer) = 0;

        /**
         * \brief 创建 RHI 二维像素缓冲对象
         * \param [in] buffer : 引擎二维像素缓冲对象（须非空）
         * \return 调用成功返回新建的 RHIPixelBuffer2DPtr；尺寸/格式/压缩格式/MSAA 参数非法或底层创建失败时返回 nullptr
         * \remarks 在 D3D11 与 GL4 中，开启 MSAA 时不允许包含初始数据或多级 mip，并会忽略 kGPUUnorderedAccess 标志；Vulkan 当前不支持 MSAA 纹理
         */
        virtual RHIPixelBuffer2DPtr createPixelBuffer2D(PixelBuffer2D *buffer) = 0;

        /**
         * \brief 创建 RHI 三维像素缓冲对象
         * \param [in] buffer : 引擎三维像素缓冲对象（须非空）
         * \return 调用成功返回新建的 RHIPixelBuffer3DPtr；参数非法、创建失败或后端不支持（Vulkan 当前直接返回 nullptr）时返回 nullptr
         */
        virtual RHIPixelBuffer3DPtr createPixelBuffer3D(PixelBuffer3D *buffer) = 0;

        /**
         * \brief 创建 RHI 立方体贴图像素缓冲对象
         * \param [in] buffer : 引擎立方体贴图像素缓冲对象（须非空）
         * \return 调用成功返回新建的 RHIPixelBufferCubemapPtr；参数非法或底层创建失败时返回 nullptr
         */
        virtual RHIPixelBufferCubemapPtr createPixelBufferCubemap(PixelBufferCubemap *buffer) = 0;

        /**
         * \brief 创建 RHI 顶点着色器对象
         * \param [in] shader : 引擎着色器变体对象（须非空）
         * \return 调用成功返回新建的 RHIShaderPtr；编译或创建失败时返回 nullptr
         */
        virtual RHIShaderPtr createVertexShader(ShaderVariant *shader) = 0;

        /**
         * \brief 设置当前渲染使用的顶点着色器
         * \param [in] shader : 引擎着色器变体对象，传 nullptr 表示解绑
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult setVertexShader(ShaderVariant *shader) = 0;

        /**
         * \brief 设置顶点着色器阶段的常量缓冲数组
         * \param [in] startSlot : 起始槽位索引
         * \param [in] buffers : 常量缓冲对象数组，元素为 nullptr 表示解绑对应槽位（GLES3 除外）
         * \param [in] ranges : 与 buffers 按下标一一对应的绑定范围，为空或元素为默认值时绑定整块缓冲；非默认范围须按 RHICapabilities::constantBufferOffsetAlignment 对齐
         * \return 调用成功返回 T3D_OK；ranges 长度/对齐/越界不合法、不支持偏移绑定或槽位越界时返回 T3D_ERR_INVALID_PARAM
         * \remarks GL4 与 GLES3 后端按 ConstantBuffer 名称匹配着色器中的 uniform block；GLES3 忽略 startSlot 且不支持通过传 nullptr 解绑
         */
        virtual TResult setVSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers,
            const ConstantBufferRanges &ranges = ConstantBufferRanges()) = 0;

        /// 设置顶点着色器阶段单个槽位的常量缓冲（热路径免去 TArray 构造与拷贝）
        virtual TResult setVSConstantBuffer(uint32_t slot, ConstantBuffer *buffer,
            const ConstantBufferRange &range = ConstantBufferRange());

        /**
         * \brief 设置顶点着色器阶段的像素缓冲（SRV）数组
         * \param [in] startSlot : 起始槽位索引
         * \param [in] buffers : 像素缓冲对象数组，元素为 nullptr 表示解绑对应槽位
         * \param [in] subresources : 各元素对应的 mip 与数组层范围，长度须为 0 或与 buffers 等长；为空或元素为默认值时采样整张纹理
         * \return 调用成功返回 T3D_OK；subresources 长度不匹配或 GL4 槽位越界时返回 T3D_ERR_INVALID_PARAM
         * \remarks D3D11 与 GL4 在单个元素的子资源越界或不支持时打错误日志并回退绑定空纹理（仍返回 T3D_OK）；GLES3 忽略 subresources；Vulkan 后端当前为空操作并返回 T3D_OK
         */
        virtual TResult setVSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers,
            const TextureSubresources &subresources = TextureSubresources()) = 0;

        /**
         * \brief 设置顶点着色器阶段的纹理采样器数组
         * \param [in] startSlot : 起始槽位索引
         * \param [in] samplers : 纹理采样器对象数组，元素为 nullptr 表示解绑对应槽位
         * \return 调用成功返回 T3D_OK；GL4 槽位越界时返回 T3D_ERR_INVALID_PARAM
         * \remarks Vulkan 后端当前为空操作并返回 T3D_OK
         */
        virtual TResult setVSSamplers(uint32_t startSlot, const Samplers &samplers) = 0;

        /**
         * \brief 设置顶点着色器阶段的只读结构化缓冲或原始缓冲（SRV）数组
         * \param [in] startSlot : 起始槽位索引
         * \param [in] buffers : 着色器缓冲资源数组，可为 StructuredBuffer 或带 kGPUShaderResource 的 VertexBuffer/IndexBuffer，元素为 nullptr 表示解绑对应槽位
         * \return 调用成功返回 T3D_OK；GL4 在槽位越界时返回 T3D_ERR_INVALID_PARAM；不支持结构化缓冲时（如 Vulkan）返回 T3D_ERR_NOT_IMPLEMENT；GLES3 在顶点阶段 SSBO 上限为 0 时返回 T3D_ERR_GLES3_UNSUPPORTED_OPERATION
         * \remarks D3D11 中结构化缓冲与像素缓冲共享 t# 寄存器，插槽重叠会互相覆盖
         */
        virtual TResult setVSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers) = 0;

        /**
         * \brief 创建 RHI 像素着色器对象
         * \param [in] shader : 引擎着色器变体对象（须非空）
         * \return 调用成功返回新建的 RHIShaderPtr；编译或创建失败时返回 nullptr
         */
        virtual RHIShaderPtr createPixelShader(ShaderVariant *shader) = 0;

        /**
         * \brief 设置当前渲染使用的像素着色器
         * \param [in] shader : 引擎着色器变体对象，传 nullptr 表示解绑
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult setPixelShader(ShaderVariant *shader) = 0;

        /**
         * \brief 设置像素着色器阶段的常量缓冲数组，插槽、范围与名称匹配规则同 setVSConstantBuffers
         * \param [in] startSlot : 起始槽位索引
         * \param [in] buffers : 常量缓冲对象数组，元素为 nullptr 表示解绑对应槽位（GLES3 除外）
         * \param [in] ranges : 绑定范围数组，长度须为 0 或与 buffers 等长
         * \return 调用成功返回 T3D_OK；ranges 不合法或槽位越界时返回 T3D_ERR_INVALID_PARAM
         */
        virtual TResult setPSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers,
            const ConstantBufferRanges &ranges = ConstantBufferRanges()) = 0;

        /// 设置像素着色器阶段单个槽位的常量缓冲
        virtual TResult setPSConstantBuffer(uint32_t slot, ConstantBuffer *buffer,
            const ConstantBufferRange &range = ConstantBufferRange());

        /**
         * \brief 设置像素着色器阶段的像素缓冲（SRV）数组，子资源约束同 setVSPixelBuffers
         * \param [in] startSlot : 起始槽位索引
         * \param [in] buffers : 像素缓冲对象数组，元素为 nullptr 表示解绑对应槽位
         * \param [in] subresources : 各元素对应的 mip 与数组层范围，长度须为 0 或与 buffers 等长
         * \return 调用成功返回 T3D_OK；subresources 长度不匹配或 GL4 槽位越界时返回 T3D_ERR_INVALID_PARAM
         * \remarks Vulkan 后端支持 PixelBuffer2D 的子资源视图绑定（创建子资源视图失败时回退使用整图视图）
         */
        virtual TResult setPSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers,
            const TextureSubresources &subresources = TextureSubresources()) = 0;
        
        /**
         * \brief 设置像素着色器阶段的纹理采样器数组
         * \param [in] startSlot : 起始槽位索引
         * \param [in] samplers : 纹理采样器对象数组，元素为 nullptr 表示解绑对应槽位
         * \return 调用成功返回 T3D_OK；GL4 槽位越界时返回 T3D_ERR_INVALID_PARAM
         */
        virtual TResult setPSSamplers(uint32_t startSlot, const Samplers &samplers) = 0;

        /**
         * \brief 设置像素着色器阶段的只读结构化缓冲或原始缓冲（SRV）数组，约束同 setVSStructuredBuffers
         * \param [in] startSlot : 起始槽位索引
         * \param [in] buffers : 着色器缓冲资源数组，元素为 nullptr 表示解绑对应槽位
         * \return 调用成功返回 T3D_OK；GL4 在槽位越界时返回 T3D_ERR_INVALID_PARAM；不支持结构化缓冲时（如 Vulkan）返回 T3D_ERR_NOT_IMPLEMENT
         */
        virtual TResult setPSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers) = 0;

        /**
         * \brief 设置像素着色器阶段的无序访问视图（UAV）数组，参数约束同 setCSUnorderedAccessBuffers
         * \param [in] startSlot : 起始 UAV 槽位索引（对应 shader 中 u# 寄存器），不能小于当前渲染目标的颜色输出数
         * \param [in] buffers : 可读写资源数组，元素为 nullptr 表示解绑对应槽位
         * \param [in] initialCounts : 计数器初始值数组，长度须为 0 或与 buffers 等长；kKeepUAVCounter 表示保留当前计数
         * \param [in] subresources : 像素缓冲 UAV 的子资源范围数组，长度须为 0 或与 buffers 等长
         * \return 调用成功返回 T3D_OK；未开启 supportsPixelShaderUnorderedAccess 时返回 T3D_ERR_NOT_IMPLEMENT；
         *         槽位越界、与当前颜色输出重叠、数组长度不匹配、缺少 kGPUUnorderedAccess 或子资源非法时返回 T3D_ERR_INVALID_PARAM
         * \remarks D3D11 的 PS UAV 与颜色输出共用 u# 编号，后端在每次 setRenderTarget 时用 OMSetRenderTargetsAndUnorderedAccessViews
         *          把颜色输出与 PS UAV 一起提交。绑定在 setRenderTarget 之后保留；D3D11 与 GL4 在新渲染目标的颜色输出数大于某个已绑 UAV 的槽号时，
         *          把该 UAV 解绑并打错误日志。reset() 会解绑全部 PS UAV。
         *          像素着色器写 UAV 时一般要声明 [earlydepthstencil]（GLSL 为 layout(early_fragment_tests) in），否则被深度测试剔除的片元也会写入。
         *          GL4 与 GLES3 的 image unit、atomic counter 绑定点是全局的，PS 与 CS 用到同一个槽号时后绑的覆盖先绑的；
         *          GLES3 的 PS 与 CS UAV 共用同一张绑定表
         */
        virtual TResult setPSUnorderedAccessBuffers(uint32_t startSlot,
            const UnorderedAccessBuffers &buffers,
            const UAVInitialCounts &initialCounts = UAVInitialCounts(),
            const TextureSubresources &subresources = TextureSubresources());
        
        /**
         * \brief 创建 RHI 曲面细分控制（Hull）着色器对象
         * \param [in] shader : 引擎着色器变体对象（须非空）
         * \return 调用成功返回新建的 RHIShaderPtr；编译失败或不支持曲面细分（如 GLES3 未开启 supportsTessellation）时返回 nullptr
         * \remarks Vulkan 后端当前仅返回空占位对象
         */
        virtual RHIShaderPtr createHullShader(ShaderVariant *shader) = 0;

        /**
         * \brief 设置当前渲染使用的曲面细分控制（Hull）着色器
         * \param [in] shader : 引擎着色器变体对象，传 nullptr 表示解绑
         * \return 调用成功返回 T3D_OK；GLES3 未开启 supportsTessellation 时返回 T3D_ERR_NOT_IMPLEMENT
         * \remarks Vulkan 后端当前为空操作并返回 T3D_OK
         */
        virtual TResult setHullShader(ShaderVariant *shader) = 0;

        /**
         * \brief 设置曲面细分控制（Hull）着色器阶段的常量缓冲数组，插槽、范围与名称匹配规则同 setVSConstantBuffers
         * \param [in] startSlot : 起始槽位索引
         * \param [in] buffers : 常量缓冲对象数组
         * \param [in] ranges : 绑定范围数组，长度须为 0 或与 buffers 等长
         * \return 调用成功返回 T3D_OK；ranges 不合法或槽位越界返回 T3D_ERR_INVALID_PARAM；GLES3 未开启 supportsTessellation 返回 T3D_ERR_NOT_IMPLEMENT
         * \remarks Vulkan 后端当前为空操作并返回 T3D_OK
         */
        virtual TResult setHSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers,
            const ConstantBufferRanges &ranges = ConstantBufferRanges()) = 0;

        /// 设置曲面细分控制着色器阶段单个槽位的常量缓冲
        virtual TResult setHSConstantBuffer(uint32_t slot, ConstantBuffer *buffer,
            const ConstantBufferRange &range = ConstantBufferRange());

        /**
         * \brief 设置曲面细分控制（Hull）着色器阶段的像素缓冲（SRV）数组，子资源约束同 setVSPixelBuffers
         * \param [in] startSlot : 起始槽位索引
         * \param [in] buffers : 像素缓冲对象数组
         * \param [in] subresources : 各元素对应的 mip 与数组层范围，长度须为 0 或与 buffers 等长
         * \return 调用成功返回 T3D_OK；subresources 长度不匹配或 GL4 槽位越界返回 T3D_ERR_INVALID_PARAM；GLES3 未开启 supportsTessellation 返回 T3D_ERR_NOT_IMPLEMENT
         * \remarks Vulkan 后端当前为空操作并返回 T3D_OK
         */
        virtual TResult setHSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers,
            const TextureSubresources &subresources = TextureSubresources()) = 0;
        
        /**
         * \brief 设置曲面细分控制（Hull）着色器阶段的纹理采样器数组
         * \param [in] startSlot : 起始槽位索引
         * \param [in] samplers : 纹理采样器对象数组
         * \return 调用成功返回 T3D_OK；GL4 槽位越界返回 T3D_ERR_INVALID_PARAM；GLES3 未开启 supportsTessellation 返回 T3D_ERR_NOT_IMPLEMENT
         * \remarks Vulkan 后端当前为空操作并返回 T3D_OK
         */
        virtual TResult setHSSamplers(uint32_t startSlot, const Samplers &samplers) = 0;
        
        /**
         * \brief 创建 RHI 曲面细分计算（Domain）着色器对象
         * \param [in] shader : 引擎着色器变体对象（须非空）
         * \return 调用成功返回新建的 RHIShaderPtr；编译失败或不支持曲面细分（如 GLES3 未开启 supportsTessellation）时返回 nullptr
         * \remarks Vulkan 后端当前仅返回空占位对象
         */
        virtual RHIShaderPtr createDomainShader(ShaderVariant *shader) = 0;

        /**
         * \brief 设置当前渲染使用的曲面细分计算（Domain）着色器
         * \param [in] shader : 引擎着色器变体对象，传 nullptr 表示解绑
         * \return 调用成功返回 T3D_OK；GLES3 未开启 supportsTessellation 时返回 T3D_ERR_NOT_IMPLEMENT
         * \remarks Vulkan 后端当前为空操作并返回 T3D_OK
         */
        virtual TResult setDomainShader(ShaderVariant *shader) = 0;

        /**
         * \brief 设置曲面细分计算（Domain）着色器阶段的常量缓冲数组，插槽、范围与名称匹配规则同 setVSConstantBuffers
         * \param [in] startSlot : 起始槽位索引
         * \param [in] buffers : 常量缓冲对象数组
         * \param [in] ranges : 绑定范围数组，长度须为 0 或与 buffers 等长
         * \return 调用成功返回 T3D_OK；ranges 不合法或槽位越界返回 T3D_ERR_INVALID_PARAM；GLES3 未开启 supportsTessellation 返回 T3D_ERR_NOT_IMPLEMENT
         * \remarks Vulkan 后端当前为空操作并返回 T3D_OK
         */
        virtual TResult setDSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers,
            const ConstantBufferRanges &ranges = ConstantBufferRanges()) = 0;

        /// 设置曲面细分计算着色器阶段单个槽位的常量缓冲
        virtual TResult setDSConstantBuffer(uint32_t slot, ConstantBuffer *buffer,
            const ConstantBufferRange &range = ConstantBufferRange());

        /**
         * \brief 设置曲面细分计算（Domain）着色器阶段的像素缓冲（SRV）数组，子资源约束同 setVSPixelBuffers
         * \param [in] startSlot : 起始槽位索引
         * \param [in] buffers : 像素缓冲对象数组
         * \param [in] subresources : 各元素对应的 mip 与数组层范围，长度须为 0 或与 buffers 等长
         * \return 调用成功返回 T3D_OK；subresources 长度不匹配或 GL4 槽位越界返回 T3D_ERR_INVALID_PARAM；GLES3 未开启 supportsTessellation 返回 T3D_ERR_NOT_IMPLEMENT
         * \remarks Vulkan 后端当前为空操作并返回 T3D_OK
         */
        virtual TResult setDSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers,
            const TextureSubresources &subresources = TextureSubresources()) = 0;
        
        /**
         * \brief 设置曲面细分计算（Domain）着色器阶段的纹理采样器数组
         * \param [in] startSlot : 起始槽位索引
         * \param [in] samplers : 纹理采样器对象数组
         * \return 调用成功返回 T3D_OK；GL4 槽位越界返回 T3D_ERR_INVALID_PARAM；GLES3 未开启 supportsTessellation 返回 T3D_ERR_NOT_IMPLEMENT
         * \remarks Vulkan 后端当前为空操作并返回 T3D_OK
         */
        virtual TResult setDSSamplers(uint32_t startSlot, const Samplers &samplers) = 0;
        
        /**
         * \brief 创建 RHI 几何着色器对象
         * \param [in] shader : 引擎着色器变体对象（须非空）
         * \return 调用成功返回新建的 RHIShaderPtr；编译失败或上下文版本不支持（如 GLES3 低于 3.2）时返回 nullptr
         * \remarks Vulkan 后端当前仅返回空占位对象
         */
        virtual RHIShaderPtr createGeometryShader(ShaderVariant *shader) = 0;

        /**
         * \brief 设置当前渲染使用的几何着色器
         * \param [in] shader : 引擎着色器变体对象，传 nullptr 表示解绑
         * \return 调用成功返回 T3D_OK
         * \remarks Vulkan 后端当前为空操作并返回 T3D_OK
         */
        virtual TResult setGeometryShader(ShaderVariant *shader) = 0;

        /**
         * \brief 设置几何着色器阶段的常量缓冲数组，插槽、范围与名称匹配规则同 setVSConstantBuffers
         * \param [in] startSlot : 起始槽位索引
         * \param [in] buffers : 常量缓冲对象数组
         * \param [in] ranges : 绑定范围数组，长度须为 0 或与 buffers 等长
         * \return 调用成功返回 T3D_OK；ranges 不合法或槽位越界时返回 T3D_ERR_INVALID_PARAM
         * \remarks Vulkan 后端当前为空操作并返回 T3D_OK
         */
        virtual TResult setGSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers,
            const ConstantBufferRanges &ranges = ConstantBufferRanges()) = 0;

        /// 设置几何着色器阶段单个槽位的常量缓冲
        virtual TResult setGSConstantBuffer(uint32_t slot, ConstantBuffer *buffer,
            const ConstantBufferRange &range = ConstantBufferRange());

        /**
         * \brief 设置几何着色器阶段的像素缓冲（SRV）数组，子资源约束同 setVSPixelBuffers
         * \param [in] startSlot : 起始槽位索引
         * \param [in] buffers : 像素缓冲对象数组
         * \param [in] subresources : 各元素对应的 mip 与数组层范围，长度须为 0 或与 buffers 等长
         * \return 调用成功返回 T3D_OK；subresources 长度不匹配或 GL4 槽位越界时返回 T3D_ERR_INVALID_PARAM
         * \remarks Vulkan 后端当前为空操作并返回 T3D_OK
         */
        virtual TResult setGSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers,
            const TextureSubresources &subresources = TextureSubresources()) = 0;
        
        /**
         * \brief 设置几何着色器阶段的纹理采样器数组
         * \param [in] startSlot : 起始槽位索引
         * \param [in] samplers : 纹理采样器对象数组
         * \return 调用成功返回 T3D_OK；GL4 槽位越界时返回 T3D_ERR_INVALID_PARAM
         * \remarks Vulkan 后端当前为空操作并返回 T3D_OK
         */
        virtual TResult setGSSamplers(uint32_t startSlot, const Samplers &samplers) = 0;
        
        /**
         * \brief 创建 RHI 计算着色器对象
         * \param [in] shader : 引擎着色器变体对象（须非空）
         * \return 调用成功返回新建的 RHIShaderPtr；编译失败或不支持计算着色器（如 GL4/GLES3 未开启 supportsCompute）时返回 nullptr
         * \remarks Vulkan 后端当前仅返回空占位对象
         */
        virtual RHIShaderPtr createComputeShader(ShaderVariant *shader) = 0;

        /**
         * \brief 设置当前使用的计算着色器
         * \param [in] shader : 引擎着色器变体对象，传 nullptr 表示解绑
         * \return 调用成功返回 T3D_OK
         * \remarks Vulkan 后端当前为空操作并返回 T3D_OK
         */
        virtual TResult setComputeShader(ShaderVariant *shader) = 0;

        /**
         * \brief 设置计算着色器阶段的常量缓冲数组，插槽、范围与名称匹配规则同 setVSConstantBuffers
         * \param [in] startSlot : 起始槽位索引
         * \param [in] buffers : 常量缓冲对象数组
         * \param [in] ranges : 绑定范围数组，长度须为 0 或与 buffers 等长
         * \return 调用成功返回 T3D_OK；ranges 不合法或槽位越界时返回 T3D_ERR_INVALID_PARAM
         * \remarks Vulkan 后端当前为空操作并返回 T3D_OK
         */
        virtual TResult setCSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers,
            const ConstantBufferRanges &ranges = ConstantBufferRanges()) = 0;

        /// 设置计算着色器阶段单个槽位的常量缓冲
        virtual TResult setCSConstantBuffer(uint32_t slot, ConstantBuffer *buffer,
            const ConstantBufferRange &range = ConstantBufferRange());

        /**
         * \brief 设置计算着色器阶段的像素缓冲（SRV）数组，子资源约束同 setVSPixelBuffers
         * \param [in] startSlot : 起始槽位索引
         * \param [in] buffers : 像素缓冲对象数组
         * \param [in] subresources : 各元素对应的 mip 与数组层范围，长度须为 0 或与 buffers 等长
         * \return 调用成功返回 T3D_OK；subresources 长度不匹配或 GL4 槽位越界时返回 T3D_ERR_INVALID_PARAM
         * \remarks Vulkan 后端当前为空操作并返回 T3D_OK
         */
        virtual TResult setCSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers,
            const TextureSubresources &subresources = TextureSubresources()) = 0;
        
        /**
         * \brief 设置计算着色器阶段的纹理采样器数组
         * \param [in] startSlot : 起始槽位索引
         * \param [in] samplers : 纹理采样器对象数组
         * \return 调用成功返回 T3D_OK；GL4 槽位越界时返回 T3D_ERR_INVALID_PARAM
         * \remarks Vulkan 后端当前为空操作并返回 T3D_OK
         */
        virtual TResult setCSSamplers(uint32_t startSlot, const Samplers &samplers) = 0;

        /**
         * \brief 设置计算着色器阶段的只读结构化缓冲或原始缓冲（SRV）数组，约束同 setVSStructuredBuffers
         * \param [in] startSlot : 起始槽位索引
         * \param [in] buffers : 着色器缓冲资源数组，元素为 nullptr 表示解绑对应槽位
         * \return 调用成功返回 T3D_OK；GL4 在槽位越界时返回 T3D_ERR_INVALID_PARAM；不支持结构化缓冲时（如 Vulkan）返回 T3D_ERR_NOT_IMPLEMENT
         */
        virtual TResult setCSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers) = 0;

        /**
         * \brief 设置计算着色器阶段的无序访问视图（UAV）数组
         * \param [in] startSlot : 起始 UAV 槽位索引（对应 shader 中 u# 寄存器）
         * \param [in] buffers : 可读写资源数组（像素缓冲、结构化缓冲或带 kGPUUnorderedAccess 的顶点缓冲），元素为 nullptr 表示解绑对应槽位
         * \param [in] initialCounts : Append/Consume 与计数器缓冲的初始计数值数组，长度须为 0 或与 buffers 等长；kKeepUAVCounter 表示保留当前计数；为空时等价于全部保留
         * \param [in] subresources : 像素缓冲 UAV 绑定的子资源范围数组，长度须为 0 或与 buffers 等长；UAV 仅支持单级 mip（mipCount 须为 0 或 1），非像素缓冲元素须为默认值
         * \return 调用成功返回 T3D_OK；不支持 UAV 时（如 Vulkan 或未开启 supportsUnorderedAccess）返回 T3D_ERR_NOT_IMPLEMENT；槽位越界、数组长度不匹配、缺少 kGPUUnorderedAccess 或子资源非法时返回 T3D_ERR_INVALID_PARAM
         * \remarks GL4 与 GLES3 后端中，经编译工具链生成的带 T3D_Buffer_ 前缀块会在链接后按 t#/u# 重映射绑定点；手写 GLSL 的 SSBO 直接按 binding 索引并与 set*StructuredBuffers 共用绑定空间。GLES3 后端会忽略 subresources 参数
         */
        virtual TResult setCSUnorderedAccessBuffers(uint32_t startSlot,
            const UnorderedAccessBuffers &buffers,
            const UAVInitialCounts &initialCounts = UAVInitialCounts(),
            const TextureSubresources &subresources = TextureSubresources()) = 0;

        /**
         * \brief 派发计算着色器线程组执行计算
         * \param [in] groupCountX : X 维线程组数量
         * \param [in] groupCountY : Y 维线程组数量
         * \param [in] groupCountZ : Z 维线程组数量
         * \return 调用成功返回 T3D_OK；不支持计算着色器时（如 Vulkan 或 GL4/GLES3 未开启 supportsCompute）返回 T3D_ERR_NOT_IMPLEMENT；任一维为 0 或超出 getCapabilities().maxDispatchGroupCount 时返回 T3D_ERR_INVALID_PARAM
         */
        virtual TResult dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ) = 0;

        /**
         * \brief 按 GPU 缓冲中的间接参数派发计算着色器
         * \param [in] argsBuffer : 间接参数缓冲，须带 kGPUIndirectArgs 标志，内容布局为 DispatchIndirectArgs（至少 12 字节）
         * \param [in] argsOffset : 参数在缓冲中的字节偏移，须为 4 的倍数
         * \return 调用成功返回 T3D_OK；不支持间接派发时（如 Vulkan 或 GL4/GLES3 未开启 supportsIndirectDispatch）返回 T3D_ERR_NOT_IMPLEMENT；缓冲为空或无 RHI 资源返回 T3D_ERR_INVALID_POINTER；缺少 kGPUIndirectArgs 或偏移未按 4 字节对齐返回 T3D_ERR_INVALID_PARAM；区间越界返回 T3D_ERR_OUT_OF_BOUND
         */
        virtual TResult dispatchIndirect(RenderBuffer *argsBuffer, size_t argsOffset = 0) = 0;

        /**
         * \brief 插入 UAV 写后读同步点，确保此前的 UAV 写入对后续读取可见
         * \param [in] buffers : 需要同步的 UAV 资源列表；为空时作用于所有当前已绑定的 CS 与 PS UAV
         * \return 调用成功返回 T3D_OK；不支持 UAV 时（如 Vulkan 或 GL4/GLES3 未开启 supportsUnorderedAccess）返回 T3D_ERR_NOT_IMPLEMENT
         * \remarks D3D11 会将目标或全部已绑定的 CS / PS UAV 槽位短暂置空后再绑回以刷新驱动写缓存，PS UAV 绑回后保持绑定；
         *          GL4 与 GLES3 执行全局的 glMemoryBarrier（同时覆盖 PS 的写入），并将对应或全部已绑定的计算阶段图像单元（mBoundCSImages）解绑，
         *          PS 的图像绑定保留；Vulkan 后端当前未实现并返回 T3D_ERR_NOT_IMPLEMENT
         */
        virtual TResult uavBarrier(const UnorderedAccessBuffers &buffers) = 0;

        /**
         * \brief 把 UAV 的每个元素写成同一个无符号整数
         * \param [in] buffer : 带 kGPUUnorderedAccess 的像素缓冲、结构化缓冲，或顶点 / 索引缓冲
         * \param [in] value : 4 个无符号整数。整数格式只取用到的通道；原始 / 结构化缓冲按这 16 字节重复铺开，
         *         四个分量相同，或缓冲字节数是 16 的倍数时，GL 才能表达。Vulkan 的缓冲清除要求四个分量相同
         * \return 调用成功返回 T3D_OK。不支持 UAV 时返回 T3D_ERR_NOT_IMPLEMENT。
         *         资源非法、格式不是整数或原始缓冲、或后端表达不了这个位模式时返回 T3D_ERR_INVALID_PARAM
         * \remarks 纹理只清默认 UAV，即 mip 0 的全部层。不重置结构化缓冲的隐藏计数器。
         *          D3D11 用 ClearUnorderedAccessViewUint。GL 纹理用 glClearTexImage，缓冲用 glClearBufferData。
         *          Vulkan 图像用 vkCmdClearColorImage，缓冲用 vkCmdFillBuffer，且不能在 render pass 内调用。
         *          GLES 没有 glClearBufferData，缓冲清除返回 T3D_ERR_NOT_IMPLEMENT。
         *          supportsUnorderedAccessClear 为 false 时调用方应退回自己写清除着色器
         */
        virtual TResult clearUnorderedAccess(RenderBuffer *buffer, const uint32_t value[4]);

        /**
         * \brief 把 UAV 的每个元素写成同一个浮点
         * \param [in] buffer : 带 kGPUUnorderedAccess 的浮点、UNORM 或 SNORM 像素缓冲，或类型化结构化缓冲
         * \param [in] value : 4 个浮点。格式只用到的通道，多余分量忽略，数值按格式转换
         * \return 调用成功返回 T3D_OK。不支持 UAV 时返回 T3D_ERR_NOT_IMPLEMENT。
         *         资源非法，或格式不是浮点 / 归一化（整数格式和原始缓冲要用整数重载）时返回 T3D_ERR_INVALID_PARAM
         * \remarks 覆盖范围与整数重载相同。D3D11 用 ClearUnorderedAccessViewFloat。
         *          GL 用 glClearTexImage / glClearBufferData，数据按 GL_FLOAT 提交再由驱动转换。
         *          Vulkan 图像用 vkCmdClearColorImage 的 float32。原始缓冲没有浮点清除
         */
        virtual TResult clearUnorderedAccess(RenderBuffer *buffer, const float value[4]);

        /**
         * \brief 将带隐藏计数器的结构化缓冲当前元素计数拷贝到目标缓冲指定偏移处
         * \param [in] dstBuffer : 目标缓冲
         * \param [in] dstOffset : 目标字节偏移，须为 4 的倍数
         * \param [in] srcBuffer : 源结构化缓冲，创建时须带有隐藏 UAV 计数器（hasUAVCounter() 为 true）
         * \return 调用成功返回 T3D_OK；不支持 Append/Consume 缓冲时（如 Vulkan 或 GL4/GLES3 未开启 supportsAppendConsumeBuffer）返回 T3D_ERR_NOT_IMPLEMENT；参数或底层对象为空返回 T3D_ERR_INVALID_POINTER；偏移未对齐或源非带计数器结构化缓冲返回 T3D_ERR_INVALID_PARAM；越界返回 T3D_ERR_OUT_OF_BOUND
         */
        virtual TResult copyStructureCount(RenderBuffer *dstBuffer, size_t dstOffset,
            RenderBuffer *srcBuffer) = 0;

        /**
         * \brief 编译或校验着色器变体代码并生成后端中间数据或反射缓存
         * \param [in,out] shader : 着色器变体对象；D3D11 会把编译后的字节码写回，GL4 与 GLES3 会缓存 glslang 解析与链接后的反射信息，Vulkan 校验 SPIR-V 魔数与反射有效性且不改写字节码
         * \return 调用成功返回 T3D_OK；参数为空、源码/字节码无效或编译链接失败时返回对应错误码
         */
        virtual TResult compileShader(ShaderVariant *shader) = 0;

        /**
         * \brief 反射着色器中的常量缓冲、纹理/采样器及资源绑定信息
         * \param [in] shader : 目标着色器变体对象
         * \param [out] constantParams : 输出反射得到的常量缓冲参数集合
         * \param [out] samplerParams : 输出反射得到的纹理与采样器绑定参数集合
         * \return 调用成功返回 T3D_OK；反射失败时返回对应错误码
         * \remarks D3D11、GL4 与 GLES3 还会将 SRV/UAV 资源参数与计算着色器线程组大小回写到 shader
         */
        virtual TResult reflectShaderAllBindings(ShaderVariant *shader, ShaderConstantParams &constantParams, ShaderSamplerParams &samplerParams) = 0;

        /**
         * \brief 反射或更新着色器已有采样器参数项的绑定槽位索引
         * \param [in] shader : 目标着色器变体对象
         * \param [in,out] samplerParams : 待更新绑定索引的采样器参数集合（GLES3 会清空后按声明顺序重新填充匹配项）
         * \return 调用成功返回 T3D_OK；失败时返回对应错误码
         * \remarks Vulkan 后端的采样器绑定已在 reflectShaderAllBindings 中收集，本接口直接返回 T3D_OK
         */
        virtual TResult reflectSamplerBindings(ShaderVariant *shader, ShaderSamplerParams &samplerParams) = 0;

        /**
         * \brief 设置当前图元拓扑类型
         * \param [in] primitive : 图元类型枚举
         * \return 调用成功返回 T3D_OK
         * \remarks D3D11 立即下发至输入装配阶段；GL4、GLES3 与 Vulkan 缓存供后续绘制使用
         */
        virtual TResult setPrimitiveType(PrimitiveType primitive) = 0;

        /**
         * \brief 提交索引绘制调用
         * \param [in] indexCount : 待绘制的索引数量
         * \param [in] startIndex : 索引缓冲中的起始索引偏移
         * \param [in] baseVertex : 加到每个索引值上的基准顶点偏移
         * \return 调用成功返回 T3D_OK；GL4/GLES3 未绑定索引缓冲或 Vulkan 不在活跃 render pass 内时返回相应错误码
         * \remarks GLES3 在低于 3.2 且无相应扩展时会忽略 baseVertex 参数
         */
        virtual TResult render(uint32_t indexCount, uint32_t startIndex, uint32_t baseVertex) = 0;

        /**
         * \brief 提交非索引绘制调用
         * \param [in] vertexCount : 待绘制的顶点数量
         * \param [in] startVertex : 顶点缓冲中的起始顶点偏移
         * \return 调用成功返回 T3D_OK；Vulkan 不在活跃 render pass 内或管线创建失败时返回相应错误码
         */
        virtual TResult render(uint32_t vertexCount, uint32_t startVertex) = 0;

        /**
         * \brief 提交索引实例化绘制调用
         * \param [in] indexCount : 单个实例的索引数量
         * \param [in] instanceCount : 绘制实例数量（D3D11 在为 0 时直接返回 T3D_OK）
         * \param [in] startIndex : 索引缓冲中的起始索引偏移
         * \param [in] baseVertex : 加到每个索引值上的基准顶点偏移，可为负值
         * \param [in] startInstance : 起始实例编号；非 0 时需 getCapabilities().supportsBaseInstance
         * \return 调用成功返回 T3D_OK；startInstance 非 0 且后端不支持（如 GLES3 或未开启 supportsBaseInstance 的 GL4）时返回 T3D_ERR_NOT_IMPLEMENT；GL4/GLES3 未绑定索引缓冲或 Vulkan 不在活跃 render pass 内时返回相应错误码
         */
        virtual TResult renderIndexedInstanced(uint32_t indexCount, uint32_t instanceCount,
            uint32_t startIndex, int32_t baseVertex, uint32_t startInstance) = 0;

        /**
         * \brief 提交非索引实例化绘制调用
         * \param [in] vertexCount : 单个实例的顶点数量
         * \param [in] instanceCount : 绘制实例数量（D3D11 在为 0 时直接返回 T3D_OK）
         * \param [in] startVertex : 顶点缓冲中的起始顶点偏移
         * \param [in] startInstance : 起始实例编号；非 0 时需 getCapabilities().supportsBaseInstance
         * \return 调用成功返回 T3D_OK；startInstance 非 0 且后端不支持时返回 T3D_ERR_NOT_IMPLEMENT；Vulkan 不在活跃 render pass 内或管线创建失败时返回相应错误码
         */
        virtual TResult renderInstanced(uint32_t vertexCount, uint32_t instanceCount,
            uint32_t startVertex, uint32_t startInstance) = 0;

        /**
         * \brief 按 GPU 缓冲中的间接参数执行索引间接绘制
         * \param [in] argsBuffer : 间接参数缓冲，须带 kGPUIndirectArgs 标志，内容布局为 DrawIndexedIndirectArgs（至少 20 字节）
         * \param [in] argsOffset : 参数在缓冲中的字节偏移，须为 4 的倍数
         * \return 调用成功返回 T3D_OK；不支持间接绘制时（如 Vulkan 或 GL4/GLES3 未开启 supportsIndirectDraw）返回 T3D_ERR_NOT_IMPLEMENT；参数空或越界返回对应错误码
         */
        virtual TResult renderIndexedIndirect(RenderBuffer *argsBuffer, size_t argsOffset = 0) = 0;

        /**
         * \brief 按 GPU 缓冲中的间接参数执行非索引间接绘制
         * \param [in] argsBuffer : 间接参数缓冲，须带 kGPUIndirectArgs 标志，内容布局为 DrawIndirectArgs（至少 16 字节）
         * \param [in] argsOffset : 参数在缓冲中的字节偏移，须为 4 的倍数
         * \return 调用成功返回 T3D_OK；不支持间接绘制时（如 Vulkan 或 GL4/GLES3 未开启 supportsIndirectDraw）返回 T3D_ERR_NOT_IMPLEMENT；参数空或越界返回对应错误码
         */
        virtual TResult renderIndirect(RenderBuffer *argsBuffer, size_t argsOffset = 0) = 0;

        /**
         * \brief 重置当前上下文的渲染目标、管线状态及资源绑定缓存
         * \return 调用成功返回 T3D_OK
         * \remarks D3D11 会从备份状态恢复各阶段绑定并清空当前目标与谓词（不改变 mBlendConstant）；GL4 与 GLES3 会清空程序、VAO、FBO 及各阶段绑定表；Vulkan 会清空当前渲染目标、当前管线及状态描述符缓存
         */
        virtual TResult reset() = 0;

        /**
         * \brief 图像块传输：RenderTarget 到 RenderTarget
         * \param [in] src : 源渲染目标
         * \param [in] dst : 目标渲染目标
         * \param [in] srcOffset : 源区域偏移
         * \param [in] size : 传输区域尺寸，为 Vector3::ZERO 时表示按整张所选 mip 区域处理（源与目标尺寸不同时自动线性缩放）
         * \param [in] dstOffset : 目标区域偏移
         * \param [in] srcSubresource : 源子资源范围（mipLevel 与数组/Cube 面范围）；默认态且 src 为纹理型 RenderTarget 时沿用其 attachment 0 所选子资源
         * \param [in] dstSubresource : 目标子资源范围（mipLevel 与数组/Cube 面范围）；默认态且 dst 为纹理型 RenderTarget 时沿用其 attachment 0 所选子资源
         * \return 调用成功返回 T3D_OK；参数无效或资源不兼容时返回对应错误码
         */
        virtual TResult blit(RenderTarget *src, RenderTarget *dst, const Vector3 &srcOffset = Vector3::ZERO, const Vector3 &size = Vector3::ZERO, const Vector3 dstOffset = Vector3::ZERO, const TextureSubresource &srcSubresource = TextureSubresource(), const TextureSubresource &dstSubresource = TextureSubresource()) = 0;

        /**
         * \brief 图像块传输：Texture 到 RenderTarget
         * \param [in] src : 源纹理（支持 2D / 2DArray / Cubemap / CubemapArray / RenderTexture）
         * \param [in] dst : 目标渲染目标
         * \param [in] srcOffset : 源区域偏移
         * \param [in] size : 传输区域尺寸，为 Vector3::ZERO 时表示按整张所选 mip 区域处理（源与目标尺寸不同时自动线性缩放）
         * \param [in] dstOffset : 目标区域偏移
         * \param [in] srcSubresource : 源子资源范围（mipLevel 与数组/Cube 面范围）
         * \param [in] dstSubresource : 目标子资源范围（mipLevel 与数组/Cube 面范围）；默认态且 dst 为纹理型 RenderTarget 时沿用其 attachment 0 所选子资源
         * \return 调用成功返回 T3D_OK；参数无效或资源不兼容时返回对应错误码
         */
        virtual TResult blit(Texture *src, RenderTarget *dst, const Vector3 &srcOffset = Vector3::ZERO, const Vector3 &size = Vector3::ZERO, const Vector3 dstOffset = Vector3::ZERO, const TextureSubresource &srcSubresource = TextureSubresource(), const TextureSubresource &dstSubresource = TextureSubresource()) = 0;

        /**
         * \brief 图像块传输：RenderTarget 到 Texture
         * \param [in] src : 源渲染目标
         * \param [in] dst : 目标纹理（带缩放或跨格式时须为 RenderTexture）
         * \param [in] srcOffset : 源区域偏移
         * \param [in] size : 传输区域尺寸，为 Vector3::ZERO 时表示按整张所选 mip 区域处理（源与目标尺寸不同时自动线性缩放）
         * \param [in] dstOffset : 目标区域偏移
         * \param [in] srcSubresource : 源子资源范围（mipLevel 与数组/Cube 面范围）；默认态且 src 为纹理型 RenderTarget 时沿用其 attachment 0 所选子资源
         * \param [in] dstSubresource : 目标子资源范围（mipLevel 与数组/Cube 面范围）
         * \return 调用成功返回 T3D_OK；参数无效或资源不兼容时返回对应错误码
         */
        virtual TResult blit(RenderTarget *src, Texture *dst, const Vector3 &srcOffset = Vector3::ZERO, const Vector3 &size = Vector3::ZERO, const Vector3 dstOffset = Vector3::ZERO, const TextureSubresource &srcSubresource = TextureSubresource(), const TextureSubresource &dstSubresource = TextureSubresource()) = 0;

        /**
         * \brief 图像块传输：Texture 到 Texture
         * \param [in] src : 源纹理（支持 2D / 2DArray / Cubemap / CubemapArray / RenderTexture）
         * \param [in] dst : 目标纹理（带缩放或跨格式时须为 RenderTexture）
         * \param [in] srcOffset : 源区域偏移
         * \param [in] size : 传输区域尺寸，为 Vector3::ZERO 时表示按整张所选 mip 区域处理（源与目标尺寸不同时自动线性缩放）
         * \param [in] dstOffset : 目标区域偏移
         * \param [in] srcSubresource : 源子资源范围（mipLevel 与数组/Cube 面范围；Cube 整张拷贝为全部 6 面，或用 TextureSubresource::slice 选单面）
         * \param [in] dstSubresource : 目标子资源范围（mipLevel 与数组/Cube 面范围）
         * \return 调用成功返回 T3D_OK；参数无效或资源不兼容时返回对应错误码
         */
        virtual TResult blit(Texture *src, Texture *dst, const Vector3 &srcOffset = Vector3::ZERO, const Vector3 &size = Vector3::ZERO, const Vector3 dstOffset = Vector3::ZERO, const TextureSubresource &srcSubresource = TextureSubresource(), const TextureSubresource &dstSubresource = TextureSubresource()) = 0;

        /**
         * \brief 在 GPU 侧按子资源与可选三维盒执行精确纹理拷贝（不缩放、不跨格式、不经渲染管线）
         * \param [in] src : 源像素缓冲（支持 1D / 2D / 2DArray / 3D / Cubemap / CubemapArray / RenderTexture / 深度 / 压缩纹理）
         * \param [in] dst : 目标像素缓冲（不能为 Usage::kImmutable，格式与采样数须与 src 一致）
         * \param [in] srcSubresource : 源子资源范围（mipLevel/mipCount 与 firstSlice/sliceCount；全 0 表示整张纹理）
         * \param [in] dstSubresource : 目标子资源范围（展开后的 mipCount 与 sliceCount 须分别与源一致）
         * \param [in] srcBox : 源子区域三维盒（全 0 表示所选子资源的完整尺寸；非全 0 时要求 mipCount == 1，压缩格式须块对齐）
         * \param [in] dstX : 目标 X 纹素偏移
         * \param [in] dstY : 目标 Y 纹素偏移
         * \param [in] dstZ : 目标 Z 纹素偏移（仅 3D 纹理有效）
         * \return 成功返回 T3D_OK；空指针返回 T3D_ERR_INVALID_POINTER；越界返回 T3D_ERR_OUT_OF_BOUND；非法或不兼容参数返回 T3D_ERR_INVALID_PARAM
         * \remarks D3D11 使用 CopyResource / CopySubresourceRegion；GL4 使用 glCopyImageSubData；
         *          Vulkan 使用 vkCmdCopyImage（禁止在活跃 render pass 内调用）；Metal 使用 MTLBlitCommandEncoder；
         *          GLES3 针对单采样非压缩 2D/Cube 使用 FBO glBlitFramebuffer（不支持 1D/3D/压缩）
         */
        virtual TResult copyTexture(PixelBuffer *src, PixelBuffer *dst,
            const TextureSubresource &srcSubresource = TextureSubresource(),
            const TextureSubresource &dstSubresource = TextureSubresource(),
            const TextureBox &srcBox = TextureBox(),
            uint32_t dstX = 0, uint32_t dstY = 0, uint32_t dstZ = 0) = 0;

        /**
         * \brief 在 GPU 侧将源线性缓冲的数据拷贝到目标线性缓冲
         * \param [in] src : 源线性缓冲（支持 VB/IB/CB/StructuredBuffer）
         * \param [in] dst : 目标线性缓冲（在 D3D11/GL4/GLES3 中不能为 Usage::kImmutable）
         * \param [in] srcOffset : 源缓冲起始字节偏移
         * \param [in] size : 拷贝字节数；为 0 时在 D3D11/GL4/GLES3 中表示从 srcOffset 到源缓冲末尾，在 Vulkan 中取源缓冲总大小
         * \param [in] dstOffset : 目标缓冲起始字节偏移
         * \return 调用成功返回 T3D_OK；D3D11、GL4 与 GLES3 在缓冲为空或非线性缓冲时返回 T3D_ERR_INVALID_POINTER，目标为不可变缓冲返回后端无效用法错误，同源重叠返回 T3D_ERR_INVALID_PARAM，越界返回 T3D_ERR_OUT_OF_BOUND
         */
        virtual TResult copyBuffer(RenderBuffer *src, RenderBuffer *dst, size_t srcOffset = 0, size_t size = 0, size_t dstOffset = 0) = 0;

        /**
         * \brief 基于 mip 0 在 GPU 上为像素缓冲逐级生成其余 mip 链
         * \param [in] buffer : 目标像素缓冲，须满足 RHICapabilities::checkGenerateMips 校验
         * \return 调用成功返回 T3D_OK；D3D11、GL4 与 Vulkan 在不满足 checkGenerateMips（或 Vulkan 处于活跃 render pass 内）时返回 T3D_ERR_INVALID_PARAM；GLES3 直接返回 T3D_ERR_GLES3_UNSUPPORTED_OPERATION
         */
        virtual TResult generateMips(PixelBuffer *buffer) = 0;

        /**
         * \brief 将 CPU 侧 Buffer 数据写入 GPU 线性渲染缓冲（VB / IB / CB / StructuredBuffer）
         * \param [in] renderBuffer : 目标 GPU 线性缓冲
         * \param [in] buffer : CPU 侧源数据（Data 与 DataSize）
         * \param [in] discardWholeBuffer : 为 true 时表示丢弃原有缓冲内容并重写（D3D11 使用 MAP_WRITE_DISCARD，GL4/GLES3 使用 glNamedBufferData/glBufferData）；为 false 时使用非丢弃写入（D3D11 使用 MAP_WRITE_NO_OVERWRITE，GL4/GLES3 使用 SubData）
         * \param [in] dstOffset : 目标缓冲起始字节偏移；discardWholeBuffer 为 true 时须为 0
         * \return 调用成功返回 T3D_OK；指针为空或 RHI 资源无效返回 T3D_ERR_INVALID_POINTER；越界返回 T3D_ERR_OUT_OF_BOUND；
         *         动态常量缓冲在 supportsConstantBufferNoOverwrite == false 时传 discardWholeBuffer == false 返回 T3D_ERR_NOT_IMPLEMENT；
         *         用途不匹配、缺少 kCPUWrite、目标为纹理、DataSize == 0 或 dstOffset 与 discardWholeBuffer 冲突返回 T3D_ERR_INVALID_PARAM
         * \remarks 本接口仅用于线性缓冲，更新纹理请使用 updateTexture()。所有后端入队前统一经 RHICapabilities::checkWriteBuffer 校验。
         *          D3D11 要求 Usage::kDynamic；GL4 / GLES3 / Vulkan / Metal 禁止写入 Usage::kImmutable；所有后端均要求具备 kCPUWrite
         */
        virtual TResult writeBuffer(RenderBuffer *renderBuffer, const Buffer &buffer, bool discardWholeBuffer = false, size_t dstOffset = 0) = 0;

        /**
         * \brief 从 CPU 更新纹理指定 mip / 数组切片的全部或子区域像素数据
         * \param [in] buffer : 目标像素缓冲（1D / 2D / 3D / Cubemap，不能为 Usage::kImmutable 或 MSAA 或深度格式）
         * \param [in] mipLevel : 目标 mip 层级
         * \param [in] arraySlice : 目标数组切片（Cubemap 为 cubeIndex * 6 + face，3D 纹理须为 0）
         * \param [in] box : 更新子区域（全 0 表示整层 mip）
         * \param [in] data : CPU 侧源像素数据指针
         * \param [in] rowPitch : 源数据行步距（字节）；0 表示按更新区域宽度紧凑排列
         * \param [in] depthPitch : 源数据 2D 切片步距（字节）；0 表示按 srcRowPitch * rowCount 紧凑排列
         * \return 调用成功返回 T3D_OK；参数非法或越界返回对应错误码
         * \remarks D3D11 中 Usage::kStatic 走 UpdateSubresource（支持子区域与任意 mip/slice），
         *          Usage::kDynamic 走 Map(WRITE_DISCARD) 并按硬件 RowPitch 逐行拷贝（仅支持整层 mip 0 / slice 0）。
         *          GL4/GLES3 走 glTexSubImage* / glCompressedTexSubImage*；Vulkan 走 staging 缓冲 + vkCmdCopyBufferToImage；Metal 走 replaceRegion
         */
        virtual TResult updateTexture(PixelBuffer *buffer, uint32_t mipLevel, uint32_t arraySlice,
            const TextureBox &box, const void *data, uint32_t rowPitch = 0, uint32_t depthPitch = 0) = 0;

        /**
         * \brief 发起线性缓冲（VB / IB / CB / StructuredBuffer）的 GPU 到 CPU 异步读回请求
         * \param [in] src : 源线性缓冲，创建时须包含 kCPURead 访问权限
         * \param [in] offset : 起始字节偏移
         * \param [in] size : 读回字节数；为 0 时表示从 offset 读到缓冲末尾
         * \return 调用成功返回有效的 ReadbackHandle；资源为空、缺少 kCPURead、资源非线性缓冲或后端不支持（如 Vulkan、或 GLES3 未开启 supportsReadback）时返回 ReadbackHandle::invalid()
         * \remarks 仅入队 GPU 到 staging 的拷贝命令，不在调用处阻塞或映射到 CPU；实际消费结果须配合 unmap()
         */
        virtual ReadbackHandle map(RenderBuffer *src, size_t offset, size_t size) = 0;

        /**
         * \brief 发起纹理像素缓冲的 GPU 到 CPU 异步读回请求
         * \param [in] src : 源像素缓冲，创建时须包含 kCPURead 访问权限
         * \param [in] region : 待读回的纹理子区域（指定 mip 级别、数组切片、三维偏移与尺寸，尺寸分量为 0 表示取到对应维度末尾）
         * \return 调用成功返回有效的 ReadbackHandle；资源为空、缺少 kCPURead、非纹理资源或后端不支持（如 Vulkan、或 GLES3 未开启 supportsReadback）时返回 ReadbackHandle::invalid()
         * \remarks D3D11 与 GL4 支持 1D/2D/3D/Cubemap 非深度格式纹理（压缩格式要求块对齐，MSAA 纹理先执行 Resolve）；GLES3 仅支持非深度格式二维纹理
         */
        virtual ReadbackHandle map(RenderBuffer *src, const ReadbackRegion &region) = 0;

        /**
         * \brief 同步等待并消费先前通过 map() 发起的 GPU 读回结果
         * \param [in] handle : 由 map() 返回的读回句柄
         * \param [out] dst : 输出缓冲区，内部会先释放旧内容并按紧凑布局重新分配填充；失败时也会释放 dst
         * \return 调用成功返回 T3D_OK；句柄无效或已消费返回 T3D_ERR_INVALID_PARAM；GPU 拷贝命令未执行（如未在帧渲染内触发）返回 T3D_ERR_FAIL；后端不支持读回（如 Vulkan 或 GLES3 未开启 supportsReadback）返回 T3D_ERR_NOT_IMPLEMENT
         * \remarks 调用会通过 syncRHIThread() 阻塞等待 RHI 线程完成拷贝与映射；map() 应在 beginRender/endRender 之间调用，unmap() 应在 endRender 之后调用
         */
        virtual TResult unmap(ReadbackHandle handle, Buffer &dst) = 0;

        /**
         * \brief 在命令流中开启一个调试事件分组
         * \param [in] name : 分组名称（GL4 与 GLES3 超过 255 字节会截断）
         * \return 调用成功返回 T3D_OK；基类默认空实现亦返回 T3D_OK
         * \remarks 后端未启用调试标注功能（或 Vulkan 不在帧录制期间）时为空操作并返回 T3D_OK；Vulkan 会在 endRender() 中自动补齐未闭合的分组
         */
        virtual TResult beginDebugGroup(const String &name) { return T3D_OK; }

        /**
         * \brief 结束最近一次通过 beginDebugGroup() 开启的调试分组
         * \return 调用成功返回 T3D_OK；基类默认空实现亦返回 T3D_OK
         * \remarks 后端未启用调试标注功能（或 Vulkan 不在帧录制期间、或分组深度为 0）时直接返回 T3D_OK
         */
        virtual TResult endDebugGroup() { return T3D_OK; }

        /**
         * \brief 在命令流中插入单个瞬时调试标记
         * \param [in] name : 标记名称（GL4 与 GLES3 超过 255 字节会截断）
         * \return 调用成功返回 T3D_OK；基类默认空实现亦返回 T3D_OK
         * \remarks 后端未启用调试标注功能（或 Vulkan 不在帧录制期间）时为空操作并返回 T3D_OK
         */
        virtual TResult setDebugMarker(const String &name) { return T3D_OK; }

        /**
         * \brief 将渲染资源的调试名称应用到底层 GPU 对象
         * \param [in] resource : 目标渲染资源，名称取自 resource->getDebugName()
         * \return 基类默认空实现返回 T3D_OK；D3D11、GL4、GLES3 与 Vulkan 后端在 resource 为 nullptr 时返回 T3D_ERR_INVALID_PARAM，其余情况（含未开启调试标注、缺少 RHI 资源或调试名为空）返回 T3D_OK
         * \remarks GL4 与 GLES3 后端不对查询对象设置对象标签
         */
        virtual TResult setDebugName(RenderResource *resource) { return T3D_OK; }

        /**
         * \brief 创建指定类型的 GPU 查询对象
         * \param [in] type : 查询类型，须满足后端能力集支持
         * \return 调用成功返回新建的 RHIQueryPtr；基类默认实现（在调试下断言）以及类型不受支持或底层创建失败时返回 nullptr
         */
        virtual RHIQueryPtr createQuery(QueryType type);

        /**
         * \brief 开始一次非时间戳类型的 GPU 查询区间
         * \param [in] query : 查询对象（须非空且不能为时间戳查询或处于已激活状态）
         * \return 调用成功返回 T3D_OK；query 为 nullptr、在帧外调用或状态/嵌套检查失败返回 T3D_ERR_INVALID_PARAM；基类默认实现在 query 非空时返回 T3D_ERR_NOT_IMPLEMENT
         * \remarks 所有后端均要求在 beginRender 与 endRender 之间调用，且不允许嵌套开启遮挡查询或管线统计查询；Vulkan 额外要求同一查询对象每帧最多发起一次
         */
        virtual TResult beginQuery(RHIQuery *query);

        /**
         * \brief 结束一次查询区间，或针对时间戳查询在当前命令位置写入时间戳
         * \param [in] query : 查询对象（须非空；非时间戳查询须与当前活跃查询匹配）
         * \return 调用成功返回 T3D_OK；query 为 nullptr、在帧外调用或状态/配对检查失败返回 T3D_ERR_INVALID_PARAM；基类默认实现在 query 非空时返回 T3D_ERR_NOT_IMPLEMENT
         * \remarks 所有后端均要求在 beginRender 与 endRender 之间调用，跨帧未闭合的活跃查询会在 endRender() 中自动收尾并发布 kInvalid；D3D11 对时间戳查询会自动开启帧级 Disjoint 查询并在 endRender() 中结束
         */
        virtual TResult endQuery(RHIQuery *query);

        /**
         * \brief 非阻塞读取最近一次已发布到查询对象上的结果
         * \param [in] query : 查询对象，传 nullptr 返回 QueryStatus::kInvalid
         * \param [out] result : 查询结果输出，仅在返回 QueryStatus::kReady 时有效
         * \return 查询当前状态；若 query 为 nullptr 返回 QueryStatus::kInvalid，否则转发 query->resolve(result)
         */
        virtual QueryStatus resolveQuery(RHIQuery *query, QueryResult &result);

        /**
         * \brief 设置条件渲染谓词（仅在二值遮挡查询存在通过样本时执行后续绘制）
         * \param [in] query : 二值遮挡查询（QueryType::kBinaryOcclusion，且须已完成 endQuery）；传 nullptr 表示取消条件渲染
         * \return 传 nullptr 时基类及 D3D11、GL4、GLES3、Vulkan 均返回 T3D_OK；基类及未重写的后端（GLES3、Vulkan）在 query 非空时触发 T3D_RHI_UNSUPPORTED 并返回 T3D_ERR_NOT_IMPLEMENT；D3D11 与 GL4 在 query 类型非 kBinaryOcclusion、仍处于激活态或尚未发起过时返回 T3D_ERR_INVALID_PARAM，有效时返回 T3D_OK
         * \remarks D3D11 使用 PredicateValue=FALSE 调用 SetPredication；GL4 会先结束上一段条件渲染再以 GL_QUERY_WAIT 开启新条件渲染
         */
        virtual TResult setPredication(RHIQuery *query);

        /**
         * \brief 获取底层原生图形上下文句柄
         * \return 基类默认以及 D3D11、Vulkan 返回 nullptr；GL4 返回保存的 HGLRC/GLXContext（其他平台为 nullptr）；GLES3 返回保存的 EGLContext
         */
        virtual void* getNativeContext() const { return nullptr; }

        /**
         * \brief 恢复主渲染原生上下文的当前线程绑定
         * \remarks 基类、D3D11 与 Vulkan 为空操作；GL4 在上下文与 DC/Display 非空时调用 wglMakeCurrent/glXMakeCurrent；GLES3 调用 eglMakeCurrent
         */
        virtual void restoreNativeContext() {}

        /**
         * \brief 开始一帧的渲染命令录制
         * \return 调用成功返回 T3D_OK
         * \remarks Vulkan 后端执行等待帧栅栏、重置描述符池、获取交换链图像、开始命令缓冲、解析同槽位上一轮查询及图像布局转换；D3D11、GL4 与 GLES3 后端为空操作并返回 T3D_OK
         */
        virtual TResult beginRender() = 0;

        /**
         * \brief 结束一帧的渲染命令录制与帧末处理
         * \return 调用成功返回 T3D_OK
         * \remarks D3D11 结束帧级时间戳 Disjoint 查询、轮询待决查询并刷新调试消息；GL4 与 GLES3 轮询待决查询；Vulkan 自动闭合未结束的调试分组、转换交换链图像为呈现布局、结束命令缓冲并提交队列
         */
        virtual TResult endRender() = 0;

        /**
         * \brief 开始一个渲染通道（Render Pass）
         * \return 调用成功返回 T3D_OK；Vulkan 创建 RenderPass 或 Framebuffer 失败时分别返回 T3D_ERR_VK_CREATE_RENDER_PASS 或 T3D_ERR_VK_CREATE_FRAMEBUFFER
         * \remarks Vulkan 后端根据当前渲染目标执行附件布局转换、获取或创建 RenderPass/Framebuffer、调用 vkCmdBeginRenderPass 并下发视口与裁剪矩形（当 mCurrentRenderTarget 为 nullptr 时直接返回 T3D_OK）；D3D11、GL4 与 GLES3 后端为空操作并返回 T3D_OK
         */
        virtual TResult beginPass() = 0;

        /**
         * \brief 结束当前渲染通道（Render Pass）
         * \return 调用成功返回 T3D_OK
         * \remarks Vulkan 后端在活跃 RenderPass 下调用 vkCmdEndRenderPass 并转换目标附件布局（未处于活跃 Pass 时直接返回 T3D_OK）；D3D11、GL4 与 GLES3 后端为空操作并返回 T3D_OK
         */
        virtual TResult endPass() = 0;

        /**
         * \brief 查询当前图形上下文是否已检测到设备丢失或上下文失效（线程安全、无锁快路径）
         * \return 已发生设备丢失返回 true，否则返回 false
         */
        bool isDeviceLost() const { return mDeviceLost.load(std::memory_order_acquire); }

        /**
         * \brief 获取首次触发设备丢失时的诊断信息快照（线程安全）
         * \return 未发生设备丢失时返回默认快照（reason == DeviceLostReason::kNone）
         */
        DeviceLostInfo getDeviceLostInfo() const;

        /**
         * \brief 主动检测底层 GPU 设备状态
         * \return 设备正常返回 T3D_OK；已发生或本次检测到设备丢失返回 T3D_ERR_RENDER_DEVICE_LOST
         * \remarks D3D11 覆写并调用线程安全的 ID3D11Device::GetDeviceRemovedReason()；
         *          GL4 在具备 glGetGraphicsResetStatus 入口、实际策略为 GL_LOSE_CONTEXT_ON_RESET
         *          且当前线程持有 GL 上下文时查询 glGetGraphicsResetStatus()；
         *          基类与其他后端返回已缓存的设备丢失状态
         */
        virtual TResult checkDeviceLost();

        /**
         * \brief 消费尚未分发给上层的设备丢失通知（仅在首次丢失后返回一次 true，供 Agent 在主线程安全点调用）
         * \param [out] outInfo : 返回 true 时写入设备丢失诊断快照；返回 false 时不修改
         * \return 存在待分发的设备丢失事件时返回 true，否则返回 false
         */
        bool consumePendingDeviceLost(DeviceLostInfo &outInfo);

        /**
         * \brief 消费自上次调用以来累积的资源创建失败事件
         * \param [out] outFailures : 接收被消费的失败事件列表
         * \return 存在至少一条事件时返回 true，否则返回 false
         */
        bool consumeResourceCreationFailures(TArray<ResourceCreationFailure> &outFailures);

        /// 返回累计上报的资源创建失败次数（线程安全）
        uint64_t getResourceCreationFailureCount() const
        {
            return mResourceCreationFailureCount.load(std::memory_order_acquire);
        }

    protected:
        /// 受保护构造函数，由派生后端上下文调用
        RHIContext();

        /**
         * \brief 记录并上报一次 GPU 设备丢失（线程安全，幂等保留首次根因）
         * \param [in] info : 后端填充的设备丢失诊断信息；若 info.reason 为 kNone 则自动归类为 kUnknown
         * \remarks 仅首次调用生效并打印错误日志、置位待分发标志；后续级联失败的重复上报将被忽略以保留第一现场根因
         */
        void reportDeviceLost(const DeviceLostInfo &info);

        /**
         * \brief 上报一次 RHI 资源（尤其异步 RHI 线程阶段）创建失败事件
         * \param [in] resource : 失败的 RHI 资源对象（非空时同时将其状态置为 kFailed）
         * \param [in] errorCode : 失败错误码
         * \param [in] name : 资源名称或调试名
         * \param [in] message : 失败原因描述
         * \remarks 线程安全，可由主线程或 RHI 线程调用
         */
        void reportResourceCreationFailure(RHIResource *resource, TResult errorCode,
            const String &name, const String &message);

    protected:
        /// 缓存的投影变换矩阵（D3D11 与 Vulkan 经 [0, 1] 深度转换，GL4 与 GLES3 在渲染到 FBO 时经 Y 轴翻转）
        Matrix4 mProjMatrix {false};
        /// 缓存的视图变换矩阵
        Matrix4 mViewMatrix {false};
        /// 缓存的投影×视图联合变换矩阵
        Matrix4 mProjViewMatrix {false};
        /// 当前缓存的投影矩阵是否已执行 Y 轴翻转（GL4 与 GLES3 渲染到 FBO 时为 true）
        bool mProjectionFlipped {false};
        /// 当前后端裁剪空间是否已统一到 [0, 1] 深度范围（D3D11 / Vulkan / Metal 原生为 true；GL4 / GLES3 开启 glClipControl ZERO_TO_ONE 时为 true）
        bool mClipDepthZeroToOne {false};
        /// 当前 Pass 是否处于 Reversed-Z 模式（近平面 = 1、远平面 = 0）
        bool mReversedZActive {false};
        /// 当前后端的能力集，默认初始化为全 false/0，由后端初始化阶段填充
        RHICapabilities mCapabilities {};
        /// 是否已快照硬件真实 supportsConstantBufferNoOverwrite 值（用于测试期向下禁用后恢复）
        bool mHardwareCBNoOverwriteCaptured {false};
        /// 硬件初始化探测到的 supportsConstantBufferNoOverwrite 真实值
        bool mHardwareCBNoOverwrite {false};
        /// 原子设备丢失标志，供主线程与 RHI 线程无锁快速查询
        std::atomic<bool> mDeviceLost {false};
        /// 保护 mDeviceLostInfo 与 mDeviceLostPendingDispatch 的互斥锁
        mutable std::mutex mDeviceLostMutex {};
        /// 首次触发设备丢失的诊断信息快照
        DeviceLostInfo mDeviceLostInfo {};
        /// 是否存在尚未由主线程 Agent 消费分发的设备丢失通知
        bool mDeviceLostPendingDispatch {false};
        /// 累计资源创建失败计数
        std::atomic<uint64_t> mResourceCreationFailureCount {0};
        /// 保护 mPendingCreationFailures 的互斥锁
        mutable std::mutex mCreationFailureMutex {};
        /// 尚未被主线程消费的资源创建失败事件列表
        TArray<ResourceCreationFailure> mPendingCreationFailures {};
    };

    /**
     * \brief 基于作用域的 RHI 调试分组守卫，构造时开启分组、析构时自动结束分组
     */
    class RHIDebugGroupScope : public Noncopyable
    {
    public:
        /**
         * \brief 构造函数，若 ctx 非空则调用 beginDebugGroup(name)
         * \param [in] ctx : RHI 渲染上下文指针，可为 nullptr（空指针时不执行操作）
         * \param [in] name : 调试分组名称
         */
        RHIDebugGroupScope(RHIContext *ctx, const String &name)
            : mContext(ctx)
        {
            if (mContext != nullptr)
            {
                mContext->beginDebugGroup(name);
            }
        }

        /**
         * \brief 析构函数，若构造时传入的 ctx 非空则调用 endDebugGroup()
         */
        ~RHIDebugGroupScope()
        {
            if (mContext != nullptr)
            {
                mContext->endDebugGroup();
            }
        }

    private:
        RHIContext *mContext {nullptr};
    };

    #define T3D_RHI_DEBUG_CONCAT_IMPL(a, b)     a##b
    #define T3D_RHI_DEBUG_CONCAT(a, b)          T3D_RHI_DEBUG_CONCAT_IMPL(a, b)

#if (T3D_ENABLE_RHI_DEBUG_ANNOTATION)
    /// 在当前作用域内构造 RHIDebugGroupScope 对象以自动开启并结束调试分组
    #define T3D_RHI_DEBUG_GROUP(ctx, name)      ::Tiny3D::RHIDebugGroupScope T3D_RHI_DEBUG_CONCAT(_t3dDebugGroup_, __LINE__)((ctx), (name))
    /// 调用 (ctx)->beginDebugGroup(name) 开启一个调试分组
    #define T3D_RHI_DEBUG_GROUP_BEGIN(ctx, name)    (ctx)->beginDebugGroup(name)
    /// 调用 (ctx)->endDebugGroup() 结束最近开启的调试分组
    #define T3D_RHI_DEBUG_GROUP_END(ctx)        (ctx)->endDebugGroup()
    /// 调用 (ctx)->setDebugMarker(name) 在命令流中插入调试标记
    #define T3D_RHI_DEBUG_MARKER(ctx, name)     (ctx)->setDebugMarker(name)
#else
    #define T3D_RHI_DEBUG_GROUP(ctx, name)
    #define T3D_RHI_DEBUG_GROUP_BEGIN(ctx, name)
    #define T3D_RHI_DEBUG_GROUP_END(ctx)
    #define T3D_RHI_DEBUG_MARKER(ctx, name)
#endif
}


#include "T3DRHIContext.inl"


#endif  /*__T3D_RHI_CONTEXT_H__*/
