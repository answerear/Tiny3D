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

#ifndef __T3D_GAME_OBJECT_H__
#define __T3D_GAME_OBJECT_H__


#include "T3DTypedef.h"
#include "Component/T3DComponent.h"


namespace Tiny3D
{
    /**
     * \brief 场景实体：持有组件表、可选 TransformNode 层级，以及更新 / 剔除入口
     * \remarks 销毁走延迟队列（destroy → 入队 → Agent::endFrame 中 destroyComponents/destroyGameObjects）。
     *          managed=true 且当前有 Scene 时，构造会自动 Scene::addGameObject。
     */
    TCLASS()
    class T3D_ENGINE_API GameObject : public Object
    {
        friend class Scene;

        TRTTI_ENABLE(Object)
        TRTTI_FRIEND

    public:
        /**
         * \brief 创建 GameObject
         * \param [in] name : 对象名称
         * \param [in] managed : 为 true 且当前 Scene 非空时登记到场景，默认 true
         * \return 新对象智能指针
         */
        static GameObjectPtr create(const String &name, bool managed = true);

        /**
         * \brief 创建并挂载 Transform3D 组件
         * \param [in] name : 对象名称
         * \param [in] managed : 是否登记到当前场景，默认 true
         * \return 带 Transform3D 的新对象；create 失败则为 nullptr
         */
        static GameObjectPtr createWithTransform(const String &name, bool managed = true);

        /**
         * \brief 创建带 Transform3D 的对象；mesh 为 kMesh 时再加 Geometry，为 kSkinnedMesh 时再加 SkinnedGeometry，然后 seedBoundFromMesh
         * \param [in] name : 对象名称
         * \param [in] mesh : 网格。实现未判空。类型不是 kMesh 也不是 kSkinnedMesh 时返回 nullptr，并且不写 geometry
         * \param [out] geometry : 类型合法时赋值为新建的 Geometry 或 SkinnedGeometry；类型非法时不修改
         * \param [in] parent : 非空且新对象已有 TransformNode 时，在填充蒙皮子节点之前 addChild
         * \param [in] managed : 传给 createWithTransform，默认 true
         * \return 类型合法时返回新对象，否则返回 nullptr
         * \note 会遍历 submesh，按材质 UUID 取 Material 并 switchKeywords，只对第一个 submesh 调用 setMeshObject。kSkinnedMesh 还会 populateAllChildren，并把 getAnimationClips() 起始项的名字设为默认剪辑。材质、骨骼动画或剪辑表不满足断言时会触发断言
         */
        static GameObjectPtr createWithMesh(const String &name, Mesh *mesh, Geometry *&geometry, TransformNode *parent = nullptr, bool managed = true);

        /**
         * \brief 用 mesh 的包围体种子播种 Bound 组件（仅当无 Bound 时），并设为渲染剔除包围体
         * \param [in] go : 需要挂载 Bound 的 GameObject
         * \param [in] mesh : 提供包围体种子的 mesh
         * \param [in] geometry : 需设置渲染剔除包围体的 geometry，可为 nullptr
         * \return 播种成功返回新建 Bound；go/mesh 为空、无种子或已有 Bound 时返回 nullptr
         */
        static BoundPtr seedBoundFromMesh(GameObject *go, Mesh *mesh, Geometry *geometry);

        /**
         * \brief 排空待销毁组件队列
         * \note 由 Agent::endFrame 调用。非 Behaviour，或 Behaviour 的 wasAwaked 为真时调用 onDestroy；然后一律 unregister、setGameObject(nullptr) 并出队
         */
        static void destroyComponents();

        /**
         * \brief 处理等待销毁的 GameObject 队列：逐个 onDestroy 并出队
         * \note 由 Agent::endFrame 调用
         */
        static void destroyGameObjects();

        /**
         * \brief 从根节点出发，收集整棵子树的所有 GameObject 到扁平表
         * \param [in] root : 子树根节点；为 nullptr 时直接返回
         * \param [out] out : 收集结果，key 为 UUID，value 为 GameObjectPtr（不 clear）
         * \note 若 root 为 nullptr 则直接返回。有 TransformNode 时 visitAll，把每个节点的 GameObject 按 UUID 写入 out，不先 clear；没有 TransformNode 时只写入 root。visit 回调里对 getGameObject 未判空
         */
        static void collectHierarchy(GameObject *root, GameObjects &out);

