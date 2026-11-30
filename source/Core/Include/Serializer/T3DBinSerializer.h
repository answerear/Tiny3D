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

#ifndef __T3D_BIN_SERIALIZER_H__
#define __T3D_BIN_SERIALIZER_H__


#include "T3DTypedef.h"
#include "Serializer/T3DSerializer.h"


namespace Tiny3D
{
    /**
     * \brief T3DB 二进制格式的序列化器实现。
     * \remarks 装配 BinArchiveWriter / BinArchiveReader 与 RttrArchive，
     *          自身不含 RTTR 遍历逻辑。
     */
    class T3D_ENGINE_API BinSerializer : public Serializer
    {
    public:
        /**
         * \brief 在堆上新建 BinSerializer
         * \return 新建实例的智能指针
         */
        static BinSerializerPtr create();

        /**
         * \brief 用 BinArchiveWriter 把对象交给 RttrArchive::write
         * \param [in,out] stream : 交给 BinArchiveWriter 的输出流，生命周期须覆盖本次调用
         * \param [in] obj : 待序列化的可反射对象
         * \return RttrArchive::write 的返回值；当前实现恒为 T3D_OK
         */
        TResult serialize(DataStream &stream, const RTTRObject &obj) override;

        /**
         * \brief 用 BinArchiveReader 把流交给 RttrArchive::read
         * \param [in,out] stream : 交给 BinArchiveReader 的输入流
         * \param [out] obj : 还原出的对象变体
         * \return read 失败时原样返回其错误码；read 成功但 obj 无效时返回
         *         T3D_ERR_DESERIALIZE_OBJECT；否则返回 T3D_OK
         */
        TResult deserialize(DataStream& stream, RTTRVariant& obj) override;

    protected:
        /// create 使用的默认构造。不装配归档后端，序列化时再临时创建
        BinSerializer() = default;
    };
}


#endif    /*__T3D_BIN_SERIALIZER_H__*/
