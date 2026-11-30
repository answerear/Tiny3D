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

#ifndef __T3D_PROPERTY_MODIFICATION_H__
#define __T3D_PROPERTY_MODIFICATION_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"


namespace Tiny3D
{
    /**
     * \brief Prefab 实例相对模板对象的一条属性覆盖
     * \remarks 目标是模板对象 UUID 与反射属性名；值保存为类型名和编码字符串，由 PrefabOverrideUtil 编解码
     */
    TSTRUCT()
    struct T3D_ENGINE_API PropertyModification
    {
        TRTTI_FRIEND

    public:
        /// 默认构造
        PropertyModification() = default;

        /**
         * \brief 用模板对象 UUID、属性名和已编码的值构造一条覆盖
         * \param [in] targetObjectUUID : 模板对象 UUID，原样写入
         * \param [in] propertyPath : 反射属性名，原样写入
         * \param [in] valueType : 值的类型名，原样写入
         * \param [in] valueData : 编码后的值字符串，原样写入
         */
        PropertyModification(const UUID &targetObjectUUID, const String &propertyPath,
            const String &valueType, const String &valueData)
            : mTargetObjectUUID(targetObjectUUID)
            , mPropertyPath(propertyPath)
            , mValueType(valueType)
            , mValueData(valueData)
        {
        }

        /// 返回模板对象 UUID
        TPROPERTY(RTTRFuncName="TargetObjectUUID", RTTRFuncType="getter")
        const UUID &getTargetObjectUUID() const { return mTargetObjectUUID; }

        /**
         * \brief 设置模板对象 UUID
         * \param [in] uuid : 模板对象 UUID，原样保存
         */
        TPROPERTY(RTTRFuncName="TargetObjectUUID", RTTRFuncType="setter")
        void setTargetObjectUUID(const UUID &uuid) { mTargetObjectUUID = uuid; }

        /// 返回反射属性名
        TPROPERTY(RTTRFuncName="PropertyPath", RTTRFuncType="getter")
        const String &getPropertyPath() const { return mPropertyPath; }

        /**
         * \brief 设置反射属性名
         * \param [in] path : 反射属性名，原样保存
         */
        TPROPERTY(RTTRFuncName="PropertyPath", RTTRFuncType="setter")
        void setPropertyPath(const String &path) { mPropertyPath = path; }

        /// 返回值的类型名
        TPROPERTY(RTTRFuncName="ValueType", RTTRFuncType="getter")
        const String &getValueType() const { return mValueType; }

        /**
         * \brief 设置值的类型名
         * \param [in] type : 类型名，原样保存
         */
        TPROPERTY(RTTRFuncName="ValueType", RTTRFuncType="setter")
        void setValueType(const String &type) { mValueType = type; }

        /// 返回编码后的值字符串
        TPROPERTY(RTTRFuncName="ValueData", RTTRFuncType="getter")
        const String &getValueData() const { return mValueData; }

        /**
         * \brief 设置编码后的值字符串
         * \param [in] data : 编码字符串，原样保存
         */
        TPROPERTY(RTTRFuncName="ValueData", RTTRFuncType="setter")
        void setValueData(const String &data) { mValueData = data; }

    protected:
        UUID    mTargetObjectUUID {};
        String  mPropertyPath {};
        String  mValueType {};
        String  mValueData {};
    };

    /// 属性覆盖列表
    using PropertyModifications = TArray<PropertyModification>;
}


#endif  /*__T3D_PROPERTY_MODIFICATION_H__*/