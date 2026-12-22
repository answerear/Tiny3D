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

#ifndef __T3D_SETTINGS_H__
#define __T3D_SETTINGS_H__


#include "T3DPrerequisites.h"
#include "Render/T3DRenderConstant.h"


namespace Tiny3D
{
    /**
     * \brief 窗口、渲染器、Shader LOD 与动态合批的配置
     * \remarks createDefaultRenderWindow 读取全屏、可调整大小、宽高、Left/Top、色深、标题、垂直同步和图标。MSAA 字段不参与建窗。renderer 交给 initRenderer。maxShaderLOD 交给 Material::computeEffectiveMaxLOD。enableDynamicBatch 在 Agent::init 里写入管线
     */
    TSTRUCT()
    struct RenderSettings
    {
        TPROPERTY()
        bool    fullscreen = false;   ///< 写入建窗描述的 IsFullscreen

        TPROPERTY()
        bool    resizable = false;    ///< 写入建窗描述的 IsResizable

        TPROPERTY()
        int32_t width = 1280;         ///< 写入建窗描述的 Width，默认 1280

        TPROPERTY()
        int32_t height = 720;         ///< 写入建窗描述的 Height，默认 720

        TPROPERTY()
        int32_t x = 100;              ///< 写入建窗描述的 Left，默认 100

        TPROPERTY()
        int32_t y = 100;              ///< 写入建窗描述的 Top，默认 100

        TPROPERTY()
        int32_t colorDepth = 32;      ///< 写入建窗描述的 ColorDepth，默认 32

        TPROPERTY()
        String  title = "Tiny3D Sample";  ///< 先写入标题，再改成带版本代号和版本号的字符串

        TPROPERTY()
        int32_t MSAA = 16;            ///< 默认 16。createDefaultRenderWindow 不读它，Count 写死为 4、Quality 写死为 0

        TPROPERTY()
        bool    vsync = false;        ///< 写入建窗描述的 IsVsync

        TPROPERTY()
        String  renderer = "Direct3D11";  ///< initRenderer 用这个名字查找 RHI；找不到返回 T3D_ERR_PLG_NOT_LOADED

        TPROPERTY()
        String  iconPath = "";        ///< 写入建窗描述的 IconPath，默认空字符串

        TPROPERTY()
        uint32_t maxShaderLOD = UINT32_MAX; ///< Material::computeEffectiveMaxLOD 把它和着色器 maxLOD 取较小值

        TPROPERTY()
        bool    enableDynamicBatch = false; ///< Agent::init 在管线非空时传给 RenderPipeline::enableDynamicBatch

        TPROPERTY()
        TransparentMode defaultTransparentMode = TransparentMode::kSortedAlpha; ///< 新建 Camera 继承的默认透明渲染模式

        TPROPERTY()
        bool    useReversedZ = false; ///< 新建 Camera 是否默认启用 Reversed-Z（需要后端支持 supportsReversedZ）
    };

    /**
     * \brief 可序列化的日志配置字段
     * \remarks Agent::initLogSystem 不读取本结构，日志以 startup(1000, "Agent", true, true) 启动
     */
    TSTRUCT()
    struct LogSettings
    {
        TPROPERTY()
        int32_t appID = 1000;         ///< 默认 1000

        TPROPERTY()
        String  tag = "Tiny3D";       ///< 默认 "Tiny3D"

        TPROPERTY()
        String level = "DEBUG";       ///< 默认 "DEBUG"

        TPROPERTY()
        int32_t expired = 7;          ///< 默认 7

        TPROPERTY()
        int32_t cacheSize = 50;       ///< 默认 50

        TPROPERTY()
        int32_t cacheTime = 10000;    ///< 默认 10000
    };

    /**
     * \brief 插件加载配置
     */
    TSTRUCT()
    struct PluginSettings
    {
        TPROPERTY()
        String  pluginPath = ".";     ///< 插件目录。Agent::loadPlugins 对绝对路径原样使用，否则拼在应用目录后面

        TPROPERTY()
        TList<String> plugins;        ///< loadPlugins 按顺序传给 loadPlugin 的名称
    };

