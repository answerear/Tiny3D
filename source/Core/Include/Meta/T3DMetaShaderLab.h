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

#ifndef __T3D_META_SHADER_LAB_H__
#define __T3D_META_SHADER_LAB_H__


#include "T3DMeta.h"


namespace Tiny3D
{
#if defined(T3D_OS_DESKTOP)

    /**
     * \brief .shader 源文件的旁路元数据，并保存关联 Shader 资源的 UUID
     * \remarks 编译命令把 getShaderUUID() 传给 -u。MetaFSMonitorManager 在类型为 kShaderLab 时用该 UUID 再查 Shader 路径。MetaFSMonitor 新建文件元数据时把 shaderUUID 传为 UUID::INVALID
     */
    TCLASS()
    class T3D_ENGINE_API MetaShaderLab : public Meta
    {
        TRTTI_ENABLE(Meta)
        TRTTI_FRIEND

    public:
        /**
         * \brief 以源文件 UUID 和关联 Shader 的 UUID 构造 MetaShaderLab
         * \param [in] uuid : 本元数据自身的 UUID
         * \param [in] shaderUUID : 关联 Shader 资源的 UUID，可以传入 UUID::INVALID
         * \return 新建的 MetaShaderLab
         */
        static MetaShaderLabPtr create(const UUID &uuid, const UUID &shaderUUID)
        {
            return T3D_NEW MetaShaderLab(uuid, shaderUUID);
        }

        /**
         * \brief 返回 ShaderLab 源文件元数据类型
         * \return Meta::kShaderLab
         */
        Type getType() const override { return kShaderLab; }

        /// 返回关联 Shader 资源的 UUID；默认构造后为 UUID::INVALID
        TPROPERTY(RTTRFuncName="ShaderUUID", RTTRFuncType="getter")
        const UUID &getShaderUUID() const { return mShaderUUID; }

        /**
         * \brief 覆盖关联 Shader 资源的 UUID
         * \param [in] uuid : 要保存的 Shader UUID
         */
        TPROPERTY(RTTRFuncName="ShaderUUID", RTTRFuncType="setter")
        void setShaderUUID(const UUID &uuid) { mShaderUUID = uuid; }

    protected:
        /// 默认构造。自身 UUID 与关联 Shader UUID 均为 UUID::INVALID
        MetaShaderLab() = default;

        /**
         * \brief 以指定 UUID 构造
         * \param [in] uuid : 本元数据自身的 UUID，交给基类 Meta 保存
         * \param [in] shaderUUID : 关联 Shader 资源的 UUID，写入 mShaderUUID
         */
        MetaShaderLab(const UUID &uuid, const UUID &shaderUUID)
            : Meta(uuid)
            , mShaderUUID(shaderUUID)
        {
        }

        /// 关联 Shader 资源的 UUID，默认构造后为 UUID::INVALID
        UUID mShaderUUID {UUID::INVALID};
    };

#endif
}


#endif    /*__T3D_META_SHADER_LAB_H__*/
