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

#ifndef __T3D_EVENT_ERROR_DEF_H__
#define __T3D_EVENT_ERROR_DEF_H__


#include "T3DEventPrerequisites.h"


namespace Tiny3D
{
    /**
     * \brief Framework 错误码。以 T3D_ERR_FRAMEWORK 为第一项，其后逐项加 1
     * \remarks 编译定义 T3D_ERR_FRAMEWORK 在 source/CMakeLists.txt 中为 0x00003000。
     */
    enum FrameworkErrorCode
    {
        /// 无效实例。unregisterHandler 在句柄为空或槽位对象与 obj 不一致时返回；registerEvent、unregisterEvent 在句柄为空时返回
        T3D_ERR_FWK_INVALID_INSTANCE    = T3D_ERR_FRAMEWORK,
        /// 无效接收者。sendEvent 与 postEvent 在 receiver 为 INVALID_INSTANCE 时返回
        T3D_ERR_FWK_INVALID_RECVER      = T3D_ERR_FRAMEWORK + 1,
        /// 无效发送者。sendEvent 与 postEvent 在 sender 为 INVALID_INSTANCE 时返回
        T3D_ERR_FWK_INVALID_SENDER      = T3D_ERR_FRAMEWORK + 2,
        /// 无效事件 ID。evid 大于等于过滤表长度时，sendEvent、postEvent、registerEvent、unregisterEvent 返回
        T3D_ERR_FWK_INVALID_EVID        = T3D_ERR_FRAMEWORK + 3,
        /// 已定义的错误码。EventManager 现有发送、派发与恢复路径没有返回它
        T3D_ERR_FWK_HANDLING_TIMEOVER   = T3D_ERR_FRAMEWORK + 4,
        /// 嵌套层数超过 mMaxCallStackLevel。sendEvent 的直接派发、dispatchEvent、resumeDispatching(true) 会返回
        T3D_ERR_FWK_CALLSTACK_OVERFLOW  = T3D_ERR_FRAMEWORK + 5,
        /// 没有可投递的目标。广播表为空、过滤集合为空，或单播找不到接收者时，对应路径返回
        T3D_ERR_FWK_NONE_HANDLER        = T3D_ERR_FRAMEWORK + 6,
        /// 派发已暂停，事件已写入 mEventCache。暂停期间的广播、多播、单播路径在写入至少一项后返回
        T3D_ERR_FWK_SUSPENDED           = T3D_ERR_FRAMEWORK + 7,
        /// 该实例指针已在此事件的过滤集合中。registerEvent 插入失败时返回
        T3D_ERR_FWK_DUPLICATE_INSTANCE  = T3D_ERR_FRAMEWORK + 8,
    };
    
}


#endif  /*__T3D_EVENT_ERROR_DEF_H__*/
