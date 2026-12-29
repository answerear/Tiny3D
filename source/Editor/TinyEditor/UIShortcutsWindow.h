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

    /**
     * \brief 编辑器快捷键浏览、搜索、改键、冲突处理与重置窗口（Edit -> Shortcuts...）
     */
    class UIShortcutsWindow : public ImWindow
    {
    public:
        UIShortcutsWindow() = default;
        ~UIShortcutsWindow() override = default;

        void show();

        /// 当前是否处于快捷键按键录制态（录制期间暂停全局快捷键分发）
        bool isRecording() const { return isVisible() && mIsRecording; }

    protected:
        struct PendingConflict
        {
            bool            active {false};
            bool            isResetAction {false};
            String          targetCommandKey {};
            uint32_t        targetContextWindowID {0};
            ImGuiKeyChord   pendingChord {ImGuiKey_None};
            TArray<String>  conflictCommandKeys {};
            String          conflictSummary {};
        };

        TResult onCreate() override;
        void onDestroy() override;
        bool onGUIBegin() override;
        void onGUI() override;

        void drawToolbar(const TArray<String> &categories, bool hasOverrides);
        void drawShortcutsTable(const TArray<size_t> &visibleIndices);
        void drawStatusBar(size_t visibleCount, size_t totalCount, size_t overrideCount);

        void beginRecording(const String &commandKey, uint32_t contextWindowID);
        void cancelRecording();
        void processRecordingInput();

        void clearConflict();
        void tryApplyBinding(const String &commandKey, uint32_t contextWindowID,
            ImGuiKeyChord newChord, bool isResetAction);
        void resolveConflictReplace();

        void collectConflictsForKey(const String &commandKey, ImGuiKeyChord chord,
            TArray<String> &outConflictKeys, String &outSummary) const;
        void collectResetConflictsForKey(const String &commandKey,
            TArray<String> &outConflictKeys, String &outSummary, ImGuiKeyChord &outFirstConflictChord) const;

        void persistOverrides() const;

        static bool isDefaultBinding(const ImShortcutCommand &cmd);
        static bool matchesFilter(const ImShortcutCommand &cmd,
            const String &selectedCategory, const String &lowerQuery);
        static String formatScopeLabel(ImShortcutScope scope, uint32_t contextWindowID);
        static String getWindowDisplayName(uint32_t windowID);
        static String toLowerCopy(const String &text);

    protected:
        char            mSearchBuffer[256] {0};
        String          mSelectedCategory {"All"};
        bool            mFocusOnShow {false};

        bool            mIsRecording {false};
        bool            mSkipCaptureFrame {false};
        String          mRecordingCommandKey {};
        uint32_t        mRecordingContextWindowID {0};

        PendingConflict mPendingConflict {};
    };

    NS_END
}
