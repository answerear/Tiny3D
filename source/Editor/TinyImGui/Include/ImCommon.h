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


#pragma once


#include "ImPrerequisites.h"


namespace Tiny3D
{
    /**
     * \brief 停靠方位
     * \remarks 仓库内没有按这些取值分支的逻辑，仅 ImDockItem::mDockType 默认初始化为 kLeft
     */
    enum class DockType
    {
        /// 左侧
        kLeft = 0,
        /// 右侧
        kRight,
        /// 中间
        kMiddle,
        /// 顶部
        kTop,
        /// 底部
        kBottom,
        /// 浮动
        kFloating,
        /// 枚举项计数，不表示一种方位
        kCount,
    };
    
    /**
     * \brief 把停靠 ID 格式化成 "##%08X" 并拼到名称后面
     * \param [in] name : 原始窗口名
     * \param [in] dockID : 停靠 ID，按 8 位大写十六进制写入
     * \return name 与该后缀拼接后的字符串
     */
    String getDockWindowName(const String &name, ImGuiID dockID);
}
