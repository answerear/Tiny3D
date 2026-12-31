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


#ifndef __T3D_RHI_CONSTANT_H__
#define __T3D_RHI_CONSTANT_H__


#include "T3DTypedef.h"

namespace Tiny3D
{
    /// 最大同时支持的多渲染目标（MRT）数量
    const uint32_t T3D_MAX_RENDER_TARGET = 8;

    /**
     * \brief ShaderLab 内置标签名、队列字面量及队列/光照模式枚举定义
     */
    namespace ShaderLab
    {
        /// ShaderLab 内置标签：渲染队列（Queue）
        const char *const kBuiltinTagQueue = "Queue";
        /// ShaderLab 内置标签：光照模式（LightMode）
        const char *const kBuiltinTagLightMode = "LightMode";

        /// 内置 Queue 标签字符串：背景队列（对应 kBuiltinQueueBkgnd）
        const char *const kBuiltinQueueBkgndStr = "Background";
        /// 内置 Queue 标签字符串：不透明几何体队列（对应 kBuiltinQueueGeometry）
        const char *const kBuiltinQueueGeometryStr = "Geometry";
        /// 内置 Queue 标签字符串：Alpha Test 队列（对应 kBuiltinQueueAlphaTest）
        const char *const kBuiltinQueueAlphaTestStr = "AlphaTest";
        /// 内置 Queue 标签字符串：透明物体队列（对应 kBuiltinQueueTransparent）
        const char *const kBuiltinQueueTransparentStr = "Transparent";
        /// 内置 Queue 标签字符串：场景覆盖队列（对应 kBuiltinQueueOverlay）
        const char *const kBuiltinQueueOverlayStr = "Overlay";

        /// 内置 LightMode 标签字符串：未指定光照模式（对应 kBuiltinLightModeNone）
        const char *const kBuiltinLightModeNoneStr = "None";
        /// 内置 LightMode 标签字符串：阴影投射 Pass（对应 kBuiltinLightModeShadowCaster）
        const char *const kBuiltinLightModeShadowCasterStr = "ShadowCaster";
        /// 内置 LightMode 标签字符串：前向渲染主光照 Pass（对应 kBuiltinLightModeForwardBase）
        const char *const kBuiltinLightModeForwardBaseStr = "ForwardBase";
        /// 内置 LightMode 标签字符串：前向渲染附加光照 Pass（对应 kBuiltinLightModeForwardAdd）
        const char *const kBuiltinLightModeForwardAddStr = "ForwardAdd";
        /// 内置 LightMode 标签字符串：顺序无关透明链表构建 Pass（对应 kBuiltinLightModeOITBuild）
        const char *const kBuiltinLightModeOITBuildStr = "OITBuild";

        /**
         * \brief ShaderLab 内置渲染队列优先级数值
         */
        enum BuiltinQueueValue : uint32_t
        {
            /// 背景物体，通常最先渲染
            kBuiltinQueueBkgnd = 0,
            /// 不透明几何体默认队列
            kBuiltinQueueGeometry = 2000,
            /// Alpha Test 裁剪透明物体队列
            kBuiltinQueueAlphaTest = 2450,
            /// 透明物体队列，通常在不透明物体之后渲染
            kBuiltinQueueTransparent = 3000,
            /// 场景内覆盖效果（镜头光晕、描边等），在当前相机场景内最后渲染并仍经过后处理；
            /// 屏幕空间 UI 需在后处理之后绘制，不应使用此队列
            kBuiltinQueueOverlay = 4000,
        };

        /**
         * \brief ShaderLab 内置 Pass 光照模式标识
         */
        enum BuiltinLightModeValue : uint32_t
        {
            /// 未指定光照模式（默认占位值）
            kBuiltinLightModeNone = static_cast<uint32_t>(-1),
            /// 阴影投射 Pass，用于生成阴影贴图
            kBuiltinLightModeShadowCaster = 0x10000,
            /// 前向渲染主光照 Pass
            kBuiltinLightModeForwardBase,
            /// 前向渲染附加光照 Pass
            kBuiltinLightModeForwardAdd,
            /// 顺序无关透明（PPLL OIT）片元链表构建 Pass
            kBuiltinLightModeOITBuild,
        };
    }

