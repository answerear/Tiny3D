# ED-01 设计与实现计划：TinyEditor 统一快捷键系统（C+B 混合方案）

> **任务编号**：`ED-01`（见 `doc/todo/editor/TinyEditor-Menu-Review-And-Capability-Gaps-todo.md` §4.1）  
> **更新日期**：2026-12-21  
> **选型方案**：**方案 C（Command-First 统一命令与作用域表）+ 方案 B（复用 Dear ImGui 1.90+ `ImGuiKeyChord` 与原生窗口焦点判定）**  
> **影响范围**：仅限编辑器层（`source/Editor/TinyImGui/**` 与 `source/Editor/TinyEditor/**`），**不改动引擎内核**  
> **预估工作量**：Phase 1（核心闭环）1.5 人日 + Phase 2（面板上下文接入）0.5 人日 + Phase 3（持久化与 `Shortcuts...` 改键窗口）1.0 人日，合计 **3.0 人日**

---

## 1. 背景与现状缺陷（源码实测）

在 `TinyEditor` 落地快捷键之前，经源码核验存在 **3 个必须同步解决的底层现状**：

1. **菜单快捷键仅为纯展示文本**
   - `source/Editor/TinyImGui/Source/ImMenu.cpp:676` 中，`ImMenuItemData::shortcut` 仅作为字符串传给 `ImGui::MenuItem(title, shortcut, ...)`；全仓无任何按键解析、匹配或分发代码，主菜单 30+ 个快捷键全部无效。
2. **`ImWindow` 焦点追踪逻辑已失效，且 `UIDockingWindow` 未参与追踪**
   - `source/Editor/TinyImGui/Source/ImWindow.cpp:84-96` 中，`ImWindow::checkFocused()` 注释掉了 `ImGui::IsWindowFocused()` 判断，无条件执行 `msFocusedWindow = this;`；
   - `source/Editor/TinyEditor/UIDockingWindow.cpp:35-46` 覆写了 `onGUIBegin()` 且**没有调用 `checkFocused()`**；
   - 这导致当前 `ImWindow::getFocusedWindow()` 基本永远指向 `UIMainWindow`（`UIMainWindow.cpp:166`），不仅无法区分当前聚焦面板（`Hierarchy` / `Project` / `Scene` / `Game`），还影响 `EditorApp.cpp:932` Play 模式下的 `Game` 窗口输入开关。
   - ⚠️ **兼容注意**：`ImDialog::appear`（`ImDialog.cpp`）依赖 `ImWindow::getFocusedWindow()` 作为弹窗挂载父节点且断言非空；因此修复焦点追踪时需保留“兜底回退窗口”，新增专门的真实焦点/悬停窗口状态供快捷键与输入路由使用。
3. **`ImMenuEventManager::onQueryEnabled` 强依赖 `ImWidget*` 指针**
   - `source/Editor/TinyImGui/Source/ImMenuEventHandler.cpp:107-118` 中 `onQueryEnabled(ImWidget *menuItem)` 直接调用 `menuItem->getID()`；
   - 快捷键按 `commandID` 触发时可能没有对应的 `ImMenuItem*` 指针，因此需要在 `ImMenuEventManager` 中补齐按 `uint32_t menuID` 直接查询与触发的重载。

---

## 2. 总体架构设计（C+B 混合方案）

### 2.1 设计原则

1. **Command-First 单一真相源（对标 Unreal `TCommands`/`FUICommandList` + Qt `QAction`）**
   - 菜单项、右键菜单、工具栏按钮与键盘快捷键全部以 `commandID`（直接复用 `UIEditorWidgetID` 的 `ID_MENU_ITEM_*`，非菜单命令在独立枚举段分配 `ID_CMD_*`）作为唯一标识；
   - 快捷键文案不再散落在各处硬编码：`ImMenuItem::onGUI()` 实时从 `ImShortcutManager` 获取当前生效的显示字符串（Windows/Linux 显示 `"Ctrl+S"`，macOS 显示 `"Cmd+S"`，用户改键后菜单文案自动同步）。
2. **复用 Dear ImGui 1.90+ 底层键位原语（吸收方案 B 优势）**
   - 当前仓库内嵌 Dear ImGui `1.90.6 WIP`（`source/External/imgui/imgui.h:30`），已公开 `ImGuiKeyChord`、`ImGuiMod_Shortcut`（自动映射 Win/Linux `Ctrl` 与 macOS `Cmd/Super`）与 `ImGui::IsKeyChordPressed()`；
   - 直接以 `ImGuiKeyChord` 作为内部键位表达，天然支持多 Viewport 键盘事件、跨平台修饰键与精确修饰键匹配（按 `Ctrl+Shift+S` 不会误触 `Ctrl+S`）。
