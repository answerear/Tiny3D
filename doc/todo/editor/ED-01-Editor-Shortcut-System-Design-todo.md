# ED-01 设计与实现计划：TinyEditor 统一命令与快捷键系统

> **任务编号**：`ED-01`（见 `doc/todo/editor/TinyEditor-Menu-Review-And-Capability-Gaps-todo.md` §4.1）  
> **更新日期**：2026-12-24
>
> **范围**：本文是命令注册、启用、执行和键位的唯一设计。复用 `ImShortcutManager`，不新增第二套命令管理器。下文为拟实现接口，不代表当前代码已有快捷键路由。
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
   - 当前 `ImWindow::getFocusedWindow()` 可能被 `UIMainWindow`（`UIMainWindow.cpp:166`）覆盖，`EditorApp.cpp:934-936` 还按 `"Game"` / `"GameView"` 名称判断 Play 键盘归属；需改用真实焦点和窗口 ID。
   - ⚠️ **兼容注意**：`ImDialog::appear`（`ImDialog.cpp`）依赖 `ImWindow::getFocusedWindow()` 作为弹窗挂载父节点且断言非空；因此修复焦点追踪时需保留“兜底回退窗口”，新增专门的真实焦点/悬停窗口状态供快捷键与输入路由使用。
3. **`ImMenuEventManager::onQueryEnabled` 强依赖 `ImWidget*` 指针**
   - `source/Editor/TinyImGui/Source/ImMenuEventHandler.cpp:107-118` 中 `onQueryEnabled(ImWidget *menuItem)` 直接调用 `menuItem->getID()`；
   - 快捷键按 `commandID` 触发时可能没有对应的 `ImMenuItem*` 指针，因此需要在 `ImMenuEventManager` 中补齐按 `uint32_t menuID` 直接查询与触发的重载。

---

## 2. 总体架构设计（C+B 混合方案）

### 2.1 设计原则

1. **Command-First 单一真相源（对标 Unreal `TCommands`/`FUICommandList` + Qt `QAction`）**
   - 菜单项、右键菜单、工具栏按钮与键盘快捷键以 `commandID` 标识行为，按 `(commandID, contextWindowID)` 查找具体注册项。已有行为直接复用 `UIEditorWidgetID` 的 `ID_MENU_ITEM_*`，仅非菜单行为分配 `ID_CMD_*`；
   - 快捷键文案不再散落在各处硬编码：`ImMenuItem::onGUI()` 实时从 `ImShortcutManager` 获取当前生效的显示字符串（Windows/Linux 显示 `"Ctrl+S"`，macOS 显示 `"Cmd+S"`，用户改键后菜单文案自动同步）。
2. **复用 Dear ImGui 1.90+ 底层键位原语（吸收方案 B 优势）**
   - 当前仓库内嵌 Dear ImGui `1.90.6 WIP`（`source/External/imgui/imgui.h:30`），已公开 `ImGuiKeyChord`、`ImGuiMod_Shortcut`（自动映射 Win/Linux `Ctrl` 与 macOS `Cmd/Super`）与 `ImGui::IsKeyChordPressed()`；
   - 直接以 `ImGuiKeyChord` 作为内部键位表达，天然支持多 Viewport 键盘事件、跨平台修饰键与精确修饰键匹配（按 `Ctrl+Shift+S` 不会误触 `Ctrl+S`）。
3. **显式作用域分层（对标 Unity `ShortcutManager` + Blender Keymap 栈）**
   - `Delete` / `F2` 在 Hierarchy 操作场景对象，在 Project 操作资产文件；`Ctrl+D` 在 Project 不执行，`Q/W/E/R` / `F` 只用于 Scene 视口。
   - 每帧按**窗口局部 → 全局**分层仲裁，命中即消费，一帧内一次按键只触发一条命令。