    /**
     * \brief 相机透明队列渲染模式
     */
    TENUM()
    enum class TransparentMode : uint32_t
    {
        kSortedAlpha = 0,   ///< 默认：按距离从后往前排序并 Alpha 混合
        kOITLinkedList,     ///< 逐像素链表 OIT（需要完整的 PS UAV + Counter 能力）
    };
    
    /**
     * \brief 颜色与 Alpha 混合因子
     */
    TENUM()
    enum class BlendFactor : uint32_t
    {
        kOne = 0,               ///< 1.0
        kZero,                  ///< 0.0
        kDstColor,              ///< 目标颜色 C_dst
        kSrcColor,              ///< 源颜色 C_src
        kOneMinusDstColor,      ///< 1 - C_dst
        kOneMinusSrcColor,      ///< 1 - C_src
        kDstAlpha,              ///< 目标 Alpha A_dst
        kSrcAlpha,              ///< 源 Alpha A_src
        kOneMinusDstAlpha,      ///< 1 - A_dst
        kOneMinusSrcAlpha,      ///< 1 - A_src
        kSrcAlphaSaturate,      ///< RGB 为 min(A_src, 1 - A_dst)，Alpha 为 1
        kBlendConstant,         ///< RHIContext::setBlendConstant 设置的常量 C_const，用作 Alpha 因子时取 A_const
        kOneMinusBlendConstant, ///< 1 - C_const
        kSrc1Color,             ///< 像素着色器第二个颜色输出 C_src1（双源混合，见 RHICapabilities::checkBlendDesc）
        kOneMinusSrc1Color,     ///< 1 - C_src1
        kSrc1Alpha,             ///< A_src1
        kOneMinusSrc1Alpha,     ///< 1 - A_src1
    };

    /**
     * \brief 颜色与 Alpha 混合运算
     */
    TENUM()
    enum class BlendOperation : uint32_t
    {
        kAdd,               ///< C_result = C_src * F_src + C_dst * F_dst
        kSubtract,          ///< C_result = C_src * F_src - C_dst * F_dst
        kReverseSubtract,   ///< C_result = C_dst * F_dst - C_src * F_src
        kMin,               ///< 取源与目标的分量最小值
        kMax                ///< 取源与目标的分量最大值
    };

    /**
     * \brief 混合阶段颜色通道写掩码（可按位组合）
     */
    TENUM()
    enum BlendColorWriteMask : uint8_t
    {
        kWriteMaskNone = 0,         ///< 不写入任何颜色通道
        kWriteMaskAlpha = 1 << 0,   ///< 允许写入 Alpha 通道
        kWriteMaskRed = 1 << 1,     ///< 允许写入 Red 通道
        kWriteMaskGreen = 1 << 2,   ///< 允许写入 Green 通道
        kWriteMaskBlue = 1 << 3,    ///< 允许写入 Blue 通道
        kWriteMaskAll = 0x0F        ///< 允许写入全部 RGBA 通道
    };

    /**
     * \brief 比较函数，用于深度测试、模板测试及比较型纹理采样
     */
    TENUM()
    enum class CompareFunction : uint32_t
    {
        kAlwaysFail = 0,    ///< 始终不通过（NEVER）
        kAlwaysPass,        ///< 始终通过（ALWAYS）
        kLess,              ///< 源值小于目标值时通过（<）
        kLessEqual,         ///< 源值小于等于目标值时通过（<=）
        kEqual,             ///< 源值等于目标值时通过（==）
        kNotEqual,          ///< 源值不等于目标值时通过（!=）
        kGreaterEqual,      ///< 源值大于等于目标值时通过（>=）
        kGreater            ///< 源值大于目标值时通过（>）
    };

