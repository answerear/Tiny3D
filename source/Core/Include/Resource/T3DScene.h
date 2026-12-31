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

#ifndef __T3D_SCENE_H__
#define __T3D_SCENE_H__


#include "Component/T3DTransformNode.h"
#include "Component/T3DBehaviour.h"
#include "Resource/T3DResource.h"
#include "Kernel/T3DGameObject.h"


namespace Tiny3D
{
    /**
     * \brief 场景资源：持有根 GameObject、按 order 索引的相机，以及待 Start 的 Behaviour
     */
    TCLASS()
    class T3D_ENGINE_API Scene : public Resource
    {
        friend class GameObject;

        TRTTI_ENABLE(Resource)
        TRTTI_FRIEND

    public:
        /**
         * \brief 以给定名称构造一个未初始化的 Scene
         * \param [in] name : 传入 Resource 的名称
         * \return 新建的 Scene 智能指针；不调用 init，根节点为空
         */
        static ScenePtr create(const String &name);
        
        /// 析构时清理已登记对象与相机的非拥有场景归属指针
        ~Scene() override;

        /**
         * \brief 返回资源类型
         * \return Type::kScene
         */
        Type getType() const override;

        /// 返回 mRootGameObject；未 init 或已卸载时为 nullptr
        virtual GameObject *getRootGameObject() const { return mRootGameObject; }

        /// 返回 mRootTransform；未 init 或已卸载时为 nullptr
        virtual Transform3D *getRootTransform() const { return mRootTransform; }

        /**
         * \brief 驱动场景更新
         * \remarks mRootGameObject 非空时先调用其 update，再调用 lateUpdate；为空则直接返回
         */
        virtual void update();

        /**
         * \brief 驱动场景固定步长更新
         * \remarks mRootGameObject 非空时调用其 fixedUpdate；为空则直接返回
         */
        virtual void fixedUpdate();

        /**
         * \brief 把 Behaviour 追加到 mPendingStart
         * \param [in] b : 为 nullptr 时忽略
         */
        void enqueuePendingStart(Behaviour *b);

        /**
         * \brief 冲刷 mPendingStart，对符合条件的 Behaviour 调用 invokeStart
         * \remarks 先与局部队列 swap，本帧 invokeStart 里新入队的项留到下次。
         *          wasStarted 的跳过；isActiveAndEnabled 的调用 invokeStart；
         *          否则仅当 getGameObject() 非空时放回队列
         */
        virtual void flushPendingStart();

        /**
         * \brief 按相机 order 插入 mCameras
         * \param [in] camera : 实现未判空，直接读取 UUID 与 order
         * \return UUID 已在列表中返回 T3D_ERR_DUPLICATED_ITEM；否则 emplace 后返回 T3D_OK
         * \remarks CameraList 是 multimap，相同 order 可以并存
         */
        virtual TResult addCamera(Camera *camera);

        /**
         * \brief 按相机 order 从 mCameras 删除
         * \param [in] camera : 实现未判空，只用其 getOrder()，不比较指针
         * \return 该 order 没有任何项时返回 T3D_ERR_NOT_FOUND，否则返回 T3D_OK
         * \remarks multimap::erase(key) 会删掉该 order 下的全部相机
         */
        virtual TResult removeCamera(Camera *camera);

        /**
         * \brief 按相机 UUID 从 mCameras 删除首个匹配项
         * \param [in] uuid : 与 Camera::getUUID() 比较
         * \return 找到并删除返回 T3D_OK，否则返回 T3D_ERR_NOT_FOUND
         */
        virtual TResult removeCamera(const UUID &uuid);

        /**
         * \brief 按相机所在 GameObject 的名称从 mCameras 删除首个匹配项
         * \param [in] name : 与 getGameObject()->getName() 比较；空宿主会跳过
         * \return 找到并删除返回 T3D_OK，否则返回 T3D_ERR_NOT_FOUND
         */
        virtual TResult removeCamera(const String &name);

        /**
         * \brief 迁移已登记相机的渲染排序键；失败保留旧 order 和原登记
         */
        virtual TResult updateCameraOrder(Camera *camera, uint32_t oldOrder, uint32_t newOrder);

        /// 返回当前待 Start 队列长度（只读诊断）
        size_t getPendingStartCount() const { return mPendingStart.size(); }

        /// 返回 mCameras 的常量引用（按 order 排序的 multimap）
        virtual const CameraList &getCameras() const { return mCameras; }

