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


#ifndef __T3D_FORWARD_RENDER_PIPELINE_H__
#define __T3D_FORWARD_RENDER_PIPELINE_H__


#include "T3DRenderPipeline.h"
#include "Render/T3DGPUProfiler.h"
#include "Render/T3DOcclusionCuller.h"
#include "Kernel/T3DConstant.h"
#include "Material/T3DPassInstance.h"
#include "Material/T3DShaderConstantParam.h"
#include "Material/T3DShaderVariantInstance.h"


namespace Tiny3D
{
    /**
     * \brief 前向渲染管线实现：为重要方向光生成阴影贴图，并按队列与材质执行 ForwardBase / ForwardAdd 绘制、动态合批、透明排序、天空盒及后处理
     */
    class T3D_ENGINE_API ForwardRenderPipeline : public RenderPipeline
    {
    public:
        /**
         * \brief 创建 ForwardRenderPipeline 实例
         * \return 新建对象的智能指针
         */
        static ForwardRenderPipelinePtr create();

        /**
         * \brief 创建 2048×2048、D24_UNORM_S8_UINT 格式的阴影 RenderTexture 与 RenderTarget，并配置比较采样器
         * \return 调用成功返回 T3D_OK；createRenderTexture 返回 nullptr 时返回 T3D_ERR_RENDER_CRATE_SHADOWMAP
         * \remarks 采样器配置为线性过滤、无 mipmap、Border 寻址、比较函数 LessEqual 且开启比较采样
         */
        TResult init() override;
        
        /**
         * \brief 清空本帧队列、光源与帧统计，收集启用相机和光源，并执行视锥剔除、光源分批及动态合批准备
         * \param [in] scene : 待渲染场景；为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \return 调用成功返回 T3D_OK；场景根 GameObject 为 nullptr 时同样直接返回 T3D_OK
         * \remarks 仅当相机 isEnabled 且所属 GameObject 为空或 isActiveInHierarchy 时才收入 mCameras；
         *          仅当相机 cullingMask 与根节点 cameraMask 按位与非零时才从根节点执行 frustumCulling。
         *          光源通过根节点 setupLights 统一收集一次，与相机列表及掩码无关，随后执行 buildLightBatches 与 setupBatch。
         *          在 T3D_EDITOR 宏下，会在检查根节点前将编辑器相机加入 mCameras 并对其编辑器对象执行 frustumCulling
         */
        TResult cull(Scene *scene) override;
        
        /**
         * \brief 遍历已收集相机，依次执行阴影贴图绘制与前向渲染绘制
         * \param [in] ctx : RHI 渲染上下文；开启 GPU 计时会在渲染循环前后调用 beginFrame 与 endFrame
         * \return 相机循环中最后一次写入的结果码；若某台相机的阴影或前向绘制失败，则跳过该相机后续步骤并继续下一台；无相机时返回 T3D_OK
         * \remarks 在 T3D_EDITOR 宏下，当编辑器相机处于线框着色模式时会跳过阴影贴图阶段
         */
        TResult render(RHIContext *ctx) override;

        /**
         * \brief 按相机、Technique 渲染队列号与材质将 Renderable 加入 mRenderQueue
         * \param [in] camera : 目标相机；首次出现时会在 mRenderQueue 中创建空队列映射
         * \param [in] renderable : 待入队的可渲染对象（调用前需保证非 nullptr）。动态合批开启时取共享材质，否则取实例材质
         * \return 调用成功返回 T3D_OK；材质或当前 Technique 为 nullptr 时不入队并仍返回 T3D_OK
         * \remarks 动态合批开启条件为本管线开关为 true，或 Agent 存在且 renderSettings.enableDynamicBatch 为 true
         */
        TResult addRenderable(Camera *camera, Renderable *renderable) override;

        /**
         * \brief 从所有相机队列中移除指定 Renderable，并删除因此变空的材质分组与队列映射
         * \param [in] renderable : 待移除的可渲染对象；为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \return 调用成功返回 T3D_OK；各队列中不存在该对象时同样返回 T3D_OK
         */
        TResult removeRenderable(Renderable *renderable) override;

        /**
         * \brief 按 UUID 将光源登记到 mLights 并追加到 mOrderedLights
         * \param [in] light : 待登记光源；为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \return 调用成功返回 T3D_OK；同一 UUID 已存在于 mLights 中时返回 T3D_ERR_DUPLICATED_ITEM
         * \remarks 当 mImportantDirLight 尚为空且该光源类型为方向光时，将其记录为阴影投射光源
         */
        TResult addLight(Light *light) override;

        /**
         * \brief 按 UUID 从 mLights 与 mOrderedLights 中移除光源
         * \param [in] light : 待移除光源；为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \return 调用成功返回 T3D_OK；mLights 中不存在该 UUID 时返回 T3D_ERR_NOT_FOUND
         */
        TResult removeLight(Light *light) override;

        /**
         * \brief 释放阴影 RenderTarget、全屏顶点缓冲与顶点声明、合批缓冲池及透明排序缓冲，并清理临时 RT 池
         */
        void destroy() override;

        /**
         * \brief 使用全屏三角形与材质的 ForwardBase Pass 将 src 纹理绘制到 dst
         * \param [in] ctx : RHI 上下文；为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \param [in] material : 绘制材质；为 nullptr、无当前 Technique、无 ForwardBase Pass 或无顶点着色器时返回 T3D_ERR_INVALID_PARAM
         * \param [in] src : 源纹理；为 nullptr 时返回 T3D_ERR_INVALID_PARAM。会将采样设为点过滤、无 mipmap、Clamp 寻址并绑定至 _MainTex
         * \param [in] dst : 输出颜色纹理；为 nullptr 时返回 T3D_ERR_INVALID_PARAM。创建 RenderTarget 失败时返回 T3D_ERR_INVALID_POINTER
         * \return 调用成功返回 T3D_OK；全屏顶点缓冲或顶点声明创建失败时返回 T3D_ERR_RES_LOAD_FAILED
         * \remarks 绑定 dst 后使用默认 Viewport 将颜色清为黑色，绘制 3 个顶点后执行 endPass 与 reset（不计入 FrameStats DrawCall）
         */
        TResult drawFullscreen(RHIContext *ctx, Material *material, RenderTexture *src, RenderTexture *dst);

