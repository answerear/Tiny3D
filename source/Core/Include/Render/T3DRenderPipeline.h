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


#ifndef __T3D_RENDER_PIPELINE_H__
#define __T3D_RENDER_PIPELINE_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"


namespace Tiny3D
{
    /**
     * \brief 渲染管线单例基类，定义资源初始化、场景剔除、队列与光源管理及绘制接口
     * \remarks 提供动态合批开关、单网格顶点上限配置与帧统计存储；本类 GPU 分段计时接口为默认空实现，具体管线流程由派生类 ForwardRenderPipeline 实现
     */
    class T3D_ENGINE_API RenderPipeline
        : public Object
        , public Singleton<RenderPipeline>
    {
    public:
        /**
         * \brief 整型常量：DEFAULT_GROUP 为 0，NONE_GROUP 与 DEFAULT_ORDER 为 0xFFFFFFFF
         */
        enum : uint32_t
        {
            DEFAULT_GROUP = 0,
            NONE_GROUP = 0xFFFFFFFF,
            DEFAULT_ORDER = 0xFFFFFFFF,
        };

        /**
         * \brief 初始化渲染管线及其内部资源
         * \return 调用成功返回 T3D_OK；资源创建失败时返回对应错误码
         * \remarks ForwardRenderPipeline 实现会创建 2048×2048、D24_UNORM_S8_UINT 格式的阴影 RenderTexture 与 RenderTarget，创建失败返回 T3D_ERR_RENDER_CRATE_SHADOWMAP
         */
        virtual TResult init() = 0;

        /**
         * \brief 清空本帧渲染数据，收集场景相机与光源，并对可见物体执行视锥剔除
         * \param [in] scene : 待渲染的场景指针；为 nullptr 时派生类实现返回 T3D_ERR_INVALID_PARAM
         * \return 调用成功返回 T3D_OK；场景根 GameObject 为空时同样返回 T3D_OK
         */
        virtual TResult cull(Scene *scene) = 0;

        /**
         * \brief 按已收集的相机列表依次执行渲染绘制
         * \param [in] ctx : RHI 渲染上下文
         * \return 相机绘制循环中最后一次写入的结果码；相机列表为空时返回 T3D_OK
         * \remarks ForwardRenderPipeline 中若某台相机的阴影或前向步骤返回失败，会跳过该相机剩余步骤并继续下一台相机
         */
        virtual TResult render(RHIContext *ctx) = 0;

        /**
         * \brief 按相机、渲染队列号与材质将可渲染对象加入绘制队列
         * \param [in] camera : 目标相机；该相机首次出现时建立对应空队列
         * \param [in] renderable : 待加入的可渲染对象
         * \return 调用成功返回 T3D_OK；材质或当前 Technique 为空时不入队并仍返回 T3D_OK
         */
        virtual TResult addRenderable(Camera *camera, Renderable *renderable) = 0;

        /**
         * \brief 从所有相机的渲染队列中移除指定可渲染对象，并清理因此变空的材质分组与队列
         * \param [in] renderable : 待移除的可渲染对象；为 nullptr 时派生类实现返回 T3D_ERR_INVALID_PARAM
         * \return 调用成功返回 T3D_OK；队列中不存在该对象时同样返回 T3D_OK
         */
        virtual TResult removeRenderable(Renderable *renderable) = 0;

        /**
         * \brief 按 UUID 登记光源并追加到有序光源列表
         * \param [in] light : 待登记的光源；为 nullptr 时派生类实现返回 T3D_ERR_INVALID_PARAM
         * \return 调用成功返回 T3D_OK；相同 UUID 已存在时返回 T3D_ERR_DUPLICATED_ITEM
         * \remarks ForwardRenderPipeline 会在尚无阴影方向光且该光源为方向光时将其选为阴影投射光源
         */
        virtual TResult addLight(Light *light) = 0;

        /**
         * \brief 按 UUID 从光源映射表与有序光源列表中移除光源
         * \param [in] light : 待移除的光源；为 nullptr 时派生类实现返回 T3D_ERR_INVALID_PARAM
         * \return 调用成功返回 T3D_OK；光源表中不存在该 UUID 时返回 T3D_ERR_NOT_FOUND
         */
        virtual TResult removeLight(Light *light) = 0;

        /**
         * \brief 释放渲染管线持有的渲染目标、合批缓存池及临时 RenderTexture 等内部资源
         */
        virtual void destroy() = 0;

        /// 设置是否开启 CPU 动态合批
        void enableDynamicBatch(bool enabled) { mDynamicBatchEnabled = enabled; }

        /// 返回当前管线的 CPU 动态合批开关状态
        bool isDynamicBatchEnabled() const { return mDynamicBatchEnabled; }

        /// 设置单个网格参与动态合批的顶点数上限
        void setMaxNumOfVertexInMethForDynamicBatch(uint32_t num) { mMaxNumOfVertexInMethForDynamicBatch = num; }

        /// 返回单个网格参与动态合批的顶点数上限
        uint32_t getMaxNumOfVertexInMethForDynamicBatch() const { return mMaxNumOfVertexInMethForDynamicBatch; }

        /**
         * \brief 单帧渲染调用与动态合批统计信息，每次 cull 时清零并在 setupBatch 与绘制提交时累加
         */
        struct FrameStats
        {
            uint32_t totalDrawCalls      {0}; ///< submitRenderable、动态合批批次与天空盒绘制的 DrawCall 总次数
            uint32_t shadowDrawCalls     {0}; ///< 阴影贴图 Pass 期间累计的 DrawCall 次数
            uint32_t forwardDrawCalls    {0}; ///< 前向绘制与天空盒期间累计的 DrawCall 次数
            uint32_t dynamicBatchCount   {0}; ///< setupBatch 成功生成的动态合批批次数量
            uint32_t batchedObjects      {0}; ///< 合并进动态合批批次的 Renderable 数量
            uint32_t batchedVertices     {0}; ///< 合并进动态合批批次的顶点总数
            uint32_t batchedIndices      {0}; ///< 合并进动态合批批次的索引总数
            uint32_t unbatchedObjects    {0}; ///< 未进入动态合批、保持独立提交的 Renderable 数量
        };

        /// 返回自最近一次 cull 清零以来的帧统计信息
        const FrameStats &getFrameStats() const { return mFrameStats; }

        /**
         * \brief 设置是否开启 GPU 分段计时
         * \param [in] enabled : 开关标志；基类默认实现忽略该参数
         */
        virtual void enableGPUProfiling(bool enabled) { (void)enabled; }

        /// 返回 GPU 分段计时器指针；基类默认实现固定返回 nullptr
        virtual GPUProfiler *getGPUProfiler() const { return nullptr; }

        /// 设置是否开启遮挡剔除穿帮校验 Pass（默认 false）
        virtual void enableOcclusionCullingValidation(bool enabled) { (void)enabled; }

        /// 返回遮挡剔除穿帮校验开关状态（基类默认返回 false）
        virtual bool isOcclusionCullingValidationEnabled() const { return false; }
        

    protected:
        bool mDynamicBatchEnabled {false};
        uint32_t mMaxNumOfVertexInMethForDynamicBatch {300};
        FrameStats mFrameStats {};
    };

    #define T3D_RENDER_PIPELINE     (RenderPipeline::getInstance()) 

    T3D_EXTERN_SINGLETON(RenderPipeline)
}


#endif  /*__T3D_RENDER_PIPELINE_H__*/
