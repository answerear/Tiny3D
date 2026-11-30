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

#ifndef __T3D_PREFAB_OVERRIDE_UTIL_H__
#define __T3D_PREFAB_OVERRIDE_UTIL_H__


#include "Component/T3DPropertyModification.h"


namespace Tiny3D
{
    class Prefab;
    class PrefabInstance;
    class GameObject;
    class Component;

    /**
     * \brief Prefab 属性覆盖的编解码、差异收集与写回
     */
    class T3D_ENGINE_API PrefabOverrideUtil
    {
    public:
        /**
         * \brief 把 RTTR 值编码为类型名与字符串
         * \param [in] value : 待编码的值；无效时返回 false，且不改写出参
         * \param [out] outType : RTTR 类型名
         * \param [out] outData : 编码后的字符串
         * \return 值有效时返回 true；value 无效时返回 false
         * \remarks bool 编为 "1"/"0"；float 与 double 按 float 文本；int、int32_t、uint32_t 按 int32 文本；String 与 std::string 用 to_string；UUID 用 toString；Vector3 为 x,y,z；Quaternion 为 w,x,y,z；ColorRGB 为 r,g,b。其余有效类型用 to_string，仍返回 true
         */
        static bool encodeVariant(const RTTRVariant &value, String &outType, String &outData);

        /**
         * \brief 按类型名把编码字符串还原为 RTTR 值
         * \param [in] valueType : 类型名。bool / float / double / int / int32_t / uint32_t / String 为全名匹配；std::string 或类型名含 basic_string 视为字符串；类型名含 UUID、Vector3、Quaternion、ColorRGB 时按对应格式解析
         * \param [in] valueData : 编码字符串
         * \param [out] outValue : 还原结果。Vector3、ColorRGB 逗号分量不足 3 个，或 Quaternion 不足 4 个时不写入
         * \return 还原成功返回 true；Vector3 或 ColorRGB 分量少于 3、Quaternion 少于 4 时返回 false
         * \remarks 未识别的类型名会把 valueData 原样作为字符串写入并返回 true。bool 把 "1" 与 "true" 视为 true，其余文本视为 false。float 与 double 都按 float 解析；int、int32_t、uint32_t 都按 int32 解析
         */
        static bool decodeVariant(const String &valueType, const String &valueData, RTTRVariant &outValue);

        /**
         * \brief 用编码后的类型名与字符串比较两个 RTTR 值是否相等
         * \param [in] a : 左值
         * \param [in] b : 右值
         * \return 两者都无效时返回 true；仅一方无效，或任一方编码失败时返回 false；类型名与编码字符串都相同返回 true
         */
        static bool variantsEqual(const RTTRVariant &a, const RTTRVariant &b);

        /**
         * \brief 判断反射属性名是否在收集覆盖时跳过
         * \param [in] propName : 属性名
         * \return 名为 UUID、Children、Components、GameObjects、Modifications、SourcePrefabUUID、RootGameObjectUUID 或 BasePrefabUUID 时返回 true，否则返回 false
         */
        static bool shouldSkipProperty(const String &propName);

        /**
         * \brief 按实例的模板到实例映射，收集相对源 Prefab 的属性覆盖
         * \param [in] sourcePrefab : 源 Prefab；为 nullptr 或根 GameObject 为 nullptr 时失败
         * \param [in] instance : Prefab 实例；为 nullptr 时失败
         * \param [out] outMods : 先清空，再写入收集到的覆盖
         * \return 调用成功返回 T3D_OK；sourcePrefab、其根 GameObject 或 instance 为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \remarks 每个映射项先按模板 UUID 在源层级中找 GameObject，找不到再找 Component。模板对象或实例对象缺失的项跳过
         */
        static TResult collectOverrides(Prefab *sourcePrefab, PrefabInstance *instance,
            PropertyModifications &outMods);

        /**
         * \brief 比较模板对象与实例对象的可写反射属性，把不同的实例值追加到覆盖列表
         * \param [in] templateObj : 模板对象，并以其派生类型枚举属性；为 nullptr 时失败
         * \param [in] instanceObj : 实例对象；为 nullptr 时失败
         * \param [in] templateUUID : 写入每条覆盖的目标模板 UUID
         * \param [in,out] outMods : 追加差异项，不清空已有内容
         * \return 调用成功返回 T3D_OK；任一对象为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \remarks 跳过 shouldSkipProperty 命中的属性、只读属性，以及取值无效或编码失败的属性。记录的是实例侧的值
         */
        static TResult recordObjectOverrides(Object *templateObj, Object *instanceObj,
            const UUID &templateUUID, PropertyModifications &outMods);

        /**
         * \brief 按覆盖中的模板 UUID 在实例运行时映射里解析对象并写入该属性
         * \param [in] instance : Prefab 实例；为 nullptr 时失败
         * \param [in] mod : 要应用的单条覆盖
         * \return 调用成功返回 T3D_OK；instance 为 nullptr 返回 T3D_ERR_INVALID_PARAM；映射中找不到对象返回 T3D_ERR_NOT_FOUND；否则返回 writeModificationToObject 的结果
         */
        static TResult applyModification(PrefabInstance *instance, const PropertyModification &mod);

        /**
         * \brief 依次把覆盖列表应用到实例；单条失败不中断，最终返回最后一次失败码
         * \param [in] instance : Prefab 实例；为 nullptr 时失败
         * \param [in] mods : 覆盖列表；为空时返回 T3D_OK
         * \return 全部成功返回 T3D_OK；instance 为 nullptr 返回 T3D_ERR_INVALID_PARAM；否则返回最后一条失败的 applyModification 结果
         */
        static TResult applyModifications(PrefabInstance *instance, const PropertyModifications &mods);

        /**
         * \brief 把一条属性覆盖解码后写到对象的同名反射属性
         * \param [in,out] obj : 目标对象；为 nullptr 时失败
         * \param [in] mod : 提供属性名、值类型与编码数据
         * \return 调用成功返回 T3D_OK；obj 为 nullptr 或解码失败返回 T3D_ERR_INVALID_PARAM；属性不存在返回 T3D_ERR_NOT_FOUND；写入失败返回 T3D_ERR_FAIL
         */
        static TResult writeModificationToObject(Object *obj, const PropertyModification &mod);

        /**
         * \brief 在模板根层级的全部组件中按 UUID 查找 Component
         * \param [in] templateRoot : 模板层级根；为 nullptr 时返回 nullptr
         * \param [in] templateUUID : 要匹配的组件 UUID
         * \return 找到返回该 Component；根为 nullptr 或没有匹配组件时返回 nullptr
         */
        static Component *findComponentByTemplateUUID(GameObject *templateRoot, const UUID &templateUUID);

        /**
         * \brief 在模板根及其层级中按 UUID 查找 GameObject
         * \param [in] templateRoot : 模板层级根；为 nullptr 时返回 nullptr
         * \param [in] templateUUID : 要匹配的 GameObject UUID
         * \return 根自身或子层级中 UUID 匹配的 GameObject；找不到返回 nullptr
         */
        static GameObject *findGameObjectByTemplateUUID(GameObject *templateRoot, const UUID &templateUUID);
    };
}


#endif  /*__T3D_PREFAB_OVERRIDE_UTIL_H__*/