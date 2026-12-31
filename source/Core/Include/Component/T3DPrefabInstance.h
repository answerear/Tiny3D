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

#ifndef __T3D_PREFAB_INSTANCE_H__
#define __T3D_PREFAB_INSTANCE_H__


#include "Component/T3DComponent.h"
#include "Component/T3DPropertyModification.h"


namespace Tiny3D
{
    /**
     * \brief 挂在实例根上的组件，记录源 Prefab、模板到实例的映射以及属性覆盖
     * \remarks 运行时 Object* 映射不随 cloneProperties 拷贝，需要时由序列化 UUID 数组重建
     */
    TCLASS()
    class T3D_ENGINE_API PrefabInstance : public Component
    {
        TRTTI_ENABLE(Component)
        TRTTI_FRIEND

    public:
        /// 模板 UUID 到实例 Object 的运行时映射
        using TemplateToInstanceMap = TUnorderedMap<UUID, Object*, UUIDHash, UUIDEqual>;

        /**
         * \brief 创建带新生成 UUID 的 PrefabInstance
         * \return 新建的 PrefabInstance 智能指针
         */
        static PrefabInstancePtr create();

        /// 默认析构
        ~PrefabInstance() override = default;

        /**
         * \brief 克隆本组件的源 Prefab UUID、属性覆盖与序列化 UUID 数组
         * \return 克隆成功返回新组件；cloneProperties 失败时返回 nullptr
         * \remarks 运行时 Object* 映射不会拷到克隆体
         */
        ComponentPtr clone() const override;

        /// 返回链接的源 Prefab UUID
        TPROPERTY(RTTRFuncName="SourcePrefabUUID", RTTRFuncType="getter")
        const UUID &getSourcePrefabUUID() const { return mSourcePrefabUUID; }

        /**
         * \brief 设置链接的源 Prefab UUID
         * \param [in] uuid : 源 Prefab 的 UUID，原样保存
         */
        TPROPERTY(RTTRFuncName="SourcePrefabUUID", RTTRFuncType="setter")
        void setSourcePrefabUUID(const UUID &uuid) { mSourcePrefabUUID = uuid; }

        /// 返回属性覆盖列表
        TPROPERTY(RTTRFuncName="Modifications", RTTRFuncType="getter")
        const PropertyModifications &getModifications() const { return mModifications; }

        /**
         * \brief 用给定列表替换属性覆盖
         * \param [in] mods : 新的覆盖列表，原样保存，不写到实例对象
         */
        TPROPERTY(RTTRFuncName="Modifications", RTTRFuncType="setter")
        void setModifications(const PropertyModifications &mods) { mModifications = mods; }

        /// 返回序列化的模板 UUID 数组
        TPROPERTY(RTTRFuncName="MappedTemplateUUIDs", RTTRFuncType="getter")
        const TArray<UUID> &getMappedTemplateUUIDs() const { return mMappedTemplateUUIDs; }

        /**
         * \brief 替换序列化的模板 UUID 数组
         * \param [in] uuids : 新数组，原样保存，不改运行时映射
         */
        TPROPERTY(RTTRFuncName="MappedTemplateUUIDs", RTTRFuncType="setter")
        void setMappedTemplateUUIDs(const TArray<UUID> &uuids) { mMappedTemplateUUIDs = uuids; }

        /// 返回序列化的实例 UUID 数组
        TPROPERTY(RTTRFuncName="MappedInstanceUUIDs", RTTRFuncType="getter")
        const TArray<UUID> &getMappedInstanceUUIDs() const { return mMappedInstanceUUIDs; }

        /**
         * \brief 替换序列化的实例 UUID 数组
         * \param [in] uuids : 新数组，原样保存，不改运行时映射
         */
        TPROPERTY(RTTRFuncName="MappedInstanceUUIDs", RTTRFuncType="setter")
        void setMappedInstanceUUIDs(const TArray<UUID> &uuids) { mMappedInstanceUUIDs = uuids; }