3. **显式作用域分层（对标 Unity `ShortcutManager` + Blender Keymap 栈）**
   - 同一按键在不同面板拥有独立语义（如 `Delete` / `Ctrl+D` / `F2` 在 `Hierarchy` 操作 `GameObject`，在 `Project` 操作资产文件；`Q/W/E/R` / `F` 仅在 `Scene` 视口生效）；
   - 每帧按**窗口局部 → 全局**分层仲裁，命中即消费，一帧内一次按键只触发一条命令。
4. **零破坏平滑接入现有菜单代码**
   - `UIMainWindow.cpp` 现有的 `IM_MENU_ITEM_DATA(...)` 宏无需全部重写：`ImMenuItem::addToPool` 在入池时自动把非空 `shortcut` 字符串解析并登记为该 `menuID` 的默认全局快捷键，已有 30+ 菜单快捷键立即可用。

### 2.2 模块分层与数据流

```mermaid
flowchart TB
    subgraph EditorLayer["source/Editor/TinyEditor"]
        MW["UIMainWindow<br/>(菜单注册 + 覆写 PlaySafe 作用域)"]
        PANELS["UIHierarchyWindow / UIProjectWindow / UISceneWindow<br/>(注册面板级 kWindowFocused / kWindowHovered 快捷键)"]
        PREF["EditorSettings (RTTR 持久化)<br/>& UIShortcutsWindow (Edit -> Shortcuts...)"]
        APP["EditorApp::engineUpdate()<br/>每帧构建 ImShortcutContext 并驱动分发"]
    end

    subgraph ImGuiWrap["source/Editor/TinyImGui"]
        KC["ImKeyChordUtil (Singleton)<br/>(字符串 <-> ImGuiKeyChord 解析与格式化)"]
        SM["ImShortcutManager (Singleton)<br/>(命令键位表 + 作用域分层仲裁 + 冲突检测)"]
        MENU["ImMenuItem / ImMenuEventManager<br/>(实时读取显示文案 / 复用 queryEnable 与执行回调)"]
        WIN["ImWindow / UIDockingWindow / ImDialog<br/>(真实 Focus/Hover 窗口 ID 与弹窗状态)"]
    end

    subgraph DearImGui["source/External/imgui (1.90.6)"]
        IM["ImGuiKeyChord / IsKeyChordPressed<br/>io.WantTextInput / IsWindowFocused / IsPopupOpen"]
    end

    MW --> MENU
    PANELS --> SM
    PREF <--> SM
    APP --> SM
    MENU <--> SM
    SM --> KC
    SM --> WIN
    SM --> IM
    WIN --> IM
```

---

## 3. 核心模块与接口详细设计

### 3.1 `ImKeyChordUtil` 键位编解码单例（新增）

- **文件位置**：
  - `source/Editor/TinyImGui/Include/ImKeyChord.h`
  - `source/Editor/TinyImGui/Source/ImKeyChord.cpp`
- **设计说明**：
  - 继承自 `Allocator` 与 `Singleton<ImKeyChordUtil>`（对齐 `ImTextureManager` / `ImMenuEventManager` 的生命周期管理规范）；
  - 由 `EditorApp::startup()` 创建实例（**早于 `ImShortcutManager` 与 `UIMainWindow`**），由 `EditorApp::shutdown()` 及析构兜底销毁（**晚于 `ImShortcutManager` 与 `UIMainWindow`**）；
  - 所有键位名 ↔ `ImGuiKey` 映射表及后续可能扩展的缓存均作为**普通成员变量**存放，构造时初始化、析构时释放，避免引入任何 `static` 成员变量或静态初始化次序隐患。
- **职责**：
  1. 将配置/菜单字符串（如 `"Ctrl+Shift+S"`、`"F"`、`"Alt+Shift+A"`、`"Del"`、`"Ctrl+="`）解析为 `ImGuiKeyChord`；
  2. 将 `ImGuiKeyChord` 格式化为两类字符串：
     - **规范持久化串（Canonical）**：平台无关，永远用 `"Ctrl"` 表示 `ImGuiMod_Shortcut`，如 `"Ctrl+Shift+S"`，用于写入 `EditorSettings`；
     - **界面展示串（Display）**：按 `ImGui::GetIO().ConfigMacOSXBehaviors` 自动将 `ImGuiMod_Shortcut` 输出为 `"Cmd"`（macOS）或 `"Ctrl"`（Windows/Linux）；
  3. 计算修饰键数量（用于同作用域排序防冲突）与按键录制捕获（供 Phase 3 改键面板使用）。

