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

#ifndef __T3D_PREFAB_H__
#define __T3D_PREFAB_H__


#include "Resource/T3DResource.h"
#include "Kernel/T3DGameObject.h"


namespace Tiny3D
{
    /**
     * \brief 保存一棵 GameObject 子树，并能克隆出带或不带 PrefabInstance 的实例
     */
    TCLASS()
    class T3D_ENGINE_API Prefab : public Resource
    {
        TRTTI_ENABLE(Resource)
        TRTTI_FRIEND
        
    public:
        /**
         * \brief 以名称构造 Prefab，根节点为空
         * \param [in] name : 传入 Resource 的名称
         * \return 新建的 Prefab 智能指针
         */
        static PrefabPtr create(const String &name);

        /**
         * \brief 以名称和根 GameObject 构造 Prefab
         * \param [in] name : 传入 Resource 的名称
         * \param [in] root : 可为 nullptr；非空时记下其 UUID
         * \return 新建的 Prefab 智能指针
         */
        static PrefabPtr create(const String &name, GameObjectPtr root);

        /// 析构函数体为空
        ~Prefab() override;

        /**
         * \brief 返回资源类型
         * \return Type::kPrefab
         */
        Type getType() const override;

        /// 返回 mRootGameObject，未设置时为 nullptr
        GameObject *getRootGameObject() const { return mRootGameObject; }

        /**
         * \brief 替换运行时根节点，并同步 mRootGameObjectUUID
         * \param [in] root : 非空时 UUID 取自该对象；为空时 UUID 设为 UUID::INVALID
         */
        void setRootGameObject(GameObjectPtr root);

        /**
         * \brief 克隆根子树并挂上 PrefabInstance，不加入场景
         * \return instantiateInternal(true) 的结果；根为空或 clone 失败时为 nullptr
         */
        GameObjectPtr instantiate() const;

        /**
         * \brief 克隆带 PrefabInstance 的实例，登记进场景并尝试挂到父节点，然后 awakeHierarchy
         * \param [in] scene : 为 nullptr 时打错误日志并返回 nullptr
         * \param [in] parent : 为空时改用 scene->getRootTransform()
         * \return 实例根；场景为空或克隆失败时返回 nullptr
         * \remarks 先 collectHierarchy 再逐个 addGameObject。节点与挂接父节点都非空时才 addChild
         */
        GameObjectPtr instantiate(Scene *scene, TransformNode *parent = nullptr) const;

        /**
         * \brief 克隆根子树，不建立 PrefabInstance
         * \return instantiateInternal(false) 的结果；根为空或 clone 失败时为 nullptr
         */
        GameObjectPtr instantiateUnlinked() const;

        /**
         * \brief 返回基 Prefab 的 UUID
         * \return mBasePrefabUUID；不是 Variant 时为 UUID::INVALID
         */
        TPROPERTY(RTTRFuncName="BasePrefabUUID", RTTRFuncType="getter")
        const UUID &getBasePrefabUUID() const { return mBasePrefabUUID; }

        /// 把 mBasePrefabUUID 设为 uuid（RTTR BasePrefabUUID）
        TPROPERTY(RTTRFuncName="BasePrefabUUID", RTTRFuncType="setter")
        void setBasePrefabUUID(const UUID &uuid) { mBasePrefabUUID = uuid; }

        /// mBasePrefabUUID 不是 UUID::INVALID 时返回 true
        bool isVariant() const { return mBasePrefabUUID != UUID::INVALID; }
        
    protected:
        /**
         * \brief 以名称构造，根节点保持为空
         * \param [in] name : 传入 Resource 的名称
         */
        Prefab(const String &name);

        /**
         * \brief 以名称构造并保存根节点
         * \param [in] name : 传入 Resource 的名称
         * \param [in] root : 非空时把 mRootGameObjectUUID 设为 root->getUUID()；为空则不改 UUID
         */
        Prefab(const String &name, GameObjectPtr root);
        
        /**
         * \brief 用相同名称新建 Prefab，再 cloneProperties(this)
         * \return 新 Prefab 智能指针
         */
        ResourcePtr clone() const override;

        /**
         * \brief 拷贝扁平表、根 UUID、根指针和基 Prefab UUID
         * \param [in] src : 静态转换为 Prefab* 后读取；先调用 Resource::cloneProperties
         * \remarks 根 GameObject 与扁平表是共享同一批智能指针，不是再克隆一棵子树。
         *          基类会重新生成 UUID，并复制名称、文件名、状态与完成回调
         */
        void cloneProperties(const Resource * const src) override;