        /**
         * \brief 设置 GPU 分段计时开关；开启且尚未创建分析器时惰性创建 GPUProfiler
         * \param [in] enabled : 为 true 时开启 GPU 分段计时，为 false 时关闭
         */
        void enableGPUProfiling(bool enabled) override;

        /// GPU 分段计时开启时返回分析器实例，否则返回 nullptr
        GPUProfiler *getGPUProfiler() const override;

        /// 设置是否开启遮挡剔除穿帮校验 Pass
        void enableOcclusionCullingValidation(bool enabled) override { mOcclusionValidationEnabled = enabled; }

        /// 返回遮挡剔除穿帮校验 Pass 开关状态
        bool isOcclusionCullingValidationEnabled() const override { return mOcclusionValidationEnabled; }

        /// 返回指定相机的遮挡剔除统计数据（未启用或暂无统计时返回 nullptr）
        const OcclusionStats *getOcclusionStats(Camera *camera) const { return mOcclusionCuller.getStats(camera); }

        /// 重置指定相机的周期性遮挡统计（保留累计校验帧数）
        void resetOcclusionPeriodicStats(Camera *camera) { mOcclusionCuller.resetPeriodicStats(camera); }

        /// 设置 PPLL OIT 每像素平均透明节点容量倍数（默认 3，变更后下次新建 OIT 资源生效）
        void setOITNodesPerPixel(uint32_t nodesPerPixel)
        {
            if (nodesPerPixel > 0 && nodesPerPixel != mOITNodesPerPixel)
            {
                mOITNodesPerPixel = nodesPerPixel;
                clearOITResourcePool();
            }
        }

        /// 返回 PPLL OIT 每像素平均透明节点容量倍数
        uint32_t getOITNodesPerPixel() const { return mOITNodesPerPixel; }

    protected:
        /**
         * \brief 作用域辅助类：构造时开启 RHI 调试分组与 GPU 计时段，析构时成对关闭
         */
        class Section
        {
        public:
            /**
             * \brief 开启 RHI 调试分组，并在 profiler 非空时启动同名 GPU 计时段
             * \param [in] ctx : RHI 上下文
             * \param [in] profiler : GPU 分段计时器；为 nullptr 时仅开启 RHI 调试分组
             * \param [in] name : 调试分组名称及 GPU 计时段名称
             */
            Section(RHIContext *ctx, GPUProfiler *profiler, const String &name);

            /// profiler 非空时结束当前 GPU 计时段，并关闭 RHI 调试分组
            ~Section();

            /// 禁止拷贝构造
            Section(const Section &) = delete;

            /// 禁止拷贝赋值
            Section &operator=(const Section &) = delete;

        private:
            RHIContext  *mContext {nullptr};
            GPUProfiler *mProfiler {nullptr};
        };

        /// GPU 分段计时开关开启时返回 mGPUProfiler，否则返回 nullptr
        GPUProfiler *activeProfiler() const { return mGPUProfilingEnabled ? mGPUProfiler.get() : nullptr; }

        /// 按 UUID 索引的光源映射表类型
        using Lights = TUnorderedMap<UUID, Light*, UUIDHash, UUIDEqual>;
        /// 可渲染对象指针列表类型
        using Renderables = TList<Renderable*>;
        /// 按材质分组的渲染列表类型
        using RenderGroup = TMap<Material*, Renderables>;
        /// 按渲染队列号排序的渲染分组映射类型
        using RenderQueue = TMap<uint32_t, RenderGroup>;
        /// 按相机索引的渲染队列映射类型
        using CameraRenderQueue = TMap<Camera*, RenderQueue>;
        /// 相机指针列表类型
        using Cameras = TList<Camera*>;
        
        /// 单个动态合批块允许的最大顶点数（合并后索引采用 uint16_t 存储）
        static constexpr uint32_t kMaxBatchVertices = 16384;
        /// 单个动态合批块允许的最大索引数
        static constexpr uint32_t kMaxBatchIndices = 49152;
        /// 当 mMaxNumOfVertexInMethForDynamicBatch 为 0 时，单个物体允许合批的最大顶点数
        static constexpr uint32_t kMaxBatchObjectVertices = 300;

        /**
         * \brief 为本帧不透明队列的符合条件物体构建动态合批顶点与索引缓冲
         * \return 调用成功返回 T3D_OK
         * \remarks 合批开关关闭时所有对象直接计入 unbatchedObjects。
         *          队列号大于等于 Transparent 或同材质不足 2 个对象的分组跳过合批并计入 unbatchedObjects。
         *          通过 canDynamicBatch 的对象按顶点声明哈希、步长及世界矩阵 3×3 行列式正负分桶，并按顶点/索引上限切块。
         *          块内顶点 POSITION 经世界矩阵变换，NORMAL/TANGENT/BINORMAL 经逆转置矩阵（零矩阵时回退为原 3×3 矩阵）变换并归一化，索引重基址后转为 uint16_t。
         *          动态 VB/IB 从复用池获取，若创建失败则整块退回 unbatched
         */
        TResult setupBatch();