        /**
         * \brief UUID 到对象指针的表
         * \remarks clone 在指针非空时写入。Prefab::instantiate 把表传给 clone，再交给 setupPrefabInstanceLink；instantiateUnlinked 传 nullptr
         */
        using TemplateInstanceMap = TUnorderedMap<UUID, Object*, UUIDHash, UUIDEqual>;

        /**
         * \brief 深拷贝当前节点；有 TransformNode 时再按 child 顺序递归克隆子节点并 addChild
         * \param [out] outMap : 非空时写入模板 UUID 到实例 Object 的映射，包括本节点、组件和子树。空指针则不记录
         * \return 新子树的根。没有 TransformNode 时只有 cloneSelf 的结果
         * \note cloneSelf 使用 create(mName)，managed 取默认 true，并在组件挂完后对当前场景调用 awakeBehaviours
         */
        GameObjectPtr clone(TemplateInstanceMap *outMap = nullptr) const;

        /**
         * \brief 反序列化后重建 TransformNode 场景树
         * \note 要求已有 TransformNode 组件，否则断言失败；供 Scene/Skeleton/Prefab 的 onPostLoad 调用
         */
        void setupHierarchy();

        ~GameObject() override = default;

        /**
         * \brief 对激活子树分发 onUpdate（经 TransformNode::visitActive）
         * \note 无 TransformNode 时为空操作
         */
        virtual void update();

        /**
         * \brief 对激活子树分发 onLateUpdate
         * \note 无 TransformNode 时为空操作
         */
        virtual void lateUpdate();

        /**
         * \brief 对激活子树分发 onFixedUpdate（由 Agent 固定步长循环驱动）
         * \note 无 TransformNode 时为空操作
         */
        virtual void fixedUpdate();

        /**
         * \brief 在激活子树上提交启用的 Renderable
         * \param [in] camera : 相机。为空，或本对象没有 TransformNode 时直接返回
         * \param [in] pipeline : 渲染管线。实现未判空
         * \note 从 camera->getGameObject() 取 FrustumBound。Renderable 已启用时：
         *       若 FrustumBound 为空或未启用（!isEnabled()），直接提交；
         *       否则优先取 renderable->getRenderBound()，若为空则取 go->getComponents<Bound>() 中首个 isEnabled() 为 true 的 Bound；
         *       若最终无有效或启用的 Bound（包括显式 renderBound 被禁用），不剔除直接提交；
         *       否则仅 frustum->test(bound) 返回 true 时才调用 pipeline->addRenderable。
         */
        virtual void frustumCulling(Camera *camera, RenderPipeline *pipeline) const;

        /**
         * \brief 在激活子树上把已启用的 Light 交给 pipeline->addLight
         * \param [in] pipeline : 渲染管线。实现未判空
         * \note 没有 TransformNode 时直接返回
         */
        virtual void setupLights(RenderPipeline *pipeline) const;

        /// 返回对象 UUID
        TPROPERTY(RTTRFuncName="UUID", RTTRFuncType="getter")
        const UUID &getUUID() const { return mUUID; }

        /// 返回对象名称
        TPROPERTY(RTTRFuncName="Name", RTTRFuncType="getter")
        const String &getName() const { return mName; }

        /**
         * \brief 返回 mIsActive
         * \remarks update、lateUpdate、fixedUpdate、frustumCulling、setupLights 都走 visitActive，其过滤条件是各节点的 isActive
         */
        TPROPERTY(RTTRFuncName="Active", RTTRFuncType="getter")
        bool isActive() const { return mIsActive; }

        /**
         * \brief 设置 mIsActive。与当前值相同则直接返回，否则写入并调用 syncHierarchyActiveState
         * \param [in] active : 新的自身激活标志
         */
        TPROPERTY(RTTRFuncName="Active", RTTRFuncType="setter")
        void setActive(bool active);

        /**
         * \brief 按 isActiveInHierarchy 同步 Behaviour：激活则 tryAwakeBehaviour，否则 refreshActiveState
         * \remarks sSuppressActiveSync 大于 0 时直接返回。有 TransformNode 时 visitAll，未激活节点也会访问；没有 TransformNode 时只处理自身。TransformNode 改父子关系后会调用本函数
         */
        void syncHierarchyActiveState();

