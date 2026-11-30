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

#ifndef __T3D_LOGGER_H__
#define __T3D_LOGGER_H__


#include "T3DLogPrerequisites.h"


namespace Tiny3D
{
    class LogItem;
    class FlushLogCacheJob;
    
    /**
     * \brief 单例日志器：按级别过滤，可选打印控制台，再把日志缓存后交给排队任务写入按小时切分的文件
     * \remarks 日志目录为 Dir::getCachePath() 下的 Log。
     *          文件名为 {appID}_{tag}_{年-月-日}_{Hour}.log，日期来自 DateTime::dateToString(YY_MM_DD)。
     *          写盘时若条目小时与当前文件小时不同，则关闭旧文件并重新打开。
     *          T3D_LOGGER 即 getInstance()。
     */
    class T3D_LOG_API Logger : public Allocator, public Singleton<Logger>
    {
        friend class FlushLogCacheJob;
        
    public:
        /**
         * \brief 日志级别。数值越小越严重
         * \note 未强制输出时，trace 丢弃大于 Strategy::eLevel 的级别。
         */
        enum Level
        {
            /// 关闭。作为阈值时，未强制则丢弃所有更大的级别。文本 "OFF"
            E_LEVEL_OFF = 0,
            /// 致命。文本 "FATAL"
            E_LEVEL_FATAL,
            /// 严重。文本 "CRITICAL"
            E_LEVEL_CRITICAL,
            /// 错误。文本 "ERROR"
            E_LEVEL_ERROR,
            /// 警告。文本 "WARNING"
            E_LEVEL_WARNING,
            /// 信息。文本 "INFO"
            E_LEVEL_INFO,
            /// 调试。文本 "DEBUG"
            E_LEVEL_DEBUG,
            /// 级别个数，toLevelString 用它作级别文本数组的长度
            E_LEVEL_MAX,
        };

        /// 与 E_LEVEL_OFF 对应的文本 "OFF"
        static const char * const LEVEL_OFF;
        /// 与 E_LEVEL_FATAL 对应的文本 "FATAL"
        static const char * const LEVEL_FATAL;
        /// 与 E_LEVEL_CRITICAL 对应的文本 "CRITICAL"
        static const char * const LEVEL_CRITICAL;
        /// 与 E_LEVEL_ERROR 对应的文本 "ERROR"
        static const char * const LEVEL_ERROR;
        /// 与 E_LEVEL_WARNING 对应的文本 "WARNING"
        static const char * const LEVEL_WARNING;
        /// 与 E_LEVEL_INFO 对应的文本 "INFO"
        static const char * const LEVEL_INFO;
        /// 与 E_LEVEL_DEBUG 对应的文本 "DEBUG"
        static const char * const LEVEL_DEBUG;

        /**
         * \brief 过滤阈值、刷盘条数、刷盘间隔与过期天数
         */
        struct Strategy
        {
            /// 过滤阈值。未强制输出时，trace 丢弃枚举值大于该级别的日志
            Level       eLevel;
            /// 触发刷盘的缓存条数，与 mCacheItemCount 比较
            uint32_t    unMaxCacheSize;
            /// 刷盘定时器间隔，单位毫秒
            uint32_t    unMaxCacheTime;
            /// 过期清理使用的天数。按最后写入时间与当前时间的秒差计算
            uint32_t    unExpired;
        };

    public:
        /**
         * \brief 写入默认策略并创建 QueuedJobPoolDefault
         * \note 默认级别 E_LEVEL_WARNING，过期 7 天，缓存条数 50，刷盘间隔 5000 毫秒。
         *       此时尚未 create 工作线程，mIsRunning 保持 false。
         */
        Logger();

        /**
         * \brief 销毁排队任务池，并删除对象池中剩余的 FlushLogCacheJob
         * \note 任务池析构会调用 destroy。此处不把尚未提交的缓存链表写盘，也不 delete 这些 LogItem。
         */
        virtual ~Logger();

        /**
         * \brief 依次套用缓存条数、刷盘间隔、过期天数和级别
         * \param [in] strategy : 四个字段分别交给 setMaxCacheSize、setMaxCacheTime、setExpired、setLevel
         */
        void setStrategy(const Strategy &strategy);

        /**
         * \brief 更新过滤级别；已 startup 时，进出 OFF 会连带启动或关闭
         * \param [in] eLevel : 新的 Strategy::eLevel。与当前值相同则直接返回
         * \note mIsRunning 为 true 且当前级别为 OFF 时，先写入新级别，再调用
         *       startup(mAppID, mTag, mIsForced)，outputConsole 使用默认值 false。
         *       mIsRunning 为 true 且新级别为 OFF 时，先 shutdown() 再把级别设为 OFF。
         *       其余情况只更新 mStrategy.eLevel。shutdown 不会把 mIsRunning 置回 false。
         */
        void setLevel(Level eLevel);

