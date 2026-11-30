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

#ifndef __T3D_SERIALIZER_H__
#define __T3D_SERIALIZER_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"


namespace Tiny3D
{
    /**
     * \brief (反)序列化器抽象接口：一种落盘格式对应一个实现。
     * \remarks 共享 RTTR 遍历语义由 RttrArchive 统一实现；BinSerializer /
     *          JsonSerializer 等派生类仅装配对应格式的归档读写后端。
     */
    class T3D_ENGINE_API Serializer : public Object, public Noncopyable
    {
        T3D_DECLARE_INTERFACE(Serializer);

    public:
        /**
         * \brief 把可反射对象写入数据流
         * \param [in,out] stream : 输出数据流
         * \param [in] obj : 待序列化的可反射对象
         * \return 由派生类决定。BinSerializer 与 JsonSerializer 都转调 RttrArchive::write，
         *         该函数当前恒返回 T3D_OK
         */
        virtual TResult serialize(DataStream &stream, const RTTRObject &obj) = 0;

        /**
         * \brief 从数据流还原出对象变体
         * \param [in,out] stream : 输入数据流
         * \param [out] obj : 还原结果，由调用方持有该 variant
         * \return 由派生类决定。BinSerializer 与 JsonSerializer 在 RttrArchive::read
         *         失败时返回其错误码；读入成功但 obj 无效时返回 T3D_ERR_DESERIALIZE_OBJECT；
         *         否则返回 T3D_OK
         */
        virtual TResult deserialize(DataStream &stream, RTTRVariant &obj) = 0;

        /**
         * \brief 记录类型不匹配，并尽量释放无人接管的反序列化产物
         * \param [in,out] var : 已还原的对象。函数返回前若曾有效则被置为空 variant
         * \param [in] wanted : 只写入错误日志的请求类型，不参与释放判断
         * \remarks var 无效时直接返回，不写日志。指针类型会 try_convert<Object> 到
         *          局部 ObjectPtr：转换成功则离开作用域时按引用计数释放；转换失败只写警告，
         *          不 delete 裸指针。非指针类型不额外释放，交给 variant 自己析构
         */
        static void discardUnclaimed(RTTRVariant &var, const rttr::type &wanted)
        {
            if (!var.is_valid())
            {
                return;
            }

            T3D_LOG_ERROR("Serializer",
                "Deserialized type [%s] mismatches requested type [%s] !",
                var.get_type().get_name().data(), wanted.get_name().data());

            // as_object 策略的值类型由 variant 自己持有并释放，无需接管；只有
            // as_raw_ptr 产出的裸指针才无人释放。
            if (var.get_type().is_pointer())
            {
                // 引用计数从 0 起，构造 acquire 到 1，出作用域 release 归零即
                // delete，正好一次释放。
                ObjectPtr unclaimed = RTTRObject(var).try_convert<Object>();
                if (unclaimed == nullptr)
                {
                    T3D_LOG_WARNING("Serializer",
                        "Type [%s] is not derived from Object, cannot reclaim it !",
                        var.get_type().get_name().data());
                }
            }

            var = RTTRVariant();
        }
    };
}


#endif    /*__T3D_SERIALIZER_H__*/
