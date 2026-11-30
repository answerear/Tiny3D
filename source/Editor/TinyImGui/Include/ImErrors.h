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
     * \brief TinyImGui 结果码
     * \remarks IM_ERR_NONE、IM_OK、IM_SUCCESS 均等于 T3D_OK
     */
    enum ImErrorCode
    {
        /// 无错误，等于 T3D_OK
        IM_ERR_NONE             = T3D_OK,
        /// 成功，等于 IM_ERR_NONE
        IM_OK                   = IM_ERR_NONE,
        /// 成功，等于 IM_ERR_NONE
        IM_SUCCESS              = IM_ERR_NONE,
        /// 失败，值为 0x00000001
        IM_ERR_FAIL             = 0x00000001,
        /// 创建 widget 失败，值为 0x00000002
        IM_ERR_CREATE_WIDGET    = 0x00000002,
        /// 非法参数，值为 0x00000003
        IM_ERR_INVALID_PARAM    = 0x00000003,
        /// 非法父节点，值为 0x00000004
        IM_ERR_INVALID_PARENT   = 0x00000004,
    };
}
