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

#ifndef __T3D_GPU_PROFILER_H__
#define __T3D_GPU_PROFILER_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"


namespace Tiny3D
{
    /**
     * \brief 基于 RHI 时间戳查询的 GPU 分段耗时统计器
     * \remarks getTimings、getFrameTime 与 getResolvedFrameIndex 返回最近一次 tryResolve 成功帧的结果，而非当前录制帧。
     *          毫秒耗时按时间戳差值除以 1000000.0 计算，end <= begin 时记为 0.0。
     *          内部使用 kFrameLatency 个帧槽轮转缓冲，回收时按帧号从旧到新解析并在遇到未就绪帧时停止
     */
    class T3D_ENGINE_API GPUProfiler : public Object
    {
    public:
        /**
         * \brief 单帧内同名同深度计时段合并后的统计结果
         */
        struct Timing
        {
            String      name {};            ///< 计时段名称
            uint32_t    depth {0};          ///< 调用 beginScope 时的嵌套栈深度，0 表示最外层
            uint32_t    callCount {0};      ///< 同一帧内名称与深度均相同的段合并次数
            double      milliseconds {0.0}; ///< 合并后各段的 GPU 耗时总和（毫秒）
        };

        /// 一帧内各计时段统计结果列表
        using Timings = TArray<Timing>;

        /// 在途轮转帧槽数量；若某槽仍处于 pending 状态却被新帧复用覆盖，则计入丢弃帧数
        static constexpr uint32_t kFrameLatency = 5;

        /// 单帧允许记录时间戳的最大段数；超出后 beginScope 仅压入溢出占位而不创建查询
        static constexpr uint32_t kMaxScopesPerFrame = 64;

        /**
         * \brief 创建 GPUProfiler 实例
         * \return 新建 GPUProfiler 对象的智能指针
         */
        static GPUProfilerPtr create();

        /// 析构函数
        ~GPUProfiler() override;

        /**
         * \brief 开始新一帧的 GPU 计时，并按帧序号从旧到新回收已完成的在途帧结果
         * \param [in] ctx : RHI 上下文；为 nullptr 时直接返回
         * \remarks 首次调用会检测 RHI 能力 supportsTimestampQuery，不支持时输出警告日志并将 mSupported 置为 false。
         *          若上一帧尚未结束会先调用 endFrame；若当前轮转槽仍处于 pending 状态会丢弃该槽并递增丢弃计数；
         *          若帧首或帧尾时间戳查询创建失败同样将 mSupported 置为 false 并返回
         */
        void beginFrame(RHIContext *ctx);

        /**
         * \brief 自动闭合栈中尚未调用 endScope 的计时段，记录帧尾时间戳并将当前帧槽标记为待解析
         * \param [in] ctx : RHI 上下文；当前不在帧内或 ctx 为 nullptr 时直接返回
         */
        void endFrame(RHIContext *ctx);

        /**
         * \brief 开始一段可嵌套的 GPU 计时，嵌套深度取当前段栈长度
         * \param [in] ctx : RHI 上下文；当前不在帧内或 ctx 为 nullptr 时直接返回
         * \param [in] name : 计时段名称；帧解析时同名称且同深度的段会累加次数与耗时
         * \remarks 当已用段数达到 kMaxScopesPerFrame 或起止时间戳查询创建失败时，仅向栈中压入溢出占位而不创建或提交查询
         */
        void beginScope(RHIContext *ctx, const String &name);

        /**
         * \brief 结束栈顶计时段并记录结束时间戳
         * \param [in] ctx : RHI 上下文；当前不在帧内、ctx 为 nullptr 或段栈为空时直接返回
         * \remarks 若栈顶为溢出占位条目，则仅弹出栈顶而不写入结束时间戳
         */
        void endScope(RHIContext *ctx);

        /// 返回当前是否支持并启用时间戳查询（初始为 true，首帧检测不支持或查询创建失败时会置为 false）
        bool isSupported() const { return mSupported; }

        /// 返回最近一次解析成功的帧分段耗时列表，按各段首次出现顺序排列
        const Timings &getTimings() const { return mTimings; }

        /// 返回最近一次解析成功的整帧 GPU 耗时（毫秒）
        double getFrameTime() const { return mFrameTime; }

        /// 返回最近一次解析成功的帧序号；尚未成功解析任何帧时返回 0
        uint64_t getResolvedFrameIndex() const { return mResolvedFrameIndex; }

        /// 返回因查询失败或帧槽未及解析即被覆写而丢弃的累计帧数
        uint64_t getDroppedFrameCount() const { return mDroppedFrames; }

    protected:
        /// 默认构造函数
        GPUProfiler() = default;

        /**
         * \brief 单段未合并的 GPU 计时作用域记录
         */
        struct Scope
        {
            String      name {};
            uint32_t    depth {0};
            RHIQueryPtr begin {nullptr};
            RHIQueryPtr end {nullptr};
            bool        closed {false};
        };

        /**
         * \brief 轮转帧槽，保存单帧内的计时作用域数组及帧首尾时间戳查询
         */
        struct Frame
        {
            TArray<Scope>   scopes {};
            size_t          used {0};
            RHIQueryPtr     frameBegin {nullptr};
            RHIQueryPtr     frameEnd {nullptr};
            uint64_t        frameIndex {0};
            bool            pending {false};
        };

        /**
         * \brief tryResolve 对单帧时间戳查询结果的归类状态
         */
        enum class FrameState : uint32_t
        {
            kReady,     ///< 帧首尾及所有已闭合作用域的查询均已就绪（QueryStatus::kReady）
            kPending,   ///< 存在尚未完成的查询（QueryStatus::kPending）
            kFailed,    ///< 存在失败或异常状态的查询（其它 QueryStatus）
        };

        /**
         * \brief 尝试解析指定帧槽的帧首尾及所有已闭合计时段时间戳；全部就绪时更新 mTimings、mFrameTime 与 mResolvedFrameIndex
         * \param [in] ctx : RHI 上下文
         * \param [in] frame : 待解析的帧槽；未闭合的作用域会被跳过
         * \return 全部查询就绪返回 kReady；任一查询未完成返回 kPending；出现非就绪/非等待状态返回 kFailed
         */
        FrameState tryResolve(RHIContext *ctx, Frame &frame);

        /**
         * \brief 为帧槽按需创建帧首与帧尾时间戳查询对象
         * \param [in] ctx : 用于调用 createQuery 的 RHI 上下文
         * \param [in,out] frame : 目标帧槽；当 frameBegin 或 frameEnd 为 nullptr 时创建对应查询
         * \return frameBegin 与 frameEnd 均非空时返回 true，否则返回 false
         */
        bool ensureQueries(RHIContext *ctx, Frame &frame);

        Frame       mFrames[kFrameLatency] {};
        uint32_t    mCurrentFrame {0};
        bool        mInFrame {false};
        bool        mSupported {true};
        bool        mChecked {false};
        uint64_t    mFrameCounter {0};
        TArray<size_t>  mScopeStack {};

        Timings     mTimings {};
        double      mFrameTime {0.0};
        uint64_t    mResolvedFrameIndex {0};
        uint64_t    mDroppedFrames {0};
    };
}


#endif  /*__T3D_GPU_PROFILER_H__*/
