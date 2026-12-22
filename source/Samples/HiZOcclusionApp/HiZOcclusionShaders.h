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

#ifndef __HIZ_OCCLUSION_SHADERS_H__
#define __HIZ_OCCLUSION_SHADERS_H__


#include "Tiny3D.h"


namespace Tiny3D
{
    enum class HiZShaderKind : uint32_t
    {
        /// 前置线性深度 Pass：将相机空间线性归一化深度写入单通道浮点 RT（0=近, 1=远）
        kLinearDepth = 0,

        /// 硬件 Min/Max 归约降采样 Pass：单次 SampleLevel 即可完成 2x2 硬件最大或最小归约
        kHiZReduceHW,

        /// 软件 4-tap 归约降采样 Pass：supportsSamplerMinMax == false 时的优雅降级路径
        kHiZReduceSW,

        /// 港口场景主表面：黄昏光照 + 基于 Hi-Z (maxZ - minZ) 的剪影丁达尔散射轮廓光
        kHarborSurface,

        /// 巡检无人机 / 航标发光体：自发光 + 基于 Hi-Z 深度边界的遮挡感知光晕
        kDroneBeacon,

        /// 指挥中心双路实时监控大屏：采样由 Texture::copyTo 局部子区域拼接的双相机画幅，
        /// 并在底栏叠加实时 Hi-Z Max / Min 金字塔对比条（大屏内真实 UI 元素）
        kMonitorBoard,

        /// 降级主表面：无自定义 Hi-Z 或无着色器支持时的简化光照回退
        kSurfaceFallback,
    };

    /**
     * \brief 按当前活动渲染器创建 G-19 HiZOcclusionApp 自定义着色器
     * \param [in] kind        : 着色器用途类型
     * \param [in] doubleSided : 是否关闭背面剔除
     * \param [in] disableDepth: 全屏离线降采样 Pass 是否关闭深度测试与写入
     */
    ShaderPtr createHiZOcclusionShader(HiZShaderKind kind, bool doubleSided = false, bool disableDepth = false);
}


#endif /* __HIZ_OCCLUSION_SHADERS_H__ */