        /**
         * \brief 判断指定 Renderable 是否满足 CPU 动态合批条件
         * \param [in] renderable : 待检查的可渲染对象；为 nullptr 时返回 false
         * \return 满足全部合批条件时返回 true，否则返回 false
         * \remarks 要求动态合批已开启；图元类型为 kTriangleList；属于 Geometry 且非 SkinnedGeometry；
         *          Mesh 与 SubMesh 有效、仅有一套顶点流及有效索引缓冲；顶点数在单个物体上限与 kMaxBatchVertices 内，索引数不超过 kMaxBatchIndices；
         *          所有顶点属性均位于 slot 0 且按顶点输入，无混合权重/索引语义，含 float3/float4 的 POSITION（semanticIndex 为 0），且存在的法线/切线/副法线亦为 float3/float4；
         *          具有 Transform3D 且世界矩阵 3×3 行列式绝对值大于 1e-6
         */
        bool canDynamicBatch(const Renderable *renderable) const;

        /**
         * \brief 提交同一相机、队列号与材质下的渲染组：存在合批结果时先绘制合批块，再逐个提交未合批对象
         * \param [in] ctx : RHI 上下文
         * \param [in] camera : 当前相机，与 queue、material 共同检索 mPreparedGroups
         * \param [in] queue : 渲染队列号
         * \param [in] material : 分组材质；存在合批块时会将物体矩阵置为单位矩阵并刷新顶点着色器常量缓冲
         * \param [in] renderables : 该材质对应的可渲染对象列表；无合批块时逐个调用 submitRenderable
         * \param [in] pass : 当前绘制 Pass 实例
         */
        void submitRenderGroup(RHIContext *ctx, Camera *camera, uint32_t queue,
            Material *material, const Renderables &renderables, PassInstance *pass);

        /**
         * \brief 将当前光空间 ProjView 矩阵写入材质常量 tiny3d_MatrixLightSpaceVP
         * \param [in] ctx : 提供 ProjView 矩阵的 RHI 上下文
         * \param [in] material : 目标材质
         * \return 调用成功返回 T3D_OK
         */
        TResult setupShadowPassMatrices(RHIContext *ctx, Material *material);
        
        /**
         * \brief 向材质写入视图、投影、光空间 VP 矩阵及投影与阴影贴图 Y 轴翻转参数
         * \param [in] ctx : 提供各类矩阵及 isProjectionFlipped 标记的 RHI 上下文
         * \param [in] material : 目标材质
         * \return 调用成功返回 T3D_OK
         * \remarks tiny3d_ProjectionParams.x 为前向投影翻转符号（翻转时 -1，否则 1），y 为 mShadowMapFlipped 符号，z 与 w 置 0
         */
        TResult setupForwardPassMatrices(RHIContext *ctx, Material *material);

        /**
         * \brief 将第 0 批光源常量（ForwardBase 用）写入目标材质
         * \param [in] ctx : 未使用
         * \param [in] material : 目标材质；为 nullptr 时返回 T3D_ERR_INVALID_POINTER
         * \return 调用成功返回 T3D_OK
         */
        TResult setupLights(RHIContext *ctx, Material *material);

        /**
         * \brief 将 mOrderedLights 划分为若干 LightBatch，每批最多包含 1 盏方向光、kMaxPointLights 盏点光与 kMaxSpotLights 盏聚光
         * \remarks 批次数至少为 1，取方向光数量、点光批数与聚光批数中的最大值。
         *          环境光仅写入第 0 批；mImportantDirLight 排在方向光序列最前；聚光方向取局部变换矩阵的 Z 列。
         *          划分完成后将第 0 批点光与聚光数组同步到成员变量缓存
         */
        void buildLightBatches();

        /**
         * \brief 将指定批次的环境光、方向光、点光与聚光常量写入材质
         * \param [in] material : 目标材质；为 nullptr 时返回 T3D_ERR_INVALID_POINTER
         * \param [in] batchIndex : 光源批次下标；当 mLightBatches 为空时会先调用 buildLightBatches，下标越界返回 T3D_ERR_OUT_OF_BOUND
         * \return 调用成功返回 T3D_OK
         */
        TResult applyLightBatch(Material *material, size_t batchIndex);

        /**
         * \brief 编辑器绘制模式下对光栅化及相关渲染状态的覆盖方式
         */
        enum class RasterizerOverride : uint32_t
        {
            /// 不做覆盖，使用渲染状态原本的光栅化、深度与混合配置
            kNone = 0,
            /// FillMode 覆盖为线框，SlopeScaledDepthBias 与 DepthBias 均置 0
            kWireframe,
            /// FillMode 覆盖为线框且 DepthBias 置 -1；同时覆盖深度状态（禁写、LessEqual）与混合状态（Zero+Zero 叠加黑线）
            kWireframeOverlay,
        };

        /**
         * \brief 根据渲染状态及可选覆盖模式向 RHI 上下文绑定混合、深度模板与光栅化状态
         * \param [in] ctx : RHI 上下文
         * \param [in] renderState : 源渲染状态；为 nullptr 时不修改任何状态并直接返回 T3D_OK
         * \param [in] rasterizerOverride : 线框覆盖模式，默认为 kNone
         * \return 调用成功返回 T3D_OK
         * \remarks 某类子状态指针为空时跳过该类绑定；kWireframeOverlay 模式会另行创建关闭深度写且 LessEqual 的深度状态以及 Zero+Zero 叠加黑线的混合状态
         */
        TResult setupRenderState(RHIContext *ctx, RenderState *renderState,
            RasterizerOverride rasterizerOverride = RasterizerOverride::kNone,
            const Material *material = nullptr);

        /**
         * \brief 为 ForwardAdd 多光源叠加 Pass 配置并绑定混合、深度模板与光栅化状态
         * \param [in] ctx : RHI 上下文
         * \param [in] renderState : Pass 或 Technique 提供的源渲染状态；为 nullptr 时基于默认描述初始化
         * \param [in] rasterizerOverride : 非 kNone 时将 FillMode 覆盖为线框，默认为 kNone
         * \return 调用成功返回 T3D_OK
         * \remarks 若混合未启用则强制设为 RGB 与 Alpha 均为 One+One 加法混合；强制关闭深度写入，并将 Less 深度比较改为 LessEqual
         */
        TResult setupForwardAddRenderState(RHIContext *ctx, RenderState *renderState,
            RasterizerOverride rasterizerOverride = RasterizerOverride::kNone,
            const Material *material = nullptr);