```cpp
// source/Editor/TinyImGui/Include/ImKeyChord.h（建议接口）
#pragma once

#include "ImPrerequisites.h"

namespace Tiny3D
{
    class TINYIMGUI_API ImKeyChordUtil
        : public Allocator
        , public Singleton<ImKeyChordUtil>
    {
    public:
        /// 构造时初始化名称 <-> ImGuiKey 映射表
        ImKeyChordUtil();

        ~ImKeyChordUtil() override = default;

        /// 解析字符串为 ImGuiKeyChord；支持 Ctrl/Cmd/Shift/Alt/Super + 主键名；失败返回 ImGuiKey_None
        /// 注：字符串中的 "Ctrl" 默认映射为 ImGuiMod_Shortcut（跨平台逻辑主键）
        ImGuiKeyChord parse(const String &text) const;

        /// 转为平台无关的规范持久化字符串（固定顺序：Ctrl+Alt+Shift+Key）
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

    protected:
        /// 小写键名（含别名如 "del"/"return"/"esc"）-> ImGuiKey
        TUnorderedMap<String, ImGuiKey> mNameToKey {};
        /// ImGuiKey -> 规范显示键名（如 "Delete"/"Enter"/"Escape"）
        TUnorderedMap<int32_t, String>  mKeyToName {};
    };

    #define IM_KEY_CHORD_UTIL (ImKeyChordUtil::getInstance())

    T3D_EXTERN_SINGLETON(ImKeyChordUtil)
}
```

> **按键名映射覆盖清单**：`A`–`Z`、`0`–`9`、`F1`–`F12`、`Space`、`Enter`/`Return`、`Tab`、`Escape`/`Esc`、`Backspace`、`Delete`/`Del`、`Insert`/`Ins`、`Home`、`End`、`PageUp`、`PageDown`、`Left`/`Right`/`Up`/`Down`、`=`/`+`/`-`/`[`/`]`/`/`/`,`/`.`/`\``。大小写不敏感，自动去首尾空格。(`.cpp` 中配对使用 `T3D_INIT_SINGLETON(ImKeyChordUtil)`。)

---

### 3.2 `ImShortcutManager` 核心管理器（新增）

- **文件位置**：
  - `source/Editor/TinyImGui/Include/ImShortcutManager.h`
  - `source/Editor/TinyImGui/Source/ImShortcutManager.cpp`

#### 3.2.1 作用域、标志位与每帧上下文

```cpp
// source/Editor/TinyImGui/Include/ImShortcutManager.h（建议接口）
#pragma once

#include "ImPrerequisites.h"

namespace Tiny3D
{
    /// 快捷键生效作用域（仲裁优先级从高到低：Hovered/Focused > Global）
    enum class ImShortcutScope : uint8_t
    {
        /// 全局生效（仅在非 Modal、非 Play+Game 聚焦时可用）
        kGlobal = 0,
        /// 全局且允许在 Play 态 Game 窗口聚焦时穿透（如 Play / Pause / Stop）
        kGlobalPlaySafe,
        /// 仅当指定窗口或其子控件处于 ImGui 焦点栈时生效（如 Hierarchy / Project 的 Delete、Ctrl+D）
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

    /// 执行与可用性回调（用于非菜单命令，或覆盖默认菜单回调）
    using ImShortcutExecuteCallback    = TFunction<void()>;
    using ImShortcutCanExecuteCallback = TFunction<bool()>;

    /// 单条快捷键命令定义
    struct ImShortcutCommand
    {
        /// 唯一命令 ID（菜单项直接用 ID_MENU_ITEM_*，非菜单命令用 ID_CMD_*）
        uint32_t                     commandID {0};
        /// 稳定的持久化键名（如 "File.Save" / "Scene.ToolMove"），改键配置按此 key 存储，避免枚举值变动失效
        String                       commandKey {};
        /// 分类名（用于 Edit -> Shortcuts... 窗口分组，如 "File" / "Edit" / "Scene View"）
        String                       category {};
        /// 显示名称
        String                       displayName {};
        /// 生效作用域
        ImShortcutScope              scope {ImShortcutScope::kGlobal};
        /// 当 scope 为 kWindowFocused / kWindowHovered 时对应的目标窗口 ID（0 表示不限）
        uint32_t                     contextWindowID {0};
        /// 附加标志（ImShortcutFlags）
        uint32_t                     flags {kShortcutFlagNone};
        /// 出厂默认键位
        ImGuiKeyChord                defaultChord {ImGuiKey_None};
        /// 当前生效键位（可被用户覆盖；设为 ImGuiKey_None 表示解绑）
        ImGuiKeyChord                activeChord {ImGuiKey_None};
        /// 缓存的展示文本（activeChord 变化时自动刷新）
        String                       displayShortcut {};
        /// 可选的直接可用判断；若为空且 isMenuCommand 为 true，则委托 ImMenuEventManager / ImMenuItemData
        ImShortcutCanExecuteCallback canExecute {nullptr};
        /// 可选的直接执行回调；若为空且 isMenuCommand 为 true，则委托 ImMenuEventManager / ImMenuItemData
        ImShortcutExecuteCallback    execute {nullptr};
        /// 是否关联主菜单/右键菜单项
        bool                         isMenuCommand {false};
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
```

#### 3.2.2 管理器核心 API

