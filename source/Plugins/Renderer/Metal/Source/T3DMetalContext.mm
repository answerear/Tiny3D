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


#include "T3DMetalContext.h"
#include "T3DMetalQuery.h"
#include "T3DMetalWindow.h"
#include "T3DMetalRenderBuffer.h"
#include "T3DMetalShader.h"
#include "T3DMetalRenderState.h"
#include "T3DMetalMapping.h"
#include "T3DMetalError.h"
#include "T3DMetalMSLReflect.h"

#include "Render/T3DRenderWindow.h"
#include "Render/T3DRenderTarget.h"
#include "Render/T3DRenderTexture.h"
#include "Render/T3DVertexBuffer.h"
#include "Render/T3DIndexBuffer.h"
#include "Render/T3DConstantBuffer.h"
#include "Render/T3DStructuredBuffer.h"
#include "Render/T3DPixelBuffer.h"
#include "Render/T3DVertexDeclaration.h"
#include "Resource/T3DTexture.h"
#include "Material/T3DShaderVariant.h"

#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#if !__has_feature(objc_arc)
#error "T3DMetalContext.mm must be compiled with ARC (-fobjc-arc)"
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <limits>
#include <mach/mach_time.h>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <time.h>
#include <unordered_map>
#include <vector>


namespace Tiny3D
{
    namespace
    {
        static constexpr size_t kMetalDefaultArenaPageSize    = 256 * 1024;
        static constexpr size_t kMetalMaxFreeArenaPages       = 8;
        static constexpr size_t kMetalReadbackMinBucketBytes  = 4096;
        static constexpr size_t kMetalReadbackMaxPooledBytes  = 64ull * 1024ull * 1024ull;
        static constexpr size_t kMetalReadbackMaxSingleBytes  = 256ull * 1024ull * 1024ull;
        static constexpr size_t kMetalMaxPendingReadbacks     = 4096u;
        static constexpr size_t kMetalMaxBlitRowPitchBlocks   = 32767u;
        static constexpr uint32_t kMetalVisibilitySlotsPerFrame = 1024u;
        static constexpr uint32_t kMetalTimestampSlotsPerFrame  = 512u;

        enum class TimestampSamplingPath : uint32_t
        {
            kDisabled           = 0,
            kDrawOrBlitBoundary = 1,
            kStageBoundary      = 2,
        };

        struct TimestampSyncSample
        {
            uint64_t cpuNs   {0};
            uint64_t gpuTick {0};
            bool     valid   {false};
        };

        /// 读取 macOS 单调纳秒时钟（用于验证与换算 CPU 同步时间戳，绝不盲猜 GPU tick 单位）
        inline uint64_t GetCpuSteadyNs()
        {
            if (@available(macOS 10.12, iOS 10.0, *))
            {
                return clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
            }
            const auto now = std::chrono::steady_clock::now().time_since_epoch();
            return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(now).count());
        }

        /// 采集一组 CPU/GPU 同步时间戳并校准到 CPU 纳秒时基
        TimestampSyncSample SampleCpuGpuSyncPoint(id<MTLDevice> device)
        {
            TimestampSyncSample out {};
            if (device == nil)
            {
                return out;
            }

            if (@available(macOS 10.15, iOS 14.0, *))
            {
                mach_timebase_info_data_t tb {};
                mach_timebase_info(&tb);

                const uint64_t steadyBefore = GetCpuSteadyNs();
                const uint64_t machBefore = mach_absolute_time();
                MTLTimestamp cpuRaw = 0;
                MTLTimestamp gpuRaw = 0;
                [device sampleTimestamps:&cpuRaw gpuTimestamp:&gpuRaw];
                const uint64_t machAfter = mach_absolute_time();
                const uint64_t steadyAfter = GetCpuSteadyNs();

                if (gpuRaw == 0 || steadyAfter < steadyBefore)
                {
                    return out;
                }

                const uint64_t steadyMid = steadyBefore + ((steadyAfter - steadyBefore) / 2u);
                const uint64_t machMid = machBefore + ((machAfter >= machBefore) ? ((machAfter - machBefore) / 2u) : 0u);
                uint64_t resolvedCpuNs = steadyMid;

                if (cpuRaw != 0)
                {
                    // 判断 sampleTimestamps 返回的 cpuTimestamp 是纳秒还是 mach_absolute_time ticks
                    const double ratioToSteady = (steadyMid > 0)
                        ? (static_cast<double>(cpuRaw) / static_cast<double>(steadyMid)) : 0.0;
                    const double ratioToMach = (machMid > 0)
                        ? (static_cast<double>(cpuRaw) / static_cast<double>(machMid)) : 0.0;

                    if (ratioToSteady >= 0.95 && ratioToSteady <= 1.05)
                    {
                        resolvedCpuNs = static_cast<uint64_t>(cpuRaw);
                    }
                    else if (tb.denom > 0 && ratioToMach >= 0.95 && ratioToMach <= 1.05)
                    {
                        const long double ns = static_cast<long double>(cpuRaw)
                            * (static_cast<long double>(tb.numer) / static_cast<long double>(tb.denom));
                        if (std::isfinite(static_cast<double>(ns)) && ns > 0.0L)
                        {
                            resolvedCpuNs = static_cast<uint64_t>(llround(ns));
                        }
                    }
                }

                out.cpuNs = resolvedCpuNs;
                out.gpuTick = static_cast<uint64_t>(gpuRaw);
                out.valid = (out.cpuNs > 0 && out.gpuTick > 0);
            }
            return out;
        }

        /// CPU/GPU 时间基校准器（支持两组有效同步样本标定与 Disjoint 突变检测，线程安全）
        struct TimestampCalibrator
        {
            std::mutex          mutex;
            TimestampSyncSample baseSample {};
            double              nsPerGpuTick {0.0};
            double              gpuFreqMHz {0.0};
            bool                calibrated {false};

            void seed(const TimestampSyncSample &sample)
            {
                if (!sample.valid)
                {
                    return;
                }
                std::lock_guard<std::mutex> lock(mutex);
                if (!baseSample.valid)
                {
                    baseSample = sample;
                }
            }

            double getGpuFreqMHz()
            {
                std::lock_guard<std::mutex> lock(mutex);
                return gpuFreqMHz;
            }

            /// 使用帧提交前与完成后的两组 CPU/GPU 同步样本更新并获取本次转换参数
            bool calibrateForFrame(const TimestampSyncSample &beforeSubmit,
                const TimestampSyncSample &afterComplete,
                double &outNsPerTick, uint64_t &outAnchorCpuNs, uint64_t &outAnchorGpuTick,
                bool &outDisjoint)
            {
                outNsPerTick = 0.0;
                outAnchorCpuNs = 0;
                outAnchorGpuTick = 0;
                outDisjoint = false;

                if (!beforeSubmit.valid || !afterComplete.valid)
                {
                    outDisjoint = true;
                    return false;
                }

                // 时钟停滞或倒退：明确判定时间基不连续
                if (afterComplete.cpuNs <= beforeSubmit.cpuNs
                    || afterComplete.gpuTick <= beforeSubmit.gpuTick)
                {
                    outDisjoint = true;
                    return false;
                }

                std::lock_guard<std::mutex> lock(mutex);

                const uint64_t frameCpuDelta = afterComplete.cpuNs - beforeSubmit.cpuNs;
                const uint64_t frameGpuDelta = afterComplete.gpuTick - beforeSubmit.gpuTick;
                const double frameScale = static_cast<double>(frameCpuDelta) / static_cast<double>(frameGpuDelta);

                if (!std::isfinite(frameScale) || frameScale <= 0.0)
                {
                    outDisjoint = true;
                    return false;
                }

                // 若已有有效基准锚点且时间单调推进，使用更长跨度提高标定精度并检查时基突变
                if (baseSample.valid
                    && afterComplete.cpuNs > baseSample.cpuNs
                    && afterComplete.gpuTick > baseSample.gpuTick)
                {
                    const uint64_t longCpuDelta = afterComplete.cpuNs - baseSample.cpuNs;
                    const uint64_t longGpuDelta = afterComplete.gpuTick - baseSample.gpuTick;
                    const double longScale = static_cast<double>(longCpuDelta) / static_cast<double>(longGpuDelta);

                    if (!std::isfinite(longScale) || longScale <= 0.0)
                    {
                        baseSample = afterComplete;
                        calibrated = false;
                        outDisjoint = true;
                        return false;
                    }

                    // 帧跨度 >= 5 ms 时比对局部斜率与历史斜率，发现时钟基剧烈跳变 (>35%) 判 Disjoint 并重设锚点
                    constexpr uint64_t kMinDisjointCheckSpanNs = 5000000ull;
                    if (calibrated && frameCpuDelta >= kMinDisjointCheckSpanNs && nsPerGpuTick > 0.0)
                    {
                        const double relDiff = std::fabs(frameScale - nsPerGpuTick) / nsPerGpuTick;
                        if (relDiff > 0.35)
                        {
                            baseSample = afterComplete;
                            nsPerGpuTick = frameScale;
                            gpuFreqMHz = 1000.0 / frameScale;
                            outDisjoint = true;
                            return false;
                        }
                    }

                    nsPerGpuTick = longScale;
                    gpuFreqMHz = 1000.0 / longScale;
                    calibrated = true;
                    outNsPerTick = nsPerGpuTick;
                    outAnchorCpuNs = baseSample.cpuNs;
                    outAnchorGpuTick = baseSample.gpuTick;
                    return true;
                }

                // 若基准锚点相对当前出现倒退（如系统休眠重置），判 Disjoint 并重建基准
                if (baseSample.valid
                    && (afterComplete.cpuNs <= baseSample.cpuNs || afterComplete.gpuTick <= baseSample.gpuTick))
                {
                    baseSample = afterComplete;
                    calibrated = false;
                    outDisjoint = true;
                    return false;
                }

                baseSample = beforeSubmit;
                nsPerGpuTick = frameScale;
                gpuFreqMHz = 1000.0 / frameScale;
                calibrated = true;
                outNsPerTick = nsPerGpuTick;
                outAnchorCpuNs = baseSample.cpuNs;
                outAnchorGpuTick = baseSample.gpuTick;
                return true;
            }

            static bool convertGpuTickToNs(uint64_t rawGpuTick,
                uint64_t anchorCpuNs, uint64_t anchorGpuTick, double nsPerTick,
                uint64_t frameMinGpuTick, uint64_t frameMaxGpuTick,
                uint64_t &outNs, bool &outDisjoint)
            {
                outNs = 0;
                outDisjoint = false;

                if (rawGpuTick == 0 || !std::isfinite(nsPerTick) || nsPerTick <= 0.0)
                {
                    return false;
                }

                // 检查 GPU 采样值没有脱离本帧同步区间过远（容忍 500 ms 裕量覆盖管线排队/微抖动）
                const uint64_t marginTicks = static_cast<uint64_t>(500000000.0 / nsPerTick) + 1000u;
                const uint64_t loBound = (frameMinGpuTick > marginTicks) ? (frameMinGpuTick - marginTicks) : 0u;
                const uint64_t hiBound = (frameMaxGpuTick <= std::numeric_limits<uint64_t>::max() - marginTicks)
                    ? (frameMaxGpuTick + marginTicks) : std::numeric_limits<uint64_t>::max();
                if (rawGpuTick < loBound || rawGpuTick > hiBound)
                {
                    outDisjoint = true;
                    return false;
                }

                const int64_t signedDelta = static_cast<int64_t>(rawGpuTick - anchorGpuTick);
                const long double ns = static_cast<long double>(anchorCpuNs)
                    + static_cast<long double>(signedDelta) * static_cast<long double>(nsPerTick);
                if (!std::isfinite(static_cast<double>(ns)) || ns <= 0.0L)
                {
                    return false;
                }

                outNs = static_cast<uint64_t>(llround(ns));
                return true;
            }
        };

        /// 单次成功发起的查询记录（保留强引用、序号与所有采样槽，绝不覆盖在途槽）
        struct IssuedQueryRecord
        {
            MetalQueryPtr           query;
            QueryType               type {QueryType::kOcclusion};
            uint32_t                serial {0};
            uint64_t                issueOrder {0};
            bool                    failed {false};
            std::vector<uint32_t>   visibilitySlots;
            uint32_t                timestampSlot {0};
            bool                    hasTimestampSlot {false};
            bool                    simulateErrorValue {false};
            bool                    simulateDisjoint {false};
        };

        /// GPU 完成后解析出的纯数值结果记录，交由串行发布路径按发起序处理
        struct CompletedQueryRecord
        {
            MetalQueryPtr   query;
            uint32_t        serial {0};
            uint64_t        issueOrder {0};
            QueryStatus     status {QueryStatus::kInvalid};
            QueryResult     result {};
        };

        /// 跨异步回调与主线程的非阻塞完成队列（独立 shared_ptr 存活，防止析构悬挂）
        struct QueryPublishQueue
        {
            std::mutex                          mutex;
            std::vector<CompletedQueryRecord>   records;

            void pushOne(CompletedQueryRecord &&rec)
            {
                std::lock_guard<std::mutex> lock(mutex);
                records.push_back(std::move(rec));
            }

            void pushBatch(std::vector<CompletedQueryRecord> &&batch)
            {
                if (batch.empty())
                {
                    return;
                }
                std::lock_guard<std::mutex> lock(mutex);
                records.reserve(records.size() + batch.size());
                for (auto &rec : batch)
                {
                    records.push_back(std::move(rec));
                }
            }

            void drainTo(std::vector<CompletedQueryRecord> &out)
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (!records.empty())
                {
                    out.swap(records);
                }
            }
        };

        /// 每个在途帧槽独占的查询硬件缓冲
        struct QueryFrameSlotResources
        {
            id<MTLBuffer>               visibilityBuffer {nil};
            uint32_t                    visibilityCapacity {0};
            uint32_t                    visibilityUsed {0};
            id<MTLCounterSampleBuffer>  timestampBuffer {nil};
            uint32_t                    timestampCapacity {0};
            uint32_t                    timestampUsed {0};
        };

        /// 当前活跃的遮挡查询状态（支持中途重建 encoder 自动续槽）
        struct ActiveOcclusionState
        {
            MetalQueryPtr           query;
            QueryType               type {QueryType::kOcclusion};
            std::vector<uint32_t>   slotIndices;
            bool                    initialSlotUnused {false};
            bool                    failed {false};

            void reset()
            {
                query = nullptr;
                type = QueryType::kOcclusion;
                slotIndices.clear();
                initialSlotUnused = false;
                failed = false;
            }
        };

        inline bool AlignUp256(size_t value, size_t &outAligned)
        {
            const size_t mask = kMetalBufferAllocationAlign - 1;
            if (value > std::numeric_limits<size_t>::max() - mask)
            {
                return false;
            }
            outAligned = (value + mask) & ~mask;
            return true;
        }

        struct DynamicBufferPool;

        struct BufferArenaPage
        {
            id<MTLBuffer>                   mtlBuffer {nil};
            size_t                          capacity {0};
            size_t                          cursor {0};
            uint32_t                        liveBufferRefs {0};
            uint32_t                        inFlightFrameRefs {0};
            bool                            retiredFromCurrent {false};
            std::weak_ptr<DynamicBufferPool> pool;
        };

        struct DynamicBufferPool : public std::enable_shared_from_this<DynamicBufferPool>
        {
            std::mutex                                      mutex;
            std::shared_ptr<BufferArenaPage>                currentPage;
            std::vector<std::shared_ptr<BufferArenaPage>>   freePages;

            void maybeRecycleLocked(const std::shared_ptr<BufferArenaPage> &page)
            {
                if (page == nullptr || !page->retiredFromCurrent
                    || page->liveBufferRefs != 0 || page->inFlightFrameRefs != 0)
                {
                    return;
                }

                page->cursor = 0;
                page->retiredFromCurrent = false;
                if (freePages.size() < kMetalMaxFreeArenaPages
                    && page->capacity <= kMetalDefaultArenaPageSize * 4)
                {
                    freePages.push_back(page);
                }
            }

            bool allocate(id<MTLDevice> device, size_t requestedSize,
                std::shared_ptr<BufferArenaPage> &outPage, size_t &outOffset)
            {
                outPage.reset();
                outOffset = 0;

                if (device == nil || requestedSize == 0)
                {
                    return false;
                }

                size_t allocSize = 0;
                if (!AlignUp256(requestedSize, allocSize) || allocSize == 0)
                {
                    return false;
                }

                {
                    std::lock_guard<std::mutex> lock(mutex);
                    if (currentPage != nullptr && allocSize <= currentPage->capacity - currentPage->cursor)
                    {
                        outOffset = currentPage->cursor;
                        currentPage->cursor += allocSize;
                        currentPage->liveBufferRefs++;
                        outPage = currentPage;
                        return true;
                    }

                    // 当前页空间不足：退役旧页（若已无引用立即回收），绝不回绕覆盖
                    if (currentPage != nullptr)
                    {
                        auto retired = currentPage;
                        currentPage.reset();
                        retired->retiredFromCurrent = true;
                        maybeRecycleLocked(retired);
                    }

                    // 优先复用已排空的空闲页
                    for (auto it = freePages.begin(); it != freePages.end(); ++it)
                    {
                        const auto &candidate = *it;
                        if (candidate != nullptr && candidate->capacity >= allocSize
                            && candidate->capacity <= std::max(kMetalDefaultArenaPageSize, allocSize * 4))
                        {
                            auto reused = candidate;
                            freePages.erase(it);
                            reused->cursor = allocSize;
                            reused->retiredFromCurrent = false;
                            reused->liveBufferRefs = 1;
                            if (reused->capacity <= kMetalDefaultArenaPageSize * 2)
                            {
                                currentPage = reused;
                            }
                            else
                            {
                                reused->retiredFromCurrent = true;
                            }
                            outPage = reused;
                            outOffset = 0;
                            return true;
                        }
                    }
                }

                // 池中无适配空闲页：新分配原生共享缓冲（锁外调用 Metal 分配）
                const size_t pageCapacity = std::max(kMetalDefaultArenaPageSize, allocSize);
                id<MTLBuffer> newBuf = [device newBufferWithLength:pageCapacity
                    options:MTLResourceStorageModeShared];
                if (newBuf == nil)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "DynamicBufferPool: failed to allocate MTLBuffer page (%zu bytes) !", pageCapacity);
                    return false;
                }

                auto page = std::make_shared<BufferArenaPage>();
                page->mtlBuffer = newBuf;
                page->capacity = pageCapacity;
                page->cursor = allocSize;
                page->liveBufferRefs = 1;
                page->inFlightFrameRefs = 0;
                page->pool = weak_from_this();

                {
                    std::lock_guard<std::mutex> lock(mutex);
                    if (pageCapacity == kMetalDefaultArenaPageSize && currentPage == nullptr)
                    {
                        page->retiredFromCurrent = false;
                        currentPage = page;
                    }
                    else
                    {
                        page->retiredFromCurrent = true;
                    }
                }

                outPage = page;
                outOffset = 0;
                return true;
            }

            void addInFlightFrameRef(const std::shared_ptr<BufferArenaPage> &page)
            {
                if (page == nullptr)
                {
                    return;
                }
                std::lock_guard<std::mutex> lock(mutex);
                page->inFlightFrameRefs++;
            }

            void releaseLiveBufferRef(const std::shared_ptr<BufferArenaPage> &page)
            {
                if (page == nullptr)
                {
                    return;
                }
                std::lock_guard<std::mutex> lock(mutex);
                if (page->liveBufferRefs > 0)
                {
                    page->liveBufferRefs--;
                }
                maybeRecycleLocked(page);
            }

            void releaseInFlightFrameRef(const std::shared_ptr<BufferArenaPage> &page)
            {
                if (page == nullptr)
                {
                    return;
                }
                std::lock_guard<std::mutex> lock(mutex);
                if (page->inFlightFrameRefs > 0)
                {
                    page->inFlightFrameRefs--;
                }
                maybeRecycleLocked(page);
            }
        };

        struct BufferPoolToken
        {
            std::shared_ptr<BufferArenaPage> page;
        };

        void ReleaseBufferPoolToken(void *rawToken)
        {
            std::unique_ptr<BufferPoolToken> token(static_cast<BufferPoolToken *>(rawToken));
            if (token != nullptr && token->page != nullptr)
            {
                if (auto pool = token->page->pool.lock())
                {
                    pool->releaseLiveBufferRef(token->page);
                }
            }
        }

        struct FrameSlotData
        {
            bool                                            inUse {false};
            uint64_t                                        generation {0};
            std::vector<id<MTLBuffer>>                      retainedBuffers;
            std::vector<id<MTLTexture>>                     retainedTextures;
            std::vector<std::shared_ptr<BufferArenaPage>>   referencedPages;
        };

        /// 独立于 MetalContext::Impl 存活的三帧同步状态，供 addCompletedHandler 安全捕获
        struct FrameSyncState
        {
            dispatch_semaphore_t    semaphore {nil};
            std::mutex              mutex;
            std::condition_variable idleCV;
            FrameSlotData           slots[kMetalMaxFramesInFlight];
            uint32_t                availableSlotCount {kMetalMaxFramesInFlight};
            uint64_t                totalAcquires {0};
            uint64_t                totalReleases {0};
            uint64_t                completedCallbacks {0};
            uint64_t                completedErrorCallbacks {0};

            FrameSyncState()
            {
                semaphore = dispatch_semaphore_create(kMetalMaxFramesInFlight);
            }

            int32_t acquireFreeSlot()
            {
                std::lock_guard<std::mutex> lock(mutex);
                for (uint32_t i = 0; i < kMetalMaxFramesInFlight; ++i)
                {
                    if (!slots[i].inUse)
                    {
                        slots[i].inUse = true;
                        slots[i].generation++;
                        slots[i].retainedBuffers.clear();
                        slots[i].retainedTextures.clear();
                        slots[i].referencedPages.clear();
                        if (availableSlotCount > 0)
                        {
                            --availableSlotCount;
                        }
                        return static_cast<int32_t>(i);
                    }
                }
                return -1;
            }

            void releaseSlotAndTicket(uint32_t slotIndex, bool fromCompletionHandler, bool hadGpuError)
            {
                std::vector<id<MTLBuffer>> buffersToRelease;
                std::vector<id<MTLTexture>> texturesToRelease;
                std::vector<std::shared_ptr<BufferArenaPage>> pagesToRelease;
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    if (slotIndex < kMetalMaxFramesInFlight && slots[slotIndex].inUse)
                    {
                        buffersToRelease.swap(slots[slotIndex].retainedBuffers);
                        texturesToRelease.swap(slots[slotIndex].retainedTextures);
                        pagesToRelease.swap(slots[slotIndex].referencedPages);
                        slots[slotIndex].inUse = false;
                        ++availableSlotCount;
                    }
                    if (fromCompletionHandler)
                    {
                        ++completedCallbacks;
                        if (hadGpuError)
                        {
                            ++completedErrorCallbacks;
                        }
                    }
                }

                // 在锁外释放在途页与缓冲/纹理引用，避免持锁析构或嵌套锁
                for (const auto &page : pagesToRelease)
                {
                    if (page != nullptr)
                    {
                        if (auto pool = page->pool.lock())
                        {
                            pool->releaseInFlightFrameRef(page);
                        }
                    }
                }
                pagesToRelease.clear();
                texturesToRelease.clear();
                buffersToRelease.clear();

                // 先 signal 信号量，再递增 totalReleases 并唤醒等待排空者
                if (semaphore != nil)
                {
                    dispatch_semaphore_signal(semaphore);
                }

                {
                    std::lock_guard<std::mutex> lock(mutex);
                    ++totalReleases;
                }
                idleCV.notify_all();
            }

            void releaseTicketWithoutSlot()
            {
                if (semaphore != nil)
                {
                    dispatch_semaphore_signal(semaphore);
                }
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    ++totalReleases;
                }
                idleCV.notify_all();
            }
        };

        class ReadbackStagingPool;

        /// Shared Staging 缓冲租约：仅在请求已消费/废弃且 GPU 已完成使用（最后一个 shared_ptr 析构）时才归还至池
        struct ReadbackStagingLease
        {
            id<MTLBuffer>                        buffer {nil};
            std::weak_ptr<ReadbackStagingPool>   pool;

            ReadbackStagingLease(id<MTLBuffer> buf, const std::shared_ptr<ReadbackStagingPool> &owner)
                : buffer(buf)
                , pool(owner)
            {
            }

            ~ReadbackStagingLease();
        };

        /// 按容量分桶、限制缓存总量的 GPU Readback Shared Staging 缓冲池（线程安全、独立 shared_ptr 存活）
        class ReadbackStagingPool : public std::enable_shared_from_this<ReadbackStagingPool>
        {
        public:
            static size_t computeBucketSize(size_t requiredBytes, size_t maxAllowedBytes)
            {
                if (requiredBytes == 0 || maxAllowedBytes == 0 || requiredBytes > maxAllowedBytes)
                {
                    return 0;
                }

                constexpr size_t kPow2Threshold = 4ull * 1024ull * 1024ull;
                constexpr size_t kLargeAlign = 1ull * 1024ull * 1024ull;
                size_t bucket = kMetalReadbackMinBucketBytes;
                if (requiredBytes <= kPow2Threshold)
                {
                    while (bucket < requiredBytes)
                    {
                        if (bucket > std::numeric_limits<size_t>::max() / 2u)
                        {
                            bucket = requiredBytes;
                            break;
                        }
                        bucket *= 2u;
                    }
                }
                else
                {
                    const size_t rem = requiredBytes % kLargeAlign;
                    if (rem == 0)
                    {
                        bucket = requiredBytes;
                    }
                    else
                    {
                        const size_t add = kLargeAlign - rem;
                        bucket = (requiredBytes <= std::numeric_limits<size_t>::max() - add)
                            ? (requiredBytes + add) : requiredBytes;
                    }
                }

                if (bucket > maxAllowedBytes)
                {
                    const size_t rem4 = requiredBytes % 4u;
                    const size_t aligned4 = (rem4 == 0) ? requiredBytes
                        : ((requiredBytes <= std::numeric_limits<size_t>::max() - (4u - rem4))
                            ? (requiredBytes + (4u - rem4)) : requiredBytes);
                    bucket = (aligned4 <= maxAllowedBytes) ? aligned4 : requiredBytes;
                }
                return bucket;
            }

            std::shared_ptr<ReadbackStagingLease> acquire(id<MTLDevice> device,
                size_t requiredBytes, size_t maxAllowedBytes, bool &outPoolHit)
            {
                outPoolHit = false;
                if (device == nil || requiredBytes == 0 || requiredBytes > maxAllowedBytes)
                {
                    return nullptr;
                }

                const size_t bucketSize = computeBucketSize(requiredBytes, maxAllowedBytes);
                if (bucketSize == 0 || bucketSize > maxAllowedBytes)
                {
                    return nullptr;
                }

                id<MTLBuffer> reused = nil;
                {
                    std::lock_guard<std::mutex> lock(mMutex);
                    if (mClosed)
                    {
                        return nullptr;
                    }
                    auto it = mBuckets.find(bucketSize);
                    if (it != mBuckets.end() && !it->second.empty())
                    {
                        reused = it->second.back();
                        it->second.pop_back();
                        if (it->second.empty())
                        {
                            mBuckets.erase(it);
                        }
                        const size_t len = static_cast<size_t>(reused.length);
                        mPooledBytes = (mPooledBytes >= len) ? (mPooledBytes - len) : 0u;
                        outPoolHit = true;
                    }
                }

                if (reused != nil)
                {
                    return std::make_shared<ReadbackStagingLease>(reused, shared_from_this());
                }

                id<MTLBuffer> fresh = [device newBufferWithLength:bucketSize
                    options:MTLResourceStorageModeShared];
                if (fresh == nil)
                {
                    return nullptr;
                }
                fresh.label = @"T3D_ReadbackStaging";
                return std::make_shared<ReadbackStagingLease>(fresh, shared_from_this());
            }

            void recycle(id<MTLBuffer> buf)
            {
                if (buf == nil)
                {
                    return;
                }

                const size_t len = static_cast<size_t>(buf.length);
                if (len == 0 || len > kMetalReadbackMaxPooledBytes)
                {
                    return;
                }

                std::vector<id<MTLBuffer>> evicted;
                {
                    std::lock_guard<std::mutex> lock(mMutex);
                    if (mClosed)
                    {
                        return;
                    }

                    // 若归还后超出总缓存上限，从最大桶开始驱逐空闲块，绝不突破上限
                    while (mPooledBytes + len > kMetalReadbackMaxPooledBytes && !mBuckets.empty())
                    {
                        auto largestIt = std::prev(mBuckets.end());
                        id<MTLBuffer> victim = largestIt->second.back();
                        largestIt->second.pop_back();
                        if (largestIt->second.empty())
                        {
                            mBuckets.erase(largestIt);
                        }
                        const size_t victimLen = static_cast<size_t>(victim.length);
                        mPooledBytes = (mPooledBytes >= victimLen) ? (mPooledBytes - victimLen) : 0u;
                        evicted.push_back(victim);
                    }

                    if (mPooledBytes + len <= kMetalReadbackMaxPooledBytes)
                    {
                        mBuckets[len].push_back(buf);
                        mPooledBytes += len;
                    }
                }
                // 在锁外释放被驱逐的原生缓冲
                evicted.clear();
            }

            void clearIdle()
            {
                std::map<size_t, std::vector<id<MTLBuffer>>> toRelease;
                {
                    std::lock_guard<std::mutex> lock(mMutex);
                    toRelease.swap(mBuckets);
                    mPooledBytes = 0;
                }
                toRelease.clear();
            }

            void closeAndClear()
            {
                std::map<size_t, std::vector<id<MTLBuffer>>> toRelease;
                {
                    std::lock_guard<std::mutex> lock(mMutex);
                    mClosed = true;
                    toRelease.swap(mBuckets);
                    mPooledBytes = 0;
                }
                toRelease.clear();
            }

            size_t getPooledBytes() const
            {
                std::lock_guard<std::mutex> lock(mMutex);
                return mPooledBytes;
            }

        private:
            mutable std::mutex                             mMutex;
            bool                                           mClosed {false};
            size_t                                         mPooledBytes {0};
            std::map<size_t, std::vector<id<MTLBuffer>>>   mBuckets;
        };

        ReadbackStagingLease::~ReadbackStagingLease()
        {
            if (buffer != nil)
            {
                id<MTLBuffer> buf = buffer;
                buffer = nil;
                if (auto owner = pool.lock())
                {
                    owner->recycle(buf);
                }
            }
        }

        /// 单条 GPU 读回请求状态：强持有源资源当前版本、Shared staging 租约与所属 MTLCommandBuffer
        struct ReadbackRequestState
        {
            bool                                    isTexture {false};
            bool                                    recorded {false};
            bool                                    submitted {false};
            bool                                    simulateGpuError {false};
            std::atomic<bool>                       completed {false};
            std::atomic<bool>                       gpuError {false};
            std::atomic<int64_t>                    nativeErrorCode {0};

            RenderBufferPtr                         srcRenderBuffer;
            RHIResourcePtr                          srcRHIResource;
            id<MTLBuffer>                           retainedSrcBuffer {nil};
            id<MTLTexture>                          retainedSrcTexture {nil};
            std::shared_ptr<BufferArenaPage>        retainedArenaPage;

            std::shared_ptr<ReadbackStagingLease>   stagingLease;
            id<MTLCommandBuffer>                    commandBuffer {nil};

            size_t                                  stagingDataOffset {0};
            size_t                                  tightRowPitch {0};
            size_t                                  alignedRowPitch {0};
            size_t                                  tightSlicePitch {0};
            size_t                                  alignedSlicePitch {0};
            uint32_t                                copyRows {1};
            uint32_t                                copyDepth {1};
            size_t                                  totalBytes {0};
        };

        struct ReadbackSlot
        {
            uint32_t                                generation {1};
            bool                                    occupied {false};
            std::shared_ptr<ReadbackRequestState>   request;
        };

        /// 校验 ReadbackRegion 纹素坐标分量（拒绝 NaN/Inf、负数、非整数与溢出）
        inline bool ParseReadbackTexelCoord(Real val, uint32_t &out)
        {
            const double d = static_cast<double>(val);
            if (!std::isfinite(d) || d < 0.0 || std::floor(d) != d
                || d > static_cast<double>(std::numeric_limits<uint32_t>::max()))
            {
                return false;
            }
            out = static_cast<uint32_t>(d);
            return true;
        }

        /// 将 Metal 命令缓冲致命错误码映射为引擎设备丢失原因
        inline DeviceLostReason MapCommandBufferErrorToDeviceLostReason(NSInteger code)
        {
            switch (code)
            {
            case MTLCommandBufferErrorTimeout:
                return DeviceLostReason::kDeviceHung;
            case MTLCommandBufferErrorInternal:
            case MTLCommandBufferErrorPageFault:
                return DeviceLostReason::kDriverInternal;
            case MTLCommandBufferErrorAccessRevoked:
            case MTLCommandBufferErrorNotPermitted:
                return DeviceLostReason::kDeviceRemoved;
            case MTLCommandBufferErrorOutOfMemory:
                return DeviceLostReason::kOutOfMemory;
            default:
                return DeviceLostReason::kNone;
            }
        }

        bool ConsumeFault(bool &flag)
        {
            if (flag)
            {
                flag = false;
                return true;
            }
            return false;
        }

        MetalBufferVersionState *GetLinearBufferVersionState(const RHIResourcePtr &res)
        {
            if (res == nullptr)
            {
                return nullptr;
            }
            switch (res->getResourceType())
            {
            case RHIResource::ResourceType::kVertexBuffer:
                return &static_cast<MetalVertexBuffer *>(res.get())->getVersionState();
            case RHIResource::ResourceType::kIndexBuffer:
                return &static_cast<MetalIndexBuffer *>(res.get())->getVersionState();
            case RHIResource::ResourceType::kConstantBuffer:
                return &static_cast<MetalConstantBuffer *>(res.get())->getVersionState();
            case RHIResource::ResourceType::kStructuredBuffer:
                return &static_cast<MetalStructuredBuffer *>(res.get())->getVersionState();
            default:
                return nullptr;
            }
        }

        MetalTextureAccessTracker *GetTextureAccessTracker(const RHIResourcePtr &res)
        {
            if (res == nullptr)
            {
                return nullptr;
            }
            switch (res->getResourceType())
            {
            case RHIResource::ResourceType::kPixelBuffer1D:
                return &static_cast<MetalPixelBuffer1D *>(res.get())->getAccessTracker();
            case RHIResource::ResourceType::kPixelBuffer2D:
                return &static_cast<MetalPixelBuffer2D *>(res.get())->getAccessTracker();
            case RHIResource::ResourceType::kPixelBuffer3D:
                return &static_cast<MetalPixelBuffer3D *>(res.get())->getAccessTracker();
            case RHIResource::ResourceType::kPixelBufferCubemap:
                return &static_cast<MetalPixelBufferCubemap *>(res.get())->getAccessTracker();
            default:
                return nullptr;
            }
        }

        MetalTextureViewCache *GetTextureViewCache(const RHIResourcePtr &res)
        {
            if (res == nullptr)
            {
                return nullptr;
            }
            switch (res->getResourceType())
            {
            case RHIResource::ResourceType::kPixelBuffer1D:
                return &static_cast<MetalPixelBuffer1D *>(res.get())->getViewCache();
            case RHIResource::ResourceType::kPixelBuffer2D:
                return &static_cast<MetalPixelBuffer2D *>(res.get())->getViewCache();
            case RHIResource::ResourceType::kPixelBuffer3D:
                return &static_cast<MetalPixelBuffer3D *>(res.get())->getViewCache();
            case RHIResource::ResourceType::kPixelBufferCubemap:
                return &static_cast<MetalPixelBufferCubemap *>(res.get())->getViewCache();
            default:
                return nullptr;
            }
        }

        /// 防整数溢出的子资源展开（以剩余量校验 mipCount 与 sliceCount，避免 mipLevel + mipCount 回绕）
        bool ResolveSubresourceSafe(const TextureSubresource &sub,
            uint32_t totalMips, uint32_t totalSlices, TextureSubresource &out)
        {
            if (totalMips == 0 || totalSlices == 0)
            {
                return false;
            }
            if (sub.mipLevel >= totalMips || sub.firstSlice >= totalSlices)
            {
                return false;
            }
            const uint32_t remMips = totalMips - sub.mipLevel;
            const uint32_t remSlices = totalSlices - sub.firstSlice;
            const uint32_t mc = (sub.mipCount == 0) ? remMips : sub.mipCount;
            const uint32_t sc = (sub.sliceCount == 0) ? remSlices : sub.sliceCount;
            if (mc == 0 || sc == 0 || mc > remMips || sc > remSlices)
            {
                return false;
            }
            out.mipLevel = sub.mipLevel;
            out.mipCount = mc;
            out.firstSlice = sub.firstSlice;
            out.sliceCount = sc;
            return true;
        }

        inline bool SafeMulSize(size_t a, size_t b, size_t &out)
        {
            if (a != 0 && b > std::numeric_limits<size_t>::max() / a)
            {
                return false;
            }
            out = a * b;
            return true;
        }

        inline bool SafeAddSize(size_t a, size_t b, size_t &out)
        {
            if (a > std::numeric_limits<size_t>::max() - b)
            {
                return false;
            }
            out = a + b;
            return true;
        }

        inline bool AlignUpSize(size_t value, size_t alignment, size_t &outAligned)
        {
            if (alignment <= 1)
            {
                outAligned = value;
                return true;
            }
            const size_t rem = value % alignment;
            if (rem == 0)
            {
                outAligned = value;
                return true;
            }
            const size_t add = alignment - rem;
            if (value > std::numeric_limits<size_t>::max() - add)
            {
                return false;
            }
            outAligned = value + add;
            return true;
        }

        uint32_t GetMaxTextureDimension1D2D(id<MTLDevice> device)
        {
            if (device != nil)
            {
                if (@available(macOS 10.15, iOS 13.0, *))
                {
                    if ([device supportsFamily:MTLGPUFamilyApple3]
                        || [device supportsFamily:MTLGPUFamilyMac2])
                    {
                        return 16384u;
                    }
                }
            }
            return 8192u;
        }

        uint32_t GetMaxTextureDimension3D(id<MTLDevice> /*device*/)
        {
            return 2048u;
        }

        uint32_t GetMaxTextureArrayLength(id<MTLDevice> /*device*/)
        {
            return 2048u;
        }

        bool SupportsCubeTextureArray(id<MTLDevice> device)
        {
            if (device == nil)
            {
                return false;
            }
#if TARGET_OS_OSX
            return true;
#else
            if (@available(iOS 13.0, *))
            {
                return [device supportsFamily:MTLGPUFamilyApple4]
                    || [device supportsFamily:MTLGPUFamilyMac2];
            }
            return false;
#endif
        }

        bool SupportsDepthClipClamp(id<MTLDevice> device)
        {
            if (device == nil)
            {
                return false;
            }
            if (@available(macOS 10.11, iOS 11.0, *))
            {
#if TARGET_OS_OSX
                return true;
#else
                if (@available(iOS 13.0, *))
                {
                    return [device supportsFamily:MTLGPUFamilyApple4]
                        || [device supportsFamily:MTLGPUFamilyMac2];
                }
                return true;
#endif
            }
            return false;
        }

        const char *GetMTLTextureTypeName(MTLTextureType type)
        {
            switch (type)
            {
            case MTLTextureType1D:                  return "1D";
            case MTLTextureType1DArray:             return "1DArray";
            case MTLTextureType2D:                  return "2D";
            case MTLTextureType2DArray:             return "2DArray";
            case MTLTextureType2DMultisample:       return "2DMultisample";
            case MTLTextureTypeCube:                return "Cube";
            case MTLTextureTypeCubeArray:           return "CubeArray";
            case MTLTextureType3D:                  return "3D";
            default:                                return "Unknown";
            }
        }

        bool SelectTextureStorageAndUsage(
            id<MTLDevice> device,
            const RHICapabilities &caps,
            const char *funcName,
            PixelFormat format,
            MemoryType memType,
            Usage usage,
            uint32_t cpuAccess,
            uint32_t gpuAccess,
            MTLStorageMode &outStorage,
            MTLTextureUsage &outUsage)
        {
            if (device == nil)
            {
                return false;
            }

            if (memType != MemoryType::kBoth && memType != MemoryType::kRAM && memType != MemoryType::kVRAM)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "%s: unsupported memoryType (%u) for format [%s] !",
                    funcName, static_cast<uint32_t>(memType), PixelFormatUtil::getName(format));
                return false;
            }

            const bool isDepth = PixelFormatUtil::isDepthFormat(format);
            const bool isCompressed = PixelFormatUtil::isCompressed(format);
            const bool isSRGB = PixelFormatUtil::isSRGB(format);
            const bool wantsUAV = (gpuAccess & kGPUUnorderedAccess) != 0;

            if (wantsUAV)
            {
                if (!caps.supportsUnorderedAccess
                    || (caps.getFormatSupport(format) & kFormatSupportUnorderedAccess) == 0
                    || usage != Usage::kStatic
                    || isDepth
                    || isCompressed
                    || isSRGB)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "%s: UAV (kGPUUnorderedAccess) is not supported for format [%s] usage=%u !",
                        funcName, PixelFormatUtil::getName(format), static_cast<uint32_t>(usage));
                    return false;
                }
            }

            MTLStorageMode cpuAccessibleStorage = MTLStorageModeShared;
#if TARGET_OS_OSX
            if (@available(macOS 10.15, *))
            {
                if (![device hasUnifiedMemory])
                {
                    cpuAccessibleStorage = MTLStorageModeManaged;
                }
            }
#endif

            switch (usage)
            {
            case Usage::kImmutable:
                if ((cpuAccess & ~static_cast<uint32_t>(kCPURead)) != 0)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "%s: Usage::kImmutable only allows kCPUNone or kCPURead (got cpuAccess=%u) !",
                        funcName, cpuAccess);
                    return false;
                }
                outStorage = MTLStorageModePrivate;
                outUsage = isDepth
                    ? (MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead)
                    : MTLTextureUsageShaderRead;
                return true;

            case Usage::kStatic:
                if (isDepth)
                {
                    if ((cpuAccess & kCPUWrite) != 0)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "%s: depth texture format [%s] cannot be created with kCPUWrite !",
                            funcName, PixelFormatUtil::getName(format));
                        return false;
                    }
                    outStorage = MTLStorageModePrivate;
                    outUsage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
                    return true;
                }
                outStorage = ((cpuAccess & kCPUWrite) != 0) ? cpuAccessibleStorage : MTLStorageModePrivate;
                outUsage = MTLTextureUsageShaderRead;
                if (wantsUAV)
                {
                    outUsage |= MTLTextureUsageShaderWrite;
                }
                return true;

            case Usage::kDynamic:
                if (isDepth)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "%s: depth texture format [%s] cannot use Usage::kDynamic !",
                        funcName, PixelFormatUtil::getName(format));
                    return false;
                }
                if ((cpuAccess & kCPURead) != 0)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "%s: Usage::kDynamic cannot be combined with kCPURead !",
                        funcName);
                    return false;
                }
                if ((cpuAccess & kCPUWrite) != 0)
                {
                    outStorage = cpuAccessibleStorage;
                }
                else
                {
                    T3D_LOG_WARNING(LOG_TAG_METALRENDERER,
                        "%s: Usage::kDynamic with kCPUNone uses Private storage; prefer Usage::kStatic !",
                        funcName);
                    outStorage = MTLStorageModePrivate;
                }
                outUsage = MTLTextureUsageShaderRead;
                return true;

            case Usage::kCopy:
                if (isDepth)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "%s: depth texture format [%s] cannot use Usage::kCopy !",
                        funcName, PixelFormatUtil::getName(format));
                    return false;
                }
                if (cpuAccess == kCPUNone)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "%s: Usage::kCopy requires kCPURead or kCPUWrite !",
                        funcName);
                    return false;
                }
                outStorage = cpuAccessibleStorage;
                outUsage = MTLTextureUsageUnknown;
                return true;

            default:
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "%s: unsupported Usage (%u) !", funcName, static_cast<uint32_t>(usage));
                return false;
            }
        }

        struct VBSlot
        {
            MetalVertexBufferPtr resource;
            uint32_t             stride {0};
            uint32_t             offset {0};
        };

        struct CBSlot
        {
            MetalConstantBufferPtr resource;
            ConstantBufferRange    range {};
            uint32_t               offset {0};
        };

        struct TexSlot
        {
            RHIResourcePtr     resource;
            TextureSubresource subresource {};
            id<MTLTexture>     resolvedTex {nil};
            uint64_t           cachedResourceGen {0};
            const void        *cachedBaseTexPtr {nullptr};
        };

        struct BufSRVSlot
        {
            RenderBufferPtr resource;
        };

        struct UAVSlot
        {
            RenderBufferPtr    resource;
            TextureSubresource subresource {};
            id<MTLTexture>     resolvedTex {nil};
            uint32_t           initialCount {kKeepUAVCounter};
            bool               wroteExplicitCount {false};
        };

        struct StageBindings
        {
            CBSlot              cb[kMetalMaxConstantBufferSlots];
            TexSlot             tex[kMetalMaxTextureSlots];
            BufSRVSlot          srvBuf[kMetalMaxStructuredBufferSlots];
            UAVSlot             uav[kMetalMaxUnorderedAccessSlots];
            id<MTLSamplerState> sampler[kMetalMaxSamplerSlots] {nil};
            uint32_t            cbDirtyMask {0};
            uint32_t            texDirtyMask {0};
            uint32_t            srvBufDirtyMask {0};
            uint32_t            uavDirtyMask {0};
            uint32_t            samplerDirtyMask {0};

            void clearAll()
            {
                for (uint32_t i = 0; i < kMetalMaxConstantBufferSlots; ++i)
                {
                    cb[i] = CBSlot{};
                }
                for (uint32_t i = 0; i < kMetalMaxTextureSlots; ++i)
                {
                    tex[i] = TexSlot{};
                }
                for (uint32_t i = 0; i < kMetalMaxStructuredBufferSlots; ++i)
                {
                    srvBuf[i] = BufSRVSlot{};
                }
                for (uint32_t i = 0; i < kMetalMaxUnorderedAccessSlots; ++i)
                {
                    uav[i] = UAVSlot{};
                }
                for (uint32_t i = 0; i < kMetalMaxSamplerSlots; ++i)
                {
                    sampler[i] = nil;
                }
                cbDirtyMask = 0;
                texDirtyMask = 0;
                srvBufDirtyMask = 0;
                uavDirtyMask = 0;
                samplerDirtyMask = 0;
            }

            void markBoundTexturesDirty()
            {
                for (uint32_t i = 0; i < kMetalMaxTextureSlots; ++i)
                {
                    if (tex[i].resource != nullptr)
                    {
                        texDirtyMask |= (1u << i);
                    }
                }
            }

            void markBoundDirty()
            {
                cbDirtyMask = 0;
                for (uint32_t i = 0; i < kMetalMaxConstantBufferSlots; ++i)
                {
                    if (cb[i].resource != nullptr)
                    {
                        cbDirtyMask |= (1u << i);
                    }
                }
                texDirtyMask = 0;
                for (uint32_t i = 0; i < kMetalMaxTextureSlots; ++i)
                {
                    if (tex[i].resource != nullptr)
                    {
                        texDirtyMask |= (1u << i);
                    }
                }
                srvBufDirtyMask = 0;
                for (uint32_t i = 0; i < kMetalMaxStructuredBufferSlots; ++i)
                {
                    if (srvBuf[i].resource != nullptr)
                    {
                        srvBufDirtyMask |= (1u << i);
                    }
                }
                uavDirtyMask = 0;
                for (uint32_t i = 0; i < kMetalMaxUnorderedAccessSlots; ++i)
                {
                    if (uav[i].resource != nullptr)
                    {
                        uavDirtyMask |= (1u << i);
                    }
                }
                samplerDirtyMask = 0;
                for (uint32_t i = 0; i < kMetalMaxSamplerSlots; ++i)
                {
                    if (sampler[i] != nil)
                    {
                        samplerDirtyMask |= (1u << i);
                    }
                }
            }
        };

        inline void hashCombine(size_t &seed, size_t val)
        {
            seed ^= val + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
        }

        struct LibraryCacheKey
        {
            const void *devicePtr {nullptr};
            uint64_t    optionsKey {0};
            std::string source;

            bool operator==(const LibraryCacheKey &other) const
            {
                return devicePtr == other.devicePtr
                    && optionsKey == other.optionsKey
                    && source == other.source;
            }
        };

        struct LibraryCacheKeyHash
        {
            size_t operator()(const LibraryCacheKey &k) const
            {
                size_t h = std::hash<const void *>()(k.devicePtr);
                hashCombine(h, std::hash<uint64_t>()(k.optionsKey));
                hashCombine(h, std::hash<std::string>()(k.source));
                return h;
            }
        };

        struct CachedFunctionEntry
        {
            id<MTLFunction> function {nil};
            uint64_t        functionId {0};
        };

        struct CachedLibraryEntry
        {
            id<MTLLibrary> library {nil};
            std::unordered_map<std::string, CachedFunctionEntry> functions;
        };

        struct MetalPSOVertexAttrKey
        {
            uint32_t        index {0};
            MTLVertexFormat format {MTLVertexFormatInvalid};
            uint32_t        offset {0};
            uint32_t        bufferIndex {0};

            bool operator==(const MetalPSOVertexAttrKey &other) const
            {
                return index == other.index
                    && format == other.format
                    && offset == other.offset
                    && bufferIndex == other.bufferIndex;
            }
        };

        struct MetalPSOVertexLayoutKey
        {
            bool                  active {false};
            uint32_t              stride {0};
            MTLVertexStepFunction stepFunction {MTLVertexStepFunctionPerVertex};
            uint32_t              stepRate {1};

            bool operator==(const MetalPSOVertexLayoutKey &other) const
            {
                return active == other.active
                    && stride == other.stride
                    && stepFunction == other.stepFunction
                    && stepRate == other.stepRate;
            }
        };

        struct MetalPSORTBlendKey
        {
            bool              blendEnable {false};
            MTLBlendFactor    srcRGB {MTLBlendFactorOne};
            MTLBlendFactor    dstRGB {MTLBlendFactorZero};
            MTLBlendOperation opRGB {MTLBlendOperationAdd};
            MTLBlendFactor    srcAlpha {MTLBlendFactorOne};
            MTLBlendFactor    dstAlpha {MTLBlendFactorZero};
            MTLBlendOperation opAlpha {MTLBlendOperationAdd};
            MTLColorWriteMask writeMask {MTLColorWriteMaskAll};

            bool operator==(const MetalPSORTBlendKey &other) const
            {
                return blendEnable == other.blendEnable
                    && srcRGB == other.srcRGB
                    && dstRGB == other.dstRGB
                    && opRGB == other.opRGB
                    && srcAlpha == other.srcAlpha
                    && dstAlpha == other.dstAlpha
                    && opAlpha == other.opAlpha
                    && writeMask == other.writeMask;
            }
        };

        struct MetalPSOKey
        {
            uint64_t                vsFuncId {0};
            uint64_t                psFuncId {0};
            uint32_t                colorAttachmentCount {0};
            MTLPixelFormat          colorFormats[T3D_MAX_RENDER_TARGET] {};
            MTLPixelFormat          depthFormat {MTLPixelFormatInvalid};
            MTLPixelFormat          stencilFormat {MTLPixelFormatInvalid};
            uint32_t                sampleCount {1};
            bool                    alphaToCoverageEnable {false};
            bool                    independentBlendEnable {false};
            MetalPSORTBlendKey      rtBlends[T3D_MAX_RENDER_TARGET] {};
            uint32_t                vertexAttrCount {0};
            MetalPSOVertexAttrKey   vertexAttrs[kMetalMaxVertexAttributes] {};
            MetalPSOVertexLayoutKey vertexLayouts[kMetalMaxVertexBufferSlots] {};

            MetalPSOKey()
            {
                for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
                {
                    colorFormats[i] = MTLPixelFormatInvalid;
                }
            }

            bool operator==(const MetalPSOKey &other) const
            {
                if (vsFuncId != other.vsFuncId
                    || psFuncId != other.psFuncId
                    || colorAttachmentCount != other.colorAttachmentCount
                    || depthFormat != other.depthFormat
                    || stencilFormat != other.stencilFormat
                    || sampleCount != other.sampleCount
                    || alphaToCoverageEnable != other.alphaToCoverageEnable
                    || independentBlendEnable != other.independentBlendEnable
                    || vertexAttrCount != other.vertexAttrCount)
                {
                    return false;
                }

                for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
                {
                    if (colorFormats[i] != other.colorFormats[i] || !(rtBlends[i] == other.rtBlends[i]))
                    {
                        return false;
                    }
                }

                for (uint32_t i = 0; i < vertexAttrCount; ++i)
                {
                    if (!(vertexAttrs[i] == other.vertexAttrs[i]))
                    {
                        return false;
                    }
                }

                for (uint32_t i = 0; i < kMetalMaxVertexBufferSlots; ++i)
                {
                    if (!(vertexLayouts[i] == other.vertexLayouts[i]))
                    {
                        return false;
                    }
                }

                return true;
            }
        };

        struct MetalPSOKeyHash
        {
            size_t operator()(const MetalPSOKey &k) const
            {
                size_t h = std::hash<uint64_t>()(k.vsFuncId);
                hashCombine(h, std::hash<uint64_t>()(k.psFuncId));
                hashCombine(h, k.colorAttachmentCount);
                hashCombine(h, static_cast<size_t>(k.depthFormat));
                hashCombine(h, static_cast<size_t>(k.stencilFormat));
                hashCombine(h, k.sampleCount);
                hashCombine(h, k.alphaToCoverageEnable ? 1u : 0u);
                hashCombine(h, k.independentBlendEnable ? 1u : 0u);
                hashCombine(h, k.vertexAttrCount);

                for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
                {
                    hashCombine(h, static_cast<size_t>(k.colorFormats[i]));
                    const auto &b = k.rtBlends[i];
                    hashCombine(h, b.blendEnable ? 1u : 0u);
                    hashCombine(h, static_cast<size_t>(b.srcRGB));
                    hashCombine(h, static_cast<size_t>(b.dstRGB));
                    hashCombine(h, static_cast<size_t>(b.opRGB));
                    hashCombine(h, static_cast<size_t>(b.srcAlpha));
                    hashCombine(h, static_cast<size_t>(b.dstAlpha));
                    hashCombine(h, static_cast<size_t>(b.opAlpha));
                    hashCombine(h, static_cast<size_t>(b.writeMask));
                }

                for (uint32_t i = 0; i < k.vertexAttrCount; ++i)
                {
                    const auto &a = k.vertexAttrs[i];
                    hashCombine(h, a.index);
                    hashCombine(h, static_cast<size_t>(a.format));
                    hashCombine(h, a.offset);
                    hashCombine(h, a.bufferIndex);
                }

                for (uint32_t i = 0; i < kMetalMaxVertexBufferSlots; ++i)
                {
                    const auto &l = k.vertexLayouts[i];
                    hashCombine(h, l.active ? 1u : 0u);
                    hashCombine(h, l.stride);
                    hashCombine(h, static_cast<size_t>(l.stepFunction));
                    hashCombine(h, l.stepRate);
                }

                return h;
            }
        };

        struct MetalPSOEntry
        {
            id<MTLRenderPipelineState> pso {nil};
            id<MTLFunction>            vsKeepAlive {nil};
            id<MTLFunction>            psKeepAlive {nil};
        };

        const char *GetStageName(SHADER_STAGE stage)
        {
            switch (stage)
            {
            case SHADER_STAGE::kVertex:   return "Vertex";
            case SHADER_STAGE::kPixel:    return "Pixel";
            case SHADER_STAGE::kCompute:  return "Compute";
            case SHADER_STAGE::kGeometry: return "Geometry";
            case SHADER_STAGE::kHull:     return "Hull";
            case SHADER_STAGE::kDomain:   return "Domain";
            default:                      return "Unknown";
            }
        }

        bool IsDepthFormat(PixelFormat format)
        {
            return PixelFormatUtil::isDepthFormat(format);
        }

        /// Metal 没有 CheckFormatSupport 类查询接口，按 Metal Feature Set Tables
        /// 中 macOS / Apple GPU 共同支持的能力保守填表
        uint32_t GetMetalFormatSupport(id<MTLDevice> device, PixelFormat format)
        {
            const bool msaa = [device supportsTextureSampleCount:2]
                || [device supportsTextureSampleCount:4]
                || [device supportsTextureSampleCount:8];
            bool float32Filter = false;
            if (@available(macOS 11.0, iOS 14.0, *))
            {
                float32Filter = [device supports32BitFloatFiltering];
            }

            switch (format)
            {
            case PixelFormat::E_PF_R8_UNORM:
            case PixelFormat::E_PF_R8G8_UNORM:
            case PixelFormat::E_PF_R8G8B8A8:
            case PixelFormat::E_PF_B8G8R8A8:
            case PixelFormat::E_PF_R8G8B8X8:
            case PixelFormat::E_PF_B8G8R8X8:
            case PixelFormat::E_PF_R16_UNORM:
            case PixelFormat::E_PF_R16G16_UNORM:
            case PixelFormat::E_PF_R10G10B10A2_UNORM:
            case PixelFormat::E_PF_R16_FLOAT:
            case PixelFormat::E_PF_R16G16_FLOAT:
            case PixelFormat::E_PF_R16G16B16A16_FLOAT:
            case PixelFormat::E_PF_R11G11B10_FLOAT:
                return kFormatSupportTexture | kFormatSupportLinearFilter | kFormatSupportRenderTarget
                    | kFormatSupportBlend | kFormatSupportGenerateMips
                    | kFormatSupportUnorderedAccess | kFormatSupportTypedBuffer
                    | (msaa ? kFormatSupportMultisample : 0u);
            // sRGB 纹理没有 shaderWrite，不报告 UnorderedAccess
            case PixelFormat::E_PF_R8G8B8A8_SRGB:
            case PixelFormat::E_PF_B8G8R8A8_SRGB:
                return kFormatSupportTexture | kFormatSupportLinearFilter | kFormatSupportRenderTarget
                    | kFormatSupportBlend | kFormatSupportGenerateMips
                    | (msaa ? kFormatSupportMultisample : 0u);
#if TARGET_OS_OSX
            case PixelFormat::E_PF_BC1_UNORM:
            case PixelFormat::E_PF_BC1_SRGB:
            case PixelFormat::E_PF_BC2_UNORM:
            case PixelFormat::E_PF_BC2_SRGB:
            case PixelFormat::E_PF_BC3_UNORM:
            case PixelFormat::E_PF_BC3_SRGB:
            case PixelFormat::E_PF_BC4_UNORM:
            case PixelFormat::E_PF_BC4_SNORM:
            case PixelFormat::E_PF_BC5_UNORM:
            case PixelFormat::E_PF_BC5_SNORM:
            case PixelFormat::E_PF_BC6H_UF16:
            case PixelFormat::E_PF_BC6H_SF16:
            case PixelFormat::E_PF_BC7_UNORM:
            case PixelFormat::E_PF_BC7_SRGB:
                {
                    bool bc = true;
                    if (@available(macOS 11.0, *))
                    {
                        bc = [device supportsBCTextureCompression];
                    }
                    return bc ? (kFormatSupportTexture | kFormatSupportLinearFilter) : kFormatSupportNone;
                }
#endif
            case PixelFormat::E_PF_R32_FLOAT:
            case PixelFormat::E_PF_R32G32_FLOAT:
            case PixelFormat::E_PF_R32G32B32A32_FLOAT:
                return kFormatSupportTexture | kFormatSupportRenderTarget | kFormatSupportBlend
                    | kFormatSupportUnorderedAccess | kFormatSupportTypedBuffer
                    | (float32Filter ? (kFormatSupportLinearFilter | kFormatSupportGenerateMips) : 0u);
            case PixelFormat::E_PF_R8G8B8A8_UINT:
            case PixelFormat::E_PF_R16G16_UINT:
            case PixelFormat::E_PF_R32_UINT:
                return kFormatSupportTexture | kFormatSupportRenderTarget
                    | kFormatSupportUnorderedAccess | kFormatSupportTypedBuffer;
            case PixelFormat::E_PF_D24_UNORM_S8_UINT:
            case PixelFormat::E_PF_D32_FLOAT_S8X24_UINT:
            case PixelFormat::E_PF_D32_FLOAT:
            case PixelFormat::E_PF_D16_UNORM:
                return kFormatSupportTexture | kFormatSupportDepthStencil | (msaa ? kFormatSupportMultisample : 0u);
            default:
                // PALETTE8 / 16 位打包 / 24 位 RGB 没有对应的 MTLPixelFormat
                return kFormatSupportNone;
            }
        }

        bool HasStencil(MTLPixelFormat format)
        {
            return format == MTLPixelFormatDepth32Float_Stencil8
                || format == MTLPixelFormatDepth24Unorm_Stencil8;
        }

        bool IsDepthPixelFormat(MTLPixelFormat format)
        {
            return format == MTLPixelFormatDepth16Unorm
                || format == MTLPixelFormatDepth32Float
                || format == MTLPixelFormatDepth24Unorm_Stencil8
                || format == MTLPixelFormatDepth32Float_Stencil8;
        }

        bool IsIntegerPixelFormat(MTLPixelFormat format)
        {
            switch (format)
            {
            case MTLPixelFormatR8Uint:
            case MTLPixelFormatR8Sint:
            case MTLPixelFormatR16Uint:
            case MTLPixelFormatR16Sint:
            case MTLPixelFormatRG8Uint:
            case MTLPixelFormatRG8Sint:
            case MTLPixelFormatR32Uint:
            case MTLPixelFormatR32Sint:
            case MTLPixelFormatRG16Uint:
            case MTLPixelFormatRG16Sint:
            case MTLPixelFormatRGBA8Uint:
            case MTLPixelFormatRGBA8Sint:
            case MTLPixelFormatRGB10A2Uint:
            case MTLPixelFormatRG32Uint:
            case MTLPixelFormatRG32Sint:
            case MTLPixelFormatRGBA16Uint:
            case MTLPixelFormatRGBA16Sint:
            case MTLPixelFormatRGBA32Uint:
            case MTLPixelFormatRGBA32Sint:
                return true;
            default:
                return false;
            }
        }

        bool SupportsStoreAndMultisampleResolve(id<MTLDevice> device)
        {
            if (device == nil)
            {
                return false;
            }
            if (@available(macOS 10.15, iOS 13.0, *))
            {
                return [device supportsFamily:MTLGPUFamilyApple3]
                    || [device supportsFamily:MTLGPUFamilyMac2];
            }
            return true;
        }

        void PopulateShaderTextureSlots(MetalShader *shader, const char *code, size_t codeLen, SHADER_STAGE stage)
        {
            if (shader == nullptr)
            {
                return;
            }
            shader->clearTextureSlotInfos();
            shader->getBindingMap().clear();
            if (code == nullptr || codeLen == 0)
            {
                return;
            }
            MetalMSLReflectionDetail detail;
            if (T3D_SUCCEEDED(reflectMetalMSLDetail(code, codeLen, stage, detail)))
            {
                for (const auto &tex : detail.textures)
                {
                    shader->setTextureSlotInfo(tex.slot, tex.texType, tex.isMultisample, tex.isDepth, tex.is1DArray);
                    if (tex.writable)
                    {
                        if (tex.logicalSlot < kMetalMaxUnorderedAccessSlots)
                        {
                            MetalLogicalBinding &u = shader->getBindingMap().uav[tex.logicalSlot];
                            u.bound = true;
                            u.isTexture = true;
                            u.writable = true;
                            u.metalIndex = tex.slot;
                        }
                    }
                    else if (tex.logicalSlot < kMetalMaxTextureSlots)
                    {
                        MetalLogicalBinding &t = shader->getBindingMap().srvTexture[tex.logicalSlot];
                        t.bound = true;
                        t.isTexture = true;
                        t.metalIndex = tex.slot;
                    }
                }
                for (const auto &buf : detail.buffers)
                {
                    if (buf.slot < kMetalMaxConstantBufferSlots)
                    {
                        MetalLogicalBinding &cb = shader->getBindingMap().cb[buf.slot];
                        cb.bound = true;
                        cb.metalIndex = buf.slot;
                    }
                }
                for (const auto &dev : detail.deviceBuffers)
                {
                    if (dev.isCounter)
                    {
                        if (dev.logicalSlot < kMetalMaxUnorderedAccessSlots)
                        {
                            shader->getBindingMap().uav[dev.logicalSlot].hasCounter = true;
                            shader->getBindingMap().uav[dev.logicalSlot].counterMetalIndex = dev.metalSlot;
                        }
                        continue;
                    }
                    if (dev.writable)
                    {
                        if (dev.logicalSlot < kMetalMaxUnorderedAccessSlots)
                        {
                            MetalLogicalBinding &u = shader->getBindingMap().uav[dev.logicalSlot];
                            u.bound = true;
                            u.isTexture = false;
                            u.writable = true;
                            u.metalIndex = dev.metalSlot;
                        }
                    }
                    else if (dev.logicalSlot < kMetalMaxStructuredBufferSlots)
                    {
                        MetalLogicalBinding &s = shader->getBindingMap().srvBuffer[dev.logicalSlot];
                        s.bound = true;
                        s.isTexture = false;
                        s.metalIndex = dev.metalSlot;
                    }
                }
                for (const auto &samp : detail.samplers)
                {
                    if (samp.slot < kMetalMaxSamplerSlots)
                    {
                        MetalLogicalBinding &s = shader->getBindingMap().sampler[samp.slot];
                        s.bound = true;
                        s.metalIndex = samp.slot;
                    }
                }
            }
        }

        bool IsCompressedPixelFormat(MTLPixelFormat format)
        {
#if TARGET_OS_OSX
            switch (format)
            {
            case MTLPixelFormatBC1_RGBA:
            case MTLPixelFormatBC1_RGBA_sRGB:
            case MTLPixelFormatBC2_RGBA:
            case MTLPixelFormatBC2_RGBA_sRGB:
            case MTLPixelFormatBC3_RGBA:
            case MTLPixelFormatBC3_RGBA_sRGB:
            case MTLPixelFormatBC4_RUnorm:
            case MTLPixelFormatBC4_RSnorm:
            case MTLPixelFormatBC5_RGUnorm:
            case MTLPixelFormatBC5_RGSnorm:
            case MTLPixelFormatBC6H_RGBFloat:
            case MTLPixelFormatBC6H_RGBUfloat:
            case MTLPixelFormatBC7_RGBAUnorm:
            case MTLPixelFormatBC7_RGBAUnorm_sRGB:
                return true;
            default:
                break;
            }
#endif
            return false;
        }

        bool IsFloat32PixelFormat(MTLPixelFormat format)
        {
            return format == MTLPixelFormatR32Float
                || format == MTLPixelFormatRG32Float
                || format == MTLPixelFormatRGBA32Float;
        }

        bool IsSupportedBlitSampledSourceFormat(MTLPixelFormat format)
        {
            if (format == MTLPixelFormatInvalid
                || IsDepthPixelFormat(format)
                || IsIntegerPixelFormat(format))
            {
                return false;
            }
            return true;
        }

        bool IsSupportedBlitRenderTargetFormat(MTLPixelFormat format)
        {
            if (format == MTLPixelFormatInvalid
                || IsDepthPixelFormat(format)
                || IsIntegerPixelFormat(format)
                || IsCompressedPixelFormat(format))
            {
                return false;
            }
            return true;
        }

        bool SupportsLinearFilterForNativeFormat(id<MTLDevice> device, MTLPixelFormat format)
        {
            if (device == nil || !IsSupportedBlitSampledSourceFormat(format))
            {
                return false;
            }
            if (IsFloat32PixelFormat(format))
            {
                if (@available(macOS 11.0, iOS 14.0, *))
                {
                    return [device supports32BitFloatFiltering];
                }
                return false;
            }
            return true;
        }

        struct ResolvedTextureRange
        {
            id<MTLTexture>  root {nil};
            uint32_t        mipStart {0};
            uint32_t        mipCount {0};
            uint32_t        sliceStart {0};
            uint32_t        sliceCount {0};
        };

        bool AreTexturesAliased(id<MTLTexture> a, id<MTLTexture> b)
        {
            if (a == nil || b == nil)
            {
                return false;
            }
            id<MTLTexture> rootA = a;
            while (rootA.parentTexture != nil)
            {
                rootA = rootA.parentTexture;
            }
            id<MTLTexture> rootB = b;
            while (rootB.parentTexture != nil)
            {
                rootB = rootB.parentTexture;
            }
            return rootA == rootB;
        }

        uint32_t GetTextureTotalSlices(id<MTLTexture> tex)
        {
            if (tex == nil)
            {
                return 0;
            }
            if (tex.textureType == MTLTextureTypeCube || tex.textureType == MTLTextureTypeCubeArray)
            {
                return static_cast<uint32_t>(tex.arrayLength * 6);
            }
            return static_cast<uint32_t>(tex.arrayLength);
        }

        ResolvedTextureRange GetTextureEffectiveRange(id<MTLTexture> tex,
            uint32_t localMipStart, uint32_t localMipCount,
            uint32_t localSliceStart, uint32_t localSliceCount)
        {
            ResolvedTextureRange r;
            if (tex == nil || localMipCount == 0 || localSliceCount == 0)
            {
                return r;
            }
            uint32_t mipOffset = localMipStart;
            uint32_t sliceOffset = localSliceStart;
            id<MTLTexture> cur = tex;
            while (cur.parentTexture != nil)
            {
                mipOffset += static_cast<uint32_t>(cur.parentRelativeLevel);
                sliceOffset += static_cast<uint32_t>(cur.parentRelativeSlice);
                cur = cur.parentTexture;
            }
            r.root = cur;
            r.mipStart = mipOffset;
            r.mipCount = localMipCount;
            r.sliceStart = sliceOffset;
            r.sliceCount = localSliceCount;
            return r;
        }

        bool RangesOverlap(const ResolvedTextureRange &a, const ResolvedTextureRange &b)
        {
            if (a.root == nil || b.root == nil || a.root != b.root)
            {
                return false;
            }
            const bool mipOverlap = (a.mipStart < b.mipStart + b.mipCount)
                && (b.mipStart < a.mipStart + a.mipCount);
            const bool sliceOverlap = (a.sliceStart < b.sliceStart + b.sliceCount)
                && (b.sliceStart < a.sliceStart + a.sliceCount);
            return mipOverlap && sliceOverlap;
        }

        bool SupportsReadOnlyDepthStencil(id<MTLDevice> device)
        {
            if (device == nil)
            {
                return false;
            }
#if TARGET_OS_OSX
            if (@available(macOS 10.15, *))
            {
                // macOS Apple7+ (Apple Silicon) 与 Mac2 GPU 家族在单采样 D32 / Depth32Float_Stencil8 上
                // 支持只读深度模板测试与 PS 同绑采样（仅放行经过验证的安全组合）
                return [device supportsFamily:MTLGPUFamilyApple7]
                    || [device supportsFamily:MTLGPUFamilyMac2];
            }
            return false;
#else
            // iOS 尚未按 16 完成设备验证，保持关闭
            return false;
#endif
        }

        MTLDepthStencilDescriptor *BuildMTLDepthStencilDescriptor(
            const DepthStencilDesc &desc, uint32_t readOnlyMask)
        {
            const bool depthReadOnly = (readOnlyMask & kReadOnlyDepth) != 0;
            const bool stencilReadOnly = (readOnlyMask & kReadOnlyStencil) != 0;

            MTLDepthStencilDescriptor *dss = [[MTLDepthStencilDescriptor alloc] init];
            dss.depthCompareFunction = desc.DepthTestEnable
                ? MetalMapCompare(desc.DepthFunc) : MTLCompareFunctionAlways;
            dss.depthWriteEnabled = depthReadOnly ? NO : (desc.DepthWriteEnable ? YES : NO);

            if (desc.StencilEnable)
            {
                MTLStencilDescriptor *front = [[MTLStencilDescriptor alloc] init];
                front.stencilCompareFunction = MetalMapCompare(desc.FrontFace.StencilFunc);
                front.readMask = desc.StencilReadMask;
                if (stencilReadOnly)
                {
                    front.stencilFailureOperation = MTLStencilOperationKeep;
                    front.depthFailureOperation = MTLStencilOperationKeep;
                    front.depthStencilPassOperation = MTLStencilOperationKeep;
                    front.writeMask = 0;
                }
                else
                {
                    front.stencilFailureOperation = MetalMapStencilOp(desc.FrontFace.StencilFailOp);
                    front.depthFailureOperation = MetalMapStencilOp(desc.FrontFace.StencilDepthFailOp);
                    front.depthStencilPassOperation = MetalMapStencilOp(desc.FrontFace.StencilPassOp);
                    front.writeMask = desc.StencilWriteMask;
                }
                dss.frontFaceStencil = front;

                MTLStencilDescriptor *back = [[MTLStencilDescriptor alloc] init];
                back.stencilCompareFunction = MetalMapCompare(desc.BackFace.StencilFunc);
                back.readMask = desc.StencilReadMask;
                if (stencilReadOnly)
                {
                    back.stencilFailureOperation = MTLStencilOperationKeep;
                    back.depthFailureOperation = MTLStencilOperationKeep;
                    back.depthStencilPassOperation = MTLStencilOperationKeep;
                    back.writeMask = 0;
                }
                else
                {
                    back.stencilFailureOperation = MetalMapStencilOp(desc.BackFace.StencilFailOp);
                    back.depthFailureOperation = MetalMapStencilOp(desc.BackFace.StencilDepthFailOp);
                    back.depthStencilPassOperation = MetalMapStencilOp(desc.BackFace.StencilPassOp);
                    back.writeMask = desc.StencilWriteMask;
                }
                dss.backFaceStencil = back;
            }

            return dss;
        }

        /// 按 T3DRenderConstant.h 契约计算子资源 SRV 视图目标类型（不合法组合返回 false）
        bool DetermineSRVViewTextureType(MTLTextureType baseType, bool fullSlices, MTLTextureType &outViewType)
        {
            switch (baseType)
            {
            case MTLTextureType1D:
                outViewType = MTLTextureType1D;
                return true;
            case MTLTextureType1DArray:
                outViewType = MTLTextureType1DArray;
                return true;
            case MTLTextureType2D:
                outViewType = MTLTextureType2D;
                return true;
            case MTLTextureType2DMultisample:
                outViewType = MTLTextureType2DMultisample;
                return fullSlices;
            case MTLTextureType2DArray:
                // 即使只选单层，仍保持 2DArray 视图，不降级为 2D
                outViewType = MTLTextureType2DArray;
                return true;
            case MTLTextureType3D:
                // 3D 纹理仅支持选 mip，不把 Z 切片视为数组层
                outViewType = MTLTextureType3D;
                return fullSlices;
            case MTLTextureTypeCube:
                // 选中全部 6 面保留 Cube（含仅选部分 mip）；选部分面统一为 2DArray，单面也不降为 2D
                outViewType = fullSlices ? MTLTextureTypeCube : MTLTextureType2DArray;
                return true;
            case MTLTextureTypeCubeArray:
                // 选中全部层保留 CubeArray；选部分层（含 6 面子集）统一为 2DArray
                outViewType = fullSlices ? MTLTextureTypeCubeArray : MTLTextureType2DArray;
                return true;
            default:
                return false;
            }
        }

        bool MatchesShaderTextureSlot(id<MTLTexture> viewTex, const MetalShaderTextureSlotInfo &slotInfo, bool texIsDepth)
        {
            if (viewTex == nil || !slotInfo.bound)
            {
                return true;
            }
            const MTLTextureType vt = viewTex.textureType;
            const bool viewIsMS = (vt == MTLTextureType2DMultisample || vt == MTLTextureType2DMultisampleArray);
            if (viewIsMS != slotInfo.isMultisample)
            {
                return false;
            }
            if (slotInfo.isDepth && !texIsDepth)
            {
                return false;
            }
            switch (slotInfo.texType)
            {
            case TEXTURE_TYPE::TT_1D:
                return slotInfo.is1DArray ? (vt == MTLTextureType1DArray) : (vt == MTLTextureType1D);
            case TEXTURE_TYPE::TT_2D:
                return slotInfo.isMultisample ? (vt == MTLTextureType2DMultisample) : (vt == MTLTextureType2D);
            case TEXTURE_TYPE::TT_2D_ARRAY:
                return slotInfo.isMultisample ? (vt == MTLTextureType2DMultisampleArray) : (vt == MTLTextureType2DArray);
            case TEXTURE_TYPE::TT_3D:
                return vt == MTLTextureType3D;
            case TEXTURE_TYPE::TT_CUBE:
                return vt == MTLTextureTypeCube;
            case TEXTURE_TYPE::TT_CUBE_ARRAY:
                return vt == MTLTextureTypeCubeArray;
            default:
                return false;
            }
        }

        /// 按展开后的子资源范围复用原纹理或从资源缓存获取/创建受限 SRV 视图
        TResult ResolveOrCreateSRVTextureView(
            const RHIResourcePtr &res,
            id<MTLTexture> baseTex,
            uint32_t targetSlot,
            const TextureSubresource &sub,
            const char *stageLabel,
            uint32_t slot,
            MetalDiagnostics &diag,
            MetalFaultInjectionConfig &faultInject,
            __strong id<MTLTexture> &outView)
        {
            outView = nil;
            if (baseTex == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "SRV rejected (%s slot %u): base MTLTexture is nil !", stageLabel, slot);
                return T3D_ERR_INVALID_POINTER;
            }

            const uint32_t totalMips = static_cast<uint32_t>(baseTex.mipmapLevelCount);
            const uint32_t totalSlices = GetTextureTotalSlices(baseTex);
            TextureSubresource resolved {};
            if (!ResolveSubresourceSafe(sub, totalMips, totalSlices, resolved))
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "SRV rejected (%s slot %u): subresource (mip=%u+%u, slice=%u+%u) out of bounds for %s (mips=%u, slices=%u) !",
                    stageLabel, slot, sub.mipLevel, sub.mipCount, sub.firstSlice, sub.sliceCount,
                    GetMTLTextureTypeName(baseTex.textureType), totalMips, totalSlices);
                return T3D_ERR_OUT_OF_BOUND;
            }

            const bool fullMips = (resolved.mipLevel == 0 && resolved.mipCount == totalMips);
            const bool fullSlices = (resolved.firstSlice == 0 && resolved.sliceCount == totalSlices);

            MTLTextureType viewType = baseTex.textureType;
            if (!DetermineSRVViewTextureType(baseTex.textureType, fullSlices, viewType))
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "SRV rejected (%s slot %u): unsupported native view combination for base type %s (mip=%u+%u, slice=%u+%u) !",
                    stageLabel, slot, GetMTLTextureTypeName(baseTex.textureType),
                    resolved.mipLevel, resolved.mipCount, resolved.firstSlice, resolved.sliceCount);
                return T3D_ERR_INVALID_PARAM;
            }

            if (fullMips && fullSlices && viewType == baseTex.textureType)
            {
                outView = baseTex;
                diag.srvViewReusesOriginal++;
                return T3D_OK;
            }

            // MSAA 纹理仅支持全范围，不创建子资源视图
            if (baseTex.sampleCount > 1)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "SRV rejected (%s slot %u): multisample texture cannot create restricted subresource view !",
                    stageLabel, slot);
                return T3D_ERR_INVALID_PARAM;
            }

            MetalTextureViewCache *cache = GetTextureViewCache(res);
            MetalTextureViewKey key {};
            key.resourceGeneration = (cache != nullptr) ? cache->getResourceGeneration() : 0;
            key.targetSlot = targetSlot;
            key.mtlTextureType = static_cast<uint32_t>(viewType);
            key.mtlPixelFormat = static_cast<uint32_t>(baseTex.pixelFormat);
            key.resolvedRange = resolved;

            if (cache != nullptr)
            {
                void *cachedPtr = cache->find(key);
                if (cachedPtr != nullptr)
                {
                    outView = (__bridge id<MTLTexture>)cachedPtr;
                    diag.srvViewCacheHits++;
                    return T3D_OK;
                }
            }

            diag.srvViewCacheMisses++;
            id<MTLTexture> view = nil;
            if (!ConsumeFault(faultInject.failTextureViewCreation))
            {
                view = [baseTex newTextureViewWithPixelFormat:baseTex.pixelFormat
                    textureType:viewType
                    levels:NSMakeRange(resolved.mipLevel, resolved.mipCount)
                    slices:NSMakeRange(resolved.firstSlice, resolved.sliceCount)];
            }
            if (view == nil
                || view.textureType != viewType
                || view.pixelFormat != baseTex.pixelFormat
                || view.mipmapLevelCount != resolved.mipCount
                || GetTextureTotalSlices(view) != resolved.sliceCount)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "SRV rejected (%s slot %u): newTextureViewWithPixelFormat failed for %s -> %s (mip=%u+%u, slice=%u+%u, fmt=%lu) !",
                    stageLabel, slot, GetMTLTextureTypeName(baseTex.textureType),
                    GetMTLTextureTypeName(viewType), resolved.mipLevel, resolved.mipCount,
                    resolved.firstSlice, resolved.sliceCount, (unsigned long)baseTex.pixelFormat);
                return T3D_ERR_METAL_TEXTURE;
            }

            if (cache != nullptr)
            {
                cache->insert(key, (__bridge void *)view);
            }
            diag.srvViewCreations++;
            outView = view;
            return T3D_OK;
        }

        /// 校验单层渲染目标附件子资源（忽略 mipCount 并规范为 1，拒绝多层或越界）
        TResult ResolveSingleLayerAttachmentSubresource(
            id<MTLTexture> tex,
            const TextureSubresource &sub,
            const char *attachLabel,
            uint32_t &outLevel,
            uint32_t &outSlice)
        {
            outLevel = 0;
            outSlice = 0;
            if (tex == nil)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            const uint32_t totalMips = static_cast<uint32_t>(tex.mipmapLevelCount);
            const uint32_t totalSlices = GetTextureTotalSlices(tex);
            if (totalMips == 0 || totalSlices == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "setRenderTarget: %s has zero mip levels (%u) or slices (%u) !",
                    attachLabel, totalMips, totalSlices);
                return T3D_ERR_INVALID_PARAM;
            }

            // 附件只用 mipLevel，忽略 mipCount，先校验 mip 起点并将级数规范为 1
            if (sub.mipLevel >= totalMips)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "setRenderTarget: %s mipLevel=%u out of bounds (totalMips=%u) !",
                    attachLabel, sub.mipLevel, totalMips);
                return T3D_ERR_OUT_OF_BOUND;
            }
            if (sub.firstSlice >= totalSlices)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "setRenderTarget: %s firstSlice=%u out of bounds (totalSlices=%u) !",
                    attachLabel, sub.firstSlice, totalSlices);
                return T3D_ERR_OUT_OF_BOUND;
            }

            const uint32_t remSlices = totalSlices - sub.firstSlice;
            const uint32_t resolvedSliceCount = (sub.sliceCount == 0) ? remSlices : sub.sliceCount;
            if (resolvedSliceCount == 0 || resolvedSliceCount > remSlices)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "setRenderTarget: %s slice range [%u, +%u) exceeds totalSlices=%u !",
                    attachLabel, sub.firstSlice, sub.sliceCount, totalSlices);
                return T3D_ERR_OUT_OF_BOUND;
            }

            // supportsLayeredRendering 为 false：选中多层（含数组/Cube 默认全层）明确拒绝，不得偷选首层
            if (resolvedSliceCount != 1)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "setRenderTarget: %s selects %u slices (firstSlice=%u, totalSlices=%u), "
                    "but layered rendering is not supported on Metal; mount one slice at a time via TextureSubresource::slice(s, mip) !",
                    attachLabel, resolvedSliceCount, sub.firstSlice, totalSlices);
                return T3D_ERR_INVALID_PARAM;
            }

            outLevel = sub.mipLevel;
            outSlice = sub.firstSlice;
            return T3D_OK;
        }

        bool ValidateFiniteNonNegativeInteger(Real value, uint32_t &outValue)
        {
            const double d = static_cast<double>(value);
            if (!std::isfinite(d) || d < 0.0 || std::trunc(d) != d
                || d > static_cast<double>(std::numeric_limits<uint32_t>::max()))
            {
                return false;
            }
            outValue = static_cast<uint32_t>(d);
            return true;
        }

        enum class BlitSourceKind : uint8_t
        {
            k2D = 0,
            k2DArray = 1
        };

        enum class BlitFilterVariant : uint8_t
        {
            kLinear = 0,
            kPoint = 1
        };

        struct MetalBlitPSOKey
        {
            BlitSourceKind      srcKind {BlitSourceKind::k2D};
            BlitFilterVariant   filter {BlitFilterVariant::kLinear};
            MTLPixelFormat      dstFormat {MTLPixelFormatInvalid};
            uint32_t            dstSampleCount {1};

            bool operator==(const MetalBlitPSOKey &other) const
            {
                return srcKind == other.srcKind
                    && filter == other.filter
                    && dstFormat == other.dstFormat
                    && dstSampleCount == other.dstSampleCount;
            }
        };

        struct MetalBlitPSOKeyHash
        {
            size_t operator()(const MetalBlitPSOKey &k) const
            {
                size_t h = static_cast<size_t>(k.srcKind);
                hashCombine(h, static_cast<size_t>(k.filter));
                hashCombine(h, static_cast<size_t>(k.dstFormat));
                hashCombine(h, static_cast<size_t>(k.dstSampleCount));
                return h;
            }
        };

        struct alignas(16) MetalBlitUniforms
        {
            float       dstOrigin[2];
            float       invDstSize[2];
            float       srcOrigin[2];
            float       srcSize[2];
            float       invSrcMipSize[2];
            float       uvMin[2];
            float       uvMax[2];
            uint32_t    srcMip;
            uint32_t    srcSlice;
        };

        MetalPixelBuffer2D *GetMetalPB2D(Texture *texture)
        {
            if (texture == nullptr || texture->getPixelBuffer() == nullptr)
            {
                return nullptr;
            }

            RHIResource *res = texture->getPixelBuffer()->getRHIResource().get();
            if (res == nullptr || res->getResourceType() != RHIResource::ResourceType::kPixelBuffer2D)
            {
                return nullptr;
            }

            return static_cast<MetalPixelBuffer2D *>(res);
        }

        id<MTLTexture> GetNativeTexture(Texture *texture)
        {
            if (texture == nullptr || texture->getPixelBuffer() == nullptr)
            {
                return nil;
            }
            RHIResource *res = texture->getPixelBuffer()->getRHIResource().get();
            if (res == nullptr || res->getNativeObject() == nullptr)
            {
                return nil;
            }
            return (__bridge id<MTLTexture>)res->getNativeObject();
        }
    }

    struct MetalContext::Impl
    {
        id<MTLDevice>               device {nil};
        id<MTLCommandQueue>         queue {nil};
        id<MTLCommandBuffer>        cmd {nil};
        id<MTLRenderCommandEncoder> encoder {nil};
        id<MTLComputeCommandEncoder> computeEncoder {nil};
        id<MTLTexture>              currentColors[T3D_MAX_RENDER_TARGET] {nil};
        id<MTLTexture>              currentResolves[T3D_MAX_RENDER_TARGET] {nil};
        MetalPixelBuffer2DPtr       currentColorPBs[T3D_MAX_RENDER_TARGET];
        uint32_t                    currentColorLevels[T3D_MAX_RENDER_TARGET] {};
        uint32_t                    currentColorSlices[T3D_MAX_RENDER_TARGET] {};
        bool                        activeColorResolvesInPass[T3D_MAX_RENDER_TARGET] {};
        uint32_t                    currentColorCount {0};
        id<MTLTexture>              currentDepth {nil};
        MetalPixelBuffer2DPtr       currentDepthPB;
        uint32_t                    currentDepthLevel {0};
        uint32_t                    currentDepthSlice {0};
        uint32_t                    currentDepthStencilReadOnly {kDepthStencilWritable};
        MetalDepthStencilStatePtr   defaultDepthState;

        MetalWindowPtr              defaultWindow;
        MetalWindowPtr              window;
        MetalWindowPtr              activePassWindow;
        bool                        activePassWindowResolves {false};
        std::vector<MetalWindowPtr> framePresentedWindows;
        RenderTargetPtr             currentRT;
        bool                        currentRTInvalidatedByResize {false};
        MetalBlendStatePtr          blendState;
        MetalRasterizerStatePtr     rasterState;
        MetalDepthStencilStatePtr   depthState;
        bool                        depthStateBoundInvalid {false};
        bool                        encoderDSSValid {false};
        bool                        currentDrawHasSimultaneousReadOnlyDepthSRV {false};
        MetalVertexDeclarationPtr   vertexDecl;
        MetalVertexShaderPtr        vs;
        MetalPixelShaderPtr         ps;
        bool                        vsBoundInvalid {false};
        bool                        psBoundInvalid {false};
        MetalIndexBufferPtr         ib;

        VBSlot                      vb[kMetalMaxVertexBufferSlots];
        uint32_t                    vbDirtyMask {0};
        StageBindings               vsBindings;
        StageBindings               psBindings;
        StageBindings               csBindings;
        MetalComputeShaderPtr       cs;
        bool                        csBoundInvalid {false};
        std::unordered_map<std::string, id<MTLComputePipelineState>> clearPsoCache;

        PrimitiveType               primitive {PrimitiveType::kTriangleList};
        Viewport                    viewport {};
        int32_t                     scissorX {0};
        int32_t                     scissorY {0};
        uint32_t                    scissorWidth {0};
        uint32_t                    scissorHeight {0};
        bool                        hasScissor {false};
        bool                        scissorEmpty {false};
        /// setBlendConstant 设置的混合常量，每个新 encoder 都要重新设置，reset() 不清空
        float                       blendConstant[4] {0.0f, 0.0f, 0.0f, 0.0f};

        MTLClearColor               clearColors[T3D_MAX_RENDER_TARGET] {};
        double                      clearDepth {1.0};
        uint32_t                    clearStencil {0};
        bool                        pendingColorClears[T3D_MAX_RENDER_TARGET] {};
        bool                        pendingDepthClear {false};
        bool                        pendingStencilClear {false};

        MTLPixelFormat              colorFormats[T3D_MAX_RENDER_TARGET] {};
        uint32_t                    activeColorAttachmentCount {0};
        MTLPixelFormat              depthFormat {MTLPixelFormatInvalid};
        MTLPixelFormat              stencilFormat {MTLPixelFormatInvalid};
        uint32_t                    activeSampleCount {1};
        uint32_t                    activeTargetWidth {0};
        uint32_t                    activeTargetHeight {0};

        /// 三帧同步与动态缓冲版本池（独立 shared_ptr 存活以供异步完成回调安全访问）
        std::shared_ptr<FrameSyncState>             frameSync {std::make_shared<FrameSyncState>()};
        std::shared_ptr<DynamicBufferPool>          dynamicPool {std::make_shared<DynamicBufferPool>()};
        std::shared_ptr<ReadbackStagingPool>        readbackStagingPool {std::make_shared<ReadbackStagingPool>()};
        std::vector<ReadbackSlot>                   readbackSlots;
        std::vector<uint32_t>                       freeReadbackSlots;
        std::vector<std::shared_ptr<ReadbackRequestState>> currentFrameReadbacks;

        /// GPU 查询资源与状态（按在途帧槽隔离 visibilityResultBuffer / MTLCounterSampleBuffer）
        QueryFrameSlotResources                     queryFrameSlots[kMetalMaxFramesInFlight];
        id<MTLCounterSet>                           timestampCounterSet {nil};
        id<MTLFence>                                timestampFence {nil};
        id<MTLBuffer>                               timestampDummySrc {nil};
        id<MTLBuffer>                               timestampDummyDst {nil};
        bool                                        timestampFenceUpdatedInCmd {false};
        bool                                        timestampFencePendingForRender {false};
        bool                                        timestampSupportsStageBoundary {false};
        bool                                        timestampSupportsDrawBoundary {false};
        bool                                        timestampSupportsBlitBoundary {false};
        bool                                        timestampSupportsDispatchBoundary {false};
        TimestampSamplingPath                       timestampPath {TimestampSamplingPath::kDisabled};
        bool                                        visibilityBuffersReady {false};
        ActiveOcclusionState                        activeOcclusion {};
        std::vector<IssuedQueryRecord>              currentFrameQueries;
        std::vector<id<MTLCommandBuffer>>           submittedQueryCmds;
        std::shared_ptr<QueryPublishQueue>          queryPublishQueue {std::make_shared<QueryPublishQueue>()};
        std::shared_ptr<TimestampCalibrator>        timestampCalibrator {std::make_shared<TimestampCalibrator>()};
        uint64_t                                    nextQueryIssueOrder {0};

        uint32_t effectiveVisibilitySlotLimit(uint32_t capacity) const
        {
            if (faultInject.overrideVisibilitySlotsPerFrame > 0
                && faultInject.overrideVisibilitySlotsPerFrame < capacity)
            {
                return faultInject.overrideVisibilitySlotsPerFrame;
            }
            return capacity;
        }

        uint32_t effectiveTimestampSlotLimit(uint32_t capacity) const
        {
            if (faultInject.overrideTimestampSlotsPerFrame > 0
                && faultInject.overrideTimestampSlotsPerFrame < capacity)
            {
                return faultInject.overrideTimestampSlotsPerFrame;
            }
            return capacity;
        }

        bool                                        frameActive {false};
        bool                                        frameTicketHeld {false};
        int32_t                                     activeFrameSlot {-1};

        ReadbackHandle allocateReadbackSlot(const std::shared_ptr<ReadbackRequestState> &req, bool &outReused)
        {
            outReused = false;
            if (req == nullptr)
            {
                return ReadbackHandle::invalid();
            }

            uint32_t idx = 0xFFFFFFFFu;
            if (!freeReadbackSlots.empty())
            {
                idx = freeReadbackSlots.back();
                freeReadbackSlots.pop_back();
                outReused = true;
            }
            else
            {
                if (readbackSlots.size() >= kMetalMaxPendingReadbacks
                    || readbackSlots.size() >= 0xFFFFFFFFu)
                {
                    return ReadbackHandle::invalid();
                }
                idx = static_cast<uint32_t>(readbackSlots.size());
                readbackSlots.emplace_back();
            }

            ReadbackSlot &slot = readbackSlots[idx];
            if (slot.generation == 0)
            {
                slot.generation = 1;
            }
            slot.occupied = true;
            slot.request = req;

            ReadbackHandle h;
            h.generation = slot.generation;
            h.index = idx;
            return h;
        }

        void releaseReadbackSlot(uint32_t idx)
        {
            if (idx >= readbackSlots.size())
            {
                return;
            }
            ReadbackSlot &slot = readbackSlots[idx];
            if (!slot.occupied)
            {
                return;
            }
            slot.occupied = false;
            slot.request.reset();
            ++slot.generation;
            if (slot.generation == 0)
            {
                slot.generation = 1;
            }
            freeReadbackSlots.push_back(idx);
        }

        /// 测试侧故障注入与 present 前采集钩子（仅限 Metal 探针配置）
        MetalFaultInjectionConfig           faultInject {};
        MetalPrePresentCallback             prePresentCallback {nullptr};
        void                                *prePresentUserData {nullptr};

        bool hasPendingColorClear() const
        {
            for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
            {
                if (pendingColorClears[i])
                    return true;
            }
            return false;
        }

        bool hasAnyPendingClear() const
        {
            return hasPendingColorClear() || pendingDepthClear || pendingStencilClear;
        }

        void clearPendingColorFlags()
        {
            for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
            {
                pendingColorClears[i] = false;
            }
        }

        void clearAllPendingClears()
        {
            clearPendingColorFlags();
            pendingDepthClear = false;
            pendingStencilClear = false;
        }

        bool isCurrentReadOnlyMaskDesynced() const
        {
            return currentRT != nullptr
                && currentRT->getDepthStencilReadOnly() != currentDepthStencilReadOnly;
        }

        void markBoundVBDirty()
        {
            vbDirtyMask = 0;
            for (uint32_t i = 0; i < kMetalMaxVertexBufferSlots; ++i)
            {
                if (vb[i].resource != nullptr)
                {
                    vbDirtyMask |= (1u << i);
                }
            }
        }

        void markBufferUsedInCurrentFrame(MetalBufferVersionState &verState)
        {
            if (!frameActive || activeFrameSlot < 0 || frameSync == nullptr)
            {
                return;
            }

            const uint32_t slotIdx = static_cast<uint32_t>(activeFrameSlot);
            std::shared_ptr<BufferArenaPage> newPageToTrack;

            {
                std::lock_guard<std::mutex> lock(frameSync->mutex);
                FrameSlotData &slot = frameSync->slots[slotIdx];
                if (!slot.inUse)
                {
                    return;
                }
                verState.markUsedInSlot(slotIdx, slot.generation);

                if (verState.getPoolToken() != nullptr)
                {
                    BufferPoolToken *tok = static_cast<BufferPoolToken *>(verState.getPoolToken());
                    if (tok->page != nullptr)
                    {
                        bool alreadyTracked = false;
                        for (const auto &p : slot.referencedPages)
                        {
                            if (p.get() == tok->page.get())
                            {
                                alreadyTracked = true;
                                break;
                            }
                        }
                        if (!alreadyTracked)
                        {
                            slot.referencedPages.push_back(tok->page);
                            newPageToTrack = tok->page;
                        }
                    }
                }
                else if (verState.getNativeObject() != nullptr)
                {
                    id<MTLBuffer> buf = (__bridge id<MTLBuffer>)verState.getNativeObject();
                    if (buf != nil)
                    {
                        bool alreadyRetained = false;
                        for (id<MTLBuffer> existing : slot.retainedBuffers)
                        {
                            if (existing == buf)
                            {
                                alreadyRetained = true;
                                break;
                            }
                        }
                        if (!alreadyRetained)
                        {
                            slot.retainedBuffers.push_back(buf);
                        }
                    }
                }
            }

            if (newPageToTrack != nullptr && dynamicPool != nullptr)
            {
                dynamicPool->addInFlightFrameRef(newPageToTrack);
            }
        }

        void retainBufferInCurrentFrame(id<MTLBuffer> buf)
        {
            if (buf == nil || !frameActive || activeFrameSlot < 0
                || activeFrameSlot >= static_cast<int32_t>(kMetalMaxFramesInFlight)
                || frameSync == nullptr)
            {
                return;
            }

            const uint32_t slotIdx = static_cast<uint32_t>(activeFrameSlot);
            std::lock_guard<std::mutex> lock(frameSync->mutex);
            FrameSlotData &slot = frameSync->slots[slotIdx];
            if (!slot.inUse)
            {
                return;
            }
            for (id<MTLBuffer> existing : slot.retainedBuffers)
            {
                if (existing == buf)
                {
                    return;
                }
            }
            slot.retainedBuffers.push_back(buf);
        }

        void retainTextureInCurrentFrame(id<MTLTexture> tex)
        {
            if (tex == nil || !frameActive || activeFrameSlot < 0
                || activeFrameSlot >= static_cast<int32_t>(kMetalMaxFramesInFlight)
                || frameSync == nullptr)
            {
                return;
            }

            const uint32_t slotIdx = static_cast<uint32_t>(activeFrameSlot);
            std::lock_guard<std::mutex> lock(frameSync->mutex);
            FrameSlotData &slot = frameSync->slots[slotIdx];
            if (!slot.inUse)
            {
                return;
            }
            for (id<MTLTexture> existing : slot.retainedTextures)
            {
                if (existing == tex)
                {
                    return;
                }
            }
            slot.retainedTextures.push_back(tex);
        }

        void markTextureUsedInCurrentFrame(const RHIResourcePtr &res)
        {
            if (res == nullptr || !frameActive || activeFrameSlot < 0
                || activeFrameSlot >= static_cast<int32_t>(kMetalMaxFramesInFlight)
                || frameSync == nullptr)
            {
                return;
            }

            MetalTextureAccessTracker *tracker = GetTextureAccessTracker(res);
            if (tracker == nullptr)
            {
                return;
            }

            id<MTLTexture> tex = (res->getNativeObject() != nullptr)
                ? (__bridge id<MTLTexture>)res->getNativeObject() : nil;
            const uint32_t slotIdx = static_cast<uint32_t>(activeFrameSlot);
            std::lock_guard<std::mutex> lock(frameSync->mutex);
            FrameSlotData &slot = frameSync->slots[slotIdx];
            if (!slot.inUse)
            {
                return;
            }
            tracker->markUsedInSlot(slotIdx, slot.generation);
            if (tex != nil)
            {
                for (id<MTLTexture> existing : slot.retainedTextures)
                {
                    if (existing == tex)
                    {
                        return;
                    }
                }
                slot.retainedTextures.push_back(tex);
            }
        }

        bool isTextureInFlight(const RHIResourcePtr &res) const
        {
            if (res == nullptr || frameSync == nullptr)
            {
                return false;
            }
            const MetalTextureAccessTracker *tracker = GetTextureAccessTracker(res);
            if (tracker == nullptr)
            {
                return false;
            }
            std::lock_guard<std::mutex> lock(frameSync->mutex);
            for (uint32_t s = 0; s < kMetalMaxFramesInFlight; ++s)
            {
                const uint64_t usedGen = tracker->getUsedSlotGeneration(s);
                if (usedGen != 0
                    && frameSync->slots[s].inUse
                    && frameSync->slots[s].generation == usedGen)
                {
                    return true;
                }
            }
            return false;
        }

        id<MTLBuffer> createMTLBuffer(size_t size, const void *data)
        {
            if (device == nil || size == 0)
            {
                return nil;
            }

            // 物理容量向上对齐至 4 字节（逻辑长度仍精确保存在 MetalBufferVersionState），
            // 为 macOS 4 字节对齐的 Blit 读回提供有边界保护的尾部填充存储，绝不越界
            size_t allocSize = size;
#if TARGET_OS_OSX
            if (!AlignUpSize(size, 4u, allocSize))
            {
                return nil;
            }
#endif
            if (allocSize > static_cast<size_t>([device maxBufferLength]))
            {
                return nil;
            }

            id<MTLBuffer> buffer = [device newBufferWithLength:allocSize
                options:MTLResourceStorageModeShared];
            if (buffer == nil)
            {
                return nil;
            }

            uint8_t *dst = static_cast<uint8_t *>([buffer contents]);
            if (data != nullptr)
            {
                memcpy(dst, data, size);
            }
            if (allocSize > size)
            {
                memset(dst + size, 0, allocSize - size);
            }

            return buffer;
        }

        id<MTLFunction> compileMSLFunction(ShaderVariant *shader, MTLFunctionType expectedType,
            uint64_t *outFunctionId, TResult *outError)
        {
            if (outFunctionId != nullptr)
            {
                *outFunctionId = 0;
            }
            if (outError != nullptr)
            {
                *outError = T3D_OK;
            }

            if (shader == nullptr || device == nil)
            {
                if (outError != nullptr)
                {
                    *outError = T3D_ERR_INVALID_POINTER;
                }
                return nil;
            }

            const SHADER_STAGE stage = shader->getShaderStage();
            if (stage == SHADER_STAGE::kHull
                || stage == SHADER_STAGE::kDomain
                || stage == SHADER_STAGE::kGeometry)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "compileMSLFunction: shader stage %s is not supported on Metal !",
                    GetStageName(stage));
                if (outError != nullptr)
                {
                    *outError = T3D_ERR_NOT_IMPLEMENT;
                }
                return nil;
            }

            size_t length = 0;
            const char *code = shader->getBytesCode(length);
            if (code == nullptr || length == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "compileMSLFunction(%s): shader source is empty !", GetStageName(stage));
                if (outError != nullptr)
                {
                    *outError = T3D_ERR_METAL_SHADER;
                }
                return nil;
            }

            NSString *src = [[NSString alloc] initWithBytes:code length:length
                encoding:NSUTF8StringEncoding];
            if (src == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "compileMSLFunction(%s): failed to decode MSL source as UTF-8 (len=%zu) !",
                    GetStageName(stage), length);
                if (outError != nullptr)
                {
                    *outError = T3D_ERR_METAL_SHADER;
                }
                return nil;
            }

            LibraryCacheKey libKey;
            libKey.devicePtr = (__bridge const void *)device;
            libKey.optionsKey = 0;
            libKey.source.assign(code, length);

            auto libIt = libraryCache.find(libKey);
            if (libIt == libraryCache.end())
            {
                NSError *error = nil;
                id<MTLLibrary> library = [device newLibraryWithSource:src options:nil error:&error];
                if (library == nil)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "compileMSLFunction(%s): newLibraryWithSource failed: %s",
                        GetStageName(stage),
                        error != nil ? [[error localizedDescription] UTF8String] : "unknown");
                    if (outError != nullptr)
                    {
                        *outError = T3D_ERR_METAL_SHADER;
                    }
                    return nil;
                }
                CachedLibraryEntry entry;
                entry.library = library;
                auto inserted = libraryCache.emplace(std::move(libKey), std::move(entry));
                libIt = inserted.first;
                diagnostics.libraryCacheMisses++;
            }
            else
            {
                diagnostics.libraryCacheHits++;
            }

            static const char *kVertexNames[] = { "main0", "main", "vertex_main", "vs_main", nullptr };
            static const char *kFragmentNames[] = { "main0", "main", "fragment_main", "ps_main", nullptr };
            static const char *kKernelNames[] = { "main0", "main", "compute_main", "cs_main", nullptr };

            const char **candidates = nullptr;
            switch (expectedType)
            {
            case MTLFunctionTypeVertex:
                candidates = kVertexNames;
                break;
            case MTLFunctionTypeFragment:
                candidates = kFragmentNames;
                break;
            case MTLFunctionTypeKernel:
                candidates = kKernelNames;
                break;
            default:
                if (outError != nullptr)
                {
                    *outError = T3D_ERR_NOT_IMPLEMENT;
                }
                return nil;
            }

            CachedLibraryEntry &libEntry = libIt->second;
            for (int i = 0; candidates[i] != nullptr; ++i)
            {
                const std::string funcKey = std::to_string(static_cast<uint32_t>(expectedType))
                    + ":" + candidates[i];
                auto fnIt = libEntry.functions.find(funcKey);
                if (fnIt != libEntry.functions.end())
                {
                    if (outFunctionId != nullptr)
                    {
                        *outFunctionId = fnIt->second.functionId;
                    }
                    return fnIt->second.function;
                }

                NSString *nsName = [NSString stringWithUTF8String:candidates[i]];
                id<MTLFunction> fn = [libEntry.library newFunctionWithName:nsName];
                if (fn == nil)
                {
                    continue;
                }

                if (fn.functionType != expectedType)
                {
                    T3D_LOG_WARNING(LOG_TAG_METALRENDERER,
                        "compileMSLFunction(%s): candidate entry '%s' has mismatched MTLFunctionType %lu (expected %lu), skipping",
                        GetStageName(stage), candidates[i],
                        (unsigned long)fn.functionType, (unsigned long)expectedType);
                    continue;
                }

                CachedFunctionEntry fnEntry;
                fnEntry.function = fn;
                fnEntry.functionId = ++nextFunctionId;
                libEntry.functions.emplace(funcKey, fnEntry);
                if (outFunctionId != nullptr)
                {
                    *outFunctionId = fnEntry.functionId;
                }
                return fn;
            }

            NSArray<NSString *> *available = [libEntry.library functionNames];
            std::string availStr;
            for (NSString *n in available)
            {
                if (!availStr.empty())
                {
                    availStr += ", ";
                }
                availStr += [n UTF8String];
            }
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "compileMSLFunction(%s): no matching entry function found (expected type=%lu; available=[%s]) !",
                GetStageName(stage), (unsigned long)expectedType, availStr.c_str());
            if (outError != nullptr)
            {
                *outError = T3D_ERR_METAL_SHADER;
            }
            return nil;
        }

        std::unordered_map<LibraryCacheKey, CachedLibraryEntry, LibraryCacheKeyHash> libraryCache;
        uint64_t                    nextFunctionId {0};
        std::unordered_map<MetalPSOKey, MetalPSOEntry, MetalPSOKeyHash> psoCache;
        id<MTLFunction>             fallbackResolveVS {nil};
        id<MTLFunction>             fallbackResolvePS {nil};
        std::unordered_map<uint32_t, id<MTLRenderPipelineState>> fallbackResolvePSOs;
        id<MTLFunction>             drawableToMsaaVS {nil};
        id<MTLFunction>             drawableToMsaaPS {nil};
        std::unordered_map<uint64_t, id<MTLRenderPipelineState>> drawableToMsaaPSOs;
        id<MTLFunction>             blitVS {nil};
        id<MTLFunction>             blitPS2DLinear {nil};
        id<MTLFunction>             blitPS2DPoint {nil};
        id<MTLFunction>             blitPS2DArrayLinear {nil};
        id<MTLFunction>             blitPS2DArrayPoint {nil};
        std::unordered_map<MetalBlitPSOKey, id<MTLRenderPipelineState>, MetalBlitPSOKeyHash> blitPSOs;
        MetalDiagnostics            diagnostics {};

        /// 调试分组压在哪：编码器存在时压在编码器上，否则压在命令缓冲上。
        /// 编码器上的分组必须在 endEncoding 前弹完，弹完后 encoderGen 置 0 表示已关闭
        struct DebugGroupEntry
        {
            bool        onEncoder {false};
            uint64_t    encoderGen {0};
        };
        std::vector<DebugGroupEntry> debugGroups;
        /// 每创建一个渲染编码器加一，用来分辨分组属于哪个编码器
        uint64_t                    encoderGen {0};
        /// 编码器打开期间结束的命令缓冲分组，编码器结束后再弹
        uint32_t                    deferredCmdPops {0};

        /// 保护异步 addCompletedHandler 回调与析构之间的生命周期安全
        struct CallbackGuard
        {
            std::mutex mutex;
            bool alive {true};
        };
        std::shared_ptr<CallbackGuard> callbackGuard {std::make_shared<CallbackGuard>()};
    };

    //--------------------------------------------------------------------------

    MetalContextPtr MetalContext::create()
    {
        MetalContextPtr context = T3D_NEW MetalContext();
        if (context != nullptr && T3D_FAILED(context->init()))
        {
            context = nullptr;
        }
        return context;
    }

    //--------------------------------------------------------------------------

    MetalContext::MetalContext()
        : mImpl(new Impl())
    {
    }

    //--------------------------------------------------------------------------

    MetalContext::~MetalContext()
    {
        if (mImpl != nullptr)
        {
            // 先回收任何未提交的活跃帧（不持锁等待异步 GPU 回调）
            if (mImpl->frameActive || mImpl->frameTicketHeld || mImpl->cmd != nil)
            {
                abortCurrentFrame();
            }

            // 排空所有已提交的在途查询并安全回收查询硬件缓冲，防悬挂和永久 Pending
            discardQueriesOnAbortOrDestroy(true);

            // 收束所有遗留已提交在途读回命令、废弃未消费票据并彻底关闭释放 staging 池
            discardReadbacksOnAbortOrDestroy(true);

            if (mImpl->callbackGuard != nullptr)
            {
                std::lock_guard<std::mutex> lock(mImpl->callbackGuard->mutex);
                mImpl->callbackGuard->alive = false;
            }

            for (uint32_t i = 0; i < kMetalMaxFramesInFlight; ++i)
            {
                mImpl->queryFrameSlots[i].visibilityBuffer = nil;
                mImpl->queryFrameSlots[i].visibilityCapacity = 0;
                mImpl->queryFrameSlots[i].visibilityUsed = 0;
                mImpl->queryFrameSlots[i].timestampBuffer = nil;
                mImpl->queryFrameSlots[i].timestampCapacity = 0;
                mImpl->queryFrameSlots[i].timestampUsed = 0;
            }
            mImpl->timestampCounterSet = nil;
            mImpl->timestampFence = nil;
            mImpl->timestampDummySrc = nil;
            mImpl->timestampDummyDst = nil;
            mImpl->submittedQueryCmds.clear();
            mImpl->currentFrameQueries.clear();
            mImpl->activeOcclusion.reset();

            mImpl->encoder = nil;
            mImpl->cmd = nil;
            mImpl->blitPSOs.clear();
            mImpl->blitVS = nil;
            mImpl->blitPS2DLinear = nil;
            mImpl->blitPS2DPoint = nil;
            mImpl->blitPS2DArrayLinear = nil;
            mImpl->blitPS2DArrayPoint = nil;
            mImpl->fallbackResolvePSOs.clear();
            mImpl->fallbackResolveVS = nil;
            mImpl->fallbackResolvePS = nil;
            mImpl->drawableToMsaaPSOs.clear();
            mImpl->drawableToMsaaVS = nil;
            mImpl->drawableToMsaaPS = nil;
            mImpl->activePassWindow = nullptr;
            mImpl->framePresentedWindows.clear();
            mImpl->window = nullptr;
            mImpl->defaultWindow = nullptr;
            mImpl->psoCache.clear();
            mImpl->libraryCache.clear();
            mImpl->depthState = nullptr;
            mImpl->defaultDepthState = nullptr;
            delete mImpl;
            mImpl = nullptr;
        }
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::init()
    {
        TResult ret = T3D_OK;

        do
        {
            mImpl->device = MTLCreateSystemDefaultDevice();
            if (mImpl->device == nil)
            {
                ret = T3D_ERR_METAL_DEVICE;
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "MTLCreateSystemDefaultDevice failed !");
                break;
            }

            mImpl->queue = [mImpl->device newCommandQueue];
            if (mImpl->queue == nil)
            {
                ret = T3D_ERR_METAL_DEVICE;
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Failed to create MTLCommandQueue !");
                break;
            }

            DepthStencilDesc defaultDesc {};
            defaultDesc.DepthTestEnable = false;
            defaultDesc.DepthWriteEnable = false;
            defaultDesc.DepthFunc = CompareFunction::kAlwaysPass;
            defaultDesc.StencilEnable = false;
            defaultDesc.StencilRef = 0;

            MTLDepthStencilDescriptor *dssDesc = BuildMTLDepthStencilDescriptor(
                defaultDesc, kDepthStencilWritable);
            id<MTLDepthStencilState> defaultNative = [mImpl->device newDepthStencilStateWithDescriptor:dssDesc];
            if (defaultNative == nil)
            {
                ret = T3D_ERR_METAL_DEVICE;
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Failed to create default MTLDepthStencilState !");
                break;
            }

            mImpl->defaultDepthState = MetalDepthStencilState::create();
            mImpl->defaultDepthState->setDesc(defaultDesc);
            mImpl->defaultDepthState->setDeviceTag((__bridge const void *)mImpl->device);
            mImpl->defaultDepthState->setNativeObject((__bridge void *)defaultNative);
            mImpl->defaultDepthState->setStencilRef(0);

            collectInformation();
            initQueryResources();
            fillCapabilities();
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::initQueryResources()
    {
        if (mImpl == nullptr || mImpl->device == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        // 1. 为每个在途帧槽分配独占的 Shared visibilityResultBuffer（8 字节对齐槽位）
        const size_t visBytes = static_cast<size_t>(kMetalVisibilitySlotsPerFrame) * sizeof(uint64_t);
        bool allVisReady = true;
        for (uint32_t i = 0; i < kMetalMaxFramesInFlight; ++i)
        {
            mImpl->queryFrameSlots[i].visibilityBuffer = nil;
            mImpl->queryFrameSlots[i].visibilityCapacity = 0;
            mImpl->queryFrameSlots[i].visibilityUsed = 0;

            id<MTLBuffer> visBuf = [mImpl->device newBufferWithLength:visBytes
                options:MTLResourceStorageModeShared];
            if (visBuf == nil)
            {
                T3D_LOG_WARNING(LOG_TAG_METALRENDERER,
                    "initQueryResources: failed to create visibilityResultBuffer for frame slot %u (%zu bytes)",
                    i, visBytes);
                allVisReady = false;
                break;
            }
            visBuf.label = [NSString stringWithFormat:@"T3D_VisibilityResultBuffer_Slot%u", i];
            memset([visBuf contents], 0, visBytes);
            mImpl->queryFrameSlots[i].visibilityBuffer = visBuf;
            mImpl->queryFrameSlots[i].visibilityCapacity = kMetalVisibilitySlotsPerFrame;
        }
        if (!allVisReady)
        {
            for (uint32_t i = 0; i < kMetalMaxFramesInFlight; ++i)
            {
                mImpl->queryFrameSlots[i].visibilityBuffer = nil;
                mImpl->queryFrameSlots[i].visibilityCapacity = 0;
            }
        }
        mImpl->visibilityBuffersReady = allVisReady;

        // 2. 探测 GPU 时间戳 CounterSet、可用采样点，并尝试为每个在途帧槽分配 MTLCounterSampleBuffer
        mImpl->timestampCounterSet = nil;
        mImpl->timestampSupportsStageBoundary = false;
        mImpl->timestampSupportsDrawBoundary = false;
        mImpl->timestampSupportsBlitBoundary = false;
        mImpl->timestampSupportsDispatchBoundary = false;
        mImpl->timestampPath = TimestampSamplingPath::kDisabled;
        for (uint32_t i = 0; i < kMetalMaxFramesInFlight; ++i)
        {
            mImpl->queryFrameSlots[i].timestampBuffer = nil;
            mImpl->queryFrameSlots[i].timestampCapacity = 0;
            mImpl->queryFrameSlots[i].timestampUsed = 0;
        }

        if (@available(macOS 11.0, iOS 14.0, *))
        {
            id<MTLCounterSet> tsSet = nil;
            for (id<MTLCounterSet> set in mImpl->device.counterSets)
            {
                if ([set.name isEqualToString:MTLCommonCounterSetTimestamp])
                {
                    bool hasTimestampCounter = false;
                    for (id<MTLCounter> counter in set.counters)
                    {
                        if ([counter.name isEqualToString:MTLCommonCounterTimestamp])
                        {
                            hasTimestampCounter = true;
                            break;
                        }
                    }
                    if (hasTimestampCounter)
                    {
                        tsSet = set;
                        break;
                    }
                }
            }

            mImpl->timestampSupportsStageBoundary =
                [mImpl->device supportsCounterSampling:MTLCounterSamplingPointAtStageBoundary];
            mImpl->timestampSupportsDrawBoundary =
                [mImpl->device supportsCounterSampling:MTLCounterSamplingPointAtDrawBoundary];
            mImpl->timestampSupportsBlitBoundary =
                [mImpl->device supportsCounterSampling:MTLCounterSamplingPointAtBlitBoundary];
            mImpl->timestampSupportsDispatchBoundary =
                [mImpl->device supportsCounterSampling:MTLCounterSamplingPointAtDispatchBoundary];

            // Render/Blit 显式采样需同时满足 AtDrawBoundary & AtBlitBoundary；
            // 否则当 AtStageBoundary 可用时，走切分 Pass + MTLBlitPassDescriptor 预配 sampleBufferAttachments + MTLFence 路径
            TimestampSamplingPath chosenPath = TimestampSamplingPath::kDisabled;
            if (tsSet != nil)
            {
                if (mImpl->timestampSupportsDrawBoundary && mImpl->timestampSupportsBlitBoundary)
                {
                    chosenPath = TimestampSamplingPath::kDrawOrBlitBoundary;
                }
                else if (mImpl->timestampSupportsStageBoundary)
                {
                    chosenPath = TimestampSamplingPath::kStageBoundary;
                }
            }

            if (tsSet != nil && chosenPath != TimestampSamplingPath::kDisabled)
            {
                bool allTsReady = true;
                for (uint32_t i = 0; i < kMetalMaxFramesInFlight; ++i)
                {
                    MTLCounterSampleBufferDescriptor *desc = [[MTLCounterSampleBufferDescriptor alloc] init];
                    desc.counterSet = tsSet;
                    desc.storageMode = MTLStorageModeShared;
                    desc.sampleCount = kMetalTimestampSlotsPerFrame;
                    desc.label = [NSString stringWithFormat:@"T3D_TimestampSampleBuffer_Slot%u", i];

                    NSError *err = nil;
                    id<MTLCounterSampleBuffer> csb =
                        [mImpl->device newCounterSampleBufferWithDescriptor:desc error:&err];
                    if (csb == nil)
                    {
                        T3D_LOG_WARNING(LOG_TAG_METALRENDERER,
                            "initQueryResources: newCounterSampleBufferWithDescriptor failed for slot %u: %s",
                            i, err != nil ? [[err localizedDescription] UTF8String] : "unknown");
                        allTsReady = false;
                        break;
                    }
                    mImpl->queryFrameSlots[i].timestampBuffer = csb;
                    mImpl->queryFrameSlots[i].timestampCapacity = kMetalTimestampSlotsPerFrame;
                }

                // StageBoundary 路径额外准备 MTLFence 和 16 字节 dummy buffer 以保证真实 GPU Blit 阶段按序采样
                if (allTsReady && chosenPath == TimestampSamplingPath::kStageBoundary)
                {
                    mImpl->timestampFence = [mImpl->device newFence];
                    mImpl->timestampDummySrc = [mImpl->device newBufferWithLength:16 options:MTLResourceStorageModePrivate];
                    mImpl->timestampDummyDst = [mImpl->device newBufferWithLength:16 options:MTLResourceStorageModePrivate];
                    if (mImpl->timestampFence == nil || mImpl->timestampDummySrc == nil || mImpl->timestampDummyDst == nil)
                    {
                        T3D_LOG_WARNING(LOG_TAG_METALRENDERER,
                            "initQueryResources: failed to create stage-boundary timestamp fence/dummy buffers");
                        allTsReady = false;
                    }
                    else
                    {
                        mImpl->timestampFence.label = @"T3D_TimestampStageFence";
                        mImpl->timestampDummySrc.label = @"T3D_TimestampDummySrc";
                        mImpl->timestampDummyDst.label = @"T3D_TimestampDummyDst";
                    }
                }

                if (allTsReady)
                {
                    mImpl->timestampCounterSet = tsSet;
                    mImpl->timestampPath = chosenPath;
                    // 埋入初始 CPU/GPU 同步锚点
                    const TimestampSyncSample seedSample = SampleCpuGpuSyncPoint(mImpl->device);
                    if (seedSample.valid && mImpl->timestampCalibrator != nullptr)
                    {
                        mImpl->timestampCalibrator->seed(seedSample);
                    }
                }
                else
                {
                    for (uint32_t i = 0; i < kMetalMaxFramesInFlight; ++i)
                    {
                        mImpl->queryFrameSlots[i].timestampBuffer = nil;
                        mImpl->queryFrameSlots[i].timestampCapacity = 0;
                    }
                    mImpl->timestampFence = nil;
                    mImpl->timestampDummySrc = nil;
                    mImpl->timestampDummyDst = nil;
                }
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void MetalContext::fillCapabilities()
    {
        // 实例化与 per-instance step function 是 Metal 核心功能
        mCapabilities.supportsInstancing = true;
        mCapabilities.supportsBaseInstance = true;

        const bool computeReady = (mImpl != nullptr && mImpl->device != nil);
        mCapabilities.supportsCompute = computeReady;
        mCapabilities.supportsUnorderedAccess = computeReady;
        mCapabilities.supportsStructuredBuffer = computeReady;
        mCapabilities.supportsIndirectDraw = false;
        mCapabilities.supportsIndirectDispatch = computeReady;
        mCapabilities.supportsAppendConsumeBuffer = computeReady;
        mCapabilities.supportsUnorderedAccessClear = computeReady;
        mCapabilities.supportsPixelShaderUnorderedAccess = false;
        if (computeReady)
        {
            const MTLSize maxTG = [mImpl->device maxThreadsPerThreadgroup];
            mCapabilities.maxComputeGroupSize[0] = static_cast<uint32_t>(maxTG.width);
            mCapabilities.maxComputeGroupSize[1] = static_cast<uint32_t>(maxTG.height);
            mCapabilities.maxComputeGroupSize[2] = static_cast<uint32_t>(maxTG.depth);
            mCapabilities.maxComputeSharedMemory = static_cast<uint32_t>([mImpl->device maxThreadgroupMemoryLength]);
            mCapabilities.maxDispatchGroupCount[0] = 65535u;
            mCapabilities.maxDispatchGroupCount[1] = 65535u;
            mCapabilities.maxDispatchGroupCount[2] = 65535u;
            mCapabilities.maxUnorderedAccessSlots = kMetalMaxUnorderedAccessSlots;
            mCapabilities.maxImageUnorderedAccessSlots = kMetalMaxUnorderedAccessSlots;
            mCapabilities.maxCounterUnorderedAccessSlots = kMetalMaxUnorderedAccessSlots;
        }

        for (uint32_t i = 0; i < kPixelFormatCount; ++i)
        {
            uint32_t bits = GetMetalFormatSupport(mImpl->device, static_cast<PixelFormat>(i));
            if (!mCapabilities.supportsUnorderedAccess)
            {
                bits &= ~static_cast<uint32_t>(kFormatSupportUnorderedAccess);
            }
            if (!mCapabilities.supportsStructuredBuffer)
            {
                bits &= ~static_cast<uint32_t>(kFormatSupportTypedBuffer);
            }
            mCapabilities.formatSupport[i] = bits;
        }
        mCapabilities.logFormatSupport(LOG_TAG_METALRENDERER);

        // GPU 查询：分别按实际硬件资源和采样点支持独立开启
        // Metal 不支持管线统计查询与 GPU 条件渲染（Predication），二值遮挡查询不等于 Predication
        const bool visReady = (mImpl != nullptr && mImpl->visibilityBuffersReady);
        mCapabilities.supportsOcclusionQuery = visReady && !mImpl->faultInject.forceDisableOcclusionQuery;
        mCapabilities.supportsBinaryOcclusionQuery = visReady && !mImpl->faultInject.forceDisableBinaryOcclusionQuery;
        mCapabilities.supportsTimestampQuery = (mImpl != nullptr
            && mImpl->timestampPath != TimestampSamplingPath::kDisabled
            && !mImpl->faultInject.forceDisableTimestampQuery);
        mCapabilities.supportsPipelineStatisticsQuery = false;
        mCapabilities.supportsPredication = false;
        // Metal 支持通过 newTextureViewWithPixelFormat:textureType:levels:slices: 创建子资源 SRV 视图；
        // 分层渲染（单次 Draw 多层输出）保持关闭，多面/数组渲染通过 TextureSubresource::slice 逐层挂载
        mCapabilities.supportsTextureSubresourceViews = (mImpl != nullptr && mImpl->device != nil);
        mCapabilities.supportsLayeredRendering = false;
        // 仅在已验证支持单采样 D32 / Depth32Float_Stencil8 只读测试+PS 同绑的 macOS Metal GPU 家族声明开启
        mCapabilities.supportsReadOnlyDepthStencil = (mImpl != nullptr)
            && SupportsReadOnlyDepthStencil(mImpl->device);
        mCapabilities.supportsDebugAnnotations = true;
        // Source1Color 等双源因子在引擎支持的 macOS 10.12 / iOS 11 以上都可用
        mCapabilities.supportsDualSourceBlend = true;
        mCapabilities.maxColorAttachments = std::min<uint32_t>(8u, T3D_MAX_RENDER_TARGET);
        mCapabilities.supportsConstantBufferOffset = true;
        mCapabilities.supportsConstantBufferNoOverwrite = true;
        mCapabilities.constantBufferOffsetAlignment = 256u;
        mCapabilities.supportsDeviceLostDetection = true;
        // Metal MTLSamplerDescriptor 不支持硬件 Min / Max 归约采样模式
        mCapabilities.supportsSamplerMinMax = false;
        // Metal 原生使用 [0, 1] 裁剪空间深度，直接支持 Reversed-Z
        mClipDepthZeroToOne = true;
        mCapabilities.supportsReversedZ = true;
        // 帧内 Blit 快照 + 帧后同步消费（线性缓冲 VB/IB/CB 与非深度纹理，含 MSAA Resolve / BC 块对齐）
        mCapabilities.supportsReadback = (mImpl != nullptr && mImpl->device != nil);

        T3D_LOG_INFO(LOG_TAG_METALRENDERER,
            "Metal capabilities: supportsTextureSubresourceViews=%d, supportsReadOnlyDepthStencil=%d, supportsReversedZ=%d, supportsReadback=%d, "
            "supportsOcclusionQuery=%d, supportsBinaryOcclusionQuery=%d, supportsTimestampQuery=%d "
            "(samplingPoints: stage=%d draw=%d blit=%d dispatch=%d, path=%u)",
            mCapabilities.supportsTextureSubresourceViews ? 1 : 0,
            mCapabilities.supportsReadOnlyDepthStencil ? 1 : 0,
            mCapabilities.supportsReversedZ ? 1 : 0,
            mCapabilities.supportsReadback ? 1 : 0,
            mCapabilities.supportsOcclusionQuery ? 1 : 0,
            mCapabilities.supportsBinaryOcclusionQuery ? 1 : 0,
            mCapabilities.supportsTimestampQuery ? 1 : 0,
            (mImpl != nullptr && mImpl->timestampSupportsStageBoundary) ? 1 : 0,
            (mImpl != nullptr && mImpl->timestampSupportsDrawBoundary) ? 1 : 0,
            (mImpl != nullptr && mImpl->timestampSupportsBlitBoundary) ? 1 : 0,
            (mImpl != nullptr && mImpl->timestampSupportsDispatchBoundary) ? 1 : 0,
            (mImpl != nullptr) ? static_cast<uint32_t>(mImpl->timestampPath) : 0u);
    }

    //--------------------------------------------------------------------------

    void *MetalContext::getNativeDevice() const
    {
        return (mImpl != nullptr) ? (__bridge void *)mImpl->device : nullptr;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::collectInformation()
    {
        if (mImpl != nullptr && mImpl->device != nil)
        {
            NSString *osVer = [[NSProcessInfo processInfo] operatingSystemVersionString];
            bool apple7 = false;
            bool mac2 = false;
            if (@available(macOS 10.15, iOS 13.0, *))
            {
                apple7 = [mImpl->device supportsFamily:MTLGPUFamilyApple7];
                mac2 = [mImpl->device supportsFamily:MTLGPUFamilyMac2];
            }
            T3D_LOG_INFO(LOG_TAG_METALRENDERER,
                "Metal device: %s (OS=%s, Apple7=%d, Mac2=%d)",
                [[mImpl->device name] UTF8String],
                osVer != nil ? [osVer UTF8String] : "unknown",
                apple7 ? 1 : 0,
                mac2 ? 1 : 0);
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIRenderTargetPtr MetalContext::createRenderWindow(RenderWindow *renderWindow)
    {
        MetalWindowPtr window = MetalWindow::create(renderWindow, getNativeDevice());
        if (window != nullptr)
        {
            if (mImpl->defaultWindow == nullptr)
            {
                mImpl->defaultWindow = window;
            }
            if (mImpl->window == nullptr)
            {
                mImpl->window = window;
            }
        }
        return window;
    }

    //--------------------------------------------------------------------------

    void MetalContext::trackPresentedWindow(const MetalWindowPtr &window)
    {
        if (mImpl == nullptr || window == nullptr)
        {
            return;
        }
        for (const auto &existing : mImpl->framePresentedWindows)
        {
            if (existing.get() == window.get())
            {
                return;
            }
        }
        mImpl->framePresentedWindows.push_back(window);
    }

    //--------------------------------------------------------------------------

    void MetalContext::endComputeEncoder()
    {
        if (mImpl != nullptr && mImpl->computeEncoder != nil)
        {
            [mImpl->computeEncoder endEncoding];
            mImpl->computeEncoder = nil;
        }
    }

    void MetalContext::endEncoder()
    {
        endComputeEncoder();
        if (mImpl != nullptr && mImpl->encoder != nil)
        {
            for (auto itr = mImpl->debugGroups.rbegin(); itr != mImpl->debugGroups.rend(); ++itr)
            {
                if (itr->onEncoder && itr->encoderGen == mImpl->encoderGen)
                {
                    [mImpl->encoder popDebugGroup];
                    itr->encoderGen = 0;
                }
            }
            if (mImpl->timestampPath == TimestampSamplingPath::kStageBoundary
                && mImpl->timestampFence != nil)
            {
                // StageBoundary 时间戳模式：在每个 Render Pass 片段阶段末尾更新 Fence，
                // 确保紧随其后的时间戳 Blit Pass 严格等待先前绘制全部完成
                [mImpl->encoder updateFence:mImpl->timestampFence afterStages:MTLRenderStageFragment];
                mImpl->timestampFenceUpdatedInCmd = true;
            }
            [mImpl->encoder endEncoding];
            mImpl->encoder = nil;
            mImpl->encoderDSSValid = false;

            // 本 Pass 带有硬件 StoreAndMultisampleResolve 的颜色槽，在 Pass 结束后同步 Resolve 版本
            for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
            {
                if (mImpl->activeColorResolvesInPass[i])
                {
                    if (mImpl->currentColorPBs[i] != nullptr)
                    {
                        mImpl->currentColorPBs[i]->markResolveSynced();
                    }
                    mImpl->activeColorResolvesInPass[i] = false;
                }
            }

            // 窗口硬件 StoreAndMultisampleResolve Pass 结束后，Drawable 已与 MSAA 颜色纹理同步
            if (mImpl->activePassWindow != nullptr && mImpl->activePassWindowResolves)
            {
                mImpl->activePassWindow->setColorSyncState(MetalWindow::ColorSyncState::kSynced);
                mImpl->diagnostics.windowMsaaResolves++;
            }
            mImpl->activePassWindow = nullptr;
            mImpl->activePassWindowResolves = false;

            for (; mImpl->deferredCmdPops > 0; --mImpl->deferredCmdPops)
            {
                [mImpl->cmd popDebugGroup];
            }
        }
    }

    //--------------------------------------------------------------------------

    void MetalContext::getCurrentTargetSize(uint32_t &width, uint32_t &height) const
    {
        width = 0;
        height = 0;

        if (mImpl->encoder != nil && mImpl->activeTargetWidth > 0 && mImpl->activeTargetHeight > 0)
        {
            width = mImpl->activeTargetWidth;
            height = mImpl->activeTargetHeight;
            return;
        }

        for (uint32_t i = 0; i < mImpl->currentColorCount && i < T3D_MAX_RENDER_TARGET; ++i)
        {
            if (mImpl->currentColors[i] != nil)
            {
                width = TextureSubresource::getMipSize(
                    static_cast<uint32_t>(mImpl->currentColors[i].width), mImpl->currentColorLevels[i]);
                height = TextureSubresource::getMipSize(
                    static_cast<uint32_t>(mImpl->currentColors[i].height), mImpl->currentColorLevels[i]);
                return;
            }
        }

        if (mImpl->currentRT != nullptr && mImpl->currentRT->getType() == RenderTarget::Type::E_RT_WINDOW
            && mImpl->window != nullptr)
        {
            id<CAMetalDrawable> drawable = (__bridge id<CAMetalDrawable>)mImpl->window->getDrawable();
            if (drawable != nil && drawable.texture != nil)
            {
                width = static_cast<uint32_t>(drawable.texture.width);
                height = static_cast<uint32_t>(drawable.texture.height);
                return;
            }
            width = mImpl->window->getWidth();
            height = mImpl->window->getHeight();
            return;
        }

        if (mImpl->currentDepth != nil)
        {
            width = TextureSubresource::getMipSize(
                static_cast<uint32_t>(mImpl->currentDepth.width), mImpl->currentDepthLevel);
            height = TextureSubresource::getMipSize(
                static_cast<uint32_t>(mImpl->currentDepth.height), mImpl->currentDepthLevel);
            return;
        }

        if (mImpl->window != nullptr)
        {
            id<CAMetalDrawable> drawable = (__bridge id<CAMetalDrawable>)mImpl->window->getDrawable();
            if (drawable != nil && drawable.texture != nil)
            {
                width = static_cast<uint32_t>(drawable.texture.width);
                height = static_cast<uint32_t>(drawable.texture.height);
                return;
            }
            width = mImpl->window->getWidth();
            height = mImpl->window->getHeight();
        }
    }

    //--------------------------------------------------------------------------

    void MetalContext::abortCurrentFrame()
    {
        if (mImpl == nullptr)
        {
            return;
        }

        // 1. 先作废任何未闭合的活跃遮挡查询，再结束活跃编码器并补齐未弹出的命令缓冲调试分组
        invalidateActiveOcclusionQuery();
        endEncoder();
        if (mImpl->cmd != nil)
        {
            for (auto itr = mImpl->debugGroups.rbegin(); itr != mImpl->debugGroups.rend(); ++itr)
            {
                if (!itr->onEncoder)
                {
                    [mImpl->cmd popDebugGroup];
                }
            }
        }
        mImpl->debugGroups.clear();
        mImpl->deferredCmdPops = 0;
        mImpl->timestampFenceUpdatedInCmd = false;
        mImpl->timestampFencePendingForRender = false;

        // 2. 清除挂起的清屏标志，防止残留污染后续目标或下一帧
        mImpl->clearAllPendingClears();

        // 2.4 取消本帧尚未提交的查询，使其已发起序号全部发布 kInvalid，防永久 Pending
        discardQueriesOnAbortOrDestroy(false);

        // 2.5 收束未提交/在途读回命令、废弃遗留票据并清空空闲 staging 池（保持池可用供后续帧恢复）
        discardReadbacksOnAbortOrDestroy(false);

        // 3. 释放本帧命令缓冲与已获取的全部窗口 drawable，恢复帧外标记
        mImpl->cmd = nil;
        for (const auto &win : mImpl->framePresentedWindows)
        {
            if (win != nullptr)
            {
                win->releaseDrawable();
                win->setFrameActiveHint(false);
                win->setColorSyncState(MetalWindow::ColorSyncState::kSynced);
            }
        }
        mImpl->framePresentedWindows.clear();
        if (mImpl->window != nullptr)
        {
            mImpl->window->releaseDrawable();
            mImpl->window->setFrameActiveHint(false);
        }
        if (mImpl->defaultWindow != nullptr)
        {
            mImpl->defaultWindow->setFrameActiveHint(false);
        }

        // 4. 归还本帧持有的槽与信号量票（确保恰好归还一次）
        mImpl->frameActive = false;
        if (mImpl->frameTicketHeld)
        {
            mImpl->frameTicketHeld = false;
            const int32_t slot = mImpl->activeFrameSlot;
            mImpl->activeFrameSlot = -1;
            if (mImpl->frameSync != nullptr)
            {
                if (slot >= 0)
                {
                    mImpl->frameSync->releaseSlotAndTicket(static_cast<uint32_t>(slot), false, false);
                }
                else
                {
                    mImpl->frameSync->releaseTicketWithoutSlot();
                }
            }
        }
        else
        {
            mImpl->activeFrameSlot = -1;
        }
    }

    //--------------------------------------------------------------------------

    void MetalContext::discardReadbacksOnAbortOrDestroy(bool closingPool)
    {
        if (mImpl == nullptr)
        {
            return;
        }

        // 1. 收集所有已提交且可能仍在途的唯一 MTLCommandBuffer，避免对未提交命令缓冲等待导致死锁
        std::vector<id<MTLCommandBuffer>> submittedCmds;
        auto trackSubmittedCmd = [&submittedCmds](id<MTLCommandBuffer> cb) {
            if (cb == nil)
            {
                return;
            }
            for (id<MTLCommandBuffer> existing : submittedCmds)
            {
                if (existing == cb)
                {
                    return;
                }
            }
            submittedCmds.push_back(cb);
        };

        for (uint32_t i = 0; i < static_cast<uint32_t>(mImpl->readbackSlots.size()); ++i)
        {
            const ReadbackSlot &slot = mImpl->readbackSlots[i];
            if (slot.occupied && slot.request != nullptr && slot.request->submitted)
            {
                trackSubmittedCmd(slot.request->commandBuffer);
            }
        }

        // 2. 先收束所有已提交在途命令，确保 GPU 结束引用后再废弃票据与清池
        for (id<MTLCommandBuffer> cb : submittedCmds)
        {
            [cb waitUntilCompleted];
            if (cb.status == MTLCommandBufferStatusError)
            {
                reportCommandBufferErrorIfFatal((__bridge void *)cb, "Readback::drainOnAbortOrDestroy");
            }
        }
        submittedCmds.clear();

        // 3. 废弃所有遗留未消费票据并推进 generation，防止旧票据后续误领
        for (uint32_t i = 0; i < static_cast<uint32_t>(mImpl->readbackSlots.size()); ++i)
        {
            if (mImpl->readbackSlots[i].occupied)
            {
                mImpl->releaseReadbackSlot(i);
                mImpl->diagnostics.readbackDiscardedRequests++;
            }
        }
        mImpl->currentFrameReadbacks.clear();

        // 4. 释放 staging 池中空闲缓冲（销毁时彻底关闭池，阻止迟到回调再归池）
        if (mImpl->readbackStagingPool != nullptr)
        {
            if (closingPool)
            {
                mImpl->readbackStagingPool->closeAndClear();
            }
            else
            {
                mImpl->readbackStagingPool->clearIdle();
            }
        }
    }

    //--------------------------------------------------------------------------

    void MetalContext::drainCompletedQueriesNonBlocking()
    {
        if (mImpl == nullptr || mImpl->queryPublishQueue == nullptr)
        {
            return;
        }

        std::vector<CompletedQueryRecord> ready;
        mImpl->queryPublishQueue->drainTo(ready);
        if (ready.empty())
        {
            return;
        }

        // 严格按发起序（issueOrder）升序串行发布，过滤迟到的旧序号，绝不让旧结果覆盖新发起
        std::sort(ready.begin(), ready.end(),
            [](const CompletedQueryRecord &a, const CompletedQueryRecord &b) {
                return a.issueOrder < b.issueOrder;
            });

        for (const CompletedQueryRecord &rec : ready)
        {
            if (rec.query == nullptr)
            {
                continue;
            }
            if (rec.issueOrder < rec.query->getLastPublishedOrder())
            {
                mImpl->diagnostics.queryStaleFiltered++;
                continue;
            }

            rec.query->setLastPublishedOrder(rec.issueOrder);
            rec.query->publish(rec.serial, rec.status, rec.result);

            switch (rec.status)
            {
            case QueryStatus::kReady:
                mImpl->diagnostics.queryPublishedReady++;
                break;
            case QueryStatus::kDisjoint:
                mImpl->diagnostics.queryPublishedDisjoint++;
                break;
            default:
                mImpl->diagnostics.queryPublishedInvalid++;
                break;
            }
        }
    }

    //--------------------------------------------------------------------------

    void MetalContext::invalidateActiveOcclusionQuery()
    {
        if (mImpl == nullptr || mImpl->activeOcclusion.query == nullptr)
        {
            return;
        }

        MetalQueryPtr active = mImpl->activeOcclusion.query;
        if (mImpl->encoder != nil)
        {
            [mImpl->encoder setVisibilityResultMode:MTLVisibilityResultModeDisabled offset:0];
        }

        uint32_t discardedSerial = 0;
        if (active->isActive() && active->markEnd(LOG_TAG_METALRENDERER, discardedSerial))
        {
            CompletedQueryRecord rec;
            rec.query = active;
            rec.serial = discardedSerial;
            rec.issueOrder = ++mImpl->nextQueryIssueOrder;
            rec.status = QueryStatus::kInvalid;
            rec.result = QueryResult{};
            rec.result.type = active->getQueryType();
            if (mImpl->queryPublishQueue != nullptr)
            {
                mImpl->queryPublishQueue->pushOne(std::move(rec));
            }
            drainCompletedQueriesNonBlocking();
        }

        mImpl->diagnostics.queryUnclosedInvalidations++;
        T3D_LOG_WARNING(LOG_TAG_METALRENDERER,
            "Query %s was still active across frame boundary; ending active state and invalidating serial %u",
            getQueryTypeName(active->getQueryType()), discardedSerial);
        mImpl->activeOcclusion.reset();
    }

    //--------------------------------------------------------------------------

    void MetalContext::discardQueriesOnAbortOrDestroy(bool waitSubmitted)
    {
        if (mImpl == nullptr)
        {
            return;
        }

        invalidateActiveOcclusionQuery();

        // 将本帧所有未提交的已发起查询立即标为 kInvalid，避免取消提交导致永久 Pending
        if (!mImpl->currentFrameQueries.empty())
        {
            std::vector<CompletedQueryRecord> aborted;
            aborted.reserve(mImpl->currentFrameQueries.size());
            for (const IssuedQueryRecord &issued : mImpl->currentFrameQueries)
            {
                if (issued.query == nullptr)
                {
                    continue;
                }
                CompletedQueryRecord rec;
                rec.query = issued.query;
                rec.serial = issued.serial;
                rec.issueOrder = issued.issueOrder;
                rec.status = QueryStatus::kInvalid;
                rec.result = QueryResult{};
                rec.result.type = issued.type;
                aborted.push_back(std::move(rec));
            }
            mImpl->currentFrameQueries.clear();
            if (mImpl->queryPublishQueue != nullptr)
            {
                mImpl->queryPublishQueue->pushBatch(std::move(aborted));
            }
        }

        if (waitSubmitted && !mImpl->submittedQueryCmds.empty())
        {
            std::vector<id<MTLCommandBuffer>> cmds;
            cmds.swap(mImpl->submittedQueryCmds);
            for (id<MTLCommandBuffer> cb : cmds)
            {
                if (cb != nil)
                {
                    [cb waitUntilCompleted];
                    if (cb.status == MTLCommandBufferStatusError)
                    {
                        reportCommandBufferErrorIfFatal((__bridge void *)cb, "Query::drainOnDestroy");
                    }
                }
            }
        }

        drainCompletedQueriesNonBlocking();
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::continueActiveOcclusionOnNewEncoder()
    {
        if (mImpl == nullptr || mImpl->encoder == nil || mImpl->activeOcclusion.query == nullptr)
        {
            return T3D_OK;
        }

        if (mImpl->activeOcclusion.failed)
        {
            [mImpl->encoder setVisibilityResultMode:MTLVisibilityResultModeDisabled offset:0];
            return T3D_ERR_FAIL;
        }

        if (mImpl->activeFrameSlot < 0
            || mImpl->activeFrameSlot >= static_cast<int32_t>(kMetalMaxFramesInFlight))
        {
            mImpl->activeOcclusion.failed = true;
            [mImpl->encoder setVisibilityResultMode:MTLVisibilityResultModeDisabled offset:0];
            return T3D_ERR_INVALID_PARAM;
        }

        QueryFrameSlotResources &slotRes = mImpl->queryFrameSlots[mImpl->activeFrameSlot];
        if (slotRes.visibilityBuffer == nil)
        {
            mImpl->activeOcclusion.failed = true;
            [mImpl->encoder setVisibilityResultMode:MTLVisibilityResultModeDisabled offset:0];
            return T3D_ERR_METAL_BUFFER;
        }

        const MTLVisibilityResultMode mode = (mImpl->activeOcclusion.type == QueryType::kBinaryOcclusion)
            ? MTLVisibilityResultModeBoolean : MTLVisibilityResultModeCounting;

        if (mImpl->activeOcclusion.initialSlotUnused && !mImpl->activeOcclusion.slotIndices.empty())
        {
            const uint32_t slotIdx = mImpl->activeOcclusion.slotIndices[0];
            mImpl->activeOcclusion.initialSlotUnused = false;
            [mImpl->encoder setVisibilityResultMode:mode offset:static_cast<NSUInteger>(slotIdx) * sizeof(uint64_t)];
            return T3D_OK;
        }

        // 中途重建了新 Render Encoder：必须分配新槽位，避免覆盖前一段 Pass 写入的样本数
        const uint32_t limit = mImpl->effectiveVisibilitySlotLimit(slotRes.visibilityCapacity);
        if (slotRes.visibilityUsed >= limit)
        {
            mImpl->activeOcclusion.failed = true;
            mImpl->diagnostics.queryRejectedCalls++;
            [mImpl->encoder setVisibilityResultMode:MTLVisibilityResultModeDisabled offset:0];
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "continueActiveOcclusionOnNewEncoder: visibilityResultBuffer slots exhausted (%u/%u); "
                "marking active %s query invalid to avoid partial counts !",
                slotRes.visibilityUsed, limit, getQueryTypeName(mImpl->activeOcclusion.type));
            return T3D_ERR_OUT_OF_BOUND;
        }

        const uint32_t nextSlot = slotRes.visibilityUsed++;
        mImpl->activeOcclusion.slotIndices.push_back(nextSlot);
        mImpl->diagnostics.queryOcclusionEncoderContinuations++;
        [mImpl->encoder setVisibilityResultMode:mode offset:static_cast<NSUInteger>(nextSlot) * sizeof(uint64_t)];
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void MetalContext::reportCommandBufferErrorIfFatal(void *commandBuffer, const char *operation)
    {
        if (commandBuffer == nullptr || mImpl == nullptr)
        {
            return;
        }

        id<MTLCommandBuffer> cb = (__bridge id<MTLCommandBuffer>)commandBuffer;
        if (cb == nil || cb.status != MTLCommandBufferStatusError)
        {
            return;
        }

        NSError *err = cb.error;
        const NSInteger code = (err != nil) ? err.code : 0;
        const DeviceLostReason reason = MapCommandBufferErrorToDeviceLostReason(code);
        if (reason == DeviceLostReason::kNone)
        {
            return;
        }

        if (!isDeviceLost())
        {
            DeviceLostInfo info;
            info.reason = reason;
            info.nativeCode = static_cast<int64_t>(code);
            info.backend = "Metal";
            info.operation = (operation != nullptr) ? String(operation) : String("MTLCommandBuffer");
            info.message = (err != nil && err.localizedDescription != nil)
                ? String([err.localizedDescription UTF8String])
                : String("MTLCommandBuffer completed with fatal GPU error");
            reportDeviceLost(info);
        }
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::flushPendingClears()
    {
        if (mImpl == nullptr || !mImpl->hasAnyPendingClear())
        {
            return T3D_OK;
        }

        if (mImpl->encoder != nil)
        {
            endEncoder();
        }

        TResult ret = ensureEncoder();
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        mImpl->diagnostics.clearOnlyPasses++;
        endEncoder();
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::ensureEncoder()
    {
        endComputeEncoder();
        if (mImpl->encoder != nil)
        {
            return T3D_OK;
        }

        if (mImpl->cmd == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        TResult consistRet = validateCurrentRenderTargetConsistency("ensureEncoder");
        if (T3D_FAILED(consistRet))
        {
            return consistRet;
        }

        id<MTLTexture> colorTexs[T3D_MAX_RENDER_TARGET] {nil};
        id<MTLTexture> resolveTexs[T3D_MAX_RENDER_TARGET] {nil};
        uint32_t colorLevels[T3D_MAX_RENDER_TARGET] {};
        uint32_t colorSlices[T3D_MAX_RENDER_TARGET] {};
        uint32_t colorCount = mImpl->currentColorCount;
        for (uint32_t i = 0; i < colorCount && i < T3D_MAX_RENDER_TARGET; ++i)
        {
            colorTexs[i] = mImpl->currentColors[i];
            resolveTexs[i] = mImpl->currentResolves[i];
            colorLevels[i] = mImpl->currentColorLevels[i];
            colorSlices[i] = mImpl->currentColorSlices[i];
        }
        id<MTLTexture> depthTex = mImpl->currentDepth;
        uint32_t depthLevel = mImpl->currentDepthLevel;
        uint32_t depthSlice = mImpl->currentDepthSlice;

        bool isWindowPass = false;
        MetalWindowPtr passWindow;
        uint32_t passWindowSamples = 1u;

        if (colorCount == 0
            && (mImpl->currentRT == nullptr
                || mImpl->currentRT->getType() == RenderTarget::Type::E_RT_WINDOW))
        {
            if (mImpl->window == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            id<CAMetalDrawable> drawable = (__bridge id<CAMetalDrawable>)mImpl->window->getDrawable();
            if (drawable == nil)
            {
                bool szChg = false;
                bool scChg = false;
                if (!mImpl->window->commitPendingResizeForFrame(szChg, scChg))
                {
                    mImpl->diagnostics.windowPausedSkips++;
                    return T3D_ERR_METAL_DRAWABLE;
                }
                if (szChg)
                {
                    mImpl->diagnostics.windowResizeRefreshes++;
                }
                if (scChg)
                {
                    mImpl->diagnostics.windowBackingScaleChanges++;
                }
                mImpl->window->setFrameActiveHint(true);
                drawable = (__bridge id<CAMetalDrawable>)mImpl->window->acquireDrawable();
                if (drawable != nil)
                {
                    trackPresentedWindow(mImpl->window);
                    mImpl->window->setColorSyncState(MetalWindow::ColorSyncState::kSynced);
                }
            }
            if (drawable == nil || drawable.texture == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "ensureEncoder: nextDrawable returned nil !");
                return T3D_ERR_METAL_DRAWABLE;
            }

            id<MTLTexture> drawableTex = drawable.texture;
            const uint32_t dw = static_cast<uint32_t>(drawableTex.width);
            const uint32_t dh = static_cast<uint32_t>(drawableTex.height);
            passWindow = mImpl->window;
            passWindowSamples = passWindow->getEffectiveSampleCount();
            isWindowPass = true;

            if (passWindowSamples > 1u)
            {
                id<MTLTexture> msaaTex = (__bridge id<MTLTexture>)passWindow->getMsaaColorTexture();
                if (msaaTex == nil
                    || msaaTex.width != dw
                    || msaaTex.height != dh
                    || msaaTex.sampleCount != passWindowSamples
                    || msaaTex.pixelFormat != drawableTex.pixelFormat)
                {
                    if (msaaTex != nil)
                    {
                        mImpl->retainTextureInCurrentFrame(msaaTex);
                    }
                    MTLTextureDescriptor *msaaDesc = [[MTLTextureDescriptor alloc] init];
                    msaaDesc.textureType = MTLTextureType2DMultisample;
                    msaaDesc.pixelFormat = drawableTex.pixelFormat;
                    msaaDesc.width = dw;
                    msaaDesc.height = dh;
                    msaaDesc.mipmapLevelCount = 1;
                    msaaDesc.sampleCount = passWindowSamples;
                    msaaDesc.storageMode = MTLStorageModePrivate;
                    msaaDesc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
                    id<MTLTexture> newMsaaTex = nil;
                    if (!ConsumeFault(mImpl->faultInject.failWindowMsaaColorAllocation))
                    {
                        newMsaaTex = [mImpl->device newTextureWithDescriptor:msaaDesc];
                    }
                    if (newMsaaTex == nil)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "ensureEncoder: failed to create window MSAA color texture (%ux%u, fmt=%lu, samples=%u) !",
                            dw, dh, (unsigned long)drawableTex.pixelFormat, passWindowSamples);
                        return T3D_ERR_METAL_TEXTURE;
                    }
                    passWindow->setMsaaColorTexture((__bridge void *)newMsaaTex);
                    passWindow->setColorSyncState(MetalWindow::ColorSyncState::kSynced);
                    mImpl->diagnostics.windowMsaaColorRebuilds++;
                    msaaTex = newMsaaTex;
                }

                // 若本帧此前经 Blit 直接写入了单采样 Drawable，且本 Pass 需要 Load，先把最新 Drawable 同步回 MSAA 纹理
                if (passWindow->getColorSyncState() == MetalWindow::ColorSyncState::kDrawableNewerThanMsaa
                    && !mImpl->pendingColorClears[0])
                {
                    TResult syncRet = syncDrawableToWindowMsaa(passWindow.get(), (__bridge void *)mImpl->cmd);
                    if (T3D_FAILED(syncRet))
                    {
                        return syncRet;
                    }
                }

                colorTexs[0] = msaaTex;
                resolveTexs[0] = drawableTex;
            }
            else
            {
                if (passWindow->getMsaaColorTexture() != nullptr)
                {
                    passWindow->setMsaaColorTexture(nullptr);
                }
                colorTexs[0] = drawableTex;
                resolveTexs[0] = nil;
            }
            colorLevels[0] = 0;
            colorSlices[0] = 0;
            colorCount = 1;
        }

        bool hasAnyColor = false;
        for (uint32_t i = 0; i < colorCount && i < T3D_MAX_RENDER_TARGET; ++i)
        {
            if (colorTexs[i] != nil)
            {
                hasAnyColor = true;
                break;
            }
        }
        if (!hasAnyColor && depthTex == nil)
        {
            mImpl->diagnostics.rejectedAttachments++;
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "ensureEncoder: render pass has no valid color or depth attachment !");
            return T3D_ERR_INVALID_POINTER;
        }

        // 窗口无外挂深度附件时，按实际 drawable 尺寸、采样数与窗口实例创建或重建持久 Private Depth32Float_Stencil8；
        // 有外挂深度时绝不暗换内部深度，交由下方一致性校验严格检查尺寸、格式与样本数
        if (depthTex == nil && isWindowPass && passWindow != nullptr && colorTexs[0] != nil)
        {
            const uint32_t w = static_cast<uint32_t>(colorTexs[0].width);
            const uint32_t h = static_cast<uint32_t>(colorTexs[0].height);
            const uint32_t sc = std::max<uint32_t>(1u, static_cast<uint32_t>(colorTexs[0].sampleCount));
            id<MTLTexture> winDepth = (__bridge id<MTLTexture>)passWindow->getDepthStencilTexture();
            if (winDepth == nil
                || winDepth.width != w
                || winDepth.height != h
                || winDepth.sampleCount != sc
                || winDepth.pixelFormat != MTLPixelFormatDepth32Float_Stencil8)
            {
                if (winDepth != nil)
                {
                    mImpl->retainTextureInCurrentFrame(winDepth);
                }
                MTLTextureDescriptor *depthDesc = [[MTLTextureDescriptor alloc] init];
                depthDesc.textureType = (sc > 1) ? MTLTextureType2DMultisample : MTLTextureType2D;
                depthDesc.pixelFormat = MTLPixelFormatDepth32Float_Stencil8;
                depthDesc.width = w;
                depthDesc.height = h;
                depthDesc.mipmapLevelCount = 1;
                depthDesc.sampleCount = sc;
                depthDesc.storageMode = MTLStorageModePrivate;
                depthDesc.usage = MTLTextureUsageRenderTarget;
                id<MTLTexture> newWindowDepth = nil;
                if (!ConsumeFault(mImpl->faultInject.failWindowDepthAllocation))
                {
                    newWindowDepth = [mImpl->device newTextureWithDescriptor:depthDesc];
                }
                if (newWindowDepth == nil)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "ensureEncoder: failed to create window Depth32Float_Stencil8 texture (%ux%u, samples=%u) !",
                        w, h, sc);
                    return T3D_ERR_METAL_TEXTURE;
                }
                passWindow->setDepthStencilTexture((__bridge void *)newWindowDepth);
                mImpl->diagnostics.windowDepthRebuilds++;
                winDepth = newWindowDepth;
            }
            depthTex = winDepth;
            depthLevel = 0;
            depthSlice = 0;
        }

        // 从首个有效渲染附件（纯深度用深度）按所选 mip 取得基准尺寸与真实采样数，并逐一检查全部颜色/Resolve/深度附件
        uint32_t passTargetW = 0;
        uint32_t passTargetH = 0;
        uint32_t detectedSampleCount = 0;
        for (uint32_t i = 0; i < colorCount && i < T3D_MAX_RENDER_TARGET; ++i)
        {
            if (colorTexs[i] == nil)
            {
                continue;
            }
            if (colorLevels[i] >= colorTexs[i].mipmapLevelCount
                || colorSlices[i] >= GetTextureTotalSlices(colorTexs[i]))
            {
                mImpl->diagnostics.rejectedAttachments++;
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "ensureEncoder: color attachment %u level=%u / slice=%u out of bounds !",
                    i, colorLevels[i], colorSlices[i]);
                return T3D_ERR_OUT_OF_BOUND;
            }
            const uint32_t tw = TextureSubresource::getMipSize(static_cast<uint32_t>(colorTexs[i].width), colorLevels[i]);
            const uint32_t th = TextureSubresource::getMipSize(static_cast<uint32_t>(colorTexs[i].height), colorLevels[i]);
            const uint32_t sc = std::max<uint32_t>(1u, static_cast<uint32_t>(colorTexs[i].sampleCount));
            if (tw == 0 || th == 0)
            {
                mImpl->diagnostics.rejectedAttachments++;
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "ensureEncoder: color attachment %u has zero dimension (%ux%u) !", i, tw, th);
                return T3D_ERR_INVALID_PARAM;
            }
            if (detectedSampleCount == 0)
            {
                passTargetW = tw;
                passTargetH = th;
                detectedSampleCount = sc;
            }
            else
            {
                if (tw != passTargetW || th != passTargetH)
                {
                    mImpl->diagnostics.rejectedAttachments++;
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "ensureEncoder: color attachment %u mip %u size (%ux%u) mismatches reference (%ux%u) !",
                        i, colorLevels[i], tw, th, passTargetW, passTargetH);
                    return T3D_ERR_INVALID_PARAM;
                }
                if (sc != detectedSampleCount)
                {
                    mImpl->diagnostics.rejectedAttachments++;
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "ensureEncoder: color attachment %u sampleCount (%u) mismatches reference (%u) !",
                        i, sc, detectedSampleCount);
                    return T3D_ERR_INVALID_PARAM;
                }
            }

            if (resolveTexs[i] != nil)
            {
                if (sc <= 1)
                {
                    mImpl->diagnostics.rejectedAttachments++;
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "ensureEncoder: color attachment %u has resolveTexture attached to single-sample target !", i);
                    return T3D_ERR_INVALID_PARAM;
                }
                if (resolveTexs[i] == colorTexs[i]
                    || colorLevels[i] != 0
                    || colorSlices[i] != 0
                    || resolveTexs[i].sampleCount != 1
                    || resolveTexs[i].pixelFormat != colorTexs[i].pixelFormat
                    || resolveTexs[i].width != colorTexs[i].width
                    || resolveTexs[i].height != colorTexs[i].height)
                {
                    mImpl->diagnostics.rejectedAttachments++;
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "ensureEncoder: color attachment %u resolveTexture mismatch "
                        "(color=%ux%u fmt=%lu sc=%u vs resolve=%lux%lu fmt=%lu sc=%lu) !",
                        i, tw, th, (unsigned long)colorTexs[i].pixelFormat, sc,
                        (unsigned long)resolveTexs[i].width, (unsigned long)resolveTexs[i].height,
                        (unsigned long)resolveTexs[i].pixelFormat, (unsigned long)resolveTexs[i].sampleCount);
                    return T3D_ERR_INVALID_PARAM;
                }
            }
        }

        if (depthTex != nil)
        {
            if (depthLevel >= depthTex.mipmapLevelCount
                || depthSlice >= GetTextureTotalSlices(depthTex))
            {
                mImpl->diagnostics.rejectedAttachments++;
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "ensureEncoder: depth attachment level=%u / slice=%u out of bounds !",
                    depthLevel, depthSlice);
                return T3D_ERR_OUT_OF_BOUND;
            }
            const uint32_t dw = TextureSubresource::getMipSize(static_cast<uint32_t>(depthTex.width), depthLevel);
            const uint32_t dh = TextureSubresource::getMipSize(static_cast<uint32_t>(depthTex.height), depthLevel);
            const uint32_t dsc = std::max<uint32_t>(1u, static_cast<uint32_t>(depthTex.sampleCount));
            if (dw == 0 || dh == 0)
            {
                mImpl->diagnostics.rejectedAttachments++;
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "ensureEncoder: depth attachment has zero dimension (%ux%u) !", dw, dh);
                return T3D_ERR_INVALID_PARAM;
            }
            if (detectedSampleCount == 0)
            {
                passTargetW = dw;
                passTargetH = dh;
                detectedSampleCount = dsc;
            }
            else
            {
                if (dw != passTargetW || dh != passTargetH)
                {
                    mImpl->diagnostics.rejectedAttachments++;
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "ensureEncoder: depth attachment mip %u size (%ux%u) mismatches color attachments (%ux%u) !",
                        depthLevel, dw, dh, passTargetW, passTargetH);
                    return T3D_ERR_INVALID_PARAM;
                }
                if (dsc != detectedSampleCount)
                {
                    mImpl->diagnostics.rejectedAttachments++;
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "ensureEncoder: depth attachment sampleCount (%u) mismatches color attachments (%u) !",
                        dsc, detectedSampleCount);
                    return T3D_ERR_INVALID_PARAM;
                }
            }
        }

        const uint32_t resolvedSampleCount = (detectedSampleCount > 0) ? detectedSampleCount : 1u;
        if (resolvedSampleCount > 1 && ![mImpl->device supportsTextureSampleCount:resolvedSampleCount])
        {
            mImpl->diagnostics.rejectedAttachments++;
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "ensureEncoder: device does not support attachment sampleCount (%u) !", resolvedSampleCount);
            return T3D_ERR_INVALID_PARAM;
        }

        const bool canStoreAndResolve = SupportsStoreAndMultisampleResolve(mImpl->device)
            && !mImpl->faultInject.forceDisableStoreAndResolve;

        MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
        MTLPixelFormat resolvedColorFormats[T3D_MAX_RENDER_TARGET];
        bool passResolves[T3D_MAX_RENDER_TARGET] {};
        for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
        {
            resolvedColorFormats[i] = MTLPixelFormatInvalid;
        }

        bool consumedAnyClear = false;
        bool consumedColorClears[T3D_MAX_RENDER_TARGET] {};
        bool consumedDepthClear = false;
        bool consumedStencilClear = false;
        uint32_t passStoreAndResolveCount = 0;

        for (uint32_t i = 0; i < colorCount && i < T3D_MAX_RENDER_TARGET; ++i)
        {
            if (colorTexs[i] == nil)
                continue;
            pass.colorAttachments[i].texture = colorTexs[i];
            pass.colorAttachments[i].level = colorLevels[i];
            pass.colorAttachments[i].slice = colorSlices[i];
            if (mImpl->pendingColorClears[i])
            {
                pass.colorAttachments[i].loadAction = MTLLoadActionClear;
                pass.colorAttachments[i].clearColor = mImpl->clearColors[i];
                consumedColorClears[i] = true;
                consumedAnyClear = true;
            }
            else
            {
                pass.colorAttachments[i].loadAction = MTLLoadActionLoad;
            }

            if (resolveTexs[i] != nil && colorTexs[i].sampleCount > 1)
            {
                if (canStoreAndResolve)
                {
                    // 同时保留原多采样样本（供同帧/跨 Pass Load）并输出最新单采样 Resolve
                    pass.colorAttachments[i].storeAction = MTLStoreActionStoreAndMultisampleResolve;
                    pass.colorAttachments[i].resolveTexture = resolveTexs[i];
                    pass.colorAttachments[i].resolveLevel = 0;
                    pass.colorAttachments[i].resolveSlice = 0;
                    passResolves[i] = true;
                    ++passStoreAndResolveCount;
                }
                else
                {
                    // 不支持 StoreAndMultisampleResolve 时先 Store 保留原样本，读取前走独立 Resolve 路径
                    pass.colorAttachments[i].storeAction = MTLStoreActionStore;
                    pass.colorAttachments[i].resolveTexture = nil;
                    passResolves[i] = false;
                }
            }
            else
            {
                pass.colorAttachments[i].storeAction = MTLStoreActionStore;
            }
            resolvedColorFormats[i] = colorTexs[i].pixelFormat;
        }

        MTLPixelFormat resolvedDepthFormat = MTLPixelFormatInvalid;
        MTLPixelFormat resolvedStencilFormat = MTLPixelFormatInvalid;
        const bool depthReadOnly = (mImpl->currentDepthStencilReadOnly & kReadOnlyDepth) != 0;
        const bool stencilReadOnly = (mImpl->currentDepthStencilReadOnly & kReadOnlyStencil) != 0;
        if (depthTex != nil)
        {
            if (depthReadOnly && mImpl->pendingDepthClear)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "ensureEncoder: pending depth clear is forbidden while depth attachment is read-only !");
                return T3D_ERR_INVALID_PARAM;
            }
            if (stencilReadOnly && HasStencil(depthTex.pixelFormat) && mImpl->pendingStencilClear)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "ensureEncoder: pending stencil clear is forbidden while stencil attachment is read-only !");
                return T3D_ERR_INVALID_PARAM;
            }

            // 外挂深度/模板（含 MSAA）及可能同帧重开的窗口深度/模板均使用 Store，确保拆 Pass 后 Load 与跨 Pass 采样完整；
            // 只读分量强制 Load 禁止 Clear/丢弃或隐式改写
            pass.depthAttachment.texture = depthTex;
            pass.depthAttachment.level = depthLevel;
            pass.depthAttachment.slice = depthSlice;
            if (!depthReadOnly && mImpl->pendingDepthClear)
            {
                pass.depthAttachment.loadAction = MTLLoadActionClear;
                pass.depthAttachment.clearDepth = mImpl->clearDepth;
                consumedDepthClear = true;
                consumedAnyClear = true;
            }
            else
            {
                pass.depthAttachment.loadAction = MTLLoadActionLoad;
            }
            pass.depthAttachment.storeAction = MTLStoreActionStore;
            resolvedDepthFormat = depthTex.pixelFormat;

            if (HasStencil(depthTex.pixelFormat))
            {
                pass.stencilAttachment.texture = depthTex;
                pass.stencilAttachment.level = depthLevel;
                pass.stencilAttachment.slice = depthSlice;
                if (!stencilReadOnly && mImpl->pendingStencilClear)
                {
                    pass.stencilAttachment.loadAction = MTLLoadActionClear;
                    pass.stencilAttachment.clearStencil = mImpl->clearStencil;
                    consumedStencilClear = true;
                    consumedAnyClear = true;
                }
                else
                {
                    pass.stencilAttachment.loadAction = MTLLoadActionLoad;
                }
                pass.stencilAttachment.storeAction = MTLStoreActionStore;
                resolvedStencilFormat = depthTex.pixelFormat;
            }
        }

        // 创建 Render encoder 之前将当前帧槽独占的 visibilityResultBuffer 挂载到 pass descriptor
        if (mImpl->activeFrameSlot >= 0
            && mImpl->activeFrameSlot < static_cast<int32_t>(kMetalMaxFramesInFlight))
        {
            id<MTLBuffer> visBuf = mImpl->queryFrameSlots[mImpl->activeFrameSlot].visibilityBuffer;
            if (visBuf != nil)
            {
                pass.visibilityResultBuffer = visBuf;
                mImpl->retainBufferInCurrentFrame(visBuf);
            }
        }

        id<MTLRenderCommandEncoder> newEncoder = nil;
        if (!ConsumeFault(mImpl->faultInject.failRenderEncoder))
        {
            newEncoder = [mImpl->cmd renderCommandEncoderWithDescriptor:pass];
        }
        if (newEncoder == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "ensureEncoder: renderCommandEncoderWithDescriptor returned nil !");
            return T3D_ERR_METAL_DEVICE;
        }

        // 仅在 encoder 创建成功后才提交状态、标记写入版本并清除已消费的 pending 标志
        mImpl->encoder = newEncoder;
        mImpl->encoderDSSValid = false;
        mImpl->activeColorAttachmentCount = colorCount;
        mImpl->activePassWindow = (isWindowPass && passWindowSamples > 1u) ? passWindow : nullptr;
        mImpl->activePassWindowResolves = (isWindowPass && passWindowSamples > 1u && passResolves[0]);
        if (isWindowPass && passWindow != nullptr && passWindowSamples > 1u)
        {
            passWindow->setColorSyncState(MetalWindow::ColorSyncState::kMsaaNewerThanDrawable);
            if (!consumedColorClears[0])
            {
                mImpl->diagnostics.windowMsaaLoadPasses++;
            }
        }
        for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
        {
            mImpl->colorFormats[i] = resolvedColorFormats[i];
            mImpl->activeColorResolvesInPass[i] = passResolves[i];
            if (resolvedColorFormats[i] != MTLPixelFormatInvalid && mImpl->currentColorPBs[i] != nullptr)
            {
                // 每次向颜色附件写入立即使旧 Resolve 失效
                mImpl->currentColorPBs[i]->markNativeModified();
            }
            if (consumedColorClears[i])
            {
                mImpl->pendingColorClears[i] = false;
            }
        }
        if (consumedDepthClear)
        {
            mImpl->pendingDepthClear = false;
        }
        if (consumedStencilClear)
        {
            mImpl->pendingStencilClear = false;
        }
        mImpl->depthFormat = resolvedDepthFormat;
        mImpl->stencilFormat = resolvedStencilFormat;
        mImpl->activeSampleCount = resolvedSampleCount;
        mImpl->activeTargetWidth = passTargetW;
        mImpl->activeTargetHeight = passTargetH;

        mImpl->encoderGen++;
        mImpl->diagnostics.encoderCreations++;
        mImpl->diagnostics.lastPassSampleCount = resolvedSampleCount;
        if (depthTex != nil && depthReadOnly)
        {
            mImpl->diagnostics.readOnlyDepthPasses++;
        }
        if (depthTex != nil && HasStencil(depthTex.pixelFormat) && stencilReadOnly)
        {
            mImpl->diagnostics.readOnlyStencilPasses++;
        }
        if (passStoreAndResolveCount > 0)
        {
            mImpl->diagnostics.storeAndResolvePasses++;
        }
        if (consumedAnyClear)
        {
            mImpl->diagnostics.clearPasses++;
        }

        // 新 encoder 创建时将所有当前已绑定的有效槽标脏，供绘制前统一重放
        mImpl->markBoundVBDirty();
        mImpl->vsBindings.markBoundDirty();
        mImpl->psBindings.markBoundDirty();

        TResult stateRet = applyEncoderState();
        if (T3D_FAILED(stateRet))
        {
            // 不能在只读状态创建失败后留下未绑定安全 DSS 的编码器
            endEncoder();
            return stateRet;
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void MetalContext::updateScissorState()
    {
        uint32_t w = 0;
        uint32_t h = 0;
        getCurrentTargetSize(w, h);

        const bool scissorEnabled = (mImpl->rasterState != nullptr
            && mImpl->rasterState->getDesc().ScissorEnable
            && mImpl->hasScissor);

        if (!scissorEnabled)
        {
            mImpl->scissorEmpty = false;
            if (mImpl->encoder != nil && w > 0 && h > 0)
            {
                MTLScissorRect fullRect = { 0, 0, static_cast<NSUInteger>(w), static_cast<NSUInteger>(h) };
                [mImpl->encoder setScissorRect:fullRect];
            }
            return;
        }

        if (w == 0 || h == 0)
        {
            mImpl->scissorEmpty = true;
            return;
        }

        // 用有符号 64 位计算 [x, x+w) x [y, y+h) 与 [0, targetW) x [0, targetH) 的交集；
        // 仅窗口目标按逻辑点与实际物理像素之比换算并裁剪，离屏 RT 保持像素坐标不缩放
        int64_t sx0 = static_cast<int64_t>(mImpl->scissorX);
        int64_t sy0 = static_cast<int64_t>(mImpl->scissorY);
        int64_t sx1 = sx0 + static_cast<int64_t>(mImpl->scissorWidth);
        int64_t sy1 = sy0 + static_cast<int64_t>(mImpl->scissorHeight);

        const bool isWindowTarget = (mImpl->currentColorCount == 0
            && (mImpl->currentRT == nullptr
                || mImpl->currentRT->getType() == RenderTarget::Type::E_RT_WINDOW)
            && mImpl->window != nullptr);
        if (isWindowTarget)
        {
            const uint32_t logicalW = mImpl->window->getLogicalWidth();
            const uint32_t logicalH = mImpl->window->getLogicalHeight();
            if (logicalW > 0u && logicalH > 0u && (logicalW != w || logicalH != h))
            {
                const double scaleX = static_cast<double>(w) / static_cast<double>(logicalW);
                const double scaleY = static_cast<double>(h) / static_cast<double>(logicalH);
                const int64_t clampBound = 1000000000LL;
                const double cx0 = static_cast<double>(std::clamp(sx0, -clampBound, clampBound));
                const double cy0 = static_cast<double>(std::clamp(sy0, -clampBound, clampBound));
                const double cx1 = static_cast<double>(std::clamp(sx1, -clampBound, clampBound));
                const double cy1 = static_cast<double>(std::clamp(sy1, -clampBound, clampBound));
                sx0 = static_cast<int64_t>(std::floor(cx0 * scaleX));
                sy0 = static_cast<int64_t>(std::floor(cy0 * scaleY));
                sx1 = static_cast<int64_t>(std::ceil(cx1 * scaleX));
                sy1 = static_cast<int64_t>(std::ceil(cy1 * scaleY));
            }
        }

        const int64_t ix0 = std::max<int64_t>(0, sx0);
        const int64_t iy0 = std::max<int64_t>(0, sy0);
        const int64_t ix1 = std::min<int64_t>(static_cast<int64_t>(w), sx1);
        const int64_t iy1 = std::min<int64_t>(static_cast<int64_t>(h), sy1);

        if (ix1 <= ix0 || iy1 <= iy0)
        {
            // 空交集：禁止向 Metal 提交零面积或越界矩形，后续绘制跳过原生 Draw
            mImpl->scissorEmpty = true;
            return;
        }

        mImpl->scissorEmpty = false;
        if (mImpl->encoder != nil)
        {
            MTLScissorRect clipped;
            clipped.x = static_cast<NSUInteger>(ix0);
            clipped.y = static_cast<NSUInteger>(iy0);
            clipped.width = static_cast<NSUInteger>(ix1 - ix0);
            clipped.height = static_cast<NSUInteger>(iy1 - iy0);
            [mImpl->encoder setScissorRect:clipped];
        }
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::resolveActiveDepthStencilState(void *&outNativeDSS, uint32_t &outStencilRef)
    {
        outNativeDSS = nullptr;
        outStencilRef = 0;

        if (mImpl == nullptr || mImpl->device == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        MetalDepthStencilState *targetState = (mImpl->depthState != nullptr)
            ? mImpl->depthState.get()
            : mImpl->defaultDepthState.get();
        if (targetState == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "resolveActiveDepthStencilState: neither custom nor default DepthStencilState is available !");
            return T3D_ERR_INVALID_POINTER;
        }

        const uint32_t mask = mImpl->currentDepthStencilReadOnly & kReadOnlyDepthStencil;
        const void *curDeviceTag = (__bridge const void *)mImpl->device;
        if (targetState->getDeviceTag() != curDeviceTag)
        {
            targetState->setDeviceTag(curDeviceTag);
        }

        void *cached = targetState->getVariantNative(mask);
        if (cached != nullptr)
        {
            if (mask != kDepthStencilWritable)
            {
                mImpl->diagnostics.dssVariantCacheHits++;
            }
            outNativeDSS = cached;
            outStencilRef = targetState->getStencilRef();
            return T3D_OK;
        }

        if (mask != kDepthStencilWritable)
        {
            mImpl->diagnostics.dssVariantCacheMisses++;
        }

        MTLDepthStencilDescriptor *desc = BuildMTLDepthStencilDescriptor(targetState->getDesc(), mask);
        id<MTLDepthStencilState> native = nil;
        if (!ConsumeFault(mImpl->faultInject.failDepthStencilStateCreation))
        {
            native = [mImpl->device newDepthStencilStateWithDescriptor:desc];
        }
        if (native == nil)
        {
            mImpl->diagnostics.dssVariantCreationFailures++;
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "resolveActiveDepthStencilState: failed to create MTLDepthStencilState variant for readOnlyMask=0x%X (never falling back to writable DSS) !",
                mask);
            return T3D_ERR_METAL_PSO;
        }

        targetState->setVariantNative(mask, (__bridge void *)native);
        if (mask != kDepthStencilWritable)
        {
            mImpl->diagnostics.dssVariantCreations++;
        }
        outNativeDSS = targetState->getVariantNative(mask);
        outStencilRef = targetState->getStencilRef();
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::applyEncoderState()
    {
        if (mImpl->encoder == nil)
        {
            return T3D_OK;
        }

        uint32_t w = 0;
        uint32_t h = 0;
        getCurrentTargetSize(w, h);
        if (w == 0 || h == 0)
        {
            return T3D_OK;
        }

        MTLViewport vp;
        const double rawOriginX = mImpl->viewport.Left * static_cast<double>(w);
        const double rawOriginY = mImpl->viewport.Top * static_cast<double>(h);
        const double rawWidth = mImpl->viewport.Width * static_cast<double>(w);
        const double rawHeight = mImpl->viewport.Height * static_cast<double>(h);
        vp.originX = std::clamp(rawOriginX, 0.0, static_cast<double>(w));
        vp.originY = std::clamp(rawOriginY, 0.0, static_cast<double>(h));
        const double availW = std::max<double>(1.0, static_cast<double>(w) - vp.originX);
        const double availH = std::max<double>(1.0, static_cast<double>(h) - vp.originY);
        vp.width = std::clamp(std::max<double>(1.0, rawWidth), 1.0, availW);
        vp.height = std::clamp(std::max<double>(1.0, rawHeight), 1.0, availH);
        vp.znear = mImpl->viewport.MinDepth;
        vp.zfar = mImpl->viewport.MaxDepth;
        [mImpl->encoder setViewport:vp];

        updateScissorState();

        if (mImpl->rasterState != nullptr)
        {
            const RasterizerDesc &rd = mImpl->rasterState->getDesc();
            [mImpl->encoder setCullMode:MetalMapCull(rd.CullMode)];
            [mImpl->encoder setFrontFacingWinding:MetalMapWinding(rd.FrontAnticlockwise)];
            [mImpl->encoder setTriangleFillMode:MetalMapFill(rd.FillMode)];
            [mImpl->encoder setDepthBias:rd.DepthBias slopeScale:rd.SlopeScaledDepthBias clamp:rd.DepthBiasClamp];
            if (@available(macOS 10.11, iOS 11.0, *))
            {
                const MTLDepthClipMode clipMode = rd.DepthClipEnable ? MTLDepthClipModeClip : MTLDepthClipModeClamp;
                [mImpl->encoder setDepthClipMode:clipMode];
                if (rd.DepthClipEnable)
                {
                    mImpl->diagnostics.depthClipModeClipSets++;
                }
                else
                {
                    mImpl->diagnostics.depthClipModeClampSets++;
                }
            }
        }
        else
        {
            const RasterizerDesc defaultRd {};
            [mImpl->encoder setCullMode:MetalMapCull(defaultRd.CullMode)];
            [mImpl->encoder setFrontFacingWinding:MetalMapWinding(defaultRd.FrontAnticlockwise)];
            [mImpl->encoder setTriangleFillMode:MetalMapFill(defaultRd.FillMode)];
            [mImpl->encoder setDepthBias:0.0f slopeScale:0.0f clamp:0.0f];
            if (@available(macOS 10.11, iOS 11.0, *))
            {
                [mImpl->encoder setDepthClipMode:MTLDepthClipModeClip];
                mImpl->diagnostics.depthClipModeClipSets++;
            }
        }

        void *nativeDSS = nullptr;
        uint32_t stencilRef = 0;
        TResult dssRet = resolveActiveDepthStencilState(nativeDSS, stencilRef);
        if (T3D_FAILED(dssRet) || nativeDSS == nullptr)
        {
            mImpl->encoderDSSValid = false;
            return T3D_FAILED(dssRet) ? dssRet : T3D_ERR_METAL_PSO;
        }

        if (mImpl->timestampFencePendingForRender
            && mImpl->timestampFenceUpdatedInCmd
            && mImpl->timestampFence != nil)
        {
            // 等待前序时间戳 Blit Pass 完成，保证后续绘制严格位于该时间戳采样点之后
            [mImpl->encoder waitForFence:mImpl->timestampFence beforeStages:MTLRenderStageVertex];
            mImpl->timestampFencePendingForRender = false;
        }

        id<MTLDepthStencilState> dss = (__bridge id<MTLDepthStencilState>)nativeDSS;
        [mImpl->encoder setDepthStencilState:dss];
        [mImpl->encoder setStencilReferenceValue:stencilRef];
        mImpl->encoderDSSValid = true;
        [mImpl->encoder setBlendColorRed:mImpl->blendConstant[0] green:mImpl->blendConstant[1]
            blue:mImpl->blendConstant[2] alpha:mImpl->blendConstant[3]];

        // 若有活跃遮挡查询跨越了 encoder 重建，为其分配新槽并恢复 visibility result mode
        continueActiveOcclusionOnNewEncoder();
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    bool MetalContext::hasValidCandidateTarget() const
    {
        if (mImpl == nullptr)
        {
            return false;
        }

        for (uint32_t i = 0; i < mImpl->currentColorCount && i < T3D_MAX_RENDER_TARGET; ++i)
        {
            if (mImpl->currentColors[i] != nil)
            {
                return true;
            }
        }
        if (mImpl->currentDepth != nil)
        {
            return true;
        }
        if (mImpl->currentColorCount == 0
            && (mImpl->currentRT == nullptr
                || mImpl->currentRT->getType() == RenderTarget::Type::E_RT_WINDOW)
            && mImpl->window != nullptr)
        {
            return true;
        }
        return false;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::validateDrawPreconditions(bool indexed) const
    {
        if (mImpl == nullptr || mImpl->cmd == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        if (mImpl->vsBoundInvalid || mImpl->vs == nullptr || mImpl->vs->getNativeObject() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "draw rejected: vertex shader is missing or has no native MTLFunction !");
            return T3D_ERR_INVALID_POINTER;
        }

        // 允许显式 setPixelShader(nullptr)，但非空 PS 缺少原生 MTLFunction 时必须拒绝绘制
        if (mImpl->psBoundInvalid || (mImpl->ps != nullptr && mImpl->ps->getNativeObject() == nullptr))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "draw rejected: non-null pixel shader has no native MTLFunction !");
            return T3D_ERR_INVALID_POINTER;
        }

        if (!hasValidCandidateTarget())
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "draw rejected: render target has no valid color or depth attachment !");
            return T3D_ERR_INVALID_POINTER;
        }

        TResult consistRet = validateCurrentRenderTargetConsistency("draw");
        if (T3D_FAILED(consistRet))
        {
            return consistRet;
        }

        if (mImpl->isCurrentReadOnlyMaskDesynced())
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "draw rejected: bound RenderTarget depth-stencil read-only flags changed (0x%X -> 0x%X) without rebinding via setRenderTarget !",
                mImpl->currentDepthStencilReadOnly,
                mImpl->currentRT->getDepthStencilReadOnly());
            return T3D_ERR_INVALID_PARAM;
        }

        if (mImpl->depthStateBoundInvalid)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "draw rejected: active DepthStencilState is invalid or failed read-only variant creation !");
            return T3D_ERR_METAL_PSO;
        }

        if (indexed && (mImpl->ib == nullptr || mImpl->ib->getNativeObject() == nullptr))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "draw rejected: index buffer is not bound !");
            return T3D_ERR_INVALID_POINTER;
        }

        if (mImpl->vertexDecl != nullptr)
        {
            const VertexAttributes &attrs = mImpl->vertexDecl->getAttributes();
            if (attrs.size() > kMetalMaxVertexAttributes)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "draw rejected: vertex attribute count %zu exceeds limit %u !",
                    attrs.size(), kMetalMaxVertexAttributes);
                return T3D_ERR_INVALID_PARAM;
            }
            for (const VertexAttribute &a : attrs)
            {
                const uint32_t slot = a.getSlot();
                if (slot >= kMetalMaxVertexBufferSlots)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "draw rejected: vertex attribute slot %u exceeds limit %u !",
                        slot, kMetalMaxVertexBufferSlots);
                    return T3D_ERR_OUT_OF_BOUND;
                }
                if (mImpl->vb[slot].resource == nullptr
                    || mImpl->vb[slot].resource->getNativeObject() == nullptr)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "draw rejected: vertex declaration requires VB slot %u, which is unbound !", slot);
                    return T3D_ERR_INVALID_POINTER;
                }
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::ensureResolveUpToDate(MetalPixelBuffer2D *pb, void *commandBuffer)
    {
        if (pb == nullptr || !pb->isResolveDirty())
        {
            return T3D_OK;
        }

        id<MTLCommandBuffer> targetCmd = (commandBuffer != nullptr)
            ? (__bridge id<MTLCommandBuffer>)commandBuffer
            : ((mImpl != nullptr) ? mImpl->cmd : nil);
        if (mImpl == nullptr || mImpl->device == nil || targetCmd == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        if (pb->isDepth() || pb->getNativeObject() == nullptr || pb->getResolveNative() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "ensureResolveUpToDate: multisample texture has no valid color resolve target !");
            return T3D_ERR_INVALID_PARAM;
        }

        id<MTLTexture> srcTex = (__bridge id<MTLTexture>)pb->getNativeObject();
        id<MTLTexture> dstTex = (__bridge id<MTLTexture>)pb->getResolveNative();
        if (srcTex == nil || dstTex == nil || srcTex.sampleCount <= 1 || dstTex.sampleCount != 1)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "ensureResolveUpToDate: invalid source/resolve sampleCount (%lu -> %lu) !",
                (unsigned long)srcTex.sampleCount, (unsigned long)dstTex.sampleCount);
            return T3D_ERR_INVALID_PARAM;
        }

        if ((srcTex.usage & MTLTextureUsageShaderRead) == 0
            || (dstTex.usage & MTLTextureUsageRenderTarget) == 0
            || IsDepthPixelFormat(srcTex.pixelFormat)
            || IsIntegerPixelFormat(srcTex.pixelFormat)
            || srcTex.pixelFormat != dstTex.pixelFormat
            || srcTex.width != dstTex.width
            || srcTex.height != dstTex.height)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "ensureResolveUpToDate: fallback resolve rejected due to incompatible usage/format/size !");
            return T3D_ERR_INVALID_PARAM;
        }

        // 编译并缓存独立全屏 MSAA Resolve 着色器（读取原多采样纹理求平均写入单采样 Resolve，完整保留原样本）
        if (mImpl->fallbackResolveVS == nil || mImpl->fallbackResolvePS == nil)
        {
            static const char *kFallbackResolveMSL =
                "#include <metal_stdlib>\n"
                "using namespace metal;\n"
                "struct T3DResolveVSOut { float4 position [[position]]; };\n"
                "vertex T3DResolveVSOut t3d_msaa_resolve_vs(uint vid [[vertex_id]])\n"
                "{\n"
                "    float2 pos[3] = { float2(-1.0f, -1.0f), float2(3.0f, -1.0f), float2(-1.0f, 3.0f) };\n"
                "    T3DResolveVSOut out;\n"
                "    out.position = float4(pos[vid], 0.0f, 1.0f);\n"
                "    return out;\n"
                "}\n"
                "fragment float4 t3d_msaa_resolve_ps(T3DResolveVSOut in [[stage_in]],\n"
                "    texture2d_ms<float> msTex [[texture(0)]])\n"
                "{\n"
                "    uint2 coord = uint2(in.position.xy);\n"
                "    uint n = msTex.get_num_samples();\n"
                "    float4 sum = float4(0.0f);\n"
                "    for (uint i = 0; i < n; ++i)\n"
                "    {\n"
                "        sum += msTex.read(coord, i);\n"
                "    }\n"
                "    return (n > 0) ? (sum / float(n)) : float4(0.0f);\n"
                "}\n";

            NSError *libErr = nil;
            NSString *srcStr = [NSString stringWithUTF8String:kFallbackResolveMSL];
            id<MTLLibrary> lib = [mImpl->device newLibraryWithSource:srcStr options:nil error:&libErr];
            if (lib == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "ensureResolveUpToDate: failed to compile fallback resolve library: %s",
                    libErr != nil ? [[libErr localizedDescription] UTF8String] : "unknown");
                return T3D_ERR_METAL_SHADER;
            }
            mImpl->fallbackResolveVS = [lib newFunctionWithName:@"t3d_msaa_resolve_vs"];
            mImpl->fallbackResolvePS = [lib newFunctionWithName:@"t3d_msaa_resolve_ps"];
            if (mImpl->fallbackResolveVS == nil || mImpl->fallbackResolvePS == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "ensureResolveUpToDate: failed to obtain fallback resolve functions !");
                return T3D_ERR_METAL_SHADER;
            }
        }

        const uint32_t fmtKey = static_cast<uint32_t>(dstTex.pixelFormat);
        id<MTLRenderPipelineState> resolvePSO = nil;
        auto psoIt = mImpl->fallbackResolvePSOs.find(fmtKey);
        if (psoIt != mImpl->fallbackResolvePSOs.end())
        {
            resolvePSO = psoIt->second;
        }
        else
        {
            MTLRenderPipelineDescriptor *pDesc = [[MTLRenderPipelineDescriptor alloc] init];
            pDesc.vertexFunction = mImpl->fallbackResolveVS;
            pDesc.fragmentFunction = mImpl->fallbackResolvePS;
            pDesc.rasterSampleCount = 1;
            pDesc.colorAttachments[0].pixelFormat = dstTex.pixelFormat;
            NSError *psoErr = nil;
            resolvePSO = [mImpl->device newRenderPipelineStateWithDescriptor:pDesc error:&psoErr];
            if (resolvePSO == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "ensureResolveUpToDate: failed to create fallback resolve PSO (fmt=%lu): %s",
                    (unsigned long)dstTex.pixelFormat,
                    psoErr != nil ? [[psoErr localizedDescription] UTF8String] : "unknown");
                return T3D_ERR_METAL_PSO;
            }
            mImpl->fallbackResolvePSOs.emplace(fmtKey, resolvePSO);
        }

        // 若使用帧内命令缓冲且主编码器处于打开状态，先安全收口（主 Pass 附件均已 Store，后续 ensureEncoder 无损 Load）
        if (commandBuffer == nullptr && mImpl->encoder != nil)
        {
            endEncoder();
        }

        MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
        rpd.colorAttachments[0].texture = dstTex;
        rpd.colorAttachments[0].loadAction = MTLLoadActionDontCare;
        rpd.colorAttachments[0].storeAction = MTLStoreActionStore;

        id<MTLRenderCommandEncoder> enc = [targetCmd renderCommandEncoderWithDescriptor:rpd];
        if (enc == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "ensureResolveUpToDate: failed to create fallback resolve encoder !");
            return T3D_ERR_METAL_DEVICE;
        }

        MTLViewport vp { 0.0, 0.0, static_cast<double>(dstTex.width), static_cast<double>(dstTex.height), 0.0, 1.0 };
        [enc setViewport:vp];
        [enc setRenderPipelineState:resolvePSO];
        [enc setFragmentTexture:srcTex atIndex:0];
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        [enc endEncoding];

        // 外部独立命令缓冲由调用方在提交并确认完成后再 markResolveSynced
        if (commandBuffer == nullptr)
        {
            pb->markResolveSynced();
        }
        mImpl->diagnostics.fallbackResolves++;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::ensureWindowMsaaResolvedToDrawable(MetalWindow *window, void *commandBuffer)
    {
        if (window == nullptr || window->getEffectiveSampleCount() <= 1u
            || window->getColorSyncState() != MetalWindow::ColorSyncState::kMsaaNewerThanDrawable)
        {
            return T3D_OK;
        }

        id<MTLCommandBuffer> targetCmd = (commandBuffer != nullptr)
            ? (__bridge id<MTLCommandBuffer>)commandBuffer
            : ((mImpl != nullptr) ? mImpl->cmd : nil);
        if (mImpl == nullptr || mImpl->device == nil || targetCmd == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        id<CAMetalDrawable> drawable = (__bridge id<CAMetalDrawable>)window->getDrawable();
        id<MTLTexture> srcTex = (__bridge id<MTLTexture>)window->getMsaaColorTexture();
        if (drawable == nil || drawable.texture == nil || srcTex == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "ensureWindowMsaaResolvedToDrawable: window drawable or MSAA color texture is nil !");
            return T3D_ERR_METAL_DRAWABLE;
        }

        id<MTLTexture> dstTex = drawable.texture;
        if (srcTex.sampleCount <= 1 || dstTex.sampleCount != 1
            || (srcTex.usage & MTLTextureUsageShaderRead) == 0
            || srcTex.pixelFormat != dstTex.pixelFormat
            || srcTex.width != dstTex.width
            || srcTex.height != dstTex.height)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "ensureWindowMsaaResolvedToDrawable: incompatible window MSAA/drawable attributes "
                "(msaa=%lux%lu fmt=%lu sc=%lu vs drawable=%lux%lu fmt=%lu sc=%lu) !",
                (unsigned long)srcTex.width, (unsigned long)srcTex.height,
                (unsigned long)srcTex.pixelFormat, (unsigned long)srcTex.sampleCount,
                (unsigned long)dstTex.width, (unsigned long)dstTex.height,
                (unsigned long)dstTex.pixelFormat, (unsigned long)dstTex.sampleCount);
            return T3D_ERR_INVALID_PARAM;
        }

        if (mImpl->fallbackResolveVS == nil || mImpl->fallbackResolvePS == nil)
        {
            static const char *kWindowResolveMSL =
                "#include <metal_stdlib>\n"
                "using namespace metal;\n"
                "struct T3DResolveVSOut { float4 position [[position]]; };\n"
                "vertex T3DResolveVSOut t3d_msaa_resolve_vs(uint vid [[vertex_id]])\n"
                "{\n"
                "    float2 pos[3] = { float2(-1.0f, -1.0f), float2(3.0f, -1.0f), float2(-1.0f, 3.0f) };\n"
                "    T3DResolveVSOut out;\n"
                "    out.position = float4(pos[vid], 0.0f, 1.0f);\n"
                "    return out;\n"
                "}\n"
                "fragment float4 t3d_msaa_resolve_ps(T3DResolveVSOut in [[stage_in]],\n"
                "    texture2d_ms<float> msTex [[texture(0)]])\n"
                "{\n"
                "    uint2 coord = uint2(in.position.xy);\n"
                "    uint n = msTex.get_num_samples();\n"
                "    float4 sum = float4(0.0f);\n"
                "    for (uint i = 0; i < n; ++i)\n"
                "    {\n"
                "        sum += msTex.read(coord, i);\n"
                "    }\n"
                "    return (n > 0) ? (sum / float(n)) : float4(0.0f);\n"
                "}\n";

            NSError *libErr = nil;
            id<MTLLibrary> lib = [mImpl->device newLibraryWithSource:
                [NSString stringWithUTF8String:kWindowResolveMSL] options:nil error:&libErr];
            if (lib == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "ensureWindowMsaaResolvedToDrawable: failed to compile resolve shader: %s",
                    libErr != nil ? [[libErr localizedDescription] UTF8String] : "unknown");
                return T3D_ERR_METAL_SHADER;
            }
            mImpl->fallbackResolveVS = [lib newFunctionWithName:@"t3d_msaa_resolve_vs"];
            mImpl->fallbackResolvePS = [lib newFunctionWithName:@"t3d_msaa_resolve_ps"];
            if (mImpl->fallbackResolveVS == nil || mImpl->fallbackResolvePS == nil)
            {
                return T3D_ERR_METAL_SHADER;
            }
        }

        const uint32_t fmtKey = static_cast<uint32_t>(dstTex.pixelFormat);
        id<MTLRenderPipelineState> resolvePSO = nil;
        auto psoIt = mImpl->fallbackResolvePSOs.find(fmtKey);
        if (psoIt != mImpl->fallbackResolvePSOs.end())
        {
            resolvePSO = psoIt->second;
        }
        else
        {
            MTLRenderPipelineDescriptor *pDesc = [[MTLRenderPipelineDescriptor alloc] init];
            pDesc.vertexFunction = mImpl->fallbackResolveVS;
            pDesc.fragmentFunction = mImpl->fallbackResolvePS;
            pDesc.rasterSampleCount = 1;
            pDesc.colorAttachments[0].pixelFormat = dstTex.pixelFormat;
            NSError *psoErr = nil;
            resolvePSO = [mImpl->device newRenderPipelineStateWithDescriptor:pDesc error:&psoErr];
            if (resolvePSO == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "ensureWindowMsaaResolvedToDrawable: failed to create resolve PSO: %s",
                    psoErr != nil ? [[psoErr localizedDescription] UTF8String] : "unknown");
                return T3D_ERR_METAL_PSO;
            }
            mImpl->fallbackResolvePSOs.emplace(fmtKey, resolvePSO);
        }

        if (mImpl->encoder != nil)
        {
            endEncoder();
        }

        MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
        rpd.colorAttachments[0].texture = dstTex;
        rpd.colorAttachments[0].loadAction = MTLLoadActionDontCare;
        rpd.colorAttachments[0].storeAction = MTLStoreActionStore;

        id<MTLRenderCommandEncoder> enc = [targetCmd renderCommandEncoderWithDescriptor:rpd];
        if (enc == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "ensureWindowMsaaResolvedToDrawable: failed to create resolve render encoder !");
            return T3D_ERR_METAL_DEVICE;
        }

        MTLViewport vp { 0.0, 0.0, static_cast<double>(dstTex.width), static_cast<double>(dstTex.height), 0.0, 1.0 };
        [enc setViewport:vp];
        [enc setRenderPipelineState:resolvePSO];
        [enc setFragmentTexture:srcTex atIndex:0];
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        [enc endEncoding];

        window->setColorSyncState(MetalWindow::ColorSyncState::kSynced);
        mImpl->diagnostics.fallbackResolves++;
        mImpl->diagnostics.windowMsaaResolves++;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::syncDrawableToWindowMsaa(MetalWindow *window, void *commandBuffer)
    {
        if (window == nullptr || window->getEffectiveSampleCount() <= 1u
            || window->getColorSyncState() != MetalWindow::ColorSyncState::kDrawableNewerThanMsaa)
        {
            return T3D_OK;
        }

        id<MTLCommandBuffer> targetCmd = (commandBuffer != nullptr)
            ? (__bridge id<MTLCommandBuffer>)commandBuffer
            : ((mImpl != nullptr) ? mImpl->cmd : nil);
        if (mImpl == nullptr || mImpl->device == nil || targetCmd == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        id<CAMetalDrawable> drawable = (__bridge id<CAMetalDrawable>)window->getDrawable();
        id<MTLTexture> dstMsaaTex = (__bridge id<MTLTexture>)window->getMsaaColorTexture();
        if (drawable == nil || drawable.texture == nil || dstMsaaTex == nil)
        {
            return T3D_ERR_METAL_DRAWABLE;
        }

        id<MTLTexture> srcDrawableTex = drawable.texture;
        if (srcDrawableTex.framebufferOnly
            || (srcDrawableTex.usage & MTLTextureUsageShaderRead) == 0
            || srcDrawableTex.width != dstMsaaTex.width
            || srcDrawableTex.height != dstMsaaTex.height
            || srcDrawableTex.pixelFormat != dstMsaaTex.pixelFormat)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "syncDrawableToWindowMsaa: cannot sample drawable to resync window MSAA texture !");
            return T3D_ERR_INVALID_PARAM;
        }

        if (mImpl->drawableToMsaaVS == nil || mImpl->drawableToMsaaPS == nil)
        {
            static const char *kSyncMSL =
                "#include <metal_stdlib>\n"
                "using namespace metal;\n"
                "struct T3DSyncVSOut { float4 position [[position]]; };\n"
                "vertex T3DSyncVSOut t3d_drawable_to_msaa_vs(uint vid [[vertex_id]])\n"
                "{\n"
                "    float2 pos[3] = { float2(-1.0f, -1.0f), float2(3.0f, -1.0f), float2(-1.0f, 3.0f) };\n"
                "    T3DSyncVSOut out;\n"
                "    out.position = float4(pos[vid], 0.0f, 1.0f);\n"
                "    return out;\n"
                "}\n"
                "fragment float4 t3d_drawable_to_msaa_ps(T3DSyncVSOut in [[stage_in]],\n"
                "    texture2d<float> srcTex [[texture(0)]])\n"
                "{\n"
                "    return srcTex.read(uint2(in.position.xy), 0);\n"
                "}\n";

            NSError *libErr = nil;
            id<MTLLibrary> lib = [mImpl->device newLibraryWithSource:
                [NSString stringWithUTF8String:kSyncMSL] options:nil error:&libErr];
            if (lib == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "syncDrawableToWindowMsaa: failed to compile sync shader: %s",
                    libErr != nil ? [[libErr localizedDescription] UTF8String] : "unknown");
                return T3D_ERR_METAL_SHADER;
            }
            mImpl->drawableToMsaaVS = [lib newFunctionWithName:@"t3d_drawable_to_msaa_vs"];
            mImpl->drawableToMsaaPS = [lib newFunctionWithName:@"t3d_drawable_to_msaa_ps"];
            if (mImpl->drawableToMsaaVS == nil || mImpl->drawableToMsaaPS == nil)
            {
                return T3D_ERR_METAL_SHADER;
            }
        }

        const uint64_t psoKey = (static_cast<uint64_t>(dstMsaaTex.pixelFormat) << 16)
            | static_cast<uint64_t>(dstMsaaTex.sampleCount);
        id<MTLRenderPipelineState> syncPSO = nil;
        auto it = mImpl->drawableToMsaaPSOs.find(psoKey);
        if (it != mImpl->drawableToMsaaPSOs.end())
        {
            syncPSO = it->second;
        }
        else
        {
            MTLRenderPipelineDescriptor *pDesc = [[MTLRenderPipelineDescriptor alloc] init];
            pDesc.vertexFunction = mImpl->drawableToMsaaVS;
            pDesc.fragmentFunction = mImpl->drawableToMsaaPS;
            pDesc.rasterSampleCount = dstMsaaTex.sampleCount;
            pDesc.colorAttachments[0].pixelFormat = dstMsaaTex.pixelFormat;
            NSError *psoErr = nil;
            syncPSO = [mImpl->device newRenderPipelineStateWithDescriptor:pDesc error:&psoErr];
            if (syncPSO == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "syncDrawableToWindowMsaa: failed to create sync PSO: %s",
                    psoErr != nil ? [[psoErr localizedDescription] UTF8String] : "unknown");
                return T3D_ERR_METAL_PSO;
            }
            mImpl->drawableToMsaaPSOs.emplace(psoKey, syncPSO);
        }

        MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
        rpd.colorAttachments[0].texture = dstMsaaTex;
        rpd.colorAttachments[0].loadAction = MTLLoadActionDontCare;
        rpd.colorAttachments[0].storeAction = MTLStoreActionStore;

        id<MTLRenderCommandEncoder> enc = [targetCmd renderCommandEncoderWithDescriptor:rpd];
        if (enc == nil)
        {
            return T3D_ERR_METAL_DEVICE;
        }

        MTLViewport vp { 0.0, 0.0, static_cast<double>(dstMsaaTex.width), static_cast<double>(dstMsaaTex.height), 0.0, 1.0 };
        [enc setViewport:vp];
        [enc setRenderPipelineState:syncPSO];
        [enc setFragmentTexture:srcDrawableTex atIndex:0];
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        [enc endEncoding];

        window->setColorSyncState(MetalWindow::ColorSyncState::kSynced);
        mImpl->diagnostics.windowDrawableToMsaaSyncs++;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::prepareAndValidateGraphicsSRVs()
    {
        if (mImpl == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        mImpl->currentDrawHasSimultaneousReadOnlyDepthSRV = false;

        // 收集当前渲染目标上全部仍可写的颜色/Resolve 附件范围（按底层纹理 + 实际 mip/slice 范围）
        std::vector<ResolvedTextureRange> activeWritableColorRanges;
        activeWritableColorRanges.reserve(T3D_MAX_RENDER_TARGET * 2 + 1);
        for (uint32_t i = 0; i < mImpl->currentColorCount && i < T3D_MAX_RENDER_TARGET; ++i)
        {
            if (mImpl->currentColors[i] != nil)
            {
                activeWritableColorRanges.push_back(GetTextureEffectiveRange(
                    mImpl->currentColors[i], mImpl->currentColorLevels[i], 1u, mImpl->currentColorSlices[i], 1u));
            }
            if (mImpl->currentResolves[i] != nil)
            {
                activeWritableColorRanges.push_back(GetTextureEffectiveRange(
                    mImpl->currentResolves[i], 0u, 1u, 0u, 1u));
            }
        }

        ResolvedTextureRange activeDepthRange {};
        bool activeDepthIsWindowImplicit = false;
        bool activeDepthHasStencil = false;
        uint32_t activeDepthSampleCount = 1u;
        if (mImpl->currentDepth != nil)
        {
            activeDepthRange = GetTextureEffectiveRange(
                mImpl->currentDepth, mImpl->currentDepthLevel, 1u, mImpl->currentDepthSlice, 1u);
            activeDepthHasStencil = HasStencil(mImpl->currentDepth.pixelFormat);
            activeDepthSampleCount = std::max<uint32_t>(1u, static_cast<uint32_t>(mImpl->currentDepth.sampleCount));
        }

        if (mImpl->currentColorCount == 0
            && (mImpl->currentRT == nullptr || mImpl->currentRT->getType() == RenderTarget::Type::E_RT_WINDOW)
            && mImpl->window != nullptr)
        {
            id<CAMetalDrawable> drawable = (__bridge id<CAMetalDrawable>)mImpl->window->getDrawable();
            if (drawable != nil && drawable.texture != nil)
            {
                activeWritableColorRanges.push_back(GetTextureEffectiveRange(drawable.texture, 0u, 1u, 0u, 1u));
            }
            id<MTLTexture> winMsaa = (__bridge id<MTLTexture>)mImpl->window->getMsaaColorTexture();
            if (winMsaa != nil)
            {
                activeWritableColorRanges.push_back(GetTextureEffectiveRange(winMsaa, 0u, 1u, 0u, 1u));
            }
            id<MTLTexture> winDepth = (__bridge id<MTLTexture>)mImpl->window->getDepthStencilTexture();
            if (activeDepthRange.root == nil && winDepth != nil)
            {
                activeDepthRange = GetTextureEffectiveRange(winDepth, 0u, 1u, 0u, 1u);
                activeDepthIsWindowImplicit = true;
                activeDepthHasStencil = HasStencil(winDepth.pixelFormat);
                activeDepthSampleCount = std::max<uint32_t>(1u, static_cast<uint32_t>(winDepth.sampleCount));
            }
        }

        auto overlapsWritableColor = [&activeWritableColorRanges](const ResolvedTextureRange &r) -> bool
        {
            for (const ResolvedTextureRange &att : activeWritableColorRanges)
            {
                if (RangesOverlap(r, att))
                {
                    return true;
                }
            }
            return false;
        };

        auto aliasesAnyWritableColorRoot = [&activeWritableColorRanges](id<MTLTexture> tex) -> bool
        {
            if (tex == nil)
            {
                return false;
            }
            const ResolvedTextureRange full = GetTextureEffectiveRange(
                tex, 0u, static_cast<uint32_t>(tex.mipmapLevelCount), 0u, GetTextureTotalSlices(tex));
            for (const ResolvedTextureRange &att : activeWritableColorRanges)
            {
                if (RangesOverlap(full, att))
                {
                    return true;
                }
            }
            return false;
        };

        const bool depthReadOnly = (mImpl->currentDepthStencilReadOnly & kReadOnlyDepth) != 0;
        const bool stencilReadOnly = (mImpl->currentDepthStencilReadOnly & kReadOnlyStencil) != 0;
        const bool readOnlyCapEnabled = mCapabilities.supportsReadOnlyDepthStencil
            && !mImpl->faultInject.forceDisableReadOnlyDepthStencil;

        auto resolveStage = [&](StageBindings &bindings, const MetalShader *shader,
            const char *stageLabel, bool isPixelStage) -> TResult
        {
            if (shader == nullptr)
            {
                return T3D_OK;
            }

            for (uint32_t slot = 0; slot < kMetalMaxTextureSlots; ++slot)
            {
                TexSlot &ts = bindings.tex[slot];
                if (ts.resource == nullptr)
                {
                    if (ts.resolvedTex != nil)
                    {
                        ts.resolvedTex = nil;
                        ts.cachedResourceGen = 0;
                        ts.cachedBaseTexPtr = nullptr;
                        bindings.texDirtyMask |= (1u << slot);
                    }
                    continue;
                }

                auto failAndClearSlot = [&](TResult err) -> TResult
                {
                    ts = TexSlot{};
                    bindings.texDirtyMask |= (1u << slot);
                    mImpl->diagnostics.rejectedSrvBindings++;
                    return err;
                };

                void *rawNative = ts.resource->getNativeObject();
                if (rawNative == nullptr)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "SRV rejected (%s slot %u): native MTLTexture is null !", stageLabel, slot);
                    return failAndClearSlot(T3D_ERR_INVALID_POINTER);
                }

                id<MTLTexture> nativeTex = (__bridge id<MTLTexture>)rawNative;
                const MetalShaderTextureSlotInfo &slotInfo = shader->getTextureSlotInfo(slot);
                id<MTLTexture> chosenBaseTex = nil;
                uint32_t targetSlot = 0;
                bool texIsDepth = IsDepthPixelFormat(nativeTex.pixelFormat);

                if (ts.resource->getResourceType() == RHIResource::ResourceType::kPixelBuffer2D)
                {
                    MetalPixelBuffer2D *pb2d = static_cast<MetalPixelBuffer2D *>(ts.resource.get());
                    if (pb2d->isDescNativeMismatch())
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "SRV rejected (%s slot %u): RenderTexture descriptor (%ux%u) mismatches native texture (%lux%lu) after failed resize !",
                            stageLabel, slot, pb2d->getExpectedDescWidth(), pb2d->getExpectedDescHeight(),
                            (unsigned long)nativeTex.width, (unsigned long)nativeTex.height);
                        return failAndClearSlot(T3D_ERR_INVALID_PARAM);
                    }
                    id<MTLTexture> resolveTex = (pb2d->getResolveNative() != nullptr)
                        ? (__bridge id<MTLTexture>)pb2d->getResolveNative() : nil;

                    const uint32_t sc = std::max<uint32_t>(1u, static_cast<uint32_t>(nativeTex.sampleCount));
                    texIsDepth = pb2d->isDepth() || IsDepthPixelFormat(nativeTex.pixelFormat);

                    // 1. 按着色器反射类型选择单采样 Resolve 或可读的多采样原纹理
                    if (slotInfo.bound && slotInfo.isMultisample)
                    {
                        if (sc <= 1)
                        {
                            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                                "SRV rejected (%s slot %u): shader expects multisample texture, but bound texture is 1x !",
                                stageLabel, slot);
                            return failAndClearSlot(T3D_ERR_INVALID_PARAM);
                        }
                        if ((nativeTex.usage & MTLTextureUsageShaderRead) == 0)
                        {
                            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                                "SRV rejected (%s slot %u): multisample texture lacks MTLTextureUsageShaderRead !",
                                stageLabel, slot);
                            return failAndClearSlot(T3D_ERR_INVALID_PARAM);
                        }
                        if (slotInfo.isDepth && !texIsDepth)
                        {
                            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                                "SRV rejected (%s slot %u): shader expects depth2d_ms, but bound texture is not depth !",
                                stageLabel, slot);
                            return failAndClearSlot(T3D_ERR_INVALID_PARAM);
                        }
                        chosenBaseTex = nativeTex;
                        targetSlot = 0;
                    }
                    else
                    {
                        if (sc > 1)
                        {
                            if (texIsDepth)
                            {
                                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                                    "SRV rejected (%s slot %u): single-sample shader input cannot sample multisample depth texture (%ux) !",
                                    stageLabel, slot, sc);
                                return failAndClearSlot(T3D_ERR_INVALID_PARAM);
                            }
                            if (resolveTex == nil || resolveTex.sampleCount != 1
                                || (resolveTex.usage & MTLTextureUsageShaderRead) == 0)
                            {
                                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                                    "SRV rejected (%s slot %u): multisample color texture has no readable single-sample resolve texture !",
                                    stageLabel, slot);
                                return failAndClearSlot(T3D_ERR_INVALID_PARAM);
                            }
                            // 活跃可写 MSAA 颜色附件在触发独立 Resolve 前就必须被拦截
                            if (aliasesAnyWritableColorRoot(nativeTex) || aliasesAnyWritableColorRoot(resolveTex))
                            {
                                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                                    "SRV rejected (%s slot %u): cannot sample MSAA color texture that is currently bound as a writable render attachment !",
                                    stageLabel, slot);
                                mImpl->diagnostics.rejectedSrvBindings++;
                                return T3D_ERR_INVALID_PARAM;
                            }
                            if (pb2d->isResolveDirty())
                            {
                                TResult resRet = ensureResolveUpToDate(pb2d);
                                if (T3D_FAILED(resRet))
                                {
                                    mImpl->diagnostics.rejectedSrvBindings++;
                                    return resRet;
                                }
                            }
                            chosenBaseTex = resolveTex;
                            targetSlot = 1;
                        }
                        else
                        {
                            if ((nativeTex.usage & MTLTextureUsageShaderRead) == 0)
                            {
                                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                                    "SRV rejected (%s slot %u): texture lacks MTLTextureUsageShaderRead !",
                                    stageLabel, slot);
                                return failAndClearSlot(T3D_ERR_INVALID_PARAM);
                            }
                            if (slotInfo.bound && slotInfo.isDepth && !texIsDepth)
                            {
                                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                                    "SRV rejected (%s slot %u): shader expects depth texture, but bound texture is not depth !",
                                    stageLabel, slot);
                                return failAndClearSlot(T3D_ERR_INVALID_PARAM);
                            }
                            chosenBaseTex = nativeTex;
                            targetSlot = 0;
                        }
                    }
                }
                else
                {
                    if ((nativeTex.usage & MTLTextureUsageShaderRead) == 0)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "SRV rejected (%s slot %u): texture lacks MTLTextureUsageShaderRead !",
                            stageLabel, slot);
                        return failAndClearSlot(T3D_ERR_INVALID_PARAM);
                    }
                    chosenBaseTex = nativeTex;
                    targetSlot = 0;
                }

                // 2. 按当前资源代次与基础纹理核对/重新解析子资源视图（底层替换/Resolve 切换自动失效重建）
                const MetalTextureViewCache *viewCache = GetTextureViewCache(ts.resource);
                const uint64_t curGen = (viewCache != nullptr) ? viewCache->getResourceGeneration() : 0;
                const void *curBasePtr = (__bridge const void *)chosenBaseTex;

                id<MTLTexture> chosenView = ts.resolvedTex;
                if (chosenView == nil || ts.cachedResourceGen != curGen || ts.cachedBaseTexPtr != curBasePtr)
                {
                    TResult viewRet = ResolveOrCreateSRVTextureView(
                        ts.resource, chosenBaseTex, targetSlot, ts.subresource,
                        stageLabel, slot, mImpl->diagnostics, mImpl->faultInject, chosenView);
                    if (T3D_FAILED(viewRet))
                    {
                        return failAndClearSlot(viewRet);
                    }
                }

                // 3. 按底层纹理、实际 mip/slice 范围与分量校验附件别名与同绑安全
                const ResolvedTextureRange srvRange = GetTextureEffectiveRange(
                    chosenView, 0u,
                    static_cast<uint32_t>(chosenView.mipmapLevelCount),
                    0u,
                    GetTextureTotalSlices(chosenView));

                if (overlapsWritableColor(srvRange))
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "SRV rejected (%s slot %u): subresource range [mip %u+%u, slice %u+%u] overlaps active writable color/resolve attachment !",
                        stageLabel, slot,
                        srvRange.mipStart, srvRange.mipCount, srvRange.sliceStart, srvRange.sliceCount);
                    mImpl->diagnostics.rejectedSrvBindings++;
                    return T3D_ERR_INVALID_PARAM;
                }

                if (activeDepthRange.root != nil && RangesOverlap(srvRange, activeDepthRange))
                {
                    if (!readOnlyCapEnabled)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "SRV rejected (%s slot %u): simultaneous depth attachment & SRV sampling requires supportsReadOnlyDepthStencil !",
                            stageLabel, slot);
                        mImpl->diagnostics.rejectedSrvBindings++;
                        return T3D_ERR_INVALID_PARAM;
                    }
                    if (activeDepthIsWindowImplicit)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "SRV rejected (%s slot %u): window implicit depth attachment cannot be sampled simultaneously !",
                            stageLabel, slot);
                        mImpl->diagnostics.rejectedSrvBindings++;
                        return T3D_ERR_INVALID_PARAM;
                    }
                    if (!depthReadOnly)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "SRV rejected (%s slot %u): cannot sample depth attachment while depth component is writable !",
                            stageLabel, slot);
                        mImpl->diagnostics.rejectedSrvBindings++;
                        return T3D_ERR_INVALID_PARAM;
                    }
                    if (activeDepthHasStencil && !stencilReadOnly)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "SRV rejected (%s slot %u): packed depth-stencil attachment with writable stencil cannot be sampled simultaneously in Metal !",
                            stageLabel, slot);
                        mImpl->diagnostics.rejectedSrvBindings++;
                        return T3D_ERR_INVALID_PARAM;
                    }
                    if (!isPixelStage)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "SRV rejected (%s slot %u): simultaneous read-only depth attachment sampling is only permitted in pixel shader !",
                            stageLabel, slot);
                        mImpl->diagnostics.rejectedSrvBindings++;
                        return T3D_ERR_INVALID_PARAM;
                    }
                    if (activeDepthSampleCount > 1u || chosenView.sampleCount > 1u)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "SRV rejected (%s slot %u): simultaneous read-only depth sampling is not permitted on MSAA (%ux) depth attachment !",
                            stageLabel, slot, activeDepthSampleCount);
                        mImpl->diagnostics.rejectedSrvBindings++;
                        return T3D_ERR_INVALID_PARAM;
                    }
                    if (!IsDepthPixelFormat(chosenView.pixelFormat)
                        || (chosenView.usage & MTLTextureUsageShaderRead) == 0)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "SRV rejected (%s slot %u): read-only depth SRV requires depth pixel format and MTLTextureUsageShaderRead !",
                            stageLabel, slot);
                        mImpl->diagnostics.rejectedSrvBindings++;
                        return T3D_ERR_INVALID_PARAM;
                    }
                    mImpl->currentDrawHasSimultaneousReadOnlyDepthSRV = true;
                }

                // 4. 核对视图维度与 MSL 着色器槽位反射是否一致，冲突时清除槽位并拒绝，不退回整图
                if (slotInfo.bound && !MatchesShaderTextureSlot(chosenView, slotInfo, texIsDepth))
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "SRV rejected (%s slot %u): view textureType %s conflicts with shader reflection "
                        "(expected texType=%u, is1DArray=%d, ms=%d, depth=%d) !",
                        stageLabel, slot, GetMTLTextureTypeName(chosenView.textureType),
                        static_cast<uint32_t>(slotInfo.texType),
                        slotInfo.is1DArray ? 1 : 0,
                        slotInfo.isMultisample ? 1 : 0,
                        slotInfo.isDepth ? 1 : 0);
                    return failAndClearSlot(T3D_ERR_INVALID_PARAM);
                }

                if (ts.resolvedTex != chosenView
                    || ts.cachedResourceGen != curGen
                    || ts.cachedBaseTexPtr != curBasePtr)
                {
                    ts.resolvedTex = chosenView;
                    ts.cachedResourceGen = curGen;
                    ts.cachedBaseTexPtr = curBasePtr;
                    bindings.texDirtyMask |= (1u << slot);
                }
            }

            return T3D_OK;
        };

        TResult vsRet = resolveStage(mImpl->vsBindings, mImpl->vs.get(), "VS", false);
        if (T3D_FAILED(vsRet))
        {
            return vsRet;
        }
        if (mImpl->ps != nullptr)
        {
            TResult psRet = resolveStage(mImpl->psBindings, mImpl->ps.get(), "PS", true);
            if (T3D_FAILED(psRet))
            {
                return psRet;
            }
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::flushGraphicsBindings()
    {
        if (mImpl == nullptr || mImpl->encoder == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        id<MTLRenderCommandEncoder> enc = mImpl->encoder;

        // 顶点缓冲统一映射至 Metal buffer 23..30，实际偏移 = 版本分配基址 + VB offset
        if (mImpl->vbDirtyMask != 0)
        {
            for (uint32_t slot = 0; slot < kMetalMaxVertexBufferSlots; ++slot)
            {
                const uint32_t bit = (1u << slot);
                if ((mImpl->vbDirtyMask & bit) == 0)
                {
                    continue;
                }
                const VBSlot &vbs = mImpl->vb[slot];
                if (vbs.resource == nullptr)
                {
                    [enc setVertexBuffer:nil offset:0 atIndex:(kMetalVertexBufferIndexBase + slot)];
                    mImpl->vbDirtyMask &= ~bit;
                    continue;
                }

                void *native = vbs.resource->getNativeObject();
                if (native == nullptr)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "flushGraphicsBindings: VB slot %u native buffer is null !", slot);
                    return T3D_ERR_METAL_BUFFER;
                }
                id<MTLBuffer> buf = (__bridge id<MTLBuffer>)native;
                const size_t baseOffset = vbs.resource->getNativeOffset();
                const size_t logicalSize = vbs.resource->getLogicalSize();
                const size_t nativeLen = static_cast<size_t>(buf.length);
                const size_t userOffset = static_cast<size_t>(vbs.offset);

                if ((logicalSize > 0 && userOffset > logicalSize)
                    || baseOffset > nativeLen
                    || userOffset > nativeLen - baseOffset)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "flushGraphicsBindings: VB slot %u offset %zu (base %zu) exceeds buffer size (logical=%zu, native=%zu) !",
                        slot, userOffset, baseOffset, logicalSize, nativeLen);
                    return T3D_ERR_OUT_OF_BOUND;
                }

                [enc setVertexBuffer:buf
                              offset:static_cast<NSUInteger>(baseOffset + userOffset)
                             atIndex:(kMetalVertexBufferIndexBase + slot)];
                mImpl->markBufferUsedInCurrentFrame(vbs.resource->getVersionState());
                mImpl->vbDirtyMask &= ~bit;
            }
        }

        // VS 常量缓冲 / 纹理 / 采样器（CB 占 0..22，实际偏移 = 版本分配基址 + CB range offset，须满足 256 字节对齐）
        if (mImpl->vsBindings.cbDirtyMask != 0)
        {
            for (uint32_t i = 0; i < kMetalMaxConstantBufferSlots; ++i)
            {
                const uint32_t bit = (1u << i);
                if ((mImpl->vsBindings.cbDirtyMask & bit) == 0)
                {
                    continue;
                }
                const CBSlot &cbs = mImpl->vsBindings.cb[i];
                if (cbs.resource == nullptr)
                {
                    [enc setVertexBuffer:nil offset:0 atIndex:i];
                    mImpl->vsBindings.cbDirtyMask &= ~bit;
                    continue;
                }

                void *native = cbs.resource->getNativeObject();
                if (native == nullptr)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "flushGraphicsBindings: VS CB slot %u native buffer is null !", i);
                    return T3D_ERR_METAL_BUFFER;
                }
                id<MTLBuffer> buf = (__bridge id<MTLBuffer>)native;
                const size_t baseOffset = cbs.resource->getNativeOffset();
                const size_t logicalSize = cbs.resource->getLogicalSize();
                const size_t nativeLen = static_cast<size_t>(buf.length);
                const size_t rangeOffset = static_cast<size_t>(cbs.offset);
                const size_t rangeSize = static_cast<size_t>(cbs.range.size);

                if ((baseOffset % kMetalBufferAllocationAlign) != 0
                    || (rangeOffset % kMetalBufferAllocationAlign) != 0)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "flushGraphicsBindings: VS CB slot %u offset (base=%zu + range=%zu) is not %zu-byte aligned !",
                        i, baseOffset, rangeOffset, kMetalBufferAllocationAlign);
                    return T3D_ERR_INVALID_PARAM;
                }
                if ((logicalSize > 0 && (rangeOffset > logicalSize || rangeSize > logicalSize - rangeOffset))
                    || baseOffset > nativeLen
                    || rangeOffset > nativeLen - baseOffset
                    || rangeSize > nativeLen - baseOffset - rangeOffset)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "flushGraphicsBindings: VS CB slot %u range [%zu, +%zu) (base=%zu) exceeds buffer size (logical=%zu, native=%zu) !",
                        i, rangeOffset, rangeSize, baseOffset, logicalSize, nativeLen);
                    return T3D_ERR_OUT_OF_BOUND;
                }

                [enc setVertexBuffer:buf
                              offset:static_cast<NSUInteger>(baseOffset + rangeOffset)
                             atIndex:i];
                mImpl->markBufferUsedInCurrentFrame(cbs.resource->getVersionState());
                mImpl->vsBindings.cbDirtyMask &= ~bit;
            }
        }
        if (mImpl->vsBindings.srvBufDirtyMask != 0 && mImpl->vs != nullptr)
        {
            const MetalStageBindingMap &map = mImpl->vs->getBindingMap();
            for (uint32_t i = 0; i < kMetalMaxStructuredBufferSlots; ++i)
            {
                const uint32_t bit = (1u << i);
                if ((mImpl->vsBindings.srvBufDirtyMask & bit) == 0)
                {
                    continue;
                }
                if (!map.srvBuffer[i].bound)
                {
                    mImpl->vsBindings.srvBufDirtyMask &= ~bit;
                    continue;
                }
                const uint32_t metalIndex = map.srvBuffer[i].metalIndex;
                RenderBuffer *rb = mImpl->vsBindings.srvBuf[i].resource.get();
                if (rb == nullptr)
                {
                    [enc setVertexBuffer:nil offset:0 atIndex:metalIndex];
                    mImpl->vsBindings.srvBufDirtyMask &= ~bit;
                    continue;
                }
                MetalBufferVersionState *ver = GetLinearBufferVersionState(rb->getRHIResource());
                if (ver == nullptr || ver->getNativeObject() == nullptr)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "flushGraphicsBindings: VS structured buffer slot %u has no native buffer !", i);
                    return T3D_ERR_METAL_BUFFER;
                }
                id<MTLBuffer> buf = (__bridge id<MTLBuffer>)ver->getNativeObject();
                [enc setVertexBuffer:buf offset:static_cast<NSUInteger>(ver->getNativeOffset()) atIndex:metalIndex];
                mImpl->markBufferUsedInCurrentFrame(*ver);
                mImpl->vsBindings.srvBufDirtyMask &= ~bit;
            }
        }
        if (mImpl->vsBindings.texDirtyMask != 0)
        {
            for (uint32_t i = 0; i < kMetalMaxTextureSlots; ++i)
            {
                const uint32_t bit = (1u << i);
                if ((mImpl->vsBindings.texDirtyMask & bit) == 0)
                {
                    continue;
                }
                [enc setVertexTexture:mImpl->vsBindings.tex[i].resolvedTex atIndex:i];
                if (mImpl->vsBindings.tex[i].resource != nullptr)
                {
                    mImpl->markTextureUsedInCurrentFrame(mImpl->vsBindings.tex[i].resource);
                }
                if (mImpl->vsBindings.tex[i].resolvedTex != nil)
                {
                    mImpl->retainTextureInCurrentFrame(mImpl->vsBindings.tex[i].resolvedTex);
                }
                mImpl->vsBindings.texDirtyMask &= ~bit;
            }
        }
        if (mImpl->vsBindings.samplerDirtyMask != 0)
        {
            for (uint32_t i = 0; i < kMetalMaxSamplerSlots; ++i)
            {
                const uint32_t bit = (1u << i);
                if ((mImpl->vsBindings.samplerDirtyMask & bit) == 0)
                {
                    continue;
                }
                [enc setVertexSamplerState:mImpl->vsBindings.sampler[i] atIndex:i];
                mImpl->vsBindings.samplerDirtyMask &= ~bit;
            }
        }

        // PS 常量缓冲 / 纹理 / 采样器（CB 占 0..22）
        if (mImpl->psBindings.cbDirtyMask != 0)
        {
            for (uint32_t i = 0; i < kMetalMaxConstantBufferSlots; ++i)
            {
                const uint32_t bit = (1u << i);
                if ((mImpl->psBindings.cbDirtyMask & bit) == 0)
                {
                    continue;
                }
                const CBSlot &cbs = mImpl->psBindings.cb[i];
                if (cbs.resource == nullptr)
                {
                    [enc setFragmentBuffer:nil offset:0 atIndex:i];
                    mImpl->psBindings.cbDirtyMask &= ~bit;
                    continue;
                }

                void *native = cbs.resource->getNativeObject();
                if (native == nullptr)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "flushGraphicsBindings: PS CB slot %u native buffer is null !", i);
                    return T3D_ERR_METAL_BUFFER;
                }
                id<MTLBuffer> buf = (__bridge id<MTLBuffer>)native;
                const size_t baseOffset = cbs.resource->getNativeOffset();
                const size_t logicalSize = cbs.resource->getLogicalSize();
                const size_t nativeLen = static_cast<size_t>(buf.length);
                const size_t rangeOffset = static_cast<size_t>(cbs.offset);
                const size_t rangeSize = static_cast<size_t>(cbs.range.size);

                if ((baseOffset % kMetalBufferAllocationAlign) != 0
                    || (rangeOffset % kMetalBufferAllocationAlign) != 0)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "flushGraphicsBindings: PS CB slot %u offset (base=%zu + range=%zu) is not %zu-byte aligned !",
                        i, baseOffset, rangeOffset, kMetalBufferAllocationAlign);
                    return T3D_ERR_INVALID_PARAM;
                }
                if ((logicalSize > 0 && (rangeOffset > logicalSize || rangeSize > logicalSize - rangeOffset))
                    || baseOffset > nativeLen
                    || rangeOffset > nativeLen - baseOffset
                    || rangeSize > nativeLen - baseOffset - rangeOffset)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "flushGraphicsBindings: PS CB slot %u range [%zu, +%zu) (base=%zu) exceeds buffer size (logical=%zu, native=%zu) !",
                        i, rangeOffset, rangeSize, baseOffset, logicalSize, nativeLen);
                    return T3D_ERR_OUT_OF_BOUND;
                }

                [enc setFragmentBuffer:buf
                                offset:static_cast<NSUInteger>(baseOffset + rangeOffset)
                               atIndex:i];
                mImpl->markBufferUsedInCurrentFrame(cbs.resource->getVersionState());
                mImpl->psBindings.cbDirtyMask &= ~bit;
            }
        }
        if (mImpl->psBindings.srvBufDirtyMask != 0 && mImpl->ps != nullptr)
        {
            const MetalStageBindingMap &map = mImpl->ps->getBindingMap();
            for (uint32_t i = 0; i < kMetalMaxStructuredBufferSlots; ++i)
            {
                const uint32_t bit = (1u << i);
                if ((mImpl->psBindings.srvBufDirtyMask & bit) == 0)
                {
                    continue;
                }
                if (!map.srvBuffer[i].bound)
                {
                    mImpl->psBindings.srvBufDirtyMask &= ~bit;
                    continue;
                }
                const uint32_t metalIndex = map.srvBuffer[i].metalIndex;
                RenderBuffer *rb = mImpl->psBindings.srvBuf[i].resource.get();
                if (rb == nullptr)
                {
                    [enc setFragmentBuffer:nil offset:0 atIndex:metalIndex];
                    mImpl->psBindings.srvBufDirtyMask &= ~bit;
                    continue;
                }
                MetalBufferVersionState *ver = GetLinearBufferVersionState(rb->getRHIResource());
                if (ver == nullptr || ver->getNativeObject() == nullptr)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "flushGraphicsBindings: PS structured buffer slot %u has no native buffer !", i);
                    return T3D_ERR_METAL_BUFFER;
                }
                id<MTLBuffer> buf = (__bridge id<MTLBuffer>)ver->getNativeObject();
                [enc setFragmentBuffer:buf offset:static_cast<NSUInteger>(ver->getNativeOffset()) atIndex:metalIndex];
                mImpl->markBufferUsedInCurrentFrame(*ver);
                mImpl->psBindings.srvBufDirtyMask &= ~bit;
            }
        }
        if (mImpl->psBindings.texDirtyMask != 0 && mImpl->ps != nullptr)
        {
            for (uint32_t i = 0; i < kMetalMaxTextureSlots; ++i)
            {
                const uint32_t bit = (1u << i);
                if ((mImpl->psBindings.texDirtyMask & bit) == 0)
                {
                    continue;
                }
                [enc setFragmentTexture:mImpl->psBindings.tex[i].resolvedTex atIndex:i];
                if (mImpl->psBindings.tex[i].resource != nullptr)
                {
                    mImpl->markTextureUsedInCurrentFrame(mImpl->psBindings.tex[i].resource);
                }
                if (mImpl->psBindings.tex[i].resolvedTex != nil)
                {
                    mImpl->retainTextureInCurrentFrame(mImpl->psBindings.tex[i].resolvedTex);
                }
                mImpl->psBindings.texDirtyMask &= ~bit;
            }
        }
        if (mImpl->psBindings.samplerDirtyMask != 0)
        {
            for (uint32_t i = 0; i < kMetalMaxSamplerSlots; ++i)
            {
                const uint32_t bit = (1u << i);
                if ((mImpl->psBindings.samplerDirtyMask & bit) == 0)
                {
                    continue;
                }
                [enc setFragmentSamplerState:mImpl->psBindings.sampler[i] atIndex:i];
                mImpl->psBindings.samplerDirtyMask &= ~bit;
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

#if defined(T3D_DEBUG) || defined(_DEBUG) || !defined(NDEBUG)
    namespace
    {
        bool MapMTLTextureType(MTLTextureType mtlType, TEXTURE_TYPE &outType)
        {
            switch (mtlType)
            {
            case MTLTextureType1D:
            case MTLTextureType1DArray:
                outType = TEXTURE_TYPE::TT_1D;
                return true;
            case MTLTextureType2D:
            case MTLTextureType2DMultisample:
                outType = TEXTURE_TYPE::TT_2D;
                return true;
            case MTLTextureType2DArray:
            case MTLTextureType2DMultisampleArray:
                outType = TEXTURE_TYPE::TT_2D_ARRAY;
                return true;
            case MTLTextureType3D:
                outType = TEXTURE_TYPE::TT_3D;
                return true;
            case MTLTextureTypeCube:
                outType = TEXTURE_TYPE::TT_CUBE;
                return true;
            case MTLTextureTypeCubeArray:
                outType = TEXTURE_TYPE::TT_CUBE_ARRAY;
                return true;
            default:
                return false;
            }
        }

        bool VerifyMTLStructType(
            MTLStructType *mtlStruct,
            const std::vector<MetalMSLMemberLayout> &expectedMembers,
            const char *stageLabel,
            const String &path,
            uint64_t &outMatchedMembers,
            String &outDiff);

        bool VerifyMTLArrayType(
            MTLArrayType *mtlArr,
            const MetalMSLMemberLayout &expectedMember,
            size_t dimIdx,
            const char *stageLabel,
            const String &path,
            uint64_t &outMatchedMembers,
            String &outDiff)
        {
            if (mtlArr == nil || dimIdx >= expectedMember.arrayDims.size())
            {
                outDiff = String(stageLabel) + " " + path + ": array dimension count mismatch";
                return false;
            }

            // Metal 对多维原生 C 数组（如 float4 grid[2][2]）的反射可能将其展平为单维 MTLArrayType
            // （arrayLength = D0 * D1 * ...，stride = 最内层步长），此时校验展平后的总长度与最内层步长
            MTLArrayType *innerArr = [mtlArr elementArrayType];
            if (innerArr == nil)
            {
                MTLStructType *innerStruct = [mtlArr elementStructType];
                if (innerStruct != nil && innerStruct.members.count == 1 &&
                    [innerStruct.members[0].name isEqualToString:@"elements"])
                {
                    innerArr = [innerStruct.members[0] arrayType];
                }
            }

            if (dimIdx + 1 < expectedMember.arrayDims.size() && innerArr == nil)
            {
                uint64_t flatLen = 1;
                for (size_t d = dimIdx; d < expectedMember.arrayDims.size(); ++d)
                {
                    flatLen *= expectedMember.arrayDims[d];
                }
                const NSUInteger innerStride = expectedMember.arrayStrides.back();
                if (mtlArr.arrayLength != flatLen)
                {
                    outDiff = String(stageLabel) + " " + path + ": flattened arrayLength mismatch (Metal=" +
                        std::to_string(static_cast<unsigned long long>(mtlArr.arrayLength)) +
                        ", MSLReflect=" + std::to_string(static_cast<unsigned long long>(flatLen)) + ")";
                    return false;
                }
                if (mtlArr.stride != innerStride)
                {
                    outDiff = String(stageLabel) + " " + path + ": flattened arrayStride mismatch (Metal=" +
                        std::to_string(static_cast<unsigned long long>(mtlArr.stride)) +
                        ", MSLReflect=" + std::to_string(static_cast<unsigned long long>(innerStride)) + ")";
                    return false;
                }

                MTLStructType *elemStruct = [mtlArr elementStructType];
                if (elemStruct != nil)
                {
                    if (!expectedMember.isStruct)
                    {
                        outDiff = String(stageLabel) + " " + path + ": Metal array element is struct, MSLReflect is not";
                        return false;
                    }
                    return VerifyMTLStructType(elemStruct, expectedMember.structMembers,
                        stageLabel, path + "[]", outMatchedMembers, outDiff);
                }
                if (expectedMember.isStruct)
                {
                    outDiff = String(stageLabel) + " " + path + ": MSLReflect expects struct array element, Metal is non-struct";
                    return false;
                }
                return true;
            }

            const NSUInteger expectedLen = expectedMember.arrayDims[dimIdx];
            const NSUInteger expectedStride = expectedMember.arrayStrides[dimIdx];
            if (mtlArr.arrayLength != expectedLen)
            {
                outDiff = String(stageLabel) + " " + path + ": arrayLength mismatch (Metal=" +
                    std::to_string(static_cast<unsigned long long>(mtlArr.arrayLength)) +
                    ", MSLReflect=" + std::to_string(static_cast<unsigned long long>(expectedLen)) + ")";
                return false;
            }
            if (mtlArr.stride != expectedStride)
            {
                outDiff = String(stageLabel) + " " + path + ": arrayStride mismatch (Metal=" +
                    std::to_string(static_cast<unsigned long long>(mtlArr.stride)) +
                    ", MSLReflect=" + std::to_string(static_cast<unsigned long long>(expectedStride)) + ")";
                return false;
            }

            if (dimIdx + 1 < expectedMember.arrayDims.size())
            {
                return VerifyMTLArrayType(innerArr, expectedMember, dimIdx + 1,
                    stageLabel, path + "[]", outMatchedMembers, outDiff);
            }

            MTLArrayType *extraInnerArr = [mtlArr elementArrayType];
            if (extraInnerArr != nil)
            {
                outDiff = String(stageLabel) + " " + path + ": Metal has extra nested array dimension";
                return false;
            }

            MTLStructType *elemStruct = [mtlArr elementStructType];
            if (elemStruct != nil)
            {
                if (!expectedMember.isStruct)
                {
                    outDiff = String(stageLabel) + " " + path + ": Metal array element is struct, MSLReflect is not";
                    return false;
                }
                return VerifyMTLStructType(elemStruct, expectedMember.structMembers,
                    stageLabel, path + "[]", outMatchedMembers, outDiff);
            }

            if (expectedMember.isStruct)
            {
                outDiff = String(stageLabel) + " " + path + ": MSLReflect expects struct array element, Metal is non-struct";
                return false;
            }

            return true;
        }

        bool VerifyMTLStructType(
            MTLStructType *mtlStruct,
            const std::vector<MetalMSLMemberLayout> &expectedMembers,
            const char *stageLabel,
            const String &path,
            uint64_t &outMatchedMembers,
            String &outDiff)
        {
            if (mtlStruct == nil)
            {
                outDiff = String(stageLabel) + " " + path + ": Metal MTLStructType is nil";
                return false;
            }

            for (MTLStructMember *m in mtlStruct.members)
            {
                const String memberName = (m.name != nil) ? String([m.name UTF8String]) : String();
                const MetalMSLMemberLayout *expected = nullptr;
                for (const auto &em : expectedMembers)
                {
                    if (em.name == memberName)
                    {
                        expected = &em;
                        break;
                    }
                }
                if (expected == nullptr)
                {
                    outDiff = String(stageLabel) + " " + path + "." + memberName +
                        ": active Metal struct member missing in MSLReflect";
                    return false;
                }

                const String memberPath = path + "." + memberName;
                if (m.offset != expected->offset)
                {
                    outDiff = String(stageLabel) + " " + memberPath + ": offset mismatch (Metal=" +
                        std::to_string(static_cast<unsigned long long>(m.offset)) +
                        ", MSLReflect=" + std::to_string(expected->offset) + ")";
                    return false;
                }

                MTLArrayType *arrType = [m arrayType];
                MTLStructType *subStruct = [m structType];
                if (arrType != nil)
                {
                    if (!VerifyMTLArrayType(arrType, *expected, 0, stageLabel, memberPath, outMatchedMembers, outDiff))
                    {
                        return false;
                    }
                }
                else if (subStruct != nil)
                {
                    // 兼容 SPIRV-Cross 的 spvUnsafeArray<T, N> 包装结构
                    if (!expected->arrayDims.empty() && subStruct.members.count == 1 &&
                        [subStruct.members[0].name isEqualToString:@"elements"] &&
                        [subStruct.members[0] arrayType] != nil)
                    {
                        if (!VerifyMTLArrayType([subStruct.members[0] arrayType], *expected, 0,
                            stageLabel, memberPath, outMatchedMembers, outDiff))
                        {
                            return false;
                        }
                    }
                    else
                    {
                        if (!expected->isStruct || !expected->arrayDims.empty())
                        {
                            outDiff = String(stageLabel) + " " + memberPath +
                                ": Metal member is struct but MSLReflect disagrees";
                            return false;
                        }
                        if (!VerifyMTLStructType(subStruct, expected->structMembers,
                            stageLabel, memberPath, outMatchedMembers, outDiff))
                        {
                            return false;
                        }
                    }
                }
                else
                {
                    if (!expected->arrayDims.empty() || expected->isStruct)
                    {
                        outDiff = String(stageLabel) + " " + memberPath +
                            ": MSLReflect expects array/struct but Metal member is scalar/vector/matrix";
                        return false;
                    }
                }

                ++outMatchedMembers;
            }

            return true;
        }

        bool VerifyOneBufferBinding(
            const char *stageLabel,
            NSUInteger index,
            NSUInteger bufferDataSize,
            MTLStructType *structType,
            const MetalMSLReflectionDetail &expected,
            uint64_t &outMatchedResources,
            uint64_t &outMatchedMembers,
            String &outDiff)
        {
            if (expected.stage == SHADER_STAGE::kVertex && index >= kMetalVertexBufferIndexBase)
            {
                // 23..30 为 stage_in 顶点缓冲区保留槽，不属于常量缓冲反射
                return true;
            }

            const MetalMSLBufferReflection *expBuf = nullptr;
            for (const auto &b : expected.buffers)
            {
                if (b.slot == index)
                {
                    expBuf = &b;
                    break;
                }
            }
            if (expBuf == nullptr)
            {
                for (const auto &dev : expected.deviceBuffers)
                {
                    if (dev.metalSlot == index)
                    {
                        ++outMatchedResources;
                        return true;
                    }
                }
                outDiff = String(stageLabel) + " buffer(" +
                    std::to_string(static_cast<unsigned long long>(index)) +
                    "): active in Metal PSO reflection but missing in MSLReflect";
                return false;
            }

            if (bufferDataSize != expBuf->bufferDataSize)
            {
                outDiff = String(stageLabel) + " buffer(" +
                    std::to_string(static_cast<unsigned long long>(index)) + ") '" + expBuf->structName +
                    "': bufferDataSize mismatch (Metal=" +
                    std::to_string(static_cast<unsigned long long>(bufferDataSize)) +
                    ", MSLReflect=" + std::to_string(expBuf->bufferDataSize) + ")";
                return false;
            }

            if (structType == nil)
            {
                outDiff = String(stageLabel) + " buffer(" +
                    std::to_string(static_cast<unsigned long long>(index)) + ") '" + expBuf->structName +
                    "': Metal bufferStructType is nil";
                return false;
            }

            if (!VerifyMTLStructType(structType, expBuf->members, stageLabel,
                "buffer(" + std::to_string(static_cast<unsigned long long>(index)) + "):" + expBuf->structName,
                outMatchedMembers, outDiff))
            {
                return false;
            }

            ++outMatchedResources;
            return true;
        }

        bool VerifyOneTextureBinding(
            const char *stageLabel,
            NSUInteger index,
            const String &name,
            MTLTextureType mtlTexType,
            const MetalMSLReflectionDetail &expected,
            uint64_t &outMatchedResources,
            String &outDiff)
        {
            const MetalMSLTextureReflection *expTex = nullptr;
            for (const auto &t : expected.textures)
            {
                if (t.slot == index)
                {
                    expTex = &t;
                    break;
                }
            }
            if (expTex == nullptr)
            {
                outDiff = String(stageLabel) + " texture(" +
                    std::to_string(static_cast<unsigned long long>(index)) + ") '" + name +
                    "': active in Metal PSO reflection but missing in MSLReflect";
                return false;
            }
            if (!name.empty() && expTex->name != name)
            {
                outDiff = String(stageLabel) + " texture(" +
                    std::to_string(static_cast<unsigned long long>(index)) +
                    "): name mismatch (Metal='" + name + "', MSLReflect='" + expTex->name + "')";
                return false;
            }
            TEXTURE_TYPE mappedType = TEXTURE_TYPE::TT_2D;
            if (!MapMTLTextureType(mtlTexType, mappedType) || mappedType != expTex->texType)
            {
                outDiff = String(stageLabel) + " texture(" +
                    std::to_string(static_cast<unsigned long long>(index)) + ") '" + expTex->name +
                    "': textureType mismatch (Metal=" + std::to_string(static_cast<int>(mtlTexType)) +
                    ", MSLReflect=" + std::to_string(static_cast<int>(expTex->texType)) + ")";
                return false;
            }
            const bool mtlIsMS = (mtlTexType == MTLTextureType2DMultisample
                || mtlTexType == MTLTextureType2DMultisampleArray);
            if (mtlIsMS != expTex->isMultisample)
            {
                outDiff = String(stageLabel) + " texture(" +
                    std::to_string(static_cast<unsigned long long>(index)) + ") '" + expTex->name +
                    "': multisample mismatch (Metal=" + std::to_string(mtlIsMS ? 1 : 0) +
                    ", MSLReflect=" + std::to_string(expTex->isMultisample ? 1 : 0) + ")";
                return false;
            }
            const bool mtlIs1DArray = (mtlTexType == MTLTextureType1DArray);
            if (mtlIs1DArray != expTex->is1DArray)
            {
                outDiff = String(stageLabel) + " texture(" +
                    std::to_string(static_cast<unsigned long long>(index)) + ") '" + expTex->name +
                    "': 1DArray mismatch (Metal=" + std::to_string(mtlIs1DArray ? 1 : 0) +
                    ", MSLReflect=" + std::to_string(expTex->is1DArray ? 1 : 0) + ")";
                return false;
            }

            ++outMatchedResources;
            return true;
        }

        bool VerifyOneSamplerBinding(
            const char *stageLabel,
            NSUInteger index,
            const String &name,
            const MetalMSLReflectionDetail &expected,
            uint64_t &outMatchedResources,
            String &outDiff)
        {
            const MetalMSLSamplerReflection *expSamp = nullptr;
            for (const auto &s : expected.samplers)
            {
                if (s.slot == index)
                {
                    expSamp = &s;
                    break;
                }
            }
            if (expSamp == nullptr)
            {
                outDiff = String(stageLabel) + " sampler(" +
                    std::to_string(static_cast<unsigned long long>(index)) + ") '" + name +
                    "': active in Metal PSO reflection but missing in MSLReflect";
                return false;
            }
            if (!name.empty() && expSamp->rawName != name)
            {
                outDiff = String(stageLabel) + " sampler(" +
                    std::to_string(static_cast<unsigned long long>(index)) +
                    "): name mismatch (Metal='" + name + "', MSLReflect='" + expSamp->rawName + "')";
                return false;
            }

            ++outMatchedResources;
            return true;
        }

        bool VerifyStagePSOReflection(
            const MetalShader *shader,
            MTLRenderPipelineReflection *reflection,
            bool isVertexStage,
            uint64_t &outMatchedResources,
            uint64_t &outMatchedMembers,
            String &outDiff)
        {
            const char *stageLabel = isVertexStage ? "VS" : "PS";
            const SHADER_STAGE stage = isVertexStage ? SHADER_STAGE::kVertex : SHADER_STAGE::kPixel;

            if (shader == nullptr || shader->getSourceCode().empty())
            {
                outDiff = String(stageLabel) + ": MetalShader has no cached MSL source for PSO reflection verification";
                return false;
            }

            MetalMSLReflectionDetail expected;
            const TResult refRet = reflectMetalMSLDetail(
                shader->getSourceCode().c_str(),
                shader->getSourceCode().size(),
                stage,
                expected);
            if (T3D_FAILED(refRet))
            {
                outDiff = String(stageLabel) + ": reflectMetalMSLDetail failed during PSO verification (err=" +
                    std::to_string(static_cast<int>(refRet)) + ")";
                return false;
            }

            if (@available(macOS 13.0, *))
            {
                NSArray<id<MTLBinding>> *bindings = isVertexStage
                    ? reflection.vertexBindings
                    : reflection.fragmentBindings;

                for (id<MTLBinding> b in bindings)
                {
                    if (!b.used)
                    {
                        // 编译器优化裁掉的声明，不视为不一致
                        continue;
                    }

                    const String bName = (b.name != nil) ? String([b.name UTF8String]) : String();
                    if (b.type == MTLBindingTypeBuffer)
                    {
                        id<MTLBufferBinding> bufBinding = (id<MTLBufferBinding>)b;
                        if (!VerifyOneBufferBinding(stageLabel, b.index, bufBinding.bufferDataSize,
                            bufBinding.bufferStructType, expected,
                            outMatchedResources, outMatchedMembers, outDiff))
                        {
                            return false;
                        }
                    }
                    else if (b.type == MTLBindingTypeTexture)
                    {
                        id<MTLTextureBinding> texBinding = (id<MTLTextureBinding>)b;
                        if (!VerifyOneTextureBinding(stageLabel, b.index, bName, texBinding.textureType,
                            expected, outMatchedResources, outDiff))
                        {
                            return false;
                        }
                    }
                    else if (b.type == MTLBindingTypeSampler)
                    {
                        if (!VerifyOneSamplerBinding(stageLabel, b.index, bName,
                            expected, outMatchedResources, outDiff))
                        {
                            return false;
                        }
                    }
                }
            }
            else
            {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
                NSArray<MTLArgument *> *args = isVertexStage
                    ? reflection.vertexArguments
                    : reflection.fragmentArguments;

                for (MTLArgument *arg in args)
                {
                    if (!arg.active)
                    {
                        continue;
                    }

                    const String argName = (arg.name != nil) ? String([arg.name UTF8String]) : String();
                    if (arg.type == MTLArgumentTypeBuffer)
                    {
                        if (!VerifyOneBufferBinding(stageLabel, arg.index, arg.bufferDataSize,
                            arg.bufferStructType, expected,
                            outMatchedResources, outMatchedMembers, outDiff))
                        {
                            return false;
                        }
                    }
                    else if (arg.type == MTLArgumentTypeTexture)
                    {
                        if (!VerifyOneTextureBinding(stageLabel, arg.index, argName, arg.textureType,
                            expected, outMatchedResources, outDiff))
                        {
                            return false;
                        }
                    }
                    else if (arg.type == MTLArgumentTypeSampler)
                    {
                        if (!VerifyOneSamplerBinding(stageLabel, arg.index, argName,
                            expected, outMatchedResources, outDiff))
                        {
                            return false;
                        }
                    }
                }
#pragma clang diagnostic pop
            }

            return true;
        }
    }
#endif

    //--------------------------------------------------------------------------

    TResult MetalContext::bindCurrentPipeline()
    {
        if (mImpl->vsBoundInvalid || mImpl->vs == nullptr || mImpl->vs->getNativeObject() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "bindCurrentPipeline: vertex shader is missing or has no native MTLFunction !");
            return T3D_ERR_INVALID_POINTER;
        }

        id<MTLFunction> vsFn = (__bridge id<MTLFunction>)mImpl->vs->getNativeObject();
        if (vsFn == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        if (mImpl->psBoundInvalid || (mImpl->ps != nullptr && mImpl->ps->getNativeObject() == nullptr))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "bindCurrentPipeline: non-null pixel shader has no native MTLFunction !");
            return T3D_ERR_INVALID_POINTER;
        }

        id<MTLFunction> psFn = nil;
        if (mImpl->ps != nullptr && mImpl->ps->getNativeObject() != nullptr)
        {
            psFn = (__bridge id<MTLFunction>)mImpl->ps->getNativeObject();
        }

        // 按实际 Pass 逐槽填写颜色/深度/模板格式，仅未挂载槽保持 MTLPixelFormatInvalid
        bool hasValidColor = false;
        uint32_t maxValidColorSlotPlusOne = 0;
        const uint32_t colorCount = std::min<uint32_t>(mImpl->activeColorAttachmentCount, T3D_MAX_RENDER_TARGET);
        for (uint32_t i = 0; i < colorCount; ++i)
        {
            if (mImpl->colorFormats[i] != MTLPixelFormatInvalid)
            {
                hasValidColor = true;
                maxValidColorSlotPlusOne = i + 1;
            }
        }
        const bool hasDepthOrStencil = (mImpl->depthFormat != MTLPixelFormatInvalid)
            || (mImpl->stencilFormat != MTLPixelFormatInvalid);
        if (!hasValidColor && !hasDepthOrStencil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "bindCurrentPipeline: active render pass has no valid color, depth, or stencil attachment !");
            return T3D_ERR_INVALID_POINTER;
        }

        // 先构造规范化的 MetalPSOKey，作为缓存键与 MTLRenderPipelineDescriptor 的单一事实来源
        MetalPSOKey key;
        key.vsFuncId = (mImpl->vs->getFunctionId() != 0)
            ? mImpl->vs->getFunctionId()
            : static_cast<uint64_t>(reinterpret_cast<uintptr_t>(mImpl->vs->getNativeObject()));
        key.psFuncId = (psFn != nil)
            ? ((mImpl->ps->getFunctionId() != 0)
                ? mImpl->ps->getFunctionId()
                : static_cast<uint64_t>(reinterpret_cast<uintptr_t>(mImpl->ps->getNativeObject())))
            : 0;
        key.colorAttachmentCount = maxValidColorSlotPlusOne;
        for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
        {
            key.colorFormats[i] = (i < colorCount) ? mImpl->colorFormats[i] : MTLPixelFormatInvalid;
        }
        key.depthFormat = mImpl->depthFormat;
        key.stencilFormat = mImpl->stencilFormat;
        key.sampleCount = std::max<uint32_t>(1u, mImpl->activeSampleCount);

        if (psFn == nil)
        {
            // 挂色但无 PS 时保留颜色格式，强制禁用混合并关闭全部颜色写掩码，绝不被后续 BlendState 覆盖
            key.alphaToCoverageEnable = false;
            key.independentBlendEnable = false;
            for (uint32_t i = 0; i < key.colorAttachmentCount; ++i)
            {
                if (key.colorFormats[i] == MTLPixelFormatInvalid)
                {
                    continue;
                }
                MetalPSORTBlendKey &dst = key.rtBlends[i];
                dst = MetalPSORTBlendKey{};
                dst.blendEnable = false;
                dst.writeMask = MTLColorWriteMaskNone;
            }
        }
        else if (mImpl->blendState != nullptr)
        {
            const BlendDesc &blendDesc = mImpl->blendState->getDesc();
            key.alphaToCoverageEnable = blendDesc.AlphaToCoverageEnable;
            key.independentBlendEnable = blendDesc.IndependentBlendEnable;
            for (uint32_t i = 0; i < key.colorAttachmentCount; ++i)
            {
                if (key.colorFormats[i] == MTLPixelFormatInvalid)
                {
                    continue;
                }
                const BlendDesc::RTBlendDesc &rt = blendDesc.IndependentBlendEnable
                    ? blendDesc.RenderTargetStates[i] : blendDesc.RenderTargetStates[0];
                MetalPSORTBlendKey &dst = key.rtBlends[i];
                dst.blendEnable = rt.BlendEnable;
                dst.writeMask = MetalMapColorWriteMask(rt.ColorMask);
                if (rt.BlendEnable)
                {
                    dst.srcRGB = MetalMapBlendFactor(rt.SrcBlend);
                    dst.dstRGB = MetalMapBlendFactor(rt.DestBlend);
                    dst.opRGB = MetalMapBlendOp(rt.BlendOp);
                    dst.srcAlpha = MetalMapBlendFactor(rt.SrcBlendAlpha);
                    dst.dstAlpha = MetalMapBlendFactor(rt.DstBlendAlpha);
                    dst.opAlpha = MetalMapBlendOp(rt.BlendOpAlpha);
                }
            }
        }

        if (mImpl->vertexDecl != nullptr)
        {
            const VertexAttributes &attrs = mImpl->vertexDecl->getAttributes();
            if (attrs.size() > kMetalMaxVertexAttributes)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "bindCurrentPipeline: vertex attribute count %zu exceeds %u !",
                    attrs.size(), kMetalMaxVertexAttributes);
                return T3D_ERR_INVALID_PARAM;
            }

            uint32_t minStrides[kMetalMaxVertexBufferSlots] = {0};
            bool slotUsed[kMetalMaxVertexBufferSlots] = {false};
            bool slotPerInstance[kMetalMaxVertexBufferSlots] = {false};
            uint32_t slotStepRate[kMetalMaxVertexBufferSlots] = {1};

            for (size_t i = 0; i < attrs.size(); ++i)
            {
                const VertexAttribute &a = attrs[i];
                const MTLVertexFormat fmt = MetalMapVertexFormat(a.getType());
                if (fmt == MTLVertexFormatInvalid)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "bindCurrentPipeline: attribute %zu has invalid vertex format (%d) !",
                        i, static_cast<int>(a.getType()));
                    return T3D_ERR_INVALID_PARAM;
                }

                const uint32_t slot = a.getSlot();
                if (slot >= kMetalMaxVertexBufferSlots)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "bindCurrentPipeline: attribute %zu slot %u exceeds %u !",
                        i, slot, kMetalMaxVertexBufferSlots);
                    return T3D_ERR_OUT_OF_BOUND;
                }

                const uint32_t attrOffset = a.getOffset();
                const uint32_t attrSize = a.getSize();
                if (attrSize == 0 || attrOffset > std::numeric_limits<uint32_t>::max() - attrSize)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "bindCurrentPipeline: attribute %zu invalid offset/size (%u + %u) !",
                        i, attrOffset, attrSize);
                    return T3D_ERR_INVALID_PARAM;
                }

                const uint32_t end = attrOffset + attrSize;
                const bool isPerInst = (a.getInputRate() == VertexAttribute::InputRate::kPerInstance);
                const uint32_t effRate = isPerInst
                    ? ((a.getInstanceStepRate() > 0) ? a.getInstanceStepRate() : 1u)
                    : 1u;

                if (slotUsed[slot])
                {
                    if (slotPerInstance[slot] != isPerInst || slotStepRate[slot] != effRate)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "bindCurrentPipeline: slot %u has inconsistent input rate or step rate !", slot);
                        return T3D_ERR_INVALID_PARAM;
                    }
                }
                else
                {
                    slotUsed[slot] = true;
                    slotPerInstance[slot] = isPerInst;
                    slotStepRate[slot] = effRate;
                }

                if (end > minStrides[slot])
                {
                    minStrides[slot] = end;
                }

                key.vertexAttrs[i].index = static_cast<uint32_t>(i);
                key.vertexAttrs[i].format = fmt;
                key.vertexAttrs[i].offset = attrOffset;
                key.vertexAttrs[i].bufferIndex = kMetalVertexBufferIndexBase + slot;
            }
            key.vertexAttrCount = static_cast<uint32_t>(attrs.size());

            for (uint32_t slot = 0; slot < kMetalMaxVertexBufferSlots; ++slot)
            {
                if (!slotUsed[slot])
                {
                    continue;
                }

                uint32_t effStride = minStrides[slot];
                if (mImpl->vb[slot].stride > 0)
                {
                    if (mImpl->vb[slot].stride < minStrides[slot])
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "bindCurrentPipeline: VB slot %u stride (%u) is smaller than required attribute extent (%u) !",
                            slot, mImpl->vb[slot].stride, minStrides[slot]);
                        return T3D_ERR_INVALID_PARAM;
                    }
                    effStride = mImpl->vb[slot].stride;
                }

                MetalPSOVertexLayoutKey &layout = key.vertexLayouts[slot];
                layout.active = true;
                layout.stride = effStride;
                layout.stepFunction = slotPerInstance[slot]
                    ? MTLVertexStepFunctionPerInstance
                    : MTLVertexStepFunctionPerVertex;
                layout.stepRate = slotStepRate[slot];
            }
        }

        auto it = mImpl->psoCache.find(key);
        id<MTLRenderPipelineState> pso = nil;
        if (it != mImpl->psoCache.end())
        {
            pso = it->second.pso;
            mImpl->diagnostics.psoCacheHits++;
        }
        else
        {
            MTLRenderPipelineDescriptor *desc = [[MTLRenderPipelineDescriptor alloc] init];
            desc.vertexFunction = vsFn;
            desc.fragmentFunction = psFn;
            desc.rasterSampleCount = key.sampleCount;
            desc.alphaToCoverageEnabled = key.alphaToCoverageEnable ? YES : NO;

            for (uint32_t i = 0; i < key.colorAttachmentCount; ++i)
            {
                if (key.colorFormats[i] == MTLPixelFormatInvalid)
                {
                    continue;
                }
                MTLRenderPipelineColorAttachmentDescriptor *ca = desc.colorAttachments[i];
                ca.pixelFormat = key.colorFormats[i];
                const MetalPSORTBlendKey &b = key.rtBlends[i];
                ca.blendingEnabled = b.blendEnable ? YES : NO;
                ca.sourceRGBBlendFactor = b.srcRGB;
                ca.destinationRGBBlendFactor = b.dstRGB;
                ca.rgbBlendOperation = b.opRGB;
                ca.sourceAlphaBlendFactor = b.srcAlpha;
                ca.destinationAlphaBlendFactor = b.dstAlpha;
                ca.alphaBlendOperation = b.opAlpha;
                ca.writeMask = b.writeMask;
            }

            desc.depthAttachmentPixelFormat = key.depthFormat;
            desc.stencilAttachmentPixelFormat = key.stencilFormat;

            if (key.vertexAttrCount > 0)
            {
                MTLVertexDescriptor *vd = [[MTLVertexDescriptor alloc] init];
                for (uint32_t i = 0; i < key.vertexAttrCount; ++i)
                {
                    const MetalPSOVertexAttrKey &a = key.vertexAttrs[i];
                    vd.attributes[a.index].format = a.format;
                    vd.attributes[a.index].offset = a.offset;
                    vd.attributes[a.index].bufferIndex = a.bufferIndex;
                }
                for (uint32_t slot = 0; slot < kMetalMaxVertexBufferSlots; ++slot)
                {
                    const MetalPSOVertexLayoutKey &l = key.vertexLayouts[slot];
                    if (!l.active)
                    {
                        continue;
                    }
                    const uint32_t metalIndex = kMetalVertexBufferIndexBase + slot;
                    vd.layouts[metalIndex].stride = l.stride;
                    vd.layouts[metalIndex].stepFunction = l.stepFunction;
                    vd.layouts[metalIndex].stepRate = l.stepRate;
                }
                desc.vertexDescriptor = vd;
            }

            auto formatAttachmentSummary = [&key]() -> std::string
            {
                std::string s = "colors=[";
                for (uint32_t i = 0; i < key.colorAttachmentCount; ++i)
                {
                    if (i > 0) s += ",";
                    s += std::to_string(static_cast<unsigned long>(key.colorFormats[i]));
                }
                s += "] depth=" + std::to_string(static_cast<unsigned long>(key.depthFormat));
                s += " stencil=" + std::to_string(static_cast<unsigned long>(key.stencilFormat));
                s += " samples=" + std::to_string(key.sampleCount);
                return s;
            };

            NSError *error = nil;
#if defined(T3D_DEBUG) || defined(_DEBUG) || !defined(NDEBUG)
            MTLRenderPipelineReflection *reflection = nil;
            const MTLPipelineOption refOptions = MTLPipelineOptionArgumentInfo | MTLPipelineOptionBufferTypeInfo;
            pso = [mImpl->device newRenderPipelineStateWithDescriptor:desc
                                                              options:refOptions
                                                           reflection:&reflection
                                                                error:&error];
            if (mImpl->faultInject.forceNullPsoReflection)
            {
                mImpl->faultInject.forceNullPsoReflection = false;
                reflection = nil;
            }
            if (pso == nil || reflection == nil)
            {
                mImpl->diagnostics.psoReflectionMismatches++;
                const std::string attSummary = formatAttachmentSummary();
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "Failed to create PSO or obtain Debug pipeline reflection (vs=%llu ps=%llu %s pso=%s reflection=%s): %s",
                    (unsigned long long)key.vsFuncId, (unsigned long long)key.psFuncId,
                    attSummary.c_str(),
                    pso != nil ? "ok" : "nil",
                    reflection != nil ? "ok" : "nil",
                    error != nil ? [[error localizedDescription] UTF8String] : "none");
                return T3D_ERR_METAL_PSO;
            }

            uint64_t matchedResources = 0;
            uint64_t matchedMembers = 0;
            String diffMsg;
            const bool vsOk = VerifyStagePSOReflection(
                mImpl->vs, reflection, true, matchedResources, matchedMembers, diffMsg);
            const bool psOk = vsOk && (psFn == nil
                || VerifyStagePSOReflection(
                    mImpl->ps, reflection, false, matchedResources, matchedMembers, diffMsg));
            if (!psOk)
            {
                mImpl->diagnostics.psoReflectionMismatches++;
                const std::string attSummary = formatAttachmentSummary();
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "Debug PSO reflection verification mismatch (vs=%llu ps=%llu %s): %s (PSO not cached)",
                    (unsigned long long)key.vsFuncId, (unsigned long long)key.psFuncId,
                    attSummary.c_str(), diffMsg.c_str());
                return T3D_ERR_METAL_PSO;
            }

            mImpl->diagnostics.psoReflectionChecks++;
            mImpl->diagnostics.psoReflectionMatchedResources += matchedResources;
            mImpl->diagnostics.psoReflectionMatchedMembers += matchedMembers;
#else
            pso = [mImpl->device newRenderPipelineStateWithDescriptor:desc error:&error];
            if (pso == nil)
            {
                const std::string attSummary = formatAttachmentSummary();
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "Failed to create PSO (vs=%llu ps=%llu %s attrs=%u): %s",
                    (unsigned long long)key.vsFuncId, (unsigned long long)key.psFuncId,
                    attSummary.c_str(), key.vertexAttrCount,
                    error != nil ? [[error localizedDescription] UTF8String] : "unknown");
                return T3D_ERR_METAL_PSO;
            }
#endif

            MetalPSOEntry entry;
            entry.pso = pso;
            entry.vsKeepAlive = vsFn;
            entry.psKeepAlive = psFn;
            mImpl->psoCache.emplace(key, std::move(entry));
            mImpl->diagnostics.psoCacheMisses++;
            mImpl->diagnostics.psoCacheSize = mImpl->psoCache.size();
            if (psFn == nil)
            {
                if (hasValidColor)
                {
                    mImpl->diagnostics.colorNoPsPsoCreations++;
                }
                else
                {
                    mImpl->diagnostics.depthOnlyPsoCreations++;
                }
            }
            if (key.sampleCount > 1)
            {
                mImpl->diagnostics.msaaPsoCreations++;
            }
        }

        mImpl->diagnostics.lastPsoSampleCount = key.sampleCount;
        [mImpl->encoder setRenderPipelineState:pso];
        applyEncoderState();
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::buildRenderTextureResources(PixelBuffer2D *buffer,
        MetalPixelBuffer2D *metalBuffer, const char *callerName, bool allowResizeFaults)
    {
        if (buffer == nullptr || metalBuffer == nullptr || mImpl == nullptr || mImpl->device == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        const PixelBuffer2DDesc &desc = buffer->getDescriptor();
        const uint32_t maxDim = GetMaxTextureDimension1D2D(mImpl->device);
        const uint32_t maxArray = GetMaxTextureArrayLength(mImpl->device);

        id<MTLTexture> oldNativeTex = (metalBuffer->getNativeObject() != nullptr)
            ? (__bridge id<MTLTexture>)metalBuffer->getNativeObject() : nil;
        const uint32_t oldW = (oldNativeTex != nil) ? static_cast<uint32_t>(oldNativeTex.width) : 0u;
        const uint32_t oldH = (oldNativeTex != nil) ? static_cast<uint32_t>(oldNativeTex.height) : 0u;
        const char *resName = buffer->getDebugName().empty() ? "<unnamed>" : buffer->getDebugName().c_str();

        if (desc.width == 0 || desc.height == 0 || desc.width > maxDim || desc.height > maxDim)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "%s [%s]: invalid dimensions %ux%u (native=%ux%u, max=%u, fmt=%s) !",
                callerName, resName, desc.width, desc.height, oldW, oldH, maxDim,
                PixelFormatUtil::getName(desc.format));
            return T3D_ERR_INVALID_PARAM;
        }

        const MTLPixelFormat format = MetalMapPixelFormat(desc.format);
        if (format == MTLPixelFormatInvalid)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "%s [%s]: unsupported pixel format [%s] (%d) !",
                callerName, resName, PixelFormatUtil::getName(desc.format), static_cast<int>(desc.format));
            return T3D_ERR_INVALID_PARAM;
        }

        const uint32_t requestedSamples = (desc.sampleDesc.Count == 0) ? 1u : desc.sampleDesc.Count;
        const uint32_t mipLevels = (desc.mipmaps == 0) ? 1u : desc.mipmaps;
        const uint32_t arraySize = (desc.arraySize == 0) ? 1u : desc.arraySize;
        const bool isDepth = IsDepthFormat(desc.format);
        const uint32_t gpuAccess = buffer->getGPUAccess();
        const bool wantsUAV = (gpuAccess & kGPUUnorderedAccess) != 0;
        const bool wantsGenMips = (gpuAccess & kGPUGenerateMips) != 0;

        if (!mCapabilities.checkRenderTextureFormat(LOG_TAG_METALRENDERER, callerName, desc.format,
            requestedSamples, wantsUAV))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (!mCapabilities.checkRenderTextureLayout(LOG_TAG_METALRENDERER, callerName, desc, gpuAccess))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (requestedSamples > 1 && ![mImpl->device supportsTextureSampleCount:requestedSamples])
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "%s [%s]: device does not support requested MSAA sampleCount=%u (format=%s, %ux%u) !",
                callerName, resName, requestedSamples, PixelFormatUtil::getName(desc.format),
                desc.width, desc.height);
            return T3D_ERR_INVALID_PARAM;
        }

        if (arraySize > maxArray)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "%s [%s]: arraySize=%u exceeds device limit %u (cube=%d, %ux%u, fmt=%s) !",
                callerName, resName, arraySize, maxArray, desc.cubemap ? 1 : 0, desc.width, desc.height,
                PixelFormatUtil::getName(desc.format));
            return T3D_ERR_INVALID_PARAM;
        }

        MTLTextureType textureType = MTLTextureType2D;
        uint32_t mtlArrayLength = 1u;
        if (desc.cubemap)
        {
            const uint32_t cubeCount = arraySize / PixelBufferCubemap::FACE_COUNT;
            if (cubeCount == 0 || (arraySize % PixelBufferCubemap::FACE_COUNT) != 0)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "%s [%s]: cube render texture arraySize=%u must be 6*N !",
                    callerName, resName, arraySize);
                return T3D_ERR_INVALID_PARAM;
            }
            if (cubeCount > 1 && !SupportsCubeTextureArray(mImpl->device))
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "%s [%s]: MTLTextureTypeCubeArray (cubes=%u) is not supported on this device !",
                    callerName, resName, cubeCount);
                return T3D_ERR_INVALID_PARAM;
            }
            textureType = (cubeCount > 1) ? MTLTextureTypeCubeArray : MTLTextureTypeCube;
            mtlArrayLength = cubeCount;
        }
        else if (requestedSamples > 1)
        {
            textureType = MTLTextureType2DMultisample;
            mtlArrayLength = 1u;
        }
        else
        {
            textureType = (arraySize > 1) ? MTLTextureType2DArray : MTLTextureType2D;
            mtlArrayLength = arraySize;
        }

        // 非深度 RT 默认允许着色器采样；带 kGPUGenerateMips 时同样需要 ShaderRead
        const bool shaderReadable = !isDepth || desc.shaderReadable
            || ((gpuAccess & kGPUShaderResource) != 0) || wantsGenMips;
        const bool allowShaderWrite = wantsUAV
            && mCapabilities.supportsUnorderedAccess
            && !isDepth
            && requestedSamples <= 1
            && mCapabilities.supportsFormat(desc.format, kFormatSupportUnorderedAccess);

        MTLTextureDescriptor *td = [[MTLTextureDescriptor alloc] init];
        td.textureType = textureType;
        td.pixelFormat = format;
        td.width = desc.width;
        td.height = desc.height;
        td.depth = 1;
        td.mipmapLevelCount = mipLevels;
        td.arrayLength = mtlArrayLength;
        td.sampleCount = requestedSamples;
        td.storageMode = MTLStorageModePrivate;
        td.usage = MTLTextureUsageRenderTarget;
        if (shaderReadable)
        {
            td.usage |= MTLTextureUsageShaderRead;
        }
        if (allowShaderWrite)
        {
            td.usage |= MTLTextureUsageShaderWrite;
        }

        // 先临时强持有新主纹理与所需单采样 Resolve，全部成功才替换旧资源
        id<MTLTexture> newTex = nil;
        if (!(allowResizeFaults && ConsumeFault(mImpl->faultInject.failResizeTextureAllocation)))
        {
            newTex = [mImpl->device newTextureWithDescriptor:td];
        }
        if (newTex == nil
            || newTex.textureType != textureType
            || newTex.sampleCount != requestedSamples
            || newTex.width != desc.width
            || newTex.height != desc.height
            || newTex.mipmapLevelCount != mipLevels
            || newTex.arrayLength != mtlArrayLength
            || newTex.pixelFormat != format)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "%s [%s]: texture allocation failed or mismatch (type=%s req=%ux%u native=%ux%u mips=%u arrayLen=%u fmt=%s sc=%u; got=%s) !",
                callerName, resName, GetMTLTextureTypeName(textureType),
                desc.width, desc.height, oldW, oldH, mipLevels, mtlArrayLength,
                PixelFormatUtil::getName(desc.format), requestedSamples,
                newTex != nil ? "mismatched" : "nil");
            return T3D_ERR_METAL_TEXTURE;
        }

        id<MTLTexture> newResolveTex = nil;
        if (requestedSamples > 1 && !isDepth)
        {
            MTLTextureDescriptor *resolveDesc = [[MTLTextureDescriptor alloc] init];
            resolveDesc.textureType = MTLTextureType2D;
            resolveDesc.pixelFormat = format;
            resolveDesc.width = desc.width;
            resolveDesc.height = desc.height;
            resolveDesc.mipmapLevelCount = 1;
            resolveDesc.sampleCount = 1;
            resolveDesc.storageMode = MTLStorageModePrivate;
            resolveDesc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
            if (!(allowResizeFaults && ConsumeFault(mImpl->faultInject.failResizeResolveAllocation)))
            {
                newResolveTex = [mImpl->device newTextureWithDescriptor:resolveDesc];
            }
            if (newResolveTex == nil
                || newResolveTex.sampleCount != 1
                || newResolveTex.width != desc.width
                || newResolveTex.height != desc.height
                || newResolveTex.pixelFormat != format)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "%s [%s]: failed to allocate MSAA resolve texture (req=%ux%u native=%ux%u fmt=%s sc=%u) !",
                    callerName, resName, desc.width, desc.height, oldW, oldH,
                    PixelFormatUtil::getName(desc.format), requestedSamples);
                return T3D_ERR_METAL_TEXTURE;
            }
        }

        // 保留调试名到新建原生纹理（及 Resolve 纹理）
        if (!buffer->getDebugName().empty())
        {
            NSString *label = [NSString stringWithUTF8String:buffer->getDebugName().c_str()];
            newTex.label = label;
            if (newResolveTex != nil)
            {
                newResolveTex.label = [label stringByAppendingString:@" Resolve"];
            }
        }

        // 在途帧保活旧纹理，防止旧资源在 GPU 完成前释放
        if (oldNativeTex != nil)
        {
            mImpl->retainTextureInCurrentFrame(oldNativeTex);
        }
        if (metalBuffer->getResolveNative() != nullptr)
        {
            id<MTLTexture> oldResolve = (__bridge id<MTLTexture>)metalBuffer->getResolveNative();
            if (oldResolve != nil)
            {
                mImpl->retainTextureInCurrentFrame(oldResolve);
            }
        }

        // 原子提交新纹理，保持 MetalPixelBuffer2D 包装对象身份，自动清空 07 视图缓存并推进资源代次
        metalBuffer->setNativeObject((__bridge void *)newTex);
        metalBuffer->setResolveNative((newResolveTex != nil) ? (__bridge void *)newResolveTex : nullptr);
        metalBuffer->setSampleCount(requestedSamples);
        metalBuffer->setIsDepth(isDepth);
        metalBuffer->setShaderReadable(shaderReadable);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer2DPtr MetalContext::createRenderTexture(PixelBuffer2D *buffer)
    {
        auto rejectCreate = [this]() -> RHIPixelBuffer2DPtr {
            if (mImpl != nullptr)
            {
                mImpl->diagnostics.textureCreateRejectedCalls++;
            }
            return nullptr;
        };

        if (buffer == nullptr || mImpl == nullptr || mImpl->device == nil)
        {
            return rejectCreate();
        }

        MetalPixelBuffer2DPtr metalBuffer = MetalPixelBuffer2D::create();
        if (metalBuffer == nullptr)
        {
            return rejectCreate();
        }

        TResult ret = buildRenderTextureResources(buffer, metalBuffer.get(), "createRenderTexture", false);
        if (T3D_FAILED(ret))
        {
            return rejectCreate();
        }

        return metalBuffer;
    }

    //--------------------------------------------------------------------------

    void MetalContext::invalidateResizedTextureReferences(MetalPixelBuffer2D *pb,
        void *oldNative, void *oldResolve)
    {
        if (mImpl == nullptr || pb == nullptr)
        {
            return;
        }

        id<MTLTexture> oldNativeTex = (oldNative != nullptr) ? (__bridge id<MTLTexture>)oldNative : nil;
        id<MTLTexture> oldResolveTex = (oldResolve != nullptr) ? (__bridge id<MTLTexture>)oldResolve : nil;

        auto clearStageRefs = [&](StageBindings &stage) {
            for (uint32_t slot = 0; slot < kMetalMaxTextureSlots; ++slot)
            {
                TexSlot &ts = stage.tex[slot];
                const bool matchesPB = (ts.resource != nullptr && ts.resource.get() == pb);
                const bool matchesResolved = (ts.resolvedTex != nil)
                    && ((oldNativeTex != nil && AreTexturesAliased(ts.resolvedTex, oldNativeTex))
                        || (oldResolveTex != nil && AreTexturesAliased(ts.resolvedTex, oldResolveTex)));
                if (matchesPB || matchesResolved)
                {
                    ts.resolvedTex = nil;
                    ts.cachedResourceGen = 0;
                    ts.cachedBaseTexPtr = nullptr;
                    stage.texDirtyMask |= (1u << slot);
                }
            }
        };

        clearStageRefs(mImpl->vsBindings);
        clearStageRefs(mImpl->psBindings);

        // 清除当前 RT 附件快照中的旧引用及对应 pending clear，避免旧尺寸视图再入新 Pass
        bool affectedActiveRT = false;
        for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
        {
            if (mImpl->currentColorPBs[i].get() == pb
                || (oldNativeTex != nil && mImpl->currentColors[i] == oldNativeTex)
                || (oldResolveTex != nil && mImpl->currentResolves[i] == oldResolveTex))
            {
                mImpl->currentColors[i] = nil;
                mImpl->currentResolves[i] = nil;
                mImpl->activeColorResolvesInPass[i] = false;
                mImpl->pendingColorClears[i] = false;
                mImpl->colorFormats[i] = MTLPixelFormatInvalid;
                affectedActiveRT = true;
            }
        }
        if (mImpl->currentDepthPB.get() == pb
            || (oldNativeTex != nil && mImpl->currentDepth == oldNativeTex))
        {
            mImpl->currentDepth = nil;
            mImpl->pendingDepthClear = false;
            mImpl->pendingStencilClear = false;
            mImpl->depthFormat = MTLPixelFormatInvalid;
            mImpl->stencilFormat = MTLPixelFormatInvalid;
            affectedActiveRT = true;
        }

        if (affectedActiveRT)
        {
            mImpl->activeTargetWidth = 0;
            mImpl->activeTargetHeight = 0;
            mImpl->currentRTInvalidatedByResize = true;
        }
    }

    //--------------------------------------------------------------------------

    bool MetalContext::refreshActiveRenderTargetAfterResize()
    {
        if (mImpl == nullptr || mImpl->currentRT == nullptr)
        {
            return false;
        }

        RenderTarget *rt = mImpl->currentRT;
        if (rt->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            // 若窗口挂了外挂深度，须验证其尺寸、格式与样本数完全匹配窗口
            if (rt->getDepthStencil() != nullptr)
            {
                RenderTexture *ds = rt->getDepthStencil().get();
                PixelBuffer2D *dsPB = static_cast<PixelBuffer2D *>(ds->getPixelBuffer());
                MetalPixelBuffer2D *dsMetal = GetMetalPB2D(ds);
                id<MTLTexture> dsTex = GetNativeTexture(ds);
                if (dsPB == nullptr || dsMetal == nullptr || dsTex == nil || dsMetal->isDescNativeMismatch()
                    || dsPB->getDescriptor().width != dsTex.width || dsPB->getDescriptor().height != dsTex.height)
                {
                    mImpl->currentRTInvalidatedByResize = true;
                    return false;
                }
                uint32_t dLevel = 0;
                uint32_t dSlice = 0;
                if (T3D_FAILED(ResolveSingleLayerAttachmentSubresource(
                    dsTex, rt->getDepthStencilSubresource(), "window depth-stencil", dLevel, dSlice)))
                {
                    mImpl->currentRTInvalidatedByResize = true;
                    return false;
                }
                const uint32_t dw = TextureSubresource::getMipSize(static_cast<uint32_t>(dsTex.width), dLevel);
                const uint32_t dh = TextureSubresource::getMipSize(static_cast<uint32_t>(dsTex.height), dLevel);
                const uint32_t dsc = std::max<uint32_t>(1u, static_cast<uint32_t>(dsTex.sampleCount));
                const uint32_t winW = (mImpl->window != nullptr) ? mImpl->window->getWidth() : 0u;
                const uint32_t winH = (mImpl->window != nullptr) ? mImpl->window->getHeight() : 0u;
                const uint32_t winSc = (mImpl->window != nullptr) ? mImpl->window->getEffectiveSampleCount() : 1u;
                if (dw != winW || dh != winH || dsc != winSc || !IsDepthPixelFormat(dsTex.pixelFormat))
                {
                    mImpl->currentRTInvalidatedByResize = true;
                    return false;
                }
                mImpl->currentDepth = dsTex;
                mImpl->currentDepthPB = dsMetal;
                mImpl->currentDepthLevel = dLevel;
                mImpl->currentDepthSlice = dSlice;
            }
            mImpl->currentRTInvalidatedByResize = false;
            updateScissorState();
            return true;
        }

        // 纹理型 RT：仅当全部颜色与深度附件描述与原生一致、子资源合法且彼此有效尺寸与样本数一致时才重绑，绝不混尺寸重绑
        const uint32_t colorCount = rt->getNumOfRenderTextures();
        if (colorCount > T3D_MAX_RENDER_TARGET)
        {
            mImpl->currentRTInvalidatedByResize = true;
            return false;
        }

        id<MTLTexture> newColors[T3D_MAX_RENDER_TARGET] {nil};
        id<MTLTexture> newResolves[T3D_MAX_RENDER_TARGET] {nil};
        MetalPixelBuffer2DPtr newColorPBs[T3D_MAX_RENDER_TARGET];
        uint32_t newColorLevels[T3D_MAX_RENDER_TARGET] {};
        uint32_t newColorSlices[T3D_MAX_RENDER_TARGET] {};
        id<MTLTexture> newDepth = nil;
        MetalPixelBuffer2DPtr newDepthPB;
        uint32_t newDepthLevel = 0;
        uint32_t newDepthSlice = 0;

        uint32_t refW = 0u;
        uint32_t refH = 0u;
        uint32_t refSamples = 0u;

        for (uint32_t i = 0; i < colorCount; ++i)
        {
            RenderTexture *color = rt->getRenderTexture(i);
            if (color == nullptr)
            {
                mImpl->currentRTInvalidatedByResize = true;
                return false;
            }
            PixelBuffer2D *pbObj = static_cast<PixelBuffer2D *>(color->getPixelBuffer());
            MetalPixelBuffer2D *mpb = GetMetalPB2D(color);
            id<MTLTexture> tex = GetNativeTexture(color);
            if (pbObj == nullptr || mpb == nullptr || tex == nil || mpb->isDescNativeMismatch()
                || pbObj->getDescriptor().width != tex.width || pbObj->getDescriptor().height != tex.height)
            {
                mImpl->currentRTInvalidatedByResize = true;
                return false;
            }

            uint32_t level = 0;
            uint32_t slice = 0;
            if (T3D_FAILED(ResolveSingleLayerAttachmentSubresource(
                tex, rt->getColorSubresource(i), "resized color attachment", level, slice)))
            {
                mImpl->currentRTInvalidatedByResize = true;
                return false;
            }

            const uint32_t tw = TextureSubresource::getMipSize(static_cast<uint32_t>(tex.width), level);
            const uint32_t th = TextureSubresource::getMipSize(static_cast<uint32_t>(tex.height), level);
            const uint32_t sc = std::max<uint32_t>(1u, static_cast<uint32_t>(tex.sampleCount));
            if (tw == 0u || th == 0u)
            {
                mImpl->currentRTInvalidatedByResize = true;
                return false;
            }

            if (refSamples == 0u)
            {
                refW = tw;
                refH = th;
                refSamples = sc;
            }
            else if (tw != refW || th != refH || sc != refSamples)
            {
                mImpl->currentRTInvalidatedByResize = true;
                return false;
            }

            id<MTLTexture> resTex = (mpb->getResolveNative() != nullptr)
                ? (__bridge id<MTLTexture>)mpb->getResolveNative() : nil;
            if (resTex != nil && (resTex.width != tex.width || resTex.height != tex.height
                || resTex.pixelFormat != tex.pixelFormat || resTex.sampleCount != 1))
            {
                mImpl->currentRTInvalidatedByResize = true;
                return false;
            }

            newColors[i] = tex;
            newResolves[i] = resTex;
            newColorPBs[i] = mpb;
            newColorLevels[i] = level;
            newColorSlices[i] = slice;
        }

        if (rt->getDepthStencil() != nullptr)
        {
            RenderTexture *ds = rt->getDepthStencil().get();
            PixelBuffer2D *dsObj = static_cast<PixelBuffer2D *>(ds->getPixelBuffer());
            MetalPixelBuffer2D *dsPB = GetMetalPB2D(ds);
            id<MTLTexture> dsTex = GetNativeTexture(ds);
            if (dsObj == nullptr || dsPB == nullptr || dsTex == nil || dsPB->isDescNativeMismatch()
                || dsObj->getDescriptor().width != dsTex.width || dsObj->getDescriptor().height != dsTex.height)
            {
                mImpl->currentRTInvalidatedByResize = true;
                return false;
            }

            if (T3D_FAILED(ResolveSingleLayerAttachmentSubresource(
                dsTex, rt->getDepthStencilSubresource(), "resized depth-stencil attachment", newDepthLevel, newDepthSlice)))
            {
                mImpl->currentRTInvalidatedByResize = true;
                return false;
            }

            const uint32_t dw = TextureSubresource::getMipSize(static_cast<uint32_t>(dsTex.width), newDepthLevel);
            const uint32_t dh = TextureSubresource::getMipSize(static_cast<uint32_t>(dsTex.height), newDepthLevel);
            const uint32_t dsc = std::max<uint32_t>(1u, static_cast<uint32_t>(dsTex.sampleCount));
            if (dw == 0u || dh == 0u)
            {
                mImpl->currentRTInvalidatedByResize = true;
                return false;
            }

            if (refSamples == 0u)
            {
                refW = dw;
                refH = dh;
                refSamples = dsc;
            }
            else if (dw != refW || dh != refH || dsc != refSamples)
            {
                mImpl->currentRTInvalidatedByResize = true;
                return false;
            }

            newDepth = dsTex;
            newDepthPB = dsPB;
        }

        if (refSamples == 0u)
        {
            mImpl->currentRTInvalidatedByResize = true;
            return false;
        }

        for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
        {
            mImpl->currentColors[i] = newColors[i];
            mImpl->currentResolves[i] = newResolves[i];
            mImpl->currentColorPBs[i] = newColorPBs[i];
            mImpl->currentColorLevels[i] = newColorLevels[i];
            mImpl->currentColorSlices[i] = newColorSlices[i];
            mImpl->activeColorResolvesInPass[i] = false;
            mImpl->colorFormats[i] = MTLPixelFormatInvalid;
        }
        mImpl->currentColorCount = colorCount;
        mImpl->currentDepth = newDepth;
        mImpl->currentDepthPB = newDepthPB;
        mImpl->currentDepthLevel = newDepthLevel;
        mImpl->currentDepthSlice = newDepthSlice;
        mImpl->activeTargetWidth = 0;
        mImpl->activeTargetHeight = 0;
        mImpl->currentRTInvalidatedByResize = false;

        updateScissorState();
        return true;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::validateCurrentRenderTargetConsistency(const char *callerName) const
    {
        if (mImpl == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        if (mImpl->currentRTInvalidatedByResize)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "%s: current RenderTarget attachments are invalidated or mismatched after resize !",
                callerName);
            return T3D_ERR_INVALID_PARAM;
        }

        if (mImpl->currentRT == nullptr)
        {
            return T3D_OK;
        }

        auto checkBoundPB = [&](const MetalPixelBuffer2DPtr &mpb, id<MTLTexture> boundTex, const char *label) -> TResult {
            if (mpb == nullptr)
            {
                return T3D_OK;
            }
            id<MTLTexture> curNative = (__bridge id<MTLTexture>)mpb->getNativeObject();
            if (curNative == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "%s: %s has no valid native MTLTexture !", callerName, label);
                return T3D_ERR_INVALID_POINTER;
            }
            if (mpb->isDescNativeMismatch())
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "%s: %s descriptor (%ux%u) mismatches native MTLTexture (%lux%lu) !",
                    callerName, label, mpb->getExpectedDescWidth(), mpb->getExpectedDescHeight(),
                    (unsigned long)curNative.width, (unsigned long)curNative.height);
                return T3D_ERR_INVALID_PARAM;
            }
            if (boundTex != curNative)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "%s: %s bound attachment snapshot is stale (replaced by resize) !", callerName, label);
                return T3D_ERR_INVALID_PARAM;
            }
            return T3D_OK;
        };

        for (uint32_t i = 0; i < mImpl->currentColorCount && i < T3D_MAX_RENDER_TARGET; ++i)
        {
            TResult r = checkBoundPB(mImpl->currentColorPBs[i], mImpl->currentColors[i], "color attachment");
            if (T3D_FAILED(r))
            {
                return r;
            }
        }

        if (mImpl->currentDepthPB != nullptr)
        {
            TResult r = checkBoundPB(mImpl->currentDepthPB, mImpl->currentDepth, "depth-stencil attachment");
            if (T3D_FAILED(r))
            {
                return r;
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::resizeRenderTexture(RenderTexture *rt, uint32_t width, uint32_t height)
    {
        auto rejectResize = [this](TResult err) -> TResult {
            if (mImpl != nullptr)
            {
                mImpl->diagnostics.resizeRejectedCalls++;
            }
            return err;
        };

        if (mImpl == nullptr || mImpl->device == nil)
        {
            return rejectResize(T3D_ERR_INVALID_POINTER);
        }

        if (rt == nullptr || width == 0u || height == 0u)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "resizeRenderTexture: invalid render texture or size [%u x %u] !", width, height);
            return rejectResize(T3D_ERR_INVALID_PARAM);
        }

        PixelBuffer2D *pixelBuffer = static_cast<PixelBuffer2D *>(rt->getPixelBuffer());
        if (pixelBuffer == nullptr || pixelBuffer->getRHIResource() == nullptr
            || pixelBuffer->getRHIResource()->getResourceType() != RHIResource::ResourceType::kPixelBuffer2D)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "resizeRenderTexture: render texture [%s] has no valid PixelBuffer2D RHI resource !",
                rt->getName().c_str());
            return rejectResize(T3D_ERR_INVALID_POINTER);
        }

        // 调用方（RenderTexture::resize）须已将 Core 描述更新为新尺寸，此处严格校验，绝不改 Core 描述或递归调用 rt->resize
        const PixelBuffer2DDesc &desc = pixelBuffer->getDescriptor();
        if (desc.width != width || desc.height != height)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "resizeRenderTexture [%s]: descriptor [%u x %u] does not match requested size [%u x %u] !",
                rt->getName().c_str(), desc.width, desc.height, width, height);
            return rejectResize(T3D_ERR_INVALID_PARAM);
        }

        MetalPixelBuffer2D *metalBuffer = static_cast<MetalPixelBuffer2D *>(pixelBuffer->getRHIResource().get());
        void *oldNative = metalBuffer->getNativeObject();
        void *oldResolve = metalBuffer->getResolveNative();

        // 结束可能引用旧纹理的活跃编码器
        if (mImpl->encoder != nil)
        {
            endEncoder();
        }

        const uint64_t prevViewGen = metalBuffer->getViewCache().getResourceGeneration();
        const TResult buildRet = buildRenderTextureResources(
            pixelBuffer, metalBuffer, "resizeRenderTexture", true);
        if (T3D_FAILED(buildRet))
        {
            // 保留旧原生纹理，但 Core 描述已改变：显式标记描述与原生失配，拒绝后续误用旧纹理绘制
            metalBuffer->setDescNativeMismatch(true, desc.width, desc.height);
            invalidateResizedTextureReferences(metalBuffer, oldNative, oldResolve);
            if (buildRet == T3D_ERR_METAL_TEXTURE)
            {
                mImpl->diagnostics.resizeAllocationFailures++;
            }
            return rejectResize(buildRet);
        }

        if (metalBuffer->getViewCache().getResourceGeneration() != prevViewGen)
        {
            mImpl->diagnostics.resizeViewInvalidations++;
        }

        // 清理旧附件快照与各阶段待绑定 SRV 引用；若当前 RT 整组附件尺寸一致则立即重绑，混尺寸则保持失效等待整组完成
        invalidateResizedTextureReferences(metalBuffer, oldNative, oldResolve);
        if (mImpl->currentRT != nullptr)
        {
            refreshActiveRenderTargetAfterResize();
        }

        mImpl->diagnostics.resizeRenderTextureCalls++;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::resizeRenderTarget(RenderTarget *rt, uint32_t width, uint32_t height)
    {
        auto rejectResize = [this](TResult err) -> TResult {
            if (mImpl != nullptr)
            {
                mImpl->diagnostics.resizeRejectedCalls++;
            }
            return err;
        };

        if (mImpl == nullptr || mImpl->device == nil)
        {
            return rejectResize(T3D_ERR_INVALID_POINTER);
        }

        if (rt == nullptr || width == 0u || height == 0u)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "resizeRenderTarget: invalid render target or size [%u x %u] !", width, height);
            return rejectResize(T3D_ERR_INVALID_PARAM);
        }

        if (rt->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            RenderWindow *rw = rt->getRenderWindow().get();
            if (rw == nullptr || rw->getRHIRenderWindow() == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "resizeRenderTarget: window render target has no valid RHI render window !");
                return rejectResize(T3D_ERR_INVALID_POINTER);
            }
            MetalWindow *metalWin = dynamic_cast<MetalWindow *>(rw->getRHIRenderWindow());
            if (metalWin == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "resizeRenderTarget: window RHI resource is not a MetalWindow !");
                return rejectResize(T3D_ERR_INVALID_POINTER);
            }

            if (mImpl->encoder != nil)
            {
                endEncoder();
            }

            // 经 RenderWindow::resize 更新描述并转发 MetalWindow::resize（与窗口事件共用路径）
            TResult winRet = rw->resize(width, height);
            if (T3D_FAILED(winRet))
            {
                return rejectResize(winRet);
            }

            // 外挂深度须严格校验有效像素尺寸、格式与样本数；失配时明确失败，绝不暗换窗口内部深度
            if (rt->getDepthStencil() != nullptr)
            {
                RenderTexture *ds = rt->getDepthStencil().get();
                PixelBuffer2D *dsPB = static_cast<PixelBuffer2D *>(ds->getPixelBuffer());
                MetalPixelBuffer2D *dsMetal = GetMetalPB2D(ds);
                id<MTLTexture> dsTex = GetNativeTexture(ds);
                if (dsPB == nullptr || dsMetal == nullptr || dsTex == nil)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "resizeRenderTarget: window external depth-stencil has no valid native texture !");
                    if (mImpl->currentRT == rt)
                    {
                        mImpl->currentRTInvalidatedByResize = true;
                    }
                    return rejectResize(T3D_ERR_INVALID_POINTER);
                }
                if (dsMetal->isDescNativeMismatch() || !IsDepthPixelFormat(dsTex.pixelFormat))
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "resizeRenderTarget: window external depth-stencil is invalid or non-depth format !");
                    if (mImpl->currentRT == rt)
                    {
                        mImpl->currentRTInvalidatedByResize = true;
                    }
                    return rejectResize(T3D_ERR_INVALID_PARAM);
                }

                uint32_t dLevel = 0;
                uint32_t dSlice = 0;
                TResult dSubRet = ResolveSingleLayerAttachmentSubresource(
                    dsTex, rt->getDepthStencilSubresource(), "window external depth-stencil", dLevel, dSlice);
                if (T3D_FAILED(dSubRet))
                {
                    if (mImpl->currentRT == rt)
                    {
                        mImpl->currentRTInvalidatedByResize = true;
                    }
                    return rejectResize(dSubRet);
                }

                const uint32_t dw = TextureSubresource::getMipSize(static_cast<uint32_t>(dsTex.width), dLevel);
                const uint32_t dh = TextureSubresource::getMipSize(static_cast<uint32_t>(dsTex.height), dLevel);
                const uint32_t dsc = std::max<uint32_t>(1u, static_cast<uint32_t>(dsTex.sampleCount));
                // 注意：若在帧中途调用 resize，pendingMetrics 已更新而 activeMetrics 留待下帧切换；
                // 使用 MetalWindow 当前逻辑/物理换算校验外挂深度与新窗口物理尺寸一致
                const uint32_t expectedWinW = metalWin->getWidth();
                const uint32_t expectedWinH = metalWin->getHeight();
                const uint32_t expectedWinSamples = metalWin->getEffectiveSampleCount();
                if (dw != expectedWinW || dh != expectedWinH || dsc != expectedWinSamples)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "resizeRenderTarget: window external depth-stencil (%ux%u, samples=%u) mismatches window (%ux%u, samples=%u) !",
                        dw, dh, dsc, expectedWinW, expectedWinH, expectedWinSamples);
                    if (mImpl->currentRT == rt)
                    {
                        mImpl->currentRTInvalidatedByResize = true;
                    }
                    return rejectResize(T3D_ERR_INVALID_PARAM);
                }
            }

            if (mImpl->currentRT == rt)
            {
                refreshActiveRenderTargetAfterResize();
            }

            mImpl->diagnostics.resizeRenderTargetCalls++;
            return T3D_OK;
        }

        // E_RT_TEXTURE：预检附件、按底层像素缓冲去重，再依次通过 RenderTexture::resize 更新描述与原生资源
        const uint32_t numColors = rt->getNumOfRenderTextures();
        if (numColors > T3D_MAX_RENDER_TARGET)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "resizeRenderTarget: color attachment count %u exceeds max %u !",
                numColors, T3D_MAX_RENDER_TARGET);
            return rejectResize(T3D_ERR_OUT_OF_BOUND);
        }

        RenderTexture *depthTex = rt->getDepthStencil().get();
        if (numColors == 0u && depthTex == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "resizeRenderTarget: texture render target has no color or depth attachments !");
            return rejectResize(T3D_ERR_INVALID_PARAM);
        }

        std::vector<RenderTexture *> uniqueTextures;
        uniqueTextures.reserve(numColors + 1u);
        auto collectUnique = [&](RenderTexture *tex, const char *label) -> TResult {
            if (tex == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "resizeRenderTarget: %s is null !", label);
                return T3D_ERR_INVALID_POINTER;
            }
            PixelBuffer2D *pb = static_cast<PixelBuffer2D *>(tex->getPixelBuffer());
            if (pb == nullptr || pb->getRHIResource() == nullptr
                || pb->getRHIResource()->getResourceType() != RHIResource::ResourceType::kPixelBuffer2D)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "resizeRenderTarget: %s [%s] has no valid PixelBuffer2D RHI resource !",
                    label, tex->getName().c_str());
                return T3D_ERR_INVALID_POINTER;
            }
            for (RenderTexture *existing : uniqueTextures)
            {
                if (existing == tex || existing->getPixelBuffer() == pb)
                {
                    return T3D_OK;
                }
            }
            uniqueTextures.push_back(tex);
            return T3D_OK;
        };

        for (uint32_t i = 0; i < numColors; ++i)
        {
            TResult cRet = collectUnique(rt->getRenderTexture(i).get(), "color attachment");
            if (T3D_FAILED(cRet))
            {
                return rejectResize(cRet);
            }
        }
        if (depthTex != nullptr)
        {
            TResult dRet = collectUnique(depthTex, "depth-stencil attachment");
            if (T3D_FAILED(dRet))
            {
                return rejectResize(dRet);
            }
        }

        if (mImpl->encoder != nil)
        {
            endEncoder();
        }

        // 依次经 RenderTexture::resize(w, h) 更新 Core 描述并回调 resizeRenderTexture；
        // 若此前失败导致描述已是 (w, h) 但原生尺寸失配，则直接重试 resizeRenderTexture 避免同尺寸短路假成功
        for (RenderTexture *tex : uniqueTextures)
        {
            PixelBuffer2D *pb = static_cast<PixelBuffer2D *>(tex->getPixelBuffer());
            MetalPixelBuffer2D *mpb = static_cast<MetalPixelBuffer2D *>(pb->getRHIResource().get());
            TResult stepRet = T3D_OK;
            if (pb->getDescriptor().width == width && pb->getDescriptor().height == height
                && mpb->isDescNativeMismatch())
            {
                stepRet = resizeRenderTexture(tex, width, height);
            }
            else
            {
                stepRet = tex->resize(width, height);
            }
            if (T3D_FAILED(stepRet))
            {
                if (mImpl->currentRT == rt)
                {
                    mImpl->currentRTInvalidatedByResize = true;
                }
                return stepRet;
            }
        }

        // 整组重验：核对已选 mip、slice、各附件有效尺寸与样本数完全一致
        uint32_t refW = 0u;
        uint32_t refH = 0u;
        uint32_t refSamples = 0u;

        auto verifyAttachment = [&](RenderTexture *tex, const TextureSubresource &sub, const char *label) -> TResult {
            id<MTLTexture> mtlTex = GetNativeTexture(tex);
            MetalPixelBuffer2D *mpb = GetMetalPB2D(tex);
            if (mtlTex == nil || mpb == nullptr || mpb->isDescNativeMismatch())
            {
                return T3D_ERR_INVALID_PARAM;
            }
            uint32_t level = 0;
            uint32_t slice = 0;
            TResult sRet = ResolveSingleLayerAttachmentSubresource(mtlTex, sub, label, level, slice);
            if (T3D_FAILED(sRet))
            {
                return sRet;
            }
            const uint32_t tw = TextureSubresource::getMipSize(static_cast<uint32_t>(mtlTex.width), level);
            const uint32_t th = TextureSubresource::getMipSize(static_cast<uint32_t>(mtlTex.height), level);
            const uint32_t sc = std::max<uint32_t>(1u, static_cast<uint32_t>(mtlTex.sampleCount));
            if (tw == 0u || th == 0u)
            {
                return T3D_ERR_INVALID_PARAM;
            }
            if (refSamples == 0u)
            {
                refW = tw;
                refH = th;
                refSamples = sc;
            }
            else if (tw != refW || th != refH || sc != refSamples)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "resizeRenderTarget: post-resize %s effective size/samples (%ux%u, sc=%u) mismatches reference (%ux%u, sc=%u) !",
                    label, tw, th, sc, refW, refH, refSamples);
                return T3D_ERR_INVALID_PARAM;
            }
            return T3D_OK;
        };

        for (uint32_t i = 0; i < numColors; ++i)
        {
            TResult vRet = verifyAttachment(rt->getRenderTexture(i).get(), rt->getColorSubresource(i), "color attachment");
            if (T3D_FAILED(vRet))
            {
                if (mImpl->currentRT == rt)
                {
                    mImpl->currentRTInvalidatedByResize = true;
                }
                return rejectResize(vRet);
            }
        }
        if (depthTex != nullptr)
        {
            TResult vRet = verifyAttachment(depthTex, rt->getDepthStencilSubresource(), "depth-stencil attachment");
            if (T3D_FAILED(vRet))
            {
                if (mImpl->currentRT == rt)
                {
                    mImpl->currentRTInvalidatedByResize = true;
                }
                return rejectResize(vRet);
            }
        }

        if (mImpl->currentRT == rt)
        {
            refreshActiveRenderTargetAfterResize();
        }

        mImpl->diagnostics.resizeRenderTargetCalls++;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setRenderTarget(RenderTarget *renderTarget)
    {
        auto rejectAttach = [this](TResult err) -> TResult {
            if (mImpl != nullptr)
            {
                mImpl->diagnostics.rejectedAttachments++;
            }
            return err;
        };

        // 1. 先全量校验候选目标（含只读深度、单层子资源、所选级尺寸、样本数与写入别名），失败绝不修改旧绑定
        const uint32_t requestedReadOnly = (renderTarget != nullptr)
            ? renderTarget->getDepthStencilReadOnly()
            : kDepthStencilWritable;

        if ((requestedReadOnly & ~kReadOnlyDepthStencil) != 0)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "setRenderTarget: unknown depth-stencil read-only flags 0x%X !", requestedReadOnly);
            return rejectAttach(T3D_ERR_INVALID_PARAM);
        }

        if (requestedReadOnly != kDepthStencilWritable
            && mImpl != nullptr
            && mImpl->faultInject.forceDisableReadOnlyDepthStencil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "setRenderTarget: read-only depth stencil is disabled by fault injection !");
            return rejectAttach(T3D_ERR_INVALID_PARAM);
        }

        if (!mCapabilities.checkReadOnlyDepthStencil(LOG_TAG_METALRENDERER, "setRenderTarget", renderTarget))
        {
            return rejectAttach(T3D_ERR_INVALID_PARAM);
        }

        MetalWindowPtr nextWindow = mImpl->window;
        id<MTLTexture> nextColors[T3D_MAX_RENDER_TARGET] {nil};
        id<MTLTexture> nextResolves[T3D_MAX_RENDER_TARGET] {nil};
        MetalPixelBuffer2DPtr nextColorPBs[T3D_MAX_RENDER_TARGET];
        uint32_t nextColorLevels[T3D_MAX_RENDER_TARGET] {};
        uint32_t nextColorSlices[T3D_MAX_RENDER_TARGET] {};
        uint32_t nextColorCount = 0;
        id<MTLTexture> nextDepth = nil;
        MetalPixelBuffer2DPtr nextDepthPB;
        uint32_t nextDepthLevel = 0;
        uint32_t nextDepthSlice = 0;

        uint32_t refW = 0;
        uint32_t refH = 0;
        uint32_t refSamples = 0;

        if (renderTarget != nullptr)
        {
            if (renderTarget->getType() == RenderTarget::Type::E_RT_WINDOW)
            {
                if (renderTarget->getRenderWindow() == nullptr
                    || renderTarget->getRenderWindow()->getRHIRenderWindow() == nullptr)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "setRenderTarget: window render target has no valid RHI render window !");
                    return rejectAttach(T3D_ERR_INVALID_POINTER);
                }
                nextWindow = static_cast<MetalWindow *>(
                    renderTarget->getRenderWindow()->getRHIRenderWindow());
                id<CAMetalDrawable> drawable = (__bridge id<CAMetalDrawable>)nextWindow->getDrawable();
                if (drawable != nil && drawable.texture != nil)
                {
                    refW = static_cast<uint32_t>(drawable.texture.width);
                    refH = static_cast<uint32_t>(drawable.texture.height);
                }
                else
                {
                    refW = nextWindow->getWidth();
                    refH = nextWindow->getHeight();
                }
                refSamples = nextWindow->getEffectiveSampleCount();
            }
            else if (renderTarget->getNumOfRenderTextures() > 0)
            {
                if (renderTarget->getNumOfRenderTextures() > T3D_MAX_RENDER_TARGET)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "setRenderTarget: color attachment count %u exceeds max %u !",
                        renderTarget->getNumOfRenderTextures(), T3D_MAX_RENDER_TARGET);
                    return rejectAttach(T3D_ERR_OUT_OF_BOUND);
                }
                nextColorCount = renderTarget->getNumOfRenderTextures();
                for (uint32_t i = 0; i < nextColorCount; ++i)
                {
                    RenderTexture *color = renderTarget->getRenderTexture(i);
                    if (color == nullptr)
                    {
                        continue;
                    }
                    id<MTLTexture> tex = GetNativeTexture(color);
                    if (tex == nil)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "setRenderTarget: color attachment %u has no valid native MTLTexture !", i);
                        return rejectAttach(T3D_ERR_INVALID_POINTER);
                    }
                    PixelBuffer2D *colorPB2D = static_cast<PixelBuffer2D *>(color->getPixelBuffer());
                    MetalPixelBuffer2D *colorMetalPB = GetMetalPB2D(color);
                    if (colorPB2D == nullptr || colorMetalPB == nullptr
                        || colorMetalPB->isDescNativeMismatch()
                        || colorPB2D->getDescriptor().width != tex.width
                        || colorPB2D->getDescriptor().height != tex.height)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "setRenderTarget: color attachment %u descriptor (%ux%u) mismatches native MTLTexture (%lux%lu) !",
                            i,
                            colorPB2D != nullptr ? colorPB2D->getDescriptor().width : 0u,
                            colorPB2D != nullptr ? colorPB2D->getDescriptor().height : 0u,
                            (unsigned long)tex.width, (unsigned long)tex.height);
                        return rejectAttach(T3D_ERR_INVALID_PARAM);
                    }
                    if ((tex.usage & MTLTextureUsageRenderTarget) == 0 || IsDepthPixelFormat(tex.pixelFormat))
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "setRenderTarget: color attachment %u is not a renderable color texture (fmt=%lu, usage=%lu) !",
                            i, (unsigned long)tex.pixelFormat, (unsigned long)tex.usage);
                        return rejectAttach(T3D_ERR_INVALID_PARAM);
                    }

                    uint32_t level = 0;
                    uint32_t slice = 0;
                    char attachLabel[48];
                    snprintf(attachLabel, sizeof(attachLabel), "color attachment %u", i);
                    TResult subRet = ResolveSingleLayerAttachmentSubresource(
                        tex, renderTarget->getColorSubresource(i), attachLabel, level, slice);
                    if (T3D_FAILED(subRet))
                    {
                        return rejectAttach(subRet);
                    }

                    const uint32_t tw = TextureSubresource::getMipSize(static_cast<uint32_t>(tex.width), level);
                    const uint32_t th = TextureSubresource::getMipSize(static_cast<uint32_t>(tex.height), level);
                    const uint32_t sc = std::max<uint32_t>(1u, static_cast<uint32_t>(tex.sampleCount));
                    if (tw == 0 || th == 0)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "setRenderTarget: color attachment %u mip %u has zero dimension !", i, level);
                        return rejectAttach(T3D_ERR_INVALID_PARAM);
                    }

                    if (refSamples == 0)
                    {
                        refW = tw;
                        refH = th;
                        refSamples = sc;
                    }
                    else
                    {
                        if (tw != refW || th != refH)
                        {
                            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                                "setRenderTarget: color attachment %u mip %u size (%ux%u) mismatches reference (%ux%u) !",
                                i, level, tw, th, refW, refH);
                            return rejectAttach(T3D_ERR_INVALID_PARAM);
                        }
                        if (sc != refSamples)
                        {
                            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                                "setRenderTarget: color attachment %u sampleCount (%u) mismatches reference (%u) !",
                                i, sc, refSamples);
                            return rejectAttach(T3D_ERR_INVALID_PARAM);
                        }
                    }

                    id<MTLTexture> resolveTex = nil;
                    MetalPixelBuffer2D *pb = GetMetalPB2D(color);
                    if (pb != nullptr && pb->getResolveNative() != nullptr)
                    {
                        resolveTex = (__bridge id<MTLTexture>)pb->getResolveNative();
                        if (sc <= 1
                            || AreTexturesAliased(resolveTex, tex)
                            || level != 0 || slice != 0
                            || resolveTex.sampleCount != 1
                            || resolveTex.pixelFormat != tex.pixelFormat
                            || resolveTex.width != tex.width
                            || resolveTex.height != tex.height)
                        {
                            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                                "setRenderTarget: color attachment %u has incompatible MSAA resolve texture !", i);
                            return rejectAttach(T3D_ERR_INVALID_PARAM);
                        }
                    }

                    // 写入别名检查：禁止两个颜色槽写同一底层纹理的同一 (level, slice)，或与已有 Resolve 冲突
                    for (uint32_t prev = 0; prev < i; ++prev)
                    {
                        if (nextColors[prev] != nil
                            && AreTexturesAliased(nextColors[prev], tex)
                            && nextColorLevels[prev] == level
                            && nextColorSlices[prev] == slice)
                        {
                            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                                "setRenderTarget: color attachments %u and %u alias the same subresource (level=%u, slice=%u) !",
                                prev, i, level, slice);
                            return rejectAttach(T3D_ERR_INVALID_PARAM);
                        }
                        if (nextResolves[prev] != nil && AreTexturesAliased(nextResolves[prev], tex))
                        {
                            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                                "setRenderTarget: color attachment %u aliases color attachment %u resolve texture !",
                                i, prev);
                            return rejectAttach(T3D_ERR_INVALID_PARAM);
                        }
                        if (resolveTex != nil
                            && (AreTexturesAliased(resolveTex, nextColors[prev])
                                || (nextResolves[prev] != nil && AreTexturesAliased(resolveTex, nextResolves[prev]))))
                        {
                            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                                "setRenderTarget: color attachment %u resolve texture aliases color attachment %u !",
                                i, prev);
                            return rejectAttach(T3D_ERR_INVALID_PARAM);
                        }
                    }

                    nextColors[i] = tex;
                    nextResolves[i] = resolveTex;
                    nextColorPBs[i] = pb;
                    nextColorLevels[i] = level;
                    nextColorSlices[i] = slice;
                }
            }

            if (renderTarget->getDepthStencil() != nullptr)
            {
                nextDepth = GetNativeTexture(renderTarget->getDepthStencil());
                if (nextDepth == nil)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "setRenderTarget: depth-stencil attachment has no valid native MTLTexture !");
                    return rejectAttach(T3D_ERR_INVALID_POINTER);
                }
                PixelBuffer2D *depthPB2D = static_cast<PixelBuffer2D *>(renderTarget->getDepthStencil()->getPixelBuffer());
                MetalPixelBuffer2D *depthMetalPB = GetMetalPB2D(renderTarget->getDepthStencil().get());
                if (depthPB2D == nullptr || depthMetalPB == nullptr
                    || depthMetalPB->isDescNativeMismatch()
                    || depthPB2D->getDescriptor().width != nextDepth.width
                    || depthPB2D->getDescriptor().height != nextDepth.height)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "setRenderTarget: depth-stencil attachment descriptor (%ux%u) mismatches native MTLTexture (%lux%lu) !",
                        depthPB2D != nullptr ? depthPB2D->getDescriptor().width : 0u,
                        depthPB2D != nullptr ? depthPB2D->getDescriptor().height : 0u,
                        (unsigned long)nextDepth.width, (unsigned long)nextDepth.height);
                    return rejectAttach(T3D_ERR_INVALID_PARAM);
                }
                if ((nextDepth.usage & MTLTextureUsageRenderTarget) == 0 || !IsDepthPixelFormat(nextDepth.pixelFormat))
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "setRenderTarget: depth-stencil attachment is not a renderable depth texture (fmt=%lu, usage=%lu) !",
                        (unsigned long)nextDepth.pixelFormat, (unsigned long)nextDepth.usage);
                    return rejectAttach(T3D_ERR_INVALID_PARAM);
                }

                TResult dSubRet = ResolveSingleLayerAttachmentSubresource(
                    nextDepth, renderTarget->getDepthStencilSubresource(),
                    "depth-stencil attachment", nextDepthLevel, nextDepthSlice);
                if (T3D_FAILED(dSubRet))
                {
                    return rejectAttach(dSubRet);
                }

                const uint32_t dw = TextureSubresource::getMipSize(static_cast<uint32_t>(nextDepth.width), nextDepthLevel);
                const uint32_t dh = TextureSubresource::getMipSize(static_cast<uint32_t>(nextDepth.height), nextDepthLevel);
                const uint32_t dsc = std::max<uint32_t>(1u, static_cast<uint32_t>(nextDepth.sampleCount));
                if (dw == 0 || dh == 0)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "setRenderTarget: depth-stencil attachment mip %u has zero dimension !", nextDepthLevel);
                    return rejectAttach(T3D_ERR_INVALID_PARAM);
                }

                if (refSamples == 0)
                {
                    refW = dw;
                    refH = dh;
                    refSamples = dsc;
                }
                else
                {
                    if (dw != refW || dh != refH)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "setRenderTarget: depth-stencil attachment mip %u size (%ux%u) mismatches color attachments (%ux%u) !",
                            nextDepthLevel, dw, dh, refW, refH);
                        return rejectAttach(T3D_ERR_INVALID_PARAM);
                    }
                    if (dsc != refSamples)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "setRenderTarget: depth-stencil attachment sampleCount (%u) mismatches color attachments (%u) !",
                            dsc, refSamples);
                        return rejectAttach(T3D_ERR_INVALID_PARAM);
                    }
                }

                for (uint32_t i = 0; i < nextColorCount; ++i)
                {
                    if ((nextColors[i] != nil && AreTexturesAliased(nextColors[i], nextDepth))
                        || (nextResolves[i] != nil && AreTexturesAliased(nextResolves[i], nextDepth)))
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "setRenderTarget: depth-stencil attachment aliases color attachment %u !", i);
                        return rejectAttach(T3D_ERR_INVALID_PARAM);
                    }
                }

                nextDepthPB = GetMetalPB2D(renderTarget->getDepthStencil().get());
            }

            if (requestedReadOnly != kDepthStencilWritable)
            {
                if (nextDepth == nil)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "setRenderTarget: read-only depth-stencil flags 0x%X require an attached depth-stencil render texture !",
                        requestedReadOnly);
                    return rejectAttach(T3D_ERR_INVALID_PARAM);
                }
                if ((requestedReadOnly & kReadOnlyStencil) != 0 && !HasStencil(nextDepth.pixelFormat))
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "setRenderTarget: kReadOnlyStencil requested on depth-only format (mtlFormat=%lu) without stencil !",
                        (unsigned long)nextDepth.pixelFormat);
                    return rejectAttach(T3D_ERR_INVALID_PARAM);
                }
            }

            if (refSamples > 1 && ![mImpl->device supportsTextureSampleCount:refSamples])
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "setRenderTarget: device does not support attachment sampleCount (%u) !", refSamples);
                return rejectAttach(T3D_ERR_INVALID_PARAM);
            }
        }

        // 2. 在替换旧 RT、附件或窗口之前完成旧 encoder 与 pending 清屏
        endEncoder();
        TResult flushRet = flushPendingClears();
        if (T3D_FAILED(flushRet))
        {
            // 失败时不切到新目标、不带走旧标志，中止无法继续的帧并归还资源
            abortCurrentFrame();
            return flushRet;
        }

        // 3. 切换到新目标（含附件 level / slice 选择与只读位快照；同一 RT 改位后也会重绑）
        mImpl->currentRT = renderTarget;
        mImpl->currentRTInvalidatedByResize = false;
        mImpl->window = nextWindow;
        for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
        {
            mImpl->currentColors[i] = nextColors[i];
            mImpl->currentResolves[i] = nextResolves[i];
            mImpl->currentColorPBs[i] = nextColorPBs[i];
            mImpl->currentColorLevels[i] = nextColorLevels[i];
            mImpl->currentColorSlices[i] = nextColorSlices[i];
            mImpl->activeColorResolvesInPass[i] = false;
            mImpl->colorFormats[i] = MTLPixelFormatInvalid;
        }
        mImpl->currentColorCount = nextColorCount;
        mImpl->currentDepth = nextDepth;
        mImpl->currentDepthPB = nextDepthPB;
        mImpl->currentDepthLevel = nextDepthLevel;
        mImpl->currentDepthSlice = nextDepthSlice;
        mImpl->currentDepthStencilReadOnly = (nextDepth != nil) ? requestedReadOnly : kDepthStencilWritable;
        mImpl->encoderDSSValid = false;
        mImpl->activeColorAttachmentCount = 0;
        mImpl->depthFormat = MTLPixelFormatInvalid;
        mImpl->stencilFormat = MTLPixelFormatInvalid;
        mImpl->activeSampleCount = 1;
        mImpl->activeTargetWidth = 0;
        mImpl->activeTargetHeight = 0;

        updateScissorState();
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::resetRenderTarget()
    {
        endEncoder();
        TResult flushRet = flushPendingClears();
        if (T3D_FAILED(flushRet))
        {
            abortCurrentFrame();
            return flushRet;
        }

        mImpl->currentRT = nullptr;
        mImpl->currentRTInvalidatedByResize = false;
        for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
        {
            mImpl->currentColors[i] = nil;
            mImpl->currentResolves[i] = nil;
            mImpl->currentColorPBs[i] = nullptr;
            mImpl->currentColorLevels[i] = 0;
            mImpl->currentColorSlices[i] = 0;
            mImpl->activeColorResolvesInPass[i] = false;
            mImpl->colorFormats[i] = MTLPixelFormatInvalid;
        }
        mImpl->currentColorCount = 0;
        mImpl->currentDepth = nil;
        mImpl->currentDepthPB = nullptr;
        mImpl->currentDepthLevel = 0;
        mImpl->currentDepthSlice = 0;
        mImpl->currentDepthStencilReadOnly = kDepthStencilWritable;
        mImpl->encoderDSSValid = false;
        mImpl->activeColorAttachmentCount = 0;
        mImpl->depthFormat = MTLPixelFormatInvalid;
        mImpl->stencilFormat = MTLPixelFormatInvalid;
        mImpl->activeSampleCount = 1;
        mImpl->activeTargetWidth = 0;
        mImpl->activeTargetHeight = 0;

        updateScissorState();
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setViewport(const Viewport &viewport)
    {
        mImpl->viewport = viewport;
        if (mImpl->encoder != nil)
        {
            return applyEncoderState();
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setScissorRect(int32_t x, int32_t y, uint32_t width, uint32_t height)
    {
        mImpl->scissorX = x;
        mImpl->scissorY = y;
        mImpl->scissorWidth = width;
        mImpl->scissorHeight = height;
        mImpl->hasScissor = true;
        updateScissorState();
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::clearColor(const ColorRGBA &color)
    {
        if (mImpl->currentRT == nullptr)
        {
            return T3D_OK;
        }
        TResult consistRet = validateCurrentRenderTargetConsistency("clearColor");
        if (T3D_FAILED(consistRet))
        {
            return consistRet;
        }
        if (mImpl->isCurrentReadOnlyMaskDesynced())
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "clearColor: bound RenderTarget depth-stencil read-only flags changed without rebinding via setRenderTarget !");
            return T3D_ERR_INVALID_PARAM;
        }

        const uint32_t count = std::min<uint32_t>(
            RHICapabilities::getColorOutputCount(mImpl->currentRT), T3D_MAX_RENDER_TARGET);
        if (count == 0)
        {
            return T3D_OK;
        }

        // 先全量校验附件有效性，避免部分修改或错误排队
        for (uint32_t i = 0; i < count; ++i)
        {
            const TResult checkRet = RHICapabilities::checkClearColorAttachment(
                LOG_TAG_METALRENDERER, "clearColor", mImpl->currentRT, i);
            if (T3D_FAILED(checkRet))
            {
                return checkRet;
            }
        }

        endEncoder();
        const MTLClearColor mtlColor = MTLClearColorMake(color.red(), color.green(), color.blue(), color.alpha());
        for (uint32_t i = 0; i < count; ++i)
        {
            mImpl->clearColors[i] = mtlColor;
            mImpl->pendingColorClears[i] = true;
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::clearColor(uint32_t attachmentIndex, const ColorRGBA &color)
    {
        if (mImpl->currentRT == nullptr)
        {
            return T3D_OK;
        }
        TResult consistRet = validateCurrentRenderTargetConsistency("clearColor");
        if (T3D_FAILED(consistRet))
        {
            return consistRet;
        }
        if (mImpl->isCurrentReadOnlyMaskDesynced())
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "clearColor: bound RenderTarget depth-stencil read-only flags changed without rebinding via setRenderTarget !");
            return T3D_ERR_INVALID_PARAM;
        }

        const TResult checkRet = RHICapabilities::checkClearColorAttachment(
            LOG_TAG_METALRENDERER, "clearColor", mImpl->currentRT, attachmentIndex);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        endEncoder();
        mImpl->clearColors[attachmentIndex] = MTLClearColorMake(color.red(), color.green(), color.blue(), color.alpha());
        mImpl->pendingColorClears[attachmentIndex] = true;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::clearColor(const ColorArray &colors)
    {
        if (mImpl->currentRT == nullptr || colors.empty())
        {
            return T3D_OK;
        }
        TResult consistRet = validateCurrentRenderTargetConsistency("clearColor");
        if (T3D_FAILED(consistRet))
        {
            return consistRet;
        }
        if (mImpl->isCurrentReadOnlyMaskDesynced())
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "clearColor: bound RenderTarget depth-stencil read-only flags changed without rebinding via setRenderTarget !");
            return T3D_ERR_INVALID_PARAM;
        }

        const uint32_t colorCount = static_cast<uint32_t>(colors.size());
        const TResult checkRet = RHICapabilities::checkClearColorArray(
            LOG_TAG_METALRENDERER, "clearColor", mImpl->currentRT, colorCount);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        for (uint32_t i = 0; i < colorCount; ++i)
        {
            const TResult attachRet = RHICapabilities::checkClearColorAttachment(
                LOG_TAG_METALRENDERER, "clearColor", mImpl->currentRT, i);
            if (T3D_FAILED(attachRet))
            {
                return attachRet;
            }
        }

        endEncoder();
        for (uint32_t i = 0; i < colorCount; ++i)
        {
            mImpl->clearColors[i] = MTLClearColorMake(colors[i].red(), colors[i].green(), colors[i].blue(), colors[i].alpha());
            mImpl->pendingColorClears[i] = true;
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    static TResult validateDepthStencilTargetForClear(const RenderTarget *rt, const MetalWindowPtr &window,
        const char *funcName, bool &outHasDepth, bool &outHasStencil)
    {
        outHasDepth = false;
        outHasStencil = false;
        if (rt == nullptr)
        {
            return T3D_OK;
        }

        if (rt->getDepthStencil() != nullptr)
        {
            id<MTLTexture> dsTex = GetNativeTexture(rt->getDepthStencil().get());
            if (dsTex == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "%s: depth-stencil attachment has no valid native MTLTexture !", funcName);
                return T3D_ERR_INVALID_POINTER;
            }
            outHasDepth = true;
            outHasStencil = HasStencil(dsTex.pixelFormat);
            return T3D_OK;
        }

        if (rt->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            if (window == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "%s: window render target has no valid MetalWindow !", funcName);
                return T3D_ERR_INVALID_POINTER;
            }
            // 窗口默认隐式创建 Depth32Float_Stencil8
            outHasDepth = true;
            outHasStencil = true;
        }
        return T3D_OK;
    }

    TResult MetalContext::clearDepth(Real depth)
    {
        if (mImpl->currentRT == nullptr)
        {
            return T3D_OK;
        }
        TResult consistRet = validateCurrentRenderTargetConsistency("clearDepth");
        if (T3D_FAILED(consistRet))
        {
            return consistRet;
        }
        if (mImpl->isCurrentReadOnlyMaskDesynced())
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "clearDepth: bound RenderTarget depth-stencil read-only flags changed without rebinding via setRenderTarget !");
            return T3D_ERR_INVALID_PARAM;
        }

        const uint32_t parts = RHICapabilities::filterDepthStencilClear(
            LOG_TAG_METALRENDERER, "clearDepth", mImpl->currentRT, kReadOnlyDepth);
        if ((parts & kReadOnlyDepth) == 0)
        {
            mImpl->diagnostics.skippedReadOnlyDepthClears++;
            return T3D_OK;
        }

        bool hasDepth = false;
        bool hasStencil = false;
        const TResult valRet = validateDepthStencilTargetForClear(
            mImpl->currentRT, mImpl->window, "clearDepth", hasDepth, hasStencil);
        if (T3D_FAILED(valRet))
        {
            return valRet;
        }
        if (!hasDepth)
        {
            return T3D_OK;
        }

        endEncoder();
        mImpl->clearDepth = depth;
        mImpl->pendingDepthClear = true;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::clearDepthStencil(Real depth, uint32_t stencil)
    {
        if (mImpl->currentRT == nullptr)
        {
            return T3D_OK;
        }
        TResult consistRet = validateCurrentRenderTargetConsistency("clearDepthStencil");
        if (T3D_FAILED(consistRet))
        {
            return consistRet;
        }
        if (mImpl->isCurrentReadOnlyMaskDesynced())
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "clearDepthStencil: bound RenderTarget depth-stencil read-only flags changed without rebinding via setRenderTarget !");
            return T3D_ERR_INVALID_PARAM;
        }

        const uint32_t parts = RHICapabilities::filterDepthStencilClear(
            LOG_TAG_METALRENDERER, "clearDepthStencil", mImpl->currentRT, kReadOnlyDepthStencil);
        if ((parts & kReadOnlyDepth) == 0)
        {
            mImpl->diagnostics.skippedReadOnlyDepthClears++;
        }
        if ((parts & kReadOnlyStencil) == 0)
        {
            mImpl->diagnostics.skippedReadOnlyStencilClears++;
        }
        if (parts == 0)
        {
            return T3D_OK;
        }

        bool hasDepth = false;
        bool hasStencil = false;
        const TResult valRet = validateDepthStencilTargetForClear(
            mImpl->currentRT, mImpl->window, "clearDepthStencil", hasDepth, hasStencil);
        if (T3D_FAILED(valRet))
        {
            return valRet;
        }

        const bool wantDepth = ((parts & kReadOnlyDepth) != 0) && hasDepth;
        const bool wantStencil = ((parts & kReadOnlyStencil) != 0) && hasStencil;
        if (!wantDepth && !wantStencil)
        {
            return T3D_OK;
        }

        endEncoder();
        if (wantDepth)
        {
            mImpl->clearDepth = depth;
            mImpl->pendingDepthClear = true;
        }
        if (wantStencil)
        {
            mImpl->clearStencil = stencil;
            mImpl->pendingStencilClear = true;
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::clearStencil(uint32_t stencil)
    {
        if (mImpl->currentRT == nullptr)
        {
            return T3D_OK;
        }
        TResult consistRet = validateCurrentRenderTargetConsistency("clearStencil");
        if (T3D_FAILED(consistRet))
        {
            return consistRet;
        }
        if (mImpl->isCurrentReadOnlyMaskDesynced())
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "clearStencil: bound RenderTarget depth-stencil read-only flags changed without rebinding via setRenderTarget !");
            return T3D_ERR_INVALID_PARAM;
        }

        const uint32_t parts = RHICapabilities::filterDepthStencilClear(
            LOG_TAG_METALRENDERER, "clearStencil", mImpl->currentRT, kReadOnlyStencil);
        if ((parts & kReadOnlyStencil) == 0)
        {
            mImpl->diagnostics.skippedReadOnlyStencilClears++;
            return T3D_OK;
        }

        bool hasDepth = false;
        bool hasStencil = false;
        const TResult valRet = validateDepthStencilTargetForClear(
            mImpl->currentRT, mImpl->window, "clearStencil", hasDepth, hasStencil);
        if (T3D_FAILED(valRet))
        {
            return valRet;
        }
        if (!hasStencil)
        {
            return T3D_OK;
        }

        endEncoder();
        mImpl->clearStencil = stencil;
        mImpl->pendingStencilClear = true;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIBlendStatePtr MetalContext::createBlendState(BlendState *state)
    {
        if (state != nullptr
            && !mCapabilities.checkBlendDesc(LOG_TAG_METALRENDERER, "createBlendState", state->getStateDesc()))
        {
            return nullptr;
        }

        MetalBlendStatePtr metalState = MetalBlendState::create();
        if (state != nullptr)
        {
            metalState->setDesc(state->getStateDesc());
        }
        return metalState;
    }

    //--------------------------------------------------------------------------

    RHIDepthStencilStatePtr MetalContext::createDepthStencilState(DepthStencilState *state)
    {
        if (state == nullptr || mImpl == nullptr || mImpl->device == nil)
        {
            return nullptr;
        }

        const DepthStencilDesc &desc = state->getStateDesc();
        MTLDepthStencilDescriptor *dss = BuildMTLDepthStencilDescriptor(desc, kDepthStencilWritable);

        id<MTLDepthStencilState> native = nil;
        if (!ConsumeFault(mImpl->faultInject.failDepthStencilStateCreation))
        {
            native = [mImpl->device newDepthStencilStateWithDescriptor:dss];
        }
        if (native == nil)
        {
            mImpl->diagnostics.dssVariantCreationFailures++;
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Failed to create MTLDepthStencilState !");
            return nullptr;
        }

        MetalDepthStencilStatePtr metalState = MetalDepthStencilState::create();
        metalState->setDesc(desc);
        metalState->setDeviceTag((__bridge const void *)mImpl->device);
        metalState->setNativeObject((__bridge void *)native);
        metalState->setStencilRef(desc.StencilRef);
        return metalState;
    }

    //--------------------------------------------------------------------------

    RHIRasterizerStatePtr MetalContext::createRasterizerState(RasterizerState *state)
    {
        if (mImpl == nullptr || mImpl->device == nil)
        {
            return nullptr;
        }
        if (state != nullptr)
        {
            const RasterizerDesc &desc = state->getStateDesc();
            if (!desc.DepthClipEnable)
            {
                const bool clampSupported = SupportsDepthClipClamp(mImpl->device)
                    && !ConsumeFault(mImpl->faultInject.forceUnsupportedDepthClamp);
                if (!clampSupported)
                {
                    mImpl->diagnostics.rejectedRasterStates++;
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "createRasterizerState : DepthClipEnable=false (MTLDepthClipModeClamp) is not supported on this OS/device !");
                    return nullptr;
                }
            }
        }
        MetalRasterizerStatePtr metalState = MetalRasterizerState::create();
        if (state != nullptr)
        {
            metalState->setDesc(state->getStateDesc());
        }
        return metalState;
    }

    //--------------------------------------------------------------------------

    RHISamplerStatePtr MetalContext::createSamplerState(SamplerState *state)
    {
        auto rejectSampler = [this]() -> RHISamplerStatePtr {
            if (mImpl != nullptr)
            {
                mImpl->diagnostics.rejectedSamplers++;
            }
            return nullptr;
        };

        if (state == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "createSamplerState : sampler state is null !");
            return rejectSampler();
        }

        const SamplerDesc &desc = state->getStateDesc();
        if (!mCapabilities.checkSamplerDesc(LOG_TAG_METALRENDERER, "createSamplerState", desc))
        {
            return rejectSampler();
        }

        if (mImpl == nullptr || mImpl->device == nil)
        {
            return rejectSampler();
        }

        const bool usesBorder = (desc.AddressU == TextureAddressMode::kBorder)
            || (desc.AddressV == TextureAddressMode::kBorder)
            || (desc.AddressW == TextureAddressMode::kBorder);

        if (usesBorder)
        {
            const bool borderSupported = MetalSupportsSamplerBorderColor(mImpl->device)
                && !ConsumeFault(mImpl->faultInject.forceUnsupportedBorderColor);
            if (!borderSupported)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "createSamplerState : TextureAddressMode::kBorder (ClampToBorderColor) is not supported on this OS/device !");
                return rejectSampler();
            }
        }

        MTLSamplerAddressMode addrU = MTLSamplerAddressModeRepeat;
        MTLSamplerAddressMode addrV = MTLSamplerAddressModeRepeat;
        MTLSamplerAddressMode addrW = MTLSamplerAddressModeRepeat;
        if (!MetalTryMapAddress(desc.AddressU, mImpl->device, addrU)
            || !MetalTryMapAddress(desc.AddressV, mImpl->device, addrV)
            || !MetalTryMapAddress(desc.AddressW, mImpl->device, addrW))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createSamplerState : unsupported texture address mode (U=%u, V=%u, W=%u) !",
                static_cast<uint32_t>(desc.AddressU),
                static_cast<uint32_t>(desc.AddressV),
                static_cast<uint32_t>(desc.AddressW));
            return rejectSampler();
        }

        MTLSamplerBorderColor borderColor = MTLSamplerBorderColorTransparentBlack;
        if (usesBorder)
        {
            if (!MetalTryMapBorderColor(desc.BorderColor, borderColor))
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "createSamplerState : unsupported border color (%.4f, %.4f, %.4f, %.4f); Metal only supports exact (0,0,0,0), (0,0,0,1), and (1,1,1,1) !",
                    static_cast<double>(desc.BorderColor.red()),
                    static_cast<double>(desc.BorderColor.green()),
                    static_cast<double>(desc.BorderColor.blue()),
                    static_cast<double>(desc.BorderColor.alpha()));
                return rejectSampler();
            }
        }

        MTLSamplerDescriptor *sd = [[MTLSamplerDescriptor alloc] init];
        sd.minFilter = MetalMapFilter(desc.MinFilter);
        sd.magFilter = MetalMapFilter(desc.MagFilter);
        sd.mipFilter = MetalMapMipFilter(desc.MipFilter);
        sd.sAddressMode = addrU;
        sd.tAddressMode = addrV;
        sd.rAddressMode = addrW;
        if (usesBorder)
        {
            if (@available(macOS 10.12, iOS 14.0, *))
            {
                sd.borderColor = borderColor;
            }
        }
        sd.lodMinClamp = desc.MinLOD;
        sd.lodMaxClamp = desc.MaxLOD;
        sd.maxAnisotropy = std::max(1u, desc.MaxAnisotropy);
        sd.compareFunction = desc.IsComparison ? MetalMapCompare(desc.CompareFunc) : MTLCompareFunctionNever;

        id<MTLSamplerState> native = nil;
        if (!ConsumeFault(mImpl->faultInject.failSamplerCreation))
        {
            native = [mImpl->device newSamplerStateWithDescriptor:sd];
        }
        if (native == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "createSamplerState : failed to create native MTLSamplerState !");
            return rejectSampler();
        }

        MetalSamplerStatePtr metalState = MetalSamplerState::create();
        metalState->setNativeObject((__bridge void *)native);
        mImpl->diagnostics.samplerCreations++;
        return metalState;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setBlendState(BlendState *state)
    {
        mImpl->blendState = (state != nullptr)
            ? smart_pointer_cast<MetalBlendState>(state->getRHIResource())
            : nullptr;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setBlendConstant(const ColorRGBA &color)
    {
        mImpl->blendConstant[0] = color.red();
        mImpl->blendConstant[1] = color.green();
        mImpl->blendConstant[2] = color.blue();
        mImpl->blendConstant[3] = color.alpha();
        if (mImpl->encoder != nil)
        {
            [mImpl->encoder setBlendColorRed:color.red() green:color.green() blue:color.blue() alpha:color.alpha()];
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setDepthStencilState(DepthStencilState *state)
    {
        if (state == nullptr)
        {
            mImpl->depthState = nullptr;
            mImpl->depthStateBoundInvalid = false;
        }
        else
        {
            MetalDepthStencilStatePtr metalState = smart_pointer_cast<MetalDepthStencilState>(state->getRHIResource());
            if (metalState == nullptr || metalState->getNativeObject() == nullptr)
            {
                mImpl->depthState = nullptr;
                mImpl->depthStateBoundInvalid = true;
                mImpl->encoderDSSValid = false;
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "setDepthStencilState: depth-stencil state has no valid RHI resource !");
                return T3D_ERR_INVALID_PARAM;
            }
            mImpl->depthState = metalState;
            mImpl->depthStateBoundInvalid = false;
        }

        if (mImpl->encoder != nil)
        {
            mImpl->encoderDSSValid = false;
            TResult ret = applyEncoderState();
            if (T3D_FAILED(ret))
            {
                mImpl->depthStateBoundInvalid = true;
                return ret;
            }
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setRasterizerState(RasterizerState *state)
    {
        if (state != nullptr)
        {
            MetalRasterizerStatePtr metalState = smart_pointer_cast<MetalRasterizerState>(state->getRHIResource());
            if (metalState == nullptr)
            {
                mImpl->diagnostics.rejectedRasterStates++;
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "setRasterizerState : rasterizer state has no valid RHI resource !");
                return T3D_ERR_INVALID_PARAM;
            }
            if (!metalState->getDesc().DepthClipEnable)
            {
                const bool clampSupported = SupportsDepthClipClamp(mImpl->device)
                    && !ConsumeFault(mImpl->faultInject.forceUnsupportedDepthClamp);
                if (!clampSupported)
                {
                    mImpl->diagnostics.rejectedRasterStates++;
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "setRasterizerState : DepthClipEnable=false (MTLDepthClipModeClamp) is not supported on this OS/device !");
                    return T3D_ERR_NOT_IMPLEMENT;
                }
            }
            mImpl->rasterState = metalState;
        }
        else
        {
            mImpl->rasterState = nullptr;
        }
        if (mImpl->encoder != nil)
        {
            applyEncoderState();
        }
        else
        {
            updateScissorState();
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIVertexDeclarationPtr MetalContext::createVertexDeclaration(VertexDeclaration *decl)
    {
        MetalVertexDeclarationPtr metalDecl = MetalVertexDeclaration::create();
        if (decl != nullptr)
        {
            metalDecl->setAttributes(decl->getAttributes());
        }
        return metalDecl;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setVertexDeclaration(VertexDeclaration *decl)
    {
        mImpl->vertexDecl = (decl != nullptr)
            ? smart_pointer_cast<MetalVertexDeclaration>(decl->getRHIResource())
            : nullptr;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIVertexBufferPtr MetalContext::createVertexBuffer(VertexBuffer *buffer)
    {
        if (buffer == nullptr)
        {
            return nullptr;
        }

        const size_t bufSize = buffer->getBufferSize();
        id<MTLBuffer> native = mImpl->createMTLBuffer(bufSize, buffer->getBuffer().Data);
        if (native == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Failed to create MTLBuffer for vertex buffer !");
            return nullptr;
        }
        MetalVertexBufferPtr metalBuffer = MetalVertexBuffer::create();
        metalBuffer->setLogicalSize(bufSize);
        metalBuffer->setNativeObject((__bridge void *)native);
        return metalBuffer;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setVertexBuffers(uint32_t startSlot, const VertexBuffers &buffers,
        const VertexStrides &strides, const VertexOffsets &offsets)
    {
        if (startSlot > kMetalMaxVertexBufferSlots || buffers.size() > kMetalMaxVertexBufferSlots - startSlot)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "setVertexBuffers: slot range [%u, %zu) exceeds max vertex buffer slots (%u) !",
                startSlot, static_cast<size_t>(startSlot) + buffers.size(), kMetalMaxVertexBufferSlots);
            return T3D_ERR_OUT_OF_BOUND;
        }

        // 先全量校验，避免部分槽位修改
        for (size_t i = 0; i < buffers.size(); ++i)
        {
            if (buffers[i] == nullptr)
            {
                continue;
            }
            MetalVertexBufferPtr vb = smart_pointer_cast<MetalVertexBuffer>(buffers[i]->getRHIResource());
            if (vb == nullptr || vb->getNativeObject() == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "setVertexBuffers: buffer at slot %u has no valid native MTLBuffer !",
                    startSlot + static_cast<uint32_t>(i));
                return T3D_ERR_INVALID_POINTER;
            }
        }

        for (size_t i = 0; i < buffers.size(); ++i)
        {
            const uint32_t slot = startSlot + static_cast<uint32_t>(i);
            if (buffers[i] == nullptr)
            {
                mImpl->vb[slot] = VBSlot{};
            }
            else
            {
                MetalVertexBufferPtr vb = smart_pointer_cast<MetalVertexBuffer>(buffers[i]->getRHIResource());
                mImpl->vb[slot].resource = vb;
                mImpl->vb[slot].stride = (i < strides.size()) ? strides[i] : 0;
                mImpl->vb[slot].offset = (i < offsets.size()) ? offsets[i] : 0;
            }
            mImpl->vbDirtyMask |= (1u << slot);
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIIndexBufferPtr MetalContext::createIndexBuffer(IndexBuffer *buffer)
    {
        if (buffer == nullptr)
        {
            return nullptr;
        }

        const size_t bufSize = buffer->getBufferSize();
        id<MTLBuffer> native = mImpl->createMTLBuffer(bufSize, buffer->getBuffer().Data);
        if (native == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Failed to create MTLBuffer for index buffer !");
            return nullptr;
        }
        MetalIndexBufferPtr metalBuffer = MetalIndexBuffer::create();
        metalBuffer->setLogicalSize(bufSize);
        metalBuffer->setNativeObject((__bridge void *)native);
        metalBuffer->setIndexType(buffer->getIndexType());
        return metalBuffer;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setIndexBuffer(IndexBuffer *buffer)
    {
        mImpl->ib = (buffer != nullptr)
            ? smart_pointer_cast<MetalIndexBuffer>(buffer->getRHIResource())
            : nullptr;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIConstantBufferPtr MetalContext::createConstantBuffer(ConstantBuffer *buffer)
    {
        if (buffer == nullptr)
        {
            return nullptr;
        }

        const size_t bufSize = buffer->getBufferSize();
        id<MTLBuffer> native = mImpl->createMTLBuffer(bufSize, buffer->getBuffer().Data);
        if (native == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Failed to create MTLBuffer for constant buffer !");
            return nullptr;
        }
        MetalConstantBufferPtr metalBuffer = MetalConstantBuffer::create();
        metalBuffer->setLogicalSize(bufSize);
        metalBuffer->setNativeObject((__bridge void *)native);
        return metalBuffer;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::uploadTextureSubresources(void *nativeTexture, const Buffer &buffer,
        PixelFormat format, uint32_t width, uint32_t height, uint32_t depth,
        uint32_t mipLevels, uint32_t totalSlices, const char *funcName)
    {
        if (mImpl == nullptr || mImpl->device == nil || mImpl->queue == nil || nativeTexture == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        id<MTLTexture> tex = (__bridge id<MTLTexture>)nativeTexture;
        const char *texTypeName = GetMTLTextureTypeName(tex.textureType);
        const char *fmtName = PixelFormatUtil::getName(format);

        // 指针与长度矛盾一律拒绝
        if ((buffer.Data == nullptr && buffer.DataSize != 0)
            || (buffer.Data != nullptr && buffer.DataSize == 0))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "%s: inconsistent initial buffer (Data=%p, DataSize=%zu) for %s %ux%ux%u fmt=%s mips=%u slices=%u !",
                funcName, buffer.Data, buffer.DataSize, texTypeName, width, height, depth, fmtName, mipLevels, totalSlices);
            return T3D_ERR_INVALID_PARAM;
        }

        // 合法无初值请求直接跳过
        if (buffer.Data == nullptr && buffer.DataSize == 0)
        {
            return T3D_OK;
        }

        // D24S8 映射到 Depth32Float_Stencil8，联合深度模板格式字节布局不一致，禁止直接上传初值
        if (format == PixelFormat::E_PF_D24_UNORM_S8_UINT
            || format == PixelFormat::E_PF_D32_FLOAT_S8X24_UINT
            || HasStencil(tex.pixelFormat))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "%s: initial data upload is not supported for depth-stencil format [%s] (%s %ux%ux%u, nativeFmt=%lu) !",
                funcName, fmtName, texTypeName, width, height, depth, (unsigned long)tex.pixelFormat);
            return T3D_ERR_INVALID_PARAM;
        }

        const uint32_t bytesPerBlock = PixelFormatUtil::getBytesPerBlock(format);
        if (bytesPerBlock == 0 || mipLevels == 0 || totalSlices == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "%s: invalid format/layout for upload (%s %ux%ux%u fmt=%s bpb=%u mips=%u slices=%u) !",
                funcName, texTypeName, width, height, depth, fmtName, bytesPerBlock, mipLevels, totalSlices);
            return T3D_ERR_INVALID_PARAM;
        }

        if (mipLevels > static_cast<uint32_t>(tex.mipmapLevelCount)
            || totalSlices > GetTextureTotalSlices(tex))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "%s: subresource count exceeds native bounds (%s %ux%ux%u fmt=%s mips=%u/%lu slices=%u/%u) !",
                funcName, texTypeName, width, height, depth, fmtName,
                mipLevels, (unsigned long)tex.mipmapLevelCount, totalSlices, GetTextureTotalSlices(tex));
            return T3D_ERR_OUT_OF_BOUND;
        }

        const bool is1D = (tex.textureType == MTLTextureType1D || tex.textureType == MTLTextureType1DArray);
        const bool is3D = (tex.textureType == MTLTextureType3D);
        const bool isCpuWritable = (tex.storageMode == MTLStorageModeShared || tex.storageMode == MTLStorageModeManaged);

        struct SubresourcePlan
        {
            uint32_t slice {0};
            uint32_t level {0};
            uint32_t mipW {1};
            uint32_t mipH {1};
            uint32_t mipD {1};
            uint32_t rowCount {1};
            size_t   srcOffset {0};
            size_t   tightRowPitch {0};
            size_t   tightSliceBytes {0};
            size_t   levelBytes {0};
            size_t   stagingOffset {0};
            size_t   stagingRowPitch {0};
            size_t   stagingSliceBytes {0};
            size_t   blitBytesPerRow {0};
            size_t   blitBytesPerImage {0};
        };

        size_t totalSubresources = 0;
        if (!SafeMulSize(static_cast<size_t>(totalSlices), static_cast<size_t>(mipLevels), totalSubresources))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "%s: subresource count overflow (%s %ux%ux%u fmt=%s mips=%u slices=%u) !",
                funcName, texTypeName, width, height, depth, fmtName, mipLevels, totalSlices);
            return T3D_ERR_INVALID_PARAM;
        }

        std::vector<SubresourcePlan> plans;
        plans.reserve(totalSubresources);

        // 1. 先完整验证全部子资源偏移、步长与乘加溢出，参照 D3D11 buildSubresourceData（先层/面，再 mip，再体积内 z）
        const size_t offsetAlign = std::max<size_t>(static_cast<size_t>(bytesPerBlock), 16u);
        const size_t rowAlign = std::max<size_t>(static_cast<size_t>(bytesPerBlock), 4u);
        size_t srcCursor = 0;
        size_t stagingCursor = 0;

        for (uint32_t slice = 0; slice < totalSlices; ++slice)
        {
            for (uint32_t level = 0; level < mipLevels; ++level)
            {
                const uint32_t mipW = TextureSubresource::getMipSize(width, level);
                const uint32_t mipH = is1D ? 1u : TextureSubresource::getMipSize(height, level);
                const uint32_t mipD = is3D ? TextureSubresource::getMipSize(depth, level) : 1u;

                const size_t tightRowPitch = PixelFormatUtil::getRowPitch(format, mipW);
                const uint32_t rowCount = PixelFormatUtil::getRowCount(format, mipH);
                const size_t tightSliceBytes = PixelFormatUtil::getSliceSize(format, mipW, mipH);
                size_t checkSlice = 0;
                size_t levelBytes = 0;
                if (tightRowPitch == 0 || rowCount == 0 || tightSliceBytes == 0
                    || !SafeMulSize(tightRowPitch, static_cast<size_t>(rowCount), checkSlice)
                    || checkSlice != tightSliceBytes
                    || !SafeMulSize(tightSliceBytes, static_cast<size_t>(mipD), levelBytes)
                    || !SafeAddSize(srcCursor, levelBytes, checkSlice))
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "%s: subresource size overflow at slice=%u mip=%u (%s %ux%ux%u fmt=%s) !",
                        funcName, slice, level, texTypeName, width, height, depth, fmtName);
                    return T3D_ERR_INVALID_PARAM;
                }

                SubresourcePlan plan {};
                plan.slice = slice;
                plan.level = level;
                plan.mipW = mipW;
                plan.mipH = mipH;
                plan.mipD = mipD;
                plan.rowCount = rowCount;
                plan.srcOffset = srcCursor;
                plan.tightRowPitch = tightRowPitch;
                plan.tightSliceBytes = tightSliceBytes;
                plan.levelBytes = levelBytes;
                srcCursor += levelBytes;

                if (!isCpuWritable)
                {
                    size_t alignedOffset = 0;
                    if (!AlignUpSize(stagingCursor, offsetAlign, alignedOffset))
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "%s: staging offset overflow at slice=%u mip=%u (%s %ux%ux%u fmt=%s) !",
                            funcName, slice, level, texTypeName, width, height, depth, fmtName);
                        return T3D_ERR_INVALID_PARAM;
                    }
                    plan.stagingOffset = alignedOffset;

                    if (is1D)
                    {
                        plan.stagingRowPitch = tightRowPitch;
                        plan.stagingSliceBytes = tightRowPitch;
                        plan.blitBytesPerRow = 0;
                        plan.blitBytesPerImage = 0;
                        if (!SafeAddSize(alignedOffset, tightRowPitch, stagingCursor))
                        {
                            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                                "%s: staging size overflow at 1D slice=%u mip=%u (%s %ux%ux%u fmt=%s) !",
                                funcName, slice, level, texTypeName, width, height, depth, fmtName);
                            return T3D_ERR_INVALID_PARAM;
                        }
                    }
                    else
                    {
                        size_t alignedRowPitch = 0;
                        size_t alignedSliceBytes = 0;
                        size_t subStagingBytes = 0;
                        if (!AlignUpSize(tightRowPitch, rowAlign, alignedRowPitch)
                            || !SafeMulSize(alignedRowPitch, static_cast<size_t>(rowCount), alignedSliceBytes)
                            || !SafeMulSize(alignedSliceBytes, static_cast<size_t>(mipD), subStagingBytes)
                            || !SafeAddSize(alignedOffset, subStagingBytes, stagingCursor))
                        {
                            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                                "%s: staging layout overflow at slice=%u mip=%u (%s %ux%ux%u fmt=%s) !",
                                funcName, slice, level, texTypeName, width, height, depth, fmtName);
                            return T3D_ERR_INVALID_PARAM;
                        }
                        plan.stagingRowPitch = alignedRowPitch;
                        plan.stagingSliceBytes = alignedSliceBytes;
                        plan.blitBytesPerRow = alignedRowPitch;
                        plan.blitBytesPerImage = is3D ? alignedSliceBytes : 0;
                    }
                }

                plans.push_back(plan);
            }
        }

        if (srcCursor > buffer.DataSize)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "%s: initial data too small for %s %ux%ux%u fmt=%s mips=%u slices=%u (required=%zu, actual=%zu) !",
                funcName, texTypeName, width, height, depth, fmtName, mipLevels, totalSlices, srcCursor, buffer.DataSize);
            return T3D_ERR_INVALID_PARAM;
        }

        // 2. 新建 CPU 可写纹理无在途访问，直接 replaceRegion；Private 纹理通过 Shared staging + Blit 上传
        if (isCpuWritable)
        {
            for (const SubresourcePlan &p : plans)
            {
                const uint8_t *srcPtr = buffer.Data + p.srcOffset;
                if (is1D)
                {
                    MTLRegion region = MTLRegionMake1D(0, p.mipW);
                    [tex replaceRegion:region mipmapLevel:p.level slice:p.slice
                             withBytes:srcPtr bytesPerRow:0 bytesPerImage:0];
                }
                else if (is3D)
                {
                    MTLRegion region = MTLRegionMake3D(0, 0, 0, p.mipW, p.mipH, p.mipD);
                    [tex replaceRegion:region mipmapLevel:p.level slice:0
                             withBytes:srcPtr bytesPerRow:p.tightRowPitch bytesPerImage:p.tightSliceBytes];
                }
                else
                {
                    MTLRegion region = MTLRegionMake2D(0, 0, p.mipW, p.mipH);
                    [tex replaceRegion:region mipmapLevel:p.level slice:p.slice
                             withBytes:srcPtr bytesPerRow:p.tightRowPitch bytesPerImage:0];
                }
            }
            mImpl->diagnostics.textureUploadCalls++;
            mImpl->diagnostics.textureUploadDirectCalls++;
            return T3D_OK;
        }

        // Private 纹理：校验 staging 容量并拷贝到 Shared MTLBuffer
        if (stagingCursor == 0 || stagingCursor > static_cast<size_t>([mImpl->device maxBufferLength]))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "%s: staging buffer size %zu exceeds device limit %llu for %s %ux%ux%u fmt=%s !",
                funcName, stagingCursor, static_cast<unsigned long long>([mImpl->device maxBufferLength]),
                texTypeName, width, height, depth, fmtName);
            return T3D_ERR_METAL_BUFFER;
        }

        id<MTLBuffer> staging = nil;
        if (!ConsumeFault(mImpl->faultInject.failTextureStagingBuffer))
        {
            staging = [mImpl->device newBufferWithLength:stagingCursor options:MTLResourceStorageModeShared];
        }
        if (staging == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "%s: failed to allocate staging MTLBuffer (%zu bytes) for %s %ux%ux%u fmt=%s !",
                funcName, stagingCursor, texTypeName, width, height, depth, fmtName);
            return T3D_ERR_METAL_BUFFER;
        }

        uint8_t *stagingBase = static_cast<uint8_t *>([staging contents]);
        for (const SubresourcePlan &p : plans)
        {
            const uint8_t *srcSub = buffer.Data + p.srcOffset;
            uint8_t *dstSub = stagingBase + p.stagingOffset;
            if (is1D || p.stagingRowPitch == p.tightRowPitch)
            {
                std::memcpy(dstSub, srcSub, p.levelBytes);
            }
            else
            {
                for (uint32_t z = 0; z < p.mipD; ++z)
                {
                    const uint8_t *srcZ = srcSub + static_cast<size_t>(z) * p.tightSliceBytes;
                    uint8_t *dstZ = dstSub + static_cast<size_t>(z) * p.stagingSliceBytes;
                    for (uint32_t y = 0; y < p.rowCount; ++y)
                    {
                        uint8_t *dstRow = dstZ + static_cast<size_t>(y) * p.stagingRowPitch;
                        std::memcpy(dstRow, srcZ + static_cast<size_t>(y) * p.tightRowPitch, p.tightRowPitch);
                        if (p.stagingRowPitch > p.tightRowPitch)
                        {
                            std::memset(dstRow + p.tightRowPitch, 0, p.stagingRowPitch - p.tightRowPitch);
                        }
                    }
                }
            }
        }

        auto encodeUpload = [&](id<MTLCommandBuffer> targetCmd) -> TResult {
            id<MTLBlitCommandEncoder> blitEnc = nil;
            if (!ConsumeFault(mImpl->faultInject.failTextureBlitEncoder))
            {
                blitEnc = [targetCmd blitCommandEncoder];
            }
            if (blitEnc == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "%s: failed to create MTLBlitCommandEncoder for %s %ux%ux%u fmt=%s !",
                    funcName, texTypeName, width, height, depth, fmtName);
                return T3D_ERR_METAL_DEVICE;
            }
            for (const SubresourcePlan &p : plans)
            {
                [blitEnc copyFromBuffer:staging
                           sourceOffset:p.stagingOffset
                      sourceBytesPerRow:p.blitBytesPerRow
                    sourceBytesPerImage:p.blitBytesPerImage
                             sourceSize:MTLSizeMake(p.mipW, p.mipH, p.mipD)
                              toTexture:tex
                       destinationSlice:(is3D ? 0 : p.slice)
                       destinationLevel:p.level
                      destinationOrigin:MTLOriginMake(0, 0, 0)];
            }
            [blitEnc endEncoding];
            return T3D_OK;
        };

        if (mImpl->frameActive)
        {
            if (mImpl->cmd == nil)
            {
                return T3D_ERR_METAL_DEVICE;
            }
            endEncoder();
            {
                TResult flushRet = flushPendingClears();
                if (T3D_FAILED(flushRet))
                {
                    abortCurrentFrame();
                    return flushRet;
                }
            }
            TResult encRet = encodeUpload(mImpl->cmd);
            if (T3D_FAILED(encRet))
            {
                return encRet;
            }
            mImpl->retainBufferInCurrentFrame(staging);
        }
        else
        {
            id<MTLCommandBuffer> standaloneCmd = nil;
            if (!ConsumeFault(mImpl->faultInject.failTextureBlitCommandBuffer))
            {
                standaloneCmd = [mImpl->queue commandBuffer];
            }
            if (standaloneCmd == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "%s: failed to create standalone MTLCommandBuffer for %s %ux%ux%u fmt=%s !",
                    funcName, texTypeName, width, height, depth, fmtName);
                return T3D_ERR_METAL_DEVICE;
            }
            TResult encRet = encodeUpload(standaloneCmd);
            if (T3D_FAILED(encRet))
            {
                return encRet;
            }
            [standaloneCmd commit];
            [standaloneCmd waitUntilCompleted];
            if (standaloneCmd.status != MTLCommandBufferStatusCompleted)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "%s: standalone upload command buffer failed (status=%ld, err=%s) for %s %ux%ux%u fmt=%s !",
                    funcName, (long)standaloneCmd.status,
                    standaloneCmd.error != nil ? [[standaloneCmd.error localizedDescription] UTF8String] : "none",
                    texTypeName, width, height, depth, fmtName);
                return T3D_ERR_METAL_DEVICE;
            }
        }

        mImpl->diagnostics.textureUploadCalls++;
        mImpl->diagnostics.textureUploadStagingCalls++;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer1DPtr MetalContext::createPixelBuffer1D(PixelBuffer1D *buffer)
    {
        auto rejectCreate = [this]() -> RHIPixelBuffer1DPtr {
            if (mImpl != nullptr)
            {
                mImpl->diagnostics.textureCreateRejectedCalls++;
            }
            return nullptr;
        };

        if (buffer == nullptr || mImpl == nullptr || mImpl->device == nil)
        {
            return rejectCreate();
        }

        const PixelBuffer1DDesc &desc = buffer->getDescriptor();
        const uint32_t mipLevels = (desc.mipmaps == 0) ? 1u : desc.mipmaps;
        const uint32_t arraySize = (desc.arraySize == 0) ? 1u : desc.arraySize;
        const uint32_t maxDim = GetMaxTextureDimension1D2D(mImpl->device);
        const uint32_t maxArray = GetMaxTextureArrayLength(mImpl->device);

        if (desc.width == 0 || desc.width > maxDim || arraySize > maxArray)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBuffer1D: invalid dimensions width=%u (max=%u) arraySize=%u (max=%u) fmt=%s !",
                desc.width, maxDim, arraySize, maxArray, PixelFormatUtil::getName(desc.format));
            return rejectCreate();
        }

        // Metal 原生 1D / 1DArray 纹理仅支持单级 mip
        if (mipLevels > 1)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBuffer1D: Metal native 1D/1DArray textures only support mipmapLevelCount=1 (requested %u, width=%u, arraySize=%u, fmt=%s) !",
                mipLevels, desc.width, arraySize, PixelFormatUtil::getName(desc.format));
            return rejectCreate();
        }

        const MTLPixelFormat format = MetalMapPixelFormat(desc.format);
        if (format == MTLPixelFormatInvalid
            || (mCapabilities.getFormatSupport(desc.format) & kFormatSupportTexture) == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBuffer1D: unsupported pixel format [%s] (%d) !",
                PixelFormatUtil::getName(desc.format), static_cast<int>(desc.format));
            return rejectCreate();
        }

        if (IsDepthFormat(desc.format))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBuffer1D: depth/stencil format [%s] is not supported on 1D textures !",
                PixelFormatUtil::getName(desc.format));
            return rejectCreate();
        }

        const bool wantsUAV = (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0;
        if (!mCapabilities.checkCompressedTextureFormat(LOG_TAG_METALRENDERER, "createPixelBuffer1D", desc.format,
            1, desc.width, 1, 1, wantsUAV))
        {
            return rejectCreate();
        }

        MTLStorageMode storageMode = MTLStorageModePrivate;
        MTLTextureUsage mtlUsage = MTLTextureUsageShaderRead;
        if (!SelectTextureStorageAndUsage(mImpl->device, mCapabilities, "createPixelBuffer1D",
            desc.format, buffer->getMemoryType(), buffer->getUsage(), buffer->getCPUAccessMode(),
            buffer->getGPUAccess(), storageMode, mtlUsage))
        {
            return rejectCreate();
        }

        const Buffer &initBuf = buffer->getBuffer();
        if (buffer->getUsage() == Usage::kImmutable && (initBuf.Data == nullptr || initBuf.DataSize == 0))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBuffer1D: Usage::kImmutable requires valid initial data (width=%u arraySize=%u fmt=%s) !",
                desc.width, arraySize, PixelFormatUtil::getName(desc.format));
            return rejectCreate();
        }

        MTLTextureDescriptor *td = [[MTLTextureDescriptor alloc] init];
        td.textureType = (arraySize > 1) ? MTLTextureType1DArray : MTLTextureType1D;
        td.pixelFormat = format;
        td.width = desc.width;
        td.height = 1;
        td.depth = 1;
        td.mipmapLevelCount = 1;
        td.arrayLength = arraySize;
        td.sampleCount = 1;
        td.storageMode = storageMode;
        td.usage = mtlUsage;

        id<MTLTexture> tex = [mImpl->device newTextureWithDescriptor:td];
        if (tex == nil
            || tex.textureType != td.textureType
            || tex.pixelFormat != format
            || tex.width != desc.width
            || tex.mipmapLevelCount != 1
            || tex.arrayLength != arraySize)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBuffer1D: failed to allocate %s %u slices=%u fmt=%s !",
                GetMTLTextureTypeName(td.textureType), desc.width, arraySize, PixelFormatUtil::getName(desc.format));
            return rejectCreate();
        }

        TResult uploadRet = uploadTextureSubresources((__bridge void *)tex, initBuf,
            desc.format, desc.width, 1, 1, mipLevels, arraySize, "createPixelBuffer1D");
        if (T3D_FAILED(uploadRet))
        {
            return rejectCreate();
        }

        MetalPixelBuffer1DPtr metalBuffer = MetalPixelBuffer1D::create();
        metalBuffer->setNativeObject((__bridge void *)tex);
        if (mImpl->frameActive && initBuf.Data != nullptr && storageMode == MTLStorageModePrivate)
        {
            mImpl->markTextureUsedInCurrentFrame(metalBuffer);
        }
        return metalBuffer;
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer2DPtr MetalContext::createPixelBuffer2D(PixelBuffer2D *buffer)
    {
        auto rejectCreate = [this]() -> RHIPixelBuffer2DPtr {
            if (mImpl != nullptr)
            {
                mImpl->diagnostics.textureCreateRejectedCalls++;
            }
            return nullptr;
        };

        if (buffer == nullptr || mImpl == nullptr || mImpl->device == nil)
        {
            return rejectCreate();
        }

        const PixelBuffer2DDesc &desc = buffer->getDescriptor();
        const uint32_t mipLevels = (desc.mipmaps == 0) ? 1u : desc.mipmaps;
        const uint32_t arraySize = (desc.arraySize == 0) ? 1u : desc.arraySize;
        const uint32_t sampleCount = (desc.sampleDesc.Count == 0) ? 1u : desc.sampleDesc.Count;
        const uint32_t maxDim = GetMaxTextureDimension1D2D(mImpl->device);
        const uint32_t maxArray = GetMaxTextureArrayLength(mImpl->device);

        if (desc.width == 0 || desc.height == 0 || desc.width > maxDim || desc.height > maxDim || arraySize > maxArray)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBuffer2D: invalid dimensions %ux%u (max=%u) arraySize=%u (max=%u) fmt=%s !",
                desc.width, desc.height, maxDim, arraySize, maxArray, PixelFormatUtil::getName(desc.format));
            return rejectCreate();
        }

        const uint32_t fullMips = TextureSubresource::getFullMipCount(desc.width, desc.height);
        if (mipLevels > fullMips)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBuffer2D: mipmaps=%u exceeds full mip chain %u for %ux%u fmt=%s !",
                mipLevels, fullMips, desc.width, desc.height, PixelFormatUtil::getName(desc.format));
            return rejectCreate();
        }

        const MTLPixelFormat format = MetalMapPixelFormat(desc.format);
        if (format == MTLPixelFormatInvalid
            || (mCapabilities.getFormatSupport(desc.format) & kFormatSupportTexture) == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBuffer2D: unsupported pixel format [%s] (%d) !",
                PixelFormatUtil::getName(desc.format), static_cast<int>(desc.format));
            return rejectCreate();
        }

        if (sampleCount > 1)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBuffer2D: multisample sampleCount=%u is only supported for render textures !",
                sampleCount);
            return rejectCreate();
        }

        const bool wantsUAV = (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0;
        if (!mCapabilities.checkCompressedTextureFormat(LOG_TAG_METALRENDERER, "createPixelBuffer2D", desc.format,
            2, desc.width, desc.height, sampleCount, wantsUAV))
        {
            return rejectCreate();
        }

        MTLStorageMode storageMode = MTLStorageModePrivate;
        MTLTextureUsage mtlUsage = MTLTextureUsageShaderRead;
        if (!SelectTextureStorageAndUsage(mImpl->device, mCapabilities, "createPixelBuffer2D",
            desc.format, buffer->getMemoryType(), buffer->getUsage(), buffer->getCPUAccessMode(),
            buffer->getGPUAccess(), storageMode, mtlUsage))
        {
            return rejectCreate();
        }

        const Buffer &initBuf = buffer->getBuffer();
        if (buffer->getUsage() == Usage::kImmutable && (initBuf.Data == nullptr || initBuf.DataSize == 0))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBuffer2D: Usage::kImmutable requires valid initial data (%ux%u mips=%u slices=%u fmt=%s) !",
                desc.width, desc.height, mipLevels, arraySize, PixelFormatUtil::getName(desc.format));
            return rejectCreate();
        }

        MTLTextureDescriptor *td = [[MTLTextureDescriptor alloc] init];
        td.textureType = (arraySize > 1) ? MTLTextureType2DArray : MTLTextureType2D;
        td.pixelFormat = format;
        td.width = desc.width;
        td.height = desc.height;
        td.depth = 1;
        td.mipmapLevelCount = mipLevels;
        td.arrayLength = arraySize;
        td.sampleCount = 1;
        td.storageMode = storageMode;
        td.usage = mtlUsage;

        id<MTLTexture> tex = [mImpl->device newTextureWithDescriptor:td];
        if (tex == nil
            || tex.textureType != td.textureType
            || tex.pixelFormat != format
            || tex.width != desc.width
            || tex.height != desc.height
            || tex.mipmapLevelCount != mipLevels
            || tex.arrayLength != arraySize)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBuffer2D: failed to allocate %s %ux%u mips=%u slices=%u fmt=%s !",
                GetMTLTextureTypeName(td.textureType), desc.width, desc.height, mipLevels, arraySize,
                PixelFormatUtil::getName(desc.format));
            return rejectCreate();
        }

        TResult uploadRet = uploadTextureSubresources((__bridge void *)tex, initBuf,
            desc.format, desc.width, desc.height, 1, mipLevels, arraySize, "createPixelBuffer2D");
        if (T3D_FAILED(uploadRet))
        {
            return rejectCreate();
        }

        MetalPixelBuffer2DPtr metalBuffer = MetalPixelBuffer2D::create();
        metalBuffer->setNativeObject((__bridge void *)tex);
        metalBuffer->setSampleCount(1);
        metalBuffer->setIsDepth(IsDepthFormat(desc.format));
        metalBuffer->setShaderReadable((mtlUsage & MTLTextureUsageShaderRead) != 0);
        if (mImpl->frameActive && initBuf.Data != nullptr && storageMode == MTLStorageModePrivate)
        {
            mImpl->markTextureUsedInCurrentFrame(metalBuffer);
        }
        return metalBuffer;
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer3DPtr MetalContext::createPixelBuffer3D(PixelBuffer3D *buffer)
    {
        auto rejectCreate = [this]() -> RHIPixelBuffer3DPtr {
            if (mImpl != nullptr)
            {
                mImpl->diagnostics.textureCreateRejectedCalls++;
            }
            return nullptr;
        };

        if (buffer == nullptr || mImpl == nullptr || mImpl->device == nil)
        {
            return rejectCreate();
        }

        const PixelBuffer3DDesc &desc = buffer->getDescriptor();
        const uint32_t mipLevels = (desc.mipmaps == 0) ? 1u : desc.mipmaps;
        const uint32_t maxDim3D = GetMaxTextureDimension3D(mImpl->device);

        if (desc.width == 0 || desc.height == 0 || desc.depth == 0
            || desc.width > maxDim3D || desc.height > maxDim3D || desc.depth > maxDim3D)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBuffer3D: invalid dimensions %ux%ux%u (max=%u) fmt=%s !",
                desc.width, desc.height, desc.depth, maxDim3D, PixelFormatUtil::getName(desc.format));
            return rejectCreate();
        }

        const uint32_t fullMips = TextureSubresource::getFullMipCount(
            std::max(desc.width, desc.height), desc.depth);
        if (mipLevels > fullMips)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBuffer3D: mipmaps=%u exceeds full mip chain %u for %ux%ux%u fmt=%s !",
                mipLevels, fullMips, desc.width, desc.height, desc.depth, PixelFormatUtil::getName(desc.format));
            return rejectCreate();
        }

        const MTLPixelFormat format = MetalMapPixelFormat(desc.format);
        if (format == MTLPixelFormatInvalid
            || (mCapabilities.getFormatSupport(desc.format) & kFormatSupportTexture) == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBuffer3D: unsupported pixel format [%s] (%d) !",
                PixelFormatUtil::getName(desc.format), static_cast<int>(desc.format));
            return rejectCreate();
        }

        if (IsDepthFormat(desc.format))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBuffer3D: depth/stencil format [%s] is not supported on 3D textures !",
                PixelFormatUtil::getName(desc.format));
            return rejectCreate();
        }

        const bool wantsUAV = (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0;
        if (!mCapabilities.checkCompressedTextureFormat(LOG_TAG_METALRENDERER, "createPixelBuffer3D", desc.format,
            3, desc.width, desc.height, 1, wantsUAV))
        {
            return rejectCreate();
        }

        MTLStorageMode storageMode = MTLStorageModePrivate;
        MTLTextureUsage mtlUsage = MTLTextureUsageShaderRead;
        if (!SelectTextureStorageAndUsage(mImpl->device, mCapabilities, "createPixelBuffer3D",
            desc.format, buffer->getMemoryType(), buffer->getUsage(), buffer->getCPUAccessMode(),
            buffer->getGPUAccess(), storageMode, mtlUsage))
        {
            return rejectCreate();
        }

        const Buffer &initBuf = buffer->getBuffer();
        if (buffer->getUsage() == Usage::kImmutable && (initBuf.Data == nullptr || initBuf.DataSize == 0))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBuffer3D: Usage::kImmutable requires valid initial data (%ux%ux%u mips=%u fmt=%s) !",
                desc.width, desc.height, desc.depth, mipLevels, PixelFormatUtil::getName(desc.format));
            return rejectCreate();
        }

        MTLTextureDescriptor *td = [[MTLTextureDescriptor alloc] init];
        td.textureType = MTLTextureType3D;
        td.pixelFormat = format;
        td.width = desc.width;
        td.height = desc.height;
        td.depth = desc.depth;
        td.mipmapLevelCount = mipLevels;
        td.arrayLength = 1;
        td.sampleCount = 1;
        td.storageMode = storageMode;
        td.usage = mtlUsage;

        id<MTLTexture> tex = [mImpl->device newTextureWithDescriptor:td];
        if (tex == nil
            || tex.textureType != MTLTextureType3D
            || tex.pixelFormat != format
            || tex.width != desc.width
            || tex.height != desc.height
            || tex.depth != desc.depth
            || tex.mipmapLevelCount != mipLevels)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBuffer3D: failed to allocate 3D %ux%ux%u mips=%u fmt=%s !",
                desc.width, desc.height, desc.depth, mipLevels, PixelFormatUtil::getName(desc.format));
            return rejectCreate();
        }

        TResult uploadRet = uploadTextureSubresources((__bridge void *)tex, initBuf,
            desc.format, desc.width, desc.height, desc.depth, mipLevels, 1, "createPixelBuffer3D");
        if (T3D_FAILED(uploadRet))
        {
            return rejectCreate();
        }

        MetalPixelBuffer3DPtr metalBuffer = MetalPixelBuffer3D::create();
        metalBuffer->setNativeObject((__bridge void *)tex);
        if (mImpl->frameActive && initBuf.Data != nullptr && storageMode == MTLStorageModePrivate)
        {
            mImpl->markTextureUsedInCurrentFrame(metalBuffer);
        }
        return metalBuffer;
    }

    //--------------------------------------------------------------------------

    RHIPixelBufferCubemapPtr MetalContext::createPixelBufferCubemap(PixelBufferCubemap *buffer)
    {
        auto rejectCreate = [this]() -> RHIPixelBufferCubemapPtr {
            if (mImpl != nullptr)
            {
                mImpl->diagnostics.textureCreateRejectedCalls++;
            }
            return nullptr;
        };

        if (buffer == nullptr || mImpl == nullptr || mImpl->device == nil)
        {
            return rejectCreate();
        }

        const PixelBuffer2DDesc &desc = buffer->getDescriptor();
        const uint32_t mipLevels = (desc.mipmaps == 0) ? 1u : desc.mipmaps;
        const uint32_t sampleCount = (desc.sampleDesc.Count == 0) ? 1u : desc.sampleDesc.Count;
        const uint32_t maxDim = GetMaxTextureDimension1D2D(mImpl->device);
        const uint32_t maxArray = GetMaxTextureArrayLength(mImpl->device);

        if (desc.width == 0 || desc.height == 0 || desc.width != desc.height || desc.width > maxDim)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBufferCubemap: cubemap must be non-zero square within %u (got %ux%u, fmt=%s) !",
                maxDim, desc.width, desc.height, PixelFormatUtil::getName(desc.format));
            return rejectCreate();
        }

        if (sampleCount > 1)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBufferCubemap: cubemap cannot be multisampled (sampleCount=%u) !", sampleCount);
            return rejectCreate();
        }

        uint32_t totalFaces = PixelBufferCubemap::FACE_COUNT;
        uint32_t cubeCount = 1u;
        if (desc.arraySize == 0 || desc.arraySize == 1u)
        {
            totalFaces = PixelBufferCubemap::FACE_COUNT;
            cubeCount = 1u;
        }
        else if ((desc.arraySize % PixelBufferCubemap::FACE_COUNT) != 0)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBufferCubemap: total face count (arraySize=%u) must be 0, 1, or a multiple of 6 !",
                desc.arraySize);
            return rejectCreate();
        }
        else
        {
            totalFaces = desc.arraySize;
            cubeCount = desc.arraySize / PixelBufferCubemap::FACE_COUNT;
        }

        if (totalFaces > maxArray)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBufferCubemap: total face count %u exceeds device limit %u !",
                totalFaces, maxArray);
            return rejectCreate();
        }

        if (cubeCount > 1 && !SupportsCubeTextureArray(mImpl->device))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBufferCubemap: MTLTextureTypeCubeArray (cubes=%u) is not supported on this device !",
                cubeCount);
            return rejectCreate();
        }

        const uint32_t fullMips = TextureSubresource::getFullMipCount(desc.width, desc.height);
        if (mipLevels > fullMips)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBufferCubemap: mipmaps=%u exceeds full mip chain %u for %ux%u fmt=%s !",
                mipLevels, fullMips, desc.width, desc.height, PixelFormatUtil::getName(desc.format));
            return rejectCreate();
        }

        const MTLPixelFormat format = MetalMapPixelFormat(desc.format);
        if (format == MTLPixelFormatInvalid
            || (mCapabilities.getFormatSupport(desc.format) & kFormatSupportTexture) == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBufferCubemap: unsupported pixel format [%s] (%d) !",
                PixelFormatUtil::getName(desc.format), static_cast<int>(desc.format));
            return rejectCreate();
        }

        const bool wantsUAV = (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0;
        if (!mCapabilities.checkCompressedTextureFormat(LOG_TAG_METALRENDERER, "createPixelBufferCubemap", desc.format,
            2, desc.width, desc.height, sampleCount, wantsUAV))
        {
            return rejectCreate();
        }

        MTLStorageMode storageMode = MTLStorageModePrivate;
        MTLTextureUsage mtlUsage = MTLTextureUsageShaderRead;
        if (!SelectTextureStorageAndUsage(mImpl->device, mCapabilities, "createPixelBufferCubemap",
            desc.format, buffer->getMemoryType(), buffer->getUsage(), buffer->getCPUAccessMode(),
            buffer->getGPUAccess(), storageMode, mtlUsage))
        {
            return rejectCreate();
        }

        const Buffer &initBuf = buffer->getBuffer();
        if (buffer->getUsage() == Usage::kImmutable && (initBuf.Data == nullptr || initBuf.DataSize == 0))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBufferCubemap: Usage::kImmutable requires valid initial data (%ux%u mips=%u faces=%u fmt=%s) !",
                desc.width, desc.height, mipLevels, totalFaces, PixelFormatUtil::getName(desc.format));
            return rejectCreate();
        }

        MTLTextureDescriptor *td = [[MTLTextureDescriptor alloc] init];
        td.textureType = (cubeCount > 1) ? MTLTextureTypeCubeArray : MTLTextureTypeCube;
        td.pixelFormat = format;
        td.width = desc.width;
        td.height = desc.height;
        td.depth = 1;
        td.mipmapLevelCount = mipLevels;
        td.arrayLength = cubeCount;
        td.sampleCount = 1;
        td.storageMode = storageMode;
        td.usage = mtlUsage;

        id<MTLTexture> tex = [mImpl->device newTextureWithDescriptor:td];
        if (tex == nil
            || tex.textureType != td.textureType
            || tex.pixelFormat != format
            || tex.width != desc.width
            || tex.height != desc.height
            || tex.mipmapLevelCount != mipLevels
            || tex.arrayLength != cubeCount)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createPixelBufferCubemap: failed to allocate %s %ux%u mips=%u cubes=%u (faces=%u) fmt=%s !",
                GetMTLTextureTypeName(td.textureType), desc.width, desc.height, mipLevels, cubeCount, totalFaces,
                PixelFormatUtil::getName(desc.format));
            return rejectCreate();
        }

        TResult uploadRet = uploadTextureSubresources((__bridge void *)tex, initBuf,
            desc.format, desc.width, desc.height, 1, mipLevels, totalFaces, "createPixelBufferCubemap");
        if (T3D_FAILED(uploadRet))
        {
            return rejectCreate();
        }

        MetalPixelBufferCubemapPtr metalBuffer = MetalPixelBufferCubemap::create();
        metalBuffer->setNativeObject((__bridge void *)tex);
        if (mImpl->frameActive && initBuf.Data != nullptr && storageMode == MTLStorageModePrivate)
        {
            mImpl->markTextureUsedInCurrentFrame(metalBuffer);
        }
        return metalBuffer;
    }

    //--------------------------------------------------------------------------

    RHIShaderPtr MetalContext::createVertexShader(ShaderVariant *shader)
    {
        if (shader == nullptr || shader->getShaderStage() != SHADER_STAGE::kVertex)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "createVertexShader: invalid shader or stage mismatch !");
            return nullptr;
        }
        uint64_t fnId = 0;
        TResult err = T3D_OK;
        id<MTLFunction> fn = mImpl->compileMSLFunction(shader, MTLFunctionTypeVertex, &fnId, &err);
        if (fn == nil)
        {
            return nullptr;
        }
        MetalVertexShaderPtr metalShader = MetalVertexShader::create();
        metalShader->setNativeObject((__bridge void *)fn);
        metalShader->setFunctionId(fnId);
        size_t codeLen = 0;
        const char *code = shader->getBytesCode(codeLen);
        metalShader->setSourceCode(code, codeLen);
        metalShader->setShaderStage(SHADER_STAGE::kVertex);
        PopulateShaderTextureSlots(metalShader.get(), code, codeLen, SHADER_STAGE::kVertex);
        return metalShader;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setVertexShader(ShaderVariant *shader)
    {
        if (shader == nullptr)
        {
            mImpl->vs = nullptr;
            mImpl->vsBoundInvalid = false;
        }
        else
        {
            MetalVertexShader *vs = static_cast<MetalVertexShader *>(shader->getRHIShader());
            if (vs == nullptr || vs->getNativeObject() == nullptr)
            {
                mImpl->vs = nullptr;
                mImpl->vsBoundInvalid = true;
            }
            else
            {
                mImpl->vs = vs;
                mImpl->vsBoundInvalid = false;
            }
        }
        mImpl->vsBindings.markBoundTexturesDirty();
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    static TResult stageSetConstantBuffers(StageBindings &bindings, const RHICapabilities &caps,
        const char *funcName, uint32_t startSlot, const ConstantBuffers &buffers,
        const ConstantBufferRanges &ranges)
    {
        if (startSlot > kMetalMaxConstantBufferSlots || buffers.size() > kMetalMaxConstantBufferSlots - startSlot)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "%s: slot range [%u, %zu) exceeds max constant buffer slots (%u) !",
                funcName, startSlot, static_cast<size_t>(startSlot) + buffers.size(),
                kMetalMaxConstantBufferSlots);
            return T3D_ERR_OUT_OF_BOUND;
        }

        if (!caps.checkConstantBufferRanges(LOG_TAG_METALRENDERER, funcName, buffers, ranges, false))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        // 先全量校验再提交，避免部分槽位修改
        for (size_t i = 0; i < buffers.size(); ++i)
        {
            if (buffers[i] == nullptr)
            {
                continue;
            }
            MetalConstantBufferPtr cb = smart_pointer_cast<MetalConstantBuffer>(buffers[i]->getRHIResource());
            if (cb == nullptr || cb->getNativeObject() == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "%s: constant buffer at slot %u has no valid native MTLBuffer !",
                    funcName, startSlot + static_cast<uint32_t>(i));
                return T3D_ERR_INVALID_POINTER;
            }
        }

        for (size_t i = 0; i < buffers.size(); ++i)
        {
            const uint32_t slot = startSlot + static_cast<uint32_t>(i);
            if (buffers[i] == nullptr)
            {
                bindings.cb[slot] = CBSlot{};
            }
            else
            {
                bindings.cb[slot].resource = smart_pointer_cast<MetalConstantBuffer>(buffers[i]->getRHIResource());
                if (i < ranges.size())
                {
                    bindings.cb[slot].range = ranges[i];
                    bindings.cb[slot].offset = static_cast<uint32_t>(ranges[i].offset);
                }
                else
                {
                    bindings.cb[slot].range = ConstantBufferRange{};
                    bindings.cb[slot].offset = 0;
                }
            }
            bindings.cbDirtyMask |= (1u << slot);
        }

        return T3D_OK;
    }

    static TResult stageSetTextures(StageBindings &bindings, const MetalShader *shader,
        MetalDiagnostics &diag, MetalFaultInjectionConfig &faultInject,
        const char *funcName, const char *stageLabel,
        uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        if (startSlot > kMetalMaxTextureSlots || buffers.size() > kMetalMaxTextureSlots - startSlot)
        {
            diag.rejectedSrvBindings++;
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "%s: slot range [%u, %zu) exceeds max texture slots (%u) !",
                funcName, startSlot, static_cast<size_t>(startSlot) + buffers.size(),
                kMetalMaxTextureSlots);
            return T3D_ERR_OUT_OF_BOUND;
        }

        if (!subresources.empty() && subresources.size() != buffers.size())
        {
            diag.rejectedSrvBindings++;
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "%s: subresources length (%zu) must be 0 or match buffers length (%zu) !",
                funcName, subresources.size(), buffers.size());
            return T3D_ERR_INVALID_PARAM;
        }

        TResult firstErr = T3D_OK;
        std::vector<TexSlot> staged(buffers.size());
        std::vector<bool> failedMask(buffers.size(), false);

        for (size_t i = 0; i < buffers.size(); ++i)
        {
            const uint32_t slot = startSlot + static_cast<uint32_t>(i);
            if (buffers[i] == nullptr)
            {
                staged[i] = TexSlot{};
                continue;
            }

            RHIResourcePtr res = buffers[i]->getRHIResource();
            if (res == nullptr || res->getNativeObject() == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "%s: texture at slot %u has no valid native MTLTexture !", funcName, slot);
                failedMask[i] = true;
                if (T3D_SUCCEEDED(firstErr))
                {
                    firstErr = T3D_ERR_INVALID_POINTER;
                }
                continue;
            }

            const TextureSubresource sub = subresources.empty() ? TextureSubresource{} : subresources[i];
            id<MTLTexture> nativeTex = (__bridge id<MTLTexture>)res->getNativeObject();
            id<MTLTexture> chosenBaseTex = nativeTex;
            uint32_t targetSlot = 0;

            if (res->getResourceType() == RHIResource::ResourceType::kPixelBuffer2D)
            {
                MetalPixelBuffer2D *pb2d = static_cast<MetalPixelBuffer2D *>(res.get());
                const uint32_t sc = std::max<uint32_t>(1u, static_cast<uint32_t>(nativeTex.sampleCount));
                const bool texIsDepth = pb2d->isDepth() || IsDepthPixelFormat(nativeTex.pixelFormat);
                const bool shaderWantsMS = (shader != nullptr
                    && shader->getTextureSlotInfo(slot).bound
                    && shader->getTextureSlotInfo(slot).isMultisample);

                if (sc > 1 && !shaderWantsMS && !texIsDepth && pb2d->getResolveNative() != nullptr)
                {
                    chosenBaseTex = (__bridge id<MTLTexture>)pb2d->getResolveNative();
                    targetSlot = 1;
                }
            }

            id<MTLTexture> viewTex = nil;
            TResult viewRet = ResolveOrCreateSRVTextureView(
                res, chosenBaseTex, targetSlot, sub,
                stageLabel, slot, diag, faultInject, viewTex);
            if (T3D_FAILED(viewRet))
            {
                failedMask[i] = true;
                if (T3D_SUCCEEDED(firstErr))
                {
                    firstErr = viewRet;
                }
                continue;
            }

            const MetalTextureViewCache *viewCache = GetTextureViewCache(res);
            staged[i].resource = res;
            staged[i].subresource = sub;
            staged[i].resolvedTex = viewTex;
            staged[i].cachedResourceGen = (viewCache != nullptr) ? viewCache->getResourceGeneration() : 0;
            staged[i].cachedBaseTexPtr = (__bridge const void *)chosenBaseTex;
        }

        if (T3D_FAILED(firstErr))
        {
            // 越界、类型冲突或视图创建失败：清除受影响槽与 Pending，绝不退回整图或残留旧绑定
            diag.rejectedSrvBindings++;
            for (size_t i = 0; i < buffers.size(); ++i)
            {
                if (failedMask[i])
                {
                    const uint32_t slot = startSlot + static_cast<uint32_t>(i);
                    bindings.tex[slot] = TexSlot{};
                    bindings.texDirtyMask |= (1u << slot);
                }
            }
            return firstErr;
        }

        for (size_t i = 0; i < buffers.size(); ++i)
        {
            const uint32_t slot = startSlot + static_cast<uint32_t>(i);
            bindings.tex[slot] = staged[i];
            bindings.texDirtyMask |= (1u << slot);
        }

        return T3D_OK;
    }

    static TResult stageSetSamplers(StageBindings &bindings, const char *funcName,
        uint32_t startSlot, const Samplers &samplers)
    {
        if (startSlot > kMetalMaxSamplerSlots || samplers.size() > kMetalMaxSamplerSlots - startSlot)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "%s: slot range [%u, %zu) exceeds max sampler slots (%u) !",
                funcName, startSlot, static_cast<size_t>(startSlot) + samplers.size(),
                kMetalMaxSamplerSlots);
            return T3D_ERR_OUT_OF_BOUND;
        }

        for (size_t i = 0; i < samplers.size(); ++i)
        {
            if (samplers[i] == nullptr)
            {
                continue;
            }
            RHIResourcePtr res = samplers[i]->getRHIResource();
            if (res == nullptr || res->getNativeObject() == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "%s: sampler at slot %u has no valid native MTLSamplerState !",
                    funcName, startSlot + static_cast<uint32_t>(i));
                return T3D_ERR_INVALID_POINTER;
            }
        }

        for (size_t i = 0; i < samplers.size(); ++i)
        {
            const uint32_t slot = startSlot + static_cast<uint32_t>(i);
            bindings.sampler[slot] = (samplers[i] != nullptr)
                ? (__bridge id<MTLSamplerState>)samplers[i]->getRHIResource()->getNativeObject()
                : nil;
            bindings.samplerDirtyMask |= (1u << slot);
        }

        return T3D_OK;
    }

    TResult MetalContext::setVSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return stageSetConstantBuffers(mImpl->vsBindings, mCapabilities, "setVSConstantBuffers",
            startSlot, buffers, ranges);
    }

    TResult MetalContext::setVSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return stageSetTextures(mImpl->vsBindings, mImpl->vs.get(), mImpl->diagnostics, mImpl->faultInject,
            "setVSPixelBuffers", "VS", startSlot, buffers, subresources);
    }

    TResult MetalContext::setVSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return stageSetSamplers(mImpl->vsBindings, "setVSSamplers", startSlot, samplers);
    }

    //--------------------------------------------------------------------------

    RHIShaderPtr MetalContext::createPixelShader(ShaderVariant *shader)
    {
        if (shader == nullptr || shader->getShaderStage() != SHADER_STAGE::kPixel)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "createPixelShader: invalid shader or stage mismatch !");
            return nullptr;
        }
        uint64_t fnId = 0;
        TResult err = T3D_OK;
        id<MTLFunction> fn = mImpl->compileMSLFunction(shader, MTLFunctionTypeFragment, &fnId, &err);
        if (fn == nil)
        {
            return nullptr;
        }
        MetalPixelShaderPtr metalShader = MetalPixelShader::create();
        metalShader->setNativeObject((__bridge void *)fn);
        metalShader->setFunctionId(fnId);
        size_t codeLen = 0;
        const char *code = shader->getBytesCode(codeLen);
        metalShader->setSourceCode(code, codeLen);
        metalShader->setShaderStage(SHADER_STAGE::kPixel);
        PopulateShaderTextureSlots(metalShader.get(), code, codeLen, SHADER_STAGE::kPixel);
        return metalShader;
    }

    TResult MetalContext::setPixelShader(ShaderVariant *shader)
    {
        if (shader == nullptr)
        {
            mImpl->ps = nullptr;
            mImpl->psBoundInvalid = false;
        }
        else
        {
            MetalPixelShader *ps = static_cast<MetalPixelShader *>(shader->getRHIShader());
            if (ps == nullptr || ps->getNativeObject() == nullptr)
            {
                mImpl->ps = nullptr;
                mImpl->psBoundInvalid = true;
            }
            else
            {
                mImpl->ps = ps;
                mImpl->psBoundInvalid = false;
            }
        }
        mImpl->psBindings.markBoundTexturesDirty();
        return T3D_OK;
    }

    TResult MetalContext::setPSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return stageSetConstantBuffers(mImpl->psBindings, mCapabilities, "setPSConstantBuffers",
            startSlot, buffers, ranges);
    }

    TResult MetalContext::setPSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return stageSetTextures(mImpl->psBindings, mImpl->ps.get(), mImpl->diagnostics, mImpl->faultInject,
            "setPSPixelBuffers", "PS", startSlot, buffers, subresources);
    }

    TResult MetalContext::setPSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return stageSetSamplers(mImpl->psBindings, "setPSSamplers", startSlot, samplers);
    }

    //--------------------------------------------------------------------------
    // Metal 后端不支持 Hull / Domain / Geometry 阶段：
    // - 清除调用 set*Shader(nullptr) 允许返回 T3D_OK（PassInstance::bind 缺省清零路径）
    // - 所有非空创建、绑定与资源绑定请求明确返回 nullptr / T3D_ERR_NOT_IMPLEMENT

    RHIShaderPtr MetalContext::createHullShader(ShaderVariant *)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "createHullShader: hull shader is not supported on Metal !");
        return nullptr;
    }
    TResult MetalContext::setHullShader(ShaderVariant *shader)
    {
        if (shader == nullptr)
        {
            return T3D_OK;
        }
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setHullShader: hull shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }
    TResult MetalContext::setHSConstantBuffers(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setHSConstantBuffers: hull shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }
    TResult MetalContext::setHSPixelBuffers(uint32_t, const PixelBuffers &, const TextureSubresources &)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setHSPixelBuffers: hull shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }
    TResult MetalContext::setHSSamplers(uint32_t, const Samplers &)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setHSSamplers: hull shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }

    RHIShaderPtr MetalContext::createDomainShader(ShaderVariant *)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "createDomainShader: domain shader is not supported on Metal !");
        return nullptr;
    }
    TResult MetalContext::setDomainShader(ShaderVariant *shader)
    {
        if (shader == nullptr)
        {
            return T3D_OK;
        }
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setDomainShader: domain shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }
    TResult MetalContext::setDSConstantBuffers(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setDSConstantBuffers: domain shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }
    TResult MetalContext::setDSPixelBuffers(uint32_t, const PixelBuffers &, const TextureSubresources &)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setDSPixelBuffers: domain shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }
    TResult MetalContext::setDSSamplers(uint32_t, const Samplers &)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setDSSamplers: domain shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }

    RHIShaderPtr MetalContext::createGeometryShader(ShaderVariant *)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "createGeometryShader: geometry shader is not supported on Metal !");
        return nullptr;
    }
    TResult MetalContext::setGeometryShader(ShaderVariant *shader)
    {
        if (shader == nullptr)
        {
            return T3D_OK;
        }
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setGeometryShader: geometry shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }
    TResult MetalContext::setGSConstantBuffers(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setGSConstantBuffers: geometry shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }
    TResult MetalContext::setGSPixelBuffers(uint32_t, const PixelBuffers &, const TextureSubresources &)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setGSPixelBuffers: geometry shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }
    TResult MetalContext::setGSSamplers(uint32_t, const Samplers &)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setGSSamplers: geometry shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }

    namespace
    {
        bool MulWouldOverflow(size_t a, size_t b, size_t &out)
        {
            if (a != 0 && b > (std::numeric_limits<size_t>::max() / a))
            {
                return true;
            }
            out = a * b;
            return false;
        }

        bool IsDefaultSubresource(const TextureSubresource &sub)
        {
            return sub.mipLevel == 0 && sub.mipCount == 0 && sub.firstSlice == 0 && sub.sliceCount == 0;
        }

        id<MTLBuffer> NativeLinearBuffer(RenderBuffer *buffer, size_t &outOffset, size_t &outLogical)
        {
            outOffset = 0;
            outLogical = 0;
            if (buffer == nullptr || buffer->getRHIResource() == nullptr)
            {
                return nil;
            }
            MetalBufferVersionState *ver = GetLinearBufferVersionState(buffer->getRHIResource());
            if (ver == nullptr || ver->getNativeObject() == nullptr)
            {
                return nil;
            }
            outOffset = ver->getNativeOffset();
            outLogical = (ver->getLogicalSize() > 0) ? ver->getLogicalSize() : buffer->getGPUSizeInBytes();
            return (__bridge id<MTLBuffer>)ver->getNativeObject();
        }

        id<MTLTexture> NativeTexture(RenderBuffer *buffer)
        {
            if (buffer == nullptr || buffer->getRHIResource() == nullptr)
            {
                return nil;
            }
            void *native = buffer->getRHIResource()->getNativeObject();
            return (native != nullptr) ? (__bridge id<MTLTexture>)native : nil;
        }

        const char *kClearRawMSL =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "kernel void main0(device uint *dst [[buffer(0)]], constant uint4 &value [[buffer(1)]],\n"
            "    constant uint &count [[buffer(2)]], uint id [[thread_position_in_grid]])\n"
            "{\n"
            "    if (id < count) dst[id] = value[id & 3];\n"
            "}\n";

        const char *kClearTex2DFloatMSL =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "kernel void main0(texture2d<float, access::write> dst [[texture(0)]], constant float4 &value [[buffer(0)]],\n"
            "    uint2 gid [[thread_position_in_grid]])\n"
            "{\n"
            "    if (gid.x < dst.get_width() && gid.y < dst.get_height()) dst.write(value, gid);\n"
            "}\n";

        const char *kClearTex2DUintMSL =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "kernel void main0(texture2d<uint, access::write> dst [[texture(0)]], constant uint4 &value [[buffer(0)]],\n"
            "    uint2 gid [[thread_position_in_grid]])\n"
            "{\n"
            "    if (gid.x < dst.get_width() && gid.y < dst.get_height()) dst.write(value, gid);\n"
            "}\n";
    }

    RHIShaderPtr MetalContext::createComputeShader(ShaderVariant *shader)
    {
        if (!mCapabilities.supportsCompute)
        {
            T3D_RHI_UNSUPPORTED_PTR(supportsCompute);
        }
        if (shader == nullptr || shader->getShaderStage() != SHADER_STAGE::kCompute)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "createComputeShader: invalid shader or stage mismatch !");
            return nullptr;
        }
        uint64_t fnId = 0;
        TResult err = T3D_OK;
        id<MTLFunction> fn = mImpl->compileMSLFunction(shader, MTLFunctionTypeKernel, &fnId, &err);
        if (fn == nil)
        {
            return nullptr;
        }

        size_t codeLen = 0;
        const char *code = shader->getBytesCode(codeLen);
        MetalMSLReflectionDetail detail;
        const TResult reflectRet = reflectMetalMSLDetail(code, codeLen, SHADER_STAGE::kCompute, detail);
        if (T3D_FAILED(reflectRet))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createComputeShader: MSL reflection failed for compute entry !");
            return nullptr;
        }

        NSError *psoError = nil;
        MTLComputePipelineReflection *psoReflect = nil;
        id<MTLComputePipelineState> pso = nil;
#if defined(DEBUG) || defined(_DEBUG)
        pso = [mImpl->device newComputePipelineStateWithFunction:fn
            options:MTLPipelineOptionBufferTypeInfo
            reflection:&psoReflect
            error:&psoError];
#else
        pso = [mImpl->device newComputePipelineStateWithFunction:fn error:&psoError];
#endif
        if (pso == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createComputeShader: failed to create compute PSO for '%s': %s",
                detail.entryName.c_str(),
                psoError != nil ? [[psoError localizedDescription] UTF8String] : "unknown");
            return nullptr;
        }

        MetalComputeShaderPtr metalShader = MetalComputeShader::create();
        metalShader->setNativeObject((__bridge void *)fn);
        metalShader->setFunctionId(fnId);
        metalShader->setSourceCode(code, codeLen);
        metalShader->setShaderStage(SHADER_STAGE::kCompute);
        metalShader->setPipelineState((__bridge void *)pso);
        metalShader->setMaxTotalThreadsPerThreadgroup(static_cast<uint32_t>(pso.maxTotalThreadsPerThreadgroup));
        metalShader->setStaticThreadgroupMemory(static_cast<uint32_t>(pso.staticThreadgroupMemoryLength));
        PopulateShaderTextureSlots(metalShader.get(), code, codeLen, SHADER_STAGE::kCompute);

        uint32_t gx = 0, gy = 0, gz = 0;
        shader->getThreadGroupSize(gx, gy, gz);
        metalShader->setThreadGroupSize(gx, gy, gz);
        mImpl->diagnostics.computeShaderCreations++;
        mImpl->diagnostics.computePsoCreations++;
        return metalShader;
    }

    TResult MetalContext::setComputeShader(ShaderVariant *shader)
    {
        if (!mCapabilities.supportsCompute)
        {
            T3D_RHI_UNSUPPORTED(supportsCompute);
        }
        if (shader == nullptr)
        {
            mImpl->cs = nullptr;
            mImpl->csBoundInvalid = false;
            return T3D_OK;
        }
        MetalComputeShader *cs = static_cast<MetalComputeShader *>(shader->getRHIShader());
        if (cs == nullptr || cs->getNativeObject() == nullptr || cs->getPipelineState() == nullptr)
        {
            mImpl->cs = nullptr;
            mImpl->csBoundInvalid = true;
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setComputeShader: compute shader has no valid PSO !");
            return T3D_ERR_INVALID_POINTER;
        }
        uint32_t gx = 0, gy = 0, gz = 0;
        shader->getThreadGroupSize(gx, gy, gz);
        if (gx != 0 && gy != 0 && gz != 0)
        {
            cs->setThreadGroupSize(gx, gy, gz);
        }
        mImpl->cs = cs;
        mImpl->csBoundInvalid = false;
        mImpl->csBindings.markBoundDirty();
        return T3D_OK;
    }

    TResult MetalContext::setCSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers,
        const ConstantBufferRanges &ranges)
    {
        if (!mCapabilities.supportsCompute)
        {
            T3D_RHI_UNSUPPORTED(supportsCompute);
        }
        return stageSetConstantBuffers(mImpl->csBindings, mCapabilities, "setCSConstantBuffers",
            startSlot, buffers, ranges);
    }

    TResult MetalContext::setCSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers,
        const TextureSubresources &subresources)
    {
        if (!mCapabilities.supportsCompute)
        {
            T3D_RHI_UNSUPPORTED(supportsCompute);
        }
        return stageSetTextures(mImpl->csBindings, mImpl->cs.get(), mImpl->diagnostics, mImpl->faultInject,
            "setCSPixelBuffers", "CS", startSlot, buffers, subresources);
    }

    TResult MetalContext::setCSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        if (!mCapabilities.supportsCompute)
        {
            T3D_RHI_UNSUPPORTED(supportsCompute);
        }
        return stageSetSamplers(mImpl->csBindings, "setCSSamplers", startSlot, samplers);
    }

    RHIStructuredBufferPtr MetalContext::createStructuredBuffer(StructuredBuffer *buffer)
    {
        if (!mCapabilities.supportsStructuredBuffer)
        {
            T3D_RHI_UNSUPPORTED_PTR(supportsStructuredBuffer);
        }
        auto reject = [this]() -> RHIStructuredBufferPtr {
            mImpl->diagnostics.structuredBufferRejectedCalls++;
            return nullptr;
        };
        if (buffer == nullptr)
        {
            return reject();
        }

        const StructuredBufferDesc &desc = buffer->getDescriptor();
        const uint32_t gpuAccess = buffer->getGPUAccess();
        if ((gpuAccess & kGPUUnorderedAccess) != 0 && buffer->getUsage() != Usage::kStatic)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createStructuredBuffer: UAV structured buffer requires Usage::kStatic !");
            return reject();
        }

        if (desc.kind == StructuredBufferKind::kStructured)
        {
            if (desc.elementSize == 0 || (desc.elementSize % 4) != 0)
            {
                return reject();
            }
        }
        else if (desc.kind == StructuredBufferKind::kByteAddress)
        {
            if (desc.elementSize != 4)
            {
                return reject();
            }
        }
        else if (desc.kind == StructuredBufferKind::kTyped)
        {
            const uint32_t bpp = PixelFormatUtil::getBytesPerPixel(desc.format);
            if (bpp == 0 || desc.elementSize != bpp
                || (mCapabilities.getFormatSupport(desc.format) & kFormatSupportTypedBuffer) == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "createStructuredBuffer: typed format [%s] is unsupported or elementSize mismatch !",
                    PixelFormatUtil::getName(desc.format));
                return reject();
            }
        }

        size_t byteSize = 0;
        if (MulWouldOverflow(desc.elementSize, desc.elementCount, byteSize) || byteSize == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "createStructuredBuffer: size overflow or zero !");
            return reject();
        }
        if (mImpl->device != nil && byteSize > static_cast<size_t>([mImpl->device maxBufferLength]))
        {
            return reject();
        }

        const Buffer &init = buffer->getBuffer();
        const void *initData = (init.Data != nullptr && init.DataSize > 0) ? init.Data : nullptr;
        if (initData != nullptr && init.DataSize < byteSize)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createStructuredBuffer: initial data (%zu) smaller than GPU size (%zu) !",
                init.DataSize, byteSize);
            return reject();
        }

        id<MTLBuffer> native = mImpl->createMTLBuffer(byteSize, initData);
        if (native == nil)
        {
            return reject();
        }

        MetalStructuredBufferPtr metalBuffer = MetalStructuredBuffer::create();
        metalBuffer->setLogicalSize(byteSize);
        metalBuffer->setNativeObject((__bridge void *)native);
        metalBuffer->setKind(desc.kind);
        metalBuffer->setElementSize(desc.elementSize);
        metalBuffer->setElementCount(desc.elementCount);
        metalBuffer->setFormat(desc.format);
        metalBuffer->setHasCounter(desc.hasCounter);
        metalBuffer->setAppendConsume(desc.isAppendConsume);
        if (buffer->hasUAVCounter())
        {
            uint32_t zero = 0;
            id<MTLBuffer> counter = mImpl->createMTLBuffer(sizeof(uint32_t), &zero);
            if (counter == nil)
            {
                return reject();
            }
            metalBuffer->setCounterNative((__bridge void *)counter);
        }
        mImpl->diagnostics.structuredBufferCreations++;
        return metalBuffer;
    }

    static TResult stageSetStructuredBuffers(StageBindings &bindings, const RHICapabilities &caps,
        const char *funcName, uint32_t startSlot, const ShaderResourceBuffers &buffers)
    {
        if (!caps.supportsStructuredBuffer)
        {
            return T3D_ERR_NOT_IMPLEMENT;
        }
        if (startSlot > kMetalMaxStructuredBufferSlots
            || buffers.size() > kMetalMaxStructuredBufferSlots - startSlot)
        {
            return T3D_ERR_OUT_OF_BOUND;
        }
        for (size_t i = 0; i < buffers.size(); ++i)
        {
            if (buffers[i] == nullptr)
            {
                continue;
            }
            const uint32_t gpuAccess = buffers[i]->getGPUAccess();
            const auto type = buffers[i]->getType();
            const bool isSB = (type == RenderResource::Type::kStructuredBuffer);
            const bool isVBIB = (type == RenderResource::Type::kVertexBuffer
                || type == RenderResource::Type::kIndexBuffer);
            if ((!isSB && !isVBIB) || (isVBIB && (gpuAccess & kGPUShaderResource) == 0)
                || buffers[i]->getRHIResource() == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "%s: slot %u is not a structured SRV resource !",
                    funcName, startSlot + static_cast<uint32_t>(i));
                return T3D_ERR_INVALID_PARAM;
            }
        }
        for (size_t i = 0; i < buffers.size(); ++i)
        {
            const uint32_t slot = startSlot + static_cast<uint32_t>(i);
            bindings.srvBuf[slot].resource = buffers[i];
            bindings.srvBufDirtyMask |= (1u << slot);
        }
        return T3D_OK;
    }

    TResult MetalContext::setVSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers)
    {
        return stageSetStructuredBuffers(mImpl->vsBindings, mCapabilities, "setVSStructuredBuffers",
            startSlot, buffers);
    }

    TResult MetalContext::setPSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers)
    {
        return stageSetStructuredBuffers(mImpl->psBindings, mCapabilities, "setPSStructuredBuffers",
            startSlot, buffers);
    }

    TResult MetalContext::setCSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers)
    {
        return stageSetStructuredBuffers(mImpl->csBindings, mCapabilities, "setCSStructuredBuffers",
            startSlot, buffers);
    }

    TResult MetalContext::setCSUnorderedAccessBuffers(uint32_t startSlot, const UnorderedAccessBuffers &buffers,
        const UAVInitialCounts &initialCounts, const TextureSubresources &subresources)
    {
        if (!mCapabilities.supportsUnorderedAccess)
        {
            T3D_RHI_UNSUPPORTED(supportsUnorderedAccess);
        }
        auto reject = [this](TResult err) -> TResult {
            mImpl->diagnostics.uavRejectedCalls++;
            return err;
        };
        if (startSlot > mCapabilities.maxUnorderedAccessSlots
            || buffers.size() > mCapabilities.maxUnorderedAccessSlots - startSlot)
        {
            return reject(T3D_ERR_INVALID_PARAM);
        }
        if ((!initialCounts.empty() && initialCounts.size() != buffers.size())
            || (!subresources.empty() && subresources.size() != buffers.size()))
        {
            return reject(T3D_ERR_INVALID_PARAM);
        }

        std::vector<UAVSlot> staged(buffers.size());
        for (size_t i = 0; i < buffers.size(); ++i)
        {
            const uint32_t slot = startSlot + static_cast<uint32_t>(i);
            UAVSlot next {};
            next.initialCount = initialCounts.empty() ? kKeepUAVCounter : initialCounts[i];
            next.subresource = subresources.empty() ? TextureSubresource{} : subresources[i];
            if (buffers[i] == nullptr)
            {
                staged[i] = next;
                continue;
            }
            if (buffers[i]->getRHIResource() == nullptr
                || (buffers[i]->getGPUAccess() & kGPUUnorderedAccess) == 0
                || buffers[i]->getUsage() != Usage::kStatic)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "setCSUnorderedAccessBuffers: slot %u is not a valid static UAV !", slot);
                return reject(T3D_ERR_INVALID_PARAM);
            }

            const auto type = buffers[i]->getType();
            const bool isTexture = (type == RenderResource::Type::kPixelBuffer1D
                || type == RenderResource::Type::kPixelBuffer2D
                || type == RenderResource::Type::kPixelBuffer3D
                || type == RenderResource::Type::kPixelBufferCubemap);
            if (isTexture)
            {
                if (slot >= mCapabilities.maxImageUnorderedAccessSlots)
                {
                    return reject(T3D_ERR_INVALID_PARAM);
                }
                if (next.subresource.mipCount != 0 && next.subresource.mipCount != 1)
                {
                    return reject(T3D_ERR_INVALID_PARAM);
                }
                id<MTLTexture> baseTex = NativeTexture(buffers[i]);
                if (baseTex == nil)
                {
                    return reject(T3D_ERR_INVALID_POINTER);
                }
                const uint32_t mip = next.subresource.mipLevel;
                if (mip >= baseTex.mipmapLevelCount)
                {
                    return reject(T3D_ERR_INVALID_PARAM);
                }
                TextureSubresource uavSub = next.subresource;
                if (uavSub.mipCount == 0)
                {
                    uavSub.mipCount = 1;
                }
                id<MTLTexture> view = nil;
                TResult viewRet = ResolveOrCreateSRVTextureView(
                    buffers[i]->getRHIResource(), baseTex, 0, uavSub,
                    "CS UAV", slot, mImpl->diagnostics, mImpl->faultInject, view);
                if (T3D_FAILED(viewRet) || view == nil)
                {
                    return reject(T3D_FAILED(viewRet) ? viewRet : T3D_ERR_METAL_TEXTURE);
                }
                next.resolvedTex = view;
            }
            else
            {
                if (!IsDefaultSubresource(next.subresource) && !subresources.empty())
                {
                    return reject(T3D_ERR_INVALID_PARAM);
                }
                if (type == RenderResource::Type::kStructuredBuffer)
                {
                    auto *sb = static_cast<StructuredBuffer *>(buffers[i].get());
                    if (sb->getDescriptor().kind == StructuredBufferKind::kTyped
                        && slot >= mCapabilities.maxImageUnorderedAccessSlots)
                    {
                        return reject(T3D_ERR_INVALID_PARAM);
                    }
                    if (sb->hasUAVCounter() && slot >= mCapabilities.maxCounterUnorderedAccessSlots)
                    {
                        return reject(T3D_ERR_INVALID_PARAM);
                    }
                }
                size_t off = 0, logical = 0;
                if (NativeLinearBuffer(buffers[i], off, logical) == nil)
                {
                    return reject(T3D_ERR_INVALID_POINTER);
                }
            }

            for (uint32_t t = 0; t < kMetalMaxTextureSlots; ++t)
            {
                if (mImpl->csBindings.tex[t].resource.get() == buffers[i]->getRHIResource().get())
                {
                    const TextureSubresource &srvSub = mImpl->csBindings.tex[t].subresource;
                    const uint32_t uavMip = next.subresource.mipLevel;
                    const uint32_t srvMip0 = srvSub.mipLevel;
                    const uint32_t srvMip1 = srvMip0 + ((srvSub.mipCount == 0) ? 32u : srvSub.mipCount);
                    if (uavMip >= srvMip0 && uavMip < srvMip1)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "setCSUnorderedAccessBuffers: overlapping SRV/UAV mip on slot %u !", slot);
                        return reject(T3D_ERR_INVALID_PARAM);
                    }
                }
            }
            next.resource = buffers[i];
            staged[i] = next;
        }

        for (size_t i = 0; i < buffers.size(); ++i)
        {
            const uint32_t slot = startSlot + static_cast<uint32_t>(i);
            UAVSlot &dst = mImpl->csBindings.uav[slot];
            const bool keepCount = (staged[i].initialCount == kKeepUAVCounter);
            dst = staged[i];
            dst.wroteExplicitCount = false;
            if (!keepCount && dst.resource != nullptr
                && dst.resource->getType() == RenderResource::Type::kStructuredBuffer)
            {
                MetalStructuredBuffer *msb = static_cast<MetalStructuredBuffer *>(dst.resource->getRHIResource().get());
                if (msb != nullptr && msb->hasUAVCounter() && msb->getCounterNative() != nullptr)
                {
                    id<MTLBuffer> counter = (__bridge id<MTLBuffer>)msb->getCounterNative();
                    uint32_t *ptr = static_cast<uint32_t *>([counter contents]);
                    if (ptr != nullptr)
                    {
                        *ptr = staged[i].initialCount;
                    }
                    msb->setCounterWritten(true);
                    dst.wroteExplicitCount = true;
                }
            }
            mImpl->csBindings.uavDirtyMask |= (1u << slot);
        }
        mImpl->diagnostics.uavBinds++;
        return T3D_OK;
    }

    TResult MetalContext::ensureComputeEncoder()
    {
        if (mImpl == nullptr || mImpl->cmd == nil || !mImpl->frameActive)
        {
            return T3D_ERR_INVALID_POINTER;
        }
        TResult flushRet = flushPendingClears();
        if (T3D_FAILED(flushRet))
        {
            return flushRet;
        }
        if (mImpl->encoder != nil)
        {
            endEncoder();
        }
        if (mImpl->computeEncoder == nil)
        {
            mImpl->computeEncoder = [mImpl->cmd computeCommandEncoder];
            if (mImpl->computeEncoder == nil)
            {
                return T3D_ERR_FAIL;
            }
            mImpl->diagnostics.computeEncoderCreations++;
            mImpl->csBindings.markBoundDirty();
        }
        return T3D_OK;
    }

    TResult MetalContext::flushComputeBindings()
    {
        if (mImpl->computeEncoder == nil || mImpl->cs == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }
        id<MTLComputeCommandEncoder> enc = mImpl->computeEncoder;
        id<MTLComputePipelineState> pso = (__bridge id<MTLComputePipelineState>)mImpl->cs->getPipelineState();
        [enc setComputePipelineState:pso];
        const MetalStageBindingMap &map = mImpl->cs->getBindingMap();

        for (uint32_t i = 0; i < kMetalMaxConstantBufferSlots; ++i)
        {
            if (!map.cb[i].bound)
            {
                continue;
            }
            const CBSlot &cbs = mImpl->csBindings.cb[i];
            if (cbs.resource == nullptr)
            {
                [enc setBuffer:nil offset:0 atIndex:map.cb[i].metalIndex];
                continue;
            }
            id<MTLBuffer> buf = (__bridge id<MTLBuffer>)cbs.resource->getNativeObject();
            [enc setBuffer:buf
                    offset:static_cast<NSUInteger>(cbs.resource->getNativeOffset() + cbs.offset)
                   atIndex:map.cb[i].metalIndex];
            mImpl->markBufferUsedInCurrentFrame(cbs.resource->getVersionState());
        }

        for (uint32_t i = 0; i < kMetalMaxStructuredBufferSlots; ++i)
        {
            if (!map.srvBuffer[i].bound)
            {
                continue;
            }
            RenderBuffer *rb = mImpl->csBindings.srvBuf[i].resource.get();
            if (rb == nullptr)
            {
                [enc setBuffer:nil offset:0 atIndex:map.srvBuffer[i].metalIndex];
                continue;
            }
            size_t off = 0, logical = 0;
            id<MTLBuffer> buf = NativeLinearBuffer(rb, off, logical);
            if (buf == nil)
            {
                return T3D_ERR_METAL_BUFFER;
            }
            [enc setBuffer:buf offset:static_cast<NSUInteger>(off) atIndex:map.srvBuffer[i].metalIndex];
            MetalBufferVersionState *ver = GetLinearBufferVersionState(rb->getRHIResource());
            if (ver != nullptr)
            {
                mImpl->markBufferUsedInCurrentFrame(*ver);
            }
        }

        for (uint32_t i = 0; i < kMetalMaxTextureSlots; ++i)
        {
            if (!map.srvTexture[i].bound)
            {
                continue;
            }
            [enc setTexture:mImpl->csBindings.tex[i].resolvedTex atIndex:map.srvTexture[i].metalIndex];
            if (mImpl->csBindings.tex[i].resolvedTex != nil)
            {
                mImpl->retainTextureInCurrentFrame(mImpl->csBindings.tex[i].resolvedTex);
            }
        }

        for (uint32_t i = 0; i < kMetalMaxSamplerSlots; ++i)
        {
            if (!map.sampler[i].bound)
            {
                continue;
            }
            [enc setSamplerState:mImpl->csBindings.sampler[i] atIndex:map.sampler[i].metalIndex];
        }

        for (uint32_t i = 0; i < kMetalMaxUnorderedAccessSlots; ++i)
        {
            if (!map.uav[i].bound)
            {
                continue;
            }
            const UAVSlot &u = mImpl->csBindings.uav[i];
            if (map.uav[i].isTexture)
            {
                [enc setTexture:u.resolvedTex atIndex:map.uav[i].metalIndex];
                if (u.resolvedTex != nil)
                {
                    mImpl->retainTextureInCurrentFrame(u.resolvedTex);
                }
            }
            else
            {
                if (u.resource == nullptr)
                {
                    [enc setBuffer:nil offset:0 atIndex:map.uav[i].metalIndex];
                }
                else
                {
                    size_t off = 0, logical = 0;
                    id<MTLBuffer> buf = NativeLinearBuffer(u.resource.get(), off, logical);
                    if (buf == nil)
                    {
                        return T3D_ERR_METAL_BUFFER;
                    }
                    [enc setBuffer:buf offset:static_cast<NSUInteger>(off) atIndex:map.uav[i].metalIndex];
                }
            }
            if (map.uav[i].hasCounter && u.resource != nullptr
                && u.resource->getType() == RenderResource::Type::kStructuredBuffer)
            {
                MetalStructuredBuffer *msb = static_cast<MetalStructuredBuffer *>(u.resource->getRHIResource().get());
                if (msb != nullptr && msb->getCounterNative() != nullptr)
                {
                    [enc setBuffer:(__bridge id<MTLBuffer>)msb->getCounterNative()
                            offset:0
                           atIndex:map.uav[i].counterMetalIndex];
                }
            }
        }
        return T3D_OK;
    }

    static TResult validateDispatchGroups(const RHICapabilities &caps, MetalComputeShader *cs,
        uint32_t gx, uint32_t gy, uint32_t gz)
    {
        if (cs == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }
        uint32_t tx = 0, ty = 0, tz = 0;
        cs->getThreadGroupSize(tx, ty, tz);
        if (tx == 0 || ty == 0 || tz == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "dispatch: missing or zero thread group size !");
            return T3D_ERR_INVALID_PARAM;
        }
        if (gx == 0 || gy == 0 || gz == 0
            || gx > caps.maxDispatchGroupCount[0]
            || gy > caps.maxDispatchGroupCount[1]
            || gz > caps.maxDispatchGroupCount[2])
        {
            return T3D_ERR_INVALID_PARAM;
        }
        if (tx > caps.maxComputeGroupSize[0] || ty > caps.maxComputeGroupSize[1] || tz > caps.maxComputeGroupSize[2])
        {
            return T3D_ERR_INVALID_PARAM;
        }
        const uint64_t threads = static_cast<uint64_t>(tx) * ty * tz;
        if (cs->getMaxTotalThreadsPerThreadgroup() != 0 && threads > cs->getMaxTotalThreadsPerThreadgroup())
        {
            return T3D_ERR_INVALID_PARAM;
        }
        if (cs->getStaticThreadgroupMemory() > caps.maxComputeSharedMemory)
        {
            return T3D_ERR_INVALID_PARAM;
        }
        return T3D_OK;
    }

    TResult MetalContext::dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ)
    {
        if (!mCapabilities.supportsCompute)
        {
            T3D_RHI_UNSUPPORTED(supportsCompute);
        }
        if (mImpl->csBoundInvalid || mImpl->cs == nullptr)
        {
            mImpl->diagnostics.computeRejectedCalls++;
            return T3D_ERR_INVALID_POINTER;
        }
        TResult check = validateDispatchGroups(mCapabilities, mImpl->cs.get(),
            groupCountX, groupCountY, groupCountZ);
        if (T3D_FAILED(check))
        {
            mImpl->diagnostics.computeRejectedCalls++;
            return check;
        }
        TResult encRet = ensureComputeEncoder();
        if (T3D_FAILED(encRet))
        {
            return encRet;
        }
        TResult bindRet = flushComputeBindings();
        if (T3D_FAILED(bindRet))
        {
            return bindRet;
        }
        uint32_t tx = 0, ty = 0, tz = 0;
        mImpl->cs->getThreadGroupSize(tx, ty, tz);
        [mImpl->computeEncoder dispatchThreadgroups:MTLSizeMake(groupCountX, groupCountY, groupCountZ)
            threadsPerThreadgroup:MTLSizeMake(tx, ty, tz)];
        mImpl->diagnostics.computeDispatches++;
        return T3D_OK;
    }

    TResult MetalContext::dispatchIndirect(RenderBuffer *argsBuffer, size_t argsOffset)
    {
        if (!mCapabilities.supportsIndirectDispatch)
        {
            T3D_RHI_UNSUPPORTED(supportsIndirectDispatch);
        }
        if (argsBuffer == nullptr || argsBuffer->getRHIResource() == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }
        if ((argsBuffer->getGPUAccess() & kGPUIndirectArgs) == 0 || (argsOffset % 4) != 0)
        {
            return T3D_ERR_INVALID_PARAM;
        }
        size_t off = 0, logical = 0;
        id<MTLBuffer> buf = NativeLinearBuffer(argsBuffer, off, logical);
        if (buf == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }
        if (argsOffset > logical || logical - argsOffset < 12)
        {
            return T3D_ERR_OUT_OF_BOUND;
        }
        if (mImpl->csBoundInvalid || mImpl->cs == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }
        uint32_t tx = 0, ty = 0, tz = 0;
        mImpl->cs->getThreadGroupSize(tx, ty, tz);
        if (tx == 0 || ty == 0 || tz == 0)
        {
            return T3D_ERR_INVALID_PARAM;
        }
        TResult encRet = ensureComputeEncoder();
        if (T3D_FAILED(encRet))
        {
            return encRet;
        }
        TResult bindRet = flushComputeBindings();
        if (T3D_FAILED(bindRet))
        {
            return bindRet;
        }
        [mImpl->computeEncoder dispatchThreadgroupsWithIndirectBuffer:buf
            indirectBufferOffset:static_cast<NSUInteger>(off + argsOffset)
            threadsPerThreadgroup:MTLSizeMake(tx, ty, tz)];
        mImpl->diagnostics.computeIndirectDispatches++;
        return T3D_OK;
    }

    TResult MetalContext::uavBarrier(const UnorderedAccessBuffers &buffers)
    {
        if (!mCapabilities.supportsUnorderedAccess)
        {
            T3D_RHI_UNSUPPORTED(supportsUnorderedAccess);
        }
        if (mImpl->computeEncoder != nil)
        {
            [mImpl->computeEncoder memoryBarrierWithScope:(MTLBarrierScopeBuffers | MTLBarrierScopeTextures)];
        }
        else
        {
            endEncoder();
        }
        (void)buffers;
        mImpl->diagnostics.uavBarriers++;
        return T3D_OK;
    }

    TResult MetalContext::copyStructureCount(RenderBuffer *dstBuffer, size_t dstOffset, RenderBuffer *srcBuffer)
    {
        if (!mCapabilities.supportsAppendConsumeBuffer)
        {
            T3D_RHI_UNSUPPORTED(supportsAppendConsumeBuffer);
        }
        auto reject = [this](TResult err) -> TResult {
            mImpl->diagnostics.structureCountRejectedCalls++;
            return err;
        };
        if (dstBuffer == nullptr || srcBuffer == nullptr
            || dstBuffer->getRHIResource() == nullptr || srcBuffer->getRHIResource() == nullptr)
        {
            return reject(T3D_ERR_INVALID_POINTER);
        }
        if (srcBuffer->getType() != RenderResource::Type::kStructuredBuffer
            || !static_cast<StructuredBuffer *>(srcBuffer)->hasUAVCounter())
        {
            return reject(T3D_ERR_INVALID_PARAM);
        }
        if ((dstOffset % 4) != 0)
        {
            return reject(T3D_ERR_INVALID_PARAM);
        }
        size_t dstOff = 0, dstLogical = 0;
        id<MTLBuffer> dstNative = NativeLinearBuffer(dstBuffer, dstOff, dstLogical);
        MetalStructuredBuffer *srcSB = static_cast<MetalStructuredBuffer *>(srcBuffer->getRHIResource().get());
        if (dstNative == nil || srcSB == nullptr || srcSB->getCounterNative() == nullptr)
        {
            return reject(T3D_ERR_INVALID_POINTER);
        }
        if (dstOffset > dstLogical || dstLogical - dstOffset < 4)
        {
            return reject(T3D_ERR_OUT_OF_BOUND);
        }

        endEncoder();
        id<MTLBlitCommandEncoder> blit = nil;
        bool ownCmd = false;
        id<MTLCommandBuffer> cmd = mImpl->cmd;
        if (cmd == nil || !mImpl->frameActive)
        {
            cmd = [mImpl->queue commandBuffer];
            ownCmd = true;
        }
        blit = [cmd blitCommandEncoder];
        if (blit == nil)
        {
            return reject(T3D_ERR_FAIL);
        }
        [blit copyFromBuffer:(__bridge id<MTLBuffer>)srcSB->getCounterNative()
                sourceOffset:0
                    toBuffer:dstNative
           destinationOffset:static_cast<NSUInteger>(dstOff + dstOffset)
                        size:4];
        [blit endEncoding];
        if (ownCmd)
        {
            [cmd commit];
            [cmd waitUntilCompleted];
        }
        mImpl->diagnostics.structureCountCopies++;
        return T3D_OK;
    }

    TResult MetalContext::clearUnorderedAccess(RenderBuffer *buffer, const uint32_t value[4])
    {
        return clearUnorderedAccessImpl(buffer, value, nullptr, false);
    }

    TResult MetalContext::clearUnorderedAccess(RenderBuffer *buffer, const float value[4])
    {
        return clearUnorderedAccessImpl(buffer, nullptr, value, true);
    }

    TResult MetalContext::clearUnorderedAccessImpl(RenderBuffer *buffer, const uint32_t *uvalue,
        const float *fvalue, bool asFloat)
    {
        if (!mCapabilities.supportsUnorderedAccessClear)
        {
            T3D_RHI_UNSUPPORTED(supportsUnorderedAccessClear);
        }
        auto reject = [this](TResult err) -> TResult {
            mImpl->diagnostics.uavClearRejectedCalls++;
            return err;
        };
        if ((asFloat && fvalue == nullptr) || (!asFloat && uvalue == nullptr))
        {
            return reject(T3D_ERR_INVALID_PARAM);
        }
        UAVClearTarget target;
        if (!mCapabilities.checkClearUnorderedAccess(LOG_TAG_METALRENDERER, "clearUnorderedAccess",
            buffer, asFloat, target))
        {
            return reject(T3D_ERR_INVALID_PARAM);
        }

        MetalComputeShaderPtr savedCS = mImpl->cs;
        StageBindings savedCSBindings = mImpl->csBindings;

        const char *src = target.texture ? (asFloat ? kClearTex2DFloatMSL : kClearTex2DUintMSL) : kClearRawMSL;
        const std::string key = std::string(target.texture ? "tex" : "raw") + (asFloat ? "f" : "u");
        id<MTLComputePipelineState> pso = nil;
        auto it = mImpl->clearPsoCache.find(key);
        if (it != mImpl->clearPsoCache.end())
        {
            pso = it->second;
        }
        else
        {
            NSError *err = nil;
            id<MTLLibrary> lib = [mImpl->device newLibraryWithSource:[NSString stringWithUTF8String:src]
                options:nil error:&err];
            id<MTLFunction> fn = (lib != nil) ? [lib newFunctionWithName:@"main0"] : nil;
            pso = (fn != nil) ? [mImpl->device newComputePipelineStateWithFunction:fn error:&err] : nil;
            if (pso == nil)
            {
                mImpl->cs = savedCS;
                mImpl->csBindings = savedCSBindings;
                return reject(T3D_ERR_METAL_PSO);
            }
            mImpl->clearPsoCache.emplace(key, pso);
        }

        TResult encRet = ensureComputeEncoder();
        if (T3D_FAILED(encRet))
        {
            mImpl->cs = savedCS;
            mImpl->csBindings = savedCSBindings;
            return reject(encRet);
        }
        id<MTLComputeCommandEncoder> enc = mImpl->computeEncoder;
        [enc setComputePipelineState:pso];

        if (!target.texture)
        {
            size_t off = 0, logical = 0;
            id<MTLBuffer> dst = NativeLinearBuffer(buffer, off, logical);
            if (dst == nil || (logical % 4) != 0)
            {
                mImpl->cs = savedCS;
                mImpl->csBindings = savedCSBindings;
                return reject(T3D_ERR_INVALID_PARAM);
            }
            uint32_t pattern[4] = {0, 0, 0, 0};
            if (asFloat)
            {
                memcpy(pattern, fvalue, sizeof(pattern));
            }
            else
            {
                memcpy(pattern, uvalue, sizeof(pattern));
            }
            uint32_t count = static_cast<uint32_t>(logical / 4);
            [enc setBuffer:dst offset:static_cast<NSUInteger>(off) atIndex:0];
            [enc setBytes:pattern length:sizeof(pattern) atIndex:1];
            [enc setBytes:&count length:sizeof(count) atIndex:2];
            const uint32_t groups = (count + 63u) / 64u;
            [enc dispatchThreadgroups:MTLSizeMake(groups == 0 ? 1 : groups, 1, 1)
                threadsPerThreadgroup:MTLSizeMake(64, 1, 1)];
        }
        else
        {
            id<MTLTexture> tex = NativeTexture(buffer);
            if (tex == nil)
            {
                mImpl->cs = savedCS;
                mImpl->csBindings = savedCSBindings;
                return reject(T3D_ERR_INVALID_POINTER);
            }
            [enc setTexture:tex atIndex:0];
            if (asFloat)
            {
                [enc setBytes:fvalue length:sizeof(float) * 4 atIndex:0];
            }
            else
            {
                [enc setBytes:uvalue length:sizeof(uint32_t) * 4 atIndex:0];
            }
            const uint32_t w = static_cast<uint32_t>(tex.width);
            const uint32_t h = static_cast<uint32_t>(tex.height);
            [enc dispatchThreadgroups:MTLSizeMake((w + 7u) / 8u, (h + 7u) / 8u, 1)
                threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
        }

        [enc memoryBarrierWithScope:(MTLBarrierScopeBuffers | MTLBarrierScopeTextures)];
        mImpl->cs = savedCS;
        mImpl->csBindings = savedCSBindings;
        mImpl->csBindings.markBoundDirty();
        mImpl->diagnostics.uavClears++;
        return T3D_OK;
    }

    TResult MetalContext::renderIndexedIndirect(RenderBuffer *, size_t) { T3D_RHI_UNSUPPORTED(supportsIndirectDraw); }
    TResult MetalContext::renderIndirect(RenderBuffer *, size_t) { T3D_RHI_UNSUPPORTED(supportsIndirectDraw); }

    //--------------------------------------------------------------------------

    TResult MetalContext::compileShader(ShaderVariant *shader)
    {
        if (shader == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        MTLFunctionType expectedType = MTLFunctionTypeVertex;
        switch (shader->getShaderStage())
        {
        case SHADER_STAGE::kVertex:
            expectedType = MTLFunctionTypeVertex;
            break;
        case SHADER_STAGE::kPixel:
            expectedType = MTLFunctionTypeFragment;
            break;
        case SHADER_STAGE::kCompute:
            expectedType = MTLFunctionTypeKernel;
            break;
        case SHADER_STAGE::kHull:
        case SHADER_STAGE::kDomain:
        case SHADER_STAGE::kGeometry:
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "compileShader: shader stage %s is not supported on Metal !",
                GetStageName(shader->getShaderStage()));
            return T3D_ERR_NOT_IMPLEMENT;
        default:
            return T3D_ERR_INVALID_PARAM;
        }

        TResult err = T3D_OK;
        id<MTLFunction> fn = mImpl->compileMSLFunction(shader, expectedType, nullptr, &err);
        if (fn == nil)
        {
            return T3D_FAILED(err) ? err : T3D_ERR_METAL_SHADER;
        }

        size_t length = 0;
        const char *code = shader->getBytesCode(length);
        if (code != nullptr && !shader->hasCompiled())
        {
            shader->setBytesCode(code, length);
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setPrimitiveType(PrimitiveType primitive)
    {
        mImpl->primitive = primitive;
        return T3D_OK;
    }

    TResult MetalContext::render(uint32_t indexCount, uint32_t startIndex, uint32_t baseVertex)
    {
        return renderIndexedInstanced(indexCount, 1, startIndex, (int32_t)baseVertex, 0);
    }

    TResult MetalContext::render(uint32_t vertexCount, uint32_t startVertex)
    {
        return renderInstanced(vertexCount, 1, startVertex, 0);
    }

    TResult MetalContext::renderIndexedInstanced(uint32_t indexCount, uint32_t instanceCount,
        uint32_t startIndex, int32_t baseVertex, uint32_t startInstance)
    {
        TResult ret = validateDrawPreconditions(true);
        if (T3D_FAILED(ret))
        {
            mImpl->diagnostics.rejectedDraws++;
            return ret;
        }

        // 先按反射类型解析与校验 SRV（含同 Pass 写读冲突拦截与必要的独立 Resolve）
        ret = prepareAndValidateGraphicsSRVs();
        if (T3D_FAILED(ret))
        {
            mImpl->diagnostics.rejectedDraws++;
            return ret;
        }

        // 在打开编码器前先解析当前只读掩码对应的原生 DSS 变体，失败直接拒绝绘制，不回退可写 DSS
        {
            void *resolvedDSS = nullptr;
            uint32_t resolvedStencilRef = 0;
            ret = resolveActiveDepthStencilState(resolvedDSS, resolvedStencilRef);
            if (T3D_FAILED(ret) || resolvedDSS == nullptr)
            {
                mImpl->diagnostics.rejectedDraws++;
                return T3D_FAILED(ret) ? ret : T3D_ERR_METAL_PSO;
            }
        }

        // 再确保 encoder 创建（消费挂起清屏并按实际附件尺寸重算裁剪），不能因空裁剪丢弃整附件清屏
        ret = ensureEncoder();
        if (T3D_FAILED(ret))
        {
            mImpl->diagnostics.rejectedDraws++;
            return ret;
        }

        if (!mImpl->encoderDSSValid)
        {
            ret = applyEncoderState();
            if (T3D_FAILED(ret))
            {
                mImpl->diagnostics.rejectedDraws++;
                return ret;
            }
        }

        if (mImpl->scissorEmpty)
        {
            mImpl->diagnostics.skippedScissorDraws++;
            return T3D_OK;
        }

        ret = bindCurrentPipeline();
        if (T3D_FAILED(ret))
        {
            mImpl->diagnostics.rejectedDraws++;
            return ret;
        }

        ret = flushGraphicsBindings();
        if (T3D_FAILED(ret))
        {
            mImpl->diagnostics.rejectedDraws++;
            return ret;
        }

        // 每次索引绘制实时解析 IB 最新版本、分配基址与字节范围
        void *nativeIB = mImpl->ib->getNativeObject();
        if (nativeIB == nullptr)
        {
            mImpl->diagnostics.rejectedDraws++;
            return T3D_ERR_METAL_BUFFER;
        }
        id<MTLBuffer> indexBuffer = (__bridge id<MTLBuffer>)nativeIB;
        const MTLIndexType indexType = (mImpl->ib->getIndexType() == IndexType::E_IT_32BITS)
            ? MTLIndexTypeUInt32 : MTLIndexTypeUInt16;
        const uint64_t indexSize = (indexType == MTLIndexTypeUInt32) ? 4u : 2u;
        const uint64_t startByteOffset = static_cast<uint64_t>(startIndex) * indexSize;
        const uint64_t spanBytes = static_cast<uint64_t>(indexCount) * indexSize;
        const size_t baseOffset = mImpl->ib->getNativeOffset();
        const size_t logicalSize = mImpl->ib->getLogicalSize();
        const size_t nativeLen = static_cast<size_t>(indexBuffer.length);

        if ((logicalSize > 0 && (startByteOffset > logicalSize || spanBytes > logicalSize - startByteOffset))
            || baseOffset > nativeLen
            || startByteOffset > nativeLen - baseOffset
            || spanBytes > nativeLen - baseOffset - startByteOffset)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "renderIndexedInstanced: index range [byte %llu, +%llu) (base %zu) exceeds IB size (logical=%zu, native=%zu) !",
                (unsigned long long)startByteOffset, (unsigned long long)spanBytes,
                baseOffset, logicalSize, nativeLen);
            mImpl->diagnostics.rejectedDraws++;
            return T3D_ERR_OUT_OF_BOUND;
        }

        mImpl->markBufferUsedInCurrentFrame(mImpl->ib->getVersionState());

        [mImpl->encoder drawIndexedPrimitives:MetalMapPrimitive(mImpl->primitive)
            indexCount:indexCount
            indexType:indexType
            indexBuffer:indexBuffer
            indexBufferOffset:static_cast<NSUInteger>(baseOffset + startByteOffset)
            instanceCount:instanceCount
            baseVertex:baseVertex
            baseInstance:startInstance];
        mImpl->diagnostics.drawCalls++;
        if (mImpl->currentDrawHasSimultaneousReadOnlyDepthSRV)
        {
            mImpl->diagnostics.readOnlyDepthSimultaneousDraws++;
        }
        return T3D_OK;
    }

    TResult MetalContext::renderInstanced(uint32_t vertexCount, uint32_t instanceCount,
        uint32_t startVertex, uint32_t startInstance)
    {
        TResult ret = validateDrawPreconditions(false);
        if (T3D_FAILED(ret))
        {
            mImpl->diagnostics.rejectedDraws++;
            return ret;
        }

        // 先按反射类型解析与校验 SRV（含同 Pass 写读冲突拦截与必要的独立 Resolve）
        ret = prepareAndValidateGraphicsSRVs();
        if (T3D_FAILED(ret))
        {
            mImpl->diagnostics.rejectedDraws++;
            return ret;
        }

        // 在打开编码器前先解析当前只读掩码对应的原生 DSS 变体，失败直接拒绝绘制，不回退可写 DSS
        {
            void *resolvedDSS = nullptr;
            uint32_t resolvedStencilRef = 0;
            ret = resolveActiveDepthStencilState(resolvedDSS, resolvedStencilRef);
            if (T3D_FAILED(ret) || resolvedDSS == nullptr)
            {
                mImpl->diagnostics.rejectedDraws++;
                return T3D_FAILED(ret) ? ret : T3D_ERR_METAL_PSO;
            }
        }

        // 再确保 encoder 创建（消费挂起清屏并按实际附件尺寸重算裁剪），不能因空裁剪丢弃整附件清屏
        ret = ensureEncoder();
        if (T3D_FAILED(ret))
        {
            mImpl->diagnostics.rejectedDraws++;
            return ret;
        }

        if (!mImpl->encoderDSSValid)
        {
            ret = applyEncoderState();
            if (T3D_FAILED(ret))
            {
                mImpl->diagnostics.rejectedDraws++;
                return ret;
            }
        }

        if (mImpl->scissorEmpty)
        {
            mImpl->diagnostics.skippedScissorDraws++;
            return T3D_OK;
        }

        ret = bindCurrentPipeline();
        if (T3D_FAILED(ret))
        {
            mImpl->diagnostics.rejectedDraws++;
            return ret;
        }

        ret = flushGraphicsBindings();
        if (T3D_FAILED(ret))
        {
            mImpl->diagnostics.rejectedDraws++;
            return ret;
        }

        [mImpl->encoder drawPrimitives:MetalMapPrimitive(mImpl->primitive)
            vertexStart:startVertex
            vertexCount:vertexCount
            instanceCount:instanceCount
            baseInstance:startInstance];
        mImpl->diagnostics.drawCalls++;
        if (mImpl->currentDrawHasSimultaneousReadOnlyDepthSRV)
        {
            mImpl->diagnostics.readOnlyDepthSimultaneousDraws++;
        }
        return T3D_OK;
    }

    TResult MetalContext::reset()
    {
        // 1. 先按 2.1 落实旧目标清屏与旧 encoder；不在 reset 中提交整帧或提前释放在途数据
        endEncoder();
        TResult flushRet = flushPendingClears();
        if (T3D_FAILED(flushRet))
        {
            abortCurrentFrame();
        }

        // 2. 解除目标、附件、格式与采样状态
        mImpl->currentRT = nullptr;
        mImpl->currentRTInvalidatedByResize = false;
        for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
        {
            mImpl->currentColors[i] = nil;
            mImpl->currentResolves[i] = nil;
            mImpl->currentColorPBs[i] = nullptr;
            mImpl->currentColorLevels[i] = 0;
            mImpl->currentColorSlices[i] = 0;
            mImpl->activeColorResolvesInPass[i] = false;
            mImpl->colorFormats[i] = MTLPixelFormatInvalid;
        }
        mImpl->currentColorCount = 0;
        mImpl->currentDepth = nil;
        mImpl->currentDepthPB = nullptr;
        mImpl->currentDepthLevel = 0;
        mImpl->currentDepthSlice = 0;
        mImpl->currentDepthStencilReadOnly = kDepthStencilWritable;
        mImpl->encoderDSSValid = false;
        mImpl->currentDrawHasSimultaneousReadOnlyDepthSRV = false;
        mImpl->activeColorAttachmentCount = 0;
        mImpl->depthFormat = MTLPixelFormatInvalid;
        mImpl->stencilFormat = MTLPixelFormatInvalid;
        mImpl->activeSampleCount = 1;
        mImpl->activeTargetWidth = 0;
        mImpl->activeTargetHeight = 0;

        // 3. 清空管线状态、着色器、顶点声明、VB/IB 与 VS/PS Pending 绑定及 dirty mask
        mImpl->blendState = nullptr;
        mImpl->rasterState = nullptr;
        mImpl->depthState = nullptr;
        mImpl->depthStateBoundInvalid = false;
        mImpl->vertexDecl = nullptr;
        mImpl->vs = nullptr;
        mImpl->ps = nullptr;
        mImpl->vsBoundInvalid = false;
        mImpl->psBoundInvalid = false;
        mImpl->ib = nullptr;
        for (auto &slot : mImpl->vb)
        {
            slot = VBSlot{};
        }
        mImpl->vbDirtyMask = 0;
        mImpl->vsBindings.clearAll();
        mImpl->psBindings.clearAll();
        mImpl->csBindings.clearAll();
        mImpl->cs = nullptr;
        mImpl->csBoundInvalid = false;

        // 4. 恢复图元、视口、裁剪与 pending 清除标志；按 RHIContext::setBlendConstant 契约保留 blendConstant
        mImpl->primitive = PrimitiveType::kTriangleList;
        mImpl->viewport = Viewport{};
        mImpl->scissorX = 0;
        mImpl->scissorY = 0;
        mImpl->scissorWidth = 0;
        mImpl->scissorHeight = 0;
        mImpl->hasScissor = false;
        mImpl->scissorEmpty = false;
        mImpl->clearAllPendingClears();
        mImpl->clearDepth = 1.0;
        mImpl->clearStencil = 0;

        return flushRet;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::blitInternal(Texture *srcTexObj, RenderTarget *srcRTObj,
        Texture *dstTexObj, RenderTarget *dstRTObj,
        const Vector3 &srcOffset, const Vector3 &size, const Vector3 &dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        if (mImpl == nullptr || mImpl->device == nil || mImpl->queue == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        auto rejectBlit = [this](TResult err) -> TResult {
            mImpl->diagnostics.blitRejectedCalls++;
            return err;
        };

        if ((srcTexObj == nullptr && srcRTObj == nullptr)
            || (dstTexObj == nullptr && dstRTObj == nullptr))
        {
            return rejectBlit(T3D_ERR_INVALID_POINTER);
        }

        // 1. 严格校验坐标与尺寸为有限非负精确整数（拒绝 NaN / Inf / 小数 / 负数 / Z 非零）
        uint32_t srcX = 0, srcY = 0, srcZ = 0;
        uint32_t dstX = 0, dstY = 0, dstZ = 0;
        uint32_t sizeX = 0, sizeY = 0, sizeZ = 0;
        if (!ValidateFiniteNonNegativeInteger(srcOffset.x(), srcX)
            || !ValidateFiniteNonNegativeInteger(srcOffset.y(), srcY)
            || !ValidateFiniteNonNegativeInteger(srcOffset.z(), srcZ)
            || !ValidateFiniteNonNegativeInteger(dstOffset.x(), dstX)
            || !ValidateFiniteNonNegativeInteger(dstOffset.y(), dstY)
            || !ValidateFiniteNonNegativeInteger(dstOffset.z(), dstZ)
            || !ValidateFiniteNonNegativeInteger(size.x(), sizeX)
            || !ValidateFiniteNonNegativeInteger(size.y(), sizeY)
            || !ValidateFiniteNonNegativeInteger(size.z(), sizeZ))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "blit : srcOffset, size and dstOffset must be finite non-negative exact integers !");
            return rejectBlit(T3D_ERR_INVALID_PARAM);
        }
        if (srcZ != 0 || dstZ != 0 || sizeZ > 1)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "blit : Z offset must be 0 and Z size must be 0 or 1 on 2D/Array/Cube blit !");
            return rejectBlit(T3D_ERR_INVALID_PARAM);
        }

        // 2. 保留原始 Texture / RenderTarget 身份先走 Core 公共子资源预检
        TResult checkRet = RHICapabilities::checkBlitSubresources(LOG_TAG_METALRENDERER, "blit",
            srcTexObj, srcRTObj, dstTexObj, dstRTObj,
            srcOffset, size, dstOffset, srcSubresource, dstSubresource);
        if (T3D_FAILED(checkRet))
        {
            return rejectBlit(checkRet);
        }

        // 3. 安全解析源/目标端点（严禁跨类型强转，窗口取本帧已获取 drawable 的真实尺寸与格式）
        struct BlitEndpoint
        {
            id<MTLTexture>       tex {nil};
            MetalPixelBuffer2D  *pb2d {nullptr};
            MetalPixelBuffer2D  *needsResolvePB {nullptr};
            MetalWindow         *window {nullptr};
            TextureSubresource   effSub {};
            bool                 isWindow {false};
            bool                 canRenderTarget {false};
            bool                 framebufferOnly {false};
            bool                 isDepth {false};
            bool                 isInteger {false};
            bool                 isCompressed {false};
        };

        auto resolveEndpoint = [this](Texture *texObj, RenderTarget *rtObj,
            const TextureSubresource &sub, bool asSource, BlitEndpoint &out) -> TResult
        {
            out = BlitEndpoint{};
            out.effSub = sub;
            Texture *effectiveTex = texObj;

            if (rtObj != nullptr)
            {
                if (rtObj->getType() == RenderTarget::Type::E_RT_WINDOW)
                {
                    RenderWindow *rw = rtObj->getRenderWindow();
                    if (rw == nullptr || rw->getRHIRenderWindow() == nullptr)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "blit : %s render window has no RHI resource !", asSource ? "source" : "destination");
                        return T3D_ERR_INVALID_POINTER;
                    }
                    MetalWindow *rtWin = dynamic_cast<MetalWindow *>(rw->getRHIRenderWindow());
                    bool winTracked = (rtWin != nullptr && mImpl->window != nullptr && rtWin == mImpl->window.get());
                    if (!winTracked && rtWin != nullptr)
                    {
                        for (const auto &w : mImpl->framePresentedWindows)
                        {
                            if (w.get() == rtWin)
                            {
                                winTracked = true;
                                break;
                            }
                        }
                    }
                    if (rtWin == nullptr || !winTracked)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "blit : %s render window does not match active MetalContext window !",
                            asSource ? "source" : "destination");
                        return T3D_ERR_INVALID_PARAM;
                    }
                    if (!mImpl->frameActive || mImpl->cmd == nil)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "blit : window %s requires an active frame (beginRender/endRender) !",
                            asSource ? "source" : "destination");
                        return T3D_ERR_INVALID_PARAM;
                    }
                    // 绝不在 blit 中隐式 acquireDrawable，必须使用本帧已获取且未提交的 drawable
                    id<CAMetalDrawable> drawable = (__bridge id<CAMetalDrawable>)rtWin->getDrawable();
                    if (drawable == nil || drawable.texture == nil)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "blit : active window drawable is unavailable or already released !");
                        return T3D_ERR_METAL_DRAWABLE;
                    }
                    CAMetalLayer *layer = (__bridge CAMetalLayer *)rtWin->getLayer();
                    out.tex = drawable.texture;
                    out.window = rtWin;
                    out.isWindow = true;
                    out.canRenderTarget = true;
                    out.framebufferOnly = drawable.texture.framebufferOnly
                        || (layer != nil && layer.framebufferOnly);
                    out.isDepth = IsDepthPixelFormat(out.tex.pixelFormat);
                    out.isInteger = IsIntegerPixelFormat(out.tex.pixelFormat);
                    out.isCompressed = IsCompressedPixelFormat(out.tex.pixelFormat);
                    return T3D_OK;
                }

                if (rtObj->getNumOfRenderTextures() > 0 && rtObj->getRenderTexture() != nullptr)
                {
                    effectiveTex = rtObj->getRenderTexture().get();
                    if (out.effSub.isDefault())
                    {
                        out.effSub = rtObj->getColorSubresource(0);
                    }
                }
                else if (rtObj->getDepthStencil() != nullptr)
                {
                    effectiveTex = rtObj->getDepthStencil().get();
                    if (out.effSub.isDefault())
                    {
                        out.effSub = rtObj->getDepthStencilSubresource();
                    }
                }
                else
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "blit : %s render target has no color or depth attachment !",
                        asSource ? "source" : "destination");
                    return T3D_ERR_INVALID_POINTER;
                }
            }

            if (effectiveTex == nullptr || effectiveTex->getPixelBuffer() == nullptr
                || effectiveTex->getPixelBuffer()->getRHIResource() == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "blit : %s texture or pixel buffer RHI resource is null !",
                    asSource ? "source" : "destination");
                return T3D_ERR_INVALID_POINTER;
            }

            PixelBuffer *pb = effectiveTex->getPixelBuffer();
            if (!asSource && pb->getUsage() == Usage::kImmutable)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "blit : destination texture is Usage::kImmutable !");
                return T3D_ERR_INVALID_PARAM;
            }

            const RenderResource::Type pbType = pb->getType();
            if (pbType != RenderResource::Type::kPixelBuffer2D
                && pbType != RenderResource::Type::kPixelBufferCubemap)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "blit : unsupported %s texture dimension (1D/3D blit is not supported) !",
                    asSource ? "source" : "destination");
                return T3D_ERR_INVALID_PARAM;
            }

            RHIResource *rhiRes = pb->getRHIResource().get();
            if (rhiRes->getResourceType() == RHIResource::ResourceType::kPixelBuffer2D)
            {
                MetalPixelBuffer2D *pb2d = static_cast<MetalPixelBuffer2D *>(rhiRes);
                out.pb2d = pb2d;
                if (pb2d->isDescNativeMismatch())
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "blit : %s RenderTexture descriptor mismatches native MTLTexture after failed resize !",
                        asSource ? "source" : "destination");
                    return T3D_ERR_INVALID_PARAM;
                }
                id<MTLTexture> nativeTex = (__bridge id<MTLTexture>)pb2d->getNativeObject();
                if (nativeTex == nil)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "blit : %s 2D native MTLTexture is nil !", asSource ? "source" : "destination");
                    return T3D_ERR_METAL_TEXTURE;
                }

                const bool isMS = (nativeTex.sampleCount > 1 || pb2d->getSampleCount() > 1);
                if (!asSource)
                {
                    // 目标严禁是 MSAA 纹理，也绝不写入其 Resolve 副本
                    if (isMS)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "blit : multisample texture cannot be used as blit destination !");
                        return T3D_ERR_INVALID_PARAM;
                    }
                    out.tex = nativeTex;
                }
                else if (isMS)
                {
                    // MSAA 深度源无有效颜色 Resolve，拒绝；MSAA 颜色源必须具备有效单采样 Resolve
                    if (pb2d->isDepth() || IsDepthPixelFormat(nativeTex.pixelFormat)
                        || pb2d->getResolveNative() == nullptr)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "blit : multisample source has no valid single-sample color resolve texture !");
                        return T3D_ERR_INVALID_PARAM;
                    }
                    id<MTLTexture> resolveTex = (__bridge id<MTLTexture>)pb2d->getResolveNative();
                    if (resolveTex == nil || resolveTex.sampleCount != 1
                        || IsDepthPixelFormat(resolveTex.pixelFormat))
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "blit : multisample source resolve texture is invalid !");
                        return T3D_ERR_INVALID_PARAM;
                    }
                    out.tex = resolveTex;
                    out.needsResolvePB = pb2d;
                }
                else
                {
                    out.tex = nativeTex;
                }
            }
            else if (rhiRes->getResourceType() == RHIResource::ResourceType::kPixelBufferCubemap)
            {
                id<MTLTexture> nativeTex = (__bridge id<MTLTexture>)rhiRes->getNativeObject();
                if (nativeTex == nil)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "blit : %s cubemap native MTLTexture is nil !", asSource ? "source" : "destination");
                    return T3D_ERR_METAL_TEXTURE;
                }
                out.tex = nativeTex;
            }
            else
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "blit : unexpected %s RHI resource type !", asSource ? "source" : "destination");
                return T3D_ERR_INVALID_PARAM;
            }

            out.canRenderTarget = (effectiveTex->getTextureType() == TEXTURE_TYPE::TT_RENDER_TEXTURE);
            out.framebufferOnly = out.tex.framebufferOnly;
            out.isDepth = IsDepthPixelFormat(out.tex.pixelFormat);
            out.isInteger = IsIntegerPixelFormat(out.tex.pixelFormat);
            out.isCompressed = IsCompressedPixelFormat(out.tex.pixelFormat);
            return T3D_OK;
        };

        BlitEndpoint srcEp {}, dstEp {};
        TResult epRet = resolveEndpoint(srcTexObj, srcRTObj, srcSubresource, true, srcEp);
        if (T3D_FAILED(epRet))
        {
            return rejectBlit(epRet);
        }
        epRet = resolveEndpoint(dstTexObj, dstRTObj, dstSubresource, false, dstEp);
        if (T3D_FAILED(epRet))
        {
            return rejectBlit(epRet);
        }

        // 4. 原生纹理类型、framebufferOnly、颜色/深度匹配与边界校验
        auto isSupportedNativeBlitType = [](MTLTextureType t) -> bool {
            return t == MTLTextureType2D
                || t == MTLTextureType2DArray
                || t == MTLTextureTypeCube
                || t == MTLTextureTypeCubeArray;
        };
        if (!isSupportedNativeBlitType(srcEp.tex.textureType)
            || !isSupportedNativeBlitType(dstEp.tex.textureType))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "blit : unsupported native MTLTextureType (src=%lu, dst=%lu) !",
                (unsigned long)srcEp.tex.textureType, (unsigned long)dstEp.tex.textureType);
            return rejectBlit(T3D_ERR_INVALID_PARAM);
        }

        if (srcEp.framebufferOnly)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "blit : framebufferOnly texture/window cannot be used as blit source !");
            return rejectBlit(T3D_ERR_INVALID_PARAM);
        }

        if (srcEp.isDepth != dstEp.isDepth)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "blit : cannot blit between color and depth native formats !");
            return rejectBlit(T3D_ERR_INVALID_PARAM);
        }

        const uint32_t srcSlices = GetTextureTotalSlices(srcEp.tex);
        const uint32_t dstSlices = GetTextureTotalSlices(dstEp.tex);
        TextureSubresource resolvedSrc {}, resolvedDst {};
        if (!ResolveSubresourceSafe(srcEp.effSub, static_cast<uint32_t>(srcEp.tex.mipmapLevelCount), srcSlices, resolvedSrc)
            || !ResolveSubresourceSafe(dstEp.effSub, static_cast<uint32_t>(dstEp.tex.mipmapLevelCount), dstSlices, resolvedDst))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "blit : subresource out of native mip/slice bounds !");
            return rejectBlit(T3D_ERR_OUT_OF_BOUND);
        }
        if (resolvedSrc.mipCount != 1 || resolvedDst.mipCount != 1
            || resolvedSrc.sliceCount != resolvedDst.sliceCount || resolvedSrc.sliceCount == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "blit : invalid resolved mipCount/sliceCount (src=%u/%u, dst=%u/%u) !",
                resolvedSrc.mipCount, resolvedSrc.sliceCount, resolvedDst.mipCount, resolvedDst.sliceCount);
            return rejectBlit(T3D_ERR_INVALID_PARAM);
        }

        const uint32_t srcMipW = TextureSubresource::getMipSize(static_cast<uint32_t>(srcEp.tex.width), resolvedSrc.mipLevel);
        const uint32_t srcMipH = TextureSubresource::getMipSize(static_cast<uint32_t>(srcEp.tex.height), resolvedSrc.mipLevel);
        const uint32_t dstMipW = TextureSubresource::getMipSize(static_cast<uint32_t>(dstEp.tex.width), resolvedDst.mipLevel);
        const uint32_t dstMipH = TextureSubresource::getMipSize(static_cast<uint32_t>(dstEp.tex.height), resolvedDst.mipLevel);

        const bool isFullCopy = (sizeX == 0 && sizeY == 0);
        if (!isFullCopy && (sizeX == 0 || sizeY == 0))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "blit : empty blit rectangle is not allowed !");
            return rejectBlit(T3D_ERR_INVALID_PARAM);
        }

        // Core 层（如 RHICapabilities::checkBlitSubresources 与 ForwardRenderPipeline）
        // 对 E_RT_WINDOW 端点始终以窗口逻辑尺寸空间传递 offset/size；
        // 在 Retina/HiDPI 窗口上物理 drawable 尺寸为 logical * backingScale，
        // 此处按窗口逻辑宽高 -> 物理像素宽高精确映射，确保全屏与分屏 blit 铺满物理目标。
        auto resolveEndpointRect = [&](const BlitEndpoint &ep,
            uint32_t mipW, uint32_t mipH,
            uint32_t &inOutX, uint32_t &inOutY,
            uint32_t &outRectW, uint32_t &outRectH) -> bool
        {
            uint32_t logicalW = mipW;
            uint32_t logicalH = mipH;
            bool scaleFromWindowLogical = false;
            if (ep.isWindow && ep.window != nullptr)
            {
                const uint32_t winLogicalW = ep.window->getLogicalWidth();
                const uint32_t winLogicalH = ep.window->getLogicalHeight();
                if (winLogicalW > 0u && winLogicalH > 0u && (winLogicalW != mipW || winLogicalH != mipH))
                {
                    logicalW = winLogicalW;
                    logicalH = winLogicalH;
                    scaleFromWindowLogical = true;
                }
            }

            if (!scaleFromWindowLogical)
            {
                if (isFullCopy)
                {
                    if (inOutX >= mipW || inOutY >= mipH)
                    {
                        return false;
                    }
                    outRectW = mipW - inOutX;
                    outRectH = mipH - inOutY;
                    return true;
                }
                if (inOutX > mipW || sizeX > mipW - inOutX
                    || inOutY > mipH || sizeY > mipH - inOutY)
                {
                    return false;
                }
                outRectW = sizeX;
                outRectH = sizeY;
                return true;
            }

            const double scaleX = static_cast<double>(mipW) / static_cast<double>(logicalW);
            const double scaleY = static_cast<double>(mipH) / static_cast<double>(logicalH);
            auto mapCoord = [](uint32_t v, double scale, uint32_t limit) -> uint32_t {
                const double scaled = std::round(static_cast<double>(v) * scale);
                if (scaled <= 0.0)
                {
                    return 0u;
                }
                if (scaled >= static_cast<double>(limit))
                {
                    return limit;
                }
                return static_cast<uint32_t>(scaled);
            };

            if (isFullCopy)
            {
                if (inOutX >= logicalW || inOutY >= logicalH)
                {
                    return false;
                }
                const uint32_t px0 = mapCoord(inOutX, scaleX, mipW);
                const uint32_t py0 = mapCoord(inOutY, scaleY, mipH);
                if (px0 >= mipW || py0 >= mipH)
                {
                    return false;
                }
                inOutX = px0;
                inOutY = py0;
                outRectW = mipW - px0;
                outRectH = mipH - py0;
                return true;
            }

            if (inOutX > logicalW || sizeX > logicalW - inOutX
                || inOutY > logicalH || sizeY > logicalH - inOutY)
            {
                return false;
            }
            const uint32_t px0 = mapCoord(inOutX, scaleX, mipW);
            const uint32_t py0 = mapCoord(inOutY, scaleY, mipH);
            const uint32_t px1 = mapCoord(inOutX + sizeX, scaleX, mipW);
            const uint32_t py1 = mapCoord(inOutY + sizeY, scaleY, mipH);
            if (px0 >= mipW || py0 >= mipH)
            {
                return false;
            }
            inOutX = px0;
            inOutY = py0;
            outRectW = std::min<uint32_t>(mipW - px0, (px1 > px0) ? (px1 - px0) : 1u);
            outRectH = std::min<uint32_t>(mipH - py0, (py1 > py0) ? (py1 - py0) : 1u);
            return true;
        };

        uint32_t srcRectW = 0, srcRectH = 0, dstRectW = 0, dstRectH = 0;
        if (!resolveEndpointRect(srcEp, srcMipW, srcMipH, srcX, srcY, srcRectW, srcRectH)
            || !resolveEndpointRect(dstEp, dstMipW, dstMipH, dstX, dstY, dstRectW, dstRectH))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                isFullCopy ? "blit : offset exceeds native mip bounds !"
                           : "blit : copy rectangle exceeds native mip bounds !");
            return rejectBlit(T3D_ERR_OUT_OF_BOUND);
        }

        // 原生纹理别名检测
        const bool aliased = AreTexturesAliased(srcEp.tex, dstEp.tex);
        if (aliased)
        {
            const bool mipMatch = (resolvedSrc.mipLevel == resolvedDst.mipLevel);
            const bool sliceOverlap = (resolvedSrc.firstSlice < resolvedDst.firstSlice + resolvedDst.sliceCount)
                && (resolvedDst.firstSlice < resolvedSrc.firstSlice + resolvedSrc.sliceCount);
            if (mipMatch && sliceOverlap)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "blit : source and destination alias the same native subresource !");
                return rejectBlit(T3D_ERR_INVALID_PARAM);
            }
        }

        // 5. 路径选择与设备能力校验（所有错误都在修改任何命令/编码器状态前返回）
        const bool sameSize = (srcRectW == dstRectW && srcRectH == dstRectH);
        const bool sameFormat = (srcEp.tex.pixelFormat == dstEp.tex.pixelFormat);
        const bool useNativeCopy = sameSize && sameFormat
            && !srcEp.framebufferOnly && !dstEp.framebufferOnly
            && (srcEp.tex.sampleCount == 1) && (dstEp.tex.sampleCount == 1);

        id<MTLTexture> sampledSrcTex = nil;
        bool createdTempSrcView = false;
        id<MTLRenderPipelineState> blitPSO = nil;
        BlitSourceKind srcKind = BlitSourceKind::k2D;
        uint32_t sampledSrcMip = resolvedSrc.mipLevel;
        uint32_t sampledSrcBaseSlice = resolvedSrc.firstSlice;

        if (useNativeCopy)
        {
            if (srcEp.isCompressed || dstEp.isCompressed)
            {
                constexpr uint32_t kBlock = 4;
                const bool alignedOrigin = ((srcX % kBlock) == 0 && (srcY % kBlock) == 0
                    && (dstX % kBlock) == 0 && (dstY % kBlock) == 0);
                const bool validW = ((srcRectW % kBlock) == 0)
                    || (srcX + srcRectW == srcMipW && dstX + dstRectW == dstMipW);
                const bool validH = ((srcRectH % kBlock) == 0)
                    || (srcY + srcRectH == srcMipH && dstY + dstRectH == dstMipH);
                if (!alignedOrigin || !validW || !validH)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "blit : compressed texture blit must align to 4x4 block boundaries !");
                    return rejectBlit(T3D_ERR_INVALID_PARAM);
                }
            }
        }
        else
        {
            // 渲染式 Blit（缩放、跨格式或 framebufferOnly 可渲染目标；支持连续多层 2DArray/Cube/CubeArray）
            if (aliased)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "blit : scaled/cross-format render blit cannot alias source and destination native texture !");
                return rejectBlit(T3D_ERR_INVALID_PARAM);
            }
            if (srcEp.isDepth || dstEp.isDepth || srcEp.isInteger || dstEp.isInteger || dstEp.isCompressed)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "blit : depth, integer or compressed destination cannot use scaled/cross-format render blit !");
                return rejectBlit(T3D_ERR_INVALID_PARAM);
            }
            if ((srcEp.tex.usage & MTLTextureUsageShaderRead) == 0
                || !IsSupportedBlitSampledSourceFormat(srcEp.tex.pixelFormat))
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "blit : source texture is not shader-readable for scaled/cross-format render blit !");
                return rejectBlit(T3D_ERR_INVALID_PARAM);
            }
            if (!dstEp.canRenderTarget
                || (dstEp.tex.usage & MTLTextureUsageRenderTarget) == 0
                || !IsSupportedBlitRenderTargetFormat(dstEp.tex.pixelFormat))
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "blit : destination texture is not renderable for scaled/cross-format render blit !");
                return rejectBlit(T3D_ERR_INVALID_PARAM);
            }

            const BlitFilterVariant filterVariant = sameSize ? BlitFilterVariant::kPoint : BlitFilterVariant::kLinear;
            if (filterVariant == BlitFilterVariant::kLinear
                && !SupportsLinearFilterForNativeFormat(mImpl->device, srcEp.tex.pixelFormat))
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "blit : device does not support linear filtering for source format (%lu) !",
                    (unsigned long)srcEp.tex.pixelFormat);
                return rejectBlit(T3D_ERR_INVALID_PARAM);
            }

            if (srcEp.tex.textureType == MTLTextureType2D)
            {
                sampledSrcTex = srcEp.tex;
                srcKind = BlitSourceKind::k2D;
                sampledSrcMip = resolvedSrc.mipLevel;
                sampledSrcBaseSlice = 0;
            }
            else if (srcEp.tex.textureType == MTLTextureType2DArray)
            {
                sampledSrcTex = srcEp.tex;
                srcKind = BlitSourceKind::k2DArray;
                sampledSrcMip = resolvedSrc.mipLevel;
                sampledSrcBaseSlice = resolvedSrc.firstSlice;
            }
            else if (srcEp.tex.textureType == MTLTextureTypeCube
                || srcEp.tex.textureType == MTLTextureTypeCubeArray)
            {
                // Cube / CubeArray 按 2DArray 视图直接访问目标连续面区间与单级 mip：
                // 视图内相对 mip=0、相对层=0..sliceCount-1，避免重复偏移、立方体采样翻面或跨面边界串色
                if (mImpl->faultInject.failTextureViewCreation)
                {
                    mImpl->faultInject.failTextureViewCreation = false;
                    sampledSrcTex = nil;
                }
                else
                {
                    sampledSrcTex = [srcEp.tex newTextureViewWithPixelFormat:srcEp.tex.pixelFormat
                        textureType:MTLTextureType2DArray
                        levels:NSMakeRange(resolvedSrc.mipLevel, 1)
                        slices:NSMakeRange(resolvedSrc.firstSlice, resolvedSrc.sliceCount)];
                }
                if (sampledSrcTex == nil)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "blit : failed to create 2DArray view for cubemap slices [%u, %u) mip %u during render blit !",
                        resolvedSrc.firstSlice, resolvedSrc.firstSlice + resolvedSrc.sliceCount, resolvedSrc.mipLevel);
                    return rejectBlit(T3D_ERR_METAL_TEXTURE);
                }
                createdTempSrcView = true;
                srcKind = BlitSourceKind::k2DArray;
                sampledSrcMip = 0;
                sampledSrcBaseSlice = 0;
            }
            else
            {
                return rejectBlit(T3D_ERR_INVALID_PARAM);
            }

            // 编译并缓存内置全屏 Blit 着色器（独立于用户库/管线缓存）
            if (mImpl->blitVS == nil
                || mImpl->blitPS2DLinear == nil
                || mImpl->blitPS2DPoint == nil
                || mImpl->blitPS2DArrayLinear == nil
                || mImpl->blitPS2DArrayPoint == nil)
            {
                static const char *kBuiltinBlitMSL =
                    "#include <metal_stdlib>\n"
                    "using namespace metal;\n"
                    "struct T3DBlitVSOut { float4 position [[position]]; };\n"
                    "struct T3DBlitUniforms\n"
                    "{\n"
                    "    float2 dstOrigin;\n"
                    "    float2 invDstSize;\n"
                    "    float2 srcOrigin;\n"
                    "    float2 srcSize;\n"
                    "    float2 invSrcMipSize;\n"
                    "    float2 uvMin;\n"
                    "    float2 uvMax;\n"
                    "    uint   srcMip;\n"
                    "    uint   srcSlice;\n"
                    "};\n"
                    "vertex T3DBlitVSOut t3d_blit_vs(uint vid [[vertex_id]])\n"
                    "{\n"
                    "    float2 pos[3] = { float2(-1.0f, -1.0f), float2(3.0f, -1.0f), float2(-1.0f, 3.0f) };\n"
                    "    T3DBlitVSOut out;\n"
                    "    out.position = float4(pos[vid], 0.0f, 1.0f);\n"
                    "    return out;\n"
                    "}\n"
                    "static inline float2 t3d_blit_compute_uv(float2 fragPos, constant T3DBlitUniforms &u)\n"
                    "{\n"
                    "    float2 localNorm = (fragPos - u.dstOrigin) * u.invDstSize;\n"
                    "    float2 srcPixel = u.srcOrigin + localNorm * u.srcSize;\n"
                    "    float2 uv = srcPixel * u.invSrcMipSize;\n"
                    "    return clamp(uv, u.uvMin, u.uvMax);\n"
                    "}\n"
                    "fragment float4 t3d_blit_ps_2d_linear(T3DBlitVSOut in [[stage_in]],\n"
                    "    constant T3DBlitUniforms &u [[buffer(0)]],\n"
                    "    texture2d<float> srcTex [[texture(0)]])\n"
                    "{\n"
                    "    constexpr sampler s(address::clamp_to_edge, filter::linear, mip_filter::none);\n"
                    "    float2 uv = t3d_blit_compute_uv(in.position.xy, u);\n"
                    "    return srcTex.sample(s, uv, level(float(u.srcMip)));\n"
                    "}\n"
                    "fragment float4 t3d_blit_ps_2d_point(T3DBlitVSOut in [[stage_in]],\n"
                    "    constant T3DBlitUniforms &u [[buffer(0)]],\n"
                    "    texture2d<float> srcTex [[texture(0)]])\n"
                    "{\n"
                    "    constexpr sampler s(address::clamp_to_edge, filter::nearest, mip_filter::none);\n"
                    "    float2 uv = t3d_blit_compute_uv(in.position.xy, u);\n"
                    "    return srcTex.sample(s, uv, level(float(u.srcMip)));\n"
                    "}\n"
                    "fragment float4 t3d_blit_ps_2darray_linear(T3DBlitVSOut in [[stage_in]],\n"
                    "    constant T3DBlitUniforms &u [[buffer(0)]],\n"
                    "    texture2d_array<float> srcTex [[texture(0)]])\n"
                    "{\n"
                    "    constexpr sampler s(address::clamp_to_edge, filter::linear, mip_filter::none);\n"
                    "    float2 uv = t3d_blit_compute_uv(in.position.xy, u);\n"
                    "    return srcTex.sample(s, uv, u.srcSlice, level(float(u.srcMip)));\n"
                    "}\n"
                    "fragment float4 t3d_blit_ps_2darray_point(T3DBlitVSOut in [[stage_in]],\n"
                    "    constant T3DBlitUniforms &u [[buffer(0)]],\n"
                    "    texture2d_array<float> srcTex [[texture(0)]])\n"
                    "{\n"
                    "    constexpr sampler s(address::clamp_to_edge, filter::nearest, mip_filter::none);\n"
                    "    float2 uv = t3d_blit_compute_uv(in.position.xy, u);\n"
                    "    return srcTex.sample(s, uv, u.srcSlice, level(float(u.srcMip)));\n"
                    "}\n";

                NSError *libErr = nil;
                NSString *srcStr = [NSString stringWithUTF8String:kBuiltinBlitMSL];
                id<MTLLibrary> lib = [mImpl->device newLibraryWithSource:srcStr options:nil error:&libErr];
                if (lib == nil)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "blit : failed to compile builtin blit shader library: %s",
                        libErr != nil ? [[libErr localizedDescription] UTF8String] : "unknown");
                    return rejectBlit(T3D_ERR_METAL_SHADER);
                }
                mImpl->blitVS = [lib newFunctionWithName:@"t3d_blit_vs"];
                mImpl->blitPS2DLinear = [lib newFunctionWithName:@"t3d_blit_ps_2d_linear"];
                mImpl->blitPS2DPoint = [lib newFunctionWithName:@"t3d_blit_ps_2d_point"];
                mImpl->blitPS2DArrayLinear = [lib newFunctionWithName:@"t3d_blit_ps_2darray_linear"];
                mImpl->blitPS2DArrayPoint = [lib newFunctionWithName:@"t3d_blit_ps_2darray_point"];
                if (mImpl->blitVS == nil
                    || mImpl->blitPS2DLinear == nil
                    || mImpl->blitPS2DPoint == nil
                    || mImpl->blitPS2DArrayLinear == nil
                    || mImpl->blitPS2DArrayPoint == nil)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "blit : failed to retrieve builtin blit shader entry points !");
                    return rejectBlit(T3D_ERR_METAL_SHADER);
                }
            }

            MetalBlitPSOKey psoKey {};
            psoKey.srcKind = srcKind;
            psoKey.filter = filterVariant;
            psoKey.dstFormat = dstEp.tex.pixelFormat;
            psoKey.dstSampleCount = static_cast<uint32_t>(dstEp.tex.sampleCount);

            auto psoIt = mImpl->blitPSOs.find(psoKey);
            if (psoIt != mImpl->blitPSOs.end())
            {
                blitPSO = psoIt->second;
            }
            else
            {
                MTLRenderPipelineDescriptor *pDesc = [[MTLRenderPipelineDescriptor alloc] init];
                pDesc.vertexFunction = mImpl->blitVS;
                if (srcKind == BlitSourceKind::k2D)
                {
                    pDesc.fragmentFunction = (filterVariant == BlitFilterVariant::kLinear)
                        ? mImpl->blitPS2DLinear : mImpl->blitPS2DPoint;
                }
                else
                {
                    pDesc.fragmentFunction = (filterVariant == BlitFilterVariant::kLinear)
                        ? mImpl->blitPS2DArrayLinear : mImpl->blitPS2DArrayPoint;
                }
                pDesc.rasterSampleCount = dstEp.tex.sampleCount;
                pDesc.colorAttachments[0].pixelFormat = dstEp.tex.pixelFormat;
                pDesc.colorAttachments[0].blendingEnabled = NO;

                NSError *psoErr = nil;
                blitPSO = [mImpl->device newRenderPipelineStateWithDescriptor:pDesc error:&psoErr];
                if (blitPSO == nil)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "blit : failed to create builtin blit PSO (dstFmt=%lu, samples=%lu): %s",
                        (unsigned long)dstEp.tex.pixelFormat,
                        (unsigned long)dstEp.tex.sampleCount,
                        psoErr != nil ? [[psoErr localizedDescription] UTF8String] : "unknown");
                    return rejectBlit(T3D_ERR_METAL_PSO);
                }
                mImpl->blitPSOs.emplace(psoKey, blitPSO);
                mImpl->diagnostics.blitPsoCreations++;
            }
        }

        // 6. 命令顺序与帧内/帧外统一提交
        auto encodeBlitWork = [&](id<MTLCommandBuffer> targetCmd) -> TResult {
            if (useNativeCopy)
            {
                id<MTLBlitCommandEncoder> blitEnc = [targetCmd blitCommandEncoder];
                if (blitEnc == nil)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "blit : failed to create MTLBlitCommandEncoder !");
                    return T3D_ERR_METAL_DEVICE;
                }
                for (uint32_t i = 0; i < resolvedSrc.sliceCount; ++i)
                {
                    [blitEnc copyFromTexture:srcEp.tex
                        sourceSlice:(resolvedSrc.firstSlice + i)
                        sourceLevel:resolvedSrc.mipLevel
                        sourceOrigin:MTLOriginMake(srcX, srcY, 0)
                        sourceSize:MTLSizeMake(srcRectW, srcRectH, 1)
                        toTexture:dstEp.tex
                        destinationSlice:(resolvedDst.firstSlice + i)
                        destinationLevel:resolvedDst.mipLevel
                        destinationOrigin:MTLOriginMake(dstX, dstY, 0)];
                }
                [blitEnc endEncoding];
                return T3D_OK;
            }

            // 渲染式 Blit（按 sliceCount 逐层将 src.firstSlice+i 渲染到 dst.firstSlice+i，保留局部写入外像素）
            const bool fullDstCoverage = (dstX == 0 && dstY == 0 && dstRectW == dstMipW && dstRectH == dstMipH);
            MTLViewport vp {
                static_cast<double>(dstX),
                static_cast<double>(dstY),
                static_cast<double>(dstRectW),
                static_cast<double>(dstRectH),
                0.0,
                1.0
            };
            MTLScissorRect sc { dstX, dstY, dstRectW, dstRectH };

            MetalBlitUniforms u {};
            const float invSrcW = 1.0f / static_cast<float>(srcMipW);
            const float invSrcH = 1.0f / static_cast<float>(srcMipH);
            u.dstOrigin[0] = static_cast<float>(dstX);
            u.dstOrigin[1] = static_cast<float>(dstY);
            u.invDstSize[0] = 1.0f / static_cast<float>(dstRectW);
            u.invDstSize[1] = 1.0f / static_cast<float>(dstRectH);
            u.srcOrigin[0] = static_cast<float>(srcX);
            u.srcOrigin[1] = static_cast<float>(srcY);
            u.srcSize[0] = static_cast<float>(srcRectW);
            u.srcSize[1] = static_cast<float>(srcRectH);
            u.invSrcMipSize[0] = invSrcW;
            u.invSrcMipSize[1] = invSrcH;
            u.uvMin[0] = (static_cast<float>(srcX) + 0.5f) * invSrcW;
            u.uvMin[1] = (static_cast<float>(srcY) + 0.5f) * invSrcH;
            u.uvMax[0] = (static_cast<float>(srcX + srcRectW) - 0.5f) * invSrcW;
            u.uvMax[1] = (static_cast<float>(srcY + srcRectH) - 0.5f) * invSrcH;
            u.srcMip = sampledSrcMip;

            for (uint32_t i = 0; i < resolvedSrc.sliceCount; ++i)
            {
                const uint32_t dstSlice = resolvedDst.firstSlice + i;
                const uint32_t logicalSrcSlice = resolvedSrc.firstSlice + i;
                MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
                rpd.colorAttachments[0].texture = dstEp.tex;
                rpd.colorAttachments[0].level = resolvedDst.mipLevel;
                rpd.colorAttachments[0].slice = dstSlice;
                rpd.colorAttachments[0].loadAction = fullDstCoverage ? MTLLoadActionDontCare : MTLLoadActionLoad;
                rpd.colorAttachments[0].storeAction = MTLStoreActionStore;

                id<MTLRenderCommandEncoder> enc = nil;
                if (mImpl->faultInject.failRenderEncoder)
                {
                    mImpl->faultInject.failRenderEncoder = false;
                }
                else
                {
                    enc = [targetCmd renderCommandEncoderWithDescriptor:rpd];
                }
                if (enc == nil)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "blit : failed to create builtin render blit encoder at slice index %u (srcSlice=%u -> dstSlice=%u, dstMip=%u) !",
                        i, logicalSrcSlice, dstSlice, resolvedDst.mipLevel);
                    return T3D_ERR_METAL_DEVICE;
                }

                u.srcSlice = sampledSrcBaseSlice + i;
                [enc setViewport:vp];
                [enc setScissorRect:sc];
                [enc setRenderPipelineState:blitPSO];
                [enc setFragmentBytes:&u length:sizeof(u) atIndex:0];
                [enc setFragmentTexture:sampledSrcTex atIndex:0];
                [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
                [enc endEncoding];
            }
            return T3D_OK;
        };

        if (mImpl->frameActive)
        {
            if (mImpl->cmd == nil)
            {
                return rejectBlit(T3D_ERR_METAL_DEVICE);
            }

            // 帧内顺序：先结束活跃编码器并落实挂起清屏（失败即中止当前帧），再 Resolve 脏 MSAA 源，再在同一 cmd 录制
            endEncoder();
            {
                TResult flushRet = flushPendingClears();
                if (T3D_FAILED(flushRet))
                {
                    abortCurrentFrame();
                    return rejectBlit(flushRet);
                }
            }
            if (srcEp.needsResolvePB != nullptr && srcEp.needsResolvePB->isResolveDirty())
            {
                TResult resRet = ensureResolveUpToDate(srcEp.needsResolvePB);
                if (T3D_FAILED(resRet))
                {
                    return rejectBlit(resRet);
                }
            }

            // 窗口作为 Blit 源或局部 Blit 目标前，先确保未 Resolve 的窗口 MSAA 颜色同步至 Drawable
            if (srcEp.isWindow && srcEp.window != nullptr)
            {
                TResult winResRet = ensureWindowMsaaResolvedToDrawable(srcEp.window, (__bridge void *)mImpl->cmd);
                if (T3D_FAILED(winResRet))
                {
                    return rejectBlit(winResRet);
                }
            }
            const bool isPartialWindowDst = dstEp.isWindow && dstEp.window != nullptr
                && !(dstX == 0u && dstY == 0u && dstRectW == dstMipW && dstRectH == dstMipH);
            if (isPartialWindowDst)
            {
                TResult winResRet = ensureWindowMsaaResolvedToDrawable(dstEp.window, (__bridge void *)mImpl->cmd);
                if (T3D_FAILED(winResRet))
                {
                    return rejectBlit(winResRet);
                }
            }

            TResult encRet = encodeBlitWork(mImpl->cmd);
            if (T3D_FAILED(encRet))
            {
                return rejectBlit(encRet);
            }

            // Blit 直接写入单采样窗口 Drawable 后，标记 Drawable 领先于 MSAA，防止后续用旧 MSAA 覆盖
            if (dstEp.isWindow && dstEp.window != nullptr && dstEp.window->getEffectiveSampleCount() > 1u)
            {
                dstEp.window->setColorSyncState(MetalWindow::ColorSyncState::kDrawableNewerThanMsaa);
            }
        }
        else
        {
            // 帧外独立提交：纯资源操作，任一步失败绝不提交残缺命令缓冲
            id<MTLCommandBuffer> standaloneCmd = nil;
            if (mImpl->faultInject.failTextureBlitCommandBuffer)
            {
                mImpl->faultInject.failTextureBlitCommandBuffer = false;
            }
            else
            {
                standaloneCmd = [mImpl->queue commandBuffer];
            }
            if (standaloneCmd == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "blit : failed to create out-of-frame command buffer !");
                return rejectBlit(T3D_ERR_METAL_DEVICE);
            }

            const bool didResolve = (srcEp.needsResolvePB != nullptr && srcEp.needsResolvePB->isResolveDirty());
            if (didResolve)
            {
                TResult resRet = ensureResolveUpToDate(srcEp.needsResolvePB, (__bridge void *)standaloneCmd);
                if (T3D_FAILED(resRet))
                {
                    return rejectBlit(resRet);
                }
            }

            TResult encRet = encodeBlitWork(standaloneCmd);
            if (T3D_FAILED(encRet))
            {
                return rejectBlit(encRet);
            }

            [standaloneCmd commit];
            [standaloneCmd waitUntilCompleted];
            if (standaloneCmd.status != MTLCommandBufferStatusCompleted)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "blit : out-of-frame command buffer did not complete (status=%ld, err=%s) !",
                    (long)standaloneCmd.status,
                    standaloneCmd.error != nil ? [[standaloneCmd.error localizedDescription] UTF8String] : "none");
                return rejectBlit(T3D_ERR_METAL_DEVICE);
            }
            if (didResolve)
            {
                srcEp.needsResolvePB->markResolveSynced();
            }
            mImpl->diagnostics.blitOutOfFrameCommits++;
        }

        if (mImpl->frameActive)
        {
            if (srcTexObj != nullptr && srcTexObj->getPixelBuffer() != nullptr)
            {
                mImpl->markTextureUsedInCurrentFrame(srcTexObj->getPixelBuffer()->getRHIResource());
            }
            if (dstTexObj != nullptr && dstTexObj->getPixelBuffer() != nullptr)
            {
                mImpl->markTextureUsedInCurrentFrame(dstTexObj->getPixelBuffer()->getRHIResource());
            }
            if (srcEp.pb2d != nullptr)
            {
                mImpl->markTextureUsedInCurrentFrame(srcEp.pb2d);
            }
            if (dstEp.pb2d != nullptr)
            {
                mImpl->markTextureUsedInCurrentFrame(dstEp.pb2d);
            }
            if (createdTempSrcView && sampledSrcTex != nil)
            {
                mImpl->retainTextureInCurrentFrame(sampledSrcTex);
            }
        }
        if (dstEp.pb2d != nullptr)
        {
            dstEp.pb2d->markNativeModified();
        }
        mImpl->diagnostics.blitCalls++;
        mImpl->diagnostics.blitSlicePasses += resolvedSrc.sliceCount;
        if (useNativeCopy)
        {
            mImpl->diagnostics.blitNativeCopyCalls++;
        }
        else
        {
            mImpl->diagnostics.blitRenderPassCalls++;
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::blit(RenderTarget *src, RenderTarget *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        return blitInternal(nullptr, src, nullptr, dst, srcOffset, size, dstOffset, srcSubresource, dstSubresource);
    }

    TResult MetalContext::blit(Texture *src, RenderTarget *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        return blitInternal(src, nullptr, nullptr, dst, srcOffset, size, dstOffset, srcSubresource, dstSubresource);
    }

    TResult MetalContext::blit(RenderTarget *src, Texture *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        return blitInternal(nullptr, src, dst, nullptr, srcOffset, size, dstOffset, srcSubresource, dstSubresource);
    }

    TResult MetalContext::blit(Texture *src, Texture *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        return blitInternal(src, nullptr, dst, nullptr, srcOffset, size, dstOffset, srcSubresource, dstSubresource);
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::generateMips(PixelBuffer *buffer)
    {
        if (mImpl == nullptr || mImpl->device == nil || mImpl->queue == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        auto rejectGenMips = [this](TResult err) -> TResult {
            mImpl->diagnostics.generateMipsRejectedCalls++;
            return err;
        };

        // 1. 先走 Core 公共前置校验（非空、RenderTexture、kGPUGenerateMips、mipmaps > 1）
        if (!mCapabilities.checkGenerateMips(LOG_TAG_METALRENDERER, "generateMips", buffer))
        {
            return rejectGenMips(T3D_ERR_INVALID_PARAM);
        }

        RHIResourcePtr res = buffer->getRHIResource();
        if (res == nullptr || res->getNativeObject() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "generateMips : native MTLTexture is null !");
            return rejectGenMips(T3D_ERR_INVALID_POINTER);
        }
        if (res->getResourceType() == RHIResource::ResourceType::kPixelBuffer2D
            && static_cast<MetalPixelBuffer2D *>(res.get())->isDescNativeMismatch())
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "generateMips : RenderTexture descriptor mismatches native MTLTexture after failed resize !");
            return rejectGenMips(T3D_ERR_INVALID_PARAM);
        }

        id<MTLTexture> tex = (__bridge id<MTLTexture>)res->getNativeObject();
        if (tex == nil)
        {
            return rejectGenMips(T3D_ERR_INVALID_POINTER);
        }

        // 2. 核对真实原生纹理属性：严禁视图、多采样、单级、深度/整型/压缩、不可过滤、framebufferOnly 或缺失 usage
        if (tex.parentTexture != nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "generateMips : cannot generate mipmaps on a texture view !");
            return rejectGenMips(T3D_ERR_INVALID_PARAM);
        }

        const bool validType = (tex.textureType == MTLTextureType2D
            || tex.textureType == MTLTextureType2DArray
            || tex.textureType == MTLTextureTypeCube
            || tex.textureType == MTLTextureTypeCubeArray);
        if (!validType)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "generateMips : unsupported native textureType (%s) !",
                GetMTLTextureTypeName(tex.textureType));
            return rejectGenMips(T3D_ERR_INVALID_PARAM);
        }

        if (tex.sampleCount != 1 || tex.mipmapLevelCount <= 1 || tex.framebufferOnly)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "generateMips : texture must be single-sample, non-framebufferOnly, with mipmapLevelCount > 1 "
                "(samples=%lu, mips=%lu, fbOnly=%d) !",
                (unsigned long)tex.sampleCount, (unsigned long)tex.mipmapLevelCount, tex.framebufferOnly ? 1 : 0);
            return rejectGenMips(T3D_ERR_INVALID_PARAM);
        }

        if (IsDepthPixelFormat(tex.pixelFormat)
            || IsIntegerPixelFormat(tex.pixelFormat)
            || IsCompressedPixelFormat(tex.pixelFormat)
            || !SupportsLinearFilterForNativeFormat(mImpl->device, tex.pixelFormat)
            || !IsSupportedBlitRenderTargetFormat(tex.pixelFormat))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "generateMips : native pixelFormat (%lu) is not color-renderable and filterable !",
                (unsigned long)tex.pixelFormat);
            return rejectGenMips(T3D_ERR_INVALID_PARAM);
        }

        if ((tex.usage & MTLTextureUsageShaderRead) == 0
            || (tex.usage & MTLTextureUsageRenderTarget) == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "generateMips : native texture lacks required ShaderRead/RenderTarget usage (usage=%lu) !",
                (unsigned long)tex.usage);
            return rejectGenMips(T3D_ERR_INVALID_PARAM);
        }

        // 3. 帧内/帧外统一编码与提交
        auto encodeGenMips = [&](id<MTLCommandBuffer> targetCmd) -> TResult {
            id<MTLBlitCommandEncoder> blitEnc = nil;
            if (mImpl->faultInject.failTextureBlitEncoder)
            {
                mImpl->faultInject.failTextureBlitEncoder = false;
            }
            else
            {
                blitEnc = [targetCmd blitCommandEncoder];
            }
            if (blitEnc == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "generateMips : failed to create MTLBlitCommandEncoder !");
                return T3D_ERR_METAL_DEVICE;
            }
            [blitEnc generateMipmapsForTexture:tex];
            [blitEnc endEncoding];
            return T3D_OK;
        };

        if (mImpl->frameActive)
        {
            if (mImpl->cmd == nil)
            {
                return rejectGenMips(T3D_ERR_METAL_DEVICE);
            }

            // 帧内顺序：先结束活跃渲染 encoder 并落实所有挂起清屏，再在原纹理上编码 generateMipmapsForTexture:
            endEncoder();
            {
                TResult flushRet = flushPendingClears();
                if (T3D_FAILED(flushRet))
                {
                    abortCurrentFrame();
                    return rejectGenMips(flushRet);
                }
            }

            TResult encRet = encodeGenMips(mImpl->cmd);
            if (T3D_FAILED(encRet))
            {
                return rejectGenMips(encRet);
            }

            mImpl->markTextureUsedInCurrentFrame(res);
        }
        else
        {
            id<MTLCommandBuffer> standaloneCmd = nil;
            if (mImpl->faultInject.failTextureBlitCommandBuffer)
            {
                mImpl->faultInject.failTextureBlitCommandBuffer = false;
            }
            else
            {
                standaloneCmd = [mImpl->queue commandBuffer];
            }
            if (standaloneCmd == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "generateMips : failed to create out-of-frame command buffer !");
                return rejectGenMips(T3D_ERR_METAL_DEVICE);
            }

            TResult encRet = encodeGenMips(standaloneCmd);
            if (T3D_FAILED(encRet))
            {
                return rejectGenMips(encRet);
            }

            [standaloneCmd commit];
            [standaloneCmd waitUntilCompleted];
            if (standaloneCmd.status != MTLCommandBufferStatusCompleted)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "generateMips : out-of-frame command buffer did not complete (status=%ld, err=%s) !",
                    (long)standaloneCmd.status,
                    standaloneCmd.error != nil ? [[standaloneCmd.error localizedDescription] UTF8String] : "none");
                return rejectGenMips(T3D_ERR_METAL_DEVICE);
            }
            mImpl->diagnostics.generateMipsOutOfFrameCommits++;
        }

        if (res->getResourceType() == RHIResource::ResourceType::kPixelBuffer2D)
        {
            static_cast<MetalPixelBuffer2D *>(res.get())->markNativeModified();
        }
        mImpl->diagnostics.generateMipsCalls++;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::copyTexture(PixelBuffer *src, PixelBuffer *dst,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource,
        const TextureBox &srcBox, uint32_t dstX, uint32_t dstY, uint32_t dstZ)
    {
        if (mImpl == nullptr || mImpl->device == nil || mImpl->queue == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        auto rejectCopy = [this](TResult err) -> TResult {
            mImpl->diagnostics.copyTextureRejectedCalls++;
            return err;
        };

        // 1. 公共参数、格式、维度、样本数、压缩块对齐与同资源重叠预检
        TextureCopyInfo info {};
        TResult checkRet = RHICapabilities::checkCopyTexture(LOG_TAG_METALRENDERER, "copyTexture",
            src, dst, srcSubresource, dstSubresource, srcBox, dstX, dstY, dstZ, info);
        if (T3D_FAILED(checkRet))
        {
            return rejectCopy(checkRet);
        }

        // 2. 原生 MTLTexture 格式、维度、样本数、framebufferOnly、边界与别名核对
        if ((src->getRHIResource()->getResourceType() == RHIResource::ResourceType::kPixelBuffer2D
                && static_cast<MetalPixelBuffer2D *>(src->getRHIResource().get())->isDescNativeMismatch())
            || (dst->getRHIResource()->getResourceType() == RHIResource::ResourceType::kPixelBuffer2D
                && static_cast<MetalPixelBuffer2D *>(dst->getRHIResource().get())->isDescNativeMismatch()))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "copyTexture : RenderTexture descriptor mismatches native MTLTexture after failed resize !");
            return rejectCopy(T3D_ERR_INVALID_PARAM);
        }
        id<MTLTexture> srcTex = (__bridge id<MTLTexture>)src->getRHIResource()->getNativeObject();
        id<MTLTexture> dstTex = (__bridge id<MTLTexture>)dst->getRHIResource()->getNativeObject();
        if (srcTex == nil || dstTex == nil)
        {
            return rejectCopy(T3D_ERR_METAL_TEXTURE);
        }

        if (srcTex.framebufferOnly || dstTex.framebufferOnly)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "copyTexture : framebufferOnly texture cannot be used in copyTexture !");
            return rejectCopy(T3D_ERR_INVALID_PARAM);
        }

        if (srcTex.pixelFormat != dstTex.pixelFormat)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "copyTexture : native pixelFormat mismatch (src=%lu, dst=%lu) !",
                (unsigned long)srcTex.pixelFormat, (unsigned long)dstTex.pixelFormat);
            return rejectCopy(T3D_ERR_INVALID_PARAM);
        }

        if (srcTex.sampleCount != dstTex.sampleCount)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "copyTexture : native sampleCount mismatch (src=%lu, dst=%lu) !",
                (unsigned long)srcTex.sampleCount, (unsigned long)dstTex.sampleCount);
            return rejectCopy(T3D_ERR_INVALID_PARAM);
        }

        if (srcTex.sampleCount > 1)
        {
            if (srcTex.textureType != MTLTextureType2DMultisample
                || dstTex.textureType != MTLTextureType2DMultisample
                || ![mImpl->device supportsTextureSampleCount:srcTex.sampleCount]
                || !info.isFullSubresource)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "copyTexture : multisample texture copy requires matching supported sampleCount and full subresource !");
                return rejectCopy(T3D_ERR_INVALID_PARAM);
            }
        }
        else if (srcTex.textureType != dstTex.textureType)
        {
            // 允许相同维度但均为 2D 兼容族（如 2D 与 2DArray / Cube 均按 slice 复制），拒绝跨维度
            auto dimOf = [](MTLTextureType t) -> uint32_t {
                switch (t)
                {
                case MTLTextureType1D:
                case MTLTextureType1DArray:
                    return 1;
                case MTLTextureType2D:
                case MTLTextureType2DArray:
                case MTLTextureTypeCube:
                case MTLTextureTypeCubeArray:
                    return 2;
                case MTLTextureType3D:
                    return 3;
                default:
                    return 0;
                }
            };
            const uint32_t srcDim = dimOf(srcTex.textureType);
            const uint32_t dstDim = dimOf(dstTex.textureType);
            if (srcDim == 0 || srcDim != dstDim)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "copyTexture : native texture dimension mismatch (srcType=%lu, dstType=%lu) !",
                    (unsigned long)srcTex.textureType, (unsigned long)dstTex.textureType);
                return rejectCopy(T3D_ERR_INVALID_PARAM);
            }
        }

        const uint32_t srcNativeSlices = GetTextureTotalSlices(srcTex);
        const uint32_t dstNativeSlices = GetTextureTotalSlices(dstTex);
        if (info.resolvedSrc.mipLevel + info.resolvedSrc.mipCount > static_cast<uint32_t>(srcTex.mipmapLevelCount)
            || info.resolvedDst.mipLevel + info.resolvedDst.mipCount > static_cast<uint32_t>(dstTex.mipmapLevelCount)
            || info.resolvedSrc.firstSlice + info.resolvedSrc.sliceCount > srcNativeSlices
            || info.resolvedDst.firstSlice + info.resolvedDst.sliceCount > dstNativeSlices)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "copyTexture : subresource exceeds native mip/slice bounds !");
            return rejectCopy(T3D_ERR_OUT_OF_BOUND);
        }

        const bool singleMip = (info.resolvedSrc.mipCount == 1);
        for (uint32_t m = 0; m < info.resolvedSrc.mipCount; ++m)
        {
            const uint32_t sMip = info.resolvedSrc.mipLevel + m;
            const uint32_t dMip = info.resolvedDst.mipLevel + m;
            const uint32_t sW = TextureSubresource::getMipSize(static_cast<uint32_t>(srcTex.width), sMip);
            const uint32_t sH = TextureSubresource::getMipSize(static_cast<uint32_t>(srcTex.height), sMip);
            const uint32_t sD = TextureSubresource::getMipSize(static_cast<uint32_t>(srcTex.depth), sMip);
            const uint32_t dW = TextureSubresource::getMipSize(static_cast<uint32_t>(dstTex.width), dMip);
            const uint32_t dH = TextureSubresource::getMipSize(static_cast<uint32_t>(dstTex.height), dMip);
            const uint32_t dD = TextureSubresource::getMipSize(static_cast<uint32_t>(dstTex.depth), dMip);

            const uint32_t sx = singleMip ? info.srcX : 0u;
            const uint32_t sy = singleMip ? info.srcY : 0u;
            const uint32_t sz = singleMip ? info.srcZ : 0u;
            const uint32_t dx = singleMip ? info.dstX : 0u;
            const uint32_t dy = singleMip ? info.dstY : 0u;
            const uint32_t dz = singleMip ? info.dstZ : 0u;
            const uint32_t cw = singleMip ? info.copyWidth : sW;
            const uint32_t ch = singleMip ? info.copyHeight : sH;
            const uint32_t cd = singleMip ? info.copyDepth : sD;

            if (sx > sW || cw > sW - sx || sy > sH || ch > sH - sy || sz > sD || cd > sD - sz
                || dx > dW || cw > dW - dx || dy > dH || ch > dH - dy || dz > dD || cd > dD - dz)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "copyTexture : copy box exceeds native mip dimensions !");
                return rejectCopy(T3D_ERR_OUT_OF_BOUND);
            }
        }

        // 原生纹理别名重叠检查
        if (AreTexturesAliased(srcTex, dstTex))
        {
            const bool mipOverlap = (info.resolvedSrc.mipLevel < info.resolvedDst.mipLevel + info.resolvedDst.mipCount)
                && (info.resolvedDst.mipLevel < info.resolvedSrc.mipLevel + info.resolvedSrc.mipCount);
            const bool sliceOverlap = (info.resolvedSrc.firstSlice < info.resolvedDst.firstSlice + info.resolvedDst.sliceCount)
                && (info.resolvedDst.firstSlice < info.resolvedSrc.firstSlice + info.resolvedSrc.sliceCount);
            if (mipOverlap && sliceOverlap)
            {
                if (!singleMip)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "copyTexture : aliased multi-mip source and destination overlap !");
                    return rejectCopy(T3D_ERR_INVALID_PARAM);
                }
                const bool boxOverlap = (info.srcX < info.dstX + info.copyWidth) && (info.dstX < info.srcX + info.copyWidth)
                    && (info.srcY < info.dstY + info.copyHeight) && (info.dstY < info.srcY + info.copyHeight)
                    && (info.srcZ < info.dstZ + info.copyDepth) && (info.dstZ < info.srcZ + info.copyDepth);
                if (boxOverlap)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "copyTexture : aliased source and destination boxes overlap !");
                    return rejectCopy(T3D_ERR_INVALID_PARAM);
                }
            }
        }

        // 3. 录制与提交（帧内同 cmd 顺序；帧外独立命令缓冲等待完成）
        auto encodeCopy = [&](id<MTLCommandBuffer> targetCmd) -> TResult {
            id<MTLBlitCommandEncoder> blitEnc = [targetCmd blitCommandEncoder];
            if (blitEnc == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "copyTexture : failed to create MTLBlitCommandEncoder !");
                return T3D_ERR_METAL_DEVICE;
            }

            for (uint32_t m = 0; m < info.resolvedSrc.mipCount; ++m)
            {
                const NSUInteger srcMip = info.resolvedSrc.mipLevel + m;
                const NSUInteger dstMip = info.resolvedDst.mipLevel + m;
                const NSUInteger w = singleMip ? info.copyWidth : TextureSubresource::getMipSize(static_cast<uint32_t>(srcTex.width), static_cast<uint32_t>(srcMip));
                const NSUInteger h = singleMip ? info.copyHeight : TextureSubresource::getMipSize(static_cast<uint32_t>(srcTex.height), static_cast<uint32_t>(srcMip));
                const NSUInteger d = singleMip ? info.copyDepth : TextureSubresource::getMipSize(static_cast<uint32_t>(srcTex.depth), static_cast<uint32_t>(srcMip));
                const MTLOrigin srcOrigin = singleMip ? MTLOriginMake(info.srcX, info.srcY, info.srcZ) : MTLOriginMake(0, 0, 0);
                const MTLOrigin dstOrigin = singleMip ? MTLOriginMake(info.dstX, info.dstY, info.dstZ) : MTLOriginMake(0, 0, 0);

                for (uint32_t s = 0; s < info.resolvedSrc.sliceCount; ++s)
                {
                    [blitEnc copyFromTexture:srcTex
                        sourceSlice:(info.resolvedSrc.firstSlice + s)
                        sourceLevel:srcMip
                        sourceOrigin:srcOrigin
                        sourceSize:MTLSizeMake(w, h, d)
                        toTexture:dstTex
                        destinationSlice:(info.resolvedDst.firstSlice + s)
                        destinationLevel:dstMip
                        destinationOrigin:dstOrigin];
                }
            }
            [blitEnc endEncoding];
            return T3D_OK;
        };

        if (mImpl->frameActive)
        {
            if (mImpl->cmd == nil)
            {
                return rejectCopy(T3D_ERR_METAL_DEVICE);
            }
            endEncoder();
            {
                TResult flushRet = flushPendingClears();
                if (T3D_FAILED(flushRet))
                {
                    abortCurrentFrame();
                    return rejectCopy(flushRet);
                }
            }
            TResult encRet = encodeCopy(mImpl->cmd);
            if (T3D_FAILED(encRet))
            {
                return rejectCopy(encRet);
            }
            mImpl->markTextureUsedInCurrentFrame(src->getRHIResource());
            mImpl->markTextureUsedInCurrentFrame(dst->getRHIResource());
        }
        else
        {
            id<MTLCommandBuffer> standaloneCmd = [mImpl->queue commandBuffer];
            if (standaloneCmd == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "copyTexture : failed to create out-of-frame command buffer !");
                return rejectCopy(T3D_ERR_METAL_DEVICE);
            }
            TResult encRet = encodeCopy(standaloneCmd);
            if (T3D_FAILED(encRet))
            {
                return rejectCopy(encRet);
            }
            [standaloneCmd commit];
            [standaloneCmd waitUntilCompleted];
            if (standaloneCmd.status != MTLCommandBufferStatusCompleted)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "copyTexture : out-of-frame command buffer did not complete (status=%ld, err=%s) !",
                    (long)standaloneCmd.status,
                    standaloneCmd.error != nil ? [[standaloneCmd.error localizedDescription] UTF8String] : "none");
                return rejectCopy(T3D_ERR_METAL_DEVICE);
            }
            mImpl->diagnostics.copyTextureOutOfFrameCommits++;
        }

        // 拷贝写入 2D 目标原生纹理后，立即使该目标旧 Resolve 失效
        if (dst->getRHIResource()->getResourceType() == RHIResource::ResourceType::kPixelBuffer2D)
        {
            static_cast<MetalPixelBuffer2D *>(dst->getRHIResource().get())->markNativeModified();
        }
        mImpl->diagnostics.copyTextureCalls++;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::copyBuffer(RenderBuffer *src, RenderBuffer *dst, size_t srcOffset, size_t size, size_t dstOffset)
    {
        if (mImpl == nullptr || mImpl->device == nil || mImpl->queue == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        auto rejectCopyBuf = [this](TResult err) -> TResult {
            mImpl->diagnostics.copyBufferRejectedCalls++;
            return err;
        };

        if (src == nullptr || dst == nullptr
            || src->getRHIResource() == nullptr || dst->getRHIResource() == nullptr)
        {
            return rejectCopyBuf(T3D_ERR_INVALID_POINTER);
        }

        // 1. 仅接受线性缓冲（VB / IB / CB / StructuredBuffer），拒绝纹理与不可变目标
        MetalBufferVersionState *srcState = GetLinearBufferVersionState(src->getRHIResource());
        MetalBufferVersionState *dstState = GetLinearBufferVersionState(dst->getRHIResource());
        if (srcState == nullptr || dstState == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "copyBuffer : only VertexBuffer, IndexBuffer, ConstantBuffer and StructuredBuffer are supported !");
            return rejectCopyBuf(T3D_ERR_INVALID_PARAM);
        }

        if (dst->getUsage() == Usage::kImmutable)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "copyBuffer : destination buffer is Usage::kImmutable !");
            return rejectCopyBuf(T3D_ERR_INVALID_PARAM);
        }

        id<MTLBuffer> srcBuf = (__bridge id<MTLBuffer>)srcState->getNativeObject();
        id<MTLBuffer> dstBuf = (__bridge id<MTLBuffer>)dstState->getNativeObject();
        if (srcBuf == nil || dstBuf == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "copyBuffer : source or destination native MTLBuffer is nil !");
            return rejectCopyBuf(T3D_ERR_METAL_BUFFER);
        }

        // 2. 用减法防溢出校验逻辑长度、当前版本基址与真实物理 length
        const size_t srcPhysLen = static_cast<size_t>(srcBuf.length);
        const size_t dstPhysLen = static_cast<size_t>(dstBuf.length);
        const size_t srcBase = srcState->getNativeOffset();
        const size_t dstBase = dstState->getNativeOffset();
        const size_t srcCap = (srcState->getLogicalSize() > 0) ? srcState->getLogicalSize() : srcPhysLen;
        const size_t dstCap = (dstState->getLogicalSize() > 0) ? dstState->getLogicalSize() : dstPhysLen;

        if (srcOffset > srcCap || dstOffset > dstCap)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "copyBuffer : offset out of logical bounds (srcOff=%zu/%zu, dstOff=%zu/%zu) !",
                srcOffset, srcCap, dstOffset, dstCap);
            return rejectCopyBuf(T3D_ERR_OUT_OF_BOUND);
        }

        const size_t copySize = (size == 0) ? (srcCap - srcOffset) : size;
        if (copySize > srcCap - srcOffset || copySize > dstCap - dstOffset
            || srcBase > srcPhysLen || dstBase > dstPhysLen
            || srcOffset > srcPhysLen - srcBase || dstOffset > dstPhysLen - dstBase
            || copySize > srcPhysLen - srcBase - srcOffset
            || copySize > dstPhysLen - dstBase - dstOffset)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "copyBuffer : copy range out of bounds (copySize=%zu, src=%zu+%zu/%zu, dst=%zu+%zu/%zu) !",
                copySize, srcBase, srcOffset, srcPhysLen, dstBase, dstOffset, dstPhysLen);
            return rejectCopyBuf(T3D_ERR_OUT_OF_BOUND);
        }

        // 合法空范围（如 srcOffset == srcCap 且 size == 0）：直接返回成功且不发 GPU 命令
        if (copySize == 0)
        {
            mImpl->diagnostics.copyBufferZeroSizeNoOps++;
            return T3D_OK;
        }

        const size_t srcPhysOffset = srcBase + srcOffset;
        const size_t dstPhysOffset = dstBase + dstOffset;

        // 3. 拒绝同一原生 MTLBuffer 的重叠物理区间
        if (srcBuf == dstBuf)
        {
            const size_t srcEnd = srcPhysOffset + copySize;
            const size_t dstEnd = dstPhysOffset + copySize;
            if (srcPhysOffset < dstEnd && dstPhysOffset < srcEnd)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "copyBuffer : overlapping ranges within the same native MTLBuffer [%zu..%zu) vs [%zu..%zu) !",
                    srcPhysOffset, srcEnd, dstPhysOffset, dstEnd);
                return rejectCopyBuf(T3D_ERR_INVALID_PARAM);
            }
        }

        // 4. 按设备核对偏移与长度对齐（macOS 为 4 字节对齐，绝不无声取整）
#if TARGET_OS_OSX
        constexpr size_t kMetalBlitBufferAlignment = 4;
        if ((srcPhysOffset % kMetalBlitBufferAlignment) != 0
            || (dstPhysOffset % kMetalBlitBufferAlignment) != 0
            || (copySize % kMetalBlitBufferAlignment) != 0)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "copyBuffer : macOS requires 4-byte alignment (srcOff=%zu, dstOff=%zu, size=%zu) !",
                srcPhysOffset, dstPhysOffset, copySize);
            return rejectCopyBuf(T3D_ERR_INVALID_PARAM);
        }
#endif

        // 5. 使用 MTLBlitCommandEncoder GPU 复制（不触碰 contents，天然支持 MTLStorageModePrivate）
        auto encodeBufCopy = [&](id<MTLCommandBuffer> targetCmd) -> TResult {
            id<MTLBlitCommandEncoder> blitEnc = [targetCmd blitCommandEncoder];
            if (blitEnc == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "copyBuffer : failed to create MTLBlitCommandEncoder !");
                return T3D_ERR_METAL_DEVICE;
            }
            [blitEnc copyFromBuffer:srcBuf
                       sourceOffset:srcPhysOffset
                           toBuffer:dstBuf
                  destinationOffset:dstPhysOffset
                               size:copySize];
            [blitEnc endEncoding];
            return T3D_OK;
        };

        if (mImpl->frameActive)
        {
            if (mImpl->cmd == nil)
            {
                return rejectCopyBuf(T3D_ERR_METAL_DEVICE);
            }
            endEncoder();
            {
                TResult flushRet = flushPendingClears();
                if (T3D_FAILED(flushRet))
                {
                    abortCurrentFrame();
                    return rejectCopyBuf(flushRet);
                }
            }
            TResult encRet = encodeBufCopy(mImpl->cmd);
            if (T3D_FAILED(encRet))
            {
                return rejectCopyBuf(encRet);
            }
            // 保活源与目标当前版本的底层缓冲/动态池页至本帧完成
            mImpl->markBufferUsedInCurrentFrame(*srcState);
            mImpl->markBufferUsedInCurrentFrame(*dstState);
        }
        else
        {
            id<MTLCommandBuffer> standaloneCmd = [mImpl->queue commandBuffer];
            if (standaloneCmd == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "copyBuffer : failed to create out-of-frame command buffer !");
                return rejectCopyBuf(T3D_ERR_METAL_DEVICE);
            }
            TResult encRet = encodeBufCopy(standaloneCmd);
            if (T3D_FAILED(encRet))
            {
                return rejectCopyBuf(encRet);
            }
            [standaloneCmd commit];
            [standaloneCmd waitUntilCompleted];
            if (standaloneCmd.status != MTLCommandBufferStatusCompleted)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "copyBuffer : out-of-frame command buffer did not complete (status=%ld, err=%s) !",
                    (long)standaloneCmd.status,
                    standaloneCmd.error != nil ? [[standaloneCmd.error localizedDescription] UTF8String] : "none");
                return rejectCopyBuf(T3D_ERR_METAL_DEVICE);
            }
            mImpl->diagnostics.copyBufferOutOfFrameCommits++;
        }

        mImpl->diagnostics.copyBufferCalls++;
        return T3D_OK;
    }

    ReadbackHandle MetalContext::map(RenderBuffer *src, size_t offset, size_t size)
    {
        if (!mCapabilities.supportsReadback)
        {
            T3D_RHI_UNSUPPORTED_VALUE(supportsReadback, ReadbackHandle::invalid());
        }

        if (mImpl == nullptr || mImpl->device == nil || mImpl->readbackStagingPool == nullptr)
        {
            return ReadbackHandle::invalid();
        }

        auto rejectMap = [this]() -> ReadbackHandle {
            mImpl->diagnostics.readbackRejectedCalls++;
            return ReadbackHandle::invalid();
        };

        // 1. 仅在 beginRender / endRender 之间接受读回请求
        if (!mImpl->frameActive || mImpl->cmd == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(buffer) : readback must be recorded between beginRender() and endRender() !");
            return rejectMap();
        }

        // 2. 校验源对象、RHI 对象、类型（VB/IB/CB/StructuredBuffer）与 kCPURead 许可
        if (src == nullptr || src->getRHIResource() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(buffer) : source RenderBuffer or its RHI resource is null !");
            return rejectMap();
        }

        if ((src->getCPUAccessMode() & kCPURead) == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(buffer) : source buffer was not created with kCPURead access !");
            return rejectMap();
        }

        RHIResourcePtr rhiRes = src->getRHIResource();
        MetalBufferVersionState *verState = GetLinearBufferVersionState(rhiRes);
        if (verState == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(buffer) : only VertexBuffer, IndexBuffer, ConstantBuffer and StructuredBuffer are supported (got type=%u) !",
                static_cast<uint32_t>(rhiRes->getResourceType()));
            return rejectMap();
        }

        id<MTLBuffer> srcBuf = (__bridge id<MTLBuffer>)verState->getNativeObject();
        if (srcBuf == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(buffer) : source native MTLBuffer is nil !");
            return rejectMap();
        }

        // 3. 逻辑边界与物理基址（动态缓冲当前版本）校验，防止无符号溢出
        const size_t physLen = static_cast<size_t>(srcBuf.length);
        const size_t baseOffset = verState->getNativeOffset();
        const size_t logicalLen = (verState->getLogicalSize() > 0) ? verState->getLogicalSize() : physLen;

        if (logicalLen == 0 || offset >= logicalLen)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(buffer) : offset out of bounds (offset=%zu, length=%zu) !", offset, logicalLen);
            return rejectMap();
        }

        const size_t copySize = (size == 0) ? (logicalLen - offset) : size;
        if (copySize == 0 || copySize > logicalLen - offset)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(buffer) : range out of logical bounds (offset=%zu, size=%zu, length=%zu) !",
                offset, copySize, logicalLen);
            return rejectMap();
        }

        if (baseOffset > physLen || offset > physLen - baseOffset || copySize > physLen - baseOffset - offset)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(buffer) : range out of physical MTLBuffer bounds (base=%zu, offset=%zu, size=%zu, physLen=%zu) !",
                baseOffset, offset, copySize, physLen);
            return rejectMap();
        }

        // 4. 按 Metal 要求对齐拷贝范围（macOS 为 4 字节对齐），记录首字节偏移，确保绝不越界
        const size_t physOffset = baseOffset + offset;
        size_t alignedSrcOffset = physOffset;
        size_t leadingPad = 0;
        size_t alignedCopySize = copySize;
#if TARGET_OS_OSX
        constexpr size_t kMetalBlitAlign = 4u;
        alignedSrcOffset = (physOffset / kMetalBlitAlign) * kMetalBlitAlign;
        leadingPad = physOffset - alignedSrcOffset;
        size_t rawEnd = 0;
        size_t alignedEnd = 0;
        if (!SafeAddSize(physOffset, copySize, rawEnd)
            || !AlignUpSize(rawEnd, kMetalBlitAlign, alignedEnd)
            || alignedEnd < alignedSrcOffset)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(buffer) : aligned copy range overflow (physOffset=%zu, size=%zu) !",
                physOffset, copySize);
            return rejectMap();
        }
        alignedCopySize = alignedEnd - alignedSrcOffset;
        if (alignedEnd > physLen)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(buffer) : aligned copy end (%zu) exceeds physical MTLBuffer length (%zu) !",
                alignedEnd, physLen);
            return rejectMap();
        }
#endif

        const size_t maxAllowedBytes = std::min<size_t>(
            static_cast<size_t>([mImpl->device maxBufferLength]), kMetalReadbackMaxSingleBytes);
        if (alignedCopySize == 0 || alignedCopySize > maxAllowedBytes)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(buffer) : staging size %zu exceeds max allowed readback bytes %zu !",
                alignedCopySize, maxAllowedBytes);
            return rejectMap();
        }

        // 5. 申请 Shared staging 与请求槽（全部就绪后再结束编码器并录制 Blit）
        bool poolHit = false;
        std::shared_ptr<ReadbackStagingLease> stagingLease;
        if (!ConsumeFault(mImpl->faultInject.failReadbackStagingAllocation))
        {
            stagingLease = mImpl->readbackStagingPool->acquire(
                mImpl->device, alignedCopySize, maxAllowedBytes, poolHit);
        }
        if (stagingLease == nullptr || stagingLease->buffer == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(buffer) : failed to acquire Shared staging buffer (%zu bytes) !", alignedCopySize);
            return rejectMap();
        }
        if (poolHit)
        {
            mImpl->diagnostics.readbackStagingPoolHits++;
        }
        else
        {
            mImpl->diagnostics.readbackStagingPoolMisses++;
        }

        auto req = std::make_shared<ReadbackRequestState>();
        req->isTexture = false;
        req->srcRenderBuffer = src;
        req->srcRHIResource = rhiRes;
        req->retainedSrcBuffer = srcBuf;
        if (verState->getPoolToken() != nullptr)
        {
            BufferPoolToken *tok = static_cast<BufferPoolToken *>(verState->getPoolToken());
            req->retainedArenaPage = tok->page;
        }
        req->stagingLease = stagingLease;
        req->commandBuffer = mImpl->cmd;
        req->stagingDataOffset = leadingPad;
        req->tightRowPitch = copySize;
        req->alignedRowPitch = alignedCopySize;
        req->tightSlicePitch = copySize;
        req->alignedSlicePitch = alignedCopySize;
        req->copyRows = 1u;
        req->copyDepth = 1u;
        req->totalBytes = copySize;
        req->simulateGpuError = ConsumeFault(mImpl->faultInject.simulateReadbackGpuError);

        bool slotReused = false;
        ReadbackHandle handle = mImpl->allocateReadbackSlot(req, slotReused);
        if (!handle.isValid())
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(buffer) : pending readback table is full (limit=%zu) !", kMetalMaxPendingReadbacks);
            return rejectMap();
        }
        if (slotReused)
        {
            mImpl->diagnostics.readbackSlotReuses++;
        }

        // 6. 结束当前渲染编码器、落实挂起清屏，再在当前帧命令缓冲用 Blit 录制快照
        endEncoder();
        {
            TResult flushRet = flushPendingClears();
            if (T3D_FAILED(flushRet))
            {
                mImpl->releaseReadbackSlot(handle.index);
                abortCurrentFrame();
                return rejectMap();
            }
        }

        id<MTLBlitCommandEncoder> blitEnc = nil;
        if (!ConsumeFault(mImpl->faultInject.failReadbackBlitEncoder))
        {
            blitEnc = [mImpl->cmd blitCommandEncoder];
        }
        if (blitEnc == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(buffer) : failed to create MTLBlitCommandEncoder !");
            mImpl->releaseReadbackSlot(handle.index);
            return rejectMap();
        }

        [blitEnc copyFromBuffer:srcBuf
                   sourceOffset:alignedSrcOffset
                       toBuffer:stagingLease->buffer
              destinationOffset:0
                           size:alignedCopySize];
        [blitEnc endEncoding];

        req->recorded = true;
        mImpl->markBufferUsedInCurrentFrame(*verState);
        mImpl->retainBufferInCurrentFrame(stagingLease->buffer);
        mImpl->currentFrameReadbacks.push_back(req);
        mImpl->diagnostics.readbackBufferCalls++;
        return handle;
    }

    //--------------------------------------------------------------------------

    ReadbackHandle MetalContext::map(RenderBuffer *src, const ReadbackRegion &region)
    {
        if (!mCapabilities.supportsReadback)
        {
            T3D_RHI_UNSUPPORTED_VALUE(supportsReadback, ReadbackHandle::invalid());
        }

        if (mImpl == nullptr || mImpl->device == nil || mImpl->readbackStagingPool == nullptr)
        {
            return ReadbackHandle::invalid();
        }

        auto rejectMap = [this]() -> ReadbackHandle {
            mImpl->diagnostics.readbackRejectedCalls++;
            return ReadbackHandle::invalid();
        };

        // 1. 仅在 beginRender / endRender 之间接受读回请求
        if (!mImpl->frameActive || mImpl->cmd == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : readback must be recorded between beginRender() and endRender() !");
            return rejectMap();
        }

        // 2. 校验源对象、权限、纹理类型与原生纹理
        if (src == nullptr || src->getRHIResource() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : source RenderBuffer or its RHI resource is null !");
            return rejectMap();
        }

        if ((src->getCPUAccessMode() & kCPURead) == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : source texture was not created with kCPURead access !");
            return rejectMap();
        }

        PixelBuffer *pixelBuf = dynamic_cast<PixelBuffer *>(src);
        if (pixelBuf == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : source RenderBuffer is not a PixelBuffer !");
            return rejectMap();
        }

        RHIResourcePtr rhiRes = src->getRHIResource();
        const RHIResource::ResourceType resType = rhiRes->getResourceType();
        if (resType != RHIResource::ResourceType::kPixelBuffer1D
            && resType != RHIResource::ResourceType::kPixelBuffer2D
            && resType != RHIResource::ResourceType::kPixelBuffer3D
            && resType != RHIResource::ResourceType::kPixelBufferCubemap)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : unsupported resource type (%u) for texture readback !",
                static_cast<uint32_t>(resType));
            return rejectMap();
        }

        MetalPixelBuffer2D *pb2d = (resType == RHIResource::ResourceType::kPixelBuffer2D)
            ? static_cast<MetalPixelBuffer2D *>(rhiRes.get()) : nullptr;
        if (pb2d != nullptr && pb2d->isDescNativeMismatch())
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : RenderTexture descriptor mismatches native MTLTexture after failed resize !");
            return rejectMap();
        }

        id<MTLTexture> nativeTex = (__bridge id<MTLTexture>)rhiRes->getNativeObject();
        if (nativeTex == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : source native MTLTexture is nil !");
            return rejectMap();
        }

        if (nativeTex.framebufferOnly)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : framebufferOnly texture cannot be read back !");
            return rejectMap();
        }

        // 3. 格式校验：拒绝深度/模板与未映射格式；压缩格式须设备支持
        PixelFormat format = PixelFormat::E_PF_UNKNOWN;
        switch (resType)
        {
        case RHIResource::ResourceType::kPixelBuffer1D:
            format = static_cast<PixelBuffer1D *>(pixelBuf)->getDescriptor().format;
            break;
        case RHIResource::ResourceType::kPixelBuffer2D:
            format = static_cast<PixelBuffer2D *>(pixelBuf)->getDescriptor().format;
            break;
        case RHIResource::ResourceType::kPixelBuffer3D:
            format = static_cast<PixelBuffer3D *>(pixelBuf)->getDescriptor().format;
            break;
        case RHIResource::ResourceType::kPixelBufferCubemap:
            format = static_cast<PixelBufferCubemap *>(pixelBuf)->getDescriptor().format;
            break;
        default:
            break;
        }
        const MTLPixelFormat expectedMtlFmt = MetalMapPixelFormat(format);
        if (expectedMtlFmt == MTLPixelFormatInvalid
            || expectedMtlFmt != nativeTex.pixelFormat)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : unsupported or mismatched pixel format [%s] (expected=%lu, native=%lu) !",
                PixelFormatUtil::getName(format),
                (unsigned long)expectedMtlFmt,
                (unsigned long)nativeTex.pixelFormat);
            return rejectMap();
        }

        if (PixelFormatUtil::isDepthFormat(format)
            || IsDepthPixelFormat(nativeTex.pixelFormat)
            || (pb2d != nullptr && pb2d->isDepth()))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : depth/stencil format [%s] readback is not supported !",
                PixelFormatUtil::getName(format));
            return rejectMap();
        }

        const bool isCompressed = PixelFormatUtil::isCompressed(format)
            || IsCompressedPixelFormat(nativeTex.pixelFormat);
        if (isCompressed && !mCapabilities.supportsFormat(format, kFormatSupportTexture))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : compressed format [%s] is not supported by this Metal device !",
                PixelFormatUtil::getName(format));
            return rejectMap();
        }

        const uint32_t blockSize = PixelFormatUtil::getBlockSize(format);
        const uint32_t bytesPerBlock = PixelFormatUtil::getBytesPerBlock(format);
        if (blockSize == 0 || bytesPerBlock == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : invalid block layout for format [%s] (blockSize=%u, bytesPerBlock=%u) !",
                PixelFormatUtil::getName(format), blockSize, bytesPerBlock);
            return rejectMap();
        }

        // 4. 识别纹理维度与 MSAA 预检
        const bool isMultisample = (nativeTex.sampleCount > 1)
            || (pb2d != nullptr && pb2d->getSampleCount() > 1);
        id<MTLTexture> resolveTex = nil;
        if (isMultisample)
        {
            if (pb2d == nullptr || pb2d->getResolveNative() == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "map(texture) : multisample texture has no valid single-sample resolve target !");
                return rejectMap();
            }
            resolveTex = (__bridge id<MTLTexture>)pb2d->getResolveNative();
            if (resolveTex == nil
                || resolveTex.sampleCount != 1
                || resolveTex.framebufferOnly
                || resolveTex.pixelFormat != nativeTex.pixelFormat
                || resolveTex.width != nativeTex.width
                || resolveTex.height != nativeTex.height)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "map(texture) : multisample resolve texture is invalid or incompatible !");
                return rejectMap();
            }
        }

        id<MTLTexture> layoutTex = isMultisample ? resolveTex : nativeTex;
        uint32_t dim = 0;
        switch (layoutTex.textureType)
        {
        case MTLTextureType1D:
        case MTLTextureType1DArray:
            dim = 1u;
            break;
        case MTLTextureType2D:
        case MTLTextureType2DArray:
        case MTLTextureTypeCube:
        case MTLTextureTypeCubeArray:
            dim = 2u;
            break;
        case MTLTextureType3D:
            dim = 3u;
            break;
        default:
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : unsupported MTLTextureType (%lu) !",
                (unsigned long)layoutTex.textureType);
            return rejectMap();
        }

        if (isCompressed && dim != 2u)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : compressed format [%s] only supports 2D/Array/Cube textures on Metal !",
                PixelFormatUtil::getName(format));
            return rejectMap();
        }

        // 5. 校验 mipLevel / arraySlice 与 ReadbackRegion 纹素坐标（拒绝 NaN/Inf/负数/非整数/越界与未用轴）
        const uint32_t totalMips = static_cast<uint32_t>(layoutTex.mipmapLevelCount);
        const uint32_t totalSlices = GetTextureTotalSlices(layoutTex);
        if (region.mipLevel >= totalMips)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : mipLevel %u out of bounds (mipmapLevelCount=%u) !",
                region.mipLevel, totalMips);
            return rejectMap();
        }

        if (dim == 3u)
        {
            if (region.arraySlice != 0u)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "map(texture) : 3D texture requires arraySlice == 0 (got %u) !",
                    region.arraySlice);
                return rejectMap();
            }
        }
        else if (region.arraySlice >= totalSlices)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : arraySlice %u out of bounds (totalSlices=%u) !",
                region.arraySlice, totalSlices);
            return rejectMap();
        }

        uint32_t offX = 0, offY = 0, offZ = 0;
        uint32_t reqW = 0, reqH = 0, reqD = 0;
        if (!ParseReadbackTexelCoord(region.offset.x(), offX)
            || !ParseReadbackTexelCoord(region.offset.y(), offY)
            || !ParseReadbackTexelCoord(region.offset.z(), offZ)
            || !ParseReadbackTexelCoord(region.size.x(), reqW)
            || !ParseReadbackTexelCoord(region.size.y(), reqH)
            || !ParseReadbackTexelCoord(region.size.z(), reqD))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : ReadbackRegion offset/size must be finite non-negative integers !");
            return rejectMap();
        }

        // 严格校验 1D / 2D 未使用的轴
        if (dim == 1u && (offY != 0u || offZ != 0u || reqH > 1u || reqD > 1u))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : invalid unused Y/Z axis for 1D texture (offset=[%u,%u,%u], size=[%u,%u,%u]) !",
                offX, offY, offZ, reqW, reqH, reqD);
            return rejectMap();
        }
        if (dim == 2u && (offZ != 0u || reqD > 1u))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : invalid unused Z axis for 2D/Cube texture (offset=[%u,%u,%u], size=[%u,%u,%u]) !",
                offX, offY, offZ, reqW, reqH, reqD);
            return rejectMap();
        }

        const uint32_t mipW = TextureSubresource::getMipSize(static_cast<uint32_t>(layoutTex.width), region.mipLevel);
        const uint32_t mipH = (dim >= 2u)
            ? TextureSubresource::getMipSize(static_cast<uint32_t>(layoutTex.height), region.mipLevel) : 1u;
        const uint32_t mipD = (dim == 3u)
            ? TextureSubresource::getMipSize(static_cast<uint32_t>(layoutTex.depth), region.mipLevel) : 1u;

        if (offX >= mipW || offY >= mipH || offZ >= mipD)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : offset [%u,%u,%u] out of mip bounds [%u,%u,%u] (mip=%u) !",
                offX, offY, offZ, mipW, mipH, mipD, region.mipLevel);
            return rejectMap();
        }

        const uint32_t copyW = (reqW == 0u) ? (mipW - offX) : reqW;
        const uint32_t copyH = (reqH == 0u) ? (mipH - offY) : reqH;
        const uint32_t copyD = (reqD == 0u) ? (mipD - offZ) : reqD;

        if (copyW == 0u || copyH == 0u || copyD == 0u
            || copyW > mipW - offX || copyH > mipH - offY || copyD > mipD - offZ)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : region [%u,%u,%u]+[%u,%u,%u] exceeds mip bounds [%u,%u,%u] (mip=%u) !",
                offX, offY, offZ, copyW, copyH, copyD, mipW, mipH, mipD, region.mipLevel);
            return rejectMap();
        }

        // 6. BC 块边界校验（允许末端小 mip 或贴齐边界的末块）
        if (blockSize > 1u)
        {
            const bool alignedX = (offX % blockSize == 0u)
                && ((copyW % blockSize == 0u) || (offX + copyW == mipW));
            const bool alignedY = (offY % blockSize == 0u)
                && ((copyH % blockSize == 0u) || (offY + copyH == mipH));
            if (!alignedX || !alignedY)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "map(texture) : compressed format [%s] region [%u,%u]+[%u,%u] must align to %ux%u blocks (mip=%ux%u) !",
                    PixelFormatUtil::getName(format), offX, offY, copyW, copyH, blockSize, blockSize, mipW, mipH);
                return rejectMap();
            }
        }

        // 7. 计算紧凑布局与 Metal Blit 对齐布局，严格防乘加溢出与上限超标
        const size_t tightRowPitch = PixelFormatUtil::getRowPitch(format, copyW);
        const uint32_t copyRows = PixelFormatUtil::getRowCount(format, copyH);
        size_t tightSlicePitch = 0;
        size_t totalBytes = 0;
        if (tightRowPitch == 0 || copyRows == 0
            || !SafeMulSize(tightRowPitch, static_cast<size_t>(copyRows), tightSlicePitch)
            || !SafeMulSize(tightSlicePitch, static_cast<size_t>(copyD), totalBytes)
            || totalBytes == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : tight layout size overflow (%ux%ux%u fmt=%s) !",
                copyW, copyH, copyD, PixelFormatUtil::getName(format));
            return rejectMap();
        }

        size_t alignedRowPitch = tightRowPitch;
        size_t alignedSlicePitch = tightSlicePitch;
        size_t blitBytesPerRow = 0;
        size_t blitBytesPerImage = 0;
        size_t stagingBytes = 0;

        if (dim == 1u)
        {
            // Metal 规范：1D / 1DArray 纹理 copyFromTexture 的 bytesPerRow 与 bytesPerImage 必须为 0
            alignedRowPitch = tightRowPitch;
            alignedSlicePitch = tightRowPitch;
            blitBytesPerRow = 0;
            blitBytesPerImage = 0;
            stagingBytes = tightRowPitch;
        }
        else
        {
            const size_t rowAlign = std::max<size_t>(static_cast<size_t>(bytesPerBlock), 4u);
            size_t maxRowPitchBytes = 0;
            if (!AlignUpSize(tightRowPitch, rowAlign, alignedRowPitch)
                || !SafeMulSize(static_cast<size_t>(bytesPerBlock), kMetalMaxBlitRowPitchBlocks, maxRowPitchBytes)
                || alignedRowPitch > maxRowPitchBytes
                || !SafeMulSize(alignedRowPitch, static_cast<size_t>(copyRows), alignedSlicePitch)
                || !SafeMulSize(alignedSlicePitch, static_cast<size_t>(copyD), stagingBytes))
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "map(texture) : staging layout overflow or bytesPerRow limit exceeded (%ux%ux%u fmt=%s) !",
                    copyW, copyH, copyD, PixelFormatUtil::getName(format));
                return rejectMap();
            }
            blitBytesPerRow = alignedRowPitch;
            blitBytesPerImage = (dim == 3u) ? alignedSlicePitch : 0u;
        }

        const size_t maxAllowedBytes = std::min<size_t>(
            static_cast<size_t>([mImpl->device maxBufferLength]), kMetalReadbackMaxSingleBytes);
        if (stagingBytes == 0 || stagingBytes > maxAllowedBytes)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : staging size %zu exceeds max allowed readback bytes %zu !",
                stagingBytes, maxAllowedBytes);
            return rejectMap();
        }

        // 8. 申请 Shared staging 与请求槽
        bool poolHit = false;
        std::shared_ptr<ReadbackStagingLease> stagingLease;
        if (!ConsumeFault(mImpl->faultInject.failReadbackStagingAllocation))
        {
            stagingLease = mImpl->readbackStagingPool->acquire(
                mImpl->device, stagingBytes, maxAllowedBytes, poolHit);
        }
        if (stagingLease == nullptr || stagingLease->buffer == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : failed to acquire Shared staging buffer (%zu bytes) !", stagingBytes);
            return rejectMap();
        }
        if (poolHit)
        {
            mImpl->diagnostics.readbackStagingPoolHits++;
        }
        else
        {
            mImpl->diagnostics.readbackStagingPoolMisses++;
        }

        auto req = std::make_shared<ReadbackRequestState>();
        req->isTexture = true;
        req->srcRenderBuffer = src;
        req->srcRHIResource = rhiRes;
        req->retainedSrcTexture = layoutTex;
        req->stagingLease = stagingLease;
        req->commandBuffer = mImpl->cmd;
        req->stagingDataOffset = 0u;
        req->tightRowPitch = tightRowPitch;
        req->alignedRowPitch = alignedRowPitch;
        req->tightSlicePitch = tightSlicePitch;
        req->alignedSlicePitch = alignedSlicePitch;
        req->copyRows = copyRows;
        req->copyDepth = copyD;
        req->totalBytes = totalBytes;
        req->simulateGpuError = ConsumeFault(mImpl->faultInject.simulateReadbackGpuError);

        bool slotReused = false;
        ReadbackHandle handle = mImpl->allocateReadbackSlot(req, slotReused);
        if (!handle.isValid())
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : pending readback table is full (limit=%zu) !", kMetalMaxPendingReadbacks);
            return rejectMap();
        }
        if (slotReused)
        {
            mImpl->diagnostics.readbackSlotReuses++;
        }

        // 9. 结束当前渲染编码器并落实挂起清屏，再处理 MSAA Resolve（确保从最新有效单采样结果拷贝）
        endEncoder();
        {
            TResult flushRet = flushPendingClears();
            if (T3D_FAILED(flushRet))
            {
                mImpl->releaseReadbackSlot(handle.index);
                abortCurrentFrame();
                return rejectMap();
            }
        }

        if (isMultisample)
        {
            if (pb2d->isResolveDirty())
            {
                TResult resRet = ensureResolveUpToDate(pb2d);
                if (T3D_FAILED(resRet))
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "map(texture) : failed to resolve multisample texture before readback (ret=%d) !",
                        static_cast<int>(resRet));
                    mImpl->releaseReadbackSlot(handle.index);
                    return rejectMap();
                }
            }
            mImpl->diagnostics.readbackMsaaResolves++;
        }

        // 10. 在当前帧命令缓冲用 Blit 录制快照并结束 Blit（不等待、不自行提交）
        id<MTLBlitCommandEncoder> blitEnc = nil;
        if (!ConsumeFault(mImpl->faultInject.failReadbackBlitEncoder))
        {
            blitEnc = [mImpl->cmd blitCommandEncoder];
        }
        if (blitEnc == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "map(texture) : failed to create MTLBlitCommandEncoder !");
            mImpl->releaseReadbackSlot(handle.index);
            return rejectMap();
        }

        const NSUInteger srcSlice = (dim == 3u) ? 0u : static_cast<NSUInteger>(region.arraySlice);
        [blitEnc copyFromTexture:layoutTex
                     sourceSlice:srcSlice
                     sourceLevel:region.mipLevel
                    sourceOrigin:MTLOriginMake(offX, offY, offZ)
                      sourceSize:MTLSizeMake(copyW, copyH, copyD)
                        toBuffer:stagingLease->buffer
               destinationOffset:0
          destinationBytesPerRow:blitBytesPerRow
        destinationBytesPerImage:blitBytesPerImage];
        [blitEnc endEncoding];

        req->recorded = true;
        mImpl->markTextureUsedInCurrentFrame(rhiRes);
        mImpl->retainTextureInCurrentFrame(layoutTex);
        mImpl->retainBufferInCurrentFrame(stagingLease->buffer);
        mImpl->currentFrameReadbacks.push_back(req);
        mImpl->diagnostics.readbackTextureCalls++;
        return handle;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::unmap(ReadbackHandle handle, Buffer &dst)
    {
        // 无论成功或失败均先清空输出，保证失败路径保持 dst 为空
        dst.release();
        dst.DataSize = 0;

        if (!mCapabilities.supportsReadback)
        {
            T3D_RHI_UNSUPPORTED(supportsReadback);
        }

        if (mImpl == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        // 1. 校验票据有效性、世代与是否已消费
        if (!handle.isValid() || handle.index >= mImpl->readbackSlots.size())
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "unmap : invalid readback handle (index=%u, gen=%u) !",
                handle.index, handle.generation);
            mImpl->diagnostics.readbackRejectedCalls++;
            return T3D_ERR_INVALID_PARAM;
        }

        ReadbackSlot &slot = mImpl->readbackSlots[handle.index];
        if (!slot.occupied || slot.generation != handle.generation || slot.request == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "unmap : expired or already consumed readback handle (index=%u, gen=%u, slotGen=%u, occupied=%d) !",
                handle.index, handle.generation, slot.generation, slot.occupied ? 1 : 0);
            mImpl->diagnostics.readbackRejectedCalls++;
            return T3D_ERR_INVALID_PARAM;
        }

        // 有效票据只消费一次：无论成功失败均移除槽位并推进世代
        std::shared_ptr<ReadbackRequestState> req = slot.request;
        mImpl->releaseReadbackSlot(handle.index);

        // 2. 检查录制与提交状态：禁止在 endRender 提交前等待未提交命令或拆帧
        if (!req->recorded || !req->submitted || req->commandBuffer == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "unmap : readback command buffer has not been submitted yet (recorded=%d, submitted=%d). "
                "map() must be called inside beginRender/endRender and unmap() after endRender() !",
                req->recorded ? 1 : 0, req->submitted ? 1 : 0);
            mImpl->diagnostics.readbackRejectedCalls++;
            return T3D_ERR_FAIL;
        }

        // 3. 等待对应已提交命令完成
        [req->commandBuffer waitUntilCompleted];

        const MTLCommandBufferStatus status = req->commandBuffer.status;
        NSError *cbErr = req->commandBuffer.error;
        const bool simulatedErr = req->simulateGpuError;
        if (status != MTLCommandBufferStatusCompleted
            || cbErr != nil
            || req->gpuError.load(std::memory_order_acquire)
            || simulatedErr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "unmap : readback command buffer failed (status=%ld, simulated=%d, err=%s) !",
                static_cast<long>(status),
                simulatedErr ? 1 : 0,
                (cbErr != nil && cbErr.localizedDescription != nil)
                    ? [cbErr.localizedDescription UTF8String] : "none");
            reportCommandBufferErrorIfFatal((__bridge void *)req->commandBuffer, "MetalContext::unmap");
            mImpl->diagnostics.readbackRejectedCalls++;
            return isDeviceLost() ? T3D_ERR_RENDER_DEVICE_LOST : T3D_ERR_METAL_DEVICE;
        }

        // 4. 校验 staging 内存与布局边界
        id<MTLBuffer> staging = (req->stagingLease != nullptr) ? req->stagingLease->buffer : nil;
        if (staging == nil || [staging contents] == nullptr || req->totalBytes == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "unmap : invalid staging buffer or zero readback size !");
            mImpl->diagnostics.readbackRejectedCalls++;
            return T3D_ERR_METAL_BUFFER;
        }

        const size_t stagingLen = static_cast<size_t>(staging.length);
        if (!req->isTexture)
        {
            if (req->stagingDataOffset > stagingLen
                || req->totalBytes > stagingLen - req->stagingDataOffset)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "unmap : linear staging bounds invalid (offset=%zu, bytes=%zu, stagingLen=%zu) !",
                    req->stagingDataOffset, req->totalBytes, stagingLen);
                mImpl->diagnostics.readbackRejectedCalls++;
                return T3D_ERR_METAL_BUFFER;
            }
        }
        else
        {
            size_t requiredStaging = 0;
            if (!SafeMulSize(req->alignedSlicePitch, static_cast<size_t>(req->copyDepth), requiredStaging)
                || requiredStaging > stagingLen)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "unmap : texture staging bounds invalid (required=%zu, stagingLen=%zu) !",
                    requiredStaging, stagingLen);
                mImpl->diagnostics.readbackRejectedCalls++;
                return T3D_ERR_METAL_BUFFER;
            }
        }

        // 5. 按紧凑总量分配输出 Buffer（失败保持为空）
        uint8_t *outData = nullptr;
        if (!ConsumeFault(mImpl->faultInject.failReadbackOutputAllocation))
        {
            try
            {
                outData = T3D_POD_NEW_ARRAY(uint8_t, req->totalBytes);
            }
            catch (const std::bad_alloc &)
            {
                outData = nullptr;
            }
        }
        if (outData == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "unmap : failed to allocate %zu bytes for readback output Buffer !", req->totalBytes);
            mImpl->diagnostics.readbackRejectedCalls++;
            return T3D_ERR_FAIL;
        }

        // 6. 拷贝紧凑数据：线性按指定范围，纹理逐 Z 逐行去除填充
        const uint8_t *srcBase = static_cast<const uint8_t *>([staging contents]);
        if (!req->isTexture)
        {
            std::memcpy(outData, srcBase + req->stagingDataOffset, req->totalBytes);
        }
        else
        {
            for (uint32_t z = 0; z < req->copyDepth; ++z)
            {
                const uint8_t *srcSlice = srcBase + static_cast<size_t>(z) * req->alignedSlicePitch;
                uint8_t *dstSlice = outData + static_cast<size_t>(z) * req->tightSlicePitch;
                if (req->alignedRowPitch == req->tightRowPitch)
                {
                    std::memcpy(dstSlice, srcSlice, req->tightSlicePitch);
                }
                else
                {
                    for (uint32_t y = 0; y < req->copyRows; ++y)
                    {
                        std::memcpy(dstSlice + static_cast<size_t>(y) * req->tightRowPitch,
                            srcSlice + static_cast<size_t>(y) * req->alignedRowPitch,
                            req->tightRowPitch);
                    }
                }
            }
        }

        dst.Data = outData;
        dst.DataSize = req->totalBytes;
        mImpl->diagnostics.readbackUnmapCalls++;
        return T3D_OK;
    }

    TResult MetalContext::writeBuffer(RenderBuffer *renderBuffer, const Buffer &buffer, bool discardWholeBuffer, size_t dstOffset)
    {
        TResult ret = mCapabilities.checkWriteBuffer(LOG_TAG_METALRENDERER, "writeBuffer",
            renderBuffer, buffer, discardWholeBuffer, dstOffset, /*requireDynamicUsage=*/false);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        RHIResourcePtr rhiRes = renderBuffer->getRHIResource();
        const RHIResource::ResourceType resType = rhiRes->getResourceType();
        MetalBufferVersionState *verState = GetLinearBufferVersionState(rhiRes);
        if (verState == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "writeBuffer: unsupported non-linear resource type (%u) !", static_cast<uint32_t>(resType));
            return T3D_ERR_INVALID_PARAM;
        }

        void *native = verState->getNativeObject();
        if (native == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "writeBuffer: native MTLBuffer is null !");
            return T3D_ERR_METAL_BUFFER;
        }

        id<MTLBuffer> curBuf = (__bridge id<MTLBuffer>)native;
        const size_t curBaseOffset = verState->getNativeOffset();
        const size_t nativeLen = static_cast<size_t>(curBuf.length);
        const size_t capacity = (verState->getLogicalSize() > 0)
            ? verState->getLogicalSize() : renderBuffer->getGPUSizeInBytes();

        if (capacity == 0 || curBaseOffset > nativeLen || capacity > nativeLen - curBaseOffset)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "writeBuffer: native buffer length mismatch (capacity=%zu, base=%zu, nativeLen=%zu) !",
                capacity, curBaseOffset, nativeLen);
            return T3D_ERR_METAL_BUFFER;
        }

        // 先查 dstOffset <= capacity，再查 DataSize <= capacity - dstOffset，防止无符号加法溢出
        if (dstOffset > capacity || buffer.DataSize > capacity - dstOffset)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "writeBuffer: range [%zu, +%zu) exceeds buffer capacity %zu !",
                dstOffset, buffer.DataSize, capacity);
            return T3D_ERR_OUT_OF_BOUND;
        }

        // 检查当前版本是否已被本帧或任一在途帧引用
        bool currentInUse = false;
        if (mImpl->frameSync != nullptr)
        {
            std::lock_guard<std::mutex> lock(mImpl->frameSync->mutex);
            for (uint32_t s = 0; s < kMetalMaxFramesInFlight; ++s)
            {
                const uint64_t usedGen = verState->getUsedSlotGeneration(s);
                if (usedGen != 0
                    && mImpl->frameSync->slots[s].inUse
                    && mImpl->frameSync->slots[s].generation == usedGen)
                {
                    currentInUse = true;
                    break;
                }
            }
        }

        // discard 始终取未被引用的新区；局部写若旧版本正在本帧或在途帧使用，先复制完整有效内容到新版本再覆写区间
        if (discardWholeBuffer || currentInUse)
        {
            std::shared_ptr<BufferArenaPage> newPage;
            size_t newOffset = 0;
            if (mImpl->dynamicPool == nullptr
                || !mImpl->dynamicPool->allocate(mImpl->device, capacity, newPage, newOffset)
                || newPage == nullptr || newPage->mtlBuffer == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "writeBuffer: failed to allocate new buffer version (%zu bytes) !", capacity);
                return T3D_ERR_METAL_BUFFER;
            }

            uint8_t *dstPtr = static_cast<uint8_t *>([newPage->mtlBuffer contents]) + newOffset;
            if (!discardWholeBuffer)
            {
                const uint8_t *srcPtr = static_cast<const uint8_t *>([curBuf contents]) + curBaseOffset;
                memcpy(dstPtr, srcPtr, capacity);
                memcpy(dstPtr + dstOffset, buffer.Data, buffer.DataSize);
                mImpl->diagnostics.bufferPartialCopies++;
            }
            else
            {
                memcpy(dstPtr, buffer.Data, buffer.DataSize);
                if (buffer.DataSize < capacity)
                {
                    memset(dstPtr + buffer.DataSize, 0, capacity - buffer.DataSize);
                }
            }

            BufferPoolToken *newToken = new BufferPoolToken{newPage};
            verState->switchVersion((__bridge void *)newPage->mtlBuffer, newOffset,
                newToken, &ReleaseBufferPoolToken);
            mImpl->diagnostics.bufferVersionAllocations++;
        }
        else
        {
            // 非 discard 且当前版本未被任何活跃/在途帧引用，可直接原地写入并递增代次
            uint8_t *dstPtr = static_cast<uint8_t *>([curBuf contents]) + curBaseOffset;
            memcpy(dstPtr + dstOffset, buffer.Data, buffer.DataSize);
            verState->bumpVersion();
        }

        // 写成功后立即给已绑定的 VB / VS CB / PS CB Pending 槽位置脏，确保绑定后再写无需重调 setter
        if (resType == RHIResource::ResourceType::kVertexBuffer)
        {
            for (uint32_t slot = 0; slot < kMetalMaxVertexBufferSlots; ++slot)
            {
                if (mImpl->vb[slot].resource.get() == rhiRes.get())
                {
                    mImpl->vbDirtyMask |= (1u << slot);
                }
            }
        }
        else if (resType == RHIResource::ResourceType::kConstantBuffer)
        {
            for (uint32_t slot = 0; slot < kMetalMaxConstantBufferSlots; ++slot)
            {
                if (mImpl->vsBindings.cb[slot].resource.get() == rhiRes.get())
                {
                    mImpl->vsBindings.cbDirtyMask |= (1u << slot);
                }
                if (mImpl->psBindings.cb[slot].resource.get() == rhiRes.get())
                {
                    mImpl->psBindings.cbDirtyMask |= (1u << slot);
                }
            }
        }
        if (resType == RHIResource::ResourceType::kStructuredBuffer
            || resType == RHIResource::ResourceType::kVertexBuffer
            || resType == RHIResource::ResourceType::kIndexBuffer)
        {
            for (uint32_t slot = 0; slot < kMetalMaxStructuredBufferSlots; ++slot)
            {
                if (mImpl->vsBindings.srvBuf[slot].resource.get() == renderBuffer)
                {
                    mImpl->vsBindings.srvBufDirtyMask |= (1u << slot);
                }
                if (mImpl->psBindings.srvBuf[slot].resource.get() == renderBuffer)
                {
                    mImpl->psBindings.srvBufDirtyMask |= (1u << slot);
                }
                if (mImpl->csBindings.srvBuf[slot].resource.get() == renderBuffer)
                {
                    mImpl->csBindings.srvBufDirtyMask |= (1u << slot);
                }
            }
            for (uint32_t slot = 0; slot < kMetalMaxUnorderedAccessSlots; ++slot)
            {
                if (mImpl->csBindings.uav[slot].resource.get() == renderBuffer)
                {
                    mImpl->csBindings.uavDirtyMask |= (1u << slot);
                }
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::updateTexture(PixelBuffer *buffer, uint32_t mipLevel, uint32_t arraySlice,
        const TextureBox &box, const void *data, uint32_t rowPitch, uint32_t depthPitch)
    {
        if (mImpl == nullptr || mImpl->device == nil || mImpl->queue == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        auto rejectUpdate = [this](TResult err) -> TResult {
            mImpl->diagnostics.updateTextureRejectedCalls++;
            return err;
        };

        // 1. 公共参数、不可变、深度、MSAA、层/盒、压缩块对齐、行距/层距预检
        TextureUpdateInfo info;
        TResult ret = mCapabilities.checkUpdateTexture(LOG_TAG_METALRENDERER, "updateTexture",
            buffer, mipLevel, arraySlice, box, data, rowPitch, depthPitch, info);
        if (T3D_FAILED(ret))
        {
            return rejectUpdate(ret);
        }

        RHIResourcePtr rhiRes = buffer->getRHIResource();
        void *native = (rhiRes != nullptr) ? rhiRes->getNativeObject() : nullptr;
        if (native == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "updateTexture : native MTLTexture is null !");
            return rejectUpdate(T3D_ERR_METAL_TEXTURE);
        }

        id<MTLTexture> tex = (__bridge id<MTLTexture>)native;
        const MTLPixelFormat expectedFmt = MetalMapPixelFormat(info.format);
        if (tex.framebufferOnly || tex.sampleCount != 1 || expectedFmt == MTLPixelFormatInvalid
            || tex.pixelFormat != expectedFmt)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "updateTexture : native texture state/format mismatch (fbOnly=%d, sc=%lu, fmt=%lu vs %lu) !",
                tex.framebufferOnly ? 1 : 0, (unsigned long)tex.sampleCount,
                (unsigned long)tex.pixelFormat, (unsigned long)expectedFmt);
            return rejectUpdate(T3D_ERR_INVALID_PARAM);
        }

        // 校验原生纹理类型与描述维度一致
        const bool typeMatches =
            (info.dimension == 1 && (tex.textureType == MTLTextureType1D || tex.textureType == MTLTextureType1DArray))
            || (info.dimension == 2 && !info.isCubemap && (tex.textureType == MTLTextureType2D || tex.textureType == MTLTextureType2DArray))
            || (info.dimension == 2 && info.isCubemap && (tex.textureType == MTLTextureTypeCube || tex.textureType == MTLTextureTypeCubeArray))
            || (info.dimension == 3 && tex.textureType == MTLTextureType3D);
        if (!typeMatches)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "updateTexture : native textureType (%lu) does not match PixelBuffer dimension (%u, cube=%d) !",
                (unsigned long)tex.textureType, info.dimension, info.isCubemap ? 1 : 0);
            return rejectUpdate(T3D_ERR_INVALID_PARAM);
        }

        const uint32_t targetSlice = (info.dimension == 3) ? 0u : arraySlice;
        const uint32_t nativeSlices = GetTextureTotalSlices(tex);
        if (mipLevel >= static_cast<uint32_t>(tex.mipmapLevelCount) || targetSlice >= nativeSlices)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "updateTexture : subresource (mip=%u/%lu, slice=%u/%u) exceeds native bounds !",
                mipLevel, (unsigned long)tex.mipmapLevelCount, targetSlice, nativeSlices);
            return rejectUpdate(T3D_ERR_OUT_OF_BOUND);
        }

        const uint32_t nativeMipW = TextureSubresource::getMipSize(static_cast<uint32_t>(tex.width), mipLevel);
        const uint32_t nativeMipH = (info.dimension == 1) ? 1u : TextureSubresource::getMipSize(static_cast<uint32_t>(tex.height), mipLevel);
        const uint32_t nativeMipD = (info.dimension == 3) ? TextureSubresource::getMipSize(static_cast<uint32_t>(tex.depth), mipLevel) : 1u;
        if (info.offsetX > nativeMipW || info.copyWidth > nativeMipW - info.offsetX
            || info.offsetY > nativeMipH || info.copyHeight > nativeMipH - info.offsetY
            || info.offsetZ > nativeMipD || info.copyDepth > nativeMipD - info.offsetZ)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "updateTexture : update box [%u+%u, %u+%u, %u+%u] exceeds native mip [%u x %u x %u] !",
                info.offsetX, info.copyWidth, info.offsetY, info.copyHeight, info.offsetZ, info.copyDepth,
                nativeMipW, nativeMipH, nativeMipD);
            return rejectUpdate(T3D_ERR_OUT_OF_BOUND);
        }

        const bool isCpuWritable = (tex.storageMode == MTLStorageModeShared || tex.storageMode == MTLStorageModeManaged);
        const bool inFlight = mImpl->isTextureInFlight(rhiRes);

        // 2. 仅帧外、CPU 可写且确认无在途 GPU 访问时才允许直接 replaceRegion；cmd == nil 不等于 GPU 空闲
        if (!mImpl->frameActive && isCpuWritable && !inFlight)
        {
            const bool isTight = (info.srcRowPitch == info.tightRowPitch)
                && (info.copyDepth <= 1 || info.srcDepthPitch == info.tightSlicePitch);
            Buffer packed;
            const uint8_t *uploadPtr = static_cast<const uint8_t *>(data);
            if (!isTight)
            {
                RHICapabilities::packTextureUpdateData(info, data, packed);
                if (packed.Data == nullptr)
                {
                    return rejectUpdate(T3D_ERR_METAL_DEVICE);
                }
                uploadPtr = packed.Data;
            }

            if (info.dimension == 1)
            {
                MTLRegion region = MTLRegionMake1D(info.offsetX, info.copyWidth);
                [tex replaceRegion:region mipmapLevel:mipLevel slice:targetSlice
                         withBytes:uploadPtr bytesPerRow:0 bytesPerImage:0];
            }
            else if (info.dimension == 2)
            {
                MTLRegion region = MTLRegionMake2D(info.offsetX, info.offsetY, info.copyWidth, info.copyHeight);
                [tex replaceRegion:region mipmapLevel:mipLevel slice:targetSlice
                         withBytes:uploadPtr bytesPerRow:info.tightRowPitch bytesPerImage:0];
            }
            else
            {
                MTLRegion region = MTLRegionMake3D(info.offsetX, info.offsetY, info.offsetZ,
                    info.copyWidth, info.copyHeight, info.copyDepth);
                [tex replaceRegion:region mipmapLevel:mipLevel slice:0
                         withBytes:uploadPtr bytesPerRow:info.tightRowPitch bytesPerImage:info.tightSlicePitch];
            }

            packed.release();
            if (rhiRes->getResourceType() == RHIResource::ResourceType::kPixelBuffer2D)
            {
                static_cast<MetalPixelBuffer2D *>(rhiRes.get())->markNativeModified();
            }
            mImpl->diagnostics.updateTextureCalls++;
            mImpl->diagnostics.updateTextureDirectCalls++;
            return T3D_OK;
        }

        // 3. 帧内、Private 目标或存在在途 GPU 访问：必须通过 Shared staging MTLBuffer + MTLBlitCommandEncoder
        const uint32_t bytesPerBlock = PixelFormatUtil::getBytesPerBlock(info.format);
        if (bytesPerBlock == 0)
        {
            return rejectUpdate(T3D_ERR_INVALID_PARAM);
        }

        size_t stagingRowPitch = 0;
        size_t stagingSlicePitch = 0;
        size_t stagingTotalBytes = 0;
        NSUInteger blitBytesPerRow = 0;
        NSUInteger blitBytesPerImage = 0;

        if (info.dimension == 1)
        {
            stagingRowPitch = info.tightRowPitch;
            stagingSlicePitch = info.tightRowPitch;
            stagingTotalBytes = info.tightRowPitch;
            blitBytesPerRow = 0;
            blitBytesPerImage = 0;
        }
        else
        {
            const size_t rowAlign = std::max<size_t>(static_cast<size_t>(bytesPerBlock), 4u);
            if (!AlignUpSize(info.tightRowPitch, rowAlign, stagingRowPitch)
                || !SafeMulSize(stagingRowPitch, static_cast<size_t>(info.rowCount), stagingSlicePitch)
                || !SafeMulSize(stagingSlicePitch, static_cast<size_t>(info.copyDepth), stagingTotalBytes))
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "updateTexture : staging layout overflow (%ux%ux%u fmt=%s) !",
                    info.copyWidth, info.copyHeight, info.copyDepth, PixelFormatUtil::getName(info.format));
                return rejectUpdate(T3D_ERR_INVALID_PARAM);
            }
            blitBytesPerRow = static_cast<NSUInteger>(stagingRowPitch);
            blitBytesPerImage = (info.dimension == 3) ? static_cast<NSUInteger>(stagingSlicePitch) : 0;
        }

        if (stagingTotalBytes == 0 || stagingTotalBytes > static_cast<size_t>([mImpl->device maxBufferLength]))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "updateTexture : staging size %zu exceeds device limit %llu !",
                stagingTotalBytes, static_cast<unsigned long long>([mImpl->device maxBufferLength]));
            return rejectUpdate(T3D_ERR_METAL_BUFFER);
        }

        id<MTLBuffer> staging = nil;
        if (!ConsumeFault(mImpl->faultInject.failTextureStagingBuffer))
        {
            staging = [mImpl->device newBufferWithLength:stagingTotalBytes options:MTLResourceStorageModeShared];
        }
        if (staging == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "updateTexture : failed to allocate staging MTLBuffer (%zu bytes) !", stagingTotalBytes);
            return rejectUpdate(T3D_ERR_METAL_BUFFER);
        }

        // 先按 srcDepthPitch / srcRowPitch 紧排拷贝有效像素，绝不把 CPU padding 当像素写入
        Buffer packed;
        RHICapabilities::packTextureUpdateData(info, data, packed);
        if (packed.Data == nullptr)
        {
            return rejectUpdate(T3D_ERR_METAL_DEVICE);
        }

        uint8_t *stagingBase = static_cast<uint8_t *>([staging contents]);
        if (info.dimension == 1 || stagingRowPitch == info.tightRowPitch)
        {
            std::memcpy(stagingBase, packed.Data, info.tightTotalBytes);
        }
        else
        {
            for (uint32_t z = 0; z < info.copyDepth; ++z)
            {
                const uint8_t *srcSlice = packed.Data + static_cast<size_t>(z) * info.tightSlicePitch;
                uint8_t *dstSlice = stagingBase + static_cast<size_t>(z) * stagingSlicePitch;
                for (uint32_t y = 0; y < info.rowCount; ++y)
                {
                    uint8_t *dstRow = dstSlice + static_cast<size_t>(y) * stagingRowPitch;
                    std::memcpy(dstRow, srcSlice + static_cast<size_t>(y) * info.tightRowPitch, info.tightRowPitch);
                    if (stagingRowPitch > info.tightRowPitch)
                    {
                        std::memset(dstRow + info.tightRowPitch, 0, stagingRowPitch - info.tightRowPitch);
                    }
                }
            }
        }
        packed.release();

        const MTLSize copySize = (info.dimension == 1)
            ? MTLSizeMake(info.copyWidth, 1, 1)
            : (info.dimension == 2)
                ? MTLSizeMake(info.copyWidth, info.copyHeight, 1)
                : MTLSizeMake(info.copyWidth, info.copyHeight, info.copyDepth);
        const MTLOrigin dstOrigin = (info.dimension == 1)
            ? MTLOriginMake(info.offsetX, 0, 0)
            : (info.dimension == 2)
                ? MTLOriginMake(info.offsetX, info.offsetY, 0)
                : MTLOriginMake(info.offsetX, info.offsetY, info.offsetZ);

        auto encodeBlit = [&](id<MTLCommandBuffer> targetCmd) -> TResult {
            id<MTLBlitCommandEncoder> blitEnc = nil;
            if (!ConsumeFault(mImpl->faultInject.failTextureBlitEncoder))
            {
                blitEnc = [targetCmd blitCommandEncoder];
            }
            if (blitEnc == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "updateTexture : failed to create MTLBlitCommandEncoder !");
                return T3D_ERR_METAL_DEVICE;
            }
            [blitEnc copyFromBuffer:staging
                       sourceOffset:0
                  sourceBytesPerRow:blitBytesPerRow
                sourceBytesPerImage:blitBytesPerImage
                         sourceSize:copySize
                          toTexture:tex
                   destinationSlice:targetSlice
                   destinationLevel:mipLevel
                  destinationOrigin:dstOrigin];
            [blitEnc endEncoding];
            return T3D_OK;
        };

        if (mImpl->frameActive)
        {
            if (mImpl->cmd == nil)
            {
                return rejectUpdate(T3D_ERR_METAL_DEVICE);
            }
            endEncoder();
            {
                TResult flushRet = flushPendingClears();
                if (T3D_FAILED(flushRet))
                {
                    abortCurrentFrame();
                    return rejectUpdate(flushRet);
                }
            }
            TResult encRet = encodeBlit(mImpl->cmd);
            if (T3D_FAILED(encRet))
            {
                return rejectUpdate(encRet);
            }
            // 完成前保留 staging 引用不复用，且记录目标纹理本帧已访问
            mImpl->retainBufferInCurrentFrame(staging);
            mImpl->markTextureUsedInCurrentFrame(rhiRes);
            mImpl->diagnostics.updateTextureInFrameCalls++;
        }
        else
        {
            id<MTLCommandBuffer> standaloneCmd = nil;
            if (!ConsumeFault(mImpl->faultInject.failTextureBlitCommandBuffer))
            {
                standaloneCmd = [mImpl->queue commandBuffer];
            }
            if (standaloneCmd == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "updateTexture : failed to create out-of-frame MTLCommandBuffer !");
                return rejectUpdate(T3D_ERR_METAL_DEVICE);
            }
            TResult encRet = encodeBlit(standaloneCmd);
            if (T3D_FAILED(encRet))
            {
                return rejectUpdate(encRet);
            }
            [standaloneCmd commit];
            [standaloneCmd waitUntilCompleted];
            if (standaloneCmd.status != MTLCommandBufferStatusCompleted)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "updateTexture : out-of-frame command buffer failed (status=%ld, err=%s) !",
                    (long)standaloneCmd.status,
                    standaloneCmd.error != nil ? [[standaloneCmd.error localizedDescription] UTF8String] : "none");
                return rejectUpdate(T3D_ERR_METAL_DEVICE);
            }
            mImpl->diagnostics.updateTextureOutOfFrameCalls++;
        }

        if (rhiRes->getResourceType() == RHIResource::ResourceType::kPixelBuffer2D)
        {
            static_cast<MetalPixelBuffer2D *>(rhiRes.get())->markNativeModified();
        }
        mImpl->diagnostics.updateTextureCalls++;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::beginRender()
    {
        // 拒绝重入，避免在途帧票与命令缓冲混乱
        if (mImpl->frameActive || mImpl->frameTicketHeld || mImpl->cmd != nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "beginRender: re-entrant call while a frame is already active !");
            return T3D_ERR_FAIL;
        }

        MetalWindowPtr frameWin = (mImpl->window != nullptr) ? mImpl->window : mImpl->defaultWindow;
        if (frameWin == nullptr || mImpl->queue == nil || mImpl->frameSync == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }
        mImpl->window = frameWin;

        // 在安全帧边界提交主线程发布的最新逻辑/物理尺寸与 backingScale；最小化或零 bounds 时暂停取帧，不占帧额度
        bool sizeChanged = false;
        bool scaleChanged = false;
        if (!frameWin->commitPendingResizeForFrame(sizeChanged, scaleChanged))
        {
            mImpl->diagnostics.windowPausedSkips++;
            return T3D_ERR_METAL_DRAWABLE;
        }
        if (sizeChanged)
        {
            mImpl->diagnostics.windowResizeRefreshes++;
        }
        if (scaleChanged)
        {
            mImpl->diagnostics.windowBackingScaleChanges++;
        }

        // 获取三帧限流票据
        dispatch_semaphore_wait(mImpl->frameSync->semaphore, DISPATCH_TIME_FOREVER);
        {
            std::lock_guard<std::mutex> lock(mImpl->frameSync->mutex);
            mImpl->frameSync->totalAcquires++;
        }
        mImpl->frameTicketHeld = true;

        // 非阻塞派发上一批已完成的查询结果
        drainCompletedQueriesNonBlocking();

        // 按真实空闲状态分配帧槽，不依赖帧号取模
        const int32_t slot = mImpl->frameSync->acquireFreeSlot();
        if (slot < 0)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "beginRender: no free frame slot available !");
            abortCurrentFrame();
            return T3D_ERR_FAIL;
        }
        mImpl->activeFrameSlot = slot;

        // 复用当前空闲帧槽前清零 visibilityResultBuffer 并重置本帧查询游标
        // （上一帧 GPU 完成回调已先取走全部查询数据再归还此槽，清零安全无竞争）
        {
            QueryFrameSlotResources &qRes = mImpl->queryFrameSlots[slot];
            qRes.visibilityUsed = 0;
            qRes.timestampUsed = 0;
            if (qRes.visibilityBuffer != nil && qRes.visibilityCapacity > 0)
            {
                memset([qRes.visibilityBuffer contents], 0,
                    static_cast<size_t>(qRes.visibilityCapacity) * sizeof(uint64_t));
            }
        }
        mImpl->activeOcclusion.reset();
        mImpl->currentFrameQueries.clear();
        mImpl->timestampFenceUpdatedInCmd = false;
        mImpl->timestampFencePendingForRender = false;

        frameWin->setFrameActiveHint(true);

        void *rawDrawable = nullptr;
        if (!ConsumeFault(mImpl->faultInject.failAcquireDrawable))
        {
            rawDrawable = frameWin->acquireDrawable();
        }
        if (rawDrawable == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "beginRender: Failed to acquire CAMetalDrawable !");
            abortCurrentFrame();
            return T3D_ERR_METAL_DRAWABLE;
        }

        mImpl->framePresentedWindows.clear();
        trackPresentedWindow(frameWin);
        frameWin->setColorSyncState(MetalWindow::ColorSyncState::kSynced);

        id<MTLCommandBuffer> cmd = nil;
        if (!ConsumeFault(mImpl->faultInject.failCommandBuffer))
        {
            cmd = [mImpl->queue commandBuffer];
        }
        if (cmd == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "beginRender: Failed to create MTLCommandBuffer !");
            abortCurrentFrame();
            return T3D_ERR_METAL_DEVICE;
        }

        mImpl->cmd = cmd;
        mImpl->encoder = nil;
        mImpl->frameActive = true;
        mImpl->debugGroups.clear();
        mImpl->deferredCmdPops = 0;
        return T3D_OK;
    }

    TResult MetalContext::endRender()
    {
        // beginRender 失败或本帧已中止后，Agent::renderOneFrame 仍可能调用 endRender：
        // 必须安全报错，绝不能二次 signal 信号量
        if (!mImpl->frameActive || mImpl->cmd == nil)
        {
            mImpl->debugGroups.clear();
            mImpl->deferredCmdPops = 0;
            return T3D_ERR_INVALID_POINTER;
        }

        drainCompletedQueriesNonBlocking();

        // 任何未闭合的遮挡查询不得跨帧：立即结束活动态并将该次作废
        if (mImpl->activeOcclusion.query != nullptr)
        {
            invalidateActiveOcclusionQuery();
        }

        endEncoder();

        // present / commit 前必须把所有挂起清屏落实到原目标
        TResult flushRet = flushPendingClears();
        if (T3D_FAILED(flushRet))
        {
            abortCurrentFrame();
            return flushRet;
        }

        // 没配对的命令缓冲分组在提交前补齐
        for (auto itr = mImpl->debugGroups.rbegin(); itr != mImpl->debugGroups.rend(); ++itr)
        {
            if (!itr->onEncoder)
            {
                [mImpl->cmd popDebugGroup];
            }
        }
        mImpl->debugGroups.clear();
        mImpl->deferredCmdPops = 0;

        // present 前确保每个写入过 MSAA 颜色的窗口均已完成最新 Resolve 到对应 Drawable，绝不用旧 MSAA 覆盖 Blit 写入的 Drawable
        for (const auto &win : mImpl->framePresentedWindows)
        {
            if (win != nullptr && win->getEffectiveSampleCount() > 1u
                && win->getColorSyncState() == MetalWindow::ColorSyncState::kMsaaNewerThanDrawable)
            {
                TResult resRet = ensureWindowMsaaResolvedToDrawable(win.get(), (__bridge void *)mImpl->cmd);
                if (T3D_FAILED(resRet))
                {
                    abortCurrentFrame();
                    return resRet;
                }
            }
        }

        // 测试侧 present 前像素采集钩子（优先采集当前绑定窗口的最新 drawable，在 presentDrawable 前同一命令缓冲执行）
        id<CAMetalDrawable> captureDrawable = (mImpl->window != nullptr)
            ? (__bridge id<CAMetalDrawable>)mImpl->window->getDrawable() : nil;
        if (captureDrawable == nil)
        {
            for (auto itr = mImpl->framePresentedWindows.rbegin(); itr != mImpl->framePresentedWindows.rend(); ++itr)
            {
                if (*itr != nullptr && (*itr)->getDrawable() != nullptr)
                {
                    captureDrawable = (__bridge id<CAMetalDrawable>)(*itr)->getDrawable();
                    break;
                }
            }
        }
        if (mImpl->prePresentCallback != nullptr && captureDrawable != nil && captureDrawable.texture != nil)
        {
            MetalPrePresentCallback cb = mImpl->prePresentCallback;
            void *userData = mImpl->prePresentUserData;
            cb((__bridge void *)mImpl->cmd, (__bridge void *)captureDrawable.texture, userData);
        }

        for (const auto &win : mImpl->framePresentedWindows)
        {
            if (win == nullptr)
            {
                continue;
            }
            id<CAMetalDrawable> drawable = (__bridge id<CAMetalDrawable>)win->getDrawable();
            if (drawable != nil)
            {
                [mImpl->cmd presentDrawable:drawable];
                mImpl->diagnostics.presentCalls++;
            }
        }

        id<MTLCommandBuffer> commitCmd = mImpl->cmd;
        const uint32_t committedSlot = static_cast<uint32_t>(mImpl->activeFrameSlot);
        std::shared_ptr<FrameSyncState> syncState = mImpl->frameSync;
        std::shared_ptr<Impl::CallbackGuard> guard = mImpl->callbackGuard;
        MetalContext *self = this;
        const bool simulateCompletedError = ConsumeFault(mImpl->faultInject.simulateCompletedHandlerError);

        // 本帧录制的所有读回请求标为已提交，并移交一份引用给完成回调，
        // 保证 GPU 真正结束使用前 staging 绝不会归池复用
        std::vector<std::shared_ptr<ReadbackRequestState>> committedReadbacks;
        committedReadbacks.swap(mImpl->currentFrameReadbacks);
        for (const auto &rb : committedReadbacks)
        {
            if (rb != nullptr)
            {
                rb->submitted = true;
            }
        }
        auto committedReadbacksHolder =
            std::make_shared<std::vector<std::shared_ptr<ReadbackRequestState>>>(std::move(committedReadbacks));

        // 本帧发起的所有 GPU 查询移交完成回调：GPU 完成后先提取纯数值再释放帧槽，
        // 确保下一帧清零/复用帧槽前全部数据已取走，且由串行发布路径按发起序过滤旧序号
        std::vector<IssuedQueryRecord> committedQueries;
        committedQueries.swap(mImpl->currentFrameQueries);
        bool hasCommittedTimestamp = false;
        for (const IssuedQueryRecord &iq : committedQueries)
        {
            if (iq.type == QueryType::kTimestamp && !iq.failed && iq.hasTimestampSlot)
            {
                hasCommittedTimestamp = true;
                break;
            }
        }
        const TimestampSyncSample beforeSubmitTsSample = hasCommittedTimestamp
            ? SampleCpuGpuSyncPoint(mImpl->device) : TimestampSyncSample{};
        id<MTLBuffer> frameVisBuffer = mImpl->queryFrameSlots[committedSlot].visibilityBuffer;
        const uint32_t frameVisCapacity = mImpl->queryFrameSlots[committedSlot].visibilityCapacity;
        id<MTLCounterSampleBuffer> frameTsBuffer = mImpl->queryFrameSlots[committedSlot].timestampBuffer;
        const uint32_t frameTsUsed = mImpl->queryFrameSlots[committedSlot].timestampUsed;
        const bool simulateQueryGpuError = ConsumeFault(mImpl->faultInject.simulateQueryGpuError);
        std::shared_ptr<QueryPublishQueue> queryPublishQueue = mImpl->queryPublishQueue;
        std::shared_ptr<TimestampCalibrator> tsCalibrator = mImpl->timestampCalibrator;
        id<MTLDevice> queryDevice = mImpl->device;
        auto committedQueriesHolder =
            std::make_shared<std::vector<IssuedQueryRecord>>(std::move(committedQueries));

        // 清理已完成的旧查询命令缓冲记录，并追踪当前带查询的命令缓冲以供销毁时排空
        if (!mImpl->submittedQueryCmds.empty())
        {
            mImpl->submittedQueryCmds.erase(
                std::remove_if(mImpl->submittedQueryCmds.begin(), mImpl->submittedQueryCmds.end(),
                    [](id<MTLCommandBuffer> cb) {
                        return cb == nil
                            || cb.status == MTLCommandBufferStatusCompleted
                            || cb.status == MTLCommandBufferStatusError;
                    }),
                mImpl->submittedQueryCmds.end());
        }
        if (committedQueriesHolder != nullptr && !committedQueriesHolder->empty())
        {
            mImpl->submittedQueryCmds.push_back(commitCmd);
        }
        mImpl->timestampFenceUpdatedInCmd = false;
        mImpl->timestampFencePendingForRender = false;

        // 成功提交后，无论是否已设备丢失或 GPU 报错，addCompletedHandler 都恰好归还一次槽、在途引用与票
        [commitCmd addCompletedHandler:^(id<MTLCommandBuffer> cb) {
            const bool realError = (cb.status == MTLCommandBufferStatusError);
            const bool hadError = realError || simulateCompletedError;
            NSError *err = cb.error;
            const NSInteger code = (err != nil) ? err.code : 0;

            // 先解析并取走本帧全部查询结果，再释放在途槽（保证复用清零前数据已安全带走）
            if (committedQueriesHolder != nullptr && !committedQueriesHolder->empty()
                && queryPublishQueue != nullptr)
            {
                const bool queryGpuFailed = realError || simulateQueryGpuError;

                // 时间戳批量 resolve 与时基校准
                NSData *resolvedTsData = nil;
                const MTLCounterResultTimestamp *resolvedTsArray = nullptr;
                uint32_t resolvedTsCount = 0;
                double nsPerGpuTick = 0.0;
                uint64_t anchorCpuNs = 0;
                uint64_t anchorGpuTick = 0;
                bool frameTsDisjoint = false;
                bool frameTsCalibrated = false;
                TimestampSyncSample afterCompleteTsSample {};

                if (hasCommittedTimestamp && !queryGpuFailed && frameTsBuffer != nil && frameTsUsed > 0)
                {
                    if (@available(macOS 10.15, iOS 14.0, *))
                    {
                        afterCompleteTsSample = SampleCpuGpuSyncPoint(queryDevice);
                        if (tsCalibrator != nullptr)
                        {
                            frameTsCalibrated = tsCalibrator->calibrateForFrame(
                                beforeSubmitTsSample, afterCompleteTsSample,
                                nsPerGpuTick, anchorCpuNs, anchorGpuTick, frameTsDisjoint);
                        }
                        else
                        {
                            frameTsDisjoint = true;
                        }

                        resolvedTsData = [frameTsBuffer resolveCounterRange:NSMakeRange(0, frameTsUsed)];
                        if (resolvedTsData != nil
                            && resolvedTsData.length >= static_cast<NSUInteger>(frameTsUsed) * sizeof(MTLCounterResultTimestamp))
                        {
                            resolvedTsArray = static_cast<const MTLCounterResultTimestamp *>(resolvedTsData.bytes);
                            resolvedTsCount = frameTsUsed;
                        }
                    }
                }

                const uint64_t *visWords = (frameVisBuffer != nil)
                    ? static_cast<const uint64_t *>([frameVisBuffer contents]) : nullptr;

                std::vector<CompletedQueryRecord> completedBatch;
                completedBatch.reserve(committedQueriesHolder->size());

                for (const IssuedQueryRecord &iq : *committedQueriesHolder)
                {
                    if (iq.query == nullptr)
                    {
                        continue;
                    }

                    CompletedQueryRecord outRec;
                    outRec.query = iq.query;
                    outRec.serial = iq.serial;
                    outRec.issueOrder = iq.issueOrder;
                    outRec.result = QueryResult{};
                    outRec.result.type = iq.type;

                    if (iq.failed || queryGpuFailed)
                    {
                        outRec.status = QueryStatus::kInvalid;
                        completedBatch.push_back(std::move(outRec));
                        continue;
                    }

                    if (iq.type == QueryType::kOcclusion || iq.type == QueryType::kBinaryOcclusion)
                    {
                        if (visWords == nullptr)
                        {
                            outRec.status = QueryStatus::kInvalid;
                            completedBatch.push_back(std::move(outRec));
                            continue;
                        }

                        bool rangeOk = true;
                        uint64_t accum = 0;
                        for (uint32_t sIdx : iq.visibilitySlots)
                        {
                            if (sIdx >= frameVisCapacity)
                            {
                                rangeOk = false;
                                break;
                            }
                            const uint64_t val = visWords[sIdx];
                            if (iq.type == QueryType::kBinaryOcclusion)
                            {
                                if (val != 0)
                                {
                                    accum = 1;
                                }
                            }
                            else
                            {
                                if (accum > std::numeric_limits<uint64_t>::max() - val)
                                {
                                    accum = std::numeric_limits<uint64_t>::max();
                                }
                                else
                                {
                                    accum += val;
                                }
                            }
                        }

                        if (!rangeOk)
                        {
                            outRec.status = QueryStatus::kInvalid;
                        }
                        else
                        {
                            outRec.result.samplesPassed = (iq.type == QueryType::kBinaryOcclusion)
                                ? ((accum != 0) ? 1ull : 0ull) : accum;
                            outRec.status = QueryStatus::kReady;
                        }
                    }
                    else if (iq.type == QueryType::kTimestamp)
                    {
                        if (iq.simulateDisjoint || frameTsDisjoint)
                        {
                            outRec.status = QueryStatus::kDisjoint;
                        }
                        else if (!iq.hasTimestampSlot || resolvedTsArray == nullptr
                            || iq.timestampSlot >= resolvedTsCount || !frameTsCalibrated)
                        {
                            outRec.status = QueryStatus::kInvalid;
                        }
                        else
                        {
                            const uint64_t rawTick = iq.simulateErrorValue
                                ? MTLCounterErrorValue : resolvedTsArray[iq.timestampSlot].timestamp;
                            if (rawTick == MTLCounterErrorValue || rawTick == 0)
                            {
                                outRec.status = QueryStatus::kInvalid;
                            }
                            else
                            {
                                uint64_t convertedNs = 0;
                                bool sampleDisjoint = false;
                                if (TimestampCalibrator::convertGpuTickToNs(
                                        rawTick, anchorCpuNs, anchorGpuTick, nsPerGpuTick,
                                        beforeSubmitTsSample.gpuTick, afterCompleteTsSample.gpuTick,
                                        convertedNs, sampleDisjoint))
                                {
                                    outRec.result.timestamp = convertedNs;
                                    outRec.status = QueryStatus::kReady;
                                }
                                else
                                {
                                    outRec.status = sampleDisjoint
                                        ? QueryStatus::kDisjoint : QueryStatus::kInvalid;
                                }
                            }
                        }
                    }
                    else
                    {
                        outRec.status = QueryStatus::kInvalid;
                    }

                    completedBatch.push_back(std::move(outRec));
                }

                queryPublishQueue->pushBatch(std::move(completedBatch));
                committedQueriesHolder->clear();
            }

            if (committedReadbacksHolder != nullptr)
            {
                for (const auto &rb : *committedReadbacksHolder)
                {
                    if (rb != nullptr)
                    {
                        if (realError)
                        {
                            rb->nativeErrorCode.store(static_cast<int64_t>(code), std::memory_order_release);
                            rb->gpuError.store(true, std::memory_order_release);
                        }
                        rb->completed.store(true, std::memory_order_release);
                    }
                }
                // 释放在途引用：若该请求已被 unmap 消费或废弃，stagingLease 在此处引用归零并安全归池
                committedReadbacksHolder->clear();
            }

            if (syncState != nullptr)
            {
                syncState->releaseSlotAndTicket(committedSlot, true, hadError);
            }

            if (!realError || guard == nullptr)
            {
                return;
            }

            const DeviceLostReason reason = MapCommandBufferErrorToDeviceLostReason(code);
            if (reason == DeviceLostReason::kNone)
            {
                return;
            }

            std::lock_guard<std::mutex> lock(guard->mutex);
            if (!guard->alive)
            {
                return;
            }

            self->reportCommandBufferErrorIfFatal((__bridge void *)cb, "MTLCommandBuffer::commit");
        }];

        // 帧槽与票的所有权已移交至 GPU 完成回调
        mImpl->frameActive = false;
        mImpl->frameTicketHeld = false;
        mImpl->activeFrameSlot = -1;
        mImpl->cmd = nil;
        for (const auto &win : mImpl->framePresentedWindows)
        {
            if (win != nullptr)
            {
                win->releaseDrawable();
                win->setFrameActiveHint(false);
            }
        }
        mImpl->framePresentedWindows.clear();
        if (mImpl->window != nullptr)
        {
            mImpl->window->releaseDrawable();
            mImpl->window->setFrameActiveHint(false);
        }

        [commitCmd commit];
        return T3D_OK;
    }

    TResult MetalContext::beginPass()
    {
        mImpl->diagnostics.beginPassCalls++;
        return ensureEncoder();
    }

    TResult MetalContext::endPass()
    {
        if (mImpl->encoder != nil)
        {
            endEncoder();
            return T3D_OK;
        }
        TResult flushRet = flushPendingClears();
        if (T3D_FAILED(flushRet))
        {
            abortCurrentFrame();
            return flushRet;
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIQueryPtr MetalContext::createQuery(QueryType type)
    {
        if (mImpl == nullptr || mImpl->device == nil)
        {
            return nullptr;
        }

        mImpl->diagnostics.queryCreateCalls++;

        if (!mCapabilities.checkQueryType(LOG_TAG_METALRENDERER, type))
        {
            mImpl->diagnostics.queryCreateRejectedCalls++;
            return nullptr;
        }

        if (ConsumeFault(mImpl->faultInject.failQueryCreation))
        {
            mImpl->diagnostics.queryCreateRejectedCalls++;
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "createQuery: fault-injected creation failure for %s query !",
                getQueryTypeName(type));
            return nullptr;
        }

        void *nativeObj = nullptr;
        if (type == QueryType::kOcclusion || type == QueryType::kBinaryOcclusion)
        {
            if (!mImpl->visibilityBuffersReady || mImpl->queryFrameSlots[0].visibilityBuffer == nil)
            {
                mImpl->diagnostics.queryCreateRejectedCalls++;
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "createQuery: visibilityResultBuffer is not available for %s query !",
                    getQueryTypeName(type));
                return nullptr;
            }
            nativeObj = (__bridge void *)mImpl->queryFrameSlots[0].visibilityBuffer;
        }
        else if (type == QueryType::kTimestamp)
        {
            if (mImpl->timestampPath == TimestampSamplingPath::kDisabled
                || mImpl->queryFrameSlots[0].timestampBuffer == nil)
            {
                mImpl->diagnostics.queryCreateRejectedCalls++;
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "createQuery: MTLCounterSampleBuffer is not available for Timestamp query !");
                return nullptr;
            }
            nativeObj = (__bridge void *)mImpl->queryFrameSlots[0].timestampBuffer;
        }
        else
        {
            mImpl->diagnostics.queryCreateRejectedCalls++;
            return nullptr;
        }

        return MetalQuery::create(type, (__bridge const void *)mImpl->device, nativeObj);
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::beginQuery(RHIQuery *query)
    {
        if (mImpl == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        drainCompletedQueriesNonBlocking();

        if (query == nullptr)
        {
            mImpl->diagnostics.queryRejectedCalls++;
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "beginQuery: query is null !");
            return T3D_ERR_INVALID_PARAM;
        }

        if (!mImpl->frameActive || mImpl->cmd == nil || mImpl->activeFrameSlot < 0
            || mImpl->activeFrameSlot >= static_cast<int32_t>(kMetalMaxFramesInFlight))
        {
            mImpl->diagnostics.queryRejectedCalls++;
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "beginQuery: must be called between beginRender and endRender !");
            return T3D_ERR_INVALID_PARAM;
        }

        MetalQuery *metalQuery = dynamic_cast<MetalQuery *>(query);
        if (metalQuery == nullptr
            || metalQuery->getDeviceTag() != (__bridge const void *)mImpl->device)
        {
            mImpl->diagnostics.queryRejectedCalls++;
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "beginQuery: query does not belong to this MetalContext !");
            return T3D_ERR_INVALID_PARAM;
        }

        const QueryType type = metalQuery->getQueryType();
        if (type == QueryType::kTimestamp)
        {
            mImpl->diagnostics.queryRejectedCalls++;
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "beginQuery: Timestamp query has no begin; call endQuery directly !");
            return T3D_ERR_INVALID_PARAM;
        }

        if (type != QueryType::kOcclusion && type != QueryType::kBinaryOcclusion)
        {
            mImpl->diagnostics.queryRejectedCalls++;
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "beginQuery: unsupported query type %s !", getQueryTypeName(type));
            return T3D_ERR_INVALID_PARAM;
        }

        if (!mCapabilities.supportsQuery(type))
        {
            mImpl->diagnostics.queryRejectedCalls++;
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "beginQuery: %s query is disabled by device capabilities !", getQueryTypeName(type));
            return T3D_ERR_INVALID_PARAM;
        }

        // Metal 同一时刻只允许一个活跃的遮挡查询，禁止嵌套或重复开启
        if (mImpl->activeOcclusion.query != nullptr)
        {
            mImpl->diagnostics.queryRejectedCalls++;
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "beginQuery: nested occlusion query is not allowed while another %s query is active !",
                getQueryTypeName(mImpl->activeOcclusion.type));
            return T3D_ERR_INVALID_PARAM;
        }

        // 预检帧槽资源与可用槽位（槽位耗尽在 markBegin 前直接报错，不覆盖在途槽）
        QueryFrameSlotResources &slotRes = mImpl->queryFrameSlots[mImpl->activeFrameSlot];
        if (slotRes.visibilityBuffer == nil)
        {
            mImpl->diagnostics.queryRejectedCalls++;
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "beginQuery: visibilityResultBuffer is null for frame slot %d !", mImpl->activeFrameSlot);
            return T3D_ERR_METAL_BUFFER;
        }

        const uint32_t limit = mImpl->effectiveVisibilitySlotLimit(slotRes.visibilityCapacity);
        if (slotRes.visibilityUsed >= limit)
        {
            mImpl->diagnostics.queryRejectedCalls++;
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "beginQuery: visibilityResultBuffer slots exhausted (%u/%u) !",
                slotRes.visibilityUsed, limit);
            return T3D_ERR_OUT_OF_BOUND;
        }

        if (!metalQuery->markBegin(LOG_TAG_METALRENDERER))
        {
            mImpl->diagnostics.queryRejectedCalls++;
            return T3D_ERR_INVALID_PARAM;
        }

        const uint32_t slotIdx = slotRes.visibilityUsed++;
        metalQuery->setNativeObject((__bridge void *)slotRes.visibilityBuffer);

        mImpl->activeOcclusion.reset();
        mImpl->activeOcclusion.query = metalQuery;
        mImpl->activeOcclusion.type = type;
        mImpl->activeOcclusion.slotIndices.push_back(slotIdx);

        if (mImpl->encoder != nil)
        {
            const MTLVisibilityResultMode mode = (type == QueryType::kBinaryOcclusion)
                ? MTLVisibilityResultModeBoolean : MTLVisibilityResultModeCounting;
            mImpl->activeOcclusion.initialSlotUnused = false;
            [mImpl->encoder setVisibilityResultMode:mode
                                             offset:static_cast<NSUInteger>(slotIdx) * sizeof(uint64_t)];
        }
        else
        {
            // encoder 尚未创建：保留预分配的初始槽位，等 ensureEncoder()/applyEncoderState() 启用，
            // 若期间零 Draw，清零后的初始槽自然输出 0
            mImpl->activeOcclusion.initialSlotUnused = true;
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::endQuery(RHIQuery *query)
    {
        if (mImpl == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        drainCompletedQueriesNonBlocking();

        if (query == nullptr)
        {
            mImpl->diagnostics.queryRejectedCalls++;
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "endQuery: query is null !");
            return T3D_ERR_INVALID_PARAM;
        }

        if (!mImpl->frameActive || mImpl->cmd == nil || mImpl->activeFrameSlot < 0
            || mImpl->activeFrameSlot >= static_cast<int32_t>(kMetalMaxFramesInFlight))
        {
            mImpl->diagnostics.queryRejectedCalls++;
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "endQuery: must be called between beginRender and endRender !");
            return T3D_ERR_INVALID_PARAM;
        }

        MetalQuery *metalQuery = dynamic_cast<MetalQuery *>(query);
        if (metalQuery == nullptr
            || metalQuery->getDeviceTag() != (__bridge const void *)mImpl->device)
        {
            mImpl->diagnostics.queryRejectedCalls++;
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "endQuery: query does not belong to this MetalContext !");
            return T3D_ERR_INVALID_PARAM;
        }

        const QueryType type = metalQuery->getQueryType();
        QueryFrameSlotResources &slotRes = mImpl->queryFrameSlots[mImpl->activeFrameSlot];

        if (type == QueryType::kOcclusion || type == QueryType::kBinaryOcclusion)
        {
            if (mImpl->activeOcclusion.query.get() != metalQuery || !metalQuery->isActive())
            {
                mImpl->diagnostics.queryRejectedCalls++;
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "endQuery: %s query does not match currently active occlusion query !",
                    getQueryTypeName(type));
                return T3D_ERR_INVALID_PARAM;
            }

            uint32_t serial = 0;
            if (!metalQuery->markEnd(LOG_TAG_METALRENDERER, serial))
            {
                mImpl->diagnostics.queryRejectedCalls++;
                return T3D_ERR_INVALID_PARAM;
            }

            if (mImpl->encoder != nil)
            {
                [mImpl->encoder setVisibilityResultMode:MTLVisibilityResultModeDisabled offset:0];
            }

            IssuedQueryRecord rec;
            rec.query = mImpl->activeOcclusion.query;
            rec.type = type;
            rec.serial = serial;
            rec.issueOrder = ++mImpl->nextQueryIssueOrder;
            rec.failed = mImpl->activeOcclusion.failed;
            rec.visibilitySlots = std::move(mImpl->activeOcclusion.slotIndices);

            mImpl->currentFrameQueries.push_back(std::move(rec));
            mImpl->activeOcclusion.reset();

            if (type == QueryType::kOcclusion)
            {
                mImpl->diagnostics.queryOcclusionIssues++;
            }
            else
            {
                mImpl->diagnostics.queryBinaryOcclusionIssues++;
            }
            return T3D_OK;
        }

        if (type == QueryType::kTimestamp)
        {
            if (!mCapabilities.supportsTimestampQuery
                || mImpl->timestampPath == TimestampSamplingPath::kDisabled
                || slotRes.timestampBuffer == nil)
            {
                mImpl->diagnostics.queryRejectedCalls++;
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "endQuery: Timestamp query is not supported on this device !");
                return T3D_ERR_NOT_IMPLEMENT;
            }

            // 预检时间戳采样槽（耗尽在 markEnd 前报错，不推进序号、不覆盖在途槽）
            const uint32_t limit = mImpl->effectiveTimestampSlotLimit(slotRes.timestampCapacity);
            if (slotRes.timestampUsed >= limit)
            {
                mImpl->diagnostics.queryRejectedCalls++;
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "endQuery: MTLCounterSampleBuffer slots exhausted (%u/%u) !",
                    slotRes.timestampUsed, limit);
                return T3D_ERR_OUT_OF_BOUND;
            }

            // 结束命令前先 markEnd 分配本次序号；若后续编码失败则立即将该序号发布 kInvalid
            uint32_t serial = 0;
            if (!metalQuery->markEnd(LOG_TAG_METALRENDERER, serial))
            {
                mImpl->diagnostics.queryRejectedCalls++;
                return T3D_ERR_INVALID_PARAM;
            }

            const uint64_t issueOrder = ++mImpl->nextQueryIssueOrder;
            const uint32_t slotIdx = slotRes.timestampUsed++;
            metalQuery->setNativeObject((__bridge void *)slotRes.timestampBuffer);

            bool encodeOk = false;
            const bool injectEncodeFail = ConsumeFault(mImpl->faultInject.failTimestampSampleEncoder);

            if (!injectEncodeFail)
            {
                if (@available(macOS 11.0, iOS 14.0, *))
                {
                    if (mImpl->timestampPath == TimestampSamplingPath::kDrawOrBlitBoundary)
                    {
                        if (mImpl->encoder != nil)
                        {
                            [mImpl->encoder sampleCountersInBuffer:slotRes.timestampBuffer
                                                     atSampleIndex:slotIdx
                                                       withBarrier:YES];
                            encodeOk = true;
                        }
                        else
                        {
                            if (mImpl->hasAnyPendingClear())
                            {
                                TResult clrRet = flushPendingClears();
                                if (T3D_SUCCEEDED(clrRet))
                                {
                                    endEncoder();
                                }
                            }
                            id<MTLBlitCommandEncoder> blit = [mImpl->cmd blitCommandEncoder];
                            if (blit != nil)
                            {
                                [blit sampleCountersInBuffer:slotRes.timestampBuffer
                                               atSampleIndex:slotIdx
                                                 withBarrier:YES];
                                [blit endEncoding];
                                encodeOk = true;
                            }
                        }
                    }
                    else if (mImpl->timestampPath == TimestampSamplingPath::kStageBoundary)
                    {
                        // StageBoundary 路径：切分当前 RenderPass（全部附件已配置 Store 保留内容），
                        // 通过 MTLFence 与 MTLBlitPassDescriptor::sampleBufferAttachments 保证在精确位置采集真实 GPU 时间戳
                        bool preClearOk = true;
                        if (mImpl->encoder == nil && mImpl->hasAnyPendingClear())
                        {
                            TResult clrRet = flushPendingClears();
                            if (T3D_FAILED(clrRet))
                            {
                                preClearOk = false;
                            }
                        }

                        if (preClearOk)
                        {
                            if (mImpl->encoder != nil)
                            {
                                // endEncoder 会自动在当前 RenderEncoder 末尾 updateFence:afterStages:Fragment
                                endEncoder();
                            }

                            MTLBlitPassDescriptor *blitDesc = [MTLBlitPassDescriptor blitPassDescriptor];
                            blitDesc.sampleBufferAttachments[0].sampleBuffer = slotRes.timestampBuffer;
                            blitDesc.sampleBufferAttachments[0].startOfEncoderSampleIndex = MTLCounterDontSample;
                            blitDesc.sampleBufferAttachments[0].endOfEncoderSampleIndex = slotIdx;

                            id<MTLBlitCommandEncoder> blit = [mImpl->cmd blitCommandEncoderWithDescriptor:blitDesc];
                            if (blit != nil && mImpl->timestampDummySrc != nil && mImpl->timestampDummyDst != nil)
                            {
                                if (mImpl->timestampFenceUpdatedInCmd && mImpl->timestampFence != nil)
                                {
                                    [blit waitForFence:mImpl->timestampFence];
                                }
                                [blit copyFromBuffer:mImpl->timestampDummySrc
                                        sourceOffset:0
                                            toBuffer:mImpl->timestampDummyDst
                                   destinationOffset:0
                                                size:16];
                                if (mImpl->timestampFence != nil)
                                {
                                    [blit updateFence:mImpl->timestampFence];
                                    mImpl->timestampFenceUpdatedInCmd = true;
                                    mImpl->timestampFencePendingForRender = true;
                                }
                                [blit endEncoding];
                                encodeOk = true;
                            }
                            else if (blit != nil)
                            {
                                [blit endEncoding];
                            }
                        }
                    }
                }
            }

            if (!encodeOk)
            {
                mImpl->diagnostics.queryRejectedCalls++;
                CompletedQueryRecord failRec;
                failRec.query = metalQuery;
                failRec.serial = serial;
                failRec.issueOrder = issueOrder;
                failRec.status = QueryStatus::kInvalid;
                failRec.result = QueryResult{};
                failRec.result.type = QueryType::kTimestamp;
                if (mImpl->queryPublishQueue != nullptr)
                {
                    mImpl->queryPublishQueue->pushOne(std::move(failRec));
                }
                drainCompletedQueriesNonBlocking();
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "endQuery: failed to encode GPU timestamp sample at slot %u; serial %u published kInvalid !",
                    slotIdx, serial);
                return T3D_ERR_METAL_DEVICE;
            }

            IssuedQueryRecord rec;
            rec.query = metalQuery;
            rec.type = QueryType::kTimestamp;
            rec.serial = serial;
            rec.issueOrder = issueOrder;
            rec.failed = false;
            rec.timestampSlot = slotIdx;
            rec.hasTimestampSlot = true;
            rec.simulateErrorValue = ConsumeFault(mImpl->faultInject.simulateTimestampErrorValue);
            rec.simulateDisjoint = ConsumeFault(mImpl->faultInject.simulateTimestampDisjoint);

            mImpl->currentFrameQueries.push_back(std::move(rec));
            mImpl->diagnostics.queryTimestampIssues++;
            return T3D_OK;
        }

        mImpl->diagnostics.queryRejectedCalls++;
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
            "endQuery: unsupported query type %s !", getQueryTypeName(type));
        return T3D_ERR_INVALID_PARAM;
    }

    //--------------------------------------------------------------------------

    QueryStatus MetalContext::resolveQuery(RHIQuery *query, QueryResult &result)
    {
        if (mImpl != nullptr)
        {
            mImpl->diagnostics.queryResolveCalls++;
            // 纯非阻塞派发已完成的 GPU 查询记录，不提交命令也不等待 GPU
            drainCompletedQueriesNonBlocking();
        }
        return RHIContext::resolveQuery(query, result);
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::beginDebugGroup(const String &name)
    {
        if (mImpl->cmd == nil)
        {
            return T3D_OK;
        }

        NSString *label = [NSString stringWithUTF8String:name.c_str()];
        Impl::DebugGroupEntry entry;
        if (mImpl->encoder != nil)
        {
            [mImpl->encoder pushDebugGroup:label];
            entry.onEncoder = true;
            entry.encoderGen = mImpl->encoderGen;
        }
        else
        {
            [mImpl->cmd pushDebugGroup:label];
        }
        mImpl->debugGroups.push_back(entry);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::endDebugGroup()
    {
        if (mImpl->cmd == nil)
        {
            return T3D_OK;
        }

        if (mImpl->debugGroups.empty())
        {
            T3D_LOG_WARNING(LOG_TAG_METALRENDERER, "endDebugGroup without matching beginDebugGroup !");
            return T3D_OK;
        }

        const Impl::DebugGroupEntry entry = mImpl->debugGroups.back();
        mImpl->debugGroups.pop_back();
        if (entry.onEncoder)
        {
            // 编码器已经结束的话，分组在 endEncoder 里弹过了
            if (mImpl->encoder != nil && entry.encoderGen == mImpl->encoderGen)
            {
                [mImpl->encoder popDebugGroup];
            }
        }
        else if (mImpl->encoder != nil)
        {
            // 编码器打开时不能操作命令缓冲的分组
            mImpl->deferredCmdPops++;
        }
        else
        {
            [mImpl->cmd popDebugGroup];
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setDebugMarker(const String &name)
    {
        // signpost 只有编码器上有，编码器之外的标记丢掉
        if (mImpl->encoder != nil)
        {
            [mImpl->encoder insertDebugSignpost:[NSString stringWithUTF8String:name.c_str()]];
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setDebugName(RenderResource *resource)
    {
        if (resource == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        RHIResourcePtr rhiResource = resource->getRHIResource();
        if (rhiResource == nullptr || resource->getDebugName().empty())
        {
            return T3D_OK;
        }

        NSString *label = [NSString stringWithUTF8String:resource->getDebugName().c_str()];
        void *native = rhiResource->getNativeObject();

        switch (rhiResource->getResourceType())
        {
        case RHIResource::ResourceType::kVertexBuffer:
        case RHIResource::ResourceType::kIndexBuffer:
        case RHIResource::ResourceType::kConstantBuffer:
        case RHIResource::ResourceType::kStructuredBuffer:
            if (native != nullptr)
            {
                ((__bridge id<MTLBuffer>)native).label = label;
            }
            if (rhiResource->getResourceType() == RHIResource::ResourceType::kStructuredBuffer)
            {
                void *counter = static_cast<MetalStructuredBuffer *>(rhiResource.get())->getCounterNative();
                if (counter != nullptr)
                {
                    ((__bridge id<MTLBuffer>)counter).label = [label stringByAppendingString:@" Counter"];
                }
            }
            break;
        case RHIResource::ResourceType::kPixelBuffer1D:
        case RHIResource::ResourceType::kPixelBuffer3D:
        case RHIResource::ResourceType::kPixelBufferCubemap:
            if (native != nullptr)
            {
                ((__bridge id<MTLTexture>)native).label = label;
            }
            break;
        case RHIResource::ResourceType::kPixelBuffer2D:
            {
                if (native != nullptr)
                {
                    ((__bridge id<MTLTexture>)native).label = label;
                }
                void *resolve = static_cast<MetalPixelBuffer2D *>(rhiResource.get())->getResolveNative();
                if (resolve != nullptr)
                {
                    ((__bridge id<MTLTexture>)resolve).label = [label stringByAppendingString:@" Resolve"];
                }
            }
            break;
        default:
            break;
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    T3D_METALRENDERER_API MetalDiagnostics getMetalDiagnostics(RHIContext *ctx)
    {
        MetalContext *metalCtx = dynamic_cast<MetalContext *>(ctx);
        if (metalCtx == nullptr || metalCtx->mImpl == nullptr)
        {
            return MetalDiagnostics{};
        }
        MetalDiagnostics diag = metalCtx->mImpl->diagnostics;
        diag.psoCacheSize = metalCtx->mImpl->psoCache.size();
        if (metalCtx->mImpl->frameSync != nullptr)
        {
            std::lock_guard<std::mutex> lock(metalCtx->mImpl->frameSync->mutex);
            diag.frameTicketAcquires = metalCtx->mImpl->frameSync->totalAcquires;
            diag.frameTicketReleases = metalCtx->mImpl->frameSync->totalReleases;
            diag.completedCallbacks = metalCtx->mImpl->frameSync->completedCallbacks;
            diag.completedErrorCallbacks = metalCtx->mImpl->frameSync->completedErrorCallbacks;
            diag.availableFrameSlots = metalCtx->mImpl->frameSync->availableSlotCount;
        }
        if (metalCtx->mImpl->readbackStagingPool != nullptr)
        {
            diag.readbackStagingPoolBytes = metalCtx->mImpl->readbackStagingPool->getPooledBytes();
        }
        diag.timestampSupportsStageBoundary = metalCtx->mImpl->timestampSupportsStageBoundary;
        diag.timestampSupportsDrawBoundary = metalCtx->mImpl->timestampSupportsDrawBoundary;
        diag.timestampSupportsBlitBoundary = metalCtx->mImpl->timestampSupportsBlitBoundary;
        diag.timestampSupportsDispatchBoundary = metalCtx->mImpl->timestampSupportsDispatchBoundary;
        diag.timestampActivePath = static_cast<uint32_t>(metalCtx->mImpl->timestampPath);
        if (metalCtx->mImpl->timestampCalibrator != nullptr)
        {
            diag.timestampGpuFreqMHz = metalCtx->mImpl->timestampCalibrator->getGpuFreqMHz();
        }
        return diag;
    }

    T3D_METALRENDERER_API void resetMetalDiagnostics(RHIContext *ctx)
    {
        MetalContext *metalCtx = dynamic_cast<MetalContext *>(ctx);
        if (metalCtx == nullptr || metalCtx->mImpl == nullptr)
        {
            return;
        }
        metalCtx->mImpl->diagnostics = MetalDiagnostics{};
        metalCtx->mImpl->diagnostics.psoCacheSize = metalCtx->mImpl->psoCache.size();
    }

    T3D_METALRENDERER_API void *getMetalCommandQueue(RHIContext *ctx)
    {
        MetalContext *metalCtx = dynamic_cast<MetalContext *>(ctx);
        if (metalCtx == nullptr || metalCtx->mImpl == nullptr)
        {
            return nullptr;
        }
        return (__bridge void *)metalCtx->mImpl->queue;
    }

    T3D_METALRENDERER_API void setMetalFaultInjection(RHIContext *ctx, const MetalFaultInjectionConfig &config)
    {
        MetalContext *metalCtx = dynamic_cast<MetalContext *>(ctx);
        if (metalCtx == nullptr || metalCtx->mImpl == nullptr)
        {
            return;
        }
        metalCtx->mImpl->faultInject = config;
    }

    T3D_METALRENDERER_API void setMetalPrePresentCallback(RHIContext *ctx, MetalPrePresentCallback callback, void *userData)
    {
        MetalContext *metalCtx = dynamic_cast<MetalContext *>(ctx);
        if (metalCtx == nullptr || metalCtx->mImpl == nullptr)
        {
            return;
        }
        metalCtx->mImpl->prePresentCallback = callback;
        metalCtx->mImpl->prePresentUserData = userData;
    }

    T3D_METALRENDERER_API TResult waitForMetalFramesIdle(RHIContext *ctx, uint32_t timeoutMs)
    {
        MetalContext *metalCtx = dynamic_cast<MetalContext *>(ctx);
        if (metalCtx == nullptr || metalCtx->mImpl == nullptr || metalCtx->mImpl->frameSync == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }
        auto sync = metalCtx->mImpl->frameSync;
        std::unique_lock<std::mutex> lock(sync->mutex);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        const bool ok = sync->idleCV.wait_until(lock, deadline, [&sync]() {
            return sync->availableSlotCount == kMetalMaxFramesInFlight
                && sync->totalReleases == sync->totalAcquires;
        });
        return ok ? T3D_OK : T3D_ERR_FAIL;
    }

    //--------------------------------------------------------------------------

    T3D_METALRENDERER_API TResult replaceMetalBufferWithPrivateForTest(RHIContext *ctx, RenderBuffer *buffer, size_t size)
    {
        MetalContext *metalCtx = dynamic_cast<MetalContext *>(ctx);
        if (metalCtx == nullptr || metalCtx->mImpl == nullptr || metalCtx->mImpl->device == nil
            || buffer == nullptr || buffer->getRHIResource() == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }
        MetalBufferVersionState *verState = GetLinearBufferVersionState(buffer->getRHIResource());
        if (verState == nullptr || size == 0)
        {
            return T3D_ERR_INVALID_PARAM;
        }
        size_t allocSize = size;
#if TARGET_OS_OSX
        if (!AlignUpSize(size, 4u, allocSize))
        {
            return T3D_ERR_INVALID_PARAM;
        }
#endif
        id<MTLBuffer> privBuf = [metalCtx->mImpl->device newBufferWithLength:allocSize
            options:MTLResourceStorageModePrivate];
        if (privBuf == nil)
        {
            return T3D_ERR_METAL_BUFFER;
        }
        privBuf.label = @"MetalProbe_PrivateBuffer";
        verState->switchVersion((__bridge void *)privBuf, 0, nullptr, nullptr);
        verState->setLogicalSize(size);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    T3D_METALRENDERER_API void reprobeMetalQueryCapabilitiesForTest(RHIContext *ctx)
    {
        MetalContext *metalCtx = dynamic_cast<MetalContext *>(ctx);
        if (metalCtx == nullptr || metalCtx->mImpl == nullptr)
        {
            return;
        }
        metalCtx->fillCapabilities();
    }

    //--------------------------------------------------------------------------
}
