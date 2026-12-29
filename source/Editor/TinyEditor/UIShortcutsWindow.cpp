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


#include "UIShortcutsWindow.h"
#include "EditorApp.h"
#include "UIEditorWidgetID.h"
#include <algorithm>
#include <cctype>
#include <cfloat>


namespace Tiny3D
{
    NS_BEGIN(Editor)

    namespace
    {
        constexpr const char *kAllCategoryLabel = "All";

        bool isCommandConflictTarget(const TArray<String> &conflictKeys, const String &commandKey)
        {
            return std::find(conflictKeys.begin(), conflictKeys.end(), commandKey) != conflictKeys.end();
        }
    }

    //--------------------------------------------------------------------------

    TResult UIShortcutsWindow::onCreate()
    {
        setVisible(false);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void UIShortcutsWindow::onDestroy()
    {
        cancelRecording();
        clearConflict();
        ImWindow::onDestroy();
    }

    //--------------------------------------------------------------------------

    void UIShortcutsWindow::show()
    {
        cancelRecording();
        clearConflict();
        mFocusOnShow = true;
        setVisible(true);
    }

    //--------------------------------------------------------------------------

    bool UIShortcutsWindow::onGUIBegin()
    {
        ImGui::SetNextWindowSize(ImVec2(760.0f, 480.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSizeConstraints(ImVec2(580.0f, 320.0f), ImVec2(FLT_MAX, FLT_MAX));

        PushWidgetID();
        if (!ImGui::Begin(getName().c_str(), &mVisible,
            ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse))
        {
            cancelRecording();
            clearConflict();
            ImGui::End();
            PopWidgetID();
            return false;
        }

        if (!mVisible)
        {
            cancelRecording();
            clearConflict();
        }

        if (mFocusOnShow)
        {
            ImGui::SetWindowFocus();
            mFocusOnShow = false;
        }

        updateFocusAndHoverState();

        return true;
    }

    //--------------------------------------------------------------------------

    void UIShortcutsWindow::onGUI()
    {
        if (ImShortcutManager::getInstancePtr() == nullptr || ImKeyChordUtil::getInstancePtr() == nullptr)
        {
            ImGui::TextUnformatted("Shortcut manager is not initialized.");
            return;
        }

        // 窗口失焦时自动取消录制，避免切到其他面板时误吞按键
        if (mIsRecording && !ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))
        {
            cancelRecording();
        }

        // 录制按键输入（在绘制按钮前处理，确保跳过激活当帧）
        if (mIsRecording)
        {
            if (mSkipCaptureFrame)
            {
                mSkipCaptureFrame = false;
            }
            else
            {
                processRecordingInput();
            }
        }

        const TArray<ImShortcutCommand> &commands = IM_SHORTCUT_MGR.getAllCommands();

        // 动态收集并排序分类列表（默认首项为 All）
        TArray<String> categories;
        categories.push_back(kAllCategoryLabel);
        for (const ImShortcutCommand &cmd : commands)
        {
            const String &cat = cmd.category.empty() ? String("General") : cmd.category;
            if (std::find(categories.begin(), categories.end(), cat) == categories.end())
            {
                categories.push_back(cat);
            }
        }
        if (categories.size() > 2)
        {
            std::sort(categories.begin() + 1, categories.end());
        }

        if (std::find(categories.begin(), categories.end(), mSelectedCategory) == categories.end())
        {
            mSelectedCategory = kAllCategoryLabel;
        }

        // 统计覆写数量（含尚未注册的延迟覆写）
        TUnorderedMap<String, String> currentOverrides;
        IM_SHORTCUT_MGR.collectOverrides(currentOverrides);
        const size_t overrideCount = currentOverrides.size();

        drawToolbar(categories, overrideCount > 0);

        ImGui::Spacing();

        // 过滤并按 Category -> Command -> Scope 稳定排序
        const String lowerQuery = toLowerCopy(String(mSearchBuffer));
        TArray<size_t> visibleIndices;
        visibleIndices.reserve(commands.size());

        for (size_t i = 0; i < commands.size(); ++i)
        {
            if (matchesFilter(commands[i], mSelectedCategory, lowerQuery))
            {
                visibleIndices.push_back(i);
            }
        }

        std::stable_sort(visibleIndices.begin(), visibleIndices.end(),
            [&commands](size_t lhs, size_t rhs)
            {
                const ImShortcutCommand &a = commands[lhs];
                const ImShortcutCommand &b = commands[rhs];
                if (a.category != b.category)
                {
                    return a.category < b.category;
                }
                if (a.displayName != b.displayName)
                {
                    return a.displayName < b.displayName;
                }
                if (a.scope != b.scope)
                {
                    return static_cast<uint8_t>(a.scope) < static_cast<uint8_t>(b.scope);
                }
                return a.contextWindowID < b.contextWindowID;
            });

        drawShortcutsTable(visibleIndices);
        drawStatusBar(visibleIndices.size(), commands.size(), overrideCount);
    }

    //--------------------------------------------------------------------------

    void UIShortcutsWindow::drawToolbar(const TArray<String> &categories, bool hasOverrides)
    {
        const ImGuiStyle &style = ImGui::GetStyle();
        const float resetBtnWidth = ImGui::CalcTextSize("Reset All to Defaults").x + style.FramePadding.x * 2.0f + 8.0f;
        const float categoryComboWidth = 150.0f;
        const bool hasSearchText = (mSearchBuffer[0] != '\0');
        const float clearBtnWidth = hasSearchText ? (ImGui::CalcTextSize("X").x + style.FramePadding.x * 2.0f + style.ItemSpacing.x) : 0.0f;

        const float availWidth = ImGui::GetContentRegionAvail().x;
        float searchWidth = availWidth - categoryComboWidth - resetBtnWidth - clearBtnWidth - style.ItemSpacing.x * 2.0f;
        if (searchWidth < 140.0f)
        {
            searchWidth = 140.0f;
        }

        ImGui::PushItemWidth(searchWidth);
        if (ImGui::InputTextWithHint("##ShortcutSearch", "Search commands, categories, or shortcuts...",
            mSearchBuffer, sizeof(mSearchBuffer)))
        {
            cancelRecording();
            clearConflict();
        }
        ImGui::PopItemWidth();

        if (hasSearchText)
        {
            ImGui::SameLine();
            if (ImGui::Button("X##ClearShortcutSearch"))
            {
                mSearchBuffer[0] = '\0';
                cancelRecording();
                clearConflict();
            }
        }

        ImGui::SameLine();
        ImGui::PushItemWidth(categoryComboWidth);
        if (ImGui::BeginCombo("##ShortcutCategoryFilter", mSelectedCategory.c_str()))
        {
            for (const String &cat : categories)
            {
                const bool selected = (cat == mSelectedCategory);
                if (ImGui::Selectable(cat.c_str(), selected))
                {
                    mSelectedCategory = cat;
                    cancelRecording();
                    clearConflict();
                }
                if (selected)
                {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
        ImGui::PopItemWidth();

        ImGui::SameLine();
        ImGui::BeginDisabled(!hasOverrides);
        if (ImGui::Button("Reset All to Defaults", ImVec2(resetBtnWidth, 0.0f)))
        {
            cancelRecording();
            clearConflict();
            IM_SHORTCUT_MGR.resetAllBindings();
            persistOverrides();
        }
        ImGui::EndDisabled();
    }

    //--------------------------------------------------------------------------

    void UIShortcutsWindow::drawShortcutsTable(const TArray<size_t> &visibleIndices)
    {
        const TArray<ImShortcutCommand> &commands = IM_SHORTCUT_MGR.getAllCommands();
        const ImSemanticPalette &palette = ImTheme::getPalette();

        // 为底部状态栏预留空间
        const float footerHeight = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y * 2.0f;
        const ImVec2 tableSize(0.0f, -footerHeight);

        const ImGuiTableFlags tableFlags =
            ImGuiTableFlags_Borders
            | ImGuiTableFlags_RowBg
            | ImGuiTableFlags_Resizable
            | ImGuiTableFlags_ScrollY
            | ImGuiTableFlags_SizingStretchProp;

        if (!ImGui::BeginTable("##ShortcutsTable", 5, tableFlags, tableSize))
        {
            return;
        }

        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Category", ImGuiTableColumnFlags_WidthStretch, 0.14f);
        ImGui::TableSetupColumn("Command",  ImGuiTableColumnFlags_WidthStretch, 0.24f);
        ImGui::TableSetupColumn("Scope",    ImGuiTableColumnFlags_WidthStretch, 0.20f);
        ImGui::TableSetupColumn("Shortcut", ImGuiTableColumnFlags_WidthStretch, 0.32f);
        ImGui::TableSetupColumn("Reset",    ImGuiTableColumnFlags_WidthFixed,   68.0f);
        ImGui::TableHeadersRow();

        // 延迟执行的单行操作（避免在表格迭代中产生嵌套状态变更）
        String pendingResetKey;
        uint32_t pendingResetWindowID = 0;
        bool triggerReset = false;
        bool triggerResolveReplace = false;
        bool triggerResolveCancel = false;

        const ImU32 conflictRowBg = ImGui::GetColorU32(ImVec4(
            palette.logWarning.x, palette.logWarning.y, palette.logWarning.z, 0.24f));
        const ImU32 relatedConflictRowBg = ImGui::GetColorU32(ImVec4(
            palette.logWarning.x, palette.logWarning.y, palette.logWarning.z, 0.12f));

        for (size_t idx : visibleIndices)
        {
            if (idx >= commands.size())
            {
                continue;
            }

            const ImShortcutCommand &cmd = commands[idx];
            const bool isRowRecording = mIsRecording
                && (cmd.commandKey == mRecordingCommandKey)
                && (cmd.contextWindowID == mRecordingContextWindowID);
            const bool isRowConflictTarget = mPendingConflict.active
                && (cmd.commandKey == mPendingConflict.targetCommandKey)
                && (cmd.contextWindowID == mPendingConflict.targetContextWindowID);
            const bool isRowConflictPeer = mPendingConflict.active
                && !isRowConflictTarget
                && isCommandConflictTarget(mPendingConflict.conflictCommandKeys, cmd.commandKey);
            const bool isDefault = isDefaultBinding(cmd);

            ImGui::TableNextRow();
            ImGui::PushID(static_cast<int>(idx));

            if (isRowConflictTarget)
            {
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, conflictRowBg);
            }
            else if (isRowConflictPeer)
            {
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, relatedConflictRowBg);
            }

            // Column 0: Category
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(cmd.category.empty() ? "General" : cmd.category.c_str());

            // Column 1: Command
            ImGui::TableSetColumnIndex(1);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(cmd.displayName.empty() ? cmd.commandKey.c_str() : cmd.displayName.c_str());
            if (ImGui::IsItemHovered())
            {
                ImGui::BeginTooltip();
                ImGui::Text("Key: %s", cmd.commandKey.c_str());
                const String defaultDisplay = (cmd.defaultChord == ImGuiKey_None)
                    ? String("Unbound")
                    : IM_KEY_CHORD_UTIL.toDisplayString(cmd.defaultChord);
                ImGui::Text("Default: %s", defaultDisplay.c_str());
                ImGui::EndTooltip();
            }

            // Column 2: Scope
            ImGui::TableSetColumnIndex(2);
            ImGui::AlignTextToFramePadding();
            const String scopeLabel = formatScopeLabel(cmd.scope, cmd.contextWindowID);
            ImGui::TextUnformatted(scopeLabel.c_str());

            // Column 3: Shortcut (Normal / Recording / Conflict Resolution)
            ImGui::TableSetColumnIndex(3);
            if (isRowConflictTarget)
            {
                const String pendingLabel = IM_KEY_CHORD_UTIL.toDisplayString(mPendingConflict.pendingChord);
                ImGui::PushStyleColor(ImGuiCol_Text, palette.logWarning);
                ImGui::Text("%s (Conflict)", pendingLabel.c_str());
                ImGui::PopStyleColor();

                if (ImGui::IsItemHovered())
                {
                    ImGui::BeginTooltip();
                    ImGui::Text("Conflicts with: %s", mPendingConflict.conflictSummary.c_str());
                    ImGui::EndTooltip();
                }

                if (ImGui::SmallButton("Replace & Unbind"))
                {
                    triggerResolveReplace = true;
                }
                if (ImGui::IsItemHovered())
                {
                    ImGui::BeginTooltip();
                    ImGui::Text("Bind '%s' here and unbind: %s",
                        pendingLabel.c_str(), mPendingConflict.conflictSummary.c_str());
                    ImGui::EndTooltip();
                }

                ImGui::SameLine();
                if (ImGui::SmallButton("Cancel"))
                {
                    triggerResolveCancel = true;
                }
            }
            else if (isRowRecording)
            {
                ImGui::PushStyleColor(ImGuiCol_Button, palette.selectionFocused);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, palette.selectionFocused);
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, palette.selectionFocused);
                if (ImGui::Button("Press any key... (Esc / Backspace)##RecordBtn", ImVec2(-FLT_MIN, 0.0f)))
                {
                    cancelRecording();
                }
                ImGui::PopStyleColor(3);

                if (ImGui::IsItemHovered())
                {
                    ImGui::BeginTooltip();
                    ImGui::TextUnformatted("Press any key... (Esc to cancel, Backspace to unbind)");
                    ImGui::EndTooltip();
                }
            }
            else
            {
                const bool isUnbound = cmd.displayShortcut.empty();
                const char *buttonText = isUnbound ? "Unbound" : cmd.displayShortcut.c_str();
                char buttonLabel[160] = { 0 };
                snprintf(buttonLabel, sizeof(buttonLabel) - 1, "%s##ShortcutBtn", buttonText);

                int pushedColorCount = 0;
                if (isUnbound)
                {
                    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                    ++pushedColorCount;
                }
                else if (!isDefault)
                {
                    ImGui::PushStyleColor(ImGuiCol_Text, palette.prefabText);
                    ++pushedColorCount;
                }

                if (ImGui::Button(buttonLabel, ImVec2(-FLT_MIN, 0.0f)))
                {
                    beginRecording(cmd.commandKey, cmd.contextWindowID);
                }

                if (pushedColorCount > 0)
                {
                    ImGui::PopStyleColor(pushedColorCount);
                }

                if (ImGui::IsItemHovered())
                {
                    ImGui::BeginTooltip();
                    ImGui::TextUnformatted("Click to record a new shortcut.");
                    ImGui::EndTooltip();
                }
            }

            // Column 4: Reset
            ImGui::TableSetColumnIndex(4);
            ImGui::BeginDisabled(isDefault);
            if (ImGui::Button("Reset##RowReset", ImVec2(-FLT_MIN, 0.0f)))
            {
                triggerReset = true;
                pendingResetKey = cmd.commandKey;
                pendingResetWindowID = cmd.contextWindowID;
            }
            ImGui::EndDisabled();

            ImGui::PopID();
        }

        ImGui::EndTable();

        if (triggerResolveReplace)
        {
            resolveConflictReplace();
        }
        else if (triggerResolveCancel)
        {
            clearConflict();
        }
        else if (triggerReset && !pendingResetKey.empty())
        {
            cancelRecording();
            clearConflict();

            // 查找默认键位并通过统一冲突检查路径恢复，防止同一上下文出现歧义绑定
            ImGuiKeyChord defaultChord = ImGuiKey_None;
            for (const ImShortcutCommand &c : IM_SHORTCUT_MGR.getAllCommands())
            {
                if (c.commandKey == pendingResetKey && c.contextWindowID == pendingResetWindowID)
                {
                    defaultChord = c.defaultChord;
                    break;
                }
            }
            tryApplyBinding(pendingResetKey, pendingResetWindowID, defaultChord, true);
        }
    }

    //--------------------------------------------------------------------------

    void UIShortcutsWindow::drawStatusBar(size_t visibleCount, size_t totalCount, size_t overrideCount)
    {
        const ImSemanticPalette &palette = ImTheme::getPalette();
        ImGui::Separator();

        if (mPendingConflict.active)
        {
            const String pendingDisplay = IM_KEY_CHORD_UTIL.toDisplayString(mPendingConflict.pendingChord);
            ImGui::PushStyleColor(ImGuiCol_Text, palette.logWarning);
            ImGui::Text("Conflict: '%s' is already bound to %s. Use Replace & Unbind or Cancel.",
                pendingDisplay.c_str(), mPendingConflict.conflictSummary.c_str());
            ImGui::PopStyleColor();
        }
        else if (mIsRecording)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, palette.prefabText);
            ImGui::TextUnformatted("Recording: Press any key... (Esc to cancel, Backspace to unbind)");
            ImGui::PopStyleColor();
        }
        else
        {
            ImGui::TextDisabled("Showing %zu / %zu commands  |  %zu customized",
                visibleCount, totalCount, overrideCount);
        }
    }

    //--------------------------------------------------------------------------

    void UIShortcutsWindow::beginRecording(const String &commandKey, uint32_t contextWindowID)
    {
        clearConflict();
        mIsRecording = true;
        mSkipCaptureFrame = true;
        mRecordingCommandKey = commandKey;
        mRecordingContextWindowID = contextWindowID;
    }

    //--------------------------------------------------------------------------

    void UIShortcutsWindow::cancelRecording()
    {
        mIsRecording = false;
        mSkipCaptureFrame = false;
        mRecordingCommandKey.clear();
        mRecordingContextWindowID = 0;
    }

    //--------------------------------------------------------------------------

    void UIShortcutsWindow::processRecordingInput()
    {
        const ImGuiKeyChord captured = IM_KEY_CHORD_UTIL.capturePressedChord();
        if (captured == ImGuiKey_None)
        {
            return;
        }

        const ImGuiKey mainKey = IM_KEY_CHORD_UTIL.getMainKey(captured);
        const ImGuiKeyChord mods = IM_KEY_CHORD_UTIL.getMods(captured);

        // 纯 Escape 取消录制
        if (mainKey == ImGuiKey_Escape && mods == ImGuiMod_None)
        {
            cancelRecording();
            return;
        }

        const String targetKey = mRecordingCommandKey;
        const uint32_t targetWindowID = mRecordingContextWindowID;
        cancelRecording();

        // 纯 Backspace 解绑当前命令
        if (mainKey == ImGuiKey_Backspace && mods == ImGuiMod_None)
        {
            const TResult ret = IM_SHORTCUT_MGR.setCustomBinding(targetKey, ImGuiKey_None);
            if (T3D_SUCCEEDED(ret))
            {
                persistOverrides();
            }
            return;
        }

        tryApplyBinding(targetKey, targetWindowID, captured, false);
    }

    //--------------------------------------------------------------------------

    void UIShortcutsWindow::clearConflict()
    {
        mPendingConflict = PendingConflict{};
    }

    //--------------------------------------------------------------------------

    void UIShortcutsWindow::tryApplyBinding(const String &commandKey, uint32_t contextWindowID,
        ImGuiKeyChord newChord, bool isResetAction)
    {
        if (commandKey.empty())
        {
            return;
        }

        // 若新键位与当前键位一致，直接结束
        if (!isResetAction)
        {
            const String newCanonical = (newChord == ImGuiKey_None)
                ? String()
                : IM_KEY_CHORD_UTIL.toCanonicalString(newChord);
            for (const ImShortcutCommand &cmd : IM_SHORTCUT_MGR.getAllCommands())
            {
                if (cmd.commandKey == commandKey && cmd.contextWindowID == contextWindowID)
                {
                    const String curCanonical = (cmd.activeChord == ImGuiKey_None)
                        ? String()
                        : IM_KEY_CHORD_UTIL.toCanonicalString(cmd.activeChord);
                    if (newCanonical == curCanonical)
                    {
                        clearConflict();
                        return;
                    }
                    break;
                }
            }
        }

        if (isResetAction)
        {
            TArray<String> conflictKeys;
            String conflictSummary;
            ImGuiKeyChord firstConflictChord = ImGuiKey_None;
            collectResetConflictsForKey(commandKey, conflictKeys, conflictSummary, firstConflictChord);

            if (!conflictKeys.empty())
            {
                mPendingConflict.active = true;
                mPendingConflict.isResetAction = true;
                mPendingConflict.targetCommandKey = commandKey;
                mPendingConflict.targetContextWindowID = contextWindowID;
                mPendingConflict.pendingChord = (newChord != ImGuiKey_None) ? newChord : firstConflictChord;
                mPendingConflict.conflictCommandKeys = std::move(conflictKeys);
                mPendingConflict.conflictSummary = std::move(conflictSummary);
                return;
            }

            const TResult ret = IM_SHORTCUT_MGR.resetBinding(commandKey);
            if (T3D_SUCCEEDED(ret))
            {
                persistOverrides();
                clearConflict();
            }
        }
        else
        {
            if (newChord != ImGuiKey_None)
            {
                TArray<String> conflictKeys;
                String conflictSummary;
                collectConflictsForKey(commandKey, newChord, conflictKeys, conflictSummary);

                if (!conflictKeys.empty())
                {
                    mPendingConflict.active = true;
                    mPendingConflict.isResetAction = false;
                    mPendingConflict.targetCommandKey = commandKey;
                    mPendingConflict.targetContextWindowID = contextWindowID;
                    mPendingConflict.pendingChord = newChord;
                    mPendingConflict.conflictCommandKeys = std::move(conflictKeys);
                    mPendingConflict.conflictSummary = std::move(conflictSummary);
                    return;
                }
            }

            const TResult ret = IM_SHORTCUT_MGR.setCustomBinding(commandKey, newChord);
            if (T3D_SUCCEEDED(ret))
            {
                persistOverrides();
                clearConflict();
            }
        }
    }

    //--------------------------------------------------------------------------

    void UIShortcutsWindow::resolveConflictReplace()
    {
        if (!mPendingConflict.active)
        {
            return;
        }

        const PendingConflict conflict = mPendingConflict;
        clearConflict();

        // 先解绑所有冲突命令，再应用目标绑定，保证同一上下文不出现歧义绑定
        for (const String &conflictKey : conflict.conflictCommandKeys)
        {
            IM_SHORTCUT_MGR.setCustomBinding(conflictKey, ImGuiKey_None);
        }

        if (conflict.isResetAction)
        {
            const TResult ret = IM_SHORTCUT_MGR.resetBinding(conflict.targetCommandKey);
            if (T3D_SUCCEEDED(ret))
            {
                persistOverrides();
            }
        }
        else
        {
            const TResult ret = IM_SHORTCUT_MGR.setCustomBinding(conflict.targetCommandKey, conflict.pendingChord);
            if (T3D_SUCCEEDED(ret))
            {
                persistOverrides();
            }
        }
    }

    //--------------------------------------------------------------------------

    void UIShortcutsWindow::collectConflictsForKey(const String &commandKey, ImGuiKeyChord chord,
        TArray<String> &outConflictKeys, String &outSummary) const
    {
        outConflictKeys.clear();
        outSummary.clear();

        if (chord == ImGuiKey_None)
        {
            return;
        }

        const TArray<ImShortcutCommand> &commands = IM_SHORTCUT_MGR.getAllCommands();
        for (const ImShortcutCommand &target : commands)
        {
            if (target.commandKey != commandKey)
            {
                continue;
            }

            const auto conflicts = IM_SHORTCUT_MGR.findConflicts(
                chord, target.scope, target.contextWindowID, commandKey);
            for (const ImShortcutCommand *other : conflicts)
            {
                if (other == nullptr || other->commandKey.empty())
                {
                    continue;
                }

                if (std::find(outConflictKeys.begin(), outConflictKeys.end(), other->commandKey)
                    == outConflictKeys.end())
                {
                    outConflictKeys.push_back(other->commandKey);

                    if (!outSummary.empty())
                    {
                        outSummary += ", ";
                    }
                    if (!other->category.empty())
                    {
                        outSummary += other->category;
                        outSummary += " / ";
                    }
                    outSummary += other->displayName.empty() ? other->commandKey : other->displayName;
                }
            }
        }
    }

    //--------------------------------------------------------------------------

    void UIShortcutsWindow::collectResetConflictsForKey(const String &commandKey,
        TArray<String> &outConflictKeys, String &outSummary, ImGuiKeyChord &outFirstConflictChord) const
    {
        outConflictKeys.clear();
        outSummary.clear();
        outFirstConflictChord = ImGuiKey_None;

        const TArray<ImShortcutCommand> &commands = IM_SHORTCUT_MGR.getAllCommands();
        for (const ImShortcutCommand &target : commands)
        {
            if (target.commandKey != commandKey || target.defaultChord == ImGuiKey_None)
            {
                continue;
            }

            const auto conflicts = IM_SHORTCUT_MGR.findConflicts(
                target.defaultChord, target.scope, target.contextWindowID, commandKey);
            for (const ImShortcutCommand *other : conflicts)
            {
                if (other == nullptr || other->commandKey.empty())
                {
                    continue;
                }

                if (outFirstConflictChord == ImGuiKey_None)
                {
                    outFirstConflictChord = target.defaultChord;
                }

                if (std::find(outConflictKeys.begin(), outConflictKeys.end(), other->commandKey)
                    == outConflictKeys.end())
                {
                    outConflictKeys.push_back(other->commandKey);

                    if (!outSummary.empty())
                    {
                        outSummary += ", ";
                    }
                    if (!other->category.empty())
                    {
                        outSummary += other->category;
                        outSummary += " / ";
                    }
                    outSummary += other->displayName.empty() ? other->commandKey : other->displayName;
                }
            }
        }
    }

    //--------------------------------------------------------------------------

    void UIShortcutsWindow::persistOverrides() const
    {
        EditorApp *editorApp = static_cast<EditorApp *>(Application::getInstancePtr());
        if (editorApp != nullptr)
        {
            editorApp->saveShortcutOverrides();
        }
    }

    //--------------------------------------------------------------------------

    bool UIShortcutsWindow::isDefaultBinding(const ImShortcutCommand &cmd)
    {
        if (cmd.activeChord == cmd.defaultChord)
        {
            return true;
        }

        if (ImKeyChordUtil::getInstancePtr() == nullptr)
        {
            return false;
        }

        const String activeStr = (cmd.activeChord == ImGuiKey_None)
            ? String()
            : IM_KEY_CHORD_UTIL.toCanonicalString(cmd.activeChord);
        const String defaultStr = (cmd.defaultChord == ImGuiKey_None)
            ? String()
            : IM_KEY_CHORD_UTIL.toCanonicalString(cmd.defaultChord);
        return activeStr == defaultStr;
    }

    //--------------------------------------------------------------------------

    bool UIShortcutsWindow::matchesFilter(const ImShortcutCommand &cmd,
        const String &selectedCategory, const String &lowerQuery)
    {
        const String cmdCategory = cmd.category.empty() ? String("General") : cmd.category;
        if (selectedCategory != kAllCategoryLabel && cmdCategory != selectedCategory)
        {
            return false;
        }

        if (lowerQuery.empty())
        {
            return true;
        }

        if (toLowerCopy(cmd.displayName).find(lowerQuery) != String::npos)
        {
            return true;
        }
        if (toLowerCopy(cmdCategory).find(lowerQuery) != String::npos)
        {
            return true;
        }
        if (toLowerCopy(cmd.commandKey).find(lowerQuery) != String::npos)
        {
            return true;
        }
        if (toLowerCopy(cmd.displayShortcut).find(lowerQuery) != String::npos)
        {
            return true;
        }
        if (toLowerCopy(formatScopeLabel(cmd.scope, cmd.contextWindowID)).find(lowerQuery) != String::npos)
        {
            return true;
        }

        return false;
    }

    //--------------------------------------------------------------------------

    String UIShortcutsWindow::formatScopeLabel(ImShortcutScope scope, uint32_t contextWindowID)
    {
        switch (scope)
        {
        case ImShortcutScope::kGlobal:
            return "Global";
        case ImShortcutScope::kGlobalPlaySafe:
            return "Global (Play Safe)";
        case ImShortcutScope::kWindowFocused:
            return getWindowDisplayName(contextWindowID) + " (Focused)";
        case ImShortcutScope::kWindowHovered:
            return getWindowDisplayName(contextWindowID) + " (Hovered)";
        default:
            return "Unknown";
        }
    }

    //--------------------------------------------------------------------------

    String UIShortcutsWindow::getWindowDisplayName(uint32_t windowID)
    {
        switch (windowID)
        {
        case ID_HIERARCHY_WINDOW:
            return "Hierarchy";
        case ID_PROJECT_WINDOW:
            return "Project";
        case ID_SCENE_WINDOW:
            return "Scene";
        case ID_GAME_WINDOW:
            return "Game";
        case ID_INSPECTOR_WINDOW:
            return "Inspector";
        case ID_CONSOLE_WINDOW:
            return "Console";
        case ID_PREFERENCES_WINDOW:
            return "Preferences";
        case ID_SHORTCUTS_WINDOW:
            return "Shortcuts";
        default:
            {
                char buf[32] = { 0 };
                snprintf(buf, sizeof(buf) - 1, "Window #%u", windowID);
                return String(buf);
            }
        }
    }

    //--------------------------------------------------------------------------

    String UIShortcutsWindow::toLowerCopy(const String &text)
    {
        String result = text;
        for (char &ch : result)
        {
            ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
        return result;
    }

    //--------------------------------------------------------------------------

    NS_END
}
