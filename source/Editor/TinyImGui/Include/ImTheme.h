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


namespace Tiny3D
{
    /**
     * \brief 编辑器主题标识。applyTheme 据此选择配色
     */
    enum class ImThemeId : int32_t
    {
        kUnityDark = 0,         ///< 默认。applyTheme 与首次 ensureInitialized 都走 setupUnityDarkColors
        kUnityLight = 1,        ///< 与 kUnityDark 落入同一分支，当前也调用 setupUnityDarkColors
        kImGuiDark = 2          ///< 调用 setupImGuiDarkColors，基于 StyleColorsDark
    };

    /**
     * \brief 编辑器语义色。染色激活时，refreshActiveColors 只乘其中一部分背景色
     */
    struct ImSemanticPalette
    {
        ImVec4 toolbarBg;               ///< 工具栏背景。ImToolBar 用作 ChildBg，染色时参与乘算
        ImVec4 statusBarBg;             ///< 状态栏背景。染色时参与乘算
        ImVec4 sectionHeaderBg;         ///< 分区头常态背景。染色时参与乘算
        ImVec4 sectionHeaderHovered;    ///< 分区头悬停背景。染色时参与乘算
        ImVec4 sectionHeaderActive;     ///< 分区头按下背景。染色时参与乘算
        ImVec4 selectionFocused;        ///< 语义选中色。染色时参与乘算
        ImVec4 selectionUnfocused;      ///< 失焦选中背景。ImTreeNode 在窗口失焦时用作 Header，染色时参与乘算
        ImVec4 searchBoxBg;             ///< 搜索框背景。染色时参与乘算
        ImVec4 searchBoxBorder;         ///< 搜索框边框。染色时参与乘算
        ImVec4 searchBoxBorderFocused;  ///< 搜索框聚焦边框。染色时参与乘算
        ImVec4 prefabText;              ///< Prefab 名称颜色。染色时不乘算
        ImVec4 axisColors[4];           ///< 分量前缀色，下标 0 到 3 对应 X、Y、Z、W。染色时不乘算
        ImVec4 logInfo;                 ///< 普通日志色。染色时不乘算
        ImVec4 logWarning;              ///< 警告色。染色时不乘算
        ImVec4 logError;                ///< 错误色。染色时不乘算
        ImVec4 globalTint;              ///< 染色乘算因子。RGB 乘到颜色上，alpha 不参与 multiplyColor
    };

    /**
     * \brief 全局 ImGui 样式与语义色板。配色保存在静态表里，有 ImGui 上下文时才写入 Style
     */
    class TINYIMGUI_API ImTheme
    {
    public:
        /**
         * \brief 切换主题，并在已有 ImGui 上下文时刷新几何度量与颜色
         * \param [in] theme : 目标主题。kImGuiDark 使用 ImGui 深色；kUnityLight、kUnityDark 以及其它值都使用 Unity 深色。默认 kUnityDark
         * \remarks 已初始化时保留调用前的 globalTint，否则保留 getDefaultGlobalTint，配色函数写完后再写回。
         *          没有当前 ImGui 上下文时跳过几何度量；refreshActiveColors 同样不会改 Style
         */
        static void applyTheme(ImThemeId theme = ImThemeId::kUnityDark);

        /// 返回 msCurrentTheme，不触发初始化。静态初值是 kUnityDark
        static ImThemeId getCurrentTheme() { return msCurrentTheme; }

        /**
         * \brief 返回当前生效的语义色板引用
         * \return msActivePalette。首次调用会先 ensureInitialized
         * \remarks 染色激活时，工具栏、状态栏、分区头、选中色与搜索框相关字段已乘过 globalTint
         */
        static const ImSemanticPalette &getPalette();

        /**
         * \brief 写入基准色板与生效色板的 globalTint
         * \param [in] tint : 新的乘算因子。不校验分量范围
         * \remarks 尚未初始化时先按 Unity 深色填表。仅当染色已激活时才 refreshActiveColors
         */
        static void setGlobalTint(const ImVec4 &tint);

        /// 返回基准色板的 globalTint，不触发初始化。填表之前该值是零初始化结果
        static const ImVec4 &getGlobalTint() { return msBasePalette.globalTint; }

        /// 返回 (0.8, 0.8, 0.8, 1)，不读也不写当前主题状态
        static ImVec4 getDefaultGlobalTint() { return ImVec4(0.800f, 0.800f, 0.800f, 1.00f); }

        /**
         * \brief 切换染色是否作用于生效色与 ImGui Style
         * \param [in] active : 为 true 时后续刷新按 globalTint 乘色，为 false 时恢复未乘色
         * \remarks 尚未初始化时先按 Unity 深色填表。与当前状态相同时直接返回
         */
        static void setTintActive(bool active);

        /// 返回染色开关，不触发初始化。静态初值是 false
        static bool isTintActive() { return msTintActive; }

    private:
        /**
         * \brief 尚未初始化时用 Unity 深色填基准色与生效色板，并置已初始化
         * \remarks 不修改 msCurrentTheme，也不写入 ImGui Style
         */
        static void ensureInitialized();

        /**
         * \brief 设置边距、间距、边框、圆角与对齐
         * \param [in,out] style : 要改写的 ImGui 样式。不修改 Colors
         */
        static void setupGeometryMetrics(ImGuiStyle &style);

        /**
         * \brief 写入 Unity 深色的 ImGui 颜色与语义色板
         * \param [out] colors : 长度至少为 ImGuiCol_COUNT 的颜色表
         * \param [out] palette : 语义色板。globalTint 设为 getDefaultGlobalTint
         */
        static void setupUnityDarkColors(ImVec4 *colors, ImSemanticPalette &palette);

        /**
         * \brief 以 StyleColorsDark 为底写入颜色表，并把 WindowBg 的 alpha 设为 1
         * \param [out] colors : 长度至少为 ImGuiCol_COUNT 的颜色表
         * \param [out] palette : 由该 Style 映射出的语义色。globalTint 设为 getDefaultGlobalTint
         */
        static void setupImGuiDarkColors(ImVec4 *colors, ImSemanticPalette &palette);

        /**
         * \brief 由基准色生成生效色板；存在 ImGui 上下文时同步 Style 颜色
         * \remarks 染色激活时乘工具栏、状态栏、分区头、选中色与搜索框字段，以及全部 ImGuiCol；alpha 保持原值。
         *          Prefab 文字、轴颜色和日志颜色不乘。没有上下文时只更新色板后返回。
         *          开启 Viewports 时把 WindowRounding 置 0，并把 WindowBg 的 alpha 置 1
         */
        static void refreshActiveColors();

        /**
         * \brief 按通道相乘 RGB，并把结果限制在 [0, 1]
         * \param [in] color : 原颜色。alpha 原样返回
         * \param [in] tint : 乘算因子。其 alpha 不使用
         * \return 乘算后的颜色
         */
        static ImVec4 multiplyColor(const ImVec4 &color, const ImVec4 &tint);

    private:
        static bool               msInitialized;
        static ImThemeId          msCurrentTheme;
        static bool               msTintActive;
        static ImVec4             msBaseColors[ImGuiCol_COUNT];
        static ImSemanticPalette  msBasePalette;
        static ImSemanticPalette  msActivePalette;
    };
}
