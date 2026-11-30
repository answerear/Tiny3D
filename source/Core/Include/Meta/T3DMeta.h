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

#ifndef __T3D_META_H__
#define __T3D_META_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"


namespace Tiny3D
{
#if defined(T3D_OS_DESKTOP)

    /**
     * \brief 桌面端资产旁路 .meta 的公共基类，保存 UUID，具体种类由子类 getType 给出
     * \remarks 声明位于 T3D_OS_DESKTOP 条件编译内
     */
    TCLASS()
    class T3D_ENGINE_API Meta : public Object
    {
        TRTTI_ENABLE(Object)
        TRTTI_FRIEND
        
    public:
        /**
         * \brief 元数据种类，由各子类 getType 返回
         */
        TENUM()
        enum Type
        {
            /// 类型标识的零值
            kUnknown = 0,
            /// 文件夹，对应 MetaFolder
            kFolder,
            /// 通用文件，对应 MetaFile
            kFile,
            /// 文本文件（.txt），对应 MetaTxt
            kTxt,
            /// 二进制文件（.bin），对应 MetaBin
            kBin,
            /// 动态库，对应 MetaDylib；扩展名按平台为 dll、dylib 或 so
            kDylib,
            /// 材质资源（.tmat），对应 MetaMaterial
            kMaterial,
            /// 纹理资源（.ttex），对应 MetaTexture
            kTexture,
            /// 着色器资源（.tshader），对应 MetaShader
            kShader,
            /// 网格资源（.tmesh），对应 MetaMesh
            kMesh,
            /// 预制体资源（.tprefab），对应 MetaPrefab
            kPrefab,
            /// 场景资源（.tscene），对应 MetaScene
            kScene,
            /// ShaderLab 源文件（.shader），对应 MetaShaderLab
            kShaderLab,
            /// 骨骼动画资源（.tani），对应 MetaAnimation
            kAnimation,
            /// 骨骼资源（.tskel），对应 MetaSkeleton
            kSkeleton,
        };

        /**
         * \brief 返回本实例的元数据种类
         * \return 子类实现中固定返回的 Type 值
         */
        virtual Type getType() const = 0;

        /// 返回本元数据保存的 UUID
        TPROPERTY(RTTRFuncName="UUID", RTTRFuncType="getter")
        const UUID &getUUID() const { return mUUID; }

        /**
         * \brief 覆盖本元数据的 UUID
         * \param [in] uuid : 新的 UUID
         */
        TPROPERTY(RTTRFuncName="UUID", RTTRFuncType="setter")
        void setUUID(const UUID &uuid) { mUUID = uuid; }
        
    protected:
        /// 默认构造，UUID 为 UUID::INVALID
        Meta() = default;

        /**
         * \brief 以指定 UUID 构造
         * \param [in] uuid : 本元数据的 UUID
         */
        Meta(const UUID &uuid) : mUUID(uuid) {}

        /// 本元数据的 UUID，默认构造后为 UUID::INVALID
        UUID mUUID {UUID::INVALID};
    };

#endif
}


#endif    /*__T3D_META_H__*/
