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

#pragma once


#include "UIDockingWindow.h"


namespace Tiny3D
{
    NS_BEGIN(Editor)

    class UIHierarchyToolBar : public ImChildView
    {
    public:

    protected:
        TResult onCreate() override;
        
        void update(const ImVec2 &size) override;
        void update() override;

        void updateChildren();
    };

    class UIHierarchyView
        : public ImChildView
        , public EventHandler
    {
    public:
        void setScene(Scene *scene)
        {
            mScene = scene;
        }

        /// 拆掉整棵 UI 树并解开与 TransformNode 的双向绑定
        void clearTree();

        /// 按 GameObject UUID 记下当前展开 / 选中，树为空时保留已有快照
        void captureViewState();

        /// 清空后按当前场景重建 Hierarchy，并还原展开 / 选中
        void refresh();

        /// 重新计算整棵树的 prefab 实例标识
        void refreshPrefabDecoration();
        
    protected:
        TResult onCreate() override;

        void onDestroy() override;
        
        bool onGUIBegin(const ImVec2 &size) override;
        bool onGUIBegin() override;
        void onGUI() override;
        void onGUIEnd() override;

        TResult populateGameObjectTree();

        void captureViewStateRecursive(ImWidget *widget);
        void restoreViewState();
        void restoreViewStateRecursive(ImWidget *widget);

        GameObject *gameObjectFromTreeNode(ImTreeNode *uiNode) const;

        void treeNodeClicked(ImTreeNode *node);
        void treeNodeRClicked(ImTreeNode *node);
        void onTreeNodeDestroy(ImTreeNode *node);

        /// 同步切断子树内 ImTreeNode 与 TransformNode 的双向 userData 绑定并清理选中态
        void detachSubTree(ImWidget *widget);

        /// 广播选中的 game object，node 为空或为场景根时广播取消选中
        void postSelectionChanged(ImTreeNode *node);

        /// 响应处理场景数据被改动通知
        bool onModifedScene(EventParam *param, TINSTANCE sender);

        /// 响应处理 prefab 实例关系变化通知
        bool onPrefabInstanceChanged(EventParam *param, TINSTANCE sender);

        /// 属于 prefab 实例的节点用 prefab 文本色显示，否则恢复默认色
        void updatePrefabDecoration(TransformNode *node, ImTreeNode *uiNode);

        /// 解析顶级创建命令（Create Empty / 3D Object）的目标父节点：
        /// 未选中或选中场景根时返回场景根；选中普通物体时返回其同级父节点
        TransformNode *resolveCreateParentNode() const;

        /// 查询创建空 game object 是否可执行
        bool canCreateEmptyGameObject() const;
        /// 执行创建空 game object
        void executeCreateEmptyGameObject();

        /// 查询创建 3D 基础几何体是否可执行
        bool canCreatePrimitive() const;
        void createPrimitiveObject(const String &name, const char *meshName, const char *subMeshName);
        void executeCreateCube();
        void executeCreateSphere();
        void executeCreateCapsule();
        void executeCreateCylinder();
        void executeCreateQuad();
        void executeCreatePlane();

        /// 查询删除选中 game object 是否可执行
        bool canDeleteSelection() const;
        /// 执行删除选中 game object
        void executeDeleteSelection();

        /// 查询重命名选中 game object 是否可执行（ED-09 落地前保持禁用）
        bool canRenameSelection() const;
        /// 执行重命名选中 game object（ED-09 落地前为空操作）
        void executeRenameSelection();

        TResult createTreeNode(TransformNode *node, const ImTreeNode::CallbackData &callbacks, const ImTreeNodeDestroyCallback &onDestroy);

        TResult attachPrimitiveGeometry(GameObject *go, const char *meshName, const char *subMeshName);

        /// 按 mesh 里的包围体种子创建 Bound 组件，种子缺失时回退到遍历顶点计算 AABB
        TResult createBound(GameObject *go, Geometry *geometry, Mesh *mesh, SubMesh *submesh);
        /// 回退路径：遍历 submesh 索引引用到的顶点位置，实时计算 AABB
        TResult buildAabbFromMeshData(Mesh *mesh, SubMesh *submesh, AabbBound *bound);
        
    protected:
        Scene *mScene {nullptr};
        ImTreeWidget *mTreeWidget {nullptr};
        ImTreeNode *mRoot {nullptr};

        using ExpandStateMap = TUnorderedMap<UUID, bool, UUIDHash, UUIDEqual>;
        ExpandStateMap mSavedExpandState {};
        UUID mSavedSelectionUUID {UUID::INVALID};
        uint64_t mUndoPostListenerID {0};
    };

    class UIHierarchyWindow : public UIDockingWindow, public EventHandler
    {
    public:
        UIHierarchyWindow() = default;
        ~UIHierarchyWindow() override = default;

    protected:
        TResult onCreate() override;

        void onDestroy() override;

        bool onOpenScene(EventParam *param, TINSTANCE sender);

    protected:
        UIHierarchyView *mHierarchyView {nullptr};
    };

    NS_END
}