        /**
         * \brief 按分辨率分桶缓存的 PPLL OIT 显存资源（头指针纹理 + 带计数器节点缓冲）
         */
        struct OITSizeKey
        {
            uint32_t width {0};
            uint32_t height {0};

            bool operator<(const OITSizeKey &rhs) const
            {
                return (width != rhs.width) ? (width < rhs.width) : (height < rhs.height);
            }
        };

        struct OITResources
        {
            RenderTexturePtr    heads {nullptr};
            StructuredBufferPtr nodes {nullptr};
            uint32_t            width {0};
            uint32_t            height {0};
            uint32_t            capacity {0};
            uint64_t            lastUsedFrame {0};
        };

        /**
         * \brief 按渲染队列顺序绘制指定相机的 ForwardBase 与 ForwardAdd，并在首个透明及以上队列前插入天空盒绘制
         * \param [in] ctx : RHI 上下文
         * \param [in] camera : 目标相机
         * \param [in] cameraWorldPos : 写入材质常量 tiny3d_CameraWorldPos 的相机世界坐标
         * \param [in] drawSkybox : 为 true 时在首个队列号大于等于 Transparent 的队列前绘制天空盒，若不存在透明队列则在全部队列结束后绘制
         * \param [in] skyboxMaterial : 传递给 renderSkybox 的天空盒材质
         * \param [in] rasterizerOverride : 传递给渲染状态绑定的覆盖方式
         * \param [in] activeOIT : 本相机本帧启用的 PPLL OIT 资源，nullptr 表示走常规排序透明
         * \param [in] oitHeadsCleared : true 表示头指针已在 beginPass() 前通过 clearUnorderedAccess 清零，否则需走 OITClear 全屏兜底
         * \return 调用成功返回 T3D_OK
         */
        TResult drawCameraQueue(RHIContext *ctx, Camera *camera, const Vector4 &cameraWorldPos,
            bool drawSkybox, Material *skyboxMaterial, RasterizerOverride rasterizerOverride,
            OITResources *activeOIT = nullptr, bool oitHeadsCleared = false);

        /**
         * \brief 绑定 Pass 各着色器阶段的着色器变体、常量缓冲、采样器与纹理资源
         * \param [in] ctx : RHI 上下文；为 nullptr 时 PassInstance::bind 返回 T3D_ERR_INVALID_PARAM
         * \param [in] material : 目标材质；为 nullptr 时 PassInstance::bind 返回 T3D_ERR_INVALID_PARAM
         * \param [in] pass : Pass 实例；为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \return 调用成功返回 T3D_OK；任一参数无效时返回 T3D_ERR_INVALID_PARAM
         */
        TResult setupShaders(RHIContext *ctx, Material *material, PassInstance *pass);

        /**
         * \brief 将 Renderable 的世界变换矩阵及其逆矩阵写入材质并刷新顶点着色器常量缓冲
         * \param [in] ctx : 用于更新非空顶点着色器常量缓冲的 RHI 上下文
         * \param [in] renderable : 可渲染对象，从中获取所属 GameObject 的 Transform3D
         * \param [in] material : 目标材质
         * \param [in] pass : 提供当前顶点着色器变体的 Pass 实例
         * \return 调用成功返回 T3D_OK；缺少 Transform3D 时跳过矩阵写入与常量缓冲刷新
         */
        TResult setupWorldMatrix(RHIContext *ctx, Renderable *renderable, Material *material, PassInstance *pass);

        /**
         * \brief 绑定单个对象的世界矩阵、图元类型、顶点声明及缓冲并提交绘制
         * \param [in] ctx : RHI 上下文
         * \param [in] renderable : 待提交的可渲染对象；存在索引缓冲时按索引绘制，否则按首个顶点缓冲顶点数绘制
         * \param [in] material : 目标材质
         * \param [in] pass : 当前绘制 Pass 实例
         * \remarks 每次绘制提交均会使 mFrameStats.totalDrawCalls 加 1
         */
        void submitRenderable(RHIContext *ctx, Renderable *renderable, Material *material, PassInstance *pass);

        /// 将每帧渲染队列中出现的唯一 Renderable 与 OC 候选者收集并上传至 G-13 环形常量缓冲
        void prepareFrameRingConstantBuffer(RHIContext *ctx);

        /// 执行 Pass 2（原地代理查询）、Pass 3（H 类按材质分组条件补画）、不写深度不透明补画及可选校验 Pass
        void flushOcclusionPasses(
            RHIContext *ctx,
            Camera *camera,
            const Vector4 &cameraWorldPos,
            RasterizerOverride rasterizerOverride,
            TArray<OcclusionBucketItem> &ocItems,
            const TMap<uint32_t, RenderGroup> &noDepthWriteGroups,
            TUnorderedSet<Material *> &preparedMaterials);

        /// 绑定单位矩阵常量（合批用），优先使用 G-13 环形 CB
        void bindIdentityWorldMatrix(RHIContext *ctx, Material *material, PassInstance *pass);

        /**
         * \brief 计算用于透明队列深度排序的 Renderable 世界空间中心位置
         * \param [in] renderable : 可渲染对象；为 nullptr 时返回 Vector3::ZERO
         * \return 优先取 getRenderBound，否则取所属 GameObject 上的 Bound；对球、AABB、OBB 与胶囊体在存在 Transform3D 时以世界矩阵变换原始包围体中心，否则返回当前包围体中心；无可用包围体时回退为世界平移或 Vector3::ZERO
         */
        Vector3 computeRenderableWorldCenter(Renderable *renderable) const;