    /**
     * \brief 反转深度比较方向，用于在 Reversed-Z 下将标准深度语义（Less / LessEqual）
     *        映射为反转语义（Greater / GreaterEqual）
     * \param [in] func : 原始比较函数
     * \return kLess <-> kGreater、kLessEqual <-> kGreaterEqual；其余枚举值原样返回
     */
    inline CompareFunction reverseCompareFunction(CompareFunction func)
    {
        switch (func)
        {
        case CompareFunction::kLess:
            return CompareFunction::kGreater;
        case CompareFunction::kLessEqual:
            return CompareFunction::kGreaterEqual;
        case CompareFunction::kGreater:
            return CompareFunction::kLess;
        case CompareFunction::kGreaterEqual:
            return CompareFunction::kLessEqual;
        default:
            return func;
        }
    }

    /**
     * \brief 模板缓冲更新操作
     */
    TENUM()
    enum class StencilOp : uint32_t
    {
        kKeep = 0,  ///< 保持现有模板值
        kZero,      ///< 将模板值置为 0
        kReplace,   ///< 将模板值设为 StencilRef
        kInc,       ///< 模板值加 1（饱和钳制到最大值）
        kIncWrap,   ///< 模板值加 1，溢出时回绕为 0
        kDec,       ///< 模板值减 1（饱和钳制到 0）
        kDecWrap,   ///< 模板值减 1，下溢时回绕为最大值
        kInvert     ///< 按位取反模板值
    };

    /**
     * \brief 多边形光栅化填充模式
     */
    TENUM()
    enum class PolygonMode : uint32_t
    {
        kNone = 0,      ///< 未指定填充模式
        kPoint,         ///< 顶点点模式
        kWireframe,     ///< 线框模式
        kSolid,         ///< 实体填充模式
        kMax            ///< 枚举上界标记
    };

    /**
     * \brief 光栅化阶段面剔除模式
     */
    TENUM()
    enum class CullingMode : uint32_t
    {
        kNone = 0,  ///< 不剔除任何面
        kFront,     ///< 剔除正面
        kBack,      ///< 剔除背面
    };

    /**
     * \brief 纹理采样过滤方式
     */
    TENUM()
    enum class FilterOptions : uint32_t
    {
        kNone = 0,      ///< 不使用过滤（如禁用 Mip 过滤）
        kPoint,         ///< 最近点采样过滤
        kLinear,        ///< 线性插值过滤
        kAnisotropic,   ///< 各向异性过滤
        kMax            ///< 枚举上界标记
    };

    /**
     * \brief 纹理采样过滤归约模式（用于 Hi-Z / 深度金字塔等硬件 Min/Max 单次归约采样）
     * \remarks kMin 与 kMax 需要后端能力位 RHICapabilities::supportsSamplerMinMax，且不能与 SamplerDesc::IsComparison 同时启用
     */
    TENUM()
    enum class SamplerReductionMode : uint32_t
    {
        kStandard = 0,  ///< 标准加权平均过滤（默认）
        kMin,           ///< 取采样足迹内各纹素的分量最小值（D3D11 MINIMUM / GL MIN / VK MIN）
        kMax,           ///< 取采样足迹内各纹素的分量最大值（D3D11 MAXIMUM / GL MAX / VK MAX）
    };

    /**
     * \brief 纹理坐标越界寻址模式
     */
    TENUM()
    enum class TextureAddressMode : uint32_t
    {
        kNone = 0,      ///< 未指定寻址模式
        kWrap,          ///< 平铺重复（Wrap / Repeat）
        kMirror,        ///< 镜像重复（Mirror）
        kClamp,         ///< 边缘钳制（Clamp）
        kBorder,        ///< 超出范围使用边界颜色（Border）
        kMirrorOnce     ///< 原点附近镜像一次后钳制（MirrorOnce）
    };

    /**
     * \brief 硬件缓冲锁定/映射时的访问选项
     */
    TENUM()
    enum class LockOptions : uint32_t
    {
        kRead = 0,          ///< 只读映射
        kWrite,             ///< 只写映射
        kReadWrite,         ///< 读写映射
        kWriteDiscard,      ///< 写映射并丢弃原有 GPU 数据
        kWriteNoOverwrite   ///< 写映射且不覆盖正在使用的 GPU 数据
    };

