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

#ifndef __T3D_OCCLUSION_CULLER_H__
#define __T3D_OCCLUSION_CULLER_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include "RHI/T3DRHIContext.h"
#include "RHI/T3DRHIQuery.h"


namespace Tiny3D
{
    class Camera;
    class Renderable;
    class Material;
    class GPUProfiler;

    /// 单物体上一帧（或最近就绪帧）的硬件遮挡可见性
    enum class OcclusionVisibility : uint8_t
    {
        kUnknown = 0,
        kVisible,
        kOccluded,
    };

    /// 三阶段遮挡剔除的物体分类
    enum class OcclusionClass : uint8_t
    {
        kDirectDraw = 0,     ///< 不参与 OC（透明、禁写深度、关开关或无有效包围盒），Pass 1 无条件直画
        kNearPlane,          ///< N：靠近近平面，Pass 1 无条件直画，不发代理查询
        kUnknownDraw,        ///< U：新入视锥或暂无可靠历史，Pass 1 直画，Pass 2 发代理查询
        kPrevVisibleDraw,    ///< V：上帧可见，Pass 1 直画，Pass 2 发代理查询
        kPrevOccluded,       ///< H：上帧被遮挡，Pass 1 跳过，Pass 2 发代理查询，Pass 3 条件补画
    };

    /// 遮挡剔除及穿帮校验统计（供管线及示例日志读取）
    struct T3D_ENGINE_API OcclusionStats
    {
        uint64_t totalOCObjects {0};
        uint64_t hClassObjects {0};
        uint64_t testedQueries {0};
        uint64_t visibleQueries {0};
        uint64_t pendingQueries {0};

        uint64_t validationFrames {0};
        uint64_t validationBadFrames {0};
        uint64_t validationErrorSum {0};
        uint32_t validationErrorMax {0};
        uint64_t validationMinorHits {0};
        uint64_t validationWorstSamples {0};
        uint64_t validationTotalFrames {0};
        uint64_t validationTotalBadFrames {0};
    };

    /// 深度桶内的单个参与物体记录
    struct OcclusionBucketItem
    {
        Renderable     *renderable {nullptr};
        Material       *material {nullptr};
        uint32_t        queue {0};
        uint32_t        bucket {0};
        OcclusionClass  ocClass {OcclusionClass::kDirectDraw};
        RHIQuery       *query {nullptr};
        Real            distSq {0.0f};
        Vector3         aabbMin {Vector3::ZERO};
        Vector3         aabbMax {Vector3::ZERO};
        bool            hasValidBounds {false};
    };

    /**
     * \brief 三阶段硬件遮挡剔除器与 G-13 逐物体环形常量缓冲管理器
     * \remarks
     *   独立于具体渲染管线（前向/延迟均可复用）：
     *   - 维护跨帧帧号 mFrameIndex 与 (Camera*, Renderable*) 查询状态表，支持帧龄淘汰；
     *   - 管理 G-13 动态环形常量缓冲 ("Tiny3DPerDraw")，整帧仅上传一次并在各绘制阶段按偏移绑定；
     *   - 实现 Pass 1 分类与深度分桶（N/U/V/H）、Pass 2 原地代理立方体查询、以及校验 Query 管理。
     */
    class T3D_ENGINE_API OcclusionCuller
    {
    public:
        static constexpr uint32_t kDefaultQueryRing = 4;
        static constexpr uint32_t kRingBufferFrames = 4;
        static constexpr uint32_t kDefaultBucketCount = 12;
        static constexpr uint32_t kProxyBoxVertexCount = 36;
        static constexpr uint64_t kCheckSampleTolerance = 16;
        static constexpr uint64_t kMaxHistoryAge = 8;

        OcclusionCuller() = default;
        ~OcclusionCuller() { destroy(); }

        /// 初始化通用状态（当前具体 RHI 资源在首次使用时按 RHIContext 惰性创建）
        TResult init();

        /// 释放全部查询状态表、环形 CB 及代理渲染资源
        void destroy();

        /// 每帧渲染开始前递增全局帧号 mFrameIndex 并清理本帧映射表
        void beginFrame();

        /// 在视锥剔除命中使用时登记 (camera, renderable) 本帧可见（保证单帧多次调用幂等）
        void markFrustumVisible(Camera *camera, Renderable *renderable);