```cpp
    class TINYIMGUI_API ImShortcutManager
        : public Allocator
        , public Singleton<ImShortcutManager>
    {
    public:
        ImShortcutManager() = default;
        ~ImShortcutManager() override = default;

        /// 注册或更新一条快捷键命令（唯一键为 (commandID, contextWindowID)）
        TResult registerCommand(const ImShortcutCommand &cmd);

        /// 便捷接口：为已入池的菜单项自动注册默认全局快捷键（供 ImMenuItem::addToPool 调用）
        TResult registerMenuShortcut(uint32_t menuID, const String &title, const String &shortcutText);

        /// 便捷接口：为菜单项细化元数据（分类、稳定的 commandKey、作用域、flags）
        TResult configureMenuShortcut(uint32_t menuID, const String &commandKey,
            const String &category, ImShortcutScope scope, uint32_t flags = kShortcutFlagNone,
            uint32_t contextWindowID = 0);

        /// 便捷接口：注册面板局部快捷键（如 Hierarchy/Project 的 Delete、Scene 的 Q/W/E/R）
        TResult registerWindowShortcut(uint32_t commandID, const String &commandKey,
            const String &category, const String &displayName,
            ImShortcutScope scope, uint32_t windowID, ImGuiKeyChord defaultChord,
            const ImShortcutCanExecuteCallback &canExecute,
            const ImShortcutExecuteCallback &execute,
            uint32_t flags = kShortcutFlagNone);

        /// 注销指定窗口的全部局部快捷键（在面板 onDestroy 时调用，防止悬垂回调）
        void unregisterWindowShortcuts(uint32_t windowID);

        /// 查询某菜单/命令当前面向 OS 的展示文案（如 "Ctrl+S" / "Cmd+S"），未绑定返回空串
        const String &getDisplayShortcut(uint32_t commandID, uint32_t contextWindowID = 0) const;

        /// 用户改键（传入 ImGuiKey_None 表示解绑）
        TResult setCustomBinding(const String &commandKey, ImGuiKeyChord newChord);

        /// 还原单条或全部命令为默认键位
        void resetBinding(const String &commandKey);
        void resetAllBindings();

        /// 批量加载 / 导出用户覆写表（仅保存 activeChord != defaultChord 的差异项）
        void applyOverrides(const TUnorderedMap<String, String> &overrides);
        void collectOverrides(TUnorderedMap<String, String> &outOverrides) const;

        /// 冲突检测：返回与指定 (chord, scope, contextWindowID) 在同作用域存在冲突的命令列表
        TArray<const ImShortcutCommand *> findConflicts(ImGuiKeyChord chord,
            ImShortcutScope scope, uint32_t contextWindowID, const String &excludeCommandKey = "") const;

        /// 获取全部命令（供 UIShortcutsWindow 渲染）
        const TArray<ImShortcutCommand> &getAllCommands() const { return mCommands; }

        /// 每帧调用一次，按作用域优先级仲裁并至多执行一条命中命令；命中并执行返回 true
        bool processShortcuts(const ImShortcutFrameContext &ctx);

    private:
        bool tryMatchBucket(const ImShortcutFrameContext &ctx,
            ImShortcutScope targetScope, uint32_t targetWindowID);
        bool canTriggerInContext(const ImShortcutCommand &cmd,
            const ImShortcutFrameContext &ctx) const;
        bool queryCommandEnabled(const ImShortcutCommand &cmd) const;
        void executeCommand(const ImShortcutCommand &cmd) const;
        void rebuildSortedIndices();

    private:
        TArray<ImShortcutCommand> mCommands {};
        /// 按修饰键数量降序排列的索引表，仅在注册/改键时重排，每帧零分配
        TArray<size_t>            mSortedIndices {};
        /// 待应用的覆写缓存（处理 EditorSettings 先加载、命令后注册的时序问题）
        TUnorderedMap<String, String> mPendingOverrides {};
        bool                      mIndicesDirty {true};
    };

    #define IM_SHORTCUT_MGR (ImShortcutManager::getInstance())

    T3D_EXTERN_SINGLETON(ImShortcutManager)
}
```

> **时序解耦亮点**：`EditorApp::readEditorSettings()` 在 `createMainWindow()` 之前执行；通过 `mPendingOverrides` 缓存，当后续各菜单与面板调用 `registerCommand` / `configureMenuShortcut` 时会自动套用已读取的用户自定义键位，无初始化顺序耦合。

---

### 3.3 与 `ImMenu` / `ImMenuEventManager` 的无缝桥接

只需对 `TinyImGui` 现有 3 处做小幅改造即可打通：

1. **`ImMenuItem::addToPool`（`source/Editor/TinyImGui/Source/ImMenu.cpp:612`）**
   - 当 `shortcut` 非空且 `ImShortcutManager::getInstancePtr() != nullptr` 时，自动调用：
     ```cpp
     IM_SHORTCUT_MGR.registerMenuShortcut(menuID, title, shortcut);
     ```
