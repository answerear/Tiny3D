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


#ifndef __T3D_TRANSFORM_NODE_H__
#define __T3D_TRANSFORM_NODE_H__


#include "Component/T3DComponent.h"


#define USE_GENARAL_MULTI_TREE


#if !defined (USE_GENARAL_MULTI_TREE)
namespace Tiny3D
{
    /**
     * \brief 用双向兄弟链表保存子节点的场景变换节点
     * \remarks 仅在未定义 USE_GENARAL_MULTI_TREE 时编译。
     *          未激活节点的 visit 会跳过该节点及其子链表。
     *          onDestroy 只把自己从父节点摘下，不拆除子节点。
     */
    TCLASS()
    class T3D_ENGINE_API TransformNode : public Component
    {
        friend class GameObject;
        
        TRTTI_ENABLE(Component)
        TRTTI_FRIEND
        
    public:
        /// 析构函数体为空，不在此处拆除父子关系
        ~TransformNode() override;

        /**
         * \brief 前序遍历自身与子链表；本节点未激活时整段子树都不访问
         * \tparam [in] VisitAction : 可调用对象，以 (TransformNode *, 转发后的 Args...) 调用
         * \tparam [in] Args : 随回调完美转发的额外参数类型
         * \param [in] action : 访问回调
         * \param [in,out] args : 转发给回调的额外参数
         * \note 先访问自身，再沿 getNextSibling 递归子节点。
         *       过滤条件是 getGameObject()->isActive()，GameObject 为空时会解引用。
         */
        template <typename VisitAction, typename ...Args>
        void visitActive(VisitAction &&action, Args &&...args);

        /**
         * \brief 前序遍历自身与整条子链表，不看激活状态
         * \tparam [in] VisitAction : 可调用对象，以 (TransformNode *, 转发后的 Args...) 调用
         * \tparam [in] Args : 随回调完美转发的额外参数类型
         * \param [in] action : 访问回调
         * \param [in,out] args : 转发给回调的额外参数
         * \note 子节点沿 getNextSibling 前进
         */
        template <typename VisitAction, typename ...Args>
        void visitAll(VisitAction &&action, Args &&...args);

        /**
         * \brief 后序并逆兄弟序遍历；本节点未激活时整段子树都不访问
         * \tparam [in] VisitAction : 可调用对象，以 (TransformNode *, 转发后的 Args...) 调用
         * \tparam [in] Args : 随回调完美转发的额外参数类型
         * \param [in] action : 访问回调
         * \param [in,out] args : 转发给回调的额外参数
         * \note 从 getLastChild 起沿 getPrevSibling 递归，子树完成后再访问自身。
         *       过滤条件是 getGameObject()->isActive()，GameObject 为空时会解引用。
         */
        template <typename VisitAction, typename ...Args>
        void reverseVisitActive(VisitAction &&action, Args &&...args);

        /**
         * \brief 后序并逆兄弟序遍历整条子链表，不看激活状态
         * \tparam [in] VisitAction : 可调用对象，以 (TransformNode *, 转发后的 Args...) 调用
         * \tparam [in] Args : 随回调完美转发的额外参数类型
         * \param [in] action : 访问回调
         * \param [in,out] args : 转发给回调的额外参数
         * \note 从 getLastChild 起沿 getPrevSibling 递归，子树完成后再访问自身
         */
        template <typename VisitAction, typename ...Args>
        void reverseVisitAll(VisitAction &&action, Args &&...args);

        /**
         * \brief 把 node 接到子链表末尾，记下 UUID，并同步其激活状态
         * \param [in] node : 待添加节点。T3D_DEBUG 下断言其父节点为空；函数体不把空指针或已有父节点当成错误返回
         * \return 调用成功返回 T3D_OK。函数体没有其它失败返回
         * \remarks 无子节点时 node 同时成为首尾；否则插到 mLastChild 之后。
         *          随后写父指针、递增计数、把 UUID 追加进 mChildrenUUID、调用 onAttachParent。
         *          GameObject 非空时调用 syncHierarchyActiveState。
         */
        virtual TResult addChild(TransformNode *node);

        /**
         * \brief 按指针摘除子节点
         * \param [in] node : 待摘除节点
         * \return node 为空时记录日志并返回 T3D_ERR_INVALID_POINTER；否则返回 removeChild(node->getUUID()) 的结果
         */
        virtual TResult removeChild(TransformNode *node);