    /**
     * \brief 渲染资源内存驻留位置
     */
    TENUM()
    enum class MemoryType : uint32_t
    {
        kBoth = 0,  ///< CPU 拷贝镜像与 GPU 显存各持有一份
        kRAM,       ///< 仅 CPU 内存
        kVRAM       ///< 仅 GPU 显存（RenderBuffer 仍直接保存传入 Buffer 别名并在析构时 release）
    };

    /**
     * \brief 渲染资源用途与读写策略
     */
    TENUM()
    enum class Usage : uint32_t
    {
        /// 初始化后 GPU 可读写（也是唯一允许 kGPUUnorderedAccess 的用途），CPU 不可直接访问
        kStatic = 0,
        /// 创建后 GPU 只读，不可被 CPU 或 GPU 写入
        kImmutable,
        /// CPU 动态更新写入、GPU 读取
        kDynamic,
        /// 支持从 GPU 复制到 CPU 读取
        kCopy,
    };

    /**
     * \brief CPU 对渲染资源的访问权限标志（可按位组合）
     */
    TENUM()
    enum CPUAccessMode : uint32_t
    {
        kCPUNone = 0,                           ///< CPU 不访问
        kCPUWrite = (1 << 0),                   ///< CPU 可写
        kCPURead = (1 << 1),                    ///< CPU 可读（用于允许 map/unmap 读回）
        kCPUReadWrite = kCPURead | kCPUWrite,   ///< CPU 可读可写
    };

    /**
     * \brief GPU 侧附加访问权限位标志
     * \remarks 与 CPUAccessMode 对称。缓冲/纹理的本职绑定（如 VertexBuffer 绑作顶点缓冲、
     *          普通纹理绑作着色器资源）由资源类自身隐含，本枚举仅描述额外开放的绑定能力，
     *          映射到 D3D11 BindFlags 附加位、Vulkan VkBufferUsageFlags 及 GL buffer target。
     */
    TENUM()
    enum GPUAccessFlags : uint32_t
    {
        /// 无附加权限
        kGPUNone            = 0,
        /// 可作为着色器只读资源（SRV / sampled image / SSBO readonly）
        kGPUShaderResource  = (1 << 0),
        /// 可作为着色器无序读写资源（UAV / storage image / SSBO）
        kGPUUnorderedAccess = (1 << 1),
        /// 可作为 indirect draw / dispatch 的参数缓冲
        kGPUIndirectArgs    = (1 << 2),
        /// 允许 RHIContext::generateMips 在 GPU 上生成 mip 链；仅对 mipmaps > 1 的颜色渲染纹理生效，
        /// 格式须同时支持渲染目标、线性过滤与 kFormatSupportGenerateMips（D3D11 据此加上 MISC_GENERATE_MIPS）
        kGPUGenerateMips    = (1 << 3),
    };

    /**
     * \brief 渲染目标深度/模板附件的只读位标志，见 RenderTarget::setDepthStencilReadOnly
     * \remarks 标为只读的部分仍参与深度/模板测试但禁止写入，使同一张深度纹理可同时作为 SRV 采样；
     *          无模板通道的格式会忽略 kReadOnlyStencil。
     */
    enum DepthStencilReadOnlyFlags : uint32_t
    {
        /// 深度与模板都可写（普通深度/模板附件）
        kDepthStencilWritable   = 0,
        /// 深度只读
        kReadOnlyDepth          = (1 << 0),
        /// 模板只读
        kReadOnlyStencil        = (1 << 1),
        /// 深度与模板均只读
        kReadOnlyDepthStencil   = kReadOnlyDepth | kReadOnlyStencil,
    };