2. **`ImMenuItem::onGUI` 与 `ImMenuItemCheck::onGUI`（`ImMenu.cpp:676, 750`）**
   - 绘制 `ImGui::MenuItem` 前优先查询 `IM_SHORTCUT_MGR.getDisplayShortcut(data.menuID)`；若非空则使用动态展示串，否则回退到 `data.shortcut`。
   - 同时对外暴露静态查询方法 `static const ImMenuItemData *ImMenuItem::findInPool(uint32_t menuID);`，方便 `ImShortcutManager` 直接访问该菜单项的 `queryEnable` 与 `clicked` 回调。
3. **`ImMenuEventManager`（`source/Editor/TinyImGui/Include/ImMenuEventHandler.h` & `.cpp`）**
   - 新增两个按 ID 直接调用的公开方法（不再强依赖 `ImWidget*`）：
     ```cpp
     bool isMenuItemEnabled(uint32_t menuID, ImWidget *menuItem = nullptr) const;
     bool triggerMenuItem(uint32_t menuID, ImWidget *menuItem = nullptr);
     ```
   - `ImShortcutManager::queryCommandEnabled` 与 `executeCommand` 对 `isMenuCommand == true` 的命令按如下顺序委托：
     1. 查 `ImMenuItem::findInPool(cmd.commandID)`；
     2. **可用性**：若池中 `data.queryEnable` 非空，注意若该回调是 `IM_MENU_ITEM_DEFAULT_QUERY_ENABLED()`（即绑定到 `ImMenuEventManager::onQueryEnabled`），或者直接统一走 `IM_MENU_EVENT_MGR.isMenuItemEnabled(menuID)`；具体实现上，可在 `ImMenuItemData` 中标记 `bool useEventMgrQueryEnable`，或让 `IM_MENU_ITEM_DEFAULT_QUERY_ENABLED()` 绑定的 lambda 捕获 `menuID`（`[menuID](ImWidget *w) { return IM_MENU_EVENT_MGR.isMenuItemEnabled(menuID, w); }`），彻底消灭 `menuItem == nullptr` 时的空指针解引用！
     3. **执行**：若 `data.clicked` 非空则调用 `data.clicked(nullptr)`；否则调用 `IM_MENU_EVENT_MGR.triggerMenuItem(cmd.commandID, nullptr)`。

---

### 3.4 窗口焦点/悬停追踪修复与弹窗状态查询

1. **修复 `ImWindow` 与 `UIDockingWindow`（`ImWindow.h/.cpp`、`UIDockingWindow.cpp`）**
   - 在 `ImWindow` 新增两个静态帧状态及每帧重置方法：
     ```cpp
     /// 每帧 ImWidget::beginUpdate() 开头清零
     static void resetFrameFocusState();
     /// 返回本帧真实获得 ImGui 焦点的窗口（未聚焦任何窗口时为 nullptr）
     static ImWindow *getActiveFocusedWindow();
     /// 返回本帧鼠标悬停的最顶层窗口（未悬停时为 nullptr）
     static ImWindow *getHoveredWindow();
     ```
   - 新增辅助函数 `void ImWindow::updateFocusAndHoverState()`：
     ```cpp
     if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))
     {
         msActiveFocusedWindow = this;
         msFocusedWindow = this; // 兼容 ImDialog 挂载父节点
     }
     if (ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows))
     {
         msHoveredWindow = this;
     }
     ```
   - 在 `ImWindow::onGUIBegin()` **以及** `UIDockingWindow::onGUIBegin()` 中统一调用 `updateFocusAndHoverState()`；
   - `UIMainWindow::onGUIBegin()` 仅在 `msFocusedWindow == nullptr` 时做兜底赋值（避免覆盖具体 Docking 子窗口的焦点记录）；
   - `EditorApp.cpp:932` 的 Play 模式输入判断同步改用 `ImWindow::getActiveFocusedWindow()`，一并修好潜在焦点 Bug。
2. **`ImDialog::hasActiveDialog()`（`source/Editor/TinyImGui/Include/ImDialog.h`）**
   - 新增静态查询：`static bool hasActiveDialog() { return !msDialogStack.empty(); }`。

---

## 4. 每帧仲裁与边界冲突处理规则

### 4.1 仲裁流程（`ImShortcutManager::processShortcuts`）

