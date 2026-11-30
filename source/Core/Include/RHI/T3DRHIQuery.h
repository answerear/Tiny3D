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


#ifndef __T3D_RHI_QUERY_H__
#define __T3D_RHI_QUERY_H__


#include "RHI/T3DRHIResource.h"
#include <atomic>


namespace Tiny3D
{
    /**
     * \brief GPU 查询类型，决定结果写进 QueryResult 的哪个字段
     */
    enum class QueryType : uint32_t
    {
        /// 通过深度或模板测试的样本数，写入 QueryResult::samplesPassed。GLES 的 supportsOcclusionQuery 为 false
        kOcclusion = 0,
        /// 是否有样本通过深度或模板测试，samplesPassed 为 0 或 1。RHIContext::setPredication 只接受这种查询
        kBinaryOcclusion,
        /// 由 endQuery 写入 QueryResult::timestamp，不能 markBegin。D3D11 把 tick 换成纳秒，Vulkan 用 tick 乘 timestampPeriod，GL 与 GLES 保存 GL_TIMESTAMP 计数器原值。计时被打断时状态为 kDisjoint
        kTimestamp,
        /// 填写 QueryResult::pipelineStatistics
        kPipelineStatistics,
    };

    /**
     * \brief 返回查询类型的日志名
     * \param [in] type : 查询类型
     * \return kOcclusion 返回 "Occlusion"，kBinaryOcclusion 返回 "BinaryOcclusion"，kTimestamp 返回 "Timestamp"，
     *         kPipelineStatistics 返回 "PipelineStatistics"。其它值返回 "Unknown"，不返回 nullptr
     */
    T3D_ENGINE_API const char *getQueryTypeName(QueryType type);

    /**
     * \brief RHIQuery::resolve 与后端 publish 使用的结果状态
     */
    enum class QueryStatus : uint32_t
    {
        /// 序号已经对上且结果可用。resolve 只有在这个状态下才把 mPublishedResult 写入输出参数
        kReady = 0,
        /// 已经 markEnd，但已发布序号还不是 mIssuedSerial。resolve 立即返回，不写输出参数。mPublishedStatus 的初值也是它
        kPending,
        /// 时间戳作废。D3D11 在 Disjoint 为真或 Frequency 为 0 时发布；GLES 在读到 GL_GPU_DISJOINT_EXT 后给尚未取回的时间戳标这个状态。resolve 不写输出参数
        kDisjoint,
        /// 还没有成功的 markEnd（mIssuedSerial 为 0）时 resolve 直接返回。D3D11 取结果失败或建不出 Disjoint 查询、Vulkan 取结果失败或 begin/end 跨帧作废时也会发布它
        kInvalid,
    };

    /**
     * \brief QueryType::kPipelineStatistics 的计数
     * \remarks D3D11 按 D3D11_QUERY_DATA_PIPELINE_STATISTICS 逐字段写入。
     *          GL 的写入顺序与 ARB_pipeline_statistics_query 的目标数组一致，
     *          hullShaderInvocations 来自 GL_TESS_CONTROL_SHADER_PATCHES_ARB，是外壳着色器的 patch 数。
     *          Vulkan 只写 inputVertices、inputPrimitives、vertexShaderInvocations、clippingInvocations、
     *          clippingPrimitives、pixelShaderInvocations 和 computeShaderInvocations，外壳、域、几何三个阶段保持 0。
     */
    struct PipelineStatistics
    {
        /// 输入装配提交的顶点数。D3D11 为 IAVertices，GL 为 GL_VERTICES_SUBMITTED_ARB
        uint64_t inputVertices {0};
        /// 输入装配提交的图元数。D3D11 为 IAPrimitives，GL 为 GL_PRIMITIVES_SUBMITTED_ARB
        uint64_t inputPrimitives {0};
        /// 顶点着色器调用次数。D3D11 为 VSInvocations
        uint64_t vertexShaderInvocations {0};
        /// 外壳着色器。D3D11 为 HSInvocations；GL 写入 GL_TESS_CONTROL_SHADER_PATCHES_ARB，是 patch 数。Vulkan 不写，保持 0
        uint64_t hullShaderInvocations {0};
        /// 域着色器调用次数。D3D11 为 DSInvocations。Vulkan 不写，保持 0
        uint64_t domainShaderInvocations {0};
        /// 几何着色器调用次数。D3D11 为 GSInvocations。Vulkan 不写，保持 0
        uint64_t geometryShaderInvocations {0};
        /// 几何着色器输出的图元数。D3D11 为 GSPrimitives。Vulkan 不写，保持 0
        uint64_t geometryShaderPrimitives {0};
        /// 送入裁剪的图元数。D3D11 为 CInvocations，GL 为 GL_CLIPPING_INPUT_PRIMITIVES_ARB
        uint64_t clippingInvocations {0};
        /// 裁剪后输出的图元数。D3D11 为 CPrimitives，GL 为 GL_CLIPPING_OUTPUT_PRIMITIVES_ARB
        uint64_t clippingPrimitives {0};
        /// 像素着色器调用次数。D3D11 为 PSInvocations，GL 为 GL_FRAGMENT_SHADER_INVOCATIONS_ARB
        uint64_t pixelShaderInvocations {0};
        /// 计算着色器调用次数。D3D11 为 CSInvocations，GL 为 GL_COMPUTE_SHADER_INVOCATIONS_ARB
        uint64_t computeShaderInvocations {0};
    };

