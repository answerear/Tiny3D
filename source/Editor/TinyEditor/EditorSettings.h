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


#include "EditorPrerequisites.h"


namespace Tiny3D
{
    NS_BEGIN(Editor)

    /// 单条快捷键用户自定义覆写项（按稳定 commandKey 持久化）
    TSTRUCT()
    struct ShortcutOverrideEntry
    {
        /// 稳定命令键名，如 "File.Save"
        TPROPERTY()
        String commandKey {};

        /// 规范键位字符串，如 "Ctrl+Shift+S"；空字符串表示用户显式解绑
        TPROPERTY()
        String keyChord {};
    };

    /// 编辑器本机偏好（不进工程目录）
    TSTRUCT()
    struct EditorSettings
    {
        /// 打开 .sln 的 IDE 可执行文件；空表示走系统文件关联
        TPROPERTY()
        String externalEditorPath {};

        /// 下拉框显示名，如 "Visual Studio 2022"
        TPROPERTY()
        String externalEditorName {};

        /// 编辑器主题（0: Unity Dark, 2: ImGui Classic Dark）
        TPROPERTY()
        int32_t themeId {0};

        /// Play 模式下的 UI 染色乘算因子
        TPROPERTY()
        ColorRGBA playModeTint {0.80f, 0.80f, 0.80f, 1.00f};

        /// 用户自定义快捷键覆写表（仅存与默认值不同的项）
        TPROPERTY()
        TArray<ShortcutOverrideEntry> shortcutOverrides {};
    };

    NS_END
}