        /**
         * \brief 透明队列排序条目；按距离平方降序排列，相等时按入队顺序升序保序
         */
        struct TransparentSortItem
        {
            Renderable *renderable {nullptr};   ///< 待绘制的透明可渲染对象
            Material   *material   {nullptr};   ///< 对象使用的材质
            Real        distanceSq {REAL_ZERO}; ///< 对象世界中心到相机世界位置的距离平方
            uint32_t    order      {0};         ///< 入队流水号，用于距离相等时保持先后顺序
        };

        /**
         * \brief 使用材质的 ShadowCaster Pass 将指定相机队列中的投射体绘制到阴影贴图
         * \param [in] ctx : RHI 上下文
         * \param [in] camera : 提供阴影投射队列的相机
         * \return 调用成功返回 T3D_OK
         * \remarks 先绑定 mShadowMapRT 并清空深度为 1.0；若 mImportantDirLight 为空则 reset 后直接返回。
         *          有重要方向光时按距光源 15.0 构造正交光空间视角与投影矩阵，将深度重映射矩阵与 ProjView 之积存入 mLightSpaceMatrix，记录 mShadowMapFlipped，并提交带 ShadowCaster Pass 的材质，绘制次数计入 shadowDrawCalls
         */
        TResult renderShadowMap(RHIContext *ctx, Camera *camera);

        /**
         * \brief 对单台相机依次执行 PreRender 回调、清屏、前向队列与天空盒绘制、PostRender 回调、UI 绘制与后处理链
         * \param [in] ctx : RHI 上下文
         * \param [in] camera : 目标相机
         * \return 调用成功返回 T3D_OK
         * \remarks 先调用已启用的 CameraBehaviour::onPreRender，再绑定相机 src RenderTarget（为空时回退至最终 RenderTarget）。
         *          ClearFlags 为 kSkybox 但未解析到天空盒材质时退化为 kSolidColor；kSkybox/kSolidColor 清除颜色，非 kNothing 时清除深度与模板。
         *          在 T3D_EDITOR 宏下，编辑器相机线框模式关闭天空盒并使用 kWireframe，着色加线框模式会追加一遍 kWireframeOverlay 绘制。
         *          后处理仅在 src 颜色纹理与最终目标纹理不同时执行；若结果纹理仍不同于最终目标则执行 blit，并在 reset 后归还临时 RT
         */
        TResult renderForward(RHIContext *ctx, Camera *camera);

        /**
         * \brief 解析当前相机应使用的天空盒材质
         * \param [in] camera : 目标相机，可以为 nullptr
         * \return 若相机 GameObject 上存在已启用且材质非空的 Skybox 则返回其材质；否则若 mSceneSkybox 非空且已启用则返回其材质；均不满足时返回 nullptr
         */
        Material *resolveSkyboxMaterial(Camera *camera) const;

        /**
         * \brief 使用全屏三角形与天空盒材质的 ForwardBase Pass 绘制天空盒
         * \param [in] ctx : RHI 上下文
         * \param [in] camera : 提供相机世界位置的相机对象
         * \param [in] skyboxMaterial : 天空盒材质；为 nullptr、无当前 Technique、无 ForwardBase Pass 或无顶点着色器时直接返回 T3D_OK
         * \return 绘制成功或被跳过时返回 T3D_OK；全屏顶点缓冲或顶点声明创建失败时返回 T3D_ERR_RES_LOAD_FAILED
         * \remarks 会向材质写入 tiny3d_MatrixInvVP、tiny3d_CameraWorldPos 及 tiny3d_ProjectionParams，并将本次绘制计入 totalDrawCalls 与 forwardDrawCalls
         */
        TResult renderSkybox(RHIContext *ctx, Camera *camera, Material *skyboxMaterial);

        /**
         * \brief 调用相机所属 GameObject 上所有已激活且启用的 CameraBehaviour 回调
         * \param [in] ctx : 传递给回调的 RHI 上下文
         * \param [in] camera : 目标相机；为 nullptr 或所属 GameObject 为 nullptr 时直接返回
         * \param [in] preRender : 为 true 时调用 onPreRender，为 false 时调用 onPostRender
         */
        void invokeCameraBehaviours(RHIContext *ctx, Camera *camera, bool preRender);

        /**
         * \brief 按 effectOrder 顺序对相机上已激活且启用的 CameraEffectBehaviour 依次执行 onRenderImage
         * \param [in] ctx : RHI 上下文
         * \param [in] camera : 目标相机
         * \param [in] src : 场景前向绘制输出的颜色纹理
         * \return 效果链最终输出的纹理；src、camera 或所属 GameObject 为空，或无启用效果时直接返回 src；中间临时 RT 分配失败时中断链并返回当前最新纹理
         * \remarks 首个效果前会先经 resolveIfMultisampled 处理；每级输出创建同尺寸同格式的临时 RT，深度参数取自相机 src RenderTarget（无则传 nullptr）；非 src 的中间纹理在下一级结束后立即 releaseTempRT，最终输出纹理需由调用方负责归还
         */
        RenderTexture *runCameraPostprocessing(RHIContext *ctx, Camera *camera, RenderTexture *src);

        /**
         * \brief 若源纹理为多重采样或不具备 kGPUShaderResource 权限，则将其 blit 至非多重采样的临时 RT
         * \param [in] ctx : RHI 上下文；为 nullptr 时直接返回 src
         * \param [in] src : 源纹理；为 nullptr 时返回 nullptr
         * \return 采样数不超过 1 且允许着色器采样时直接返回 src；否则返回 blit 后的临时 RT；临时 RT 创建失败时回退返回 src
         */
        RenderTexture *resolveIfMultisampled(RHIContext *ctx, RenderTexture *src);