```mermaid
flowchart TD
    Start["EditorApp::engineUpdate()<br/>mMainWindow->update() 之后"] --> Rec{"isRecordingShortcut?"}
    Rec -- Yes --> Abort["直接返回 false<br/>(按键交由录制控件)"]
    Rec -- No --> Modal{"isModalOrPopupOpen?"}
    Modal -- Yes --> Abort2["直接返回 false<br/>(弹窗/右键菜单期间阻断底层快捷键)"]
    Modal -- No --> Play{"isPlayGameInputActive?<br/>(Play 态且 Game 聚焦)"}
    Play -- Yes --> BucketPlay["仅匹配 kGlobalPlaySafe 桶<br/>(Ctrl+P / Ctrl+Shift+P / Ctrl+Alt+P)"]
    Play -- No --> BucketFocus["1. 匹配 kWindowFocused<br/>(windowID == ctx.focusedWindowID)"]
    BucketFocus -- 命中 --> Done["执行并消费，返回 true"]
    BucketFocus -- 未命中 --> BucketHover["2. 匹配 kWindowHovered<br/>(windowID == ctx.hoveredWindowID)"]
    BucketHover -- 命中 --> Done
    BucketHover -- 未命中 --> BucketGlobal["3. 匹配 kGlobal & kGlobalPlaySafe"]
    BucketGlobal -- 命中 --> Done
    BucketGlobal -- 未命中 --> End["返回 false"]
    BucketPlay -- 命中 --> Done
    BucketPlay -- 未命中 --> End
```

### 4.2 六大边界场景处理策略表

| 边界场景 | 检测依据 | 精确处理策略 |
|----------|----------|--------------|
| **1. 模态弹窗或弹出菜单打开** | `ImDialog::hasActiveDialog() \|\| ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)` | 全部阻断，防止在 C++ 编译进度框、未保存确认弹窗或右键菜单展开时误触底层删除/保存 |
| **2. Play 态且焦点在 `Game` 窗口** | `T3D_AGENT.isPlaying()` 且 `focusedWindowID == ID_GAME_WINDOW` | 仅放行 `kGlobalPlaySafe`（`Play`/`Pause`/`Stop`），其余键盘输入交给游戏 `T3D_INPUT` 与可选的运行时 UI；宿主经 `T3D_AGENT.getUISystem()` 查询，不直接向后端转发事件 |
| **3. 文本输入框激活** | `ImGui::GetIO().WantTextInput \|\| (uiSystem && uiSystem->wantsKeyboard())` | 默认阻断所有命令（保护 `W/E/R/F/Del` 与 `Ctrl+A/C/V/X/Z/Y`）；仅允许带 `kShortcutFlagAllowInTextInput` 且包含 `Ctrl/Cmd` 修饰键的命令穿透（如 `Ctrl+S` 保存） |
| **4. Scene 右键按住漫游** | `ImGui::IsMouseDown(ImGuiMouseButton_Right)` | 屏蔽所有无 `Ctrl/Cmd/Alt` 修饰键的单键命令（未标 `kShortcutFlagAllowDuringRmb`），确保右键+`WASD/QE` 漫游时不触发 Gizmo 切换 |
| **5. 组合键包含关系冲突** | 同桶内按 `getModCount(activeChord)` 降序遍历 + `ImGui::IsKeyChordPressed(chord, repeatFlag)` | `ImGui::IsKeyChordPressed` 校验 `io.KeyMods == chordMods`（精确相等），叠加降序遍历，彻底杜绝 `Ctrl+Shift+S` 误触 `Ctrl+S` |
| **6. 同键不同面板语义** | 先查 `kWindowFocused(focusedWindowID)` → 再查 `kWindowHovered(hoveredWindowID)` → 最后查 `kGlobal` | `Delete` / `F2` / `Ctrl+D` 在 `Hierarchy` 聚焦时操作 `GameObject`，在 `Project` 聚焦时操作资产文件，若均未聚焦则安全跳过 |

> **按键触发判定细节**：Dear ImGui `1.90.6` 中 `ImGui::IsKeyChordPressed(ImGuiKeyChord key_chord)` 默认不重复；若命令带 `kShortcutFlagAllowRepeat`，则使用 `ImGui::IsKeyPressed(mainKey, true) && (io.KeyMods == expectedMods)`（需先将 `ImGuiMod_Shortcut` 按 `io.ConfigMacOSXBehaviors` 展开为 `ImGuiMod_Super` 或 `ImGuiMod_Ctrl`）。

---

## 5. 持久化与 `Edit -> Shortcuts...` 改键窗口（Phase 3）

### 5.1 `EditorSettings` 持久化结构

在 `source/Editor/TinyEditor/EditorSettings.h` 中新增反思结构体（**避免在 `TPROPERTY()` 宏中直接写含逗号的 `TMap<String, String>`**，改用简单 `TSTRUCT()` + `TArray`，对 `rpp` 预处理器与 `RttrArchive` 最稳妥）：

```cpp
// source/Editor/TinyEditor/EditorSettings.h（Phase 3 新增）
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

TSTRUCT()
struct EditorSettings
{
    // ... 现有 externalEditorPath / externalEditorName / themeId / playModeTint ...

    /// 用户自定义快捷键覆写表（仅存与默认值不同的项）
    TPROPERTY()
    TArray<ShortcutOverrideEntry> shortcutOverrides {};
};
```