    /// 组件更新顺序表：类名列表，下标越小越先更新
    using ComponentUpdateOrders = TList<String>;

    /**
     * \brief 组件更新顺序配置；构造时写入默认顺序
     * \remarks 默认顺序：Transform3D → Camera → Geometry → Behaviour。
     *          未列出的类型进入无序更新队列；Behaviour 派生类落在 Behaviour 段位。
     */
    TSTRUCT()
    struct ComponentSettings
    {
        TPROPERTY()
        /// 类名列表。GameObject 构造时按下标建更新槽；putUpdatingQueue 先按类名精确匹配
        ComponentUpdateOrders updateOrders;

        /**
         * \brief 依次写入 "Transform3D"、"Camera"、"Geometry"、"Behaviour"
         */
        ComponentSettings()
        {
            updateOrders.emplace_back("Transform3D");
            updateOrders.emplace_back("Camera");
            updateOrders.emplace_back("Geometry");
            // 脚本组件段位：让继承自 Behaviour 的脚本具有确定的更新次序，
            // 而不是落入无序更新队列（见 Behaviour 设计文档 §4.4）
            updateOrders.emplace_back("Behaviour");
        }
    };

    /**
     * \brief 全局时间配置，由 Agent::initTime 注入 Time 单例
     */
    TSTRUCT()
    struct TimeSettings
    {
        /// 默认 20。Agent::initTime 传给 Time::setFixedDeltaTime，0 会被写成 1
        TPROPERTY()
        uint64_t fixedDeltaTimeMS = 20;

        /// 默认 333。Agent::initTime 传给 Time::setMaximumDeltaTime；tick 把单帧墙钟差钳到不超过该值
        TPROPERTY()
        uint64_t maximumDeltaTimeMS = 333;

        /// 默认 1000。Agent::initTime 传给 Time::setTimeScale，tick 按千分比缩放 mDeltaTime
        TPROPERTY()
        uint32_t timeScalePermille = 1000;
    };

    /**
     * \brief 启动场景 UUID 字符串、业务插件名和 bundle 路径
     * \remarks Player 的 --project 路径把 Game.tasset 反序列化进本结构：gamePluginName 传给 loadPluginFromPath，目录是工程下 Library/CppAssemblies/Runtime；startupSceneUUID 经 UUID::fromString 后 loadScene。该路径不读 bundlePath。没有 --project 时 Player 复制 Settings::gameSettings 后返回 T3D_ERR_NOT_IMPLEMENT
     */
    TSTRUCT()
    struct GameSettings
    {
        /// 启动场景 UUID 的字符串。Player 在为空时返回 T3D_ERR_INVALID_PARAM
        TPROPERTY()
        String startupSceneUUID {};

        /// 业务插件名，不含平台前后缀。Player 在为空时返回 T3D_ERR_INVALID_PARAM
        TPROPERTY()
        String gamePluginName {};

        /// 默认 "Data/bundle"。Player 当前两条启动路径都不读取它
        TPROPERTY()
        String bundlePath {"Data/bundle"};
    };

    /**
     * \brief 引擎总配置聚合体（配置文件反序列化目标 / init 入参）
     */
    TSTRUCT()
    struct T3D_ENGINE_API Settings
    {
        TPROPERTY()
        RenderSettings  renderSettings {};   ///< 窗口、渲染器、Shader LOD 与动态合批

        TPROPERTY()
        LogSettings     logSettings {};      ///< 日志配置字段。Agent::initLogSystem 不读取

        TPROPERTY()
        PluginSettings  pluginSettings {};   ///< 插件目录与 loadPlugin 名称列表

        TPROPERTY()
        ComponentSettings   componentSettins {}; ///< 组件更新顺序。成员名拼写为 componentSettins

        TPROPERTY()
        TimeSettings        timeSettings {}; ///< 由 Agent::initTime 写入 Time

        TPROPERTY()
        GameSettings        gameSettings {}; ///< 与 GameSettings 相同的一组字段。Player 的 --project 路径另从 Game.tasset 反序列化
    };
}


#endif    /*__T3D_SETTINGS_H__*/