4. **命令可独立于按键存在**
   - 保留 `IM_MENU_ITEM_DATA(...)` 定义。入池时登记可执行叶子项，空键位也可被菜单、工具栏、右键或 ED-17 搜索调用；父级 Popup、分隔线、纯占位项不注册。绑定仅是触发方式之一，未经宿主明确配置作用域不开放键盘触发。
   - `TinyImGui` 管理查找、匹配与派发；`TinyEditor` 提供业务回调，查询 ED-15 选集、ED-19 文档、ED-20 互斥状态和 Play/Prefab 模式，执行实际操作并决定是否创建 ED-03 事务。`TinyImGui` 不持有场景、资产、Undo 或插件对象。

### 2.2 模块分层与数据流

```mermaid
flowchart TB
    subgraph EditorLayer["source/Editor/TinyEditor"]
        MW["UIMainWindow<br/>(菜单注册 + 覆写 PlaySafe 作用域)"]
        PANELS["UIHierarchyWindow / UIProjectWindow / UISceneWindow<br/>(注册面板级 kWindowFocused / kWindowHovered 快捷键)"]
        PREF["EditorSettings (RTTR 持久化)<br/>& UIShortcutsWindow (Edit -> Shortcuts...)"]
        APP["EditorApp::engineUpdate()<br/>每帧构建 ImShortcutFrameContext 并驱动分发"]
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

    /// 执行与可用性回调（用于非菜单命令，或覆盖默认菜单回调）
    using ImShortcutExecuteCallback    = TFunction<void()>;
    using ImShortcutCanExecuteCallback = TFunction<bool()>;

    /// 单条快捷键命令定义
    struct ImShortcutCommand
    {
        /// 行为 ID（菜单项直接用 ID_MENU_ITEM_*，非菜单命令用 ID_CMD_*）
        uint32_t                     commandID {0};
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

        /// 登记菜单行为和默认键位候选；空串为未绑定，待配置作用域后启用键盘路由
        TResult registerMenuShortcut(uint32_t menuID, const String &title, const String &shortcutText);

        /// 便捷接口：为菜单项细化元数据（分类、稳定的 commandKey、作用域、flags）
        TResult configureMenuShortcut(uint32_t menuID, const String &commandKey,
            const String &category, ImShortcutScope scope, uint32_t flags = kShortcutFlagNone,
            uint32_t contextWindowID = 0);

        /// 便捷接口：注册没有菜单项的面板行为（如 Scene 的 Q/W/E/R）
        TResult registerWindowShortcut(uint32_t commandID, const String &commandKey,
            const String &category, const String &displayName,
            ImShortcutScope scope, uint32_t windowID, ImGuiKeyChord defaultChord,
            const ImShortcutCanExecuteCallback &canExecute,
            const ImShortcutExecuteCallback &execute,
            uint32_t flags = kShortcutFlagNone);

        /// 撤销动态行为；受管命令解绑键位不调用此方法
        void unregisterCommand(uint32_t commandID, uint32_t contextWindowID = 0);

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

        /// 获取全部命令，包括未绑键命令；供改键窗口和 ED-17 同步读取
        const TArray<ImShortcutCommand> &getAllCommands() const { return mCommands; }

        /// 精确查询行为，不以是否绑定按键或当前有无按键作为条件
        bool canExecute(uint32_t commandID, uint32_t contextWindowID = 0) const;

        /// 派发前重新校验；true 表示已调用唯一处理器，不等于异步任务成功
        bool execute(uint32_t commandID, uint32_t contextWindowID = 0);

        /// 每帧调用一次，按作用域优先级仲裁并至多执行一条命中命令；命中并执行返回 true
        bool processShortcuts(const ImShortcutFrameContext &ctx);

    private:
        enum class MatchResult { kMiss, kBlocked, kDispatched };
        MatchResult tryMatchBucket(const ImShortcutFrameContext &ctx,
            ImShortcutScope targetScope, uint32_t targetWindowID);
        bool canTriggerInContext(const ImShortcutCommand &cmd,
            const ImShortcutFrameContext &ctx) const;
        bool queryCommandEnabled(const ImShortcutCommand &cmd) const;
        bool executeCommand(const ImShortcutCommand &cmd) const;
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

### 3.3 注册与调用契约

1. **入池与配置**。`ImMenuItem::addToPool` 为叶子项收集标题、原始回调和候选键位。宿主在第一帧前用 `configureMenuShortcut` 完成登记；面板项只生成目标窗口记录，不能残留临时全局记录。主菜单和右键指向同一行为，不因重复构建菜单重复追加。非菜单命令直接用 `registerCommand`。动态命令在窗口销毁、工程关闭或插件卸载前注销；注销后旧搜索结果不能执行。
2. **键与上下文**。查找键是 `(commandID, contextWindowID)`；全局命令传 `0`，局部命令精确传目标窗口 ID，无匹配直接返回 `false`，不回退。多个面板共享同一行为时共用稳定 `commandKey` 和改键设置；不同语义用不同 ID 与 key。改键或 Reset 同步更新同 key 的所有上下文并检查各自冲突。上下文菜单打开前由宿主捕获面板、文档代次、选择或目标 UUID；变更后拒绝旧请求，不能把新焦点当成旧目标。参数由宿主业务回调解析，不经 `ImWidget*` 反推。
3. **启用与执行**。`canExecute` 必须无副作用；找不到、无处理器、上下文失效或业务不允许皆返回 `false`。`execute` 在主线程重新查找并复核，拒绝同一命令的递归派发；复制本次调用所需的回调，不能在回调后继续使用可能已失效的表引用。返回值只表示是否派发，保存、构建或 Undo 的完成结果由业务层报告。工具栏开关根据当前状态选择命令，例如 `UIGameWindow` 的 Play 按钮分别调用原 Play 或 Stop ID，而非增加第三个开关命令。
4. **键盘只做前置筛选**。仅 `processShortcuts(ctx)` 判断按键、录键、文本输入、鼠标漫游、弹窗和键盘归属；通过后调用同一个 `execute`。显式点击不要求键盘焦点、非空键位或 `!WantTextInput`；业务级模态阻塞、只读、Play、过期目标等限制对所有入口有效。右键菜单本身打开不能禁掉其合法菜单动作。`ImGuiKey_None` 不参加匹配和冲突检测。
5. **菜单适配只走一次**。`ImMenuItem::onGUI` 和 `ImMenuItemCheck::onGUI` 对已登记命令用 `canExecute` 置灰、`execute` 派发、`getDisplayShortcut` 展示，勾选仍读取 `queryCheck`。已解绑时展示空串，仅未接入的旧菜单可回退 `data.shortcut`。执行后不再另发 `kEvtMenuItemClicked`。
6. **复用既有处理器**。注册时明确选择直接业务回调或菜单适配器，不双发。`IM_MENU_ITEM_DEFAULT_QUERY_ENABLED()` 等默认代理应显式标记并改走拟新增的 `ImMenuEventManager::isMenuItemEnabled(menuID)` / `triggerMenuItem(menuID)`；按 ID 调原处理器，不绕回 UI 层。直接回调需先确认可脱离控件，依赖 `widget->getID()` 的改为捕获 ID 或抽取业务函数；未经适配禁止传空指针。勾选行为在业务操作成功后重新查询。

**旧接口迁移检查**：`ImMenuEventHandler.cpp:90-132,182-220` 的查询表按 ID 保存，注销处理器时只清理点击表，而点击派发可遍历多个处理器。为迁移项同时记录查询、勾选和执行回调所属者，按注册令牌一起解除；同一上下文只允许一个写操作处理器，其他观察者监听业务完成事件。窗口销毁再打开后不能因旧 `emplace` 残留而调用先前实例。`getAllCommands()` 与 `findConflicts()` 返回的引用/指针只在本次同步读取且注册表未变化时有效。

**例：删除。** Hierarchy 绑定 `(ID_MENU_ITEM_DELETE, ID_HIERARCHY_WINDOW)`，Project 绑定 `(ID_MENU_ITEM_DELETE_ASSET, ID_PROJECT_WINDOW)`。在 `UIMainWindow::create*MenuItemData` 的两项分别填入 `"Delete"`，对应 Rename 两项填 `"F2"`，均配置为 `kWindowFocused`，配置完毕才启用按键。用户在文本框按 Delete 只编辑文字；点击 Project 右键删除则按已捕获资产执行 ED-06 文件确认，不触发 ED-03 场景删除。若确认时资产已切换或消失，则取消。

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
   - `EditorApp.cpp:934-936` 改为检查 `getActiveFocusedWindow()` 非空及其 ID 为 `ID_GAME_WINDOW`，不匹配本地化窗口标题；窗口销毁时清理焦点、悬停和兜底引用。
2. **`ImDialog::hasActiveDialog()`（`source/Editor/TinyImGui/Include/ImDialog.h`）**
   - 新增静态查询：`static bool hasActiveDialog() { return !msDialogStack.empty(); }`。

---

## 4. 每帧仲裁与边界冲突处理规则

### 4.1 仲裁流程（`ImShortcutManager::processShortcuts`）

`tryMatchBucket` 区分未匹配、已归属但被阻止、成功派发。只有 `kMiss` 才允许查下一桶；`kBlocked` 立即停止并返回 `false`，不能因 `canExecute` 失败让另一面板接管。图中的“命中”指 `kDispatched`。与菜单同帧发生的同一次输入只消费一次；关闭弹窗或结束录键的按键不能穿透。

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
| **6. 同键不同面板语义** | 普通键按 Focused → Hovered → Global，已归属但禁用的按键停止查找 | `Delete` / `F2` 只走 Hierarchy 或 Project 焦点；对象 `Ctrl+X/C/V/D` 只走 ED-03B 允许的场景面板，Project、无合法焦点或无效目标都禁止向其他面板回退 |

> **按键触发判定细节**：Dear ImGui `1.90.6` 中 `ImGui::IsKeyChordPressed(ImGuiKeyChord key_chord)` 默认不重复；若命令带 `kShortcutFlagAllowRepeat`，则使用 `ImGui::IsKeyPressed(mainKey, true) && (io.KeyMods == expectedMods)`（需先将 `ImGuiMod_Shortcut` 按 `io.ConfigMacOSXBehaviors` 展开为 `ImGuiMod_Super` 或 `ImGuiMod_Ctrl`）。

---

## 5. 持久化与 `Edit -> Shortcuts...` 改键窗口（Phase 3）

### 5.1 `EditorSettings` 持久化结构

在 `source/Editor/TinyEditor/EditorSettings.h` 中新增反射结构体（避免在 `TPROPERTY()` 宏中直接写含逗号的 `TMap<String, String>`，改用 `TSTRUCT()` + `TArray`）：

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
      - 有冲突：行内标黄，提供「替换并解绑原命令」「取消」；同一上下文不允许歧义绑定；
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
| 7 | 修改 | `source/Editor/TinyEditor/EditorApp.h`、`EditorApp.cpp` | 按 `mKeyChordUtil` → `mShortcutMgr` → `mMainWindow` 创建，逆序销毁。每帧 `ImWidget::beginUpdate()` 前重置焦点，主窗口更新后按真实 Game 焦点构建 `ImShortcutFrameContext`，调用一次 `processShortcuts`。 |
| 8 | 修改 | `source/Editor/TinyEditor/UIMainWindow.cpp`、`UIGameWindow.cpp` | Save 配置 `kShortcutFlagAllowInTextInput`；Play/Pause/Stop 配置 `kGlobalPlaySafe`。从首期即按 §3.3 绑定 Delete/F2，面板未接入时宁可不绑，不得注册全局删除、重命名或对象剪贴板。 |

> **CMake 说明**：`source/Editor/TinyImGui/CMakeLists.txt` 与 `source/Editor/TinyEditor/CMakeLists.txt` 均通过 `set_project_files(...)` 自动扫描目录内 `.h`/`.cpp`，新增文件后重新执行一次 CMake 生成即可纳入工程。

### Phase 2：面板上下文快捷键接入（0.5 人日，随 T5-3 / T5-5 / T5-6 落地）

- 在 `UIEditorWidgetID.h` 新增非菜单命令 ID 段（如 `ID_CMD_BASE = 0x40000`）：
  - `ID_CMD_SCENE_TOOL_VIEW`（`Q`）、`ID_CMD_SCENE_TOOL_MOVE`（`W`）、`ID_CMD_SCENE_TOOL_ROTATE`（`E`）、`ID_CMD_SCENE_TOOL_SCALE`（`R`）、`ID_CMD_SCENE_TOGGLE_SPACE`（`X`）；
- 既有行为沿用菜单 ID：Hierarchy `ID_MENU_ITEM_DELETE` / `ID_MENU_ITEM_RENAME`，Project `ID_MENU_ITEM_DELETE_ASSET` / `ID_MENU_ITEM_RENAME_ASSET`；场景复制等按 ED-03B 使用 `ID_MENU_ITEM_CUT`、`ID_MENU_ITEM_COPY`、`ID_MENU_ITEM_PASTE`、`ID_MENU_ITEM_DUPLICATE`。不要再为同一行为分配 `ID_CMD_*`。
- 在面板 `onCreate()` 中，已有菜单项使用 `configureMenuShortcut(...)` 指定窗口，非菜单行为用 `registerWindowShortcut(...)`。在 `onDestroy()` 中调用 `unregisterWindowShortcuts(getID())` 并撤销所属菜单处理器。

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
| **V2** | Hierarchy 聚焦并选中可删除物体按 `Delete`；分别验证 `Ctrl+Shift+N`、Prefab 实例上的 `Ctrl+Shift+R` | 与对应菜单同一启用规则、同一目标，每次只执行一次 |
| **V3** | 在 Inspector 改名框或 Hierarchy 搜索框中输入文字并按 `F`/`W`/`Del`/`Ctrl+A`/`Ctrl+C` | 全部由文本框正常处理，绝不误删物体或触发编辑器命令；按 `Ctrl+S` 仍可正常保存 |
| **V4** | 按 `Ctrl+P` 进入 Play 态，点击 `Game` 窗口内部后按游戏键与 `Delete`、`Ctrl+Alt+P` | `Delete` 等编辑命令被隔离不触发，键盘正常送达游戏逻辑；按 `Ctrl+Alt+P` 可穿透退出 Play 态 |
| **V5** | 打开 `ImMessageBox` 或后台 C++ 编译弹出 `ImProgressDialog` 时按 `Ctrl+S` / `Delete` / `Ctrl+P` | 所有底层快捷键均被拦截，不触发任何操作 |
| **V6** | 按 `Ctrl+Shift+S`（Save As） | 精确匹配 `Save As`，不会同时误触发 `Ctrl+S`（Save） |
| **V7** | Phase 2：`Hierarchy` 聚焦按 `Delete` vs `Project` 聚焦按 `Delete`；`Scene` 右键按住按 `W/E/R` | 前者按焦点面板正确分流；后者右键漫游期间不误切 Gizmo 工具 |
| **V8** | Phase 3：在 `Edit -> Shortcuts...` 中修改 `Save` 键位并重启编辑器 | 菜单栏显示的快捷键文案立即同步更新；重启后自定义键位仍生效；点 Reset 恢复默认 |
| **V9** | 解绑 Save 后重启，逐个尝试原按键、菜单、工具栏、ED-17 搜索 | 原按键失效且不再显示，显式入口仍可派发，脏文档只保存一次 |
| **V10** | 未绑键的 About；搜索后卸载命令所属窗口；菜单打开后切换文档 | About 可搜索调用；失效结果和过期目标不可执行，无悬空回调 |
| **V11** | Hierarchy 仍有选集，焦点在 Project，鼠标悬停 Scene，按 `Ctrl+D` / `Delete` / `F2` | 不复制场景物体；后两者仅作用于有效资产，禁用时不回退 |
