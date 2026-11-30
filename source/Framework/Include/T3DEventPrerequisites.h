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

#ifndef __T3D_EVENT_PREREQUISITES_H__
#define __T3D_EVENT_PREREQUISITES_H__


/**
 * \brief Framework 动态库符号的导出或导入宏
 * \remarks 定义了 T3DFRAMEWORK_EXPORT 时展开为 T3D_EXPORT_API，否则展开为 T3D_IMPORT_API。
 *          Windows 上二者分别是 dllexport 与 dllimport。
 *          Android 上导出为 default visibility，导入为空。
 *          iOS、macOS 与 Linux 上二者都为空。
 */
#if defined T3DFRAMEWORK_EXPORT
    #define T3D_FRAMEWORK_API        T3D_EXPORT_API
#else
    #define T3D_FRAMEWORK_API        T3D_IMPORT_API
#endif


#include <T3DPlatformLib.h>
#include <functional>

namespace Tiny3D
{
    /// 事件实例句柄，指向内部 _TINSTANCE。EventManager::INVALID_INSTANCE 为 nullptr
    typedef struct _TINSTANCE* TINSTANCE;

    /// 事件 ID，即 uint32_t。EventManager 用它做过滤表下标，越界时返回 T3D_ERR_FWK_INVALID_EVID
    typedef ID EventID;

    class EventHandler;
    class EventParam;
    class EventManager;
}


#endif  /*__T3D_EVENT_PREREQUISITES_H__*/
