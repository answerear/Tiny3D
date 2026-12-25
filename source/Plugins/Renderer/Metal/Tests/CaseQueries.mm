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

#include "MetalRHIProbeApp.h"
#include "T3DMetalContext.h"
#include "T3DMetalError.h"
#include "T3DMetalPrerequisites.h"
#include "T3DMetalQuery.h"

#if !__has_feature(objc_arc)
#error "CaseQueries.mm must be compiled with ARC (-fobjc-arc)"
#endif

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>


namespace Tiny3D
{
    namespace
    {
        struct CheckCounter
        {
            uint32_t totalChecks  {0};
            uint32_t failedChecks {0};
        };

        bool CheckCond(CheckCounter &cc, bool cond, const char *msg)
        {
            cc.totalChecks++;
            if (!cond)
            {
                cc.failedChecks++;
                fprintf(stderr, "[queries FAIL] %s\n", msg);
                return false;
            }
            return true;
        }

        struct QueryVertex
        {
            float x, y, z;
        };

        struct alignas(16) QueryCB
        {
            float color[4];
            float params[4]; // x = workIterations (0 = simple, >0 = heavy loop)
        };

        static const char *kQueryVS = R"(
#include <metal_stdlib>
using namespace metal;

struct VSIn
{
    float3 position [[attribute(0)]];
};

struct VSOut
{
    float4 position [[position]];
};

vertex VSOut main0(VSIn in [[stage_in]])
{
    VSOut out;
    out.position = float4(in.position, 1.0);
    return out;
}
)";