        /**
         * \brief 先调用 Resource::onLoad，成功后再遍历 mNeedToLoadResourceComponents
         * \param [in] archive : 原样传给基类和 onLoadResource
         * \return 基类 onLoad 的结果；基类实现返回 T3D_OK
         * \remarks 基类会先遍历该集合调用 onLoadResource，然后清空集合
         */
        TResult onLoad(Archive *archive) override;

        /**
         * \brief 销毁根节点和 mGameObjects 里的节点，再清空表与待加载组件集合
         * \return Resource::onUnload 的结果；基类将状态设为 kUnloaded 并返回 T3D_OK
         * \remarks 根非空时先 GameObject::destroy。扁平表里的节点随后再次 destroy
         */
        TResult onUnload() override;

        /**
         * \brief 把根子树收进 mGameObjects，并记下根 UUID
         * \remarks mRootGameObject 为空时打警告并返回，不改现有扁平表。
         *          否则先清空表，再 collectHierarchy
         */
        void onPreSave() override;

        /**
         * \brief 重建层级与根指针；Variant 再尝试解析基 Prefab
         * \remarks 每个 GameObject 都 setupHierarchy。能按 mRootGameObjectUUID 找到则设为根，
         *          否则打错误日志并把 mRootGameObject 置为 nullptr。
         *          isVariant 且根非空时，先 PrefabManager::getResource，没有再
         *          AssetManager::loadPrefab；仍没有则只打警告，这里不做差异合并
         */
        void onPostLoad() override;

        /**
         * \brief 把组件插入 mNeedToLoadResourceComponents
         * \param [in] component : 实现未判空，也不按类型过滤
         */
        void onAddComponentForLoadingResource(Component *component) override;

    private:
        /// 委托 Prefab("")
        Prefab() : Prefab("") {}

        /// 返回 mGameObjects 的常量引用（RTTR GameObjects）
        TPROPERTY(RTTRFuncName="GameObjects", RTTRFuncType="getter")
        const GameObjects &getGameObjects() const { return mGameObjects; }

        /// 用 gameObjects 覆盖 mGameObjects（RTTR GameObjects）
        TPROPERTY(RTTRFuncName="GameObjects", RTTRFuncType="setter")
        void setGameObjects(const GameObjects &gameObjects) { mGameObjects = gameObjects; }

        /// 返回 mRootGameObjectUUID（RTTR RootGameObjectUUID）
        TPROPERTY(RTTRFuncName="RootGameObjectUUID", RTTRFuncType="getter")
        const UUID &getRootGameObjectUUID() const { return mRootGameObjectUUID; }

        /// 把 mRootGameObjectUUID 设为 uuid（RTTR RootGameObjectUUID）
        TPROPERTY(RTTRFuncName="RootGameObjectUUID", RTTRFuncType="setter")
        void setRootGameObjectUUID(const UUID &uuid) { mRootGameObjectUUID = uuid; }

    protected:
        /// 子树扁平表
        GameObjects mGameObjects {};
        /// 根节点 UUID
        UUID mRootGameObjectUUID {};
        /// 运行时根 GameObject，默认 nullptr
        GameObjectPtr mRootGameObject {nullptr};
        /// 基 Prefab UUID，默认 UUID::INVALID
        UUID mBasePrefabUUID {};

        /// 待在 onLoad 中调用 onLoadResource 的组件
        using NeedToLoadResourceComponents = TSet<Component*>;
        NeedToLoadResourceComponents mNeedToLoadResourceComponents {};

        /**
         * \brief 克隆 mRootGameObject 子树，linked 为 true 时再建立 PrefabInstance
         * \param [in] linked : true 时把模板到实例的映射传给 clone，并调用 setupPrefabInstanceLink
         * \return 根为空时打错误日志并返回 nullptr；clone 返回空也返回 nullptr
         */
        GameObjectPtr instantiateInternal(bool linked) const;

        /**
         * \brief 在实例根上取得或添加 PrefabInstance，并写入源 Prefab 与模板映射
         * \param [in] instanceRoot : 为 nullptr 时直接返回
         * \param [in] map : 逐项拷进 PrefabInstance::TemplateToInstanceMap
         * \remarks 没有 PrefabInstance 时 addComponent。组件仍为空则不再设置
         */
        void setupPrefabInstanceLink(GameObject *instanceRoot,
            const GameObject::TemplateInstanceMap &map) const;
    };
}


#endif    /*__T3D_PREFAB_H__*/
