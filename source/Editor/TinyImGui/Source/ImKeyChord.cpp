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


#include "ImKeyChord.h"
#include <cctype>


namespace Tiny3D
{
    namespace
    {
        String trimCopy(const String &s)
        {
            size_t begin = 0;
            while (begin < s.size() && std::isspace(static_cast<unsigned char>(s[begin])))
            {
                ++begin;
            }

            size_t end = s.size();
            while (end > begin && std::isspace(static_cast<unsigned char>(s[end - 1])))
            {
                --end;
            }

            return s.substr(begin, end - begin);
        }

        String toLowerCopy(const String &s)
        {
            String result = s;
            for (char &ch : result)
            {
                ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            }
            return result;
        }
    }

    //--------------------------------------------------------------------------

    ImKeyChordUtil::ImKeyChordUtil()
    {
        initKeyNameMaps();
    }

    //--------------------------------------------------------------------------

    void ImKeyChordUtil::initKeyNameMaps()
    {
        auto registerKey = [this](ImGuiKey key, const char *canonicalName, std::initializer_list<const char *> aliases = {})
        {
            mKeyToName[static_cast<int32_t>(key)] = canonicalName;
            mNameToKey[toLowerCopy(canonicalName)] = key;
            for (const char *alias : aliases)
            {
                if (alias != nullptr && alias[0] != '\0')
                {
                    mNameToKey[toLowerCopy(alias)] = key;
                }
            }
        };

        // A - Z
        for (int32_t i = 0; i < 26; ++i)
        {
            char name[2] = { static_cast<char>('A' + i), '\0' };
            registerKey(static_cast<ImGuiKey>(ImGuiKey_A + i), name);
        }

        // 0 - 9
        for (int32_t i = 0; i < 10; ++i)
        {
            char name[2] = { static_cast<char>('0' + i), '\0' };
            registerKey(static_cast<ImGuiKey>(ImGuiKey_0 + i), name);
        }

        // F1 - F12
        for (int32_t i = 0; i < 12; ++i)
        {
            char name[8] = { 0 };
            snprintf(name, sizeof(name) - 1, "F%d", i + 1);
            registerKey(static_cast<ImGuiKey>(ImGuiKey_F1 + i), name);
        }

        // Navigation / Editing / Control keys
        registerKey(ImGuiKey_Space,        "Space");
        registerKey(ImGuiKey_Enter,        "Enter",     { "Return" });
        registerKey(ImGuiKey_Tab,          "Tab");
        registerKey(ImGuiKey_Escape,       "Escape",    { "Esc" });
        registerKey(ImGuiKey_Backspace,    "Backspace", { "Back" });
        registerKey(ImGuiKey_Delete,       "Delete",    { "Del" });
        registerKey(ImGuiKey_Insert,       "Insert",    { "Ins" });
        registerKey(ImGuiKey_Home,         "Home");
        registerKey(ImGuiKey_End,          "End");
        registerKey(ImGuiKey_PageUp,       "PageUp",    { "PgUp" });
        registerKey(ImGuiKey_PageDown,     "PageDown",  { "PgDown", "PgDn" });
        registerKey(ImGuiKey_LeftArrow,    "Left",      { "LeftArrow" });
        registerKey(ImGuiKey_RightArrow,   "Right",     { "RightArrow" });
        registerKey(ImGuiKey_UpArrow,      "Up",        { "UpArrow" });
        registerKey(ImGuiKey_DownArrow,    "Down",      { "DownArrow" });

        // Punctuation / Symbol keys
        registerKey(ImGuiKey_Equal,        "=",         { "+", "Equal", "Plus" });
        registerKey(ImGuiKey_Minus,        "-",         { "Minus" });
        registerKey(ImGuiKey_LeftBracket,  "[",         { "LeftBracket" });
        registerKey(ImGuiKey_RightBracket, "]",         { "RightBracket" });
        registerKey(ImGuiKey_Slash,        "/",         { "Slash" });
        registerKey(ImGuiKey_Backslash,    "\\",        { "Backslash" });
        registerKey(ImGuiKey_Comma,        ",",         { "Comma" });
        registerKey(ImGuiKey_Period,       ".",         { "Period" });
        registerKey(ImGuiKey_Semicolon,    ";",         { "Semicolon" });
        registerKey(ImGuiKey_Apostrophe,   "'",         { "Apostrophe" });
        registerKey(ImGuiKey_GraveAccent,  "`",         { "GraveAccent", "Backquote" });

        // Numpad keys
        for (int32_t i = 0; i < 10; ++i)
        {
            char name[16] = { 0 };
            char alias[16] = { 0 };
            snprintf(name, sizeof(name) - 1, "Keypad%d", i);
            snprintf(alias, sizeof(alias) - 1, "Num%d", i);
            registerKey(static_cast<ImGuiKey>(ImGuiKey_Keypad0 + i), name, { alias });
        }
        registerKey(ImGuiKey_KeypadDecimal,  "KeypadDecimal",  { "Num." });
        registerKey(ImGuiKey_KeypadDivide,   "KeypadDivide",   { "Num/" });
        registerKey(ImGuiKey_KeypadMultiply, "KeypadMultiply", { "Num*" });
        registerKey(ImGuiKey_KeypadSubtract, "KeypadSubtract", { "Num-" });
        registerKey(ImGuiKey_KeypadAdd,      "KeypadAdd",      { "Num+" });
        registerKey(ImGuiKey_KeypadEnter,    "KeypadEnter",    { "NumEnter" });
        registerKey(ImGuiKey_KeypadEqual,    "KeypadEqual",    { "Num=" });
    }