        /**
         * \brief 使 syncHierarchyActiveState 在计数大于 0 时直接返回的嵌套守卫
         */
        class ActiveSyncScope
        {
        public:
            /// 递增 sSuppressActiveSync
            ActiveSyncScope();
            /// 递减 sSuppressActiveSync
            ~ActiveSyncScope();
            /// 禁止拷贝
            ActiveSyncScope(const ActiveSyncScope &) = delete;
            /// 禁止拷贝赋值
            ActiveSyncScope &operator=(const ActiveSyncScope &) = delete;
        };

        /**
         * \brief 返回自身与祖先的 mIsActive 是否都为 true
         * \remarks 自身为 false 则返回 false。有 mTransformNode 时从父节点向上看各节点 GameObject::isActive；没有 TransformNode 时只看自身。visitActive 过滤的是每一节点的 isActive，不是本函数
         */
        bool isActiveInHierarchy() const;

        /**
         * \brief 设置相机可见掩码
         * \param [in] mask : 掩码，默认 0x1
         */
        TPROPERTY(RTTRFuncName="CameraMask", RTTRFuncType="setter")
        void setCameraMask(uint32_t mask) { mCameraMask = mask; }

        /// 返回相机可见掩码
        TPROPERTY(RTTRFuncName="CameraMask", RTTRFuncType="getter")
        uint32_t getCameraMask() const { return mCameraMask; }

        /// 返回缓存的 TransformNode 指针，可能为 nullptr
        TransformNode *getTransformNode() const { return mTransformNode; }

        /**
         * \brief 先进入 ActiveSyncScope，再对 Transform 子树做后序遍历：每个节点 removeAllComponents，然后 destroyGameObject
         * \param [in] gameObject : 根对象。为空或没有 TransformNode 时不做任何事
         */
        static void destroy(GameObject *gameObject);

        /**
         * \brief 携带显式所属场景销毁子树（避免因切换宿主删到其它场景）
         */
        static void destroy(GameObject *gameObject, Scene *scene);

        /// 返回当前所属的场景（非拥有；游离/模板对象为 nullptr）
        Scene *getScene() const { return mScene; }

        /// 指定组件实例是否已处于待销毁队列
        static bool isComponentWaitingDestroy(const Component *component);

        /// 指定组件 UUID 是否已处于待销毁队列
        static bool isComponentUUIDWaitingDestroy(const UUID &uuid);

        /// 指定 GameObject UUID 是否已处于待销毁队列
        static bool isGameObjectUUIDWaitingDestroy(const UUID &uuid);

        /// 返回当前待销毁组件队列条目数（只读诊断）
        static size_t getWaitingDestroyComponentCount();

        /// 返回当前待销毁对象队列条目数（只读诊断）
        static size_t getWaitingDestroyGameObjectCount();

        /**
         * \brief 按精确组件实例指针移除单个组件（校验宿主、双表唯一及非必需 Transform）
         */
        TResult removeComponent(Component *instance);

#if defined(T3D_EDITOR)
        /**
         * \brief 更新队列槽位种类
         */
        enum class UpdateSlotKind : uint8_t
        {
            /// 预设有序槽（mUpdateComponents）
            kPresetSlot = 0,
            /// 按类名排序的回退多重映射（mUpdateComponents2）
            kFallbackMultimap
        };

        /**
         * \brief 单个组件的只读布局信息（顺序与更新槽位置）
         */
        struct ComponentLayoutEntry
        {
            UUID componentId {UUID::INVALID};
            size_t componentIndex {0};
            UpdateSlotKind slotKind {UpdateSlotKind::kPresetSlot};
            int32_t presetSlotKey {-1};
            String fallbackSlotKey {};
            size_t indexInSlot {0};
        };

        /**
         * \brief 受控挂载组件时的目标顺序与更新槽提示
         */
        struct ComponentAttachSpec
        {
            static constexpr size_t kAppendIndex = static_cast<size_t>(-1);
            size_t componentIndex {kAppendIndex};
            bool hasSlotHint {false};
            UpdateSlotKind slotKind {UpdateSlotKind::kPresetSlot};
            int32_t presetSlotKey {-1};
            String fallbackSlotKey {};
            size_t indexInSlot {kAppendIndex};
        };