    /**
     * \brief 纹理的子资源范围，用于渲染目标附件与 SRV / UAV 绑定
     * \remarks mipCount / sliceCount 为 0 表示「从起点延伸到末尾」，因此默认构造即选中整张纹理。
     *          Cubemap 的数组层号按 cubeIndex * 6 + face 计算，face 顺序为 +X、-X、+Y、-Y、+Z、-Z。
     *          - 渲染目标（RTV / DSV）与 UAV 只使用 mipLevel 单级 mip，忽略 mipCount；
     *          - SRV 使用 [mipLevel, mipLevel + mipCount) 范围内的 mip。
     *
     *          视图维度在各后端保持一致：单层资源为 2D 视图；数组 / Cube 资源选中全部层时保持原维度
     *          （Cube 的 SRV 仍为 Cube），只选部分层时统一为 2D 数组视图，即使只选 1 层在 shader 中
     *          也须声明为 Texture2DArray / RWTexture2DArray。渲染目标选中多层时为分层渲染，
     *          由 GS 输出 SV_RenderTargetArrayIndex 选择目标层。
     */
    struct TextureSubresource
    {
        /// 起始 mip 层级
        uint32_t mipLevel {0};
        /// mip 层数；0 表示从 mipLevel 到最后一级，仅对 SRV 有效
        uint32_t mipCount {0};
        /// 起始数组层索引
        uint32_t firstSlice {0};
        /// 数组层数；0 表示从 firstSlice 到最后一层
        uint32_t sliceCount {0};

        /**
         * \brief 构造仅选中单个 mip 层级全部数组的子资源范围
         * \param [in] level : 选中的 mip 层级
         * \return mipLevel 为 level、mipCount 为 1、firstSlice 与 sliceCount 均为 0 的 TextureSubresource
         */
        static TextureSubresource mip(uint32_t level)
        {
            return TextureSubresource{level, 1, 0, 0};
        }

        /**
         * \brief 构造仅选中某一数组层单个 mip 的子资源范围，常用于 Cube 单面或数组单层渲染
         * \param [in] slice : 目标数组层索引
         * \param [in] level : 目标 mip 层级，默认 0
         * \return mipLevel 为 level、mipCount 为 1、firstSlice 为 slice、sliceCount 为 1 的 TextureSubresource
         */
        static TextureSubresource slice(uint32_t slice, uint32_t level = 0)
        {
            return TextureSubresource{level, 1, slice, 1};
        }

        /**
         * \brief 计算从指定宽高降采样到 1x1 的完整 mip 链级数
         * \param [in] width : 纹理基准宽度
         * \param [in] height : 纹理基准高度
         * \return 完整 mip 链总级数（至少返回 1）
         */
        static uint32_t getFullMipCount(uint32_t width, uint32_t height)
        {
            uint32_t size = width > height ? width : height;
            uint32_t count = 1;
            while (size > 1)
            {
                size >>= 1;
                ++count;
            }
            return count;
        }

        /**
         * \brief 计算指定 mip 层级上的单边尺寸
         * \param [in] size : mip 0 边长
         * \param [in] level : 目标 mip 层级；大于等于 32 时按右移清零处理
         * \return 第 level 级 mip 边长，最小钳制为 1
         */
        static uint32_t getMipSize(uint32_t size, uint32_t level)
        {
            const uint32_t s = (level < 32) ? (size >> level) : 0;
            return s == 0 ? 1 : s;
        }

        /// 判断是否为默认构造值（四个字段全 0，表示整张纹理）
        bool isDefault() const
        {
            return mipLevel == 0 && mipCount == 0 && firstSlice == 0 && sliceCount == 0;
        }

        /**
         * \brief 按纹理实际 mip 数与数组层数展开 0 值并校验子资源范围是否越界
         * \param [in] totalMips : 纹理总 mip 数；传入 0 时按 1 处理
         * \param [in] totalSlices : 纹理总层数（Cube 为 6 * 立方体个数，非数组为 1）；传入 0 时按 1 处理
         * \param [out] out : 展开后的子资源范围（mipCount 与 sliceCount 均非 0）；起始下标越界时不修改
         * \return 范围合法返回 true，越界返回 false
         */
        bool resolve(uint32_t totalMips, uint32_t totalSlices, TextureSubresource &out) const
        {
            totalMips = totalMips == 0 ? 1 : totalMips;
            totalSlices = totalSlices == 0 ? 1 : totalSlices;
            if (mipLevel >= totalMips || firstSlice >= totalSlices)
            {
                return false;
            }
            out.mipLevel = mipLevel;
            out.mipCount = (mipCount == 0) ? (totalMips - mipLevel) : mipCount;
            out.firstSlice = firstSlice;
            out.sliceCount = (sliceCount == 0) ? (totalSlices - firstSlice) : sliceCount;
            return out.mipCount <= (totalMips - out.mipLevel) && out.sliceCount <= (totalSlices - out.firstSlice);
        }