    //--------------------------------------------------------------------------

    bool ImKeyChordUtil::isModifierKey(ImGuiKey key)
    {
        switch (key)
        {
        case ImGuiKey_LeftCtrl:
        case ImGuiKey_RightCtrl:
        case ImGuiKey_LeftShift:
        case ImGuiKey_RightShift:
        case ImGuiKey_LeftAlt:
        case ImGuiKey_RightAlt:
        case ImGuiKey_LeftSuper:
        case ImGuiKey_RightSuper:
        case ImGuiKey_ReservedForModCtrl:
        case ImGuiKey_ReservedForModShift:
        case ImGuiKey_ReservedForModAlt:
        case ImGuiKey_ReservedForModSuper:
            return true;
        default:
            return false;
        }
    }

    //--------------------------------------------------------------------------

    bool ImKeyChordUtil::isMacOSXBehaviors()
    {
        return (ImGui::GetCurrentContext() != nullptr) && ImGui::GetIO().ConfigMacOSXBehaviors;
    }

    //--------------------------------------------------------------------------

    ImGuiKeyChord ImKeyChordUtil::parse(const String &text) const
    {
        const String trimmed = trimCopy(text);
        if (trimmed.empty())
        {
            return ImGuiKey_None;
        }

        // 按 '+' 拆分，同时正确识别主键本身就是 '+' 的情形（如 "+" 或 "Ctrl++"）
        TArray<String> tokens;
        String current;
        bool trailingSeparator = false;

        for (size_t i = 0; i < trimmed.size(); ++i)
        {
            const char ch = trimmed[i];
            if (ch == '+')
            {
                const String tok = trimCopy(current);
                if (tok.empty())
                {
                    // 当前 token 为空，'+' 本身作为主键字符（如 "+" 或 "Ctrl++"）
                    current.push_back(ch);
                    trailingSeparator = false;
                }
                else
                {
                    tokens.push_back(tok);
                    current.clear();
                    trailingSeparator = true;
                }
            }
            else
            {
                current.push_back(ch);
                if (!std::isspace(static_cast<unsigned char>(ch)))
                {
                    trailingSeparator = false;
                }
            }
        }

        const String lastTok = trimCopy(current);
        if (!lastTok.empty())
        {
            tokens.push_back(lastTok);
        }
        else if (trailingSeparator)
        {
            // 形如 "Ctrl+" 的尾随空分隔符，非法
            return ImGuiKey_None;
        }

        if (tokens.empty())
        {
            return ImGuiKey_None;
        }

        ImGuiKeyChord mods = ImGuiMod_None;
        ImGuiKey mainKey = ImGuiKey_None;

        for (const String &rawToken : tokens)
        {
            const String lower = toLowerCopy(rawToken);
            if (lower == "ctrl" || lower == "control" || lower == "cmd" || lower == "command" || lower == "shortcut")
            {
                mods |= ImGuiMod_Shortcut;
            }
            else if (lower == "shift")
            {
                mods |= ImGuiMod_Shift;
            }
            else if (lower == "alt" || lower == "option" || lower == "opt")
            {
                mods |= ImGuiMod_Alt;
            }
            else if (lower == "super" || lower == "win" || lower == "meta")
            {
                mods |= ImGuiMod_Super;
            }
            else
            {
                if (mainKey != ImGuiKey_None)
                {
                    // 出现多个主键，非法
                    return ImGuiKey_None;
                }

                const auto itr = mNameToKey.find(lower);
                if (itr == mNameToKey.end())
                {
                    return ImGuiKey_None;
                }

                mainKey = itr->second;
            }
        }

        if (mainKey == ImGuiKey_None || isModifierKey(mainKey))
        {
            return ImGuiKey_None;
        }

        return mods | mainKey;
    }

