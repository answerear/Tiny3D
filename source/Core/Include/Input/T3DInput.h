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
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 ******************************************************************************/

#ifndef __T3D_INPUT_H__
#define __T3D_INPUT_H__


#include "T3DPrerequisites.h"
#include "T3DSingleton.h"
#include "Application/T3DApplication.h"


namespace Tiny3D
{
    /**
     * \brief 鼠标按键索引，与 AppMouseButtonEvent::button 使用同一套取值
     * \remarks 平台把 SDL_Event 整段拷贝进 AppEvent，因此取值为 1–5，与 SDL_BUTTON_* 相同。
     *          索引 0 以及大于等于 Input::kMaxMouseButtons 的值不会写入按钮状态。
     */
    enum class MouseButton : uint8_t
    {
        Left = 1,
        Middle = 2,
        Right = 3,
        X1 = 4,
        X2 = 5
    };

    /**
     * \brief 一根触摸所处的阶段
     */
    enum class TouchPhase : uint8_t
    {
        /// 按下。本帧后续的移动事件保持该阶段，并把位移累加到 delta
        Began = 0,
        /// 移动，且写入前阶段不是 Began。列表中尚无该手指时，移动事件会直接记成此阶段
        Moved,
        /// endFrame 留给仍在跟踪的触摸，同时把 delta 清零
        Stationary,
        /// 抬起。endFrame 会从列表中移除
        Ended,
        /// Touch 的默认阶段。未启用或下标越界的 getTouch 返回此阶段；endFrame 会把它从列表中移除
        Canceled
    };

    /**
     * \brief 一根手指的当前状态
     * \remarks fingerId 来自触摸事件。position 与 delta 是窗口像素，由规范化坐标乘窗口宽高得到。
     *          pressure 原样取自事件。默认 fingerId、坐标、delta、pressure 均为 0，phase 为 Canceled。
     */
    struct Touch
    {
        int64_t     fingerId {0};
        Vector2     position {0.0f, 0.0f};
        Vector2     delta {0.0f, 0.0f};
        Real        pressure {0.0f};
        TouchPhase  phase {TouchPhase::Canceled};
    };

    /**
     * \brief 把 OS 事件累积成可按帧查询的键盘、鼠标和触摸状态的单例
     * \remarks Agent 创建本对象并注册为应用事件监听；帧末调用 endFrame，进入后台时调用 reset。
     *          setEnabled(false) 之后，事件处理仍会更新内部状态。各查询对启用标志的处理见对应函数。
     */
    class T3D_ENGINE_API Input : public Singleton<Input>, public IAppEventListener
    {
        friend class Agent;

    public:
        static const uint32_t kMaxTouches = 16;
        static const uint32_t kMaxMouseButtons = 6;

        /// 构造时调用 reset
        Input();
        /// 析构
        ~Input() override;

        /**
         * \brief 应用事件入口，转发给 processEvent
         * \param [in] event : OS 事件
         */
        void onAppEvent(const AppEvent &event) override;

        /**
         * \brief 按事件类型更新键盘、鼠标、触摸或窗口状态
         * \param [in] event : OS 事件
         * \remarks 处理按键按下/松开、鼠标移动、鼠标按钮、滚轮、单指触摸和窗口事件。
         *          其他类型忽略。启用与否都会更新对应状态。
         */
        void processEvent(const AppEvent &event);

        /**
         * \brief 帧末清掉按键与鼠标按钮的按下/松开边沿、鼠标相对位移和滚轮，并整理触摸列表
         * \remarks 扫描码、键码和鼠标按钮的 held 保留，down 与 up 清掉。
         *          阶段为 Ended 或 Canceled 的触摸被移除。其余触摸的 delta 置零，阶段改为 Stationary。
         */
        void endFrame();

        /**
         * \brief 清空扫描码、键码、修饰键、鼠标按钮、鼠标相对位移、滚轮和全部触摸
         * \remarks 鼠标位置、启用标志、窗口尺寸和指针映射保持原值。
         *          构造、窗口键盘失焦（APP_WINDOWEVENT_FOCUS_LOST）以及 Agent 进入后台时会调用。
         */
        void reset();

        /// 写入启用标志，不改动已累积的按键、鼠标或触摸状态
        void setEnabled(bool enabled) { mEnabled = enabled; }
        /// 返回当前启用标志
        bool isEnabled() const { return mEnabled; }