        /**
         * \brief 将展开后的子资源范围打包为 64 位视图缓存键
         * \return 打包后的 64 位整数键（依次编码低 8 位 mipLevel、8 位 mipCount、16 位 firstSlice 与 16 位 sliceCount）
         */
        uint64_t key() const
        {
            return (uint64_t)(mipLevel & 0xFFu) | ((uint64_t)(mipCount & 0xFFu) << 8)
                | ((uint64_t)(firstSlice & 0xFFFFu) << 16) | ((uint64_t)(sliceCount & 0xFFFFu) << 32);
        }

        /// 判断两个 TextureSubresource 的四个字段是否完全相等
        bool operator ==(const TextureSubresource &other) const
        {
            return mipLevel == other.mipLevel && mipCount == other.mipCount
                && firstSlice == other.firstSlice && sliceCount == other.sliceCount;
        }

        /// 判断两个 TextureSubresource 是否不相等
        bool operator !=(const TextureSubresource &other) const
        {
            return !(*this == other);
        }
    };

    /// 与 PixelBuffers / UnorderedAccessBuffers 按下标一一对应的子资源数组，为空表示全部取默认值
    using TextureSubresources = TArray<TextureSubresource>;

    /**
     * \brief 常量缓冲按偏移绑定时的字节区间
     * \remarks offset 与 size 均为 0（isDefault()）表示绑定整块常量缓冲，与未传 ranges 参数等价。
     *          非默认范围时，offset 须按 RHICapabilities::constantBufferOffsetAlignment 对齐；
     *          D3D11.1 下 size（或 size 为 0 时从 offset 到缓冲末尾的大小）也须为 256 字节的倍数且不超过 65536 字节。
     */
    struct ConstantBufferRange
    {
        /// 起始字节偏移
        uint32_t offset {0};
        /// 绑定字节大小；为 0 且 offset 为 0 时表示整块缓冲，offset 非 0 且 size 为 0 时表示从 offset 到缓冲末尾
        uint32_t size {0};

        /// 判断是否为默认范围（offset 与 size 均为 0，绑定整块缓冲）
        bool isDefault() const { return offset == 0 && size == 0; }

        bool operator==(const ConstantBufferRange &other) const
        {
            return offset == other.offset && size == other.size;
        }

        bool operator!=(const ConstantBufferRange &other) const
        {
            return !(*this == other);
        }
    };

    /// 与 ConstantBuffers 按下标一一对应的绑定范围数组，为空表示全部绑定整块缓冲
    using ConstantBufferRanges = TArray<ConstantBufferRange>;

    /// UAVInitialCounts 中表示「不修改计数器」的哨兵值，对应 D3D11 的 (UINT)-1
    const uint32_t kKeepUAVCounter = 0xFFFFFFFFu;

    /**
     * \brief 清除颜色附件时使用的像素矩形区域（左上角为原点、Y 轴向下）
     * \remarks width 或 height 为 0 表示空矩形（空操作）；x 与 y 须大于等于 0
     */
    struct ClearRect
    {
        int32_t  x {0};
        int32_t  y {0};
        uint32_t width {0};
        uint32_t height {0};

        bool isEmpty() const
        {
            return width == 0 || height == 0;
        }
    };

    /**
     * \brief CPU 更新纹理子区域时使用的三维区域框
     * \remarks x / y / z / width / height / depth 全为 0 时表示更新目标 mip 的整层；
     *          部分更新时 x / y / z 为起始纹素偏移，width / height / depth 为更新尺寸。
     *          对 1D 纹理，y / z 须为 0，height / depth 为 0 或 1；
     *          对 2D / Cube 纹理，z 须为 0，depth 为 0 或 1。
     */
    struct TextureBox
    {
        uint32_t x {0};
        uint32_t y {0};
        uint32_t z {0};
        uint32_t width {0};
        uint32_t height {0};
        uint32_t depth {0};