    /**
     * \brief 一次查询发布出来的结果
     * \remarks publish 拷贝这份结果后会把 type 改成查询对象自己的类型。resolve 只在返回 kReady 时把它交给调用方
     */
    struct QueryResult
    {
        /// 查询类型。publish 会改写成 mQueryType
        QueryType           type {QueryType::kOcclusion};
        /// kOcclusion 为通过的样本数。kBinaryOcclusion 以及 GLES 的非时间戳查询为 0 或 1
        uint64_t            samplesPassed {0};
        /// kTimestamp 的时间戳。D3D11 为纳秒，Vulkan 为 tick 乘 timestampPeriod，GL 与 GLES 为计数器原值
        uint64_t            timestamp {0};
        /// kPipelineStatistics 的计数。Vulkan 不填外壳、域、几何阶段
        PipelineStatistics  pipelineStatistics {};
    };

    /**
     * \brief 可反复发起的 GPU 查询对象
     * \remarks 后端在发出对应的 GPU 命令之前调用 markBegin / markEnd，成功的 markEnd 分配 mIssuedSerial。
     *          publish 先写状态和结果，再以 memory_order_release 存储序号。
     *          resolve 以 memory_order_acquire 读取，序号与最近一次 mIssuedSerial 不一致时立刻返回 kPending，不等待 GPU。
     *          D3D11、GL 与 GLES 在 endRender 入队的命令里调用 publish。
     */
    class T3D_ENGINE_API RHIQuery : public RHIResource
    {
    public:
        /**
         * \brief 返回资源类型
         * \return ResourceType::kQuery
         */
        ResourceType getResourceType() const override { return ResourceType::kQuery; }

        /**
         * \brief 返回构造时保存的查询类型
         * \return mQueryType
         */
        QueryType getQueryType() const { return mQueryType; }

        /**
         * \brief 返回是否已经 markBegin 且还没有被非时间戳的 markEnd 清掉
         * \return mActive。时间戳查询的 markEnd 不修改它
         */
        bool isActive() const { return mActive; }

        /**
         * \brief 返回最近一次成功 markEnd 分配的序号
         * \return mIssuedSerial。0 表示还没有成功的 markEnd
         */
        uint32_t getIssuedSerial() const { return mIssuedSerial; }

        /**
         * \brief 把 mActive 设为 true
         * \param [in] tag : 失败时的错误日志标签
         * \return 类型是 kTimestamp，或 mActive 已经为 true 时打错误日志并返回 false，否则返回 true
         */
        bool markBegin(const char *tag);

        /**
         * \brief 结束一次发起并分配序号
         * \param [in] tag : 失败时的错误日志标签。时间戳查询不会用到
         * \param [out] serial : 成功时写入本次 mIssuedSerial。失败时不写
         * \return 非时间戳查询在 mActive 为 false 时打错误日志并返回 false，成功时先把 mActive 清掉。
         *         时间戳查询不检查也不修改 mActive。
         *         成功路径把 mIssuedSerial 加 1，结果为 0 时改成 1，写入 serial 并返回 true
         */
        bool markEnd(const char *tag, uint32_t &serial);

        /**
         * \brief 保存某次发起的状态和结果，并发布序号
         * \param [in] serial : 存入 mPublishedSerial 的序号。本函数不检查它是否递增，也不要求它等于 mIssuedSerial
         * \param [in] status : 原样写入 mPublishedStatus
         * \param [in] result : 拷贝到 mPublishedResult，然后把 type 改成 mQueryType。状态不是 kReady 时同样保存
         * \note 先写状态和结果，再 mPublishedSerial.store(serial, memory_order_release)。
         *       D3D11、GL 与 GLES 从 endRender 的命令里调用；RHI 线程在运行时，这次调用发生在 RHI 线程上
         */
        void publish(uint32_t serial, QueryStatus status, const QueryResult &result);

        /**
         * \brief 读取最近一次 markEnd 对应的发布结果，不等待 GPU
         * \param [out] result : 仅当返回 kReady 时赋值为 mPublishedResult。其它返回值不写它
         * \return mIssuedSerial 为 0 时返回 kInvalid。
         *         以 memory_order_acquire 读到的已发布序号与 mIssuedSerial 不同时返回 kPending。
         *         序号相同则返回 mPublishedStatus，并且只在该状态为 kReady 时写入 result
         * \note 实现假定后端只发布已经发起过的序号，并且调用 resolve 时不再并发 markEnd，因此序号相等后这份结果不会被另一次 publish 改掉
         */
        QueryStatus resolve(QueryResult &result) const;

    protected:
        /**
         * \brief 保存查询类型，并把已发布结果的 type 设成同一类型
         * \param [in] type : 查询类型，写入 mQueryType 和 mPublishedResult.type
         */
        explicit RHIQuery(QueryType type);

        /// 构造时写入的查询类型。publish 用它覆盖结果里的 type
        QueryType               mQueryType {QueryType::kOcclusion};
        /// markBegin 成功后为 true。非时间戳的 markEnd 成功后为 false。时间戳的 markEnd 不改它
        bool                    mActive {false};
        /// 最近一次成功 markEnd 的序号。0 表示还没有成功的 markEnd，回绕时也会跳过 0
        uint32_t                mIssuedSerial {0};
        /// publish 在写完状态和结果之后，用 memory_order_release 存储的序号
        std::atomic<uint32_t>   mPublishedSerial {0};
        /// publish 写入的状态。构造后为 kPending
        QueryStatus             mPublishedStatus {QueryStatus::kPending};
        /// publish 写入的结果，type 会被改成 mQueryType。构造时 type 已设为查询类型
        QueryResult             mPublishedResult {};
    };
}


#endif  /*__T3D_RHI_QUERY_H__*/