        static const char *kQueryPS = R"(
#include <metal_stdlib>
using namespace metal;

struct QueryCB
{
    float4 color;
    float4 params;
};

struct VSOut
{
    float4 position [[position]];
};

fragment float4 main0(VSOut in [[stage_in]],
                      constant QueryCB &cb [[buffer(0)]])
{
    float4 c = cb.color;
    int iters = int(cb.params.x);
    if (iters > 0)
    {
        float acc = in.position.x * 0.001 + in.position.y * 0.001;
        for (int i = 0; i < iters; ++i)
        {
            acc = fma(sin(acc + float(i) * 0.013), cos(acc - float(i) * 0.017), acc * 0.999);
        }
        c.r = clamp(c.r + fract(abs(acc)) * 0.001, 0.0, 1.0);
    }
    return c;
}
)";

        QueryResult MakeSentinelResult()
        {
            QueryResult s {};
            s.type = QueryType::kPipelineStatistics;
            s.samplesPassed = 0xDEADBEEF12345678ull;
            s.timestamp = 0xCAFEBABE87654321ull;
            s.pipelineStatistics.inputVertices = 0x1122334455667788ull;
            return s;
        }

        bool IsSentinelIntact(const QueryResult &r)
        {
            const QueryResult s = MakeSentinelResult();
            return r.type == s.type
                && r.samplesPassed == s.samplesPassed
                && r.timestamp == s.timestamp
                && r.pipelineStatistics.inputVertices == s.pipelineStatistics.inputVertices;
        }

        QueryStatus PollQueryNonBlocking(RHIContext *ctx, RHIQuery *q, QueryResult &outResult, uint32_t timeoutMs)
        {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
            while (true)
            {
                const QueryStatus st = ctx->resolveQuery(q, outResult);
                if (st != QueryStatus::kPending)
                {
                    return st;
                }
                if (std::chrono::steady_clock::now() >= deadline)
                {
                    return QueryStatus::kPending;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }

        const char *GetStatusName(QueryStatus st)
        {
            switch (st)
            {
            case QueryStatus::kReady:    return "kReady";
            case QueryStatus::kPending:  return "kPending";
            case QueryStatus::kDisjoint: return "kDisjoint";
            case QueryStatus::kInvalid:  return "kInvalid";
            default:                     return "Unknown";
            }
        }

        class QueriesProbeCase : public IMetalProbeCase
        {
        public:
            const char *getName() const override { return "queries"; }
            bool isComplete() const override { return mPhase >= kTotalPhases; }
            double getTimeoutSeconds() const override { return 45.0; }

            TResult setup(RHIContext *ctx) override
            {
                mChecks = CheckCounter{};
                mPhase = 0;

                const RHICapabilities &caps = ctx->getCapabilities();
                const MetalDiagnostics diag = getMetalDiagnostics(ctx);

                printf("[queries] capabilities: supportsOcclusion=%d supportsBinaryOcclusion=%d "
                       "supportsTimestamp=%d supportsPipelineStats=%d supportsPredication=%d\n",
                    caps.supportsOcclusionQuery ? 1 : 0,
                    caps.supportsBinaryOcclusionQuery ? 1 : 0,
                    caps.supportsTimestampQuery ? 1 : 0,
                    caps.supportsPipelineStatisticsQuery ? 1 : 0,
                    caps.supportsPredication ? 1 : 0);
                printf("[queries] timestamp sampling points: stage=%d draw=%d blit=%d dispatch=%d activePath=%u\n",
                    diag.timestampSupportsStageBoundary ? 1 : 0,
                    diag.timestampSupportsDrawBoundary ? 1 : 0,
                    diag.timestampSupportsBlitBoundary ? 1 : 0,
                    diag.timestampSupportsDispatchBoundary ? 1 : 0,
                    diag.timestampActivePath);

                CheckCond(mChecks, caps.supportsOcclusionQuery,
                    "supportsOcclusionQuery must be true on macOS Metal");
                CheckCond(mChecks, caps.supportsBinaryOcclusionQuery,
                    "supportsBinaryOcclusionQuery must be true on macOS Metal");
                CheckCond(mChecks, !caps.supportsPipelineStatisticsQuery,
                    "supportsPipelineStatisticsQuery must be false on Metal");
                CheckCond(mChecks, !caps.supportsPredication,
                    "supportsPredication must be false on Metal");

                mSupportsTimestamp = caps.supportsTimestampQuery;

                // 校验未支持类型创建被拒 & Predication 契约
                RHIQueryPtr pipeStatsQ = ctx->createQuery(QueryType::kPipelineStatistics);
                CheckCond(mChecks, pipeStatsQ == nullptr,
                    "createQuery(kPipelineStatistics) must return nullptr");
                CheckCond(mChecks, ctx->setPredication(nullptr) == T3D_OK,
                    "setPredication(nullptr) must return T3D_OK");

                // 校验查询对象创建与 getNativeObject
                mOccVisible  = ctx->createQuery(QueryType::kOcclusion);
                mOccHidden   = ctx->createQuery(QueryType::kOcclusion);
                mOccZero     = ctx->createQuery(QueryType::kOcclusion);
                mOccMultiEnc = ctx->createQuery(QueryType::kOcclusion);
                mOccReuse    = ctx->createQuery(QueryType::kOcclusion);
                mOccUnclosed = ctx->createQuery(QueryType::kOcclusion);
                mOccAuxA     = ctx->createQuery(QueryType::kOcclusion);
                mOccAuxB     = ctx->createQuery(QueryType::kOcclusion);
                mOccNever    = ctx->createQuery(QueryType::kOcclusion);
                mOccGpuErr   = ctx->createQuery(QueryType::kOcclusion);
                mOccExhaust  = ctx->createQuery(QueryType::kOcclusion);

                mBinVisible  = ctx->createQuery(QueryType::kBinaryOcclusion);
                mBinHidden   = ctx->createQuery(QueryType::kBinaryOcclusion);
                mBinMultiEnc = ctx->createQuery(QueryType::kBinaryOcclusion);

                CheckCond(mChecks, mOccVisible != nullptr && mOccVisible->getNativeObject() != nullptr,
                    "createQuery(kOcclusion) must succeed with non-null native object");
                CheckCond(mChecks, mBinVisible != nullptr && mBinVisible->getNativeObject() != nullptr,
                    "createQuery(kBinaryOcclusion) must succeed with non-null native object");
                CheckCond(mChecks, mOccHidden != nullptr && mOccZero != nullptr && mOccMultiEnc != nullptr
                    && mOccReuse != nullptr && mOccUnclosed != nullptr && mOccAuxA != nullptr
                    && mOccAuxB != nullptr && mOccNever != nullptr && mOccGpuErr != nullptr
                    && mOccExhaust != nullptr && mBinHidden != nullptr && mBinMultiEnc != nullptr,
                    "all occlusion/binary occlusion queries must be created");

                // 二值遮挡不等于 Predication
                CheckCond(mChecks, ctx->setPredication(mBinVisible.get()) == T3D_ERR_NOT_IMPLEMENT,
                    "setPredication(binaryOcclusion) must return T3D_ERR_NOT_IMPLEMENT");

                if (mSupportsTimestamp)
                {
                    mTsBegin      = ctx->createQuery(QueryType::kTimestamp);
                    mTsEnd        = ctx->createQuery(QueryType::kTimestamp);
                    mTsErrorVal   = ctx->createQuery(QueryType::kTimestamp);
                    mTsDisjoint   = ctx->createQuery(QueryType::kTimestamp);
                    mTsLate       = ctx->createQuery(QueryType::kTimestamp);
                    mTsSlotTestA  = ctx->createQuery(QueryType::kTimestamp);
                    mTsSlotTestB  = ctx->createQuery(QueryType::kTimestamp);
                    CheckCond(mChecks, mTsBegin != nullptr && mTsBegin->getNativeObject() != nullptr
                        && mTsEnd != nullptr && mTsErrorVal != nullptr && mTsDisjoint != nullptr
                        && mTsLate != nullptr && mTsSlotTestA != nullptr && mTsSlotTestB != nullptr,
                        "createQuery(kTimestamp) must succeed on timestamp-capable device");
                }
                else
                {
                    RHIQueryPtr tsDenied = ctx->createQuery(QueryType::kTimestamp);
                    CheckCond(mChecks, tsDenied == nullptr,
                        "createQuery(kTimestamp) must return nullptr when supportsTimestampQuery is false");
                }

                // 校验空对象与未发起对象 resolveQuery 返回 kInvalid 且哨兵输出不变
                {
                    QueryResult sentinel = MakeSentinelResult();
                    CheckCond(mChecks, ctx->resolveQuery(nullptr, sentinel) == QueryStatus::kInvalid
                        && IsSentinelIntact(sentinel),
                        "resolveQuery(nullptr) must return kInvalid without modifying output");

                    sentinel = MakeSentinelResult();
                    CheckCond(mChecks, ctx->resolveQuery(mOccNever.get(), sentinel) == QueryStatus::kInvalid
                        && IsSentinelIntact(sentinel),
                        "resolveQuery(never-issued) must return kInvalid without modifying output");
                }

                // 校验帧外 beginQuery / endQuery 被拒
                CheckCond(mChecks, ctx->beginQuery(mOccAuxA.get()) == T3D_ERR_INVALID_PARAM,
                    "beginQuery outside frame must return T3D_ERR_INVALID_PARAM");
                CheckCond(mChecks, ctx->endQuery(mOccAuxA.get()) == T3D_ERR_INVALID_PARAM,
                    "endQuery outside frame must return T3D_ERR_INVALID_PARAM");
                if (mSupportsTimestamp)
                {
                    CheckCond(mChecks, ctx->endQuery(mTsBegin.get()) == T3D_ERR_INVALID_PARAM,
                        "timestamp endQuery outside frame must return T3D_ERR_INVALID_PARAM");
                }

                // 构建固定单采样深度渲染目标（256x256 RGBA8 + D24S8，sampleCount=1）
                {
                    mColorRT = T3D_TEXTURE_MGR.createRenderTexture(
                        "ProbeQueriesColorRT", kSceneW, kSceneH, PixelFormat::E_PF_R8G8B8A8,
                        1u, 1u, 0u, false, kCPURead);
                    if (mColorRT == nullptr)
                    {
                        fprintf(stderr, "[queries FAIL] failed to create 256x256 color RenderTexture\n");
                        return T3D_ERR_FAIL;
                    }

                    mDepthRT = T3D_TEXTURE_MGR.createRenderTexture(
                        "ProbeQueriesDepthRT", kSceneW, kSceneH, PixelFormat::E_PF_D24_UNORM_S8_UINT,
                        1u, 1u, 0u, false, kCPUNone);
                    if (mDepthRT == nullptr)
                    {
                        fprintf(stderr, "[queries FAIL] failed to create 256x256 depth RenderTexture\n");
                        return T3D_ERR_FAIL;
                    }

                    mOffscreenRT = RenderTarget::create(mColorRT, mDepthRT);
                }

                // 构建着色器、管线状态、顶点声明与常量缓冲
                if (!buildPipelineResources(ctx))
                {
                    return T3D_ERR_FAIL;
                }

                resetMetalDiagnostics(ctx);
                return T3D_OK;
            }

            TResult record(RHIContext *ctx) override
            {
                switch (mPhase)
                {
                case 0:
                    return recordPhase0_OcclusionAndTimestampCore(ctx);
                case 1:
                    return recordPhase1_ReuseMultiEncAndNegatives(ctx);
                case 2:
                    return recordPhase2_UnclosedRecoveryAndFaults(ctx);
                case 3:
                    return recordPhase3_StaleFilterAndDegradation(ctx);
                default:
                    return T3D_OK;
                }
            }

            TResult verify(RHIContext *ctx) override
            {
                switch (mPhase)
                {
                case 0:
                    verifyPhase0(ctx);
                    break;
                case 1:
                    verifyPhase1(ctx);
                    break;
                case 2:
                    verifyPhase2(ctx);
                    break;
                case 3:
                    verifyPhase3(ctx);
                    break;
                default:
                    break;
                }

                ++mPhase;

                if (mPhase >= kTotalPhases)
                {
                    const MetalDiagnostics diag = getMetalDiagnostics(ctx);
                    printf("[queries] summary: totalChecks=%u failedChecks=%u "
                           "occIssues=%llu binIssues=%llu tsIssues=%llu rejected=%llu "
                           "multiEncCont=%llu unclosedInv=%llu staleFiltered=%llu "
                           "pubReady=%llu pubInvalid=%llu pubDisjoint=%llu gpuFreqMHz=%.2f\n",
                        mChecks.totalChecks, mChecks.failedChecks,
                        static_cast<unsigned long long>(diag.queryOcclusionIssues),
                        static_cast<unsigned long long>(diag.queryBinaryOcclusionIssues),
                        static_cast<unsigned long long>(diag.queryTimestampIssues),
                        static_cast<unsigned long long>(diag.queryRejectedCalls),
                        static_cast<unsigned long long>(diag.queryOcclusionEncoderContinuations),
                        static_cast<unsigned long long>(diag.queryUnclosedInvalidations),
                        static_cast<unsigned long long>(diag.queryStaleFiltered),
                        static_cast<unsigned long long>(diag.queryPublishedReady),
                        static_cast<unsigned long long>(diag.queryPublishedInvalid),
                        static_cast<unsigned long long>(diag.queryPublishedDisjoint),
                        diag.timestampGpuFreqMHz);

                    CheckCond(mChecks, diag.queryOcclusionIssues > 0, "must execute >0 counting occlusion queries");
                    CheckCond(mChecks, diag.queryBinaryOcclusionIssues > 0, "must execute >0 binary occlusion queries");
                    CheckCond(mChecks, diag.queryRejectedCalls > 0, "must exercise negative rejection paths");
                    CheckCond(mChecks, diag.queryOcclusionEncoderContinuations >= 2,
                        "must exercise multi-encoder occlusion continuation");
                    CheckCond(mChecks, diag.queryUnclosedInvalidations >= 1,
                        "must exercise unclosed cross-frame invalidation");
                    if (mSupportsTimestamp)
                    {
                        CheckCond(mChecks, diag.queryTimestampIssues > 0,
                            "must execute >0 timestamp queries on timestamp-capable device");
                        CheckCond(mChecks, diag.queryStaleFiltered >= 1,
                            "must exercise stale serial filtering");
                    }

                    if (mChecks.failedChecks > 0)
                    {
                        fprintf(stderr, "[queries] FAILED with %u/%u failed checks\n",
                            mChecks.failedChecks, mChecks.totalChecks);
                        return T3D_ERR_FAIL;
                    }
                    printf("[queries] ALL %u CHECKS PASSED\n", mChecks.totalChecks);
                }

                return T3D_OK;
            }

            void cleanup() override
            {
                mOccVisible = nullptr;
                mOccHidden = nullptr;
                mOccZero = nullptr;
                mOccMultiEnc = nullptr;
                mOccReuse = nullptr;
                mOccUnclosed = nullptr;
                mOccAuxA = nullptr;
                mOccAuxB = nullptr;
                mOccNever = nullptr;
                mOccGpuErr = nullptr;
                mOccExhaust = nullptr;
                mBinVisible = nullptr;
                mBinHidden = nullptr;
                mBinMultiEnc = nullptr;
                mTsBegin = nullptr;
                mTsEnd = nullptr;
                mTsErrorVal = nullptr;
                mTsDisjoint = nullptr;
                mTsLate = nullptr;
                mTsSlotTestA = nullptr;
                mTsSlotTestB = nullptr;

                mOffscreenRT = nullptr;
                mColorRT = nullptr;
                mDepthRT = nullptr;
                mVS = nullptr;
                mPS = nullptr;
                mDecl = nullptr;
                mCB = nullptr;
                mBlend = nullptr;
                mRaster = nullptr;
                mDssWrite = nullptr;
                mDssTestOnly = nullptr;
                mVbOccluder = nullptr;
                mVbVisible64 = nullptr;
                mVbHidden64 = nullptr;
                mVbQuad32A = nullptr;
                mVbQuad32B = nullptr;
                mVbFullscreen = nullptr;
            }

        private:
            static constexpr uint32_t kSceneW = 256u;
            static constexpr uint32_t kSceneH = 256u;
            static constexpr uint32_t kTotalPhases = 4u;

            VertexBufferPtr makeQuadVB(float x0, float y0, float x1, float y1, float z)
            {
                // 像素坐标 [0..256] (左上为原点) 转 Metal NDC [-1..1] (Y 向上)
                const float ndcX0 = (x0 / static_cast<float>(kSceneW)) * 2.0f - 1.0f;
                const float ndcX1 = (x1 / static_cast<float>(kSceneW)) * 2.0f - 1.0f;
                const float ndcY0 = 1.0f - (y0 / static_cast<float>(kSceneH)) * 2.0f;
                const float ndcY1 = 1.0f - (y1 / static_cast<float>(kSceneH)) * 2.0f;

                const QueryVertex verts[6] =
                {
                    { ndcX0, ndcY0, z },
                    { ndcX1, ndcY0, z },
                    { ndcX1, ndcY1, z },
                    { ndcX0, ndcY0, z },
                    { ndcX1, ndcY1, z },
                    { ndcX0, ndcY1, z },
                };

                Buffer buf;
                buf.DataSize = sizeof(verts);
                buf.Data = T3D_POD_NEW_ARRAY(uint8_t, buf.DataSize);
                memcpy(buf.Data, verts, sizeof(verts));
                return T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
                    sizeof(QueryVertex), 6, buf, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
            }

            bool buildPipelineResources(RHIContext *ctx)
            {
                (void)ctx;
                ShaderKeyword vsKw;
                vsKw.addKeyword("");
                vsKw.generate();
                mVS = ShaderVariant::create(std::move(vsKw), kQueryVS, strlen(kQueryVS));
                mVS->setShaderStage(SHADER_STAGE::kVertex);
                mVS->setLanguage(SHADER_LANGUAGE::kMSL);
                if (T3D_FAILED(mVS->reflect()) || T3D_FAILED(mVS->compile()))
                {
                    fprintf(stderr, "[queries FAIL] compile vertex shader failed\n");
                    return false;
                }

                ShaderKeyword psKw;
                psKw.addKeyword("");
                psKw.generate();
                mPS = ShaderVariant::create(std::move(psKw), kQueryPS, strlen(kQueryPS));
                mPS->setShaderStage(SHADER_STAGE::kPixel);
                mPS->setLanguage(SHADER_LANGUAGE::kMSL);
                if (T3D_FAILED(mPS->reflect()) || T3D_FAILED(mPS->compile()))
                {
                    fprintf(stderr, "[queries FAIL] compile pixel shader failed\n");
                    return false;
                }

                VertexAttributes attrs;
                attrs.push_back(VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
                    VertexAttribute::Semantic::E_VAS_POSITION, 0));
                mDecl = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attrs, mVS.get());

                QueryCB initCB {};
                Buffer cbBuf;
                cbBuf.DataSize = sizeof(initCB);
                cbBuf.Data = T3D_POD_NEW_ARRAY(uint8_t, sizeof(initCB));
                memcpy(cbBuf.Data, &initCB, sizeof(initCB));
                mCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer(
                    "ProbeQueriesCB", 0u, cbBuf, MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);

                BlendDesc bd {};
                mBlend = T3D_RENDER_STATE_MGR.loadBlendState(bd);

                RasterizerDesc rd {};
                rd.CullMode = CullingMode::kNone;
                mRaster = T3D_RENDER_STATE_MGR.loadRasterizerState(rd);

                DepthStencilDesc dssW {};
                dssW.DepthTestEnable = true;
                dssW.DepthWriteEnable = true;
                dssW.DepthFunc = CompareFunction::kLessEqual;
                mDssWrite = T3D_RENDER_STATE_MGR.loadDepthStencilState(dssW);

                DepthStencilDesc dssT {};
                dssT.DepthTestEnable = true;
                dssT.DepthWriteEnable = false;
                dssT.DepthFunc = CompareFunction::kLessEqual;
                mDssTestOnly = T3D_RENDER_STATE_MGR.loadDepthStencilState(dssT);

                // 遮挡墙：覆盖右半屏 x=[128..256], y=[0..256], z=0.25
                mVbOccluder = makeQuadVB(128.0f, 0.0f, 256.0f, 256.0f, 0.25f);
                // 可见目标：左半屏开阔区 x=[32..96], y=[32..96] -> 精确 64x64 = 4096 像素, z=0.50
                mVbVisible64 = makeQuadVB(32.0f, 32.0f, 96.0f, 96.0f, 0.50f);
                // 完全遮挡目标：右半屏墙后 x=[160..224], y=[32..96] -> 64x64 全部在 z=0.25 墙后, z=0.75
                mVbHidden64 = makeQuadVB(160.0f, 32.0f, 224.0f, 96.0f, 0.75f);
                // 多 encoder 延续测试两块不重叠 32x32=1024 像素方块
                mVbQuad32A = makeQuadVB(16.0f, 144.0f, 48.0f, 176.0f, 0.50f);
                mVbQuad32B = makeQuadVB(64.0f, 144.0f, 96.0f, 176.0f, 0.50f);
                // 全屏矩形用于 GPU 时间戳重负载测试
                mVbFullscreen = makeQuadVB(0.0f, 0.0f, 256.0f, 256.0f, 0.10f);

                return mDecl != nullptr && mCB != nullptr && mBlend != nullptr
                    && mRaster != nullptr && mDssWrite != nullptr && mDssTestOnly != nullptr
                    && mVbOccluder != nullptr && mVbVisible64 != nullptr && mVbHidden64 != nullptr
                    && mVbQuad32A != nullptr && mVbQuad32B != nullptr && mVbFullscreen != nullptr;
            }

            void bindCommonDrawState(RHIContext *ctx, DepthStencilState *dss,
                float r, float g, float b, float workIters)
            {
                QueryCB cb {};
                cb.color[0] = r;
                cb.color[1] = g;
                cb.color[2] = b;
                cb.color[3] = 1.0f;
                cb.params[0] = workIters;

                Buffer data;
                data.DataSize = sizeof(cb);
                data.Data = reinterpret_cast<uint8_t *>(&cb);
                ctx->writeBuffer(mCB.get(), data, true, 0);

                ctx->setVertexShader(mVS.get());
                ctx->setPixelShader(mPS.get());
                ctx->setVertexDeclaration(mDecl.get());
                ctx->setBlendState(mBlend.get());
                ctx->setRasterizerState(mRaster.get());
                ctx->setDepthStencilState(dss);
                ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                ctx->setPSConstantBuffers(0, { mCB.get() });
            }

            void drawQuad(RHIContext *ctx, VertexBuffer *vb)
            {
                ctx->setVertexBuffers(0, { vb }, { sizeof(QueryVertex) }, { 0 });
                ctx->render(6, 0);
            }

            // Phase 0：固定单采样深度场景测可见/完全遮挡（Counting & Binary）、0-Draw、
            //          提交前 Pending 哨兵不变、跨帧复用首帧、时间戳正例与附件保留校验
            TResult recordPhase0_OcclusionAndTimestampCore(RHIContext *ctx)
            {
                ctx->setRenderTarget(mOffscreenRT.get());
                Viewport vp { 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f };
                ctx->setViewport(vp);
                ctx->clearColor(ColorRGBA(0.08f, 0.16f, 0.32f, 1.0f));
                ctx->clearDepth(1.0f);

                // 绘制不透明遮挡墙（写入 z=0.25）
                bindCommonDrawState(ctx, mDssWrite.get(), 0.25f, 0.25f, 0.25f, 0.0f);
                drawQuad(ctx, mVbOccluder.get());

                // 1. 可见 Counting 遮挡查询（64x64 = 4096 像素）
                CheckCond(mChecks, ctx->beginQuery(mOccVisible.get()) == T3D_OK,
                    "phase0: beginQuery(mOccVisible) must succeed");
                bindCommonDrawState(ctx, mDssTestOnly.get(), 0.0f, 1.0f, 0.0f, 0.0f);
                drawQuad(ctx, mVbVisible64.get());
                CheckCond(mChecks, ctx->endQuery(mOccVisible.get()) == T3D_OK,
                    "phase0: endQuery(mOccVisible) must succeed");

                // 刚 endQuery 完但尚未提交：必须返回 kPending 且哨兵输出不被改写
                {
                    QueryResult sentinel = MakeSentinelResult();
                    const QueryStatus st = ctx->resolveQuery(mOccVisible.get(), sentinel);
                    CheckCond(mChecks, st == QueryStatus::kPending && IsSentinelIntact(sentinel),
                        "phase0: resolveQuery before submit must return kPending and keep sentinel intact");
                }

                // 2. 完全遮挡 Counting 遮挡查询（墙后 64x64 -> 0 像素）
                CheckCond(mChecks, ctx->beginQuery(mOccHidden.get()) == T3D_OK,
                    "phase0: beginQuery(mOccHidden) must succeed");
                bindCommonDrawState(ctx, mDssTestOnly.get(), 1.0f, 0.0f, 0.0f, 0.0f);
                drawQuad(ctx, mVbHidden64.get());
                CheckCond(mChecks, ctx->endQuery(mOccHidden.get()) == T3D_OK,
                    "phase0: endQuery(mOccHidden) must succeed");

                // 3. 可见 Binary 遮挡查询（-> 1）
                CheckCond(mChecks, ctx->beginQuery(mBinVisible.get()) == T3D_OK,
                    "phase0: beginQuery(mBinVisible) must succeed");
                bindCommonDrawState(ctx, mDssTestOnly.get(), 0.0f, 0.8f, 0.2f, 0.0f);
                drawQuad(ctx, mVbVisible64.get());
                CheckCond(mChecks, ctx->endQuery(mBinVisible.get()) == T3D_OK,
                    "phase0: endQuery(mBinVisible) must succeed");

                // 4. 完全遮挡 Binary 遮挡查询（-> 0）
                CheckCond(mChecks, ctx->beginQuery(mBinHidden.get()) == T3D_OK,
                    "phase0: beginQuery(mBinHidden) must succeed");
                bindCommonDrawState(ctx, mDssTestOnly.get(), 0.8f, 0.0f, 0.2f, 0.0f);
                drawQuad(ctx, mVbHidden64.get());
                CheckCond(mChecks, ctx->endQuery(mBinHidden.get()) == T3D_OK,
                    "phase0: endQuery(mBinHidden) must succeed");

                // 5. 零绘制遮挡查询（无 Draw -> 0）
                ctx->endPass();
                CheckCond(mChecks, ctx->beginQuery(mOccZero.get()) == T3D_OK,
                    "phase0: beginQuery(mOccZero) outside active encoder must succeed");
                CheckCond(mChecks, ctx->endQuery(mOccZero.get()) == T3D_OK,
                    "phase0: endQuery(mOccZero) with zero draws must succeed");

                // 6. 跨帧复用首帧（serial=1，画 4096 像素；Phase 1 立即重用发 1024 像素）
                CheckCond(mChecks, ctx->beginQuery(mOccReuse.get()) == T3D_OK,
                    "phase0: beginQuery(mOccReuse) frame0 must succeed");
                bindCommonDrawState(ctx, mDssTestOnly.get(), 0.1f, 0.6f, 0.9f, 0.0f);
                drawQuad(ctx, mVbVisible64.get());
                CheckCond(mChecks, ctx->endQuery(mOccReuse.get()) == T3D_OK,
                    "phase0: endQuery(mOccReuse) frame0 must succeed");

                // 7. 时间戳正例：先画基准像素 (32, 32) 为纯蓝 (0,0,255)，
                //    再在 tsBegin / tsEnd 之间跑重负载绘制，验证正差并读回基准像素确认切分 Pass 保留了附件内容
                if (mSupportsTimestamp)
                {
                    // 画一块基准色块在 (16..48, 144..176) 为纯绿 (0,255,0) 用于验证切分 Pass 附件保留
                    bindCommonDrawState(ctx, mDssTestOnly.get(), 0.0f, 1.0f, 0.0f, 0.0f);
                    drawQuad(ctx, mVbQuad32A.get());

                    CheckCond(mChecks, ctx->endQuery(mTsBegin.get()) == T3D_OK,
                        "phase0: endQuery(mTsBegin) must succeed");
                    {
                        QueryResult sentinel = MakeSentinelResult();
                        const QueryStatus st = ctx->resolveQuery(mTsBegin.get(), sentinel);
                        CheckCond(mChecks, st == QueryStatus::kPending && IsSentinelIntact(sentinel),
                            "phase0: timestamp resolveQuery before submit must return kPending and preserve sentinel");
                    }

                    // 足够长的 GPU 负载：64 次全屏重计算循环（仅画在右半屏深度 z=0.10，不覆盖左侧基准色块区域）
                    bindCommonDrawState(ctx, mDssTestOnly.get(), 0.5f, 0.5f, 0.25f, 128.0f);
                    for (uint32_t i = 0; i < 48; ++i)
                    {
                        drawQuad(ctx, mVbOccluder.get());
                    }

                    CheckCond(mChecks, ctx->endQuery(mTsEnd.get()) == T3D_OK,
                        "phase0: endQuery(mTsEnd) must succeed");

                    // 读回左侧基准色块像素 (24, 160)，验证 StageBoundary 切分 Pass 完整保留了附件内容
                    ReadbackRegion reg {};
                    reg.offset = Vector3(24.0f, 160.0f, 0.0f);
                    reg.size = Vector3(4.0f, 4.0f, 0.0f);
                    mPreserveCheckHandle = ctx->map(mColorRT->getPixelBuffer(), reg);
                }

                // 清一次窗口避免空绘制警告
                ctx->resetRenderTarget();
                ctx->clearColor(ColorRGBA(0.05f, 0.10f, 0.18f, 1.0f));
                return T3D_OK;
            }

            void verifyPhase0(RHIContext *ctx)
            {
                QueryResult res {};
                QueryStatus st = PollQueryNonBlocking(ctx, mOccVisible.get(), res, 5000);
                printf("[queries] phase0 mOccVisible: serial=%u status=%s samples=%llu\n",
                    mOccVisible->getIssuedSerial(), GetStatusName(st),
                    static_cast<unsigned long long>(res.samplesPassed));
                CheckCond(mChecks, st == QueryStatus::kReady && res.type == QueryType::kOcclusion
                    && res.samplesPassed == 4096ull,
                    "phase0: mOccVisible must be kReady with 4096 samplesPassed");

                res = QueryResult{};
                st = PollQueryNonBlocking(ctx, mOccHidden.get(), res, 5000);
                printf("[queries] phase0 mOccHidden: serial=%u status=%s samples=%llu\n",
                    mOccHidden->getIssuedSerial(), GetStatusName(st),
                    static_cast<unsigned long long>(res.samplesPassed));
                CheckCond(mChecks, st == QueryStatus::kReady && res.type == QueryType::kOcclusion
                    && res.samplesPassed == 0ull,
                    "phase0: mOccHidden must be kReady with 0 samplesPassed");

                res = QueryResult{};
                st = PollQueryNonBlocking(ctx, mBinVisible.get(), res, 5000);
                printf("[queries] phase0 mBinVisible: serial=%u status=%s samples=%llu\n",
                    mBinVisible->getIssuedSerial(), GetStatusName(st),
                    static_cast<unsigned long long>(res.samplesPassed));
                CheckCond(mChecks, st == QueryStatus::kReady && res.type == QueryType::kBinaryOcclusion
                    && res.samplesPassed == 1ull,
                    "phase0: mBinVisible must be kReady with samplesPassed == 1");

                res = QueryResult{};
                st = PollQueryNonBlocking(ctx, mBinHidden.get(), res, 5000);
                printf("[queries] phase0 mBinHidden: serial=%u status=%s samples=%llu\n",
                    mBinHidden->getIssuedSerial(), GetStatusName(st),
                    static_cast<unsigned long long>(res.samplesPassed));
                CheckCond(mChecks, st == QueryStatus::kReady && res.type == QueryType::kBinaryOcclusion
                    && res.samplesPassed == 0ull,
                    "phase0: mBinHidden must be kReady with samplesPassed == 0");

                res = QueryResult{};
                st = PollQueryNonBlocking(ctx, mOccZero.get(), res, 5000);
                printf("[queries] phase0 mOccZero: serial=%u status=%s samples=%llu\n",
                    mOccZero->getIssuedSerial(), GetStatusName(st),
                    static_cast<unsigned long long>(res.samplesPassed));
                CheckCond(mChecks, st == QueryStatus::kReady && res.samplesPassed == 0ull,
                    "phase0: mOccZero (zero draws) must be kReady with 0 samplesPassed");

                if (mSupportsTimestamp)
                {
                    QueryResult ts0 {}, ts1 {};
                    const QueryStatus st0 = PollQueryNonBlocking(ctx, mTsBegin.get(), ts0, 5000);
                    const QueryStatus st1 = PollQueryNonBlocking(ctx, mTsEnd.get(), ts1, 5000);
                    const uint64_t diffNs = (st0 == QueryStatus::kReady && st1 == QueryStatus::kReady
                        && ts1.timestamp > ts0.timestamp) ? (ts1.timestamp - ts0.timestamp) : 0ull;
                    const double diffMs = static_cast<double>(diffNs) / 1000000.0;
                    const MetalDiagnostics diag = getMetalDiagnostics(ctx);

                    printf("[queries] phase0 timestamp: begin(serial=%u %s %llu ns) end(serial=%u %s %llu ns) "
                           "delta=%llu ns (%.4f ms, gpuFreq=%.2f MHz)\n",
                        mTsBegin->getIssuedSerial(), GetStatusName(st0), static_cast<unsigned long long>(ts0.timestamp),
                        mTsEnd->getIssuedSerial(), GetStatusName(st1), static_cast<unsigned long long>(ts1.timestamp),
                        static_cast<unsigned long long>(diffNs), diffMs, diag.timestampGpuFreqMHz);

                    CheckCond(mChecks, st0 == QueryStatus::kReady && ts0.type == QueryType::kTimestamp && ts0.timestamp > 0,
                        "phase0: mTsBegin must resolve kReady with >0 ns");
                    CheckCond(mChecks, st1 == QueryStatus::kReady && ts1.type == QueryType::kTimestamp && ts1.timestamp > 0,
                        "phase0: mTsEnd must resolve kReady with >0 ns");
                    CheckCond(mChecks, ts1.timestamp > ts0.timestamp && diffMs > 0.001 && diffMs < 5000.0,
                        "phase0: timestamp delta across heavy GPU work must be positive and plausible (0.001ms..5000ms)");

                    if (mPreserveCheckHandle.isValid())
                    {
                        Buffer px {};
                        const TResult unmapRet = ctx->unmap(mPreserveCheckHandle, px);
                        mPreserveCheckHandle = ReadbackHandle::invalid();
                        bool preserved = (unmapRet == T3D_OK && px.Data != nullptr && px.DataSize >= 4
                            && px.Data[0] == 0 && px.Data[1] == 255 && px.Data[2] == 0);
                        CheckCond(mChecks, preserved,
                            "phase0: attachment contents must be preserved across timestamp pass split");
                        if (px.Data != nullptr)
                        {
                            T3D_POD_DELETE_ARRAY(px.Data);
                        }
                    }
                }
            }

            // Phase 1：跨帧复用（不等 Phase 0 消费 mOccReuse 直接重发 serial=2）、
            //          跨多 Encoder 延续（Counting 求和 + Binary 取或）、非法配对/嵌套负例、
            //          未闭合跨帧作废
            TResult recordPhase1_ReuseMultiEncAndNegatives(RHIContext *ctx)
            {
                ctx->setRenderTarget(mOffscreenRT.get());
                Viewport vp { 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f };
                ctx->setViewport(vp);
                ctx->clearColor(ColorRGBA(0.08f, 0.16f, 0.32f, 1.0f));
                ctx->clearDepth(1.0f);

                // 遮挡墙
                bindCommonDrawState(ctx, mDssWrite.get(), 0.25f, 0.25f, 0.25f, 0.0f);
                drawQuad(ctx, mVbOccluder.get());

                // 1. 跨帧重用 mOccReuse：此时 serial 从 1 -> 2，画 32x32=1024 像素
                CheckCond(mChecks, ctx->beginQuery(mOccReuse.get()) == T3D_OK,
                    "phase1: beginQuery(mOccReuse) frame1 must succeed");
                bindCommonDrawState(ctx, mDssTestOnly.get(), 0.2f, 0.9f, 0.5f, 0.0f);
                drawQuad(ctx, mVbQuad32A.get());
                CheckCond(mChecks, ctx->endQuery(mOccReuse.get()) == T3D_OK,
                    "phase1: endQuery(mOccReuse) frame1 must succeed");
                {
                    QueryResult sentinel = MakeSentinelResult();
                    const QueryStatus st = ctx->resolveQuery(mOccReuse.get(), sentinel);
                    CheckCond(mChecks, st == QueryStatus::kPending && IsSentinelIntact(sentinel),
                        "phase1: reused query before submit must return kPending and not leak previous frame result");
                }

                // 2. 跨 Encoder 延续 Counting：第 1 段画 32x32=1024，endPass 重建 encoder，第 2 段画 32x32=1024 -> 合计 2048
                CheckCond(mChecks, ctx->beginQuery(mOccMultiEnc.get()) == T3D_OK,
                    "phase1: beginQuery(mOccMultiEnc) must succeed");
                bindCommonDrawState(ctx, mDssTestOnly.get(), 0.9f, 0.9f, 0.1f, 0.0f);
                drawQuad(ctx, mVbQuad32A.get());
                ctx->endPass(); // 强制关闭 encoder，迫使后续 Draw 重建新 encoder 并续槽
                bindCommonDrawState(ctx, mDssTestOnly.get(), 0.9f, 0.5f, 0.1f, 0.0f);
                drawQuad(ctx, mVbQuad32B.get());
                CheckCond(mChecks, ctx->endQuery(mOccMultiEnc.get()) == T3D_OK,
                    "phase1: endQuery(mOccMultiEnc) must succeed");

                // 3. 跨 Encoder 延续 Binary：第 1 段全遮挡(0)，endPass 重建 encoder，第 2 段可见(1) -> 逻辑或 = 1
                CheckCond(mChecks, ctx->beginQuery(mBinMultiEnc.get()) == T3D_OK,
                    "phase1: beginQuery(mBinMultiEnc) must succeed");
                bindCommonDrawState(ctx, mDssTestOnly.get(), 1.0f, 0.0f, 0.0f, 0.0f);
                drawQuad(ctx, mVbHidden64.get());
                ctx->endPass();
                bindCommonDrawState(ctx, mDssTestOnly.get(), 0.0f, 1.0f, 0.5f, 0.0f);
                drawQuad(ctx, mVbQuad32A.get());
                CheckCond(mChecks, ctx->endQuery(mBinMultiEnc.get()) == T3D_OK,
                    "phase1: endQuery(mBinMultiEnc) must succeed");

                // 4. 非法配对、空对象、嵌套与时间戳 begin 负例
                CheckCond(mChecks, ctx->beginQuery(nullptr) == T3D_ERR_INVALID_PARAM,
                    "phase1: beginQuery(nullptr) must return T3D_ERR_INVALID_PARAM");
                CheckCond(mChecks, ctx->endQuery(nullptr) == T3D_ERR_INVALID_PARAM,
                    "phase1: endQuery(nullptr) must return T3D_ERR_INVALID_PARAM");
                CheckCond(mChecks, ctx->endQuery(mOccAuxA.get()) == T3D_ERR_INVALID_PARAM,
                    "phase1: endQuery without beginQuery must return T3D_ERR_INVALID_PARAM");
                if (mSupportsTimestamp)
                {
                    CheckCond(mChecks, ctx->beginQuery(mTsBegin.get()) == T3D_ERR_INVALID_PARAM,
                        "phase1: beginQuery(kTimestamp) must return T3D_ERR_INVALID_PARAM");
                }

                CheckCond(mChecks, ctx->beginQuery(mOccAuxA.get()) == T3D_OK,
                    "phase1: beginQuery(mOccAuxA) must succeed");
                CheckCond(mChecks, ctx->beginQuery(mOccAuxA.get()) == T3D_ERR_INVALID_PARAM,
                    "phase1: duplicate beginQuery(same) must return T3D_ERR_INVALID_PARAM");
                CheckCond(mChecks, ctx->beginQuery(mOccAuxB.get()) == T3D_ERR_INVALID_PARAM,
                    "phase1: nested beginQuery(other) must return T3D_ERR_INVALID_PARAM");
                CheckCond(mChecks, ctx->endQuery(mOccAuxB.get()) == T3D_ERR_INVALID_PARAM,
                    "phase1: mismatched endQuery(other) must return T3D_ERR_INVALID_PARAM");
                CheckCond(mChecks, ctx->endQuery(mOccAuxA.get()) == T3D_OK,
                    "phase1: valid endQuery(mOccAuxA) after rejected nested calls must still succeed");

                // 5. 未闭合查询跨帧作废：只 beginQuery(mOccUnclosed) 不 endQuery，让 endRender 回收
                CheckCond(mChecks, ctx->beginQuery(mOccUnclosed.get()) == T3D_OK,
                    "phase1: beginQuery(mOccUnclosed) intentionally left open across endRender");
                drawQuad(ctx, mVbQuad32A.get());

                ctx->resetRenderTarget();
                ctx->clearColor(ColorRGBA(0.05f, 0.14f, 0.12f, 1.0f));
                return T3D_OK;
            }

            void verifyPhase1(RHIContext *ctx)
            {
                QueryResult res {};
                QueryStatus st = PollQueryNonBlocking(ctx, mOccReuse.get(), res, 5000);
                printf("[queries] phase1 mOccReuse: serial=%u status=%s samples=%llu\n",
                    mOccReuse->getIssuedSerial(), GetStatusName(st),
                    static_cast<unsigned long long>(res.samplesPassed));
                CheckCond(mChecks, st == QueryStatus::kReady && mOccReuse->getIssuedSerial() == 2u
                    && res.samplesPassed == 1024ull,
                    "phase1: mOccReuse serial=2 must resolve to 1024 (not stale 4096)");

                res = QueryResult{};
                st = PollQueryNonBlocking(ctx, mOccMultiEnc.get(), res, 5000);
                printf("[queries] phase1 mOccMultiEnc: serial=%u status=%s samples=%llu\n",
                    mOccMultiEnc->getIssuedSerial(), GetStatusName(st),
                    static_cast<unsigned long long>(res.samplesPassed));
                CheckCond(mChecks, st == QueryStatus::kReady && res.samplesPassed == 2048ull,
                    "phase1: mOccMultiEnc across 2 encoders must sum to 2048");

                res = QueryResult{};
                st = PollQueryNonBlocking(ctx, mBinMultiEnc.get(), res, 5000);
                printf("[queries] phase1 mBinMultiEnc: serial=%u status=%s samples=%llu\n",
                    mBinMultiEnc->getIssuedSerial(), GetStatusName(st),
                    static_cast<unsigned long long>(res.samplesPassed));
                CheckCond(mChecks, st == QueryStatus::kReady && res.samplesPassed == 1ull,
                    "phase1: mBinMultiEnc (0 || 1 across 2 encoders) must resolve to 1");

                // 未闭合查询在 endRender 后必须已退出 active 状态并发布 kInvalid（哨兵不变）
                {
                    QueryResult sentinel = MakeSentinelResult();
                    st = ctx->resolveQuery(mOccUnclosed.get(), sentinel);
                    printf("[queries] phase1 mOccUnclosed: active=%d serial=%u status=%s\n",
                        mOccUnclosed->isActive() ? 1 : 0, mOccUnclosed->getIssuedSerial(), GetStatusName(st));
                    CheckCond(mChecks, !mOccUnclosed->isActive()
                        && st == QueryStatus::kInvalid && IsSentinelIntact(sentinel),
                        "phase1: unclosed occlusion query must exit active state and publish kInvalid without modifying output");
                }
            }

            // Phase 2：未闭合对象恢复正常使用、槽位耗尽与延续耗尽、时间戳 ErrorValue/Disjoint、GPU 错误注入
            TResult recordPhase2_UnclosedRecoveryAndFaults(RHIContext *ctx)
            {
                ctx->setRenderTarget(mOffscreenRT.get());
                Viewport vp { 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f };
                ctx->setViewport(vp);
                ctx->clearColor(ColorRGBA(0.08f, 0.16f, 0.32f, 1.0f));
                ctx->clearDepth(1.0f);

                // 1. 限制 visibility 槽位上限 = 1：验证先占 1 槽成功，再 beginQuery 报槽位耗尽不破坏在途槽，
                //    并且中途重建 encoder 续槽耗尽时明确使该次失败发布 kInvalid
                {
                    MetalFaultInjectionConfig fi {};
                    fi.overrideVisibilitySlotsPerFrame = 1;
                    setMetalFaultInjection(ctx, fi);

                    CheckCond(mChecks, ctx->beginQuery(mOccExhaust.get()) == T3D_OK,
                        "phase2: first occlusion query under limit=1 must acquire slot 0");
                    bindCommonDrawState(ctx, mDssWrite.get(), 0.2f, 0.8f, 0.3f, 0.0f);
                    drawQuad(ctx, mVbQuad32A.get());
                    // 强制重建 encoder 触发续槽：此时已用 1/1，续槽耗尽应标记失败而不漏算
                    ctx->endPass();
                    bindCommonDrawState(ctx, mDssWrite.get(), 0.2f, 0.8f, 0.3f, 0.0f);
                    drawQuad(ctx, mVbQuad32B.get());
                    CheckCond(mChecks, ctx->endQuery(mOccExhaust.get()) == T3D_OK,
                        "phase2: endQuery(mOccExhaust) closes query marked failed on continuation overflow");

                    // 再次 beginQuery(mOccAuxB) 应在预检阶段因槽耗尽被拒且不改 active 状态
                    CheckCond(mChecks, ctx->beginQuery(mOccAuxB.get()) == T3D_ERR_OUT_OF_BOUND
                        && !mOccAuxB->isActive(),
                        "phase2: beginQuery when visibility slots exhausted must fail cleanly without activating query");

                    setMetalFaultInjection(ctx, MetalFaultInjectionConfig{});
                }

                // 2. 曾未闭合的 mOccUnclosed 在下一帧必须恢复正常使用
                CheckCond(mChecks, ctx->beginQuery(mOccUnclosed.get()) == T3D_OK,
                    "phase2: previously unclosed query must be reusable in subsequent frame");
                bindCommonDrawState(ctx, mDssWrite.get(), 0.1f, 0.9f, 0.8f, 0.0f);
                drawQuad(ctx, mVbQuad32A.get());
                CheckCond(mChecks, ctx->endQuery(mOccUnclosed.get()) == T3D_OK,
                    "phase2: endQuery(mOccUnclosed) recovery must succeed");

                // 3. 时间戳故障路径：MTLCounterErrorValue -> kInvalid，Disjoint -> kDisjoint，槽位耗尽拒绝
                if (mSupportsTimestamp)
                {
                    MetalFaultInjectionConfig fi {};
                    fi.simulateTimestampErrorValue = true;
                    setMetalFaultInjection(ctx, fi);
                    CheckCond(mChecks, ctx->endQuery(mTsErrorVal.get()) == T3D_OK,
                        "phase2: endQuery(mTsErrorVal) must encode");

                    fi = MetalFaultInjectionConfig{};
                    fi.simulateTimestampDisjoint = true;
                    setMetalFaultInjection(ctx, fi);
                    CheckCond(mChecks, ctx->endQuery(mTsDisjoint.get()) == T3D_OK,
                        "phase2: endQuery(mTsDisjoint) must encode");

                    // 测试时间戳槽位耗尽（此时已用 2 槽，设上限=2，下一次必须拒绝且不推进序号）
                    const uint32_t serialBefore = mTsSlotTestB->getIssuedSerial();
                    fi = MetalFaultInjectionConfig{};
                    fi.overrideTimestampSlotsPerFrame = 2;
                    setMetalFaultInjection(ctx, fi);
                    CheckCond(mChecks, ctx->endQuery(mTsSlotTestB.get()) == T3D_ERR_OUT_OF_BOUND
                        && mTsSlotTestB->getIssuedSerial() == serialBefore,
                        "phase2: timestamp endQuery under exhausted slots must fail without advancing serial");

                    setMetalFaultInjection(ctx, MetalFaultInjectionConfig{});

                    // 为 Phase 3 的“迟到旧序号过滤”预埋一笔正常在途 serial=1 的 mTsLate
                    CheckCond(mChecks, ctx->endQuery(mTsLate.get()) == T3D_OK,
                        "phase2: endQuery(mTsLate) serial=1 for stale-filter test");
                }

                ctx->resetRenderTarget();
                ctx->clearColor(ColorRGBA(0.12f, 0.08f, 0.16f, 1.0f));
                return T3D_OK;
            }

            void verifyPhase2(RHIContext *ctx)
            {
                // 注意：刻意不在这里 resolve mTsLate，把它留到 Phase 3 制造“旧完成记录迟到于新序号失败”的场景

                // mOccExhaust 续槽耗尽必须发布 kInvalid（绝不以部分计数充数）
                {
                    QueryResult sentinel = MakeSentinelResult();
                    const QueryStatus st = PollQueryNonBlocking(ctx, mOccExhaust.get(), sentinel, 5000);
                    printf("[queries] phase2 mOccExhaust: status=%s\n", GetStatusName(st));
                    CheckCond(mChecks, st == QueryStatus::kInvalid && IsSentinelIntact(sentinel),
                        "phase2: continuation slot exhaustion must publish kInvalid and keep sentinel intact");
                }

                // mOccUnclosed 恢复后必须准确产出 1024 样本
                {
                    QueryResult res {};
                    const QueryStatus st = PollQueryNonBlocking(ctx, mOccUnclosed.get(), res, 5000);
                    printf("[queries] phase2 mOccUnclosed recovered: status=%s samples=%llu\n",
                        GetStatusName(st), static_cast<unsigned long long>(res.samplesPassed));
                    CheckCond(mChecks, st == QueryStatus::kReady && res.samplesPassed == 1024ull,
                        "phase2: recovered mOccUnclosed must resolve kReady with 1024 samples");
                }

                if (mSupportsTimestamp)
                {
                    QueryResult sentinel = MakeSentinelResult();
                    QueryStatus st = PollQueryNonBlocking(ctx, mTsErrorVal.get(), sentinel, 5000);
                    printf("[queries] phase2 mTsErrorVal: status=%s\n", GetStatusName(st));
                    CheckCond(mChecks, st == QueryStatus::kInvalid && IsSentinelIntact(sentinel),
                        "phase2: MTLCounterErrorValue must publish kInvalid without modifying output");

                    sentinel = MakeSentinelResult();
                    st = PollQueryNonBlocking(ctx, mTsDisjoint.get(), sentinel, 5000);
                    printf("[queries] phase2 mTsDisjoint: status=%s\n", GetStatusName(st));
                    CheckCond(mChecks, st == QueryStatus::kDisjoint && IsSentinelIntact(sentinel),
                        "phase2: timestamp disjoint must publish kDisjoint without modifying output");
                }
            }

            // Phase 3：迟到旧序号过滤、命令缓冲 GPU 错误回收、以及能力降级（不支持设备模拟）校验
            TResult recordPhase3_StaleFilterAndDegradation(RHIContext *ctx)
            {
                ctx->setRenderTarget(mOffscreenRT.get());
                Viewport vp { 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f };
                ctx->setViewport(vp);
                ctx->clearColor(ColorRGBA(0.05f, 0.05f, 0.05f, 1.0f));
                ctx->clearDepth(1.0f);

                // 1. 迟到结果覆盖拦截：同一帧对 mTsLate 发起 serial=2（在途且用较重延迟确保先落定，或用编码失败立即发 serial=3）
                if (mSupportsTimestamp)
                {
                    // 先发 serial=2 进入本帧 GPU 队列（将在本帧完成后迟到抵达）
                    CheckCond(mChecks, ctx->endQuery(mTsLate.get()) == T3D_OK,
                        "phase3: endQuery(mTsLate) serial=2 queued for GPU");

                    // 紧接着同一帧内再次发起 serial=3 并注入编码失败：serial=3 立刻经串行路径发布 kInvalid，
                    // 等本帧 GPU 完成回调把 serial=2 的 kReady 推进来时，必须被旧序号过滤丢弃！
                    MetalFaultInjectionConfig fi {};
                    fi.failTimestampSampleEncoder = true;
                    setMetalFaultInjection(ctx, fi);
                    const TResult failRet = ctx->endQuery(mTsLate.get());
                    CheckCond(mChecks, T3D_FAILED(failRet),
                        "phase3: injected timestamp encode failure must return error");
                    setMetalFaultInjection(ctx, MetalFaultInjectionConfig{});

                    QueryResult sentinel = MakeSentinelResult();
                    const QueryStatus stNow = ctx->resolveQuery(mTsLate.get(), sentinel);
                    CheckCond(mChecks, stNow == QueryStatus::kInvalid && IsSentinelIntact(sentinel),
                        "phase3: serial=3 encode failure must immediately publish kInvalid");
                }

                // 2. GPU 错误注入：验证本帧已发起的遮挡查询最终发布 kInvalid 而非永久 Pending
                CheckCond(mChecks, ctx->beginQuery(mOccGpuErr.get()) == T3D_OK,
                    "phase3: beginQuery(mOccGpuErr) must succeed");
                bindCommonDrawState(ctx, mDssWrite.get(), 0.7f, 0.3f, 0.2f, 0.0f);
                drawQuad(ctx, mVbVisible64.get());
                CheckCond(mChecks, ctx->endQuery(mOccGpuErr.get()) == T3D_OK,
                    "phase3: endQuery(mOccGpuErr) must succeed");

                {
                    MetalFaultInjectionConfig fi {};
                    fi.simulateQueryGpuError = true;
                    setMetalFaultInjection(ctx, fi);
                }

                ctx->resetRenderTarget();
                ctx->clearColor(ColorRGBA(0.06f, 0.12f, 0.06f, 1.0f));
                return T3D_OK;
            }

            void verifyPhase3(RHIContext *ctx)
            {
                // 1. GPU 错误注入后，mOccGpuErr 必须发布 kInvalid 且哨兵不变
                {
                    QueryResult sentinel = MakeSentinelResult();
                    const QueryStatus st = PollQueryNonBlocking(ctx, mOccGpuErr.get(), sentinel, 5000);
                    printf("[queries] phase3 mOccGpuErr: status=%s\n", GetStatusName(st));
                    CheckCond(mChecks, st == QueryStatus::kInvalid && IsSentinelIntact(sentinel),
                        "phase3: GPU command buffer error must publish kInvalid and keep sentinel intact");
                }

                // 2. 等所有在途回调完成后，mTsLate 的 serial=3 (kInvalid) 绝不能被迟到的 serial=2 (kReady) 覆盖
                if (mSupportsTimestamp)
                {
                    waitForMetalFramesIdle(ctx, 5000);
                    QueryResult sentinel = MakeSentinelResult();
                    const QueryStatus st = ctx->resolveQuery(mTsLate.get(), sentinel);
                    printf("[queries] phase3 mTsLate after GPU drain: serial=%u status=%s\n",
                        mTsLate->getIssuedSerial(), GetStatusName(st));
                    CheckCond(mChecks, st == QueryStatus::kInvalid && IsSentinelIntact(sentinel),
                        "phase3: stale GPU result from serial=2 must be filtered and never overwrite serial=3");
                }

                // 3. 验证设备能力降级：关闭 supportsTimestampQuery / supportsOcclusionQuery / supportsBinaryOcclusionQuery
                //    时，createQuery 分别按能力位准确返回 nullptr，恢复后重新可用
                {
                    MetalFaultInjectionConfig fi {};
                    fi.forceDisableTimestampQuery = true;
                    setMetalFaultInjection(ctx, fi);
                    reprobeMetalQueryCapabilitiesForTest(ctx);
                    CheckCond(mChecks, !ctx->getCapabilities().supportsTimestampQuery
                        && ctx->createQuery(QueryType::kTimestamp) == nullptr,
                        "phase3: disabled supportsTimestampQuery must reject createQuery(kTimestamp)");

                    fi = MetalFaultInjectionConfig{};
                    fi.forceDisableOcclusionQuery = true;
                    setMetalFaultInjection(ctx, fi);
                    reprobeMetalQueryCapabilitiesForTest(ctx);
                    CheckCond(mChecks, !ctx->getCapabilities().supportsOcclusionQuery
                        && ctx->getCapabilities().supportsBinaryOcclusionQuery
                        && ctx->createQuery(QueryType::kOcclusion) == nullptr
                        && ctx->createQuery(QueryType::kBinaryOcclusion) != nullptr,
                        "phase3: occlusion and binary occlusion capabilities must be independent");

                    fi = MetalFaultInjectionConfig{};
                    fi.failQueryCreation = true;
                    setMetalFaultInjection(ctx, fi);
                    reprobeMetalQueryCapabilitiesForTest(ctx);
                    CheckCond(mChecks, ctx->createQuery(QueryType::kOcclusion) == nullptr,
                        "phase3: creation failure must return nullptr");

                    // 恢复真实设备能力
                    setMetalFaultInjection(ctx, MetalFaultInjectionConfig{});
                    reprobeMetalQueryCapabilitiesForTest(ctx);
                }
            }

            CheckCounter            mChecks {};
            uint32_t                mPhase {0};
            bool                    mSupportsTimestamp {false};

            RenderTargetPtr         mOffscreenRT;
            RenderTexturePtr        mColorRT;
            RenderTexturePtr        mDepthRT;
            ShaderVariantPtr        mVS;
            ShaderVariantPtr        mPS;
            VertexDeclarationPtr    mDecl;
            ConstantBufferPtr       mCB;
            BlendStatePtr           mBlend;
            RasterizerStatePtr      mRaster;
            DepthStencilStatePtr    mDssWrite;
            DepthStencilStatePtr    mDssTestOnly;
            VertexBufferPtr         mVbOccluder;
            VertexBufferPtr         mVbVisible64;
            VertexBufferPtr         mVbHidden64;
            VertexBufferPtr         mVbQuad32A;
            VertexBufferPtr         mVbQuad32B;
            VertexBufferPtr         mVbFullscreen;

            RHIQueryPtr             mOccVisible;
            RHIQueryPtr             mOccHidden;
            RHIQueryPtr             mOccZero;
            RHIQueryPtr             mOccMultiEnc;
            RHIQueryPtr             mOccReuse;
            RHIQueryPtr             mOccUnclosed;
            RHIQueryPtr             mOccAuxA;
            RHIQueryPtr             mOccAuxB;
            RHIQueryPtr             mOccNever;
            RHIQueryPtr             mOccGpuErr;
            RHIQueryPtr             mOccExhaust;
            RHIQueryPtr             mBinVisible;
            RHIQueryPtr             mBinHidden;
            RHIQueryPtr             mBinMultiEnc;
            RHIQueryPtr             mTsBegin;
            RHIQueryPtr             mTsEnd;
            RHIQueryPtr             mTsErrorVal;
            RHIQueryPtr             mTsDisjoint;
            RHIQueryPtr             mTsLate;
            RHIQueryPtr             mTsSlotTestA;
            RHIQueryPtr             mTsSlotTestB;
            ReadbackHandle          mPreserveCheckHandle {};
        };
    }

    std::unique_ptr<IMetalProbeCase> createQueriesProbeCase()
    {
        return std::make_unique<QueriesProbeCase>();
    }
}
