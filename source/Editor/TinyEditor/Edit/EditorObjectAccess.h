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

#include <Tiny3D.h>

namespace Tiny3D
{
    namespace Editor
    {
        /**
         * \brief 编辑器侧无状态对象访问适配器（TinyEditor 内部）
         * \remarks 单向调用 T3DCoreEditor 公开接口，将稳定的 Scene / GameObject UUID / Component UUID
         *          和恢复规格转换为受控引擎调用；不持有历史栈、不调度帧末任务、不需要 Core 友元权限。
         */
        class EditorObjectAccess final
        {
        public:
            /// 在指定业务 Scene 内解析宿主 GameObject（禁止回退全局或其它场景）
            static TResult resolveGameObject(Scene &scene, const UUID &ownerId, GameObject *&out);
            static TResult resolveGameObject(Scene *scene, const UUID &ownerId, GameObject *&out);

            /// 判断给定 UUID 是否为目标 Scene 的根节点
            static bool isSceneRoot(Scene &scene, const UUID &ownerId);

            /// 只读读取节点在父级 TransformNode 中的父 UUID 与子节点序号
            static TResult readParentAndSiblingIndex(Scene &scene, const UUID &ownerId,
                UUID &outParentId, size_t &outChildIndex);

            /// 在指定业务 Scene 内按 (ownerId, componentId) 精确解析组件实例并可选校验期望类型
            static TResult resolveComponent(Scene &scene, const UUID &ownerId, const UUID &componentId,
                Component *&out, const RTTRType *expectedType = nullptr);

            /// 只读读取宿主上按显示顺序排列的组件布局与更新槽位置
            static TResult readComponentLayout(Scene &scene, const UUID &ownerId,
                TArray<GameObject::ComponentLayoutEntry> &out);

            /// 可撤回摘除单个组件（返回 Core 局部句柄，由调用方在当前安全点内复挂或最终确认）
            static TResult detachComponent(Scene &scene, const UUID &ownerId, const UUID &componentId,
                GameObject::RemovalHandle &out, const RTTRType *expectedType = nullptr);

            /// 将已摘除组件复挂回原宿主
            static TResult restoreDetachedComponent(Scene &scene, const UUID &ownerId,
                GameObject::RemovalHandle &handle);

            /// 最终确认组件删除并进入延迟销毁队列
            static TResult finalizeComponentRemoval(Scene &scene, const UUID &ownerId,
                GameObject::RemovalHandle &handle);

            /// 在已持有宿主对象引用时最终确认组件删除（供同事务内宿主后续已离图摘除时使用）
            static TResult finalizeComponentRemovalOnNode(GameObject &owner,
                GameObject::RemovalHandle &handle);

            /// 单步精确删除组件（仅用于不再需要补偿的单步路径）
            static TResult removeComponentByUUID(Scene &scene, const UUID &ownerId, const UUID &componentId,
                const RTTRType *expectedType = nullptr);

            /// 指定原 UUID 和布局位置，在目标宿主上延迟构造并挂载组件
            static TResult createAndAttachComponent(Scene &scene, const UUID &ownerId,
                const RTTRType &type, const UUID &componentId,
                const GameObject::ComponentAttachSpec *spec,
                ComponentPtr &out, bool deferLifecycle = true);

            /// 在尚未注册到场景的离图节点上延迟创建并挂载组件
            static TResult createAndAttachComponentOnNode(GameObject &owner,
                const RTTRType &type, const UUID &componentId,
                const GameObject::ComponentAttachSpec *spec,
                ComponentPtr &out, bool deferLifecycle = true);

            /// 完成单宿主组件挂载（进入注册表、提交待启动/更新槽、可选返回相机重绑标记）
            static TResult finishComponentAttachment(Scene &scene, GameObject &owner,
                bool *outNeedsCameraRebind = nullptr);

            /// 放弃尚未提交的延迟挂载组件（补偿回滚用）
            static TResult discardComponentAttachment(GameObject &owner, Component *comp);

            /// 放弃宿主上全部尚未提交的延迟挂载组件
            static TResult discardAllDetachedAttachments(GameObject &owner);

            /// 在指定 Scene 语境下创建尚未挂入场景的离图 GameObject 节点
            static TResult createDetachedNode(Scene &scene, const String &name,
                const UUID &nodeId, GameObjectPtr &out);

            /// 批量完成一组新建节点的场景注册与生命周期挂载
            static TResult finishNodeAttachments(Scene &scene,
                const TArray<GameObject *> &nodes,
                bool *outNeedsCameraRebind = nullptr);

            /// 批量放弃一组未提交的新建节点（补偿回滚用）
            static TResult discardNodeAttachments(Scene &scene,
                const TArray<GameObject *> &nodes);

            /// 严格校验并按顺序挂接父子 TransformNode
            static TResult setupHierarchyChecked(TransformNode &parent,
                const TArray<TransformNode *> &children);

            /// 按精确索引将子 TransformNode 插入父节点
            static TResult insertChildAt(TransformNode &parent, TransformNode *child, size_t index);

            /// 可撤回摘除子树
            static TResult detachSubtree(Scene &scene, const UUID &rootId,
                Scene::SubtreeRemovalHandle &out);

            /// 复挂暂摘子树
            static TResult restoreDetachedSubtree(Scene &scene, Scene::SubtreeRemovalHandle &handle);

            /// 确认删除暂摘子树
            static TResult finalizeSubtreeRemoval(Scene &scene, Scene::SubtreeRemovalHandle &handle);

            /// 在指定场景内跨父移动或重排节点
            static TResult reparentNode(Scene &scene, const UUID &nodeOwnerId,
                const UUID &newParentOwnerId, size_t targetIndex,
                const Vector3 *newLocalPos = nullptr, const Quaternion *newLocalRot = nullptr,
                const Vector3 *newLocalScale = nullptr);

            /// 通过 Core 受控接口变更 Camera 渲染顺序（失败保持原状）
            static TResult trySetCameraOrder(Camera &camera, uint32_t newOrder);

            /// 在写完序列化属性后，为需要外部资源或映射同步的组件准备运行时状态（失败不留半成品）
            static TResult prepareComponentResources(Component *comp, Archive *archive = nullptr);

            /// 查询指定 UUID 集合是否存在仍处于延迟销毁队列中的对象或组件
            static bool isGameObjectWaitingDestroy(Scene &scene, const UUID &id);
            static bool isComponentWaitingDestroy(const UUID &id);
        };
    }
}