        /**
         * \brief 按 UUID 把 GameObject 插入 mGameObjects
         * \param [in] go : 为 nullptr 时打错误日志并返回 T3D_ERR_INVALID_PARAM
         * \return go 非空时返回 T3D_OK
         * \remarks UUID 已存在时 emplace 不覆盖，仍然返回 T3D_OK
         */
        virtual TResult addGameObject(GameObject *go);

        /**
         * \brief 按 go 的 UUID 从 mGameObjects 擦除，不销毁对象
         * \param [in] go : 实现未判空，直接调用 getUUID()
         * \return 无论是否擦除到都返回 T3D_OK
         */
        virtual TResult removeGameObject(GameObject *go);

        /**
         * \brief 按 UUID 从 mGameObjects 擦除，不销毁对象
         * \param [in] uuid : 映射表的键
         * \return 无论是否擦除到都返回 T3D_OK
         */
        virtual TResult removeGameObject(const UUID &uuid);

        /**
         * \brief 按 UUID 在 mGameObjects 中查找
         * \param [in] uuid : 映射表的键
         * \return 找到返回对象指针，否则返回 nullptr
         */
        virtual GameObject *getGameObject(const UUID &uuid) const
        {
            const auto it = mGameObjects.find(uuid);
            return it != mGameObjects.end() ? it->second : nullptr;
        }

        /**
         * \brief 返回 mGameObjects 的常量引用
         * \return 场景里登记过的 GameObject 表
         */
        const GameObjects &getAllGameObjects() const { return mGameObjects; }

        /**
         * \brief 对子树上的 Behaviour 调用 awakeBehaviours(this)
         * \param [in] root : 为 nullptr 时直接返回
         * \remarks 有 TransformNode 时 visitAll 遍历整棵子树，否则只处理 root。
         *          awakeBehaviours 在层级未激活时跳过；激活时 invokeAwake，
         *          再 refreshActiveState 并 enqueuePendingStart
         */
        void awakeHierarchy(GameObject *root);

        /// 返回 node->getParent() == nullptr；实现未判空，也不与 mRootTransform 比较
        virtual bool isSceneRoot(TransformNode *node) const { return node->getParent() == nullptr; }

        /**
         * \brief 从 mRootTransform 生成层级文本并写调试日志
         * \param [in] verbose : 为 true 时，每个节点附加组件类型名、含 Bone 时的 [BONE]，以及本地 T/E/S
         * \return mRootTransform 为 nullptr 时返回 "[EMPTY SCENE]"，否则返回 printHierarchy(false, verbose) 的文本
         */
        virtual String printSceneHierarchy(bool verbose = false);

#if defined(T3D_EDITOR)
        /**
         * \brief 编辑器子树暂摘句柄（move-only、不透明、仅限当前安全点内使用）
         */
        class T3D_ENGINE_API SubtreeRemovalHandle
        {
            friend class Scene;
        public:
            SubtreeRemovalHandle() = default;
            ~SubtreeRemovalHandle();
            SubtreeRemovalHandle(SubtreeRemovalHandle &&other) noexcept;
            SubtreeRemovalHandle &operator=(SubtreeRemovalHandle &&other) noexcept;
            SubtreeRemovalHandle(const SubtreeRemovalHandle &) = delete;
            SubtreeRemovalHandle &operator=(const SubtreeRemovalHandle &) = delete;

            /// 句柄是否持有尚未消费的子树摘除状态
            bool isValid() const { return mImpl != nullptr; }

        private:
            struct Impl;
            Impl *mImpl {nullptr};
        };

        /// 查询指定 GameObject UUID 在本场景中的登记状态（可用 / 已登记 / 待销毁）
        ObjectRegistrationState getGameObjectRegistrationState(const UUID &uuid) const;

        /// 指定最终 UUID 创建尚未登记到本场景的游离 GameObject
        TResult createDetachedNode(const String &name, const UUID &uuid, GameObjectPtr &out) const;

        /// 批量登记并受控启动一组游离节点及其延迟挂接的组件（校验全通过才提交，失败原子回滚）
        TResult finishAttachment(const TArray<GameObject*> &nodes, bool *outNeedsCameraRebind = nullptr);

        /// 放弃一组未提交的游离节点及其延迟挂接的组件，不污染场景与全局表
        TResult discardAttachment(const TArray<GameObject*> &nodes);

        /// 受控摘除子树（暂不销毁，可复挂或最终确认）；拒绝根节点及错归属节点
        TResult detachSubtree(GameObject *root, SubtreeRemovalHandle &out);