        /// 淘汰长时间未进入视锥的状态条目（按 lastFrustumVisibleFrame + kQueryRing * 2 < mFrameIndex）
        void pruneStaleStates();

        /**
         * \brief 为本帧构建并一次性上传 G-13 环形常量缓冲 ("Tiny3DPerDraw")
         * \param [in] ctx : 当前 RHI 上下文
         * \param [in] uniqueRenderables : 本帧所有可能绘制的唯一 Renderable 列表
         * \param [in] ocProxyCandidates : 可能需要发代理查询的唯一 Renderable 列表
         * \return 成功准备好环形 CB 且支持偏移绑定时返回 true，否则返回 false（调用方走回退路径）
         */
        bool prepareRingConstantBuffer(
            RHIContext *ctx,
            const TArray<Renderable *> &uniqueRenderables,
            const TArray<Renderable *> &ocProxyCandidates);

        bool isRingConstantBufferReady() const { return mRingCBReady && mRingCB != nullptr; }
        ConstantBuffer *getRingConstantBuffer() const { return mRingCB.get(); }

        /// 取得单位矩阵（合批用）在当前帧环形 CB 中的偏移范围
        bool getIdentityPerDrawRange(ConstantBufferRange &outRange) const;

        /// 取得指定 Renderable 的 Tiny3DPerDraw 偏移范围
        bool getPerDrawRange(Renderable *renderable, ConstantBufferRange &outRange) const;

        /// 取得指定 Renderable 代理盒的 Tiny3DPerDraw 偏移范围
        bool getProxyPerDrawRange(Renderable *renderable, ConstantBufferRange &outRange) const;

        /// 检测硬件是否支持二值遮挡查询与条件渲染（首次不支持时记录一次警告）
        bool isSupported(RHIContext *ctx);

        /**
         * \brief 开始某台相机的三阶段 OC：检测瞬移、非阻塞收取历史结果并准备代理资源
         * \return 相机已开启 OC 且硬件支持且代理资源就绪时返回 true
         */
        bool beginCamera(RHIContext *ctx, Camera *camera, bool validationEnabled);

        /// 按相机近裁剪距离与视场计算近平面安全距离阈值平方
        Real computeNearSafeThresholdSq(Camera *camera) const;

        /// 解析 Renderable 当前帧世界 AABB（支持 AABB / SPHERE / OBB / CAPSULE），无可用 Bound 时返回 false
        static bool resolveRenderableWorldAabb(Renderable *renderable, Vector3 &outMin, Vector3 &outMax);

        /// 解析 Renderable 当前帧世界 AABB 并执行分类（N / U / V / H / Direct）及到相机最近点距离平方
        bool classifyRenderable(
            Camera *camera,
            Renderable *renderable,
            const Vector3 &cameraPos,
            Real nearSafeSq,
            OcclusionClass &outClass,
            Real &outDistSq,
            Vector3 &outMin,
            Vector3 &outMax) const;

        /// 根据最近点距离平方映射到 [0, bucketCount - 1] 深度桶
        static uint32_t computeDepthBucket(Real distSq, Real minDistSq, Real maxDistSq, uint32_t bucketCount);

        /**
         * \brief Pass 2：在当前 RenderPass 内原地绘制代理立方体并发出二值遮挡查询（先 H 后 U/V）
         * \remarks 不切换 RenderTarget；调用后自动清除 predication 并恢复传入或默认状态前仅负责自身代理状态
         */
        void issueProxyQueries(
            RHIContext *ctx,
            Camera *camera,
            TArray<OcclusionBucketItem> &items,
            GPUProfiler *profiler);

        /// 开始校验 Pass（解除 predication、设置 kLess 只测不写深度、全槽位屏蔽颜色写入）
        bool beginValidationChecks(RHIContext *ctx);

        /// 为单个 H 类物体开启校验 Query（kOcclusion 或回退 kBinaryOcclusion）
        RHIQuery *beginObjectValidationQuery(RHIContext *ctx, Camera *camera, Renderable *renderable);

        /// 结束单个 H 类物体校验 Query
        void endObjectValidationQuery(RHIContext *ctx, Camera *camera, Renderable *renderable, RHIQuery *query);

        /// 结束校验 Pass
        void endValidationChecks(RHIContext *ctx);

        /// 记录本帧 Pass 3 统计（供外部查询）
        void recordCameraFrameStats(Camera *camera, uint32_t totalOCObjects, uint32_t hClassObjects);

