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

#ifndef __T3D_FPS_COUNTER_H__
#define __T3D_FPS_COUNTER_H__


#include "T3DPrerequisites.h"


namespace Tiny3D
{
    /**
     * \brief FPS 统计数据快照
     */
    struct T3D_ENGINE_API FPSStats
    {
        double   currentFPS {0.0};   ///< 当前采样窗口 FPS
        double   averageFPS {0.0};   ///< 运行期间平均 FPS
        double   maxFPS {0.0};       ///< 最高采样 FPS
        double   minFPS {0.0};       ///< 最低采样 FPS
        uint64_t frameCount {0};     ///< 累计统计帧数
        uint64_t sampleCount {0};    ///< 已完成的采样窗口次数
    };

    /**
     * \brief 帧率（FPS）统计器，基于高精度微秒时钟按固定采样窗口统计实时、平均、最高与最低 FPS
     */
    class T3D_ENGINE_API FPSCounter
    {
    public:
        /// 默认采样窗口时长（微秒）：0.5 秒
        static constexpr int64_t kDefaultSampleIntervalUs = 500000;

        /**
         * \brief 构造 FPS 统计器
         * \param [in] sampleIntervalUs : 采样窗口时长（微秒），不大于 0 时回退为默认值 500000us
         */
        explicit FPSCounter(int64_t sampleIntervalUs = kDefaultSampleIntervalUs);

        /**
         * \brief 设置采样窗口时长（微秒）
         * \param [in] sampleIntervalUs : 采样窗口时长（微秒），不大于 0 时忽略
         */
        void setSampleIntervalUs(int64_t sampleIntervalUs);

        /// 获取当前配置的采样窗口时长（微秒）
        int64_t getSampleIntervalUs() const { return mSampleIntervalUs; }

        /**
         * \brief 在帧开始时锚定或恢复计时起点
         * \note 首次调用时初始化起始时间戳；若之前调用过 notifyResume()，则重置当前采样窗口起点与上一帧时间，避免后台挂起耗时污染 FPS
         */
        void beginFrame();

        /**
         * \brief 在帧结束时推进一次帧计数与 FPS 计算
         */
        void tick();

        /**
         * \brief 通知应用从后台切回前台，下一帧 beginFrame() 将跳过挂起间隙时间
         */
        void notifyResume();

        /**
         * \brief 重置所有 FPS 统计数据与计时状态
         */
        void reset();

        /// 获取完整 FPS 统计快照
        const FPSStats &getStats() const { return mStats; }

        /// 获取当前采样窗口 FPS
        double getCurrentFPS() const { return mStats.currentFPS; }

        /// 获取运行期间平均 FPS
        double getAverageFPS() const { return mStats.averageFPS; }

        /// 获取最高采样 FPS
        double getMaxFPS() const { return mStats.maxFPS; }

        /// 获取最低采样 FPS
        double getMinFPS() const { return mStats.minFPS; }

    private:
        FPSStats mStats {};
        int64_t  mSampleIntervalUs {kDefaultSampleIntervalUs};
        int64_t  mWindowStartUs {0};
        int64_t  mLastTickUs {0};
        int64_t  mTotalActiveUs {0};
        uint64_t mWindowFrames {0};
        bool     mStarted {false};
        bool     mResumed {false};
    };
}


#endif  /*__T3D_FPS_COUNTER_H__*/
