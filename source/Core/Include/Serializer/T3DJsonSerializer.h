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

#ifndef __T3D_JSON_SERIALIZER_H__
#define __T3D_JSON_SERIALIZER_H__


#include "Serializer/T3DSerializer.h"
#include "T3DTypedef.h"


namespace Tiny3D
{
    /**
     * \brief JSON 文本格式的序列化器实现。
     * \remarks 装配 JsonArchiveWriter / JsonArchiveReader 与 RttrArchive，
     *          自身不含 RTTR 遍历逻辑。
     */
    class T3D_ENGINE_API JsonSerializer : public Serializer
    {
    public:
        /**
         * \brief 在堆上新建 JsonSerializer
         * \return 新建实例的智能指针
         */
        static JsonSerializerPtr create();

        /**
         * \brief 用 JsonArchiveWriter 把对象交给 RttrArchive::write
         * \param [in,out] stream : 交给 JsonArchiveWriter 的输出流，生命周期须覆盖本次调用
         * \param [in] obj : 待序列化的可反射对象
         * \return RttrArchive::write 的返回值；当前实现恒为 T3D_OK
         */
        TResult serialize(DataStream &stream, const RTTRObject &obj) override;

        /**
         * \brief 用 JsonArchiveReader 把流交给 RttrArchive::read
         * \param [in,out] stream : 交给 JsonArchiveReader 的输入流
         * \param [out] obj : 还原出的对象变体
         * \return read 失败时原样返回其错误码；read 成功但 obj 无效时返回
         *         T3D_ERR_DESERIALIZE_OBJECT；否则返回 T3D_OK
         */
        TResult deserialize(DataStream& stream, RTTRVariant& obj) override;

        /**
         * \brief 把 obj 交给 serialize
         * \tparam [in] T : 传给 RTTRObject 的类型；本函数不额外检查能否反射
         * \param [in,out] stream : 输出数据流
         * \param [in] obj : 待序列化对象
         * \return serialize 的返回值；当前实现恒为 T3D_OK
         */
        template<typename T>
        TResult serializeObject(DataStream &stream, const T &obj)
        {
            return serialize(stream, obj);
        }

        /**
         * \brief 从流还原对象，并按 T 取出堆上裸指针
         * \tparam [in] T : try_convert 的目标类型
         * \param [in,out] stream : 输入数据流，转交给 deserialize
         * \return try_convert 成功时返回该指针；deserialize 失败，或转换结果为 nullptr 时返回 nullptr
         * \remarks 转换失败时调用 discardUnclaimed。局部 var 必须活到 try_convert 之后
         */
        template<typename T>
        T *deserializeObject(DataStream &stream)
        {
            RTTRVariant var;
            if (T3D_FAILED(deserialize(stream, var)))
            {
                return nullptr;
            }

            // 所有权说明同 SerializerManager::deserialize<T>：instance 只做指针校正，
            // 对象所有权随裸指针交给调用方，且 var 必须活到取指针之后。
            T *obj = RTTRObject(var).try_convert<T>();

            if (obj == nullptr)
            {
                discardUnclaimed(var, rttr::type::get<T>());
            }

            return obj;
        }

        /**
         * \brief 把流还原成 T，并赋给已有对象
         * \tparam [in] T : get_value 的目标类型
         * \param [in,out] stream : 输入数据流，转交给 deserialize
         * \param [out] obj : 无论 deserialize 是否成功，都被赋值为 var.get_value<T>
         * \return deserialize 的返回值，包括失败码
         * \remarks 不检查 ret，也不检查 variant 能否转换为 T，失败时仍执行 get_value<T>
         */
        template<typename T>
        TResult deserializeObject(DataStream& stream, T& obj)
        {
            RTTRVariant var;
            TResult ret = deserialize(stream, var);
            obj = var.get_value<T>();
            return ret;
        }
    };
}


#endif    /*__T3D_JSON_SERIALIZER_H__*/
