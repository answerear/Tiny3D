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


#include "ImShortcutManager.h"
#include "ImKeyChord.h"
#include "ImErrors.h"
#include <algorithm>


namespace Tiny3D
{
    namespace
    {
        bool isWindowScoped(ImShortcutScope scope)
        {
            return scope == ImShortcutScope::kWindowFocused
                || scope == ImShortcutScope::kWindowHovered;
        }

        struct ExecutingCommandGuard
        {
            TArray<ImCommandID> &stack;

            ExecutingCommandGuard(TArray<ImCommandID> &s, ImCommandID id)
                : stack(s)
            {
                stack.push_back(id);
            }

            ~ExecutingCommandGuard()
            {
                if (!stack.empty())
                {
                    stack.pop_back();
                }
            }
        };
    }

    //--------------------------------------------------------------------------

    ImGuiKeyChord ImShortcutManager::normalizeChord(ImGuiKeyChord chord)
    {
        if (chord == ImGuiKey_None)
        {
            return ImGuiKey_None;
        }

        if ((chord & ImGuiMod_Shortcut) != 0)
        {
            const bool isMac = (ImGui::GetCurrentContext() != nullptr)
                && ImGui::GetIO().ConfigMacOSXBehaviors;
            chord = (chord & ~ImGuiMod_Shortcut) | (isMac ? ImGuiMod_Super : ImGuiMod_Ctrl);
        }

        return chord;
    }

    //--------------------------------------------------------------------------

    bool ImShortcutManager::scopesConflict(ImShortcutScope lhsScope, uint32_t lhsWindowID,
        ImShortcutScope rhsScope, uint32_t rhsWindowID)
    {
        const bool lhsWindow = isWindowScoped(lhsScope);
        const bool rhsWindow = isWindowScoped(rhsScope);

        if (!lhsWindow && !rhsWindow)
        {
            // kGlobal 与 kGlobalPlaySafe 均参与全局桶仲裁，属于同一全局作用域
            return true;
        }

        if (lhsWindow && rhsWindow)
        {
            return lhsWindowID == rhsWindowID;
        }

        // 窗口局部作用域与全局作用域之间按分层仲裁，局部优先，不算同作用域冲突
        return false;
    }

    //--------------------------------------------------------------------------

    void ImShortcutManager::refreshDisplayShortcut(ImShortcutCommand &cmd) const
    {
        if (cmd.activeChord == ImGuiKey_None || ImKeyChordUtil::getInstancePtr() == nullptr)
        {
            cmd.displayShortcut.clear();
            return;
        }

        cmd.displayShortcut = IM_KEY_CHORD_UTIL.toDisplayString(cmd.activeChord);
    }

    //--------------------------------------------------------------------------

    const ImShortcutCommand *ImShortcutManager::findCommand(ImCommandID commandID, uint32_t contextWindowID) const
    {
        if (commandID == ImCommandID::kNone)
        {
            return nullptr;
        }

        for (const ImShortcutCommand &cmd : mCommands)
        {
            if (cmd.commandID == commandID && cmd.contextWindowID == contextWindowID)
            {
                return &cmd;
            }
        }

        return nullptr;
    }

    //--------------------------------------------------------------------------

    ImShortcutCommand *ImShortcutManager::findCommandMutable(ImCommandID commandID, uint32_t contextWindowID)
    {
        if (commandID == ImCommandID::kNone)
        {
            return nullptr;
        }

        for (ImShortcutCommand &cmd : mCommands)
        {
            if (cmd.commandID == commandID && cmd.contextWindowID == contextWindowID)
            {
                return &cmd;
            }
        }

        return nullptr;
    }

    //--------------------------------------------------------------------------

