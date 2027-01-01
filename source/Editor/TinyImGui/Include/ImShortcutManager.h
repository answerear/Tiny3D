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
#include "ImCommandID.h"


namespace Tiny3D
{
    /// 键盘作用域：Focused > Hovered > Global；显式调用不做按键匹配
    enum class ImShortcutScope : uint8_t
    {
        /// 全局生效（仅在非 Modal、非 Play+Game 聚焦时可用）
        kGlobal = 0,
        /// 全局且允许在 Play 态 Game 窗口聚焦时穿透（如 Play / Pause / Stop）
        kGlobalPlaySafe,
        /// 仅当指定窗口或其子控件处于 ImGui 焦点栈时生效（如 Hierarchy / Project 的 Delete）
        kWindowFocused,
        /// 仅当鼠标悬停在指定窗口时生效（如 Scene 视口的 Q/W/E/R、F；若聚焦也在该窗口则同样命中）
        kWindowHovered,
    };

    /// 快捷键附加行为标志（可按位或）
    enum ImShortcutFlags : uint32_t
    {
        kShortcutFlagNone              = 0,
        /// 允许按键长按自动重复触发（如 Undo / Redo / Step）
        kShortcutFlagAllowRepeat       = 1 << 0,
        /// 允许在 InputText 编辑态穿透触发（仅限带 Ctrl/Cmd 的极少数命令，如 Ctrl+S 保存）
        kShortcutFlagAllowInTextInput  = 1 << 1,
        /// 允许在鼠标右键按住期间触发（默认不带 Ctrl/Alt 的单键在右键漫游时会被屏蔽）
        kShortcutFlagAllowDuringRmb    = 1 << 2,
    };

    /// 所有入口共用的业务回调
    using ImShortcutExecuteCallback    = TFunction<void()>;
    using ImShortcutCanExecuteCallback = TFunction<bool()>;

    /// 单条快捷键命令定义
    struct ImShortcutCommand
    {
        /// 行为 ID，注册时不允许 kNone
        ImCommandID                  commandID {ImCommandID::kNone};
        /// 稳定的持久化键名（如 "File.Save" / "Scene.ToolMove"），改键配置按此 key 存储，避免枚举值变动失效
        String                       commandKey {};
        /// 分类名（用于 Edit -> Shortcuts... 窗口分组，如 "File" / "Edit" / "Scene View"）
        String                       category {};
        /// 显示名称
        String                       displayName {};
        /// 生效作用域
        ImShortcutScope              scope {ImShortcutScope::kGlobal};
        /// 面板命令必须指定非零窗口 ID；0 专指全局记录，不是通配符
        uint32_t                     contextWindowID {0};
        /// 附加标志（ImShortcutFlags）
        uint32_t                     flags {kShortcutFlagNone};
        /// 出厂默认键位
        ImGuiKeyChord                defaultChord {ImGuiKey_None};
        /// 当前生效键位（可被用户覆盖；设为 ImGuiKey_None 表示解绑）
        ImGuiKeyChord                activeChord {ImGuiKey_None};
        /// 缓存的展示文本（activeChord 变化时自动刷新）
        String                       displayShortcut {};
        /// 可用判断；无额外业务限制时显式提供恒真回调
        ImShortcutCanExecuteCallback canExecute {nullptr};
        /// 唯一执行回调；可由宿主适配旧处理器
        ImShortcutExecuteCallback    execute {nullptr};
    };

    /// 每帧由宿主（EditorApp）传入的环境快照
    struct ImShortcutFrameContext
    {
        /// 当前帧真实获得 ImGui 焦点的顶层面板 ID（0 表示无）
        uint32_t focusedWindowID {0};
        /// 当前帧鼠标悬停的顶层面板 ID（0 表示无）
        uint32_t hoveredWindowID {0};
        /// 是否处于 Play 态且键盘归属 Game 视口（此时仅放行 kGlobalPlaySafe）
        bool     isPlayGameInputActive {false};
        /// 是否有活跃模态框或弹出菜单（ImDialog::hasActiveDialog() || AnyPopupOpen）
        bool     isModalOrPopupOpen {false};
        /// 由宿主合并 ImGui 文本输入状态和运行时 UI 键盘请求（ui && ui->wantsKeyboard()）
        bool     isTextInputActive {false};
        /// 是否按住鼠标右键（Scene 视口右键漫游保护）
        bool     isRightMouseDown {false};
        /// 是否正在 Shortcuts 窗口内录制按键（录制期间暂停所有命令分发）
        bool     isRecordingShortcut {false};
    };