        /**
         * \brief 按宽、高与像素格式从临时 RT 池中获取纹理，池中无空闲项时新建
         * \param [in] width : 纹理宽度
         * \param [in] height : 纹理高度
         * \param [in] format : 像素格式
         * \return 成功借出的临时 RenderTexture 指针（已加入 mTempRTInUse）；createRenderTexture 失败时返回 nullptr
         * \remarks 新建纹理名称形如 `"__\@$TempRT_" + mTempRTSerial + "$\@__"`，mipmaps 与 MSAACount 均为 1、shaderReadable 为 true 且 CPU 访问模式为 kCPUNone
         */
        RenderTexture *acquireTempRT(uint32_t width, uint32_t height, PixelFormat format);

        /**
         * \brief 将临时 RenderTexture 从 mTempRTInUse 归还至对应尺寸与格式的空闲池桶
         * \param [in] rt : 待归还纹理指针；为 nullptr 或不在 mTempRTInUse 中时直接返回
         */
        void releaseTempRT(RenderTexture *rt);

        /**
         * \brief 通过 TextureManager 卸载 mTempRTInUse 与 mTempRTPool 中的所有非空纹理并清空容器
         */
        void clearTempRTPool();

        /**
         * \brief 惰性创建天空盒与全屏后处理共用的全屏三角形顶点缓冲
         * \return 已存在或创建成功时返回 T3D_OK；顶点缓冲创建失败时返回 T3D_ERR_RES_LOAD_FAILED
         * \remarks 顶点坐标为 (-1,-1,1)、(3,-1,1)、(-1,3,1)，存储于 VRAM、Usage 为 kImmutable 且 CPU 不可访问
         */
        TResult ensureFullscreenVB();

        /// 惰性编译 PPLL OIT 内置全屏 Clear/Resolve 着色器并创建对应顶点声明与状态对象
        bool ensureOITPipelineResources(RHIContext *ctx);

        /// 按 (width, height) 从分桶池中获取或新建 PPLL OIT 显存资源，失败返回 nullptr
        OITResources *acquireOITResources(uint32_t width, uint32_t height);

        /// 淘汰长时间未使用的 PPLL OIT 分辨率桶
        void pruneOITResourcePool();

        /// 仅清空分桶缓存的 PPLL OIT 显存资源（保留已编译的内置着色器与状态）
        void clearOITResourcePool();

        /// 彻底释放 PPLL OIT 显存资源、内置着色器与状态对象
        void clearOITResources();

        /// 检查相机当前帧透明队列 [3000, 4000) 是否包含至少一个可走 OITBuild Pass 的物体
        bool cameraHasOITBuildRenderables(Camera *camera) const;

        /// 解析渲染目标宽高与颜色/深度附件中的最大 MSAA 采样数（区分 E_RT_WINDOW 与 E_RT_TEXTURE）
        static bool resolveRenderTargetSizeAndMSAA(RenderTarget *rt,
            uint32_t &outWidth, uint32_t &outHeight, uint32_t &outMaxSamples);

        /// 判断混合因子是否属于双源混合或 BlendConstant 特殊因子
        static bool isSpecialBlendFactor(BlendFactor factor);

        /// 判断材质 ForwardBase Pass 的混合状态是否使用双源或 BlendConstant 特殊混合
        static bool materialUsesSpecialBlend(const Material *material);

        /// 判断材质是否可归入 PPLL OIT 子队列 B（具 OITBuild Pass 且未使用特殊混合因子）
        static bool materialSupportsOITBuild(const Material *material);

        /// 计算 Renderable 在相机视线方向上的投影区间 [outMin, outMax]（优先 AABB，无 Bound 时退回中心点）
        void computeRenderableViewDepthRange(Renderable *renderable,
            const Vector3 &camPos, const Vector3 &camForward, Real &outMin, Real &outMax) const;

        /// 按 Back-to-Front 距离排序并绘制一组透明渲染条目（含 BlendConstant 与多光源 ForwardAdd）
        void drawSortedTransparentItems(RHIContext *ctx, const Vector4 &cameraWorldPos,
            RasterizerOverride rasterizerOverride, TArray<TransparentSortItem> &items);
        
    protected:
        /**
         * \brief 单次 LightBatch 支持的点光源与聚光灯最大数量上限
         */
        enum LightParam : uint32_t
        {
            kMaxPointLights = 4, ///< 每批最大点光源数量
            kMaxSpotLights = 4,  ///< 每批最大聚光灯数量
        };