        /// 将暂摘子树原位复挂（恢复父子、登记、相机与待 Start，不重跑 Awake）
        TResult restoreDetachedSubtree(SubtreeRemovalHandle &handle);

        /// 最终确认子树删除：按子节点优先、组件先于节点派发 Disable 并入延迟销毁队列
        TResult finalizeSubtreeRemoval(SubtreeRemovalHandle &handle);

        /// 基类返回 nullptr
        virtual Camera *getEditorCamera() const { return nullptr; }

        /// 基类返回 nullptr
        virtual GameObject *getEditorGameObject() const { return nullptr; }

        /// 基类返回 nullptr
        virtual Transform3D *getEditorRootTransform() const { return nullptr; }

        /// 基类空实现，忽略 scene
        virtual void setRuntimeScene(Scene *scene) {}

        /// 基类返回 nullptr
        virtual Scene *getRuntimeScene() const { return nullptr; }
#endif

        /**
         * \brief 创建名为 SceneRoot 的根 GameObject，挂上 Transform3D，并记下其 UUID
         * \return 调用成功返回 T3D_OK
         * \remarks 不把根节点写入 mGameObjects
         */
        TResult init();
        
    protected:
        /**
         * \brief 以名称构造场景，不创建根节点
         * \param [in] name : 传入 Resource 的名称
         */
        Scene(const String &name);

        /**
         * \brief 用相同名称新建一个 Scene
         * \return create(getName()) 的结果
         * \remarks 不调用 cloneProperties 或 init，不复制层级、相机和 GameObject
         */
        ResourcePtr clone() const override;

        /**
         * \brief 空实现，不调用基类
         * \param [in] src : 未使用
         */
        void cloneProperties(const Resource * const src) override;

        /**
         * \brief 转调 Resource::onLoad
         * \param [in] archive : 原样传给基类
         * \return 基类结果；基类将状态设为 kLoaded，并让已登记组件加载依赖后返回 T3D_OK
         */
        TResult onLoad(Archive *archive) override;
        
        /**
         * \brief 销毁根 GameObject，并清空 mGameObjects 与 mCameras
         * \return Resource::onUnload 的结果；基类将状态设为 kUnloaded 并返回 T3D_OK
         * \remarks mRootGameObject 为空时跳过销毁，仍会清空两张表
         */
        TResult onUnload() override;

        /**
         * \brief 反序列化之后恢复根节点、层级、相机登记，并 awakeHierarchy
         * \remarks mRootGameObjectUUID 不是 INVALID 且能在 mGameObjects 中找到时，
         *          恢复 mRootGameObject，并把 getTransformNode() 静态转换为 Transform3D。
         *          随后对全部 GameObject 调用 setupHierarchy；每个带 Camera 的对象 addCamera。
         *          最后 awakeHierarchy(mRootGameObject)
         */
        void onPostLoad() override;

        /**
         * \brief 创建完成后的回调
         * \remarks 定义了 T3D_EDITOR 时调用 T3D_EDITOR_SCENE.setRuntimeScene(this)；否则函数体为空
         */
        void onPostInit() override;

        /**
         * \brief 把 Geometry（含派生）或 Skybox 登记到待加载组件集合
         * \param [in] component : 实现未判空，直接 get_type()；其他类型忽略
         */
        void onAddComponentForLoadingResource(Component *component) override;

        /// 按实例从待 Start 队列撤下并可选输出原下标（供 GameObject 摘除与销毁复用）
        bool removePendingStart(Behaviour *b, size_t *outIndex = nullptr);

        /// 按原下标将 Behaviour 插回待 Start 队列（供编辑器复挂使用）
        void insertPendingStartAt(Behaviour *b, size_t index);

        /// 清除本场景所持有 GameObject 与相机的非拥有场景归属指针
        void detachOwnershipPointers();

    private:
        using GameObjects = TUnorderedMap<UUID, GameObjectPtr, UUIDHash, UUIDEqual>;

        /// 委托 Scene("")
        Scene() : Scene("") {}

        /// 返回 mRootGameObjectUUID（RTTR RootGameObject）
        TPROPERTY(RTTRFuncName="RootGameObject", RTTRFuncType="getter")
        const UUID &getRootGameObjectUUID() const { return mRootGameObjectUUID; }

        /// 把 mRootGameObjectUUID 设为 uuid（RTTR RootGameObject）
        TPROPERTY(RTTRFuncName="RootGameObject", RTTRFuncType="setter")
        void setRootGameObjectUUID(const UUID &uuid) { mRootGameObjectUUID = uuid; }