        /**
         * \brief 按 UUID 从列表和兄弟链表中摘除子节点
         * \param [in] nodeID : 子节点 UUID
         * \return nodeID 为 UUID::INVALID 时记录日志并返回 T3D_ERR_INVALID_ID；其余情况返回 T3D_OK
         * \remarks 列表里有该 ID 时先删掉。再沿 mFirstChild 的后继查找同 UUID 的节点：
         *          找到则 onDetachParent、父指针置空、计数减一，并改写相邻兄弟的链接。
         *          计数变为 0 时清空首尾指针。找到的节点其 GameObject 非空时 syncHierarchyActiveState。
         *          链表中没有匹配节点时仍然返回 T3D_OK。
         */
        virtual TResult removeChild(const UUID &nodeID);

        /**
         * \brief 摘掉全部直接子节点并清空链表与 UUID 列表
         * \return 调用成功返回 T3D_OK
         * \remarks 对每个子节点 onDetachParent、父指针置空，并断开与相邻兄弟的链接，
         *          然后清空首尾、计数和 mChildrenUUID。GameObject 非空的节点再 syncHierarchyActiveState。
         */
        virtual TResult removeAllChildren();

        /**
         * \brief 若 mParent 非空，调用父节点的 removeChild(this)
         * \return 调用成功返回 T3D_OK。无父节点时同样返回 T3D_OK，且不传播 removeChild 的结果
         */
        TResult removeFromParent();

        /// 返回第一个子节点；没有子节点时为 nullptr
        TransformNode *getFirstChild() const;

        /// 返回最后一个子节点；没有子节点时为 nullptr
        TransformNode  *getLastChild() const;

        /**
         * \brief 在直接子链表中按 UUID 线性查找，不递归孙节点
         * \param [in] nodeID : 子节点 UUID
         * \return 找到返回该节点，否则 nullptr
         */
        TransformNode *getChild(const UUID &nodeID) const;

        /**
         * \brief 在直接子链表中按 GameObject 名称线性查找，不递归孙节点
         * \param [in] name : 与 GameObject::getName() 比较的名称
         * \return 找到第一个同名节点则返回它，否则 nullptr
         * \note 比较前直接调用 getGameObject()，子节点没有 GameObject 时会解引用
         */
        TransformNode *getChild(const String &name) const;

        /// 返回前一个兄弟节点；链表头为 nullptr
        TransformNode *getPrevSibling() const;

        /// 返回后一个兄弟节点；链表尾为 nullptr
        TransformNode *getNextSibling() const;

        /// 返回直接子节点计数 mChildrenCount
        size_t getChildrenCount() const;

        /// 返回父节点；没有父节点时为 nullptr
        TransformNode *getParent() const;

    protected:
        /// 默认构造，成员取类内初始值
        TransformNode() = default;
        
        /**
         * \brief 以指定 UUID 交给 Component 构造，函数体无其它初始化
         * \param [in] uuid : 组件唯一标识
         */
        TransformNode(const UUID &uuid);

        /**
         * \brief 检查 src 非空后，沿本节点现有子链表 clone 并 addChild
         * \param [in] src : 只做空指针判断，不读取其成员
         * \return src 为空时记录日志并返回 T3D_ERR_INVALID_POINTER；否则返回 T3D_OK
         * \note 循环的是 this 的 mFirstChild，不是 src 的子节点。
         *       对每个子节点调用 clone()，再以克隆体为参数调用该子节点的 cloneProperties，然后 addChild。
         *       addChild 会改写链表尾部的兄弟指针。
         */
        TResult cloneProperties(const Component * const src) override;

        /**
         * \brief 挂上父节点后的钩子，函数体为空
         * \param [in] parent : 新父节点，本实现不读取
         */
        virtual void onAttachParent(TransformNode *parent);

        /**
         * \brief 离开父节点后的钩子，函数体为空
         * \param [in] parent : 原父节点，本实现不读取
         */
        virtual void onDetachParent(TransformNode *parent);

        /**
         * \brief 在抑制激活同步的范围内，有父节点时让父节点 removeChild(this)，再调用 Component::onDestroy
         */
        void onDestroy() override;

    private:
        /// 序列化用的子节点 UUID 列表
        using ChildrenUUID = TList<UUID>;