        /**
         * \brief 返回可修改的运行时模板 UUID 到实例 Object 映射
         * \return 内部映射的引用
         * \note 通过该引用增删表项不会更新序列化的模板 UUID 与实例 UUID 数组
         */
        TemplateToInstanceMap &getTemplateToInstanceMap() { return mTemplateToInstance; }

        /**
         * \brief 返回运行时模板 UUID 到实例 Object 映射
         * \return 内部映射的常量引用
         */
        const TemplateToInstanceMap &getTemplateToInstanceMap() const { return mTemplateToInstance; }

        /**
         * \brief 替换运行时映射，并按同一遍历顺序重建平行的模板 UUID 与实例 UUID 数组
         * \param [in] map : 模板 UUID 到实例对象。对象为 GameObject 或 Component 时写入其 UUID；空指针或其他 Object 写入 UUID::INVALID
         */
        void setTemplateToInstanceMap(const TemplateToInstanceMap &map);

        /**
         * \brief 清空运行时模板到实例映射，以及序列化的模板 UUID 与实例 UUID 数组
         */
        void clearTemplateToInstanceMap();

        /**
         * \brief 清空运行时映射后，按序列化 UUID 对在组件所在层级中重新绑定实例对象
         * \note mGameObject 为 nullptr 时清空后直接返回。只配对两个数组的较短长度；实例 UUID 先按 GameObject 查找，找不到再在层级组件中查找，仍找不到则跳过
         */
        void rebuildRuntimeMapFromSerializedUUIDs();

        /**
         * \brief 可检查地按序列化 UUID 数组重建运行时映射：校验等长、模板键唯一、实例归属与目标完整性；先构造候选表再交换，失败保留原表
         */
        TResult rebuildRuntimeMapFromSerializedUUIDsChecked();

        /**
         * \brief 用模板 UUID 在运行时映射中查找实例对象
         * \param [in] templateUUID : 模板对象 UUID
         * \return 命中返回对应 Object；映射中没有该键时返回 nullptr
         */
        Object *resolveInstanceObject(const UUID &templateUUID) const;

        /**
         * \brief 追加一条属性覆盖；同一模板对象与属性名的旧记录会先全部移除
         * \param [in] mod : 要记录的覆盖，其目标 UUID 与属性名用于匹配旧记录
         */
        void recordOverride(const PropertyModification &mod);

        /**
         * \brief 移除目标模板对象与属性名都匹配的全部覆盖记录
         * \param [in] targetObjectUUID : 模板对象 UUID
         * \param [in] propertyPath : 反射属性名
         */
        void clearOverride(const UUID &targetObjectUUID, const String &propertyPath);

        /// 清空属性覆盖列表
        void clearAllOverrides() { mModifications.clear(); }

        /**
         * \brief 对比源 Prefab 与当前实例，成功时用收集到的差异替换属性覆盖列表
         * \return 调用成功返回 T3D_OK；源 Prefab 解析不到返回 T3D_ERR_NOT_FOUND；否则返回 PrefabOverrideUtil::collectOverrides 的结果
         * \note 运行时映射为空时先按序列化 UUID 重建。收集失败时保留原有覆盖列表
         */
        TResult recordOverridesFromSource();

        /**
         * \brief 把属性覆盖列表写到映射中的实例对象
         * \return 返回 PrefabOverrideUtil::applyModifications 的结果
         * \note 运行时映射为空时先按序列化 UUID 重建。单条失败不中断，返回最后一次失败码；列表为空时该结果为 T3D_OK
         */
        TResult applyOverridesToInstance();

#if defined(T3D_EDITOR)
        /**
         * \brief 把属性覆盖写进源 Prefab 的模板对象并保存资产
         * \return 保存成功返回 T3D_OK；源 Prefab 或其根 GameObject 解析不到返回 T3D_ERR_NOT_FOUND；资产档案为空返回 T3D_ERR_FAIL；否则返回 PrefabManager::savePrefab 的结果
         * \remarks 先按模板 UUID 写回内存中的模板（先找 GameObject，找不到再找 Component；对象找不到或写入失败的条目跳过），再保存。保存路径优先用 Prefab 的 filename，为空则用 name。档案为空时模板内存可能已改，并返回 T3D_ERR_FAIL
         */
        TResult applyToPrefabAsset();