        /// 获取指定相机的当前累计统计（nullptr 时返回空）
        const OcclusionStats *getStats(Camera *camera) const;

        /// 重置周期性统计区间（保留 validationTotalFrames / validationTotalBadFrames）
        void resetPeriodicStats(Camera *camera);

        uint64_t getFrameIndex() const { return mFrameIndex; }

    private:
        struct StateKey
        {
            Camera     *camera {nullptr};
            Renderable *renderable {nullptr};

            bool operator==(const StateKey &other) const
            {
                return camera == other.camera && renderable == other.renderable;
            }
        };

        struct StateKeyHash
        {
            size_t operator()(const StateKey &k) const noexcept
            {
                const size_t h1 = std::hash<const void *>{}(k.camera);
                const size_t h2 = std::hash<const void *>{}(k.renderable);
                return h1 ^ (h2 + 0x9e3779b97f4a7c15ULL + (h1 << 6) + (h1 >> 2));
            }
        };

        struct ObjectState
        {
            TArray<RHIQueryPtr> queries;
            TArray<uint64_t>    issuedFrame;
            TArray<RHIQueryPtr> checkQueries;
            TArray<uint64_t>    checkIssuedFrame;
            uint64_t            lastFrustumVisibleFrame {0};
            uint64_t            prevFrustumVisibleFrame {0};
            uint64_t            visibilityFrame {0};
            OcclusionVisibility visibility {OcclusionVisibility::kUnknown};
        };

        struct CameraState
        {
            Vector3        lastWorldPos {Vector3::ZERO};
            Vector3        lastForward {Vector3::UNIT_Z};
            uint64_t       lastFrame {0};
            bool           teleported {false};
            OcclusionStats stats {};
        };

        bool ensureProxyResources(RHIContext *ctx);
        static void packPerDrawMatrices(float *dst, const Matrix4 &objToWorld, const Matrix4 &worldToObj);
        static void packProxyMatrix(float *dst, const Vector3 &aabbMin, const Vector3 &aabbMax);

    private:
        uint64_t mFrameIndex {0};
        uint32_t mQueryRingSize {kDefaultQueryRing};

        TUnorderedMap<StateKey, ObjectState, StateKeyHash> mStates;
        TUnorderedMap<Camera *, CameraState> mCameraStates;

        // G-13 环形常量缓冲状态
        ConstantBufferPtr mRingCB {nullptr};
        TArray<uint8_t>   mRingStaging;
        uint32_t          mRingStride {256};
        uint32_t          mRingFrameSlots {0};
        uint32_t          mRingFrameBytes {0};
        uint32_t          mRingCurrentBaseOffset {0};
        bool              mRingCBReady {false};
        bool              mUseNoOverwriteCB {false};

        TUnorderedMap<Renderable *, uint32_t> mPerDrawSlotMap;
        TUnorderedMap<Renderable *, uint32_t> mProxySlotMap;

        // 代理几何与渲染资源
        ShaderPtr             mProxyDummyVS {nullptr};
        ShaderPtr             mProxyDummyPS {nullptr};
        ShaderVariantPtr      mProxyVS {nullptr};
        ShaderVariantPtr      mProxyPS {nullptr};
        VertexDeclarationPtr  mProxyVertexDecl {nullptr};
        VertexBufferPtr       mProxyCubeVB {nullptr};
        ConstantBufferPtr     mProxyPerFrameCB {nullptr};
        ConstantBufferPtr     mProxyFallbackPerDrawCB {nullptr};
        RasterizerStatePtr    mProxyRasterizer {nullptr};
        DepthStencilStatePtr  mProxyDepthState {nullptr};
        DepthStencilStatePtr  mProxyDepthStateReversedZ {nullptr};
        DepthStencilStatePtr  mCheckDepthState {nullptr};
        DepthStencilStatePtr  mCheckDepthStateReversedZ {nullptr};
        BlendStatePtr         mProxyBlendState {nullptr};
        bool                  mProxyResourcesAttempted {false};
        bool                  mProxyResourcesReady {false};

        bool                  mCapabilityChecked {false};
        bool                  mSupported {false};
        bool                  mUnsupportedLogged {false};
        bool                  mCheckCountsSamples {false};
    };
}


#endif  /*__T3D_OCCLUSION_CULLER_H__*/
