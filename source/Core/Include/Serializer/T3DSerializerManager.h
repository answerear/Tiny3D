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

#ifndef __T3D_SERIALIZER_MANAGER_H__
#define __T3D_SERIALIZER_MANAGER_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include "Serializer/T3DSerializer.h"


namespace Tiny3D
{
    /**
     * \brief 序列化管理器：按配置选择格式写出，按文件头 magic 自动选格式读入。
     */
    class T3D_ENGINE_API SerializerManager
        : public Object
        , public Singleton<SerializerManager>
    {
    public:
        /**
         * \brief 序列化落盘格式。
         */
        enum class FileMode : uint32_t
        {
            kBinary = 0,    ///< 写出时使用 BinSerializer（T3DB）
            kText,          ///< 写出时使用 JsonSerializer（JSON）
            kMax            ///< 上界哨兵；createSerializer 对它返回空智能指针
        };

        /**
         * \brief 在堆上新建 SerializerManager
         * \return 新建实例的智能指针
         * \remarks 不调用 setFileMode。mFileMode 默认为 kText，但 mSerializer 仍为空，
         *          在 setFileMode 之前 serializeObject 不会向流写入
         */
        static SerializerManagerPtr create();

        /// 返回 mFileMode。对象刚 create 出来时为 FileMode::kText
        FileMode getFileMode() const { return mFileMode; }

        /**
         * \brief 保存写出格式，并立刻按该格式重建 mSerializer
         * \param [in] mode : kBinary 创建 BinSerializer，kText 创建 JsonSerializer；
         *                    其它值（含 kMax）使 mSerializer 变为空智能指针
         */
        void setFileMode(FileMode mode)
        {
            mFileMode = mode;
            mSerializer = createSerializer();
        }

        /// 返回 mInvokeLifecycleCallbacks。对象刚 create 出来时为 true
        bool isInvokeLifecycleCallbacks() const
        {
            return mInvokeLifecycleCallbacks;
        }

        /**
         * \brief 记下(反)序列化时是否触发对象生命周期回调
         * \param [in] invoke : 本函数只写入该标志，不立刻回调
         * \remarks RttrArchive 在标志为真时调用 onPreSave / onPostSave / onPostLoad /
         *          onAddComponentForLoadingResource。readNew 里的 onPostInit 不受此标志控制。
         *          GameObject::setupComponents 在标志为假时不 setGameObject、不 onStart，
         *          避免 GameObject 与 Component 的智能指针环。BundleBuilder 的格式转换会把它设为 false
         */
        void setInvokeLifecycleCallbacks(bool invoke)
        {
            mInvokeLifecycleCallbacks = invoke;
        }

        /**
         * \brief 把 obj 交给 serializeObject 写出
         * \tparam [in] T : 传给 RTTRObject 的类型；本函数不额外检查能否反射
         * \param [in,out] stream : 输出数据流，转交给 serializeObject
         * \param [in] obj : 待序列化对象
         * \return serializeObject 的返回值；mSerializer 为空时为 T3D_OK 且不写流
         */
        template<typename T>
        TResult serialize(DataStream &stream, const T &obj)
        {
            return serializeObject(stream, obj);
        }

        /**
         * \brief 从流还原对象，并按 T 取出堆上裸指针
         * \tparam [in] T : try_convert 的目标类型
         * \param [in,out] stream : 输入数据流，转交给 deserializeObject
         * \return try_convert 成功时返回该指针；deserializeObject 失败，或转换结果为
         *         nullptr 时返回 nullptr
         * \remarks 转换失败时调用 Serializer::discardUnclaimed。局部 var 必须活到
         *          try_convert 之后：对象由 RTTR as_raw_ptr 在堆上创建，所有权随返回的裸指针交给调用方
         */
        template<typename T>
        T *deserialize(DataStream &stream)
        {
            RTTRVariant var;
            if (T3D_FAILED(deserializeObject(stream, var)))
            {
                return nullptr;
            }

            // RTTRObject(instance) 在此仅用于做基类/派生类的指针校正，不涉及所有权：
            // 对象由 RTTR 的 as_raw_ptr 策略在堆上 new 出，随返回的裸指针把所有权
            // 交给调用方，调用方须立即用 SmartPtr 接管（各 ResourceManager 即如此）。
            // var 必须活到取指针之后，故不可把这两步拆到不同语句。
            T *obj = RTTRObject(var).try_convert<T>();

            if (obj == nullptr)
            {
                Serializer::discardUnclaimed(var, rttr::type::get<T>());
            }

            return obj;
        }

        /**
         * \brief 把流还原成 T，并赋给已有对象
         * \tparam [in] T : get_value 的目标类型
         * \param [in,out] stream : 输入数据流，转交给 deserializeObject
         * \param [out] obj : 成功转换时被赋值为 var.get_value<T>
         * \return deserializeObject 失败时原样返回其错误码；variant 无效或
         *         can_convert<T> 为假时写错误日志并返回 T3D_ERR_FAIL；
         *         成功时把 get_value<T> 赋给 obj，并返回 deserializeObject 的结果
         */
        template<typename T>
        TResult deserialize(DataStream& stream, T& obj)
        {
            RTTRVariant var;
            TResult ret = deserializeObject(stream, var);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            if (!var.is_valid() || !var.can_convert<T>())
            {
                T3D_LOG_ERROR("Serializer",
                    "Deserialized variant is invalid or cannot convert to target type [%s]",
                    rttr::type::get<T>().get_name().data());
                return T3D_ERR_FAIL;
            }

            obj = var.get_value<T>();
            return ret;
        }

        /**
         * \brief 用当前 mSerializer 把可反射对象写入数据流
         * \param [in,out] stream : 输出数据流；mSerializer 为空时不会写入
         * \param [in] obj : 传给 Serializer::serialize 的可反射对象
         * \return mSerializer 非空时返回其 serialize 的结果；为空时返回 T3D_OK
         */
        TResult serializeObject(DataStream &stream, const RTTRObject &obj);

        /**
         * \brief 用 pickDeserializer 选出的序列化器把流还原进 obj
         * \param [in,out] stream : 输入数据流；pickDeserializer 会先 peek 再把读位置拨回
         * \param [out] obj : 反序列化结果。序列化器为空时不修改
         * \return 序列化器非空时返回其 deserialize 的结果；为空时返回 T3D_OK
         */
        TResult deserializeObject(DataStream &stream, RTTRVariant &obj);

    protected:
        /**
         * \brief 按 mFileMode 新建写出用序列化器
         * \return kBinary 返回 BinSerializer::create()；kText 返回 JsonSerializer::create()；
         *         其它枚举值返回空智能指针
         */
        SerializerPtr createSerializer();

        /**
         * \brief 看流头 4 字节决定用哪种反序列化器，然后把读位置拨回调用前
         * \param [in,out] stream : 输入数据流。tell 成功时读 4 字节再绝对 seek 回去
         * \return 4 字节为 'T','3','D','B' 时返回新建的 BinSerializer；
         *         其余情况（含读不足 4 字节）返回新建的 JsonSerializer。
         *         tell 小于 0 时不读流，直接返回当前 mSerializer（可能为空）
         */
        SerializerPtr pickDeserializer(DataStream &stream);

        /// 当前写出格式。默认初始化为 kText，getFileMode 原样返回它
        FileMode        mFileMode = FileMode::kText;
        /// 写出用序列化器。create 之后为空，仅 setFileMode 会重建它
        SerializerPtr   mSerializer;
        /// (反)序列化时是否触发对象生命周期回调，默认 true。
        bool            mInvokeLifecycleCallbacks = true;
    };

    #define T3D_SERIALIZER_MGR      (SerializerManager::getInstance())

    T3D_EXTERN_SINGLETON(SerializerManager)
}


#endif    /*__T3D_SERIALIZER_MANAGER_H__*/
