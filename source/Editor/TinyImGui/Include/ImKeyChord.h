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
     * \brief 快捷键组合键（ImGuiKeyChord）编解码与辅助工具单例
     * \remarks 所有映射表作为普通成员变量持有，由宿主控制创建与销毁次序
     */
    class TINYIMGUI_API ImKeyChordUtil
        : public Allocator
        , public Singleton<ImKeyChordUtil>
    {
    public:
        /// 构造时初始化键名 <-> ImGuiKey 映射表
        ImKeyChordUtil();

        ~ImKeyChordUtil() override = default;

        /**
         * \brief 解析字符串为 ImGuiKeyChord；支持 Ctrl/Cmd/Shift/Alt/Super + 主键名
         * \param [in] text : 快捷键字符串，如 "Ctrl+Shift+S"、"Del"、"Ctrl+="
         * \return 解析成功返回有效 ImGuiKeyChord；失败或不含合法主键返回 ImGuiKey_None
         * \remarks 字符串中的 "Ctrl"/"Cmd" 默认映射为 ImGuiMod_Shortcut（跨平台逻辑主键）
         */
        ImGuiKeyChord parse(const String &text) const;

        /// 转为平台无关的规范持久化字符串（固定顺序：Ctrl+Alt+Shift+Super+Key）
        String toCanonicalString(ImGuiKeyChord chord) const;

        /// 转为面向当前 OS 的菜单展示字符串（macOS 下 ImGuiMod_Shortcut 显示为 "Cmd"）
        String toDisplayString(ImGuiKeyChord chord) const;

        /// 校验是否包含有效主键（仅按修饰键不算合法快捷键）
        bool isValid(ImGuiKeyChord chord) const;

        /// 拆分主按键（不含修饰位）
        ImGuiKey getMainKey(ImGuiKeyChord chord) const;

        /// 拆分修饰键掩码
        ImGuiKeyChord getMods(ImGuiKeyChord chord) const;

        /// 统计修饰键个数（0~4），用于同优先级按修饰键降序匹配
        int32_t getModCount(ImGuiKeyChord chord) const;

        /// 录制模式辅助：捕获当前帧刚按下的任意有效组合键（忽略纯修饰键），未捕获返回 ImGuiKey_None
        ImGuiKeyChord capturePressedChord() const;

    protected:
        void initKeyNameMaps();

        static bool isModifierKey(ImGuiKey key);
        static bool isMacOSXBehaviors();

    protected:
        /// 小写键名（含别名如 "del"/"return"/"esc"）-> ImGuiKey
        TUnorderedMap<String, ImGuiKey> mNameToKey {};
        /// ImGuiKey -> 规范显示键名（如 "Delete"/"Enter"/"Escape"）
        TUnorderedMap<int32_t, String>  mKeyToName {};
    };

    #define IM_KEY_CHORD_UTIL (ImKeyChordUtil::getInstance())

    T3D_EXTERN_SINGLETON(ImKeyChordUtil)
}