    /**
     * \brief 统一命令与快捷键管理器单例
     * \remarks 负责命令表管理、按作用域分层仲裁、冲突检测与用户改键覆写
     */
    class TINYIMGUI_API ImShortcutManager
        : public Allocator
        , public Singleton<ImShortcutManager>
    {
    public:
        ImShortcutManager() = default;
        ~ImShortcutManager() override = default;

        /// 按 (commandID, contextWindowID) 注册；拒绝重复和身份冲突
        TResult registerCommand(const ImShortcutCommand &cmd);

        /// 面板行为的便捷入口，内部调用 registerCommand，与菜单是否存在无关
        TResult registerWindowShortcut(ImCommandID commandID, const String &commandKey,
            const String &category, const String &displayName,
            ImShortcutScope scope, uint32_t windowID, ImGuiKeyChord defaultChord,
            const ImShortcutCanExecuteCallback &canExecute,
            const ImShortcutExecuteCallback &execute,
            uint32_t flags = kShortcutFlagNone);

        /// 撤销动态行为；受管命令解绑键位不调用此方法
        void unregisterCommand(ImCommandID commandID, uint32_t contextWindowID = 0);

        /// 注销指定窗口的全部局部快捷键（在面板 onDestroy 时调用，防止悬垂回调）
        void unregisterWindowShortcuts(uint32_t windowID);

        /// 查询命令当前面向 OS 的展示文案，未绑定或未注册返回空串
        const String &getDisplayShortcut(ImCommandID commandID, uint32_t contextWindowID = 0) const;

        /// 用户改键（传入 ImGuiKey_None 表示解绑）
        TResult setCustomBinding(const String &commandKey, ImGuiKeyChord newChord);

        /// 还原单条命令为默认键位；若任一上下文的默认键位与同作用域其他命令冲突，则拒绝修改并返回失败
        TResult resetBinding(const String &commandKey);
        /// 还原全部命令为默认键位
        void resetAllBindings();

        /// 批量加载 / 导出用户覆写表（仅保存 activeChord != defaultChord 的差异项）
        void applyOverrides(const TUnorderedMap<String, String> &overrides);
        void collectOverrides(TUnorderedMap<String, String> &outOverrides) const;

        /// 冲突检测：返回与指定 (chord, scope, contextWindowID) 在同作用域存在冲突的命令列表
        TArray<const ImShortcutCommand *> findConflicts(ImGuiKeyChord chord,
            ImShortcutScope scope, uint32_t contextWindowID, const String &excludeCommandKey = "") const;

        /// 获取全部命令，包括未绑键命令；供改键窗口和 ED-23 同步读取
        const TArray<ImShortcutCommand> &getAllCommands() const { return mCommands; }

        /// 精确查询行为，不以是否绑定按键或当前有无按键作为条件
        bool canExecute(ImCommandID commandID, uint32_t contextWindowID = 0) const;

        /// 派发前重新校验；true 表示已调用唯一处理器，不等于异步任务成功
        bool execute(ImCommandID commandID, uint32_t contextWindowID = 0);

        /// 每帧调用一次，按作用域优先级仲裁并至多执行一条命中命令；命中并执行返回 true
        bool processShortcuts(const ImShortcutFrameContext &ctx);

    private:
        enum class MatchResult
        {
            kMiss,
            kBlocked,
            kDispatched
        };

        const ImShortcutCommand *findCommand(ImCommandID commandID, uint32_t contextWindowID) const;
        ImShortcutCommand *findCommandMutable(ImCommandID commandID, uint32_t contextWindowID);

        MatchResult tryMatchBucket(const ImShortcutFrameContext &ctx,
            ImShortcutScope targetScope, uint32_t targetWindowID);
        MatchResult tryMatchGlobalBucket(const ImShortcutFrameContext &ctx, bool playSafeOnly);

        bool isChordTriggered(const ImShortcutCommand &cmd) const;
        bool canTriggerInContext(const ImShortcutCommand &cmd,
            const ImShortcutFrameContext &ctx) const;
        bool queryCommandEnabled(const ImShortcutCommand &cmd) const;
        bool executeCommand(const ImShortcutCommand &cmd);
        void rebuildSortedIndices();
        void refreshDisplayShortcut(ImShortcutCommand &cmd) const;

        static ImGuiKeyChord normalizeChord(ImGuiKeyChord chord);
        static bool scopesConflict(ImShortcutScope lhsScope, uint32_t lhsWindowID,
            ImShortcutScope rhsScope, uint32_t rhsWindowID);

    private:
        TArray<ImShortcutCommand>     mCommands {};
        /// 按修饰键数量降序排列的索引表，仅在注册/改键时重排，每帧零分配
        TArray<size_t>                mSortedIndices {};
        /// 待应用的覆写缓存（处理 EditorSettings 先加载、命令后注册的时序问题）
        TUnorderedMap<String, String> mPendingOverrides {};
        /// 当前正在执行中的命令 ID 栈，用于拒绝同一命令的递归派发
        TArray<ImCommandID>           mExecutingCommands {};
        /// 未注册或未绑键时返回的空串引用
        String                        mEmptyString {};
        bool                          mIndicesDirty {true};
    };

    #define IM_SHORTCUT_MGR (ImShortcutManager::getInstance())

    T3D_EXTERN_SINGLETON(ImShortcutManager)
}