        /**
         * \brief 更新触发刷盘的缓存条数
         * \param [in] unMaxCacheSize : 写入 mStrategy.unMaxCacheSize，供后续 trace 与累计条数比较
         */
        void setMaxCacheSize(uint32_t unMaxCacheSize);

        /**
         * \brief 更新刷盘间隔；数值变化时先停止再按新间隔启动定时器
         * \param [in] unMaxCacheTime : 间隔，单位毫秒
         * \note 与当前值相同则直接返回。发生变化时无论是否已 startup 都会 startFlushTimer。
         */
        void setMaxCacheTime(uint32_t unMaxCacheTime);

        /**
         * \brief 更新过期天数
         * \param [in] unExpired : 写入 mStrategy.unExpired。已提交的清理任务仍使用提交时的天数
         */
        void setExpired(uint32_t unExpired);

        /**
         * \brief 保存输出参数，按需启动刷盘定时器，创建单线程任务池，并提交一次过期清理
         * \param [in] appID : 写入 mAppID，并进入日志文件名
         * \param [in] tag : 写入 mTag，并进入日志文件名
         * \param [in] force : 写入 mIsForced。为 true 时 trace 不再按级别过滤；级别为 OFF 时也会启动刷盘定时器
         * \param [in] outputConsole : 写入 mIsOutputConsole。为 true 时 trace 在入缓存前打印到控制台
         * \return 固定返回 T3D_OK。任务池 create 的返回值不检查
         * \note 级别不是 OFF，或 force 为 true 时调用 startFlushTimer，调用前不停止已有定时器。
         *       无论是否启动定时器，都会 mQueuedJobPool->create(1)，把 mIsRunning 置为 true，并 commitCheckExpiredTask。
         */
        TResult startup(ID appID, const String &tag, bool force = false, 
            bool outputConsole = false);

        /**
         * \brief 格式化一条日志，可选打印控制台，并追加到缓存链表
         * \param [in] level : 本条级别。未强制且 level 大于当前策略级别时直接返回
         * \param [in] filename : 源文件路径。正文里只保留最后一个 '\\' 或 '/' 之后的名字；没有分隔符时文件名为空串
         * \param [in] line : 写入正文的源文件行号
         * \param [in] tag : 写入正文的标签
         * \param [in] fmt : printf 风格格式串。与后续可变参数一起经 vsnprintf 写入 2048 字节缓冲区，长度上限为 sizeof-1
         * \note 正文为 时间|级别|线程 ID|文件名(行号)|tag|内容 并换行。
         *       mIsOutputConsole 为 true 时先打印控制台，再持有 mCSItemCache：新项成为链表尾；
         *       原尾非空时其 Next 指向新项，原头为空时新项同时成为头。
         *       累计条数达到 unMaxCacheSize 时提交刷盘任务。
         *       头非空且尾为空时执行 T3D_ASSERT，新项不接到旧链上，但仍被设为新的尾项。
         */
        void trace(Level level, const char *filename, int32_t line, 
            const char *tag, const char *fmt, ...);

        /**
         * \brief 停止刷盘定时器，提交当前缓存的刷盘任务，然后销毁任务池
         * \note destroy 会对仍在队列中的任务调用 abandon，并等待正在执行的任务结束后再销毁线程。
         *       FlushLogCacheJob::abandon 为空，因此尚未开始执行的刷盘不会写文件。
         *       本函数不修改 mIsRunning。
         */
        void shutdown();

        /**
         * \brief 在仍会输出日志时停止刷盘定时器并提交当前缓存
         * \note 当前级别不是 OFF，或 mIsForced 为 true 时执行；两者都不满足则直接返回。
         */
        void enterBackground();

        /**
         * \brief 在仍会输出日志时按当前间隔启动刷盘定时器
         * \note 条件与 enterBackground 相同。满足时调用 startFlushTimer，不先停止已有定时器。
         *       返回的 ID 覆盖 mFlushCacheTimerID，此后 onTimer 只认这个 ID。
         */
        void enterForeground();

        /**
         * \brief 用级别文本精确匹配 LEVEL_* 常量，得到对应枚举
         * \param [in] level : 与 LEVEL_OFF 到 LEVEL_DEBUG 之一全字相等的字符串
         * \return 匹配成功返回对应 Level；没有匹配项时返回 E_LEVEL_OFF
         */
        Level toLevelValue(const String &level);

        /**
         * \brief 按级别枚举下标返回对应的 LEVEL_* 文本
         * \param [in] eLevel : 作为数组下标。数组长度为 E_LEVEL_MAX，函数不做范围检查，调用方应传入 E_LEVEL_OFF 到 E_LEVEL_DEBUG
         * \return 下标处的级别文本
         */
        String toLevelString(Level eLevel);