- **启动加载**：`EditorApp::startup()` 读取 `EditorSettings` 后，调用 `IM_SHORTCUT_MGR.applyOverrides(...)`；
- **修改保存**：用户在 `UIShortcutsWindow` 修改或重置键位后，调用 `IM_SHORTCUT_MGR.collectOverrides(...)` 写回 `EditorSettings::shortcutOverrides` 并调用 `app->saveEditorSettings()`。

### 5.2 `UIShortcutsWindow` 面板设计（对标 Unity Shortcut Manager）

- **入口**：启用 `Edit -> Shortcuts...`（`ID_MENU_ITEM_SHORTCUT`，`UIMainWindow.cpp:453`）；
- **窗口形态**：非 Docking 弹窗（参照 `UIPreferencesWindow` 风格，`760 x 480`）；
- **界面布局**：
  - **顶部栏**：关键词搜索框（同时匹配命令名、分类与键位）+ 分类下拉筛选（`All` / `File` / `Edit` / `GameObject` / `Scene View` / `Hierarchy` / `Project`）+ `Reset All to Defaults` 按钮；
  - **中部表格（`ImGui::BeginTable`）**：列为 `Category` | `Command` | `Scope` | `Shortcut` | `Reset`；
    - 点击某行 `Shortcut` 按钮进入**录制态**（显示 `"Press any key... (Esc to cancel, Backspace to unbind)"`，同时设置 `mIsRecording = true` 暂停帧分发）；
    - 按下新组合键后立即调 `findConflicts(...)`：
      - 无冲突：直接生效并保存；
      - 有冲突：行内标黄/弹窗提供 **「替换并解绑原命令」「仍保留冲突」「取消」** 三选一；
    - 单行非默认键位时启用 `Reset` 按钮恢复出厂默认值。

---

## 6. 分阶段实施清单与文件改动规划

### Phase 1：基础设施与主菜单快捷键闭环（1.5 人日）

| 序号 | 操作 | 文件路径 | 核心内容 |
|:----:|------|----------|----------|
| 1 | 新增 | `source/Editor/TinyImGui/Include/ImKeyChord.h`<br/>`source/Editor/TinyImGui/Source/ImKeyChord.cpp` | 实现 `ImKeyChordUtil` 单例（从 `Allocator` 与 `Singleton` 派生，成员变量存键名映射表，提供解析、规范/展示格式化、修饰键计数、按键录制） |
| 2 | 新增 | `source/Editor/TinyImGui/Include/ImShortcutManager.h`<br/>`source/Editor/TinyImGui/Source/ImShortcutManager.cpp` | 实现 `ImShortcutManager` 单例、作用域分层仲裁、冲突检测、覆写导入导出 |
| 3 | 修改 | `source/Editor/TinyImGui/Include/TinyImGui.h` | 导出 `<ImKeyChord.h>` 与 `<ImShortcutManager.h>` |
| 4 | 修改 | `source/Editor/TinyImGui/Include/ImWindow.h`<br/>`source/Editor/TinyImGui/Source/ImWindow.cpp`<br/>`source/Editor/TinyEditor/UIDockingWindow.cpp` | 新增 `resetFrameFocusState()` / `getActiveFocusedWindow()` / `getHoveredWindow()`，修复 `UIDockingWindow` 焦点与悬停记录 |
| 5 | 修改 | `source/Editor/TinyImGui/Include/ImDialog.h` | 新增 `static bool hasActiveDialog()` |
| 6 | 修改 | `source/Editor/TinyImGui/Include/ImMenu.h`<br/>`source/Editor/TinyImGui/Source/ImMenu.cpp`<br/>`source/Editor/TinyImGui/Include/ImMenuEventHandler.h`<br/>`source/Editor/TinyImGui/Source/ImMenuEventHandler.cpp` | 1) `addToPool` 自动登记菜单快捷键；<br/>2) `ImMenuItem::onGUI` / `ImMenuItemCheck::onGUI` 实时取展示文案；<br/>3) `ImMenuEventManager` 新增 `isMenuItemEnabled(menuID)` / `triggerMenuItem(menuID)` 并消除 `nullptr` 解引用 |
| 7 | 修改 | `source/Editor/TinyEditor/EditorApp.h`<br/>`source/Editor/TinyEditor/EditorApp.cpp` | 1) 管理 `mKeyChordUtil` 与 `mShortcutMgr` 生命周期：启动时按 `mKeyChordUtil` → `mShortcutMgr` → `mMainWindow` 顺序创建，退出/析构时逆序销毁（`mMainWindow` → `mShortcutMgr` → `mKeyChordUtil`）；<br/>2) 每帧 `ImWidget::beginUpdate()` 前调 `ImWindow::resetFrameFocusState()`；<br/>3) 帧末构建 `ImShortcutFrameContext` 并调用 `IM_SHORTCUT_MGR.processShortcuts(ctx)`；<br/>4) 修复第 932 行 `Game` 聚焦判断改用 `getActiveFocusedWindow()` |
| 8 | 修改 | `source/Editor/TinyEditor/UIMainWindow.cpp` | 1) 为 `ID_MENU_ITEM_SAVE` 配置 `kShortcutFlagAllowInTextInput`；<br/>2) 为 `ID_MENU_ITEM_PLAY` / `PAUSE` / `STOP` 配置 `kGlobalPlaySafe`；<br/>3) 为 `ID_MENU_ITEM_DELETE` 补上默认快捷键 `"Delete"` |