        bool isFullSubresource() const
        {
            return x == 0 && y == 0 && z == 0 && width == 0 && height == 0 && depth == 0;
        }
    };

    /**
     * \brief GPU 读回时选择的纹理子区域
     * \remarks size 全 0 表示读取对应 mip / slice 的整层。offset / size 单位为纹素，
     *          按源资源维度解释（1D 仅用 x，2D 用 x/y，3D 用 x/y/z）。
     */
    struct ReadbackRegion
    {
        /// 目标 mip 层级
        uint32_t mipLevel {0};
        /// 目标数组层；Cubemap 传面号（0-5）或 cubeIndex * 6 + face
        uint32_t arraySlice {0};
        /// 子区域起点（纹素坐标）
        Vector3  offset {Vector3::ZERO};
        /// 子区域尺寸（纹素），全 0 表示整层
        Vector3  size {Vector3::ZERO};
    };

    /**
     * \brief map 返回的不透明读回票据，用于在 unmap 中认领对应的 staging 数据
     * \remarks 调用方不应依赖或自行解析内部字段含义。
     */
    struct ReadbackHandle
    {
        /// 世代号，用于识别已消费或过期的句柄
        uint32_t generation {0};
        /// pending 表下标，0xFFFFFFFF 表示无效句柄
        uint32_t index {0xFFFFFFFFu};

        /// 判断句柄是否有效（index 不等于 0xFFFFFFFF）
        bool isValid() const { return index != 0xFFFFFFFFu; }

        /// 构造并返回一个默认无效句柄
        static ReadbackHandle invalid() { return ReadbackHandle(); }
    };

    /**
     * \brief 索引缓冲区单个索引的位宽类型
     */
    TENUM()
    enum class IndexType : uint32_t
    {
        E_IT_16BITS = 0,    ///< 16 位无符号索引
        E_IT_32BITS,        ///< 32 位无符号索引
    };

    /**
     * \brief 非索引间接绘制参数
     * \remarks 二进制布局与 D3D11 DrawInstancedIndirect /
     *          VkDrawIndirectCommand / GL DrawArraysIndirectCommand 一致
     */
    TSTRUCT()
    struct T3D_ENGINE_API DrawIndirectArgs
    {
        /// 单个实例的顶点数量
        TPROPERTY()
        uint32_t    vertexCountPerInstance {0};
        /// 实例数量
        TPROPERTY()
        uint32_t    instanceCount {0};
        /// 顶点缓冲区起始顶点位置
        TPROPERTY()
        uint32_t    startVertexLocation {0};
        /// 起始实例编号
        TPROPERTY()
        uint32_t    startInstanceLocation {0};
    };

    /**
     * \brief 索引间接绘制参数
     * \remarks 二进制布局与 D3D11 DrawIndexedInstancedIndirect /
     *          VkDrawIndexedIndirectCommand / GL DrawElementsIndirectCommand 一致
     */
    TSTRUCT()
    struct T3D_ENGINE_API DrawIndexedIndirectArgs
    {
        /// 单个实例的索引数量
        TPROPERTY()
        uint32_t    indexCountPerInstance {0};
        /// 实例数量
        TPROPERTY()
        uint32_t    instanceCount {0};
        /// 索引缓冲区起始索引位置
        TPROPERTY()
        uint32_t    startIndexLocation {0};
        /// 有符号顶点基址偏移（允许负值）
        TPROPERTY()
        int32_t     baseVertexLocation {0};
        /// 起始实例编号
        TPROPERTY()
        uint32_t    startInstanceLocation {0};
    };

    /**
     * \brief 间接计算派发参数
     * \remarks 二进制布局与 D3D11 DispatchIndirect /
     *          VkDispatchIndirectCommand / GL DispatchIndirectCommand 一致
     */
    TSTRUCT()
    struct T3D_ENGINE_API DispatchIndirectArgs
    {
        /// X 维线程组数量
        TPROPERTY()
        uint32_t    threadGroupCountX {0};
        /// Y 维线程组数量
        TPROPERTY()
        uint32_t    threadGroupCountY {0};
        /// Z 维线程组数量
        TPROPERTY()
        uint32_t    threadGroupCountZ {0};
    };

    /**
     * \brief GPU 设备丢失 / 图形上下文失效的原因分类
     */
    enum class DeviceLostReason : uint32_t
    {
        kNone = 0,          ///< 未发生设备丢失（设备正常）
        kUnknown,           ///< 未知原因的设备丢失
        kDeviceHung,        ///< GPU 命令超时或驱动重置（TDR / DXGI_ERROR_DEVICE_HUNG）
        kDeviceRemoved,     ///< 物理移除显卡、驱动升级或设备移除（DXGI_ERROR_DEVICE_REMOVED / VK_ERROR_DEVICE_LOST）
        kDeviceReset,       ///< 设备被图形驱动重置（DXGI_ERROR_DEVICE_RESET / GL_*_CONTEXT_RESET）
        kDriverInternal,    ///< 图形驱动内部错误（DXGI_ERROR_DRIVER_INTERNAL_ERROR）
        kInvalidCall,       ///< 非法 API 调用导致设备失效（DXGI_ERROR_INVALID_CALL）
        kOutOfMemory,       ///< 显存或系统内存耗尽导致设备失效（E_OUTOFMEMORY / OutOfMemory）
        kContextLost,       ///< 图形上下文丢失（EGL_CONTEXT_LOST / GL_UNKNOWN_CONTEXT_RESET）
    };

    /**
     * \brief 获取 DeviceLostReason 的可读名称字符串
     */
    inline const char *getDeviceLostReasonName(DeviceLostReason reason)
    {
        switch (reason)
        {
        case DeviceLostReason::kNone:           return "None";
        case DeviceLostReason::kUnknown:        return "Unknown";
        case DeviceLostReason::kDeviceHung:     return "DeviceHung";
        case DeviceLostReason::kDeviceRemoved:  return "DeviceRemoved";
        case DeviceLostReason::kDeviceReset:    return "DeviceReset";
        case DeviceLostReason::kDriverInternal: return "DriverInternal";
        case DeviceLostReason::kInvalidCall:    return "InvalidCall";
        case DeviceLostReason::kOutOfMemory:    return "OutOfMemory";
        case DeviceLostReason::kContextLost:    return "ContextLost";
        default:                                return "Unknown";
        }
    }

    /**
     * \brief GPU 设备丢失诊断信息快照
     * \remarks 由各渲染后端在检测到设备移除 / 上下文重置时填充，经由 RHIContext 缓存并由 Agent 在主线程分发给上层
     */
    struct T3D_ENGINE_API DeviceLostInfo
    {
        DeviceLostReason    reason {DeviceLostReason::kNone};   ///< 归一化原因分类
        int64_t             nativeCode {0};                     ///< 原生错误码（HRESULT / VkResult / GLenum / EGLint / NSError code）
        String              backend {};                         ///< 触发检测的后端名称（如 "Direct3D11"）
        String              operation {};                       ///< 触发检测的 API / 操作名（如 "IDXGISwapChain::Present"）
        String              message {};                         ///< 人类可读的详细诊断说明

        /// 判断该快照是否代表设备已丢失
        bool isLost() const { return reason != DeviceLostReason::kNone; }
    };

    // 这三个结构直接以字节形式喂给各后端的 indirect API，布局被 D3D11 / Vulkan /
    // OpenGL 三套 API 同时约束，任何字段增删或对齐变化都会静默画错东西。
    static_assert(sizeof(DrawIndirectArgs) == 16, "DrawIndirectArgs layout must match native indirect args");
    static_assert(sizeof(DrawIndexedIndirectArgs) == 20, "DrawIndexedIndirectArgs layout must match native indirect args");
    static_assert(sizeof(DispatchIndirectArgs) == 12, "DispatchIndirectArgs layout must match native indirect args");
}


#endif  /*__T3D_RHI_CONSTANT_H__*/