    //--------------------------------------------------------------------------

    String ImKeyChordUtil::toCanonicalString(ImGuiKeyChord chord) const
    {
        if (!isValid(chord))
        {
            return String();
        }

        const ImGuiKeyChord mods = getMods(chord);
        const ImGuiKey mainKey = getMainKey(chord);

        String result;
        if ((mods & (ImGuiMod_Shortcut | ImGuiMod_Ctrl)) != 0)
        {
            result += "Ctrl+";
        }
        if ((mods & ImGuiMod_Alt) != 0)
        {
            result += "Alt+";
        }
        if ((mods & ImGuiMod_Shift) != 0)
        {
            result += "Shift+";
        }
        if ((mods & ImGuiMod_Super) != 0)
        {
            result += "Super+";
        }

        const auto itr = mKeyToName.find(static_cast<int32_t>(mainKey));
        if (itr != mKeyToName.end())
        {
            result += itr->second;
        }
        else if (ImGui::GetCurrentContext() != nullptr)
        {
            const char *imguiName = ImGui::GetKeyName(mainKey);
            if (imguiName != nullptr)
            {
                result += imguiName;
            }
        }

        return result;
    }

    //--------------------------------------------------------------------------

    String ImKeyChordUtil::toDisplayString(ImGuiKeyChord chord) const
    {
        if (!isValid(chord))
        {
            return String();
        }

        const ImGuiKeyChord mods = getMods(chord);
        const ImGuiKey mainKey = getMainKey(chord);
        const bool isMac = isMacOSXBehaviors();

        String result;
        if (isMac)
        {
            if ((mods & ImGuiMod_Shortcut) != 0)
            {
                result += "Cmd+";
            }
            if ((mods & ImGuiMod_Ctrl) != 0)
            {
                result += "Ctrl+";
            }
            if ((mods & ImGuiMod_Alt) != 0)
            {
                result += "Alt+";
            }
            if ((mods & ImGuiMod_Shift) != 0)
            {
                result += "Shift+";
            }
            if ((mods & ImGuiMod_Super) != 0 && (mods & ImGuiMod_Shortcut) == 0)
            {
                result += "Cmd+";
            }
        }
        else
        {
            if ((mods & (ImGuiMod_Shortcut | ImGuiMod_Ctrl)) != 0)
            {
                result += "Ctrl+";
            }
            if ((mods & ImGuiMod_Alt) != 0)
            {
                result += "Alt+";
            }
            if ((mods & ImGuiMod_Shift) != 0)
            {
                result += "Shift+";
            }
            if ((mods & ImGuiMod_Super) != 0)
            {
                result += "Super+";
            }
        }

        const auto itr = mKeyToName.find(static_cast<int32_t>(mainKey));
        if (itr != mKeyToName.end())
        {
            result += itr->second;
        }
        else if (ImGui::GetCurrentContext() != nullptr)
        {
            const char *imguiName = ImGui::GetKeyName(mainKey);
            if (imguiName != nullptr)
            {
                result += imguiName;
            }
        }

        return result;
    }