        /// 返回序列化用的子节点 UUID 列表
        TPROPERTY(RTTRFuncName="Children", RTTRFuncType="getter")
        const ChildrenUUID &getChildrenUUID() const { return mChildrenUUID; }

        /**
         * \brief 替换序列化用的子节点 UUID 列表
         * \param [in] childrenUUID : 新的 UUID 列表
         * \note 只赋值给 mChildrenUUID，不调用 setupHierarchy，也不改当前兄弟链表
         */
        TPROPERTY(RTTRFuncName="Children", RTTRFuncType="setter")
        void setChildrenUUID(const ChildrenUUID &childrenUUID) { mChildrenUUID = childrenUUID; }

        /**
         * \brief 抑制激活同步，按 mChildrenUUID 从 msComponents 取组件并写指针
         * \note 调试断言 UUID 不是 INVALID。映射里没有的项跳过，且不调用 onAttachParent。
         *       下标 0 同时写入首尾并设置父指针，之后 prev 一直停在首项。
         *       中间项把 mPrevSibling 指到首项，并让首项的 mNextSibling 指向该项，不写父指针。
         *       最后一项且不是第 0 项时写入父指针，mPrevSibling 指到首项，不改首项的 mNextSibling。
         */
        void setupHierarchy();
        
    private:
        /// 子节点数量
        uint32_t            mChildrenCount {0};
        /// 父节点
        TransformNodePtr    mParent {nullptr};
        /// 第一个子节点
        TransformNodePtr    mFirstChild {nullptr};
        /// 最后一个子节点
        TransformNodePtr    mLastChild {nullptr};
        /// 前一个兄弟节点
        TransformNodePtr    mPrevSibling {nullptr};
        /// 后一个兄弟节点
        TransformNodePtr    mNextSibling {nullptr};

        /// 序列化的子节点 UUID 列表
        ChildrenUUID        mChildrenUUID {};
    };

}


#include "T3DTransformNode.inl"

#else

namespace Tiny3D
{
    /**
     * \brief 以组件 UUID 为键、基于 TreeNode 管理父子层次的场景变换节点
     * \remarks 定义了 USE_GENARAL_MULTI_TREE 时编译本类。
     *          onDestroy 先从父节点移除，再 removeAllChildren。
     *          cloneProperties 不复制子树；GameObject::clone() 按 child_begin 递归克隆并 addChild。
     */
    TCLASS()
    class T3D_ENGINE_API TransformNode : public Component, public TreeNode<UUID, TransformNode, TransformNodePtr, UUIDHash, UUIDEqual>
    {
        friend class GameObject;
        TRTTI_ENABLE(Component)
        TRTTI_FRIEND
        
    public:
        /// 析构函数体为空，不在此处拆除父子关系
        ~TransformNode() override;

        /**
         * \brief 前序 DFS；GameObject 未激活的节点及其子树都不访问
         * \tparam [in] VisitAction : 可调用对象，以 (int32_t depth, TransformNode *, Args...) 调用
         * \tparam [in] Args : 以左值引用传给 dfs_visit 的额外参数类型
         * \param [in] action : 访问回调
         * \param [in,out] args : 传给回调的左值
         * \note 深度从 0 起，先访问自身再按子节点存储顺序递归。
         *       过滤条件是 getGameObject()->isActive()，GameObject 为空时会解引用。
         */
        template <typename VisitAction, typename ...Args>
        void visitActive(const VisitAction &action, Args &...args)
        {
            int32_t depth = 0;
            dfs_visit(depth, true,
                [](TransformNode *node) { return node->getGameObject()->isActive(); },
                action, args...);
        }
        
        /**
         * \brief 前序 DFS 整棵子树，不过滤激活状态
         * \tparam [in] VisitAction : 可调用对象，以 (int32_t depth, TransformNode *, Args...) 调用
         * \tparam [in] Args : 以左值引用传给 dfs_visit 的额外参数类型
         * \param [in] action : 访问回调
         * \param [in,out] args : 传给回调的左值
         * \note 传给 dfs_visit 的查询回调为空，因此每个节点都会访问。深度从 0 起
         */
        template <typename VisitAction, typename ...Args>
        void visitAll(const VisitAction &action, Args &...args)
        {
            int32_t depth = 0;
            dfs_visit(depth, true, nullptr, action, args...);
        }