> **CMake 说明**：`source/Editor/TinyImGui/CMakeLists.txt` 与 `source/Editor/TinyEditor/CMakeLists.txt` 均通过 `set_project_files(...)` 自动扫描目录内 `.h`/`.cpp`，新增文件后重新执行一次 CMake 生成即可纳入工程。

### Phase 2：面板上下文快捷键接入（0.5 人日，随 T5-3 / T5-5 / T5-6 落地）

- 在 `UIEditorWidgetID.h` 新增非菜单命令 ID 段（如 `ID_CMD_BASE = 0x40000`）：
  - `ID_CMD_SCENE_TOOL_VIEW`（`Q`）、`ID_CMD_SCENE_TOOL_MOVE`（`W`）、`ID_CMD_SCENE_TOOL_ROTATE`（`E`）、`ID_CMD_SCENE_TOOL_SCALE`（`R`）、`ID_CMD_SCENE_TOGGLE_SPACE`（`X`）；
  - `ID_CMD_HIERARCHY_DELETE`（`Delete`）、`ID_CMD_HIERARCHY_RENAME`（`F2`）、`ID_CMD_HIERARCHY_DUPLICATE`（`Ctrl+D`）；
  - `ID_CMD_PROJECT_DELETE`（`Delete`）、`ID_CMD_PROJECT_RENAME`（`F2`）。
- 各面板在 `onCreate()` 中调用 `registerWindowShortcut(...)`，在 `onDestroy()` 中调用 `unregisterWindowShortcuts(getID())`。

### Phase 3：配置持久化与 `Edit -> Shortcuts...` 窗口（1.0 人日）

- 修改 `source/Editor/TinyEditor/EditorSettings.h`：新增 `ShortcutOverrideEntry` 与 `shortcutOverrides` 属性（重跑反射生成）；
- 新增 `source/Editor/TinyEditor/UIShortcutsWindow.h/.cpp`：实现快捷键浏览、搜索、按键录制、冲突提示与重置；
- 修改 `source/Editor/TinyEditor/UIMainWindow.h/.cpp`：创建 `mShortcutsWnd`，启用 `ID_MENU_ITEM_SHORTCUT` 菜单项；
- 修改 `source/Editor/TinyEditor/EditorApp.cpp`：启动时将 `mEditorSettings.shortcutOverrides` 注入 `IM_SHORTCUT_MGR`。

---

## 7. 验收自检清单

| 编号 | 验收场景 | 预期结果 |
|:----:|----------|----------|
| **V1** | 场景修改后按 `Ctrl+S` | 触发保存，`Hierarchy` 场景名 `*` 消失，磁盘 `.tscene` 更新；场景未修改时按 `Ctrl+S` 不报错不重复写盘 |
| **V2** | 选中物体后按 `Delete` / `Ctrl+Shift+N` / `Ctrl+Shift+R` | 分别触发删除、创建空物体、选中 Prefab 根，与点击菜单行为完全一致 |
| **V3** | 在 Inspector 改名框或 Hierarchy 搜索框中输入文字并按 `F`/`W`/`Del`/`Ctrl+A`/`Ctrl+C` | 全部由文本框正常处理，绝不误删物体或触发编辑器命令；按 `Ctrl+S` 仍可正常保存 |
| **V4** | 按 `Ctrl+P` 进入 Play 态，点击 `Game` 窗口内部后按游戏键与 `Delete`、`Ctrl+Alt+P` | `Delete` 等编辑命令被隔离不触发，键盘正常送达游戏逻辑；按 `Ctrl+Alt+P` 可穿透退出 Play 态 |
| **V5** | 打开 `ImMessageBox` 或后台 C++ 编译弹出 `ImProgressDialog` 时按 `Ctrl+S` / `Delete` / `Ctrl+P` | 所有底层快捷键均被拦截，不触发任何操作 |
| **V6** | 按 `Ctrl+Shift+S`（Save As） | 精确匹配 `Save As`，不会同时误触发 `Ctrl+S`（Save） |
| **V7** | Phase 2：`Hierarchy` 聚焦按 `Delete` vs `Project` 聚焦按 `Delete`；`Scene` 右键按住按 `W/E/R` | 前者按焦点面板正确分流；后者右键漫游期间不误切 Gizmo 工具 |
| **V8** | Phase 3：在 `Edit -> Shortcuts...` 中修改 `Save` 键位并重启编辑器 | 菜单栏显示的快捷键文案立即同步更新；重启后自定义键位仍生效；点 Reset 恢复默认 |
