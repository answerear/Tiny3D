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

#ifndef __T3D_PERFORMANCE_H__
#define __T3D_PERFORMANCE_H__


#include "T3DPrerequisites.h"


//-----------------------------------------------------------------------------
// 性能检测开关宏
// 注释掉下面这行即可在 release 下关闭所有性能检测功能，避免额外损耗
//-----------------------------------------------------------------------------
#define T3D_ENABLE_PERFORMANCE


namespace Tiny3D
{
    /**
     * \brief 按名称累计代码段耗时的静态采样工具，时间戳来自 DateTime::currentMicroSeconds()
     */
    class T3D_ENGINE_API Performance
    {
    public:
        /**
         * \brief 记录该名称的起始微秒时间；表中无此名称时插入默认条目
         * \param [in] name : 采样名称，作为 mSamples 的键；本函数不检查空指针
         * \note 只更新 startTime。同名再次调用会覆盖起始时间，lastDuration、totalDuration 与 count 保持原值
         */
        static void beginSample(const char *name);

        /**
         * \brief 名称已在采样表中时，用当前微秒时间减去 startTime，写入最近耗时并累加总耗时与次数
         * \param [in] name : 采样名称，作为查找键；本函数不检查空指针
         * \note 名称不在 mSamples 中时直接返回，不插入条目。条目已存在时，每次调用都按当前 startTime 再统计一次
         */
        static void endSample(const char *name);

        /**
         * \brief 读取指定名称最近一次 endSample 写入的耗时
         * \param [in] name : 采样名称，作为查找键；本函数不检查空指针
         * \return 找到条目时返回 lastDuration（微秒）；名称不在表中时返回 0
         * \note 仅调用过 beginSample、尚未 endSample 时，lastDuration 仍为 0
         */
        static int64_t getLastSampleMicroseconds(const char *name);

        /**
         * \brief 读取指定名称已累加的总耗时
         * \param [in] name : 采样名称，作为查找键；本函数不检查空指针
         * \return 找到条目时返回 totalDuration（微秒）；名称不在表中时返回 0
         */
        static int64_t getTotalSampleMicroseconds(const char *name);

        /**
         * \brief 读取指定名称上 endSample 已完成的次数
         * \param [in] name : 采样名称，作为查找键；本函数不检查空指针
         * \return 找到条目时返回 count；名称不在表中时返回 0
         */
        static uint32_t getSampleCount(const char *name);

        /**
         * \brief 通过 T3D_LOG_INFO（标签 Performance）输出全部采样的次数、最近耗时、总耗时与平均耗时
         * \note 平均值为 totalDuration / count 的整数商；count 为 0 时平均值为 0。采样表为空时仍输出首尾分隔行
         */
        static void logAllSamples();

        /**
         * \brief 清空静态采样表 mSamples
         */
        static void reset();

    private:
        /**
         * \brief 单个采样名称的起始时间与累计统计
         */
        struct SampleData
        {
            int64_t     startTime {0};      ///< beginSample 写入的起始时间（微秒）
            int64_t     lastDuration {0};   ///< 最近一次 endSample 得到的耗时（微秒）
            int64_t     totalDuration {0};  ///< endSample 累加的总耗时（微秒）
            uint32_t    count {0};          ///< endSample 完成的次数
        };

        /// 采样名称到 SampleData 的静态表；beginSample 按名插入，reset 时清空
        static TMap<String, SampleData> mSamples;
    };
}


//-----------------------------------------------------------------------------
// 便捷宏：T3D_ENABLE_PERFORMANCE 打开时展开为实际调用，关闭时展开为空
//-----------------------------------------------------------------------------
#ifdef T3D_ENABLE_PERFORMANCE
    #define T3D_PERF_BEGIN(name)            Tiny3D::Performance::beginSample(name)
    #define T3D_PERF_END(name)              Tiny3D::Performance::endSample(name)
    #define T3D_PERF_LOG()                  Tiny3D::Performance::logAllSamples()
    #define T3D_PERF_RESET()                Tiny3D::Performance::reset()
    #define T3D_PERF_GET_LAST_US(name)      Tiny3D::Performance::getLastSampleMicroseconds(name)
    #define T3D_PERF_GET_TOTAL_US(name)     Tiny3D::Performance::getTotalSampleMicroseconds(name)
    #define T3D_PERF_GET_COUNT(name)        Tiny3D::Performance::getSampleCount(name)
#else
    #define T3D_PERF_BEGIN(name)            ((void)0)
    #define T3D_PERF_END(name)              ((void)0)
    #define T3D_PERF_LOG()                  ((void)0)
    #define T3D_PERF_RESET()                ((void)0)
    #define T3D_PERF_GET_LAST_US(name)      (0)
    #define T3D_PERF_GET_TOTAL_US(name)     (0)
    #define T3D_PERF_GET_COUNT(name)        (0)
#endif


#endif  /*__T3D_PERFORMANCE_H__*/