        /**
         * \brief 后序 DFS；GameObject 未激活的节点及其子树都不访问
         * \tparam [in] VisitAction : 可调用对象，以 (int32_t depth, TransformNode *, Args...) 调用
         * \tparam [in] Args : 以左值引用传给 dfs_visit 的额外参数类型
         * \param [in] action : 访问回调
         * \param [in,out] args : 传给回调的左值
         * \note 子节点仍按存储顺序正向递归，全部返回后再访问自身，不是逆兄弟序。
         *       过滤条件是 getGameObject()->isActive()，GameObject 为空时会解引用。
         */
        template <typename VisitAction, typename ...Args>
        void reverseVisitActive(const VisitAction &action, Args &...args)
        {
            int32_t depth = 0;
            dfs_visit(depth, false,
                [](TransformNode *node) { return node->getGameObject()->isActive(); },
                action, args...);
        }

        /**
         * \brief 后序 DFS 整棵子树，不过滤激活状态
         * \tparam [in] VisitAction : 可调用对象，以 (int32_t depth, TransformNode *, Args...) 调用
         * \tparam [in] Args : 以左值引用传给 dfs_visit 的额外参数类型
         * \param [in] action : 访问回调
         * \param [in,out] args : 传给回调的左值
         * \note 子节点按存储顺序正向递归，全部返回后再访问自身。查询回调为空
         */
        template <typename VisitAction, typename ...Args>
        void reverseVisitAll(const VisitAction &action, Args &...args)
        {
            int32_t depth = 0;
            dfs_visit(depth, false, nullptr, action, args...);
        }

        /**
         * \brief 返回 TreeNode 的键，即本组件 UUID
         * \return getUUID() 的常量引用
         */
        const UUID &getKey() const override { return getUUID(); }
        
        /**
         * \brief 把尚无父节点的子节点追加进 TreeNode，并记下其 UUID
         * \param [in] node : 待添加节点
         * \return node 为空、已有父节点或 UUID 已在子节点表中时返回 false；挂接成功返回 true
         * \remarks 成功时基类先写入父指针，回调再把 UUID 追加进 mChildrenUUID 并 onAttachParent。
         *          随后若 GameObject 非空则 syncHierarchyActiveState。
         */
        bool addChild(TransformNode *node) override;

        /**
         * \brief 从子节点表摘除 node，成功后同步其激活状态
         * \param [in] node : 待摘除节点
         * \return node 为空或不在子节点表中返回 false；摘除成功返回 true
         * \remarks 成功时先 onDetachParent 并从 mChildrenUUID 移除该 UUID，基类再把父指针置空。
         *          返回后若 GameObject 非空则 syncHierarchyActiveState。
         */
        bool removeChild(TransformNode *node) override;

        /**
         * \brief 按 UUID 从子节点表取出节点并返回
         * \param [in] nodeID : 子节点 UUID，同时是 TreeNode 的键
         * \return 找到返回该子节点的智能指针；未找到返回 nullptr
         * \remarks 成功时先对被移除的子节点调用 onDetachParent 并从 mChildrenUUID 移除该 UUID，
         *          随后基类再把子节点的父指针置空。
         *          返回值非空且其 GameObject 非空时调用 syncHierarchyActiveState。
         */
        TransformNodePtr removeChild(const UUID &nodeID) override;

        /**
         * \brief 逆序摘掉全部子节点，清空 mChildrenUUID，再同步各子节点的激活状态
         * \remarks 每个子节点先 onDetachParent，基类再将其父指针置空。不 delete 子节点。
         *          GameObject 为空的子节点跳过 syncHierarchyActiveState。
         */
        void removeAllChildren() override;

#if defined(T3D_EDITOR)
        /// 按指定下标插入未挂载的子节点（index 范围 [0, getChildrenCount()]），同步 mChildrenUUID
        TResult insertChildAt(TransformNode *node, size_t index);

        /// 同父重排直接子节点到目标下标（不拆挂无关兄弟，同步移动 mChildrenUUID）
        TResult reorderChild(TransformNode *node, size_t targetIndex);

        /// 跨父移动或重排节点，并在失败时完整恢复旧父级、旧下标和局部 TRS
        static TResult reparentChild(TransformNode *node, TransformNode *newParent, size_t targetIndex,
            const Vector3 *newLocalPos = nullptr, const Quaternion *newLocalRot = nullptr,
            const Vector3 *newLocalScale = nullptr);

        /// 受控恢复子节点层级（使用已解析子实例，校验派生类型、无环、不重复并同步 mChildrenUUID）
        TResult setupHierarchyChecked(const TArray<TransformNode*> &children);