        /**
         * \brief 用源 Prefab 模板上的属性值写回实例，并删除对应覆盖记录
         * \param [in] targetObjectUUID : 模板对象 UUID
         * \param [in] propertyPath : 反射属性名
         * \return 写回并删除记录后返回 T3D_OK；源 Prefab 解析不到返回 T3D_ERR_NOT_FOUND；模板对象或实例对象缺失时删除该记录并返回 T3D_ERR_NOT_FOUND
         * \note 反射属性无效或写入失败时仍删除该记录并返回 T3D_OK。实例对象只查当前运行时映射
         */
        TResult revert(const UUID &targetObjectUUID, const String &propertyPath);

        /**
         * \brief 对当前每条覆盖调用 revert，然后清空覆盖列表
         * \return 恒返回 T3D_OK
         * \note 不检查单条 revert 的返回值。源 Prefab 解析不到时实例属性保持原值，覆盖列表仍会被清空
         */
        TResult revertAll();

        /**
         * \brief 拆开 Prefab 实例时移除 PrefabInstance 的范围
         */
        enum class UnpackMode
        {
            /// 只处理传入的实例根
            kOutermostRootOnly,
            /// 处理实例根及其子层级
            kCompletely
        };

        /**
         * \brief 移除 PrefabInstance 组件以断开与 Prefab 的链接
         * \param [in] instanceRoot : 实例根 GameObject；为 nullptr 时失败
         * \param [in] mode : kOutermostRootOnly 只移除根上的 PrefabInstance；kCompletely 再移除子层级上的 PrefabInstance
         * \return 调用成功返回 T3D_OK；instanceRoot 为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         */
        static TResult unpackPrefab(GameObject *instanceRoot, UnpackMode mode);
#endif

    protected:
        /// 默认构造
        PrefabInstance() = default;

        /**
         * \brief 以指定 UUID 构造，并交给 Component 保存
         * \param [in] uuid : 组件唯一标识
         */
        PrefabInstance(const UUID &uuid);

        /**
         * \brief 从源 PrefabInstance 拷贝源 Prefab UUID、属性覆盖与序列化 UUID 数组，并清空运行时映射
         * \param [in] src : 源组件；基类返回成功后按 PrefabInstance 静态转换并读取
         * \return 调用成功返回 T3D_OK；基类 cloneProperties 失败时返回其结果
         */
        TResult cloneProperties(const Component * const src) override;

        /**
         * \brief 按源 Prefab UUID 解析 Prefab：先查 Prefab 管理器缓存，否则按 UUID 加载
         * \param [out] holder : 进入时先置 nullptr。仅加载路径会持有 loadPrefab 的结果；缓存命中时保持 nullptr
         * \return 缓存中类型为 Prefab 的资源，或加载得到的 Prefab；源 UUID 为 UUID::INVALID 或加载失败时返回 nullptr
         * \remarks 缓存优先，以避免在不支持 UUID 寻址的档案上按 UUID 读档。缓存里同 UUID 的资源类型不是 Prefab 时会继续加载
         */
        Prefab *resolveSourcePrefab(PrefabPtr &holder) const;

        /**
         * \brief 清空运行时模板到实例映射
         */
        void rebuildTemplateMapFromHierarchy();

    protected:
        UUID mSourcePrefabUUID {};
        PropertyModifications mModifications {};
        TArray<UUID> mMappedTemplateUUIDs {};
        TArray<UUID> mMappedInstanceUUIDs {};
        TemplateToInstanceMap mTemplateToInstance {};
    };
}


#endif  /*__T3D_PREFAB_INSTANCE_H__*/