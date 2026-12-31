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

#ifndef __T3D_METAL_MSL_REFLECT_H__
#define __T3D_METAL_MSL_REFLECT_H__


#include "T3DMetalBasePrerequisites.h"

#include <vector>


namespace Tiny3D
{
    /// MSL 常量缓冲成员的递归布局描述（供 Debug PSO 原生反射逐成员/数组步长对照）
    struct MetalMSLMemberLayout
    {
        String                            name;
        uint32_t                          offset {0};
        uint32_t                          size {0};
        uint32_t                          align {0};
        std::vector<uint32_t>             arrayDims;
        std::vector<uint32_t>             arrayStrides;
        bool                              isStruct {false};
        std::vector<MetalMSLMemberLayout> structMembers;
    };

    /// 单个 constant [[buffer(N)]] 绑定描述
    struct MetalMSLBufferReflection
    {
        String                            structName;
        String                            cbufferName;
        String                            varName;
        uint32_t                          slot {0};
        uint32_t                          bufferDataSize {0};
        uint32_t                          bufferAlign {0};
        std::vector<MetalMSLMemberLayout> members;
    };

    /// 单个 [[texture(N)]] 绑定描述
    struct MetalMSLTextureReflection
    {
        String       name;
        uint32_t     slot {0};
        uint32_t     logicalSlot {0};
        TEXTURE_TYPE texType {TEXTURE_TYPE::TT_2D};
        bool         isMultisample {false};
        bool         isDepth {false};
        bool         is1DArray {false};
        bool         writable {false};
        bool         readWrite {false};
        uint32_t     arrayLength {1};
    };

    /// device 地址空间缓冲（结构化 / 原始 / Typed SRV 或 UAV）及隐藏计数器
    struct MetalMSLDeviceBufferReflection
    {
        String   name;
        uint32_t metalSlot {0};
        uint32_t logicalSlot {0};
        bool     writable {false};
        bool     readWrite {false};
        bool     isCounter {false};
        uint32_t counterOfLogicalUAV {0};
        uint32_t arrayLength {1};
        String   elementType;
    };

    /// 单个 [[sampler(N)]] 绑定描述
    struct MetalMSLSamplerReflection
    {
        String   rawName;
        String   pairedName;
        uint32_t slot {0};
    };

    /// 单阶段完整结构化 MSL 反射快照
    struct MetalMSLReflectionDetail
    {
        SHADER_STAGE                           stage {SHADER_STAGE::kUnknown};
        String                                 entryName;
        std::vector<MetalMSLBufferReflection>        buffers;
        std::vector<MetalMSLDeviceBufferReflection>  deviceBuffers;
        std::vector<MetalMSLTextureReflection>       textures;
        std::vector<MetalMSLSamplerReflection>       samplers;
        uint32_t                                     threadgroupMemoryLength {0};
    };

    /**
     * \brief 校验输入字节流是否为不含内嵌 NUL 的合法 UTF-8 源码文本
     */
    T3D_METALBASE_API bool isValidMetalMSLUtf8(const char *source, size_t length);

    /**
     * \brief 解析指定阶段入口的结构化布局与资源绑定（供 Debug PSO 反射核对与离线校验）
     */
    T3D_METALBASE_API TResult reflectMetalMSLDetail(
        const char *source,
        size_t length,
        SHADER_STAGE stage,
        MetalMSLReflectionDetail &outDetail);

    /**
     * \brief 解析 MSL 源码中指定阶段选定入口的常量缓冲、纹理与采样器绑定
     * \param [in] source : MSL 源码文本指针
     * \param [in] length : MSL 源码字节长度
     * \param [in] stage : 着色器阶段（支持 kVertex / kPixel / kCompute）
     * \param [out] constantParams : 成功时写入完整常量反射表；失败时不修改
     * \param [out] samplerParams : 成功时写入完整纹理与采样器反射表；失败时不修改
     * \param [out] outEntryName : 可选，输出选中的入口函数名
     * \return 成功返回 T3D_OK；不支持阶段返回 T3D_ERR_NOT_IMPLEMENT；解析或校验失败返回 T3D_ERR_METAL_SHADER
     */
    T3D_METALBASE_API TResult reflectMetalMSLAllBindings(
        const char *source,
        size_t length,
        SHADER_STAGE stage,
        ShaderConstantParams &constantParams,
        ShaderSamplerParams &samplerParams,
        String *outEntryName = nullptr);

    /**
     * \brief 复用 MSL 反射结果，仅重定位已有 samplerParams 中的纹理/采样器绑定槽并保留材质状态
     * \param [in] source : MSL 源码文本指针
     * \param [in] length : MSL 源码字节长度
     * \param [in] stage : 着色器阶段（支持 kVertex / kPixel / kCompute）
     * \param [in,out] samplerParams : 已有采样器参数表；成功时按名称回填绑定槽，失败时不修改
     * \param [out] outEntryName : 可选，输出选中的入口函数名
     * \return 成功返回 T3D_OK；不支持阶段返回 T3D_ERR_NOT_IMPLEMENT；解析或校验失败返回 T3D_ERR_METAL_SHADER
     */
    T3D_METALBASE_API TResult reflectMetalMSLSamplerBindings(
        const char *source,
        size_t length,
        SHADER_STAGE stage,
        ShaderSamplerParams &samplerParams,
        String *outEntryName = nullptr);
}


#endif  /*__T3D_METAL_MSL_REFLECT_H__*/