        /// 返回 mGameObjects 的常量引用（RTTR GameObjects）
        TPROPERTY(RTTRFuncName="GameObjects", RTTRFuncType="getter")
        const GameObjects &getGameObjects() const { return mGameObjects; }

        /// 用 gameObjects 覆盖 mGameObjects（RTTR GameObjects）
        TPROPERTY(RTTRFuncName="GameObjects", RTTRFuncType="setter")
        void setGameObjects(const GameObjects &gameObjects) { mGameObjects = gameObjects; }
        
    protected:
        /// 根 GameObject，未创建时为 nullptr
        GameObjectPtr   mRootGameObject { nullptr };
        /// 根 Transform3D，未创建时为 nullptr
        Transform3DPtr  mRootTransform {nullptr};
        /// 以 order 为键的相机 multimap
        CameraList      mCameras {};
        /// 根 GameObject 的 UUID
        UUID            mRootGameObjectUUID {};
        /// UUID 到 GameObject 的表
        GameObjects     mGameObjects {};
        /// 等待 flushPendingStart 调用 invokeStart 的 Behaviour
        TList<BehaviourPtr> mPendingStart {};
    };

#if defined (T3D_EDITOR)
    /**
     * \brief 编辑器相机的绘制方式；ForwardRenderPipeline 在 T3D_EDITOR 下读取
     */
    enum class SceneDrawMode : uint32_t
    {
        /// 不覆盖光栅状态
        kShaded = 0,
        /// 编辑器相机使用线框，并且不画天空盒
        kWireframe,
        /// 编辑器相机先着色绘制，再追加一遍线框叠加
        kShadedWireframe,
    };

    /**
     * \brief 编辑器侧的 Scene 单例，可再绑一个运行时 Scene
     */
    class T3D_ENGINE_API EditorScene : public Scene, public Singleton<EditorScene>
    {
    public:
        /// 返回 mSceneCamera；本类没有赋值，默认 nullptr
        Camera *getEditorCamera() const override { return mSceneCamera; }

        /// 返回 Scene::mRootGameObject
        GameObject *getEditorGameObject() const override { return mRootGameObject; }

        /// 返回 Scene::mRootTransform
        Transform3D *getEditorRootTransform() const override { return mRootTransform; }

        /**
         * \brief 把 mRuntimeScene 设为 scene
         * \param [in] scene : 可为 nullptr
         */
        void setRuntimeScene(Scene *scene) override { mRuntimeScene = scene;}

        /// 返回 mRuntimeScene，未绑定时为 nullptr
        Scene *getRuntimeScene() const override { return mRuntimeScene; }

        /**
         * \brief 先 flush 本场景，再在 mRuntimeScene 非空时 flush 它
         */
        void flushPendingStart() override
        {
            Scene::flushPendingStart();
            if (mRuntimeScene != nullptr)
            {
                mRuntimeScene->flushPendingStart();
            }
        }

        /// 返回 mDrawMode
        SceneDrawMode getDrawMode() const { return mDrawMode; }

        /// 把 mDrawMode 设为 mode，不做校验
        void setDrawMode(SceneDrawMode mode) { mDrawMode = mode; }

        /**
         * \brief 返回运行时根 GameObject
         * \return 已知派生类 EditorSceneImpl 返回 mRuntimeRootGO；该成员只有默认 nullptr，没有写入
         */
        virtual GameObject *getRuntimeRootGameObject() const = 0;

        /**
         * \brief 返回运行时根 Transform3D
         * \return 已知派生类 EditorSceneImpl 返回 mRuntimeRootXform；build() 之前为 nullptr，build() 里设为游戏根节点
         */
        virtual Transform3D *getRuntimeRootTransform() const = 0;

    protected:
        /**
         * \brief 以名称构造，转调 Scene(name)
         * \param [in] name : 传入 Scene 的名称
         */
        EditorScene(const String &name) : Scene(name) {}
        
        /// 绑定的运行时 Scene，默认 nullptr
        Scene           *mRuntimeScene {nullptr};
        /// 编辑器相机，默认 nullptr
        CameraPtr       mSceneCamera {nullptr};
        /// 绘制方式，默认 kShaded
        SceneDrawMode   mDrawMode {SceneDrawMode::kShaded};
    };

    #define T3D_EDITOR_SCENE    (EditorScene::getInstance())

    T3D_EXTERN_SINGLETON(EditorScene)
#endif
}


#endif    /*__T3D_SCENE_H__*/