    private:
        /**
         * \brief 拼接日志目录：Dir::getCachePath()、Dir::getNativeSeparator() 与 "Log"
         * \return 目录路径
         */
        String getLogPath() const;

        /**
         * \brief 取出一个刷盘任务；对象池为空时按当前 appID、tag、日志目录和文件流新建
         * \return 池尾取出或新建的 FlushLogCacheJob。取用期间持有 mCSFlushJobPool
         */
        FlushLogCacheJob *acquireFlushJob();

        /**
         * \brief 把刷盘任务放回对象池尾部
         * \param [in] job : 写盘结束后归还的任务。持有 mCSFlushJobPool 后 push_back，不在此处删除
         */
        void releaseFlushJob(FlushLogCacheJob *job);

        /**
         * \brief 以 unMaxCacheTime 毫秒为间隔启动重复定时器，回调 onTimer
         * \note TimerManager::startTimer 返回的 ID 写入 mFlushCacheTimerID。
         */
        void startFlushTimer();

        /**
         * \brief 停止刷盘定时器，并把 ID 置为 T3D_INVALID_TIMER_ID
         * \note 当前 ID 已是 T3D_INVALID_TIMER_ID 时不调用 stopTimer。
         */
        void stopFlushTimer();

        /**
         * \brief 刷盘定时器回调。ID 与 mFlushCacheTimerID 相同则提交刷盘任务
         * \param [in] timerID : 触发本次回调的定时器 ID
         * \param [in] dt : 定时器传入的时间差，本函数不使用
         */
        void onTimer(ID timerID, uint32_t dt);

        /**
         * \brief 取路径中最后一个 '\\' 或 '/' 之后的文件名
         * \param [in] path : 源文件路径。先找 '\\'，没有再找 '/'
         * \return 找到分隔符时返回其后的子串；没有分隔符时返回空字符串
         */
        String getFileName(const String &path) const;

        /**
         * \brief 向任务池提交一次 *.log 过期清理
         * \note 任务枚举日志目录下的 *.log。当前纪元秒减去最后写入时间，不小于 unExpired 乘以 86400 秒则删除该文件。
         *       任务在 execute 与 abandon 中都会 delete this。
         */
        void commitCheckExpiredTask();

        /**
         * \brief 把当前缓存链表交给刷盘任务，并清空头、尾和条数
         * \note 链表可以为空。execute 写文件后逐条 delete 日志项；条目小时与当前文件小时不同时关闭并重新打开文件。
         *       FlushLogCacheJob::abandon 为空，任务被放弃时不写文件，也不删除这些日志项。
         */
        void commitFlushCacheTask();

    private:
        /// 可复用 FlushLogCacheJob 的链表
        using FlushJobsObjectPool = TList<FlushLogCacheJob*>;

        CriticalSection     mCSItemCache {};       ///< trace 追加缓存链表时持有的临界区
        CriticalSection     mCSFlushJobPool {};    ///< 取用和归还刷盘任务时持有的临界区
        FlushJobsObjectPool mFlushJobPool {};      ///< 空闲 FlushLogCacheJob。空则新建，归还时放到尾部
        
        QueuedJobPool       *mQueuedJobPool {nullptr}; ///< 构造时创建的 QueuedJobPoolDefault。startup 调用 create(1)，shutdown 调用 destroy
        
        LogItem             *mFrontItem {nullptr}; ///< 缓存链表头。提交刷盘时整链被取走并置空
        LogItem             *mBackItem {nullptr};  ///< 缓存链表尾。trace 把新项接在其后，提交刷盘时置空

        uint32_t            mCacheItemCount {0};   ///< 当前缓存条数。trace 递增，提交刷盘时置 0
        ID                  mFlushCacheTimerID {T3D_INVALID_TIMER_ID}; ///< 刷盘定时器 ID。停止后为 T3D_INVALID_TIMER_ID

        ID                  mAppID {0};            ///< startup 写入的应用标识，用于日志文件名
        String              mTag {"tag"};          ///< startup 写入的附加标签，用于日志文件名。构造初值为 "tag"

        Strategy            mStrategy {};          ///< 当前过滤、刷盘与过期策略。构造函数写入默认值

        FileDataStream      mFileStream {};        ///< 刷盘任务按引用打开和写入的日志文件流

        bool                mIsForced {false};     ///< startup 写入。为 true 时 trace 不按级别丢弃
        bool                mIsOutputConsole {true}; ///< startup 写入。为 true 时 trace 先打印控制台。构造初值为 true
        bool                mIsRunning {false};    ///< startup 置 true 后保持该值。setLevel 据此决定是否连带 startup 或 shutdown
    };
    T3D_EXTERN_SINGLETON(Logger)
}

/// Logger 单例引用，即 Logger::getInstance()
#define T3D_LOGGER          Tiny3D::Logger::getInstance()


#endif  /*__T3D_LOGGER_H__*/