        /**
         * \brief 编辑器组件暂摘句柄（move-only、不透明、仅限当前安全点内使用）
         */
        class T3D_ENGINE_API RemovalHandle
        {
            friend class GameObject;
        public:
            RemovalHandle() = default;
            ~RemovalHandle();
            RemovalHandle(RemovalHandle &&other) noexcept;
            RemovalHandle &operator=(RemovalHandle &&other) noexcept;
            RemovalHandle(const RemovalHandle &) = delete;
            RemovalHandle &operator=(const RemovalHandle &) = delete;

            /// 句柄是否持有尚未消费的摘除状态
            bool isValid() const { return mImpl != nullptr; }

        private:
            struct Impl;
            Impl *mImpl {nullptr};
        };

        /// 按组件显示顺序读取本对象上全部组件的布局与更新槽位置
        TResult readComponentLayout(TArray<ComponentLayoutEntry> &out) const;

        /// 按组件 UUID 在本对象上精确解析并校验组件实例
        TResult resolveComponent(const UUID &id, Component *&out) const;

        /// 受控摘除单个组件并暂存于局部句柄（不派发 Disable / Destroy / Unregister）
        TResult detachComponent(Component *instance, RemovalHandle &out);

        /// 将暂摘组件按原位置、原更新槽和原引用连接复挂（不重跑 Awake）
        TResult restoreDetached(RemovalHandle &handle);

        /// 最终确认组件删除：派发 Disable 并入延迟销毁队列
        TResult finalizeRemoval(RemovalHandle &handle);

        /// 指定最终 UUID 延迟构造未登记、未挂载的组件实例
        TResult createDetachedComponent(const RTTRType &type, const UUID &uuid, ComponentPtr &out) const;

        /// 将未挂载组件按指定顺序/槽位受控挂载到本对象
        TResult attachComponent(Component *component, const ComponentAttachSpec *spec = nullptr, bool deferLifecycle = true);

        /// 完成本对象延迟挂载组件的登记与生命周期启动
        TResult finishAttachment(Scene *scene = nullptr, bool *outNeedsCameraRebind = nullptr);

        /// 放弃单个尚未提交的延迟挂载组件
        TResult discardAttachment(Component *component);

        /// 放弃本对象上全部尚未提交的延迟挂载组件
        void discardAllDetachedAttachments();

        /// 批量完成一组互引对象的延迟挂载提交（先全量校验登记，再内置组件启动，最后 Behaviour Awake）
        static TResult finishAttachmentBatch(const TArray<GameObject*> &nodes, Scene *scene = nullptr, bool *outNeedsCameraRebind = nullptr);
#endif

        /**
         * \brief 按类名添加组件
         * \param [in] name : 组件类名（RTTR）
         * \return 新增组件；类型非法 / 创建失败 / 重复 TransformNode 时返回 nullptr
         */
        ComponentPtr addComponent(const String &name)
        {
            RTTRType type = RTTRType::get_by_name(name);
            return addComponent(type);
        }

        /**
         * \brief 按类型添加组件
         * \tparam [in] T : Component 子类
         * \return 新增组件智能指针；失败时为 nullptr
         */
        template <typename T>
        SmartPtr<T> addComponent()
        {
            RTTRType type = RTTRType::get<T>();
            return smart_pointer_cast<T>(addComponent(type));
        }

        /**
         * \brief 移除第一个匹配类名的组件
         * \param [in] name : 组件类名
         * \return 成功返回 T3D_OK；未找到返回 T3D_ERR_NOT_FOUND
         */
        TResult removeComponent(const String &name)
        {
            RTTRType type = RTTRType::get_by_name(name);
            return removeComponent(type);
        }

        /**
         * \brief 移除第一个匹配类型的组件
         * \tparam [in] T : 组件类型
         * \return 成功返回 T3D_OK；未找到返回 T3D_ERR_NOT_FOUND
         */
        template <typename T>
        TResult removeComponent()
        {
            RTTRType type = RTTRType::get<T>();
            return removeComponent(type);
        }

        /**
         * \brief 移除所有匹配类名的组件
         * \param [in] name : 组件类名
         * \return 成功返回 T3D_OK；未找到返回 T3D_ERR_NOT_FOUND
         */
        TResult removeComponents(const String &name)
        {
            RTTRType type = RTTRType::get_by_name(name);
            return removeComponents(type);
        }

        /**
         * \brief 移除所有匹配类型的组件
         * \tparam [in] T : 组件类型
         * \return 成功返回 T3D_OK；未找到返回 T3D_ERR_NOT_FOUND
         */
        template <typename T>
        TResult removeComponents()
        {
            RTTRType type = RTTRType::get<T>();
            return removeComponents(type);
        }