        /**
         * \brief 单次 ForwardBase 或 ForwardAdd 绘制携带的光源常量集合
         */
        struct LightBatch
        {
            ColorRGBA       ambientColor {0.0f, 0.0f, 0.0f, 0.0f};
            ColorRGBA       dirLightColor {0.0f, 0.0f, 0.0f, 0.0f};
            Vector4         dirLightDir {0.0f, 0.0f, 0.0f, 0.0f};
            uint32_t        pointLightCount {0};
            ColorArray      pointLightColor {kMaxPointLights, ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f)};
            Vector4Array    pointLightPos {kMaxPointLights, Vector4f::ZERO};
            Vector4Array    pointLightAttenuation {kMaxPointLights, Vector4f(1.0f, 0.0f, 0.0f, 0.0f)};
            uint32_t        spotLightCount {0};
            ColorArray      spotLightColor {kMaxSpotLights, ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f)};
            Vector4Array    spotLightPos {kMaxSpotLights, Vector4f::ZERO};
            Vector4Array    spotLightDir {kMaxSpotLights, Vector4f::ZERO};
            Vector4Array    spotLightAttenuation {kMaxSpotLights, Vector4f(1.0f, 0.0f, 0.0f, 0.0f)};
        };

        /// buildLightBatches 生成的光源批次数组，[0] 用于 ForwardBase，后续批次用于 ForwardAdd
        TArray<LightBatch> mLightBatches {};

        /// 按相机、渲染队列号与材质三级分组的渲染队列
        CameraRenderQueue mRenderQueue {};
        /// drawCameraQueue 复用的透明队列排序缓冲区，每帧 clear 而不缩容
        TArray<TransparentSortItem> mTransparentItems {};
        /// cull 阶段收集的相机列表，包含编辑器相机（T3D_EDITOR 下）与已启用且节点激活的场景相机
        Cameras mCameras {};
        /// cull 阶段按 UUID 索引登记的光源映射表
        Lights mLights {};
        /// 按 setupLights 遍历顺序记录的光源列表，供 buildLightBatches 划分批次
        TArray<Light *> mOrderedLights {};

        /// 最先登记的方向光，用于 renderShadowMap 生成阴影贴图
        DirectionalLight *mImportantDirLight {nullptr};

        /// 阴影贴图 RenderTarget（无颜色附件，深度为 2048×2048 的 D24_UNORM_S8_UINT）
        RenderTargetPtr mShadowMapRT {nullptr};
        
        /// renderShadowMap 计算的深度重映射矩阵与光空间 ProjView 之积，供前向 Pass 阴影采样使用
        Matrix4 mLightSpaceMatrix { false};

        /// 绘制阴影贴图时 RHI 投影是否发生 Y 轴翻转
        bool mShadowMapFlipped {false};
        /// 当前正在渲染的前向相机是否处于 Reversed-Z 模式（近 = 1，远 = 0）
        bool mActiveCameraReversedZ {false};

        /// cull 时从场景根 GameObject 获取的 Skybox 组件（resolveSkyboxMaterial 时再检查 isEnabled）
        Skybox *mSceneSkybox {nullptr};
        /// ensureFullscreenVB 创建的全屏三角形顶点缓冲，供天空盒与 drawFullscreen 共用
        VertexBufferPtr mSkyboxVB {nullptr};
        /// 天空盒绘制使用的顶点声明，与顶点着色器变体绑定并在变体变化时重建
        VertexDeclarationPtr mSkyboxVertexDecl {nullptr};
        /// 创建当前 mSkyboxVertexDecl 时对应的顶点着色器变体
        ShaderVariant *mSkyboxVertexDeclShader {nullptr};

        /// drawFullscreen 使用的顶点声明，与顶点着色器变体绑定并在变体变化时重建
        VertexDeclarationPtr mPostProcessVertexDecl {nullptr};
        /// 创建当前 mPostProcessVertexDecl 时对应的顶点着色器变体
        ShaderVariant *mPostProcessVertexDeclShader {nullptr};

        /**
         * \brief 临时 RT 复用池的分桶查找键（宽、高与像素格式）
         */
        struct TempRTKey
        {
            uint32_t    width {0};
            uint32_t    height {0};
            PixelFormat format {PixelFormat::E_PF_UNKNOWN};

            /// 依次比较宽度、高度与像素格式的整型值
            bool operator<(const TempRTKey &rhs) const
            {
                if (width != rhs.width)
                {
                    return width < rhs.width;
                }
                if (height != rhs.height)
                {
                    return height < rhs.height;
                }
                return static_cast<uint32_t>(format) < static_cast<uint32_t>(rhs.format);
            }
        };

        /// 按尺寸与格式分桶缓存的空闲临时 RenderTexture 池
        TMap<TempRTKey, TArray<RenderTexturePtr>> mTempRTPool;
        /// 当前已借出且尚未通过 releaseTempRT 归还的临时 RenderTexture 列表
        TArray<RenderTexturePtr>                  mTempRTInUse;
        /// 临时 RenderTexture 命名递增序号，用于避免在 TextureManager 中重名
        uint32_t                                  mTempRTSerial {0};

#if defined(T3D_EDITOR)
        /// cull 阶段记录的编辑器相机指针，供 render 时判断阴影跳过与线框覆盖模式
        Camera *mEditorCamera {nullptr};
        /// cull 阶段缓存的编辑器场景着色模式（SceneDrawMode 枚举值）
        uint32_t mEditorDrawMode {0};