    //--------------------------------------------------------------------------

    bool ImKeyChordUtil::isValid(ImGuiKeyChord chord) const
    {
        const ImGuiKey mainKey = getMainKey(chord);
        if (mainKey == ImGuiKey_None || isModifierKey(mainKey))
        {
            return false;
        }

        // 只接受有效键盘按键（排除鼠标与手柄按键）
        return (mainKey >= ImGuiKey_Tab && mainKey <= ImGuiKey_KeypadEqual);
    }

    //--------------------------------------------------------------------------

    ImGuiKey ImKeyChordUtil::getMainKey(ImGuiKeyChord chord) const
    {
        return static_cast<ImGuiKey>(chord & ~ImGuiMod_Mask_);
    }

    //--------------------------------------------------------------------------

    ImGuiKeyChord ImKeyChordUtil::getMods(ImGuiKeyChord chord) const
    {
        return chord & ImGuiMod_Mask_;
    }

    //--------------------------------------------------------------------------

    int32_t ImKeyChordUtil::getModCount(ImGuiKeyChord chord) const
    {
        ImGuiKeyChord mods = getMods(chord);
        if ((mods & ImGuiMod_Shortcut) != 0)
        {
            mods = (mods & ~ImGuiMod_Shortcut) | (isMacOSXBehaviors() ? ImGuiMod_Super : ImGuiMod_Ctrl);
        }

        int32_t count = 0;
        if ((mods & ImGuiMod_Ctrl) != 0)  { ++count; }
        if ((mods & ImGuiMod_Shift) != 0) { ++count; }
        if ((mods & ImGuiMod_Alt) != 0)   { ++count; }
        if ((mods & ImGuiMod_Super) != 0) { ++count; }
        return count;
    }

    //--------------------------------------------------------------------------

    ImGuiKeyChord ImKeyChordUtil::capturePressedChord() const
    {
        if (ImGui::GetCurrentContext() == nullptr)
        {
            return ImGuiKey_None;
        }

        const ImGuiIO &io = ImGui::GetIO();
        const bool isMac = io.ConfigMacOSXBehaviors;

        for (int32_t rawKey = static_cast<int32_t>(ImGuiKey_Tab);
             rawKey <= static_cast<int32_t>(ImGuiKey_KeypadEqual);
             ++rawKey)
        {
            const ImGuiKey key = static_cast<ImGuiKey>(rawKey);
            if (isModifierKey(key) || mKeyToName.find(rawKey) == mKeyToName.end())
            {
                continue;
            }

            if (ImGui::IsKeyPressed(key, false))
            {
                ImGuiKeyChord mods = io.KeyMods & ImGuiMod_Mask_;
                // 将当前平台主修饰键归一化为 ImGuiMod_Shortcut，保证录制结果跨平台可持久化
                if (isMac)
                {
                    if ((mods & ImGuiMod_Super) != 0)
                    {
                        mods = (mods & ~ImGuiMod_Super) | ImGuiMod_Shortcut;
                    }
                }
                else
                {
                    if ((mods & ImGuiMod_Ctrl) != 0)
                    {
                        mods = (mods & ~ImGuiMod_Ctrl) | ImGuiMod_Shortcut;
                    }
                }
                return mods | key;
            }
        }

        return ImGuiKey_None;
    }

    //--------------------------------------------------------------------------

    T3D_INSTANTIATE_SINGLETON(ImKeyChordUtil)
}