    TResult ImShortcutManager::registerCommand(const ImShortcutCommand &cmd)
    {
        if (cmd.commandID == ImCommandID::kNone)
        {
            IMGUI_LOG_ERROR("registerCommand failed: commandID is kNone (key='%s') !", cmd.commandKey.c_str());
            return IM_ERR_INVALID_PARAM;
        }

        if (cmd.commandKey.empty())
        {
            IMGUI_LOG_ERROR("registerCommand failed: commandKey is empty (id=%u) !",
                static_cast<uint32_t>(cmd.commandID));
            return IM_ERR_INVALID_PARAM;
        }

        if (cmd.canExecute == nullptr || cmd.execute == nullptr)
        {
            IMGUI_LOG_ERROR("registerCommand failed: missing callback for command '%s' !",
                cmd.commandKey.c_str());
            return IM_ERR_INVALID_PARAM;
        }

        const bool windowScoped = isWindowScoped(cmd.scope);
        if (windowScoped && cmd.contextWindowID == 0)
        {
            IMGUI_LOG_ERROR("registerCommand failed: window-scoped command '%s' requires non-zero contextWindowID !",
                cmd.commandKey.c_str());
            return IM_ERR_INVALID_PARAM;
        }
        if (!windowScoped && cmd.contextWindowID != 0)
        {
            IMGUI_LOG_ERROR("registerCommand failed: global command '%s' must use contextWindowID == 0 !",
                cmd.commandKey.c_str());
            return IM_ERR_INVALID_PARAM;
        }

        if (cmd.defaultChord != ImGuiKey_None
            && ImKeyChordUtil::getInstancePtr() != nullptr
            && !IM_KEY_CHORD_UTIL.isValid(cmd.defaultChord))
        {
            IMGUI_LOG_ERROR("registerCommand failed: invalid defaultChord for command '%s' !",
                cmd.commandKey.c_str());
            return IM_ERR_INVALID_PARAM;
        }

        // 检查重复与身份一致性：(commandID, contextWindowID) 不可重复；ID 与 key 必须一一对应
        for (const ImShortcutCommand &existing : mCommands)
        {
            if (existing.commandID == cmd.commandID && existing.contextWindowID == cmd.contextWindowID)
            {
                IMGUI_LOG_ERROR("registerCommand failed: duplicate (commandID=%u, contextWindowID=%u) for '%s' !",
                    static_cast<uint32_t>(cmd.commandID), cmd.contextWindowID, cmd.commandKey.c_str());
                return IM_ERR_INVALID_PARAM;
            }

            if (existing.commandID == cmd.commandID && existing.commandKey != cmd.commandKey)
            {
                IMGUI_LOG_ERROR("registerCommand failed: commandID %u already bound to key '%s', cannot bind '%s' !",
                    static_cast<uint32_t>(cmd.commandID), existing.commandKey.c_str(), cmd.commandKey.c_str());
                return IM_ERR_INVALID_PARAM;
            }

            if (existing.commandKey == cmd.commandKey && existing.commandID != cmd.commandID)
            {
                IMGUI_LOG_ERROR("registerCommand failed: commandKey '%s' already bound to ID %u, cannot bind %u !",
                    cmd.commandKey.c_str(),
                    static_cast<uint32_t>(existing.commandID),
                    static_cast<uint32_t>(cmd.commandID));
                return IM_ERR_INVALID_PARAM;
            }
        }

        ImShortcutCommand entry = cmd;
        entry.activeChord = entry.defaultChord;

        // 套用待生效的用户自定义覆写（保留 mPendingOverrides 以便同 key 的其他面板上下文注册时继续套用）
        const auto overrideItr = mPendingOverrides.find(entry.commandKey);
        if (overrideItr != mPendingOverrides.end())
        {
            if (overrideItr->second.empty())
            {
                entry.activeChord = ImGuiKey_None;
            }
            else if (ImKeyChordUtil::getInstancePtr() != nullptr)
            {
                const ImGuiKeyChord parsed = IM_KEY_CHORD_UTIL.parse(overrideItr->second);
                if (parsed != ImGuiKey_None)
                {
                    const auto conflicts = findConflicts(parsed, entry.scope, entry.contextWindowID, entry.commandKey);
                    if (conflicts.empty())
                    {
                        entry.activeChord = parsed;
                    }
                    else
                    {
                        IMGUI_LOG_WARNING("Ignored conflicting shortcut override '%s' for command '%s' in context %u (conflicts with '%s').",
                            overrideItr->second.c_str(), entry.commandKey.c_str(),
                            entry.contextWindowID, conflicts.front()->commandKey.c_str());
                    }
                }
                else
                {
                    IMGUI_LOG_WARNING("Ignored invalid shortcut override '%s' for command '%s'.",
                        overrideItr->second.c_str(), entry.commandKey.c_str());
                }
            }
        }

        // 若最终生效键位（含回退后的 defaultChord）仍与同作用域已有命令冲突，则解绑以避免歧义绑定
        if (entry.activeChord != ImGuiKey_None)
        {
            const auto conflicts = findConflicts(entry.activeChord, entry.scope, entry.contextWindowID, entry.commandKey);
            if (!conflicts.empty())
            {
                IMGUI_LOG_WARNING("Unbound conflicting default shortcut for command '%s' in context %u (conflicts with '%s').",
                    entry.commandKey.c_str(), entry.contextWindowID, conflicts.front()->commandKey.c_str());
                entry.activeChord = ImGuiKey_None;
            }
        }

        refreshDisplayShortcut(entry);
        mCommands.push_back(std::move(entry));
        mIndicesDirty = true;

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult ImShortcutManager::registerWindowShortcut(ImCommandID commandID, const String &commandKey,
        const String &category, const String &displayName,
        ImShortcutScope scope, uint32_t windowID, ImGuiKeyChord defaultChord,
        const ImShortcutCanExecuteCallback &canExecute,
        const ImShortcutExecuteCallback &execute,
        uint32_t flags)
    {
        ImShortcutCommand cmd;
        cmd.commandID = commandID;
        cmd.commandKey = commandKey;
        cmd.category = category;
        cmd.displayName = displayName;
        cmd.scope = scope;
        cmd.contextWindowID = windowID;
        cmd.flags = flags;
        cmd.defaultChord = defaultChord;
        cmd.canExecute = canExecute;
        cmd.execute = execute;
        return registerCommand(cmd);
    }

    //--------------------------------------------------------------------------

    void ImShortcutManager::unregisterCommand(ImCommandID commandID, uint32_t contextWindowID)
    {
        if (commandID == ImCommandID::kNone)
        {
            return;
        }

        const auto prevSize = mCommands.size();
        mCommands.erase(
            std::remove_if(mCommands.begin(), mCommands.end(),
                [commandID, contextWindowID](const ImShortcutCommand &cmd)
                {
                    return cmd.commandID == commandID && cmd.contextWindowID == contextWindowID;
                }),
            mCommands.end());

        if (mCommands.size() != prevSize)
        {
            mIndicesDirty = true;
        }
    }

    //--------------------------------------------------------------------------

    void ImShortcutManager::unregisterWindowShortcuts(uint32_t windowID)
    {
        if (windowID == 0)
        {
            return;
        }

        const auto prevSize = mCommands.size();
        mCommands.erase(
            std::remove_if(mCommands.begin(), mCommands.end(),
                [windowID](const ImShortcutCommand &cmd)
                {
                    return cmd.contextWindowID == windowID;
                }),
            mCommands.end());

        if (mCommands.size() != prevSize)
        {
            mIndicesDirty = true;
        }
    }

    //--------------------------------------------------------------------------

    const String &ImShortcutManager::getDisplayShortcut(ImCommandID commandID, uint32_t contextWindowID) const
    {
        const ImShortcutCommand *cmd = findCommand(commandID, contextWindowID);
        if (cmd == nullptr)
        {
            return mEmptyString;
        }
        return cmd->displayShortcut;
    }

    //--------------------------------------------------------------------------

    TResult ImShortcutManager::setCustomBinding(const String &commandKey, ImGuiKeyChord newChord)
    {
        if (commandKey.empty())
        {
            return IM_ERR_INVALID_PARAM;
        }

        if (newChord != ImGuiKey_None
            && ImKeyChordUtil::getInstancePtr() != nullptr
            && !IM_KEY_CHORD_UTIL.isValid(newChord))
        {
            return IM_ERR_INVALID_PARAM;
        }

        // 先搜集所有同 key 的上下文并逐一检查冲突，避免同一上下文出现歧义绑定
        TArray<size_t> matchedIndices;
        for (size_t i = 0; i < mCommands.size(); ++i)
        {
            if (mCommands[i].commandKey == commandKey)
            {
                matchedIndices.push_back(i);
            }
        }

        if (matchedIndices.empty())
        {
            return T3D_ERR_NOT_FOUND;
        }

        if (newChord != ImGuiKey_None)
        {
            for (size_t idx : matchedIndices)
            {
                const ImShortcutCommand &target = mCommands[idx];
                const auto conflicts = findConflicts(newChord, target.scope, target.contextWindowID, commandKey);
                if (!conflicts.empty())
                {
                    IMGUI_LOG_WARNING("setCustomBinding rejected: shortcut conflict for '%s' in context %u (conflicts with '%s').",
                        commandKey.c_str(), target.contextWindowID, conflicts.front()->commandKey.c_str());
                    return IM_ERR_FAIL;
                }
            }
        }

        bool allMatchDefault = true;
        for (size_t idx : matchedIndices)
        {
            ImShortcutCommand &target = mCommands[idx];
            target.activeChord = newChord;
            refreshDisplayShortcut(target);
            if (normalizeChord(target.activeChord) != normalizeChord(target.defaultChord))
            {
                allMatchDefault = false;
            }
        }

        if (allMatchDefault)
        {
            mPendingOverrides.erase(commandKey);
        }
        else
        {
            mPendingOverrides[commandKey] = (newChord == ImGuiKey_None || ImKeyChordUtil::getInstancePtr() == nullptr)
                ? String()
                : IM_KEY_CHORD_UTIL.toCanonicalString(newChord);
        }

        mIndicesDirty = true;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult ImShortcutManager::resetBinding(const String &commandKey)
    {
        if (commandKey.empty())
        {
            return IM_ERR_INVALID_PARAM;
        }

        TArray<size_t> matchedIndices;
        for (size_t i = 0; i < mCommands.size(); ++i)
        {
            if (mCommands[i].commandKey == commandKey)
            {
                matchedIndices.push_back(i);
            }
        }

        // 先校验该 commandKey 所有上下文的默认键位是否与同作用域其他命令冲突，任一冲突则整体拒绝修改
        for (size_t idx : matchedIndices)
        {
            const ImShortcutCommand &target = mCommands[idx];
            if (target.defaultChord != ImGuiKey_None)
            {
                const auto conflicts = findConflicts(target.defaultChord, target.scope, target.contextWindowID, commandKey);
                if (!conflicts.empty())
                {
                    IMGUI_LOG_WARNING("resetBinding rejected: default shortcut for '%s' conflicts with '%s' in context %u.",
                        commandKey.c_str(), conflicts.front()->commandKey.c_str(), target.contextWindowID);
                    return IM_ERR_FAIL;
                }
            }
        }

        mPendingOverrides.erase(commandKey);

        if (!matchedIndices.empty())
        {
            for (size_t idx : matchedIndices)
            {
                ImShortcutCommand &cmd = mCommands[idx];
                cmd.activeChord = cmd.defaultChord;
                refreshDisplayShortcut(cmd);
            }
            mIndicesDirty = true;
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void ImShortcutManager::resetAllBindings()
    {
        mPendingOverrides.clear();

        for (ImShortcutCommand &cmd : mCommands)
        {
            cmd.activeChord = cmd.defaultChord;
            refreshDisplayShortcut(cmd);
        }

        mIndicesDirty = true;
    }

    //--------------------------------------------------------------------------

    void ImShortcutManager::applyOverrides(const TUnorderedMap<String, String> &overrides)
    {
        TUnorderedMap<String, ImGuiKeyChord> validTargets;

        for (const auto &kv : overrides)
        {
            if (kv.first.empty())
            {
                continue;
            }

            if (kv.second.empty())
            {
                mPendingOverrides[kv.first] = String();
                validTargets[kv.first] = ImGuiKey_None;
            }
            else if (ImKeyChordUtil::getInstancePtr() != nullptr)
            {
                const ImGuiKeyChord parsed = IM_KEY_CHORD_UTIL.parse(kv.second);
                if (parsed != ImGuiKey_None)
                {
                    mPendingOverrides[kv.first] = kv.second;
                    validTargets[kv.first] = parsed;
                }
                else
                {
                    IMGUI_LOG_WARNING("applyOverrides: invalid chord '%s' for command '%s'.",
                        kv.second.c_str(), kv.first.c_str());
                }
            }
            else
            {
                IMGUI_LOG_WARNING("applyOverrides: ImKeyChordUtil is not initialized, skipped '%s'.",
                    kv.first.c_str());
            }
        }

        if (validTargets.empty() || mCommands.empty())
        {
            return;
        }

        struct AffectedEntry
        {
            size_t        index {0};
            ImGuiKeyChord previousChord {ImGuiKey_None};
        };

        TUnorderedMap<String, TArray<AffectedEntry>> affectedByKey;
        for (size_t i = 0; i < mCommands.size(); ++i)
        {
            const ImShortcutCommand &cmd = mCommands[i];
            if (validTargets.find(cmd.commandKey) != validTargets.end())
            {
                affectedByKey[cmd.commandKey].push_back({ i, cmd.activeChord });
            }
        }

        if (affectedByKey.empty())
        {
            return;
        }

        // 阶段 1：先将所有本次受影响的命令临时解绑，确保交换键位或“替换+解绑”组合不产生假冲突
        TArray<String> orderedKeys;
        orderedKeys.reserve(affectedByKey.size());
        for (const auto &kv : affectedByKey)
        {
            orderedKeys.push_back(kv.first);
            for (const AffectedEntry &entry : kv.second)
            {
                mCommands[entry.index].activeChord = ImGuiKey_None;
            }
        }
        std::sort(orderedKeys.begin(), orderedKeys.end());

        // 阶段 2：按确定顺序校验冲突并落位非空目标键位；冲突时回退原键位（若原键位仍冲突则保持解绑）
        for (const String &key : orderedKeys)
        {
            const ImGuiKeyChord desiredChord = validTargets[key];
            const TArray<AffectedEntry> &entries = affectedByKey[key];

            if (desiredChord != ImGuiKey_None)
            {
                bool hasConflict = false;
                for (const AffectedEntry &entry : entries)
                {
                    const ImShortcutCommand &target = mCommands[entry.index];
                    const auto conflicts = findConflicts(desiredChord, target.scope, target.contextWindowID, key);
                    if (!conflicts.empty())
                    {
                        IMGUI_LOG_WARNING("applyOverrides rejected: shortcut conflict for '%s' in context %u (conflicts with '%s').",
                            key.c_str(), target.contextWindowID, conflicts.front()->commandKey.c_str());
                        hasConflict = true;
                        break;
                    }
                }

                if (!hasConflict)
                {
                    for (const AffectedEntry &entry : entries)
                    {
                        mCommands[entry.index].activeChord = desiredChord;
                    }
                }
                else
                {
                    bool allMatchDefault = true;
                    ImGuiKeyChord preservedChord = ImGuiKey_None;
                    bool hasPreservedChord = false;

                    for (const AffectedEntry &entry : entries)
                    {
                        ImShortcutCommand &target = mCommands[entry.index];
                        if (entry.previousChord != ImGuiKey_None)
                        {
                            const auto prevConflicts = findConflicts(
                                entry.previousChord, target.scope, target.contextWindowID, key);
                            if (prevConflicts.empty())
                            {
                                target.activeChord = entry.previousChord;
                            }
                        }

                        if (normalizeChord(target.activeChord) != normalizeChord(target.defaultChord))
                        {
                            allMatchDefault = false;
                            if (!hasPreservedChord)
                            {
                                preservedChord = target.activeChord;
                                hasPreservedChord = true;
                            }
                        }
                    }

                    if (allMatchDefault)
                    {
                        mPendingOverrides.erase(key);
                    }
                    else
                    {
                        mPendingOverrides[key] = (preservedChord == ImGuiKey_None || ImKeyChordUtil::getInstancePtr() == nullptr)
                            ? String()
                            : IM_KEY_CHORD_UTIL.toCanonicalString(preservedChord);
                    }
                }
            }

            for (const AffectedEntry &entry : entries)
            {
                refreshDisplayShortcut(mCommands[entry.index]);
            }
        }

        mIndicesDirty = true;
    }

    //--------------------------------------------------------------------------

    void ImShortcutManager::collectOverrides(TUnorderedMap<String, String> &outOverrides) const
    {
        outOverrides.clear();

        // 先保留尚未注册的延迟覆写，避免未打开的面板丢失配置
        for (const auto &kv : mPendingOverrides)
        {
            outOverrides[kv.first] = kv.second;
        }

        for (const ImShortcutCommand &cmd : mCommands)
        {
            if (normalizeChord(cmd.activeChord) != normalizeChord(cmd.defaultChord))
            {
                outOverrides[cmd.commandKey] = (cmd.activeChord == ImGuiKey_None || ImKeyChordUtil::getInstancePtr() == nullptr)
                    ? String()
                    : IM_KEY_CHORD_UTIL.toCanonicalString(cmd.activeChord);
            }
            else
            {
                outOverrides.erase(cmd.commandKey);
            }
        }
    }

    //--------------------------------------------------------------------------

    TArray<const ImShortcutCommand *> ImShortcutManager::findConflicts(ImGuiKeyChord chord,
        ImShortcutScope scope, uint32_t contextWindowID, const String &excludeCommandKey) const
    {
        TArray<const ImShortcutCommand *> conflicts;

        if (chord == ImGuiKey_None)
        {
            return conflicts;
        }

        if (ImKeyChordUtil::getInstancePtr() != nullptr && !IM_KEY_CHORD_UTIL.isValid(chord))
        {
            return conflicts;
        }

        const ImGuiKeyChord targetNorm = normalizeChord(chord);

        for (const ImShortcutCommand &other : mCommands)
        {
            if (other.activeChord == ImGuiKey_None)
            {
                continue;
            }

            if (!excludeCommandKey.empty() && other.commandKey == excludeCommandKey)
            {
                continue;
            }

            if (normalizeChord(other.activeChord) != targetNorm)
            {
                continue;
            }

            if (scopesConflict(scope, contextWindowID, other.scope, other.contextWindowID))
            {
                conflicts.push_back(&other);
            }
        }

        return conflicts;
    }

    //--------------------------------------------------------------------------

    bool ImShortcutManager::queryCommandEnabled(const ImShortcutCommand &cmd) const
    {
        if (cmd.canExecute == nullptr || cmd.execute == nullptr)
        {
            return false;
        }
        return cmd.canExecute();
    }

    //--------------------------------------------------------------------------

    bool ImShortcutManager::executeCommand(const ImShortcutCommand &cmd)
    {
        const ImCommandID id = cmd.commandID;

        // 拒绝同一命令的递归派发
        if (std::find(mExecutingCommands.begin(), mExecutingCommands.end(), id) != mExecutingCommands.end())
        {
            IMGUI_LOG_WARNING("Recursive execution blocked for command '%s' (id=%u) !",
                cmd.commandKey.c_str(), static_cast<uint32_t>(id));
            return false;
        }

        // 复制回调，防止执行期间表变动导致引用失效
        ImShortcutCanExecuteCallback canExec = cmd.canExecute;
        ImShortcutExecuteCallback exec = cmd.execute;

        if (canExec == nullptr || exec == nullptr || !canExec())
        {
            return false;
        }

        ExecutingCommandGuard guard(mExecutingCommands, id);
        exec();
        return true;
    }

    //--------------------------------------------------------------------------

    bool ImShortcutManager::canExecute(ImCommandID commandID, uint32_t contextWindowID) const
    {
        const ImShortcutCommand *cmd = findCommand(commandID, contextWindowID);
        if (cmd == nullptr)
        {
            return false;
        }
        return queryCommandEnabled(*cmd);
    }

    //--------------------------------------------------------------------------

    bool ImShortcutManager::execute(ImCommandID commandID, uint32_t contextWindowID)
    {
        const ImShortcutCommand *cmd = findCommand(commandID, contextWindowID);
        if (cmd == nullptr)
        {
            return false;
        }
        return executeCommand(*cmd);
    }

    //--------------------------------------------------------------------------

    bool ImShortcutManager::isChordTriggered(const ImShortcutCommand &cmd) const
    {
        if (cmd.activeChord == ImGuiKey_None || ImGui::GetCurrentContext() == nullptr)
        {
            return false;
        }

        const bool allowRepeat = (cmd.flags & kShortcutFlagAllowRepeat) != 0;
        if (!allowRepeat)
        {
            return ImGui::IsKeyChordPressed(cmd.activeChord);
        }

        const ImGuiIO &io = ImGui::GetIO();
        ImGuiKeyChord fixedChord = cmd.activeChord;
        if ((fixedChord & ImGuiMod_Shortcut) != 0)
        {
            fixedChord = (fixedChord & ~ImGuiMod_Shortcut)
                | (io.ConfigMacOSXBehaviors ? ImGuiMod_Super : ImGuiMod_Ctrl);
        }

        const ImGuiKeyChord expectedMods = fixedChord & ImGuiMod_Mask_;
        const ImGuiKey mainKey = static_cast<ImGuiKey>(fixedChord & ~ImGuiMod_Mask_);
        return (mainKey != ImGuiKey_None)
            && (io.KeyMods == expectedMods)
            && ImGui::IsKeyPressed(mainKey, true);
    }

    //--------------------------------------------------------------------------

    bool ImShortcutManager::canTriggerInContext(const ImShortcutCommand &cmd,
        const ImShortcutFrameContext &ctx) const
    {
        const ImGuiKeyChord mods = cmd.activeChord & ImGuiMod_Mask_;

        // 文本输入保护：默认阻断全部快捷键，仅允许带 AllowInTextInput 且含 Ctrl/Cmd 的命令穿透
        if (ctx.isTextInputActive)
        {
            const bool allowInText = (cmd.flags & kShortcutFlagAllowInTextInput) != 0;
            const bool isMac = (ImGui::GetCurrentContext() != nullptr)
                && ImGui::GetIO().ConfigMacOSXBehaviors;
            const ImGuiKeyChord primaryMask = isMac
                ? (ImGuiMod_Shortcut | ImGuiMod_Super)
                : (ImGuiMod_Shortcut | ImGuiMod_Ctrl);
            if (!allowInText || (mods & primaryMask) == 0)
            {
                return false;
            }
        }

        // 右键漫游保护：屏蔽不带 Ctrl/Cmd/Alt 修饰键的单键命令（除非显式标 AllowDuringRmb）
        if (ctx.isRightMouseDown)
        {
            const bool allowDuringRmb = (cmd.flags & kShortcutFlagAllowDuringRmb) != 0;
            const bool hasNonShiftMod = (mods & (ImGuiMod_Shortcut | ImGuiMod_Ctrl | ImGuiMod_Alt | ImGuiMod_Super)) != 0;
            if (!allowDuringRmb && !hasNonShiftMod)
            {
                return false;
            }
        }

        return true;
    }

    //--------------------------------------------------------------------------

    void ImShortcutManager::rebuildSortedIndices()
    {
        mSortedIndices.resize(mCommands.size());
        for (size_t i = 0; i < mCommands.size(); ++i)
        {
            mSortedIndices[i] = i;
        }

        if (ImKeyChordUtil::getInstancePtr() != nullptr)
        {
            std::stable_sort(mSortedIndices.begin(), mSortedIndices.end(),
                [this](size_t lhs, size_t rhs)
                {
                    return IM_KEY_CHORD_UTIL.getModCount(mCommands[lhs].activeChord)
                         > IM_KEY_CHORD_UTIL.getModCount(mCommands[rhs].activeChord);
                });
        }

        mIndicesDirty = false;
    }

    //--------------------------------------------------------------------------

    ImShortcutManager::MatchResult ImShortcutManager::tryMatchBucket(const ImShortcutFrameContext &ctx,
        ImShortcutScope targetScope, uint32_t targetWindowID)
    {
        for (size_t idx : mSortedIndices)
        {
            const ImShortcutCommand &cmd = mCommands[idx];
            if (cmd.scope != targetScope || cmd.contextWindowID != targetWindowID)
            {
                continue;
            }

            if (cmd.activeChord == ImGuiKey_None)
            {
                continue;
            }

            if (!isChordTriggered(cmd))
            {
                continue;
            }

            // 按键已归属到当前桶；被上下文或 canExecute 拒绝时返回 kBlocked，阻止继续向低优先级桶回退
            if (!canTriggerInContext(cmd, ctx))
            {
                return MatchResult::kBlocked;
            }

            return execute(cmd.commandID, cmd.contextWindowID)
                ? MatchResult::kDispatched
                : MatchResult::kBlocked;
        }

        return MatchResult::kMiss;
    }

    //--------------------------------------------------------------------------

    ImShortcutManager::MatchResult ImShortcutManager::tryMatchGlobalBucket(const ImShortcutFrameContext &ctx,
        bool playSafeOnly)
    {
        for (size_t idx : mSortedIndices)
        {
            const ImShortcutCommand &cmd = mCommands[idx];
            if (playSafeOnly)
            {
                if (cmd.scope != ImShortcutScope::kGlobalPlaySafe || cmd.contextWindowID != 0)
                {
                    continue;
                }
            }
            else
            {
                if ((cmd.scope != ImShortcutScope::kGlobal && cmd.scope != ImShortcutScope::kGlobalPlaySafe)
                    || cmd.contextWindowID != 0)
                {
                    continue;
                }
            }

            if (cmd.activeChord == ImGuiKey_None)
            {
                continue;
            }

            if (!isChordTriggered(cmd))
            {
                continue;
            }

            if (!canTriggerInContext(cmd, ctx))
            {
                return MatchResult::kBlocked;
            }

            return execute(cmd.commandID, cmd.contextWindowID)
                ? MatchResult::kDispatched
                : MatchResult::kBlocked;
        }

        return MatchResult::kMiss;
    }

    //--------------------------------------------------------------------------

    bool ImShortcutManager::processShortcuts(const ImShortcutFrameContext &ctx)
    {
        if (mIndicesDirty)
        {
            rebuildSortedIndices();
        }

        if (ctx.isRecordingShortcut || ctx.isModalOrPopupOpen)
        {
            return false;
        }

        if (ctx.isPlayGameInputActive)
        {
            return tryMatchGlobalBucket(ctx, true) == MatchResult::kDispatched;
        }

        // 1. 聚焦窗口局部快捷键
        if (ctx.focusedWindowID != 0)
        {
            const MatchResult res = tryMatchBucket(ctx, ImShortcutScope::kWindowFocused, ctx.focusedWindowID);
            if (res == MatchResult::kDispatched)
            {
                return true;
            }
            if (res == MatchResult::kBlocked)
            {
                return false;
            }
        }

        // 2. 悬停窗口局部快捷键（若聚焦在某窗口，其 kWindowHovered 命令同样命中）
        if (ctx.hoveredWindowID != 0)
        {
            const MatchResult res = tryMatchBucket(ctx, ImShortcutScope::kWindowHovered, ctx.hoveredWindowID);
            if (res == MatchResult::kDispatched)
            {
                return true;
            }
            if (res == MatchResult::kBlocked)
            {
                return false;
            }
        }

        if (ctx.focusedWindowID != 0 && ctx.focusedWindowID != ctx.hoveredWindowID)
        {
            const MatchResult res = tryMatchBucket(ctx, ImShortcutScope::kWindowHovered, ctx.focusedWindowID);
            if (res == MatchResult::kDispatched)
            {
                return true;
            }
            if (res == MatchResult::kBlocked)
            {
                return false;
            }
        }

        // 3. 全局快捷键（含 kGlobal 与 kGlobalPlaySafe，联合按修饰键降序遍历）
        return tryMatchGlobalBucket(ctx, false) == MatchResult::kDispatched;
    }

    //--------------------------------------------------------------------------

    T3D_INSTANTIATE_SINGLETON(ImShortcutManager)
}