        /**
         * \brief 已 wasAwaked 的 Behaviour 先 invokeDisable，然后全部组件入销毁队列，清空两张组件表和两个更新队列，并把 mTransformNode 置空
         */
        void removeAllComponents();

        /**
         * \brief 获取第一个匹配类名的组件
         * \param [in] name : 组件类名
         * \return 命中返回组件，否则返回 nullptr
         */
        ComponentPtr getComponent(const String &name) const
        {
            RTTRType type = RTTRType::get_by_name(name);
            return getComponent(type);
        }

        /**
         * \brief 获取第一个匹配类型的组件
         * \tparam [in] T : 组件类型
         * \return 命中返回组件，否则返回 nullptr
         */
        template <typename T>
        SmartPtr<T> getComponent() const
        {
            RTTRType type = RTTRType::get<T>();
            return smart_pointer_cast<T>(getComponent(type));
        }

        /**
         * \brief 获取所有匹配类名的组件
         * \param [in] name : 组件类名
         * \return 匹配列表（可能为空）
         */
        TArray<ComponentPtr> getComponents(const String &name) const
        {
            RTTRType type = RTTRType::get_by_name(name);
            return getComponents<Component>(type);
        }

        /**
         * \brief 获取所有匹配类型（含派生）的组件
         * \tparam [in] T : 组件类型
         * \return 匹配列表（可能为空）
         */
        template <typename T>
        TArray<SmartPtr<T>> getComponents() const
        {
            RTTRType type = RTTRType::get<T>();
            return getComponents<T>(type);
        }

        using ComponentsSet = TUnorderedMultimap<String, ComponentPtr>;

        /// 返回序列化用组件表（类名 → 组件）
        TPROPERTY(RTTRFuncName = "Components", RTTRFuncType = "getter")
        const ComponentsSet &getAllComponents() const { return mComponentObjects; }

    protected:
        /// 委托 GameObject("")，managed 默认 true
        GameObject() : GameObject("") {}

        /**
         * \brief 写入 mName，生成 UUID，并按 Settings::componentSettins.updateOrders 的下标预建空的更新槽
         * \param [in] name : 对象名称
         * \param [in] managed : 为 true 且 SceneManager 的当前场景非空时，调用该场景的 addGameObject(this)
         */
        GameObject(const String &name, bool managed = true);

#if defined(T3D_EDITOR)
        /**
         * \brief 使用指定最终 UUID 构造对象（不写入任何 Scene，供受控延迟创建复用）
         */
        GameObject(const String &name, const UUID &uuid, bool managed);
#endif

        /// 按 Settings::componentSettins.updateOrders 预建更新槽
        void initUpdateSlots();

        /// 仅由 Scene 维护非拥有归属指针
        void setScene(Scene *scene) { mScene = scene; }

        /**
         * \brief 设置对象名称
         * \param [in] name : 新名称
         */
        TPROPERTY(RTTRFuncName="Name", RTTRFuncType="setter")
        void setName(const String &name) { mName = name; }

        /**
         * \brief 用 RTTR 创建组件、写入两张组件表和更新队列，并触发生命周期
         * \param [in] type : 须派生自 Component。本对象已有 TransformNode 时，再传入 TransformNode 的派生类会失败
         * \return 成功返回组件。类型不是 Component、TransformNode 重复，或 RTTR 创建/转换成 Component* 失败时返回 nullptr
         * \remarks 非 Behaviour 立刻 onStart。Behaviour 调用 tryAwakeBehaviour：还要处于播放态或 executeInEditMode，并且 isActiveInHierarchy 为真，才会 Awake 和 refreshActiveState
         */
        ComponentPtr addComponent(const RTTRType &type);

        /**
         * \brief 移除第一个精确匹配 type 的组件
         * \param [in] type : 组件类型
         * \return 成功返回 T3D_OK；未找到返回 T3D_ERR_NOT_FOUND
         * \remarks 已 Awake 的 Behaviour 先 invokeDisable；随后 erase 更新队列、unlink、入销毁队列。
         */
        TResult removeComponent(const RTTRType &type);

        /**
         * \brief 移除所有精确匹配 type 的组件
         * \param [in] type : 组件类型
         * \return 成功返回 T3D_OK；未找到返回 T3D_ERR_NOT_FOUND
         */
        TResult removeComponents(const RTTRType &type);

