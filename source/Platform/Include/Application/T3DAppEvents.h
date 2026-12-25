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


#ifndef __T3D_APP_EVENTS_H__
#define __T3D_APP_EVENTS_H__


#include "T3DPlatformPrerequisites.h"
#include "T3DAppKeyboard.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 应用事件类型。带显式十六进制初值的项与 SDL_EventType 同值
     * \remarks SDLApplication::pollEvents 把 SDL_Event 按字节拷进 AppEvent，因此这些显式初值必须与 SDL 对齐。APP_DIDENTERBACKGROUND 与 APP_WINDOWEVENT 之间省去了 SDL_APP_WILLENTERFOREGROUND、SDL_APP_DIDENTERFOREGROUND、SDL_LOCALECHANGED 和 SDL_DISPLAYEVENT。Input::processEvent 只分支键盘、鼠标、滚轮、触摸和窗口事件
     */
    enum AppEventType : uint32_t
    {
        /// 数值 0。AppEvent 构造函数写入 type。SDL 把同值标为未使用
        APP_FIRSTEVENT = 0,

        /// 数值 0x100，与 SDL_QUIT 相同。SDLApplication::processEvents 遇到它返回 false
        APP_QUIT = 0x100,

        /// 数值 0x101，与 SDL_APP_TERMINATING 相同。事件监视据此调用 applicationWillTerminate。SDL 写明 iOS 在 applicationWillTerminate 中发送，Android 在 onDestroy 中发送
        APP_TERMINATING,

        /// 数值 0x102，与 SDL_APP_LOWMEMORY 相同。枚举名是 APP_LOWMEMROY，MEMORY 写成了 MEMROY。事件监视据此调用 applicationLowMemory。SDL 写明 iOS 在 applicationDidReceiveMemoryWarning 中发送，Android 在 onLowMemory 中发送
        APP_LOWMEMROY,

        /// 数值 0x103，与 SDL_APP_WILLENTERBACKGROUND 相同。SDL 写明即将进后台：iOS 为 applicationWillResignActive，Android 为 onPause。事件监视不处理这个值
        APP_WILLENTERBACKGROUND,

        /// 数值 0x104，与 SDL_APP_DIDENTERBACKGROUND 相同。SDL 写明已经进后台：iOS 为 applicationDidEnterBackground，Android 为 onPause。事件监视据此调用 applicationDidEnterBackground
        APP_DIDENTERBACKGROUND,

        /// 数值 0x200，与 SDL_WINDOWEVENT 相同
        APP_WINDOWEVENT = 0x200,

        /// 数值 0x201，与 SDL_SYSWMEVENT 相同
        APP_SYSWMEVENT,

        /// 数值 0x300，与 SDL_KEYDOWN 相同。Input 交给 processKey
        APP_KEYDOWN = 0x300,
        /// 与 SDL_KEYUP 相同。Input 交给 processKey
        APP_KEYUP,
        /// 与 SDL_TEXTEDITING 相同
        APP_TEXTEDITING,
        /// 与 SDL_TEXTINPUT 相同
        APP_TEXTINPUT,
        /// 与 SDL_KEYMAPCHANGED 相同。SDL 写明输入语言或键盘布局变化会触发它
        APP_KEYMAPCHANGED,

        /// 数值 0x400，与 SDL_MOUSEMOTION 相同。Input 在 which 不是 T3D_APP_TOUCH_MOUSEID 时更新位置和位移
        APP_MOUSEMOTION = 0x400,
        /// 与 SDL_MOUSEBUTTONDOWN 相同。Input 在 which 不是 T3D_APP_TOUCH_MOUSEID 时更新位置，按钮索引有效时再更新按键
        APP_MOUSEBUTTONDOWN,
        /// 与 SDL_MOUSEBUTTONUP 相同。Input 的处理路径与按下相同
        APP_MOUSEBUTTONUP,
        /// 与 SDL_MOUSEWHEEL 相同。Input 把 x、y 累加到滚轮
        APP_MOUSEWHEEL,

        /// 数值 0x600，与 SDL_JOYAXISMOTION 相同
        APP_JOYAXISMOTION = 0x600,
        /// 与 SDL_JOYBALLMOTION 相同
        APP_JOYBALLMOTION,
        /// 与 SDL_JOYHATMOTION 相同
        APP_JOYHATMOTION,
        /// 与 SDL_JOYBUTTONDOWN 相同
        APP_JOYBUTTONDOWN,
        /// 与 SDL_JOYBUTTONUP 相同
        APP_JOYBUTTONUP,
        /// 与 SDL_JOYDEVICEADDED 相同
        APP_JOYDEVICEADDED,
        /// 与 SDL_JOYDEVICEREMOVED 相同
        APP_JOYDEVICEREMOVED,

        /// 数值 0x650，与 SDL_CONTROLLERAXISMOTION 相同
        APP_CONTROLLERAXISMOTION = 0x650,
        /// 枚举名是 APP_COTNROLLERRBUTTONDOWN：CONT 写成 COTN，且比 SDL_CONTROLLERBUTTONDOWN 多一个 R。数值与 SDL_CONTROLLERBUTTONDOWN 相同
        APP_COTNROLLERRBUTTONDOWN,
        /// 枚举名多一个 R。数值与 SDL_CONTROLLERBUTTONUP 相同
        APP_CONTROLLERRBUTTONUP,
        /// 与 SDL_CONTROLLERDEVICEADDED 相同
        APP_CONTROLLERDEVICEADDED,
        /// 与 SDL_CONTROLLERDEVICEREMOVED 相同
        APP_CONTROLLERDEVICEREMOVED,
        /// 与 SDL_CONTROLLERDEVICEREMAPPED 相同
        APP_CONTROLLERDEVICEREMAPPED,

        /// 数值 0x700，与 SDL_FINGERDOWN 相同。Input::processTouch 按 fingerID 记录按下
        APP_FINGERDOWN = 0x700,
        /// 与 SDL_FINGERUP 相同。Input 把已跟踪的手指标为结束
        APP_FINGERUP,
        /// 与 SDL_FINGERMOTION 相同。Input 更新位置、位移和压力
        APP_FINGERMOTION,

        /// 数值 0x800，与 SDL_DOLLARGESTURE 相同
        APP_DOLLARGESTURE = 0x800,
        /// 与 SDL_DOLLARRECORD 相同
        APP_DOLLARRECORD,
        /// 与 SDL_MULTIGESTURE 相同
        APP_MULTIGESTURE,

        /// 数值 0x900，与 SDL_CLIPBOARDUPDATE 相同。SDL 写明剪贴板或主选区变化。没有对应的事件结构
        APP_CLIPBOARDUPDATE = 0x900,

        /// 数值 0x1000，与 SDL_DROPFILE 相同
        APP_DROPFILE = 0x1000,
        /// 与 SDL_DROPTEXT 相同
        APP_DROPTEXT,
        /// 与 SDL_DROPBEGIN 相同。SDL_DropEvent 写明此时 file 为 NULL
        APP_DROPBEGIN,
        /// 与 SDL_DROPCOMPLETE 相同，枚举名多一个 D。SDL_DropEvent 写明此时 file 为 NULL
        APP_DROPCOMPLETED,

        /// 数值 0x1100，与 SDL_AUDIODEVICEADDED 相同
        APP_AUDIODEVICEADDED = 0x1100,
        /// 与 SDL_AUDIODEVICEREMOVED 相同
        APP_AUDIODEVICEREMOVED,
    };

    /**
     * \brief 各事件共有的 type 与 timestamp，字段顺序与 SDL_CommonEvent 相同
     */
    struct AppCommonEvent
    {
        /// 默认 APP_FIRSTEVENT
        uint32_t type {APP_FIRSTEVENT};
        /// 与 SDL 的 timestamp 对齐。SDL 写明单位为毫秒，由 SDL_GetTicks 填入
        uint32_t timestamp {0};
    };

    /**
     * \brief 窗口事件子类型，从 0 起与 SDL_WindowEventID 的同名项同值
     * \remarks SDL 在末尾还有 ICCPROF_CHANGED 与 DISPLAY_CHANGED，这里没有
     */
    enum AppWindowEventID : uint8_t
    {
        /// 数值 0。SDL 标为未使用
        APP_WINDOWEVENT_NONE = 0,
        /// 窗口已显示
        APP_WINDOWEVENT_SHOWN,
        /// 窗口已隐藏
        APP_WINDOWEVENT_HIDDEN,
        /// 窗口暴露，需要重绘
        APP_WINDOWEVENT_EXPOSED,
        /// 窗口移到 data1、data2。SDL 如此说明，本仓库没有读取这对坐标
        APP_WINDOWEVENT_MOVED,
        /// 窗口尺寸变为 data1 乘 data2。Agent 用它们调用默认窗口 resize，Input 写入窗口宽高。Editor 与 Launcher 在 windowID 匹配时刷新 ImGui，不读 data1、data2
        APP_WINDOWEVENT_RESIZED,
        /// 窗口尺寸已变化。Input 同样把 data1、data2 写入窗口宽高。Agent 不处理此项
        APP_WINDOWEVENT_SIZE_CHANGED,
        /// 窗口最小化。SDLApplication 在未允许后台运行时调用 applicationDidEnterBackground，并把状态设为最小化
        APP_WINDOWEVENT_MINIMIZED,
        /// 窗口最大化。SDLApplication 只把状态设为最大化
        APP_WINDOWEVENT_MAXIMIZED,
        /// 窗口恢复。若之前是最小化且未允许后台运行，SDLApplication 调用 applicationWillEnterForeground，再把状态设为正常
        APP_WINDOWEVENT_RESTORED,
        /// 窗口获得鼠标焦点
        APP_WINDOWEVENT_ENTER,
        /// 窗口失去鼠标焦点。RmlInputBridge 对此调用 ProcessMouseLeave
        APP_WINDOWEVENT_LEAVE,
        /// 窗口获得键盘焦点。SDLApplication 调用 applicationFocusGained
        APP_WINDOWEVENT_FOCUS_GAINED,
        /// 窗口失去键盘焦点。SDLApplication 调用 applicationFocusLost。Input 在此事件上 reset。RmlInputBridge 调用 ProcessMouseLeave
        APP_WINDOWEVENT_FOCUS_LOST,
        /// 窗口管理器请求关闭。EditorApp 在 windowID 与自己的 SDL 窗口一致时调用 exitApp；LauncherApp 在同样条件下把 done 设为 true
        APP_WINDOWEVENT_CLOSE,
        /// 窗口被提供焦点。本仓库没有对应处理
        APP_WINDOWEVENT_TAKE_FOCUS,
        /// 命中测试结果不是 SDL_HITTEST_NORMAL。本仓库没有对应处理
        APP_WINDOWEVENT_HIT_TEST
    };

    /**
     * \brief 窗口状态事件，字段顺序与 SDL_WindowEvent 相同
     */
    struct AppWindowEvent
    {
        /// 默认 APP_FIRSTEVENT。SDL 窗口事件写入 APP_WINDOWEVENT
        AppEventType type {APP_FIRSTEVENT};
        /// 毫秒时间戳，与 SDL 的 timestamp 对齐
        uint32_t timestamp {0};
        /// 窗口 ID。Editor 与 Launcher 用它和 SDL_GetWindowID 比较
        uint32_t windowID {0};
        /// 子类型，默认 APP_WINDOWEVENT_NONE
        AppWindowEventID event {APP_WINDOWEVENT_NONE};
        /// 填充字节
        uint8_t padding1 {0};
        /// 填充字节
        uint8_t padding2 {0};
        /// 填充字节
        uint8_t padding3 {0};
        /// 随 event 变化。RESIZED 与 SIZE_CHANGED 时为宽度；MOVED 时 SDL 说明是横坐标
        int32_t data1 {0};
        /// 随 event 变化。RESIZED 与 SIZE_CHANGED 时为高度；MOVED 时 SDL 说明是纵坐标
        int32_t data2 {0};
    };

    /**
     * \brief 按键事件里的键值，字段顺序与 SDL_Keysym 相同
     */
    struct AppKeysym
    {
        /// 物理扫描码。Input::processKey 用它索引扫描码表，越界则跳过该表
        ScanCode scancode {APP_SCANCODE_UNKNOWN};
        /// 虚拟键码。Input::processKey 用它索引键码表
        KeyCode sym {TKEY_UNKNOWN};
        /// 修饰键位。Input::processKey 把它写入当前修饰键状态
        uint16_t modifiers {0};
        /// 与 SDL_Keysym::unused 对齐。本仓库没有读取
        uint32_t unused {0};
    };

    /**
     * \brief 按下或松开。数值与 SDL_PRESSED、SDL_RELEASED 相同
     */
    enum KeyState : uint8_t
    {
        /// 数值 0，与 SDL_RELEASED 相同
        TKEY_RELEASED = 0,
        /// 数值 1，与 SDL_PRESSED 相同。Input 用它判断按下
        TKEY_PRESSED,
    };

    /**
     * \brief 键盘按下或松开，字段顺序与 SDL_KeyboardEvent 相同
     */
    struct AppKeyboardEvent
    {
        /// 默认 APP_FIRSTEVENT。SDL 写入 APP_KEYDOWN 或 APP_KEYUP
        AppEventType type {APP_FIRSTEVENT};
        /// 毫秒时间戳
        uint32_t timestamp {0};
        /// 窗口 ID，与 SDL 的 windowID 对齐
        uint32_t windowID {0};
        /// TKEY_PRESSED 或 TKEY_RELEASED。默认 TKEY_RELEASED
        KeyState state {TKEY_RELEASED};
        /// 非 0 表示重复按键。Input::processKey 只在 repeat 为 false 且该扫描码或键码尚未按住时把 down 置为 true
        bool repeat {false};
        /// 填充字节
        uint8_t padding2 {0};
        /// 填充字节
        uint8_t padding3 {0};
        /// 扫描码、虚拟键码与修饰键
        AppKeysym keysym {};
    };

    /// 文本编辑缓冲字节数，与 SDL_TEXTEDITINGEVENT_TEXT_SIZE 同为 32
    #define T3D_APP_TEXTEDITINGEVENT_TEXT_SIZE (32)

    /**
     * \brief 文本编辑（组合）事件，字段顺序与 SDL_TextEditingEvent 相同
     */
    struct AppTextEditingEvent
    {
        /// 默认 APP_TEXTEDITING
        AppEventType type {APP_TEXTEDITING};
        /// 毫秒时间戳
        uint32_t timestamp {0};
        /// 窗口 ID
        uint32_t windowID {0};
        /// 正在编辑的文本，长度上限为 T3D_APP_TEXTEDITINGEVENT_TEXT_SIZE
        char text[T3D_APP_TEXTEDITINGEVENT_TEXT_SIZE] {0};
        /// 选区起点。SDL 如此说明。RmlTextInputHandler::handleEdit 在文本的 UTF-8 长度大于 0 且 start、length 都大于等于 0 时，把选区设为组合起点加上这两个值
        int32_t start {0};
        /// 选区长度。与 start 一起传给 RmlTextInputHandler::handleEdit
        int32_t length {0};
    };

    /// 文本输入缓冲字节数，与 SDL_TEXTINPUTEVENT_TEXT_SIZE 同为 32
    #define T3D_APP_TEXTINPUTEVENT_TEXT_SIZE (32)

    /**
     * \brief 文本输入事件，字段顺序与 SDL_TextInputEvent 的 type、timestamp、windowID、text 相同
     * \remarks SDL 写明 text 为 UTF-8，超长时会拆成多条事件。RmlInputBridge 读取 text：textInput 非空且 RmlTextInputHandler::commitText 返回 true 时不再下发，否则交给 Rml::Context::ProcessTextInput。commitText 仅在正在组合（mStart 不等于 mEnd）时返回 true
     */
    struct AppTextInputEvent
    {
        /// 默认 APP_TEXTINPUT
        AppEventType type {APP_TEXTINPUT};
        /// 毫秒时间戳
        uint32_t timestamp {0};
        /// 窗口 ID
        uint32_t windowID {0};
        /// 输入文本，长度上限为 T3D_APP_TEXTINPUTEVENT_TEXT_SIZE
        char text[T3D_APP_TEXTINPUTEVENT_TEXT_SIZE] {0};
    };

    /**
     * \brief 鼠标移动，字段顺序与 SDL_MouseMotionEvent 相同
     */
    struct AppMouseMotionEvent
    {
        /// 默认 APP_MOUSEMOTION
        AppEventType type {APP_MOUSEMOTION};
        /// 毫秒时间戳
        uint32_t timestamp {0};
        /// 窗口 ID
        uint32_t windowID {0};
        /// 鼠标实例 ID。等于 T3D_APP_TOUCH_MOUSEID 时 Input 直接返回
        uint32_t which {0};
        /// 当前按钮状态，与 SDL_MouseMotionEvent::state 对齐。Input::processMouseMotion 没有读取
        uint32_t state {0};
        /// 相对窗口的 X。Input 写入鼠标位置
        int32_t x {0};
        /// 相对窗口的 Y。Input 写入鼠标位置
        int32_t y {0};
        /// X 方向相对位移。Input 累加到鼠标位移
        int32_t xrel {0};
        /// Y 方向相对位移。Input 累加到鼠标位移
        int32_t yrel {0};
    };

    /// 触摸合成的鼠标 ID，值为 (uint32_t)-1，与 SDL_TOUCH_MOUSEID 相同。Input 看到它就忽略鼠标事件
    #define T3D_APP_TOUCH_MOUSEID   ((uint32_t)-1)

    /**
     * \brief 鼠标按键，字段顺序与 SDL_MouseButtonEvent 相同
     */
    struct AppMouseButtonEvent
    {
        /// 默认 APP_FIRSTEVENT。SDL 写入 APP_MOUSEBUTTONDOWN 或 APP_MOUSEBUTTONUP
        AppEventType type {APP_FIRSTEVENT};
        /// 毫秒时间戳
        uint32_t timestamp {0};
        /// 窗口 ID
        uint32_t windowID {0};
        /// 鼠标实例 ID。等于 T3D_APP_TOUCH_MOUSEID 时 Input 直接返回
        uint32_t which {0};
        /// 按钮索引。Input 先按 x、y 写入鼠标位置；值为 0 或大于等于 kMaxMouseButtons 时不再改按钮状态。RmlInputBridge 用它转换鼠标键
        uint8_t button {0};
        /// TKEY_PRESSED 或 TKEY_RELEASED。默认 TKEY_RELEASED
        KeyState state {TKEY_RELEASED};
        /// 点击次数。SDL 写明 1 为单击、2 为双击。Input 没有读取
        uint8_t clicks {0};
        /// 填充字节
        uint8_t padding1 {0};
        /// 相对窗口的 X。Input 写入鼠标位置
        int32_t x {0};
        /// 相对窗口的 Y。Input 写入鼠标位置
        int32_t y {0};
    };

    /**
     * \brief 鼠标滚轮。这里只保留与 SDL_MouseWheelEvent 前五个字段相同的前缀
     * \remarks 当前 SDL 头在 y 之后还有 direction、preciseX、preciseY、mouseX、mouseY。本结构没有这些字段
     */
    struct AppMouseWheelEvent
    {
        /// 默认 APP_MOUSEWHEEL
        AppEventType type {APP_MOUSEWHEEL};
        /// 毫秒时间戳
        uint32_t timestamp {0};
        /// 窗口 ID
        uint32_t windowID {0};
        /// 鼠标实例 ID。等于 T3D_APP_TOUCH_MOUSEID 时 Input 直接返回
        uint32_t which {0};
        /// 水平滚动量。SDL 写明向右为正、向左为负。Input 累加到滚轮
        int32_t x {0};
        /// 垂直滚动量。SDL 写明远离用户为正、靠近用户为负。Input 累加到滚轮
        int32_t y {0};
    };

    /// 摇杆实例 ID，与 SDL_JoystickID 一样是 32 位有符号整数
    using AppJoystickID = int32_t;

    /**
     * \brief 摇杆轴移动，字段顺序与 SDL_JoyAxisEvent 相同
     */
    struct AppJoyAxisEvent
    {
        /// 默认 APP_JOYAXISMOTION
        AppEventType type {APP_JOYAXISMOTION};
        /// 毫秒时间戳
        uint32_t timestamp {0};
        /// 摇杆实例 ID
        AppJoystickID which {0};
        /// 轴索引
        uint8_t axis {0};
        /// 填充字节
        uint8_t padding1 {0};
        /// 填充字节
        uint8_t padding2 {0};
        /// 填充字节
        uint8_t padding3 {0};
        /// 轴值。SDL 写明范围是 -32768 到 32767
        int16_t value {0};
        /// 填充字节
        uint16_t padding4 {0};
    };

    /**
     * \brief 摇杆轨迹球移动，字段顺序与 SDL_JoyBallEvent 相同
     */
    struct AppJoyBallEvent
    {
        /// 默认 APP_JOYBALLMOTION
        AppEventType type {APP_JOYBALLMOTION};
        /// 毫秒时间戳
        uint32_t timestamp {0};
        /// 摇杆实例 ID
        AppJoystickID which {0};
        /// 轨迹球索引
        uint8_t ball {0};
        /// 填充字节
        uint8_t padding1 {0};
        /// 填充字节
        uint8_t padding2 {0};
        /// 填充字节
        uint8_t padding3 {0};
        /// X 方向相对位移
        int16_t xrel {0};
        /// Y 方向相对位移
        int16_t yrel {0};
    };

    /**
     * \brief 摇杆帽位置位。数值与 SDL_HAT_* 相同，可按位组合
     */
    enum JoyHat : uint8_t
    {
        /// 数值 0x00，居中
        APP_HAT_CENTERED = 0x00,
        /// 数值 0x01
        APP_HAT_UP = 0x01,
        /// 数值 0x02
        APP_HAT_RIGHT = 0x02,
        /// 数值 0x04
        APP_HAT_DOWN = 0x04,
        /// 数值 0x08
        APP_HAT_LEFT = 0x08,
        /// APP_HAT_RIGHT 与 APP_HAT_UP 的按位或
        APP_HAT_RIGHTUP = (APP_HAT_RIGHT|APP_HAT_UP),
        /// APP_HAT_RIGHT 与 APP_HAT_DOWN 的按位或
        APP_HAT_RIGHTDOWN = (APP_HAT_RIGHT|APP_HAT_DOWN),
        /// APP_HAT_LEFT 与 APP_HAT_UP 的按位或
        APP_HAT_LEFTUP = (APP_HAT_LEFT|APP_HAT_UP),
        /// APP_HAT_LEFT 与 APP_HAT_DOWN 的按位或
        APP_HAT_LEFTDOWN = (APP_HAT_LEFT|APP_HAT_DOWN),
    };

    /**
     * \brief 摇杆帽事件，字段顺序与 SDL_JoyHatEvent 相同
     */
    struct AppJoyHatEvent
    {
        /// 默认 APP_JOYHATMOTION
        AppEventType type {APP_JOYHATMOTION};
        /// 毫秒时间戳
        uint32_t timestamp {0};
        /// 摇杆实例 ID
        AppJoystickID which {0};
        /// 与 SDL_JoyHatEvent::hat 对齐。SDL 把该字节当作帽索引。C++ 类型是 JoyHat，本仓库没有读取
        JoyHat hat {APP_HAT_CENTERED};
        /// 帽位置。SDL 写明取 SDL_HAT_* 组合，0 表示居中。对应这里的 APP_HAT_*
        uint8_t value {0};
        /// 填充字节
        uint8_t padding1 {0};
        /// 填充字节
        uint8_t padding2 {0};
    };

    /**
     * \brief 摇杆按钮，字段顺序与 SDL_JoyButtonEvent 相同
     */
    struct AppJoyButtonEvent
    {
        /// 默认 APP_FIRSTEVENT。SDL 写入 APP_JOYBUTTONDOWN 或 APP_JOYBUTTONUP
        AppEventType type {APP_FIRSTEVENT};
        /// 毫秒时间戳
        uint32_t timestamp {0};
        /// 摇杆实例 ID
        AppJoystickID which {0};
        /// 按钮索引
        uint8_t button {0};
        /// 按钮状态。SDL 使用 SDL_PRESSED 或 SDL_RELEASED，与 TKEY_PRESSED、TKEY_RELEASED 同值
        uint8_t state {0};
        /// 填充字节
        uint8_t padding1 {0};
        /// 填充字节
        uint8_t padding2 {0};
    };

    /**
     * \brief 摇杆设备插拔，字段顺序与 SDL_JoyDeviceEvent 相同
     */
    struct AppJoyDeviceEvent
    {
        /// 默认 APP_FIRSTEVENT。SDL 写入 APP_JOYDEVICEADDED 或 APP_JOYDEVICEREMOVED
        AppEventType type {APP_FIRSTEVENT};
        /// 毫秒时间戳
        uint32_t timestamp {0};
        /// SDL 写明：插入事件是设备索引，拔出事件是实例 ID
        AppJoystickID which {0};
    };

    /**
     * \brief 手柄轴。可按下标使用的项从 0 到 TRIGGERRIGHT，与 SDL_GameControllerAxis 的同名项同值
     * \remarks SDL 的 INVALID 是 -1。本枚举基类型是 uint8_t，INVALID 写成 0xFF，与事件里 Uint8 轴字段中的 -1 位模式相同
     */
    enum AppGameControllerAxis : uint8_t
    {
        /// 数值 0xFF
        APP_CONTROLLER_AXIS_INVALID = 0xFF,
        /// 数值 0，左摇杆 X
        APP_CONTROLLER_AXIS_LEFTX = 0,
        /// 左摇杆 Y
        APP_CONTROLLER_AXIS_LEFTY,
        /// 右摇杆 X
        APP_CONTROLLER_AXIS_RIGHTX,
        /// 右摇杆 Y
        APP_CONTROLLER_AXIS_RIGHTY,
        /// 左扳机
        APP_CONTROLLER_AXIS_TRIGGERLEFT,
        /// 右扳机
        APP_CONTROLLER_AXIS_TRIGGERRIGHT,
        /// 紧接右扳机，作为上界
        APP_CONTROLLER_AXIS_MAX
    };

    /**
     * \brief 手柄轴移动，字段顺序与 SDL_ControllerAxisEvent 相同
     */
    struct AppControllerAxisEvent
    {
        /// 默认 APP_CONTROLLERAXISMOTION
        AppEventType type {APP_CONTROLLERAXISMOTION};
        /// 毫秒时间戳
        uint32_t timestamp {0};
        /// 手柄对应的摇杆实例 ID
        AppJoystickID which {0};
        /// 轴。默认 APP_CONTROLLER_AXIS_INVALID
        AppGameControllerAxis axis {APP_CONTROLLER_AXIS_INVALID};
        /// 填充字节
        uint8_t padding1 {0};
        /// 填充字节
        uint8_t padding2 {0};
        /// 填充字节
        uint8_t padding3 {0};
        /// 轴值。SDL 写明范围是 -32768 到 32767
        int16_t value {0};
        /// 填充字节
        uint16_t padding4 {0};
    };

    /**
     * \brief 手柄按钮。A 到 DPAD_RIGHT 与 SDL_GameControllerButton 同值
     * \remarks SDL 的 INVALID 是 -1，这里用 0xFF。SDL 的 MAX 在若干额外按钮之后，数值比这里的 MAX 大
     */
    enum AppGameControllerButton : uint8_t
    {
        /// 数值 0xFF
        APP_CONTROLLER_BUTTON_INVALID = 0xFF,
        /// 数值 0
        APP_CONTROLLER_BUTTON_A = 0,
        APP_CONTROLLER_BUTTON_B,
        APP_CONTROLLER_BUTTON_X,
        APP_CONTROLLER_BUTTON_Y,
        APP_CONTROLLER_BUTTON_BACK,
        APP_CONTROLLER_BUTTON_GUIDE,
        APP_CONTROLLER_BUTTON_START,
        APP_CONTROLLER_BUTTON_LEFTSTICK,
        APP_CONTROLLER_BUTTON_RIGHTSTICK,
        APP_CONTROLLER_BUTTON_LEFTSHOULDER,
        APP_CONTROLLER_BUTTON_RIGHTSHOULDER,
        APP_CONTROLLER_BUTTON_DPAD_UP,
        APP_CONTROLLER_BUTTON_DPAD_DOWN,
        APP_CONTROLLER_BUTTON_DPAD_LEFT,
        APP_CONTROLLER_BUTTON_DPAD_RIGHT,
        /// 紧接 DPAD_RIGHT，作为上界
        APP_CONTROLLER_BUTTON_MAX
    };

    /**
     * \brief 手柄按键，字段顺序与 SDL_ControllerButtonEvent 相同
     */
    struct AppControllerButtonEvent
    {
        /// 默认 APP_FIRSTEVENT。SDL 写入按下或松开对应的类型值
        AppEventType type {APP_FIRSTEVENT};
        /// 毫秒时间戳
        uint32_t timestamp {0};
        /// 手柄对应的摇杆实例 ID
        AppJoystickID which {0};
        /// 按钮。默认 APP_CONTROLLER_BUTTON_INVALID
        AppGameControllerButton button {APP_CONTROLLER_BUTTON_INVALID};
        /// TKEY_PRESSED 或 TKEY_RELEASED。默认 TKEY_RELEASED
        KeyState state {TKEY_RELEASED};
        /// 填充字节
        uint8_t padding1 {0};
        /// 填充字节
        uint8_t padding2 {0};
    };

    /**
     * \brief 手柄设备插拔或映射更新
     * \remarks 前三个字段与 SDL_ControllerDeviceEvent 的 type、timestamp、which 对齐。SDL 结构没有 iscapture。本仓库没有读取
     */
    struct AppControllerDeviceEvent
    {
        /// 默认 APP_FIRSTEVENT。SDL 写入插入、拔出或映射更新对应的类型值
        AppEventType type {APP_FIRSTEVENT};
        /// 毫秒时间戳
        uint32_t timestamp {0};
        /// SDL 写明：插入是设备索引，拔出或映射更新是实例 ID
        uint32_t which {0};
        /// 本结构多出的字段。SDL_ControllerDeviceEvent 没有它，本仓库没有读取
        bool iscapture {false};
        /// 填充字节
        uint8_t padding1 {0};
        /// 填充字节
        uint8_t padding2 {0};
        /// 填充字节
        uint8_t padding3 {0};
    };

    /**
     * \brief 音频设备插拔。只含与 SDL_AudioDeviceEvent 前三个字段对齐的前缀
     * \remarks SDL 的 which 在插入时是设备索引，拔出时是设备 ID，后面还有 iscapture。本结构没有 iscapture
     */
    struct AppAudioDeviceEvent
    {
        /// 默认 APP_FIRSTEVENT。SDL 写入 APP_AUDIODEVICEADDED 或 APP_AUDIODEVICEREMOVED
        AppEventType type {APP_FIRSTEVENT};
        /// 毫秒时间戳
        uint32_t timestamp {0};
        /// 与 SDL_AudioDeviceEvent::which 对齐。插入为设备索引，拔出为设备 ID
        AppJoystickID which {0};
    };

    /// 触摸设备 ID，与 SDL_TouchID 一样是 64 位有符号整数
    using AppTouchID = int64_t;
    /// 手指 ID，与 SDL_FingerID 一样是 64 位有符号整数
    using AppFingerID = int64_t;

    /**
     * \brief 触摸事件。字段到 pressure 为止与 SDL_TouchFingerEvent 相同，没有 SDL 末尾的 windowID
     */
    struct AppTouchFingerEvent
    {
        /// 默认 APP_FIRSTEVENT。SDL 写入 APP_FINGERDOWN、APP_FINGERUP 或 APP_FINGERMOTION
        AppEventType type {APP_FIRSTEVENT};
        /// 毫秒时间戳
        uint32_t timestamp {0};
        /// 触摸设备 ID。本仓库 Input 没有读取
        AppTouchID touchID {0};
        /// 手指 ID。Input 用它查找或新增触摸点
        AppFingerID fingerID {0};
        /// 归一化 X。SDL 写明范围 [0, 1]。Input 乘上窗口宽度得到像素
        float x {0.0f};
        /// 归一化 Y。SDL 写明范围 [0, 1]。Input 乘上窗口高度得到像素
        float y {0.0f};
        /// 归一化 X 变化。SDL 写明范围 [-1, 1]。Input 乘上窗口宽度后累加
        float dx {0.0f};
        /// 归一化 Y 变化。SDL 写明范围 [-1, 1]。Input 乘上窗口高度后累加
        float dy {0.0f};
        /// 压力。SDL 写明范围 [0, 1]。Input 原样写入 Touch::pressure
        float pressure {0.0f};
    };

    /// 手势 ID，与 SDL_GestureID 一样是 64 位有符号整数
    using AppGestureID = int64_t;

    /**
     * \brief 多指手势，字段顺序与 SDL_MultiGestureEvent 相同
     * \remarks SDL 头没有说明 dTheta、dDist、x、y。本仓库没有读取
     */
    struct AppMultiGestureEvent
    {
        /// 默认 APP_MULTIGESTURE
        AppEventType type {APP_MULTIGESTURE};
        /// 毫秒时间戳
        uint32_t timestamp {0};
        /// 触摸设备 ID
        AppTouchID touchID {0};
        /// 与 SDL_MultiGestureEvent::dTheta 对齐。含义见结构备注
        float dTheta {0};
        /// 与 SDL_MultiGestureEvent::dDist 对齐。含义见结构备注
        float dDist {0};
        /// 与 SDL_MultiGestureEvent::x 对齐。含义见结构备注
        float x {0};
        /// 与 SDL_MultiGestureEvent::y 对齐。含义见结构备注
        float y {0};
        /// 手指数量
        uint16_t numFingers {0};
        /// 填充字节
        uint16_t padding {0};
    };

    /**
     * \brief Dollar 手势，字段顺序与 SDL_DollarGestureEvent 相同
     * \remarks type 的默认初值是 APP_MULTIGESTURE。SDL 在这条结构上写的是 SDL_DOLLARGESTURE 或 SDL_DOLLARRECORD。error 在 SDL 头和本仓库都没有说明
     */
    struct AppDollarGestureEvent
    {
        /// 默认 APP_MULTIGESTURE。SDL 写入 APP_DOLLARGESTURE 或 APP_DOLLARRECORD
        AppEventType type {APP_MULTIGESTURE};
        /// 毫秒时间戳
        uint32_t timestamp {0};
        /// 触摸设备 ID
        AppTouchID touchID {0};
        /// 手势 ID
        AppGestureID gestureID {0};
        /// 手指数量
        uint32_t numFingers {0};
        /// 与 SDL_DollarGestureEvent::error 对齐。SDL 头未说明含义
        float error {0};
        /// 归一化的手势中心 X。SDL 如此说明
        float x {0};
        /// 归一化的手势中心 Y。SDL 如此说明
        float y {0};
    };

    /**
     * \brief 拖放事件，字段顺序与 SDL_DropEvent 相同
     */
    struct AppDropEvent
    {
        /// 默认 APP_FIRSTEVENT。SDL 写入 APP_DROPBEGIN、APP_DROPFILE、APP_DROPTEXT 或 APP_DROPCOMPLETED
        AppEventType type {APP_FIRSTEVENT};
        /// 毫秒时间戳
        uint32_t timestamp {0};
        /// 仅在本次同步事件派发期间借用的只读 UTF-8 路径/文本指针（APP_DROPBEGIN 与 APP_DROPCOMPLETED 时为 nullptr）。
        /// 派发结束后由 SDLApplication::pollEvents 统一 SDL_free 恰好一次；监听器、窗口层及编辑器不得释放，且拷贝 AppEvent 不会复制字符串，异步使用必须立即深拷贝为 String。
        char *file {nullptr};
        /// 放下时所在窗口的 ID。SDL 写明可以没有对应窗口
        uint32_t windowID {0};
    };

    /**
     * \brief 退出事件，字段顺序与 SDL_QuitEvent 相同
     */
    struct AppQuitEvent
    {
        /// 默认 APP_QUIT
        AppEventType type {APP_QUIT};
        /// 毫秒时间戳
        uint32_t timestamp {0};
    };

    /**
     * \brief 仅含 type 与 timestamp。type 默认 APP_QUIT
     * \remarks 未放入 AppEvent。本仓库没有读取
     */
    struct AppOSEvent
    {
        /// 默认 APP_QUIT
        AppEventType type {APP_QUIT};
        /// 默认 0
        uint32_t timestamp {0};
    };

    /**
     * \brief 系统窗口消息的不完整类型。本仓库没有定义
     */
    struct AppSysWMMsg;
    using AppSysWMMsg = AppSysWMMsg;

    /**
     * \brief 系统窗口消息事件，字段顺序与 SDL_SysWMEvent 相同
     */
    struct AppSysWMEvent
    {
        /// 默认 APP_SYSWMEVENT
        AppEventType type {APP_SYSWMEVENT};
        /// 毫秒时间戳
        uint32_t timestamp {0};
        /// 驱动相关消息。默认 nullptr。SDL 写明定义在 SDL_syswm.h。本仓库没有读取
        AppSysWMMsg *msg {nullptr};
    };

    /**
     * \brief 事件联合体。构造只写入 type
     * \remarks SDLApplication::pollEvents 断言 sizeof 与 SDL_Event 相同，再把 SDL_Event 按字节拷进来。EditorApp 与 LauncherApp 再按同样大小拷回 SDL_Event。padding 把大小固定为 56 字节；当前 SDL 在指针不超过 8 字节时同样补到 56 字节
     */
    union AppEvent
    {
        /**
         * \brief 把 type 设为 APP_FIRSTEVENT，其余字节不写
         */
        AppEvent() : type(APP_FIRSTEVENT) {}

        /// 函数体为空
        ~AppEvent() {}

        /// 事件类型。与各成员的 type 重叠
        AppEventType type;
        /// 共有的 type 与 timestamp
        AppCommonEvent common;
        /// 窗口事件
        AppWindowEvent window;
        /// 键盘按下或松开
        AppKeyboardEvent key;
        /// 文本编辑
        AppTextEditingEvent edit;
        /// 文本输入
        AppTextInputEvent text;
        /// 鼠标移动
        AppMouseMotionEvent motion;
        /// 鼠标按键
        AppMouseButtonEvent button;
        /// 鼠标滚轮
        AppMouseWheelEvent wheel;
        /// 摇杆轴
        AppJoyAxisEvent jaxis;
        /// 摇杆轨迹球
        AppJoyBallEvent jball;
        /// 摇杆帽
        AppJoyHatEvent jhat;
        /// 摇杆按钮
        AppJoyButtonEvent jbutton;
        /// 摇杆插拔
        AppJoyDeviceEvent jdevice;
        /// 手柄轴
        AppControllerAxisEvent caxis;
        /// 手柄按键
        AppControllerButtonEvent cbutton;
        /// 手柄插拔或映射更新
        AppControllerDeviceEvent cdevice;
        /// 音频设备插拔
        AppAudioDeviceEvent adevice;
        /// 退出
        AppQuitEvent quit;
        /// 系统窗口消息
        AppSysWMEvent syswm;
        /// 触摸
        AppTouchFingerEvent tfinger;
        /// 多指手势
        AppMultiGestureEvent mgesture;
        /// Dollar 手势
        AppDollarGestureEvent dgesture;
        /// 拖放
        AppDropEvent drop;

        /// 把联合体补到 56 字节
        uint8_t padding[56];
    };
}



#endif  /*__T3D_APP_EVENTS_H__*/