        /**
         * \brief 该虚拟键当前是否按住
         * \param [in] key : 虚拟键码
         * \return 未启用，或键表中没有该键时返回 false；否则返回 held
         * \note 键值在 a–z 且没有小写记录时，再查找对应大写键
         */
        bool getKey(KeyCode key) const;
        /**
         * \brief 该虚拟键本帧是否出现按下边沿
         * \param [in] key : 虚拟键码
         * \return 未启用，或键表中没有该键时返回 false；否则返回 down
         * \note 边沿保持到 endFrame。重复按键事件不会再次置位。小写 a–z 的查找规则与 getKey(KeyCode) 相同
         */
        bool getKeyDown(KeyCode key) const;
        /**
         * \brief 该虚拟键本帧是否出现松开边沿
         * \param [in] key : 虚拟键码
         * \return 未启用，或键表中没有该键时返回 false；否则返回 up
         * \note 边沿保持到 endFrame。小写 a–z 的查找规则与 getKey(KeyCode) 相同
         */
        bool getKeyUp(KeyCode key) const;

        /**
         * \brief 该扫描码当前是否按住
         * \param [in] scancode : 物理扫描码
         * \return 未启用，或扫描码大于等于 APP_NUM_SCANCODES 时返回 false；否则返回 held
         */
        bool getKey(ScanCode scancode) const;
        /**
         * \brief 该扫描码本帧是否出现按下边沿
         * \param [in] scancode : 物理扫描码
         * \return 未启用，或扫描码大于等于 APP_NUM_SCANCODES 时返回 false；否则返回 down
         * \note 边沿保持到 endFrame。重复按键事件不会再次置位
         */
        bool getKeyDown(ScanCode scancode) const;
        /**
         * \brief 该扫描码本帧是否出现松开边沿
         * \param [in] scancode : 物理扫描码
         * \return 未启用，或扫描码大于等于 APP_NUM_SCANCODES 时返回 false；否则返回 up
         * \note 边沿保持到 endFrame
         */
        bool getKeyUp(ScanCode scancode) const;

        /**
         * \brief 返回最近一次键盘事件写入的修饰键位
         * \return 未启用时返回 0；否则返回该 16 位修饰键字段
         */
        uint16_t getModifiers() const { return mEnabled ? mModifiers : 0; }

        /**
         * \brief 该鼠标按键当前是否按住
         * \param [in] button : 鼠标按键
         * \return 未启用或按键索引无效时返回 false；否则返回 held
         * \note which 为 T3D_APP_TOUCH_MOUSEID 的按钮事件不写入状态
         */
        bool getMouseButton(MouseButton button) const;
        /**
         * \brief 该鼠标按键本帧是否出现按下边沿
         * \param [in] button : 鼠标按键
         * \return 未启用或按键索引无效时返回 false；否则返回 down
         * \note 边沿保持到 endFrame。which 为 T3D_APP_TOUCH_MOUSEID 的按钮事件不写入状态
         */
        bool getMouseButtonDown(MouseButton button) const;
        /**
         * \brief 该鼠标按键本帧是否出现松开边沿
         * \param [in] button : 鼠标按键
         * \return 未启用或按键索引无效时返回 false；否则返回 up
         * \note 边沿保持到 endFrame。which 为 T3D_APP_TOUCH_MOUSEID 的按钮事件不写入状态
         */
        bool getMouseButtonUp(MouseButton button) const;

        /**
         * \brief 返回经指针映射后的鼠标位置
         * \return 已开启映射时为渲染目标坐标，否则为事件写入的窗口坐标。禁用时同样返回该位置
         * \note 位置来自鼠标移动、鼠标按钮和 warpMouse。which 为 T3D_APP_TOUCH_MOUSEID 的移动与按钮事件不更新位置
         */
        Vector2 getMousePosition() const;
        /**
         * \brief 返回本帧累积的鼠标相对位移
         * \return 未启用时返回零向量；否则返回 xrel、yrel 的累加值，与指针映射的目标尺寸无关
         * \note which 为 T3D_APP_TOUCH_MOUSEID 的移动事件不计入。endFrame 将其清零
         */
        Vector2 getMouseDelta() const;
        /**
         * \brief 返回本帧累积的滚轮偏移
         * \return 未启用时返回零向量；否则返回滚轮事件 x、y 的累加值
         * \note which 为 T3D_APP_TOUCH_MOUSEID 的滚轮事件不计入。endFrame 将其清零
         */
        Vector2 getMouseScrollDelta() const;

