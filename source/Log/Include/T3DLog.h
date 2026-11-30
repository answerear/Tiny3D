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

#ifndef __T3D_LOG_H__
#define __T3D_LOG_H__


#include <T3DLogger.h>
#include <T3DLogErrorDef.h>

/// 启用下方带单例空指针判断的日志宏。本头在判断前定义它
#define __T3D_OPEN_LOG__


#if defined (__T3D_OPEN_LOG__)

    /**
     * \brief 把级别枚举转成文本
     * \param [in] l : 传给 Logger::toLevelString 的级别
     * \return 单例指针非空时返回 toLevelString 的结果，否则返回 Logger::LEVEL_OFF
     * \note 宏替换结果以分号结尾。单例指针为空时不调用实例。
     */
    #define T3D_LOG_TO_LEVEL_STR(l) \
        ((Tiny3D::Logger::getInstancePtr() != nullptr) ? \
        T3D_LOGGER.toLevelString(l) : Tiny3D::Logger::LEVEL_OFF);

    /**
     * \brief 把级别文本转成枚举
     * \param [in] l : 传给 Logger::toLevelValue 的文本
     * \return 单例指针非空时返回 toLevelValue 的结果，否则返回 Logger::E_LEVEL_OFF
     * \note 宏替换结果以分号结尾。单例指针为空时不调用实例。
     */
    #define T3D_LOG_TO_LEVEL_VALUE(l) \
        ((Tiny3D::Logger::getInstancePtr() != nullptr) ? \
        T3D_LOGGER.toLevelValue(l) : Tiny3D::Logger::E_LEVEL_OFF);

    /**
     * \brief 单例存在时调用 Logger::setLevel
     * \param [in] l : 新的过滤级别
     */
    #define T3D_LOG_SET_LEVEL(l)    \
        if (Tiny3D::Logger::getInstancePtr() != nullptr)    \
        {    \
            T3D_LOGGER.setLevel(l); \
        }

    /**
     * \brief 单例存在时调用 Logger::setExpired
     * \param [in] e : 过期天数
     */
    #define T3D_LOG_SET_EXPIRED(e)    \
        if (Tiny3D::Logger::getInstancePtr() != nullptr)    \
        {    \
            T3D_LOGGER.setExpired(e); \
        }

    /**
     * \brief 单例存在时调用 Logger::setMaxCacheSize
     * \param [in] s : 触发刷盘的缓存条数
     */
    #define T3D_LOG_SET_MAX_CACHE_SIZE(s)    \
        if (Tiny3D::Logger::getInstancePtr() != nullptr)    \
        {    \
            T3D_LOGGER.setMaxCacheSize(s); \
        }

    /**
     * \brief 单例存在时调用 Logger::setMaxCacheTime
     * \param [in] t : 刷盘间隔，单位毫秒
     */
    #define T3D_LOG_SET_MAX_CACHE_TIME(t)    \
        if (Tiny3D::Logger::getInstancePtr() != nullptr)    \
        {    \
            T3D_LOGGER.setMaxCacheTime(t); \
        }

    /**
     * \brief 单例存在时调用 Logger::startup，忽略其返回值
     * \param [in] app_id : 应用标识
     * \param [in] tag : 日志文件名中的附加标签
     * \param [in] force_output : 是否强制输出
     * \param [in] output_console : 是否同步打印到控制台
     */
    #define T3D_LOG_STARTUP(app_id, tag, force_output, output_console)  \
         if (Tiny3D::Logger::getInstancePtr() != nullptr)    \
         {   \
             T3D_LOGGER.startup(app_id, tag, force_output, output_console);  \
         }

    /// 单例存在时调用 Logger::shutdown
    #define T3D_LOG_SHUTDOWN()  \
         if (Tiny3D::Logger::getInstancePtr() != nullptr)    \
         {   \
             T3D_LOGGER.shutdown();  \
         }

    /// 单例存在时调用 Logger::enterBackground
    #define T3D_LOG_ENTER_BACKGROUND()  \
         if (Tiny3D::Logger::getInstancePtr() != nullptr)    \
         {   \
             T3D_LOGGER.enterBackground();   \
         }

    /// 单例存在时调用 Logger::enterForeground
    #define T3D_LOG_ENTER_FOREGROUND()  \
         if (Tiny3D::Logger::getInstancePtr() != nullptr)    \
         {   \
             T3D_LOGGER.enterForeground();   \
         }

    /**
     * \brief 单例存在时以当前源文件和行号调用 Logger::trace
     * \param [in] level : 本条级别
     * \param [in] tag : 写入正文的标签
     * \param [in] fmt : printf 风格格式串，其后可变参数原样传给 trace
     */
    #define T3D_LOG_TRACE(level, tag, fmt, ...)  \
         if (Tiny3D::Logger::getInstancePtr() != nullptr)    \
         {   \
             T3D_LOGGER.trace(level, __FILE__, __LINE__, tag, fmt, ##__VA_ARGS__);    \
         }

    /**
     * \brief 以 E_LEVEL_FATAL 调用 T3D_LOG_TRACE
     * \param [in] tag : 写入正文的标签
     * \param [in] fmt : printf 风格格式串，其后为可变参数
     */
    #define T3D_LOG_FATAL(tag, fmt, ...)         \
        T3D_LOG_TRACE(Tiny3D::Logger::E_LEVEL_FATAL, tag, fmt, ##__VA_ARGS__)

    /**
     * \brief 以 E_LEVEL_CRITICAL 调用 T3D_LOG_TRACE
     * \param [in] tag : 写入正文的标签
     * \param [in] fmt : printf 风格格式串，其后为可变参数
     */
    #define T3D_LOG_CRITICAL(tag, fmt, ...)      \
        T3D_LOG_TRACE(Tiny3D::Logger::E_LEVEL_CRITICAL, tag, fmt, ##__VA_ARGS__)

    /**
     * \brief 以 E_LEVEL_ERROR 调用 T3D_LOG_TRACE
     * \param [in] tag : 写入正文的标签
     * \param [in] fmt : printf 风格格式串，其后为可变参数
     */
    #define T3D_LOG_ERROR(tag, fmt, ...)         \
        T3D_LOG_TRACE(Tiny3D::Logger::E_LEVEL_ERROR, tag, fmt, ##__VA_ARGS__)

    /**
     * \brief 以 E_LEVEL_WARNING 调用 T3D_LOG_TRACE
     * \param [in] tag : 写入正文的标签
     * \param [in] fmt : printf 风格格式串，其后为可变参数
     */
    #define T3D_LOG_WARNING(tag, fmt, ...)       \
        T3D_LOG_TRACE(Tiny3D::Logger::E_LEVEL_WARNING, tag, fmt, ##__VA_ARGS__)

    /**
     * \brief 以 E_LEVEL_INFO 调用 T3D_LOG_TRACE
     * \param [in] tag : 写入正文的标签
     * \param [in] fmt : printf 风格格式串，其后为可变参数
     */
    #define T3D_LOG_INFO(tag, fmt, ...)          \
        T3D_LOG_TRACE(Tiny3D::Logger::E_LEVEL_INFO, tag, fmt, ##__VA_ARGS__)

    /**
     * \brief 以 E_LEVEL_DEBUG 调用 T3D_LOG_TRACE
     * \param [in] tag : 写入正文的标签
     * \param [in] fmt : printf 风格格式串，其后为可变参数
     */
    #define T3D_LOG_DEBUG(tag, fmt, ...)         \
        T3D_LOG_TRACE(Tiny3D::Logger::E_LEVEL_DEBUG, tag, fmt, ##__VA_ARGS__)

#else
    /// 未定义 __T3D_OPEN_LOG__ 时，下列同名宏展开为空
    #define T3D_LOG_TO_LEVEL_STR(l)
    #define T3D_LOG_TO_LEVEL_VALUE(l)
    #define T3D_LOG_SET_LEVEL(l)
    #define T3D_LOG_SET_EXPIRED(e)
    #define T3D_LOG_SET_MAX_CACHE_SIZE(s)
    #define T3D_LOG_SET_MAX_CACHE_TIME(t)
    #define T3D_LOG_STARTUP(app_id, tag, force_output, output_console)
    #define T3D_LOG_SHUTDOWN()
    #define T3D_LOG_ENTER_BACKGROUND()
    #define T3D_LOG_ENTER_FOREGROUND()
    #define T3D_LOG_TRACE(level, tag, fmt, ...)
    #define T3D_LOG_FATAL(tag, fmt, ...)
    #define T3D_LOG_CRITICAL(tag, fmt, ...)
    #define T3D_LOG_ERROR(tag, fmt, ...)
    #define T3D_LOG_WARNING(tag, fmt, ...)
    #define T3D_LOG_INFO(tag, fmt, ...)
    #define T3D_LOG_DEBUG(tag, fmt, ...)
#endif


#endif  /*__T3D_LOG_H__*/