        /**
         * \brief 先按 type 精确查找；没有再按 RTTR 派生类列表的顺序，返回第一个已在 mComponents 里的派生实例
         * \param [in] type : 组件类型
         * \return 命中返回该组件，否则返回 nullptr
         */
        ComponentPtr getComponent(const RTTRType &type) const;

        /**
         * \brief 收集 type 及其派生类的全部组件实例
         * \tparam [in] T : 返回元素类型
         * \param [in] type : 匹配基类型
         * \return 匹配列表
         */
        template<typename T>
        TArray<SmartPtr<T>> getComponents(const RTTRType &type) const
        {
            TArray<SmartPtr<T>> components;

            for (const auto &item : mComponents)
            {
                if (item.first == type || item.first.is_derived_from(type))
                {
                    components.emplace_back(item.second);
                }
            }

            return components;
        }

        /**
         * \brief 将组件放入更新队列：优先精确匹配 Settings.updateOrders，Behaviour 派生落入 Behaviour 段，否则入无序队列
         * \param [in] type : 组件类型
         * \param [in] component : 组件裸指针
         */
        void putUpdatingQueue(const RTTRType &type, Component *component);

        /**
         * \brief 从有序 / 无序更新队列中摘除组件
         * \param [in] component : 待摘除组件
         * \note 队列存裸指针，销毁前必须先摘掉，否则后续 Update 会访问已释放对象
         */
        void eraseUpdatingQueue(Component *component);

        /**
         * \brief 断开同对象上其它组件对该组件的裸指针引用（当前清理 Renderable::renderBound）
         * \param [in] component : 即将被移除的组件
         */
        void unlinkComponentReferences(Component *component);

        /**
         * \brief 对象真正销毁时的回调；当前实现为空，可供派生类覆盖
         */
        virtual void onDestroy();

        /**
         * \brief 按有序更新队列再无序队列调用 onUpdate
         * \remarks 非 Behaviour 都会调用。Behaviour 还要 isEnabled 为真，并且 Agent::isPlaying 或 executeInEditMode 为真
         */
        void onUpdate();

        /**
         * \brief 按两个更新队列调用 Behaviour::onLateUpdate
         * \remarks 非 Behaviour 不调用。Behaviour 还要 isEnabled 为真，并且 Agent::isPlaying 或 executeInEditMode 为真
         */
        void onLateUpdate();

        /**
         * \brief 按两个更新队列调用 Behaviour::onFixedUpdate
         * \remarks 条件与 onLateUpdate 相同
         */
        void onFixedUpdate();

        /**
         * \brief 本对象 isActiveInHierarchy 为假时直接返回。否则对满足播放态或 executeInEditMode 的 Behaviour 先全部 invokeAwake，再 refreshActiveState；scene 非空则 enqueuePendingStart，为空则 invokeStart
         * \param [in] scene : 接收 pending-start 的场景，可以为 nullptr
         * \note 不读 Behaviour::isEnabled
         */
        void awakeBehaviours(Scene *scene);

        /**
         * \brief 将组件加入待销毁队列（已在队列则跳过）
         * \param [in] component : 待销毁组件
         */
        static void destroyComponent(Component *component);

        /**
         * \brief 将对象加入待销毁队列，并从所属 Scene 移除（已在队列则跳过）
         * \param [in] gameObject : 待销毁对象
         * \param [in] scene : 显式指定的目标场景，为空时取 gameObject->getScene()
         */
        static void destroyGameObject(GameObject *gameObject, Scene *scene = nullptr);

    private:
        /**
         * \brief 设置 UUID（序列化用）
         * \param [in] uuid : 新 UUID
         */
        TPROPERTY(RTTRFuncName="UUID", RTTRFuncType="setter")
        void setUUID(const UUID &uuid) { mUUID = uuid; }

        /**
         * \brief 克隆当前节点自身（不含子节点）：create + 克隆各组件并挂载，再 awakeBehaviours
         * \param [out] outMap : 非空时记录模板 UUID → 实例 Object
         * \return 不含子树的新 GameObject
         */
        GameObjectPtr cloneSelf(TemplateInstanceMap *outMap = nullptr) const;

        /**
         * \brief 反序列化设置组件表：赋值后 setupTransformNode + setupComponents
         * \param [in] components : 类名映射的组件集合
         */
        TPROPERTY(RTTRFuncName="Components", RTTRFuncType="setter")
        void setAllComponents(const ComponentsSet &components)
        {
            mComponentObjects = components;
            setupTransformNode();
            setupComponents();
        }