        /**
         * \brief 设置窗口矩形到渲染目标尺寸的指针映射
         * \param [in] viewRect : 窗口坐标矩形，使用 left、top、right、bottom
         * \param [in] targetSize : 渲染目标的 width 与 height
         * \remarks right 不大于 left、bottom 不大于 top，或目标宽、高为 0 时关闭映射并返回，已保存的矩形和目标尺寸不变。
         *          关闭映射后 mapPointer 与 unmapPointer 按原样返回输入坐标。
         */
        void setPointerMapping(const Rect &viewRect, const Size &targetSize);
        /**
         * \brief 把窗口坐标换算到渲染目标坐标
         * \param [in] windowPos : 窗口坐标
         * \return 未开启映射时原样返回。开启时用窗口位置相对 viewRect 的比例乘目标宽高，结果不裁剪
         */
        Vector2 mapPointer(const Vector2 &windowPos) const;
        /**
         * \brief 把渲染目标坐标换算回窗口坐标
         * \param [in] targetPos : 渲染目标坐标
         * \return 未开启映射时原样返回。开启时用目标坐标相对目标宽高的比例还原到 viewRect
         */
        Vector2 unmapPointer(const Vector2 &targetPos) const;

        /**
         * \brief 返回当前跟踪的触摸数量
         * \return 未启用时返回 0；否则返回列表长度，不超过 kMaxTouches
         */
        uint32_t getTouchCount() const;
        /**
         * \brief 按列表下标复制一份触摸状态
         * \param [in] index : 下标，有效范围为 [0, getTouchCount())
         * \return 未启用或下标越界时返回默认 Touch；否则返回对应项的副本
         */
        Touch getTouch(uint32_t index) const;

        /**
         * \brief 显示或隐藏系统鼠标光标
         * \param [in] visible : true 显示，false 隐藏
         * \remarks 转发给默认渲染窗口的 OS 窗口。Agent、默认渲染窗口或 OS 窗口不存在时直接返回。
         */
        void setCursorVisible(bool visible);
        /**
         * \brief 开关相对鼠标模式
         * \param [in] enable : true 开启，false 关闭
         * \remarks 转发给 OS 窗口的 setRelativeMouseMode。窗口不存在时直接返回。
         */
        void setMouseCapture(bool enable);
        /**
         * \brief 把系统光标移到窗口客户区坐标，并记下该鼠标位置
         * \param [in] x : 窗口客户区 x
         * \param [in] y : 窗口客户区 y
         * \remarks OS 窗口存在时转发 warpMouse。无论窗口是否存在，内部鼠标位置都会写成 (x, y)，
         *          之后 getMousePosition 仍会对其做指针映射。
         */
        void warpMouse(int32_t x, int32_t y);

    private:
        /**
         * \brief 一个扫描码、键码或鼠标按键的按住状态和本帧边沿
         * \remarks held 表示当前按住。down、up 分别在按下、松开的那一帧置位，由 endFrame 清掉。
         */
        struct ButtonState
        {
            bool held {false};
            bool down {false};
            bool up {false};
        };

        /**
         * \brief 扫描码是否落在状态数组范围内
         * \param [in] scancode : 物理扫描码
         * \return 转为 uint32_t 后小于 APP_NUM_SCANCODES 时返回 true
         */
        bool isScanCodeValid(ScanCode scancode) const;
        /**
         * \brief 鼠标按键索引是否能写入按钮数组
         * \param [in] button : 鼠标按键
         * \return 索引大于 0 且小于 kMaxMouseButtons 时返回 true
         */
        bool isMouseButtonValid(MouseButton button) const;
        /**
         * \brief 在键码表中查找按键状态
         * \param [in] key : 虚拟键码
         * \return 找到时返回表中状态的地址；没有记录时返回 nullptr
         * \note 键值在 a–z 且没有小写记录时，再查找对应大写键。只查找，不插入表项
         */
        const ButtonState *findKeyState(KeyCode key) const;
        /**
         * \brief 取得把触摸规范化坐标换成像素时使用的窗口宽高
         * \param [out] width : 宽度，结果至少为 1
         * \param [out] height : 高度，结果至少为 1
         * \remarks 先取窗口尺寸事件记下的宽高。有一维不大于 0、Agent 存在且默认渲染窗口非空时，
         *          两维都改写成该窗口描述符的宽高。最后仍不大于 0 的维写成 1。
         */
        void getWindowSize(int32_t &width, int32_t &height) const;
        /**
         * \brief 取得默认渲染窗口对应的 OS 窗口
         * \return Agent 不存在、没有默认渲染窗口，或 OS 窗口指针为空时返回 nullptr
         */
        Window *getOSWindow() const;
        /**
         * \brief 把规范化坐标乘以窗口宽高，得到像素坐标
         * \param [in] nx : 规范化 x
         * \param [in] ny : 规范化 y
         * \return 像素坐标。宽高来自 getWindowSize
         */
        Vector2 toPixel(float nx, float ny) const;