#endif

        /// 同步缓存第 0 批的点光源颜色（rgb）与漫反射强度（alpha）
        ColorArray mPointLightColor {kMaxPointLights, ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f)};
        /// 同步缓存第 0 批的点光源世界位置（xyz）与镜面反射强度（w）
        Vector4Array mPointLightPos {kMaxPointLights, Vector4f::ZERO};
        /// 同步缓存第 0 批的点光源衰减参数（constant, linear, quadratic, 0）
        Vector4Array mPointLightAttenuation {kMaxPointLights, Vector4f(1.0f, 0.0f, 0.0f, 0.0f)};

        /// 同步缓存第 0 批的聚光灯颜色（rgb）与漫反射强度（alpha）
        ColorArray mSpotLightColor {kMaxSpotLights, ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f)};
        /// 同步缓存第 0 批的聚光灯世界位置（xyz）与镜面反射强度（w）
        Vector4Array mSpotLightPos {kMaxSpotLights, Vector4f::ZERO};
        /// 同步缓存第 0 批的聚光灯局部方向（xyz）与内切角半角余弦（w）
        Vector4Array mSpotLightDir {kMaxSpotLights, Vector4f::ZERO};
        /// 同步缓存第 0 批的聚光灯衰减参数（constant, linear, quadratic）与外切角半角余弦（w）
        Vector4Array mSpotLightAttenuation {kMaxSpotLights, Vector4f(1.0f, 0.0f, 0.0f, 0.0f)};

        /**
         * \brief 单个动态合批批次的绘制参数记录
         */
        struct DynamicBatchDrawItem
        {
            VertexDeclaration *vertexDecl {nullptr};
            VertexBufferPtr    vb         {nullptr};
            IndexBufferPtr     ib         {nullptr};
            uint32_t           stride     {0};
            uint32_t           indexCount {0};
        };

        /**
         * \brief 同一 (Camera, Queue, Material) 分组在 setupBatch 预处理后的结果
         */
        struct PreparedRenderGroup
        {
            TArray<DynamicBatchDrawItem> batches {};
            Renderables                  unbatched {};
        };

        /**
         * \brief mPreparedGroups 的分组查找键
         */
        struct PreparedGroupKey
        {
            Camera   *camera   {nullptr};
            uint32_t  queue    {0};
            Material *material {nullptr};

            /// 依次比较 camera 指针、渲染队列号与 material 指针
            bool operator<(const PreparedGroupKey &rhs) const
            {
                if (camera != rhs.camera)
                {
                    return camera < rhs.camera;
                }
                if (queue != rhs.queue)
                {
                    return queue < rhs.queue;
                }
                return material < rhs.material;
            }
        };

        /// setupBatch 为本帧生成的 (Camera, Queue, Material) 合批预处理结果表
        TMap<PreparedGroupKey, PreparedRenderGroup> mPreparedGroups {};
        /// 动态合批动态顶点缓冲复用池
        TArray<VertexBufferPtr> mBatchVBPool {};
        /// 动态合批 16 位动态索引缓冲复用池
        TArray<IndexBufferPtr>  mBatchIBPool {};
        /// 本帧 setupBatch 已分配使用的动态合批 VB/IB 池槽位计数
        size_t                  mBatchPoolUsedCount {0};
        /// setupBatch 在 CPU 侧合并顶点数据的临时缓冲区
        TArray<uint8_t>         mBatchCPUertices {};
        /// setupBatch 在 CPU 侧合并 16 位索引数据的临时缓冲区
        TArray<uint16_t>        mBatchCPUIndices {};

        /// GPU 分段计时器，首次通过 enableGPUProfiling(true) 开启时创建
        GPUProfilerPtr          mGPUProfiler {nullptr};
        /// GPU 分段计时是否处于开启状态
        bool                    mGPUProfilingEnabled {false};

        /// 三阶段硬件遮挡剔除器与 G-13 环形常量缓冲管理器
        OcclusionCuller         mOcclusionCuller {};
        /// 是否开启遮挡剔除穿帮校验 Pass
        bool                    mOcclusionValidationEnabled {false};

        /// 复用的临时容器，避免每帧与每次绘制的堆分配
        TArray<Renderable *>    mTmpUniqueRenderables {};
        TArray<Renderable *>    mTmpOcProxyCandidates {};
        TUnorderedSet<Renderable *> mTmpSeenRenderables {};
        TUnorderedSet<Renderable *> mTmpSeenOcCandidates {};
        ConstantBuffers         mTmpVSConstantBuffers {};
        ConstantBufferRanges    mTmpVSConstantBufferRanges {};

        /// 管线层冗余状态过滤缓存（在 Pass 起止 / OC 代理查询 / 天空盒 / reset 处失效）
        void invalidateRHIStateCache();
        void setCachedBlendState(RHIContext *ctx, BlendState *state);
        void setCachedBlendConstant(RHIContext *ctx, const ColorRGBA &color);
        void setCachedDepthStencilState(RHIContext *ctx, DepthStencilState *state);
        void setCachedRasterizerState(RHIContext *ctx, RasterizerState *state);
        void setCachedPrimitiveType(RHIContext *ctx, PrimitiveType primitive);
        void setCachedVertexDeclaration(RHIContext *ctx, VertexDeclaration *decl);
        void setCachedVertexBuffer(RHIContext *ctx, VertexBuffer *vb, uint32_t stride, uint32_t offset);

        BlendState             *mCachedBlendState {nullptr};
        ColorRGBA               mCachedBlendConstant {ColorRGBA::WHITE};
        bool                    mHasCachedBlendConstant {false};
        DepthStencilState      *mCachedDepthStencilState {nullptr};
        RasterizerState        *mCachedRasterizerState {nullptr};
        VertexDeclaration      *mCachedVertexDecl {nullptr};
        VertexBuffer           *mCachedVertexBuffer {nullptr};
        uint32_t                mCachedVertexStride {0};
        uint32_t                mCachedVertexOffset {0};
        PrimitiveType           mCachedPrimitiveType {PrimitiveType::kTriangleList};
        bool                    mHasCachedPrimitiveType {false};
        bool                    mHasCachedVertexDecl {false};
        bool                    mHasCachedVertexBuffer {false};

        /// PPLL OIT 常量与资源池
        static constexpr uint32_t kOITDefaultNodesPerPixel = 3;
        static constexpr uint32_t kOITNodeSize = 16;
        static constexpr uint32_t kOITHeadSlot = 1;
        static constexpr uint32_t kOITNodeSlot = 2;
        static constexpr uint64_t kOITIdleFramesBeforeEvict = 120;

        uint32_t                        mOITNodesPerPixel {kOITDefaultNodesPerPixel};
        uint32_t                        mOITResourceSerial {0};
        uint64_t                        mOITFrameCounter {0};
        TMap<OITSizeKey, OITResources>  mOITResourcePool {};
        bool                            mOITShadersAttempted {false};
        bool                            mOITShadersReady {false};
        ShaderVariantPtr                mOITFullscreenVS {nullptr};
        ShaderVariantPtr                mOITClearPS {nullptr};
        ShaderVariantPtr                mOITResolvePS {nullptr};
        ShaderVariantPtr                mOITResolveReversedZPS {nullptr};
        TArray<ShaderPtr>               mOITDummyShaders {};
        VertexDeclarationPtr            mOITFullscreenVertexDecl {nullptr};
        RasterizerStatePtr              mOITFullscreenRasterizer {nullptr};
        DepthStencilStatePtr            mOITNoDepthState {nullptr};
        BlendStatePtr                   mOITNoColorBlendState {nullptr};
        BlendStatePtr                   mOITResolveBlendState {nullptr};
        bool                            mOITCapFallbackLogged {false};
        bool                            mOITTargetFallbackLogged {false};
        bool                            mOITAllocFallbackLogged {false};
    };
}


#endif  /*__T3D_FORWARD_RENDER_PIPELINE_H__*/