        /**
         * \brief 按 mComponentObjects 重建 mComponents，并对每项 putUpdatingQueue
         * \note SerializerManager::isInvokeLifecycleCallbacks 为真时 setGameObject，且对非 Behaviour 立刻 onStart。为假时不 setGameObject、不 onStart。本函数不调用 Behaviour 的 Awake 或 Start
         */
        void setupComponents();

        /**
         * \brief 从 mComponentObjects 中缓存第一个 TransformNode 派生组件到 mTransformNode
         */
        void setupTransformNode();

        /// 收集所有 mRenderBound 指向 component 的 Renderable 并清空其指针
        void unlinkComponentReferences(Component *component, TArray<Renderable*> *outUnlinked);

        /// 校验组件指针是否在双表中均唯一存在，并返回两处迭代器
        struct ComponentEntryPair;
        bool findComponentEntries(const Component *target, ComponentEntryPair &out);

        /// 计算给定类型的更新槽规则
        bool resolveUpdateSlotRule(const RTTRType &type, int32_t &outPresetSlot, String &outFallbackKey) const;

        ComponentsSet mComponentObjects {};

    protected:
        UUID mUUID {};                              ///< 对象 UUID
        String mName {};                            ///< 对象名称
        bool mIsActive {true};                      ///< 自身激活标志，影响子树更新与渲染遍历
        uint32_t mCameraMask {0x1};                 ///< 相机可见掩码

        Scene         *mScene {nullptr};            ///< 所属场景（非拥有，由 Scene 维护；模板对象为空）
        TransformNode *mTransformNode {nullptr};    ///< 缓存的 TransformNode，便于快速访问

        using Components = TUnorderedMultimap<RTTRType, ComponentPtr, RTTRTypeHash, RTTRTypeEqual>;

        Components  mComponents {};                 ///< 类型 → 组件表

#if defined(T3D_EDITOR)
        TArray<Component*> mComponentOrder {};      ///< 编辑器显示顺序表（与双表同步）
        TArray<Component*> mDeferredComponents {};  ///< 已延迟挂载但尚未 finishAttachment 的组件

        static uint64_t msSafepointEpoch;           ///< 安全点代次，destroyComponents 时递增以拒绝跨帧句柄
        static uint64_t msNextHandleToken;          ///< 摘除句柄操作令牌计数器

        /// 句柄复挂失败时释放仍处于暂摘态的组件，并销毁句柄实现
        static void abandonDetachedRemoval(RemovalHandle::Impl *impl);
#endif

        using ComponentList = TList<Component*>;
        using ComponentQueue = TMap<int32_t, ComponentList>;

        ComponentQueue mUpdateComponents {};        ///< 按 Settings.updateOrders 分槽的有序更新队列

        using ComponentQueue2 = TMultimap<String, Component*>;

        ComponentQueue2 mUpdateComponents2 {};      ///< 未列入 updateOrders 的回退更新队列（按类名排序的多重映射）

        using WaitingDestroyComponents = TList<ComponentPtr>;

        static WaitingDestroyComponents msWaitingDestroyComponents; ///< 待销毁组件队列

        using WaitingDestroyGameObjects = TList<GameObjectPtr>;

        static WaitingDestroyGameObjects msWaitingDestroyGameObjects; ///< 待销毁对象队列

        /**
         * \brief 播放态或 executeInEditMode，且 isActiveInHierarchy 为真时：invokeAwake、refreshActiveState；目标场景非空则 enqueuePendingStart，否则 invokeStart
         * \param [in] b : 为空，或不满足播放态 / executeInEditMode，或未 activeInHierarchy 时直接返回
         * \param [in] targetScene : 可选目标场景，为空时取 mScene，再回退到当前场景
         * \note 不读 Behaviour::isEnabled
         */
        void tryAwakeBehaviour(Behaviour *b, Scene *targetScene = nullptr);

        /// 只刷本对象上的 Behaviour，不遍历子树
        void syncBehavioursActiveState();

        /// ActiveSyncScope 嵌套计数，>0 时 syncHierarchyActiveState 直接返回
        static int32_t sSuppressActiveSync;
    };
}


#endif    /*__T3D_GAME_OBJECT_H__*/