        /**
         * \brief 用键盘事件更新修饰键、扫描码槽和键码槽
         * \param [in] evt : 键盘事件
         * \remarks 修饰键整段替换为本次事件的 modifiers。按下时，非 repeat 且此前未按住才置 down，并置 held、清 up。
         *          松开时若此前按住则置 up，并清 held 与 down。扫描码无效时跳过扫描码槽，键码表和修饰键仍会更新。
         */
        void processKey(const AppKeyboardEvent &evt);
        /**
         * \brief 用鼠标移动事件更新位置，并累加相对位移
         * \param [in] evt : 鼠标移动事件
         * \note which 为 T3D_APP_TOUCH_MOUSEID 时直接返回，位置和位移都不改
         */
        void processMouseMotion(const AppMouseMotionEvent &evt);
        /**
         * \brief 用鼠标按钮事件更新位置和按钮边沿
         * \param [in] evt : 鼠标按钮事件
         * \remarks which 为 T3D_APP_TOUCH_MOUSEID 时直接返回，位置和按钮都不改。
         *          button 为 0 或大于等于 kMaxMouseButtons 时，位置已更新，按钮状态保持原值。
         *          有效按下时，此前未按住才置 down，然后置 held 并清 up。
         *          松开时，此前按住才置 up，然后清 held 与 down。
         */
        void processMouseButton(const AppMouseButtonEvent &evt);
        /**
         * \brief 把滚轮事件的 x、y 累加到本帧滚轮偏移
         * \param [in] evt : 滚轮事件
         * \note which 为 T3D_APP_TOUCH_MOUSEID 时直接返回
         */
        void processMouseWheel(const AppMouseWheelEvent &evt);
        /**
         * \brief 按触摸事件更新或追加一根手指
         * \param [in] evt : 触摸事件。x、y、dx、dy 为规范化值，写入前换成窗口像素
         * \remarks 按下：没有该手指时追加，追加失败则返回。定位成功后写入位置、清零 delta、写入 pressure，阶段为 Began。
         *          移动：没有该手指时追加，追加失败则返回。定位成功后更新位置与 pressure 并累加 delta；阶段已是 Began 则保持，否则写成 Moved。
         *          抬起：没有该手指则返回。否则更新位置与 pressure、累加 delta，阶段写成 Ended。
         *          其他事件类型不改列表。
         */
        void processTouch(const AppTouchFingerEvent &evt);
        /**
         * \brief 处理窗口尺寸变化和键盘失焦
         * \param [in] evt : 窗口事件
         * \remarks RESIZED 与 SIZE_CHANGED 把 data1、data2 记为窗口宽高。
         *          FOCUS_LOST 调用 reset。其他窗口事件忽略。
         */
        void processWindow(const AppWindowEvent &evt);

        /**
         * \brief 按手指 ID 在当前触摸列表中查找
         * \param [in] fingerId : 手指 ID
         * \return 找到时返回下标；没有则返回 -1
         */
        int32_t findTouch(int64_t fingerId) const;
        /**
         * \brief 在触摸列表末尾追加一根手指
         * \param [in] fingerId : 手指 ID
         * \return 数量已达 kMaxTouches 时返回 -1；否则返回新下标。新项只写入 fingerId，其余为 Touch 默认值
         */
        int32_t addTouch(int64_t fingerId);

    private:
        bool        mEnabled {true};
        uint16_t    mModifiers {0};
        int32_t     mWindowWidth {0};
        int32_t     mWindowHeight {0};

        bool        mPointerMapped {false};
        float       mMapLeft {0.0f};
        float       mMapTop {0.0f};
        float       mMapWidth {1.0f};
        float       mMapHeight {1.0f};
        float       mMapTargetWidth {1.0f};
        float       mMapTargetHeight {1.0f};

        ButtonState mScanKeys[APP_NUM_SCANCODES] {};
        TUnorderedMap<uint32_t, ButtonState> mKeyCodes {};

        ButtonState mMouseButtons[kMaxMouseButtons] {};
        Vector2     mMousePosition {0.0f, 0.0f};
        Vector2     mMouseDelta {0.0f, 0.0f};
        Vector2     mMouseScroll {0.0f, 0.0f};

        Touch       mTouches[kMaxTouches] {};
        uint32_t    mTouchCount {0};
    };

    #define T3D_INPUT   (Input::getInstance())

    T3D_EXTERN_SINGLETON(Input)
}


#endif  /*__T3D_INPUT_H__*/