        /// 判断本节点是否为 target 的祖先（含自身）
        bool isAncestorOf(const TransformNode *target) const;

        /// 查找直接子节点的下标，不存在返回 -1
        int32_t indexOfChild(const TransformNode *node) const;

        /// 只读访问序列化的子节点 Transform UUID 列表
        const TList<UUID> &getChildrenUUIDList() const { return mChildrenUUID; }
#endif

        /**
         * \brief 父节点非空时调用父节点的 removeChild(this)；否则什么也不做
         */
        void removeFromParent()
        {
            if (getParent() != nullptr)
            {
                getParent()->removeChild(this);
            }
        }

        /// 保存用户指针，不取得所有权；data 可为 nullptr
        void setUserData(void *data) { mUserData = data; }

        /// 返回 setUserData 保存的指针；未设置时为 nullptr
        void *getUserData() const { return mUserData; }
        
        /**
         * \brief 前序遍历子树，拼出按深度缩进的层次文本
         * \param [in] outputLog : 为 true 时用 T3D_LOG_DEBUG 输出整段文本，默认 true
         * \param [in] verbose : 为 true 时在名称后追加组件类型名；类型名等于 "Bone" 时再追加 [BONE]
         * \return 层次字符串。GameObject 为空的节点写成 [NULL_GAMEOBJECT]
         */
        virtual String printHierarchy(bool outputLog = true, bool verbose = false);
        
    protected:
        /// 默认构造，成员取类内初始值
        TransformNode() = default;

        /**
         * \brief 以指定 UUID 交给 Component 构造，函数体无其它初始化
         * \param [in] uuid : 组件唯一标识
         */
        TransformNode(const UUID &uuid);

        /**
         * \brief 只检查 src 非空；不复制字段，也不克隆子节点
         * \param [in] src : 源组件。非空时 static_cast 为 TransformNode，但不读取其成员
         * \return src 为空时记录日志并返回 T3D_ERR_INVALID_POINTER；否则返回 T3D_OK
         * \remarks 子树由 GameObject::clone() 按 child_begin 递归克隆并 addChild，这里不调用 addChild
         */
        TResult cloneProperties(const Component * const src) override;

        /**
         * \brief 挂上父节点后的钩子，函数体为空
         * \param [in] parent : 新父节点，本实现不读取
         */
        virtual void onAttachParent(TransformNode *parent);

        /**
         * \brief 离开父节点后的钩子，函数体为空
         * \param [in] parent : 原父节点，本实现不读取
         */
        virtual void onDetachParent(TransformNode *parent);

        /**
         * \brief 抑制激活同步后，有父节点则 removeChild(this)，再 removeAllChildren，最后 Component::onDestroy
         */
        void onDestroy() override;
        
    private:
        /// 序列化用的子节点 UUID 列表
        using ChildrenUUID = TList<UUID>;

        /// 返回序列化用的子节点 UUID 列表
        TPROPERTY(RTTRFuncName="Children", RTTRFuncType="getter")
        const ChildrenUUID &getChildrenUUID() const { return mChildrenUUID; }

        /**
         * \brief 替换序列化用的子节点 UUID 列表
         * \param [in] childrenUUID : 新的 UUID 列表
         * \note 只赋值给 mChildrenUUID，不调用 setupHierarchy，也不改 TreeNode 的子节点表
         */
        TPROPERTY(RTTRFuncName="Children", RTTRFuncType="setter")
        void setChildrenUUID(const ChildrenUUID &childrenUUID) { mChildrenUUID = childrenUUID; }

        /**
         * \brief 抑制激活同步，按 mChildrenUUID 从 msComponents 查找并用 TreeNode::addChild 挂接
         * \note 调试断言 UUID 不是 INVALID，且组件运行时类型不是 TransformNode 本身。
         *       映射中没有的项跳过。走的是基类 addChild，因此不会再次写入 mChildrenUUID，
         *       也不在此处 syncHierarchyActiveState。addChild 失败时忽略返回值。
         */
        void setupHierarchy();

        /// 用户自定义数据指针（不持有所有权）
        void *mUserData {nullptr};

        /// 序列化的子节点 UUID 列表
        ChildrenUUID    mChildrenUUID {};
    };
}

#endif


#endif  /*__T3D_TRANSFORM_NODE_H__*/
