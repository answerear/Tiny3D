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

#ifndef __T3D_SKELETON_H__
#define __T3D_SKELETON_H__


#include "Resource/T3DResource.h"
#include "Kernel/T3DGameObject.h"
#include "T3DTypedef.h"


namespace Tiny3D
{
    /**
     * \brief 骨架资源：运行时持有根骨骼，序列化使用子树扁平表和根 UUID
     */
    TCLASS()
    class T3D_ENGINE_API Skeleton : public Resource
    {
        TRTTI_ENABLE(Resource)
        TRTTI_FRIEND
        
    public:
        /**
         * \brief 按名称创建骨架，根骨骼保持默认空
         * \param [in] name : 资源名称，传给 Resource 构造
         * \return 新建的 Skeleton 智能指针
         */
        static SkeletonPtr create(const String &name);

        /**
         * \brief 按名称创建骨架，并保存根骨骼智能指针
         * \param [in] name : 资源名称，传给 Resource 构造
         * \param [in] rootBoneGameObject : 根骨骼，可为 nullptr，存入 mRootBoneGameObject
         * \return 新建的 Skeleton 智能指针
         */
        static SkeletonPtr create(const String &name, GameObjectPtr rootBoneGameObject);

        /// 析构函数体为空
        ~Skeleton() override;

        /**
         * \brief 返回本资源的类型标识
         * \return Type::kSkeleton
         */
        Type getType() const override;

        /**
         * \brief 返回运行时根骨骼
         * \return mRootBoneGameObject 的裸指针；未设置时为 nullptr
         */
        GameObject *getRootBoneGameObject() const
        {
            return mRootBoneGameObject;
        }

    protected:
        /**
         * \brief 默认构造：名称为空，状态为 kUnloaded，UUID 由基类生成，根骨骼为空
         */
        Skeleton() = default;
        
        /**
         * \brief 以名称构造；状态为 kUnloaded，UUID 由基类生成，根骨骼为空
         * \param [in] name : 资源名称
         */
        Skeleton(const String &name);

        /**
         * \brief 以名称构造，并把根骨骼存入 mRootBoneGameObject
         * \param [in] name : 资源名称
         * \param [in] rootBoneGameObject : 根骨骼，可为 nullptr
         */
        Skeleton(const String &name, GameObjectPtr rootBoneGameObject);
        
        /**
         * \brief 按当前名称新建 Skeleton，再把本对象交给 cloneProperties
         * \return 新 Skeleton 智能指针
         */
        ResourcePtr clone() const override;

        /**
         * \brief 复制基类资源字段，以及根骨骼、扁平表和根 UUID
         * \param [in] src : 源资源，static_cast 为 Skeleton 后读取成员；本函数不判空、不校验类型
         * \remarks Resource::cloneProperties 会重新生成 UUID，并复制名称、文件名、状态和完成回调。根骨骼与扁平表按智能指针拷贝，与源共享同一批 GameObject，不深拷贝子树
         */
        void cloneProperties(const Resource * const src) override;

        /**
         * \brief 调用 Resource::onCreate，把状态设为 kLoaded
         * \return 基类结果；当前实现返回 T3D_OK
         */
        TResult onCreate() override;
        
        /**
         * \brief 调用 Resource::onLoad，失败则直接返回
         * \param [in] archive : 传给基类 onLoad
         * \return 基类 onLoad 的结果；当前基类把状态设为 kLoaded 并返回 T3D_OK
         */
        TResult onLoad(Archive *archive) override;
        
        /**
         * \brief 卸载骨架数据：基类成功后清空扁平表并拆除根骨骼
         * \return 基类 onUnload 失败时返回其错误码，且不清理骨骼；成功时返回 T3D_OK
         * \note 成功路径会清空 mBoneGameObjects，调用 GameObject::destroy(mRootBoneGameObject)，再把根置为 nullptr。destroy 未判空；根没有 TransformNode 时 destroy 不做拆除
         */
        TResult onUnload() override;

        /**
         * \brief 保存前把根骨骼子树写入 mBoneGameObjects，并记录根 UUID
         * \remarks mRootBoneGameObject 为 nullptr 时只打警告并返回，不改动已有扁平表和根 UUID
         * \note 根非空时先清空扁平表，再调用 GameObject::collectHierarchy。有 TransformNode 时收集整棵子树，否则只收录根自身
         */
        void onPreSave() override;

        /**
         * \brief 加载后重建骨骼层级，并按 mRootBoneUUID 找回根节点
         * \remarks 遍历 mBoneGameObjects，对每个 GameObject 调用 setupHierarchy。UUID 能找到时赋给 mRootBoneGameObject，并调用其 getTransformNode()->printHierarchy()（默认把层级打到调试日志）；找不到时打错误日志并把根置为 nullptr
         * \note GameObject 未重写 onPostLoad，setupHierarchy 不会在反序列化末尾自动执行。setupHierarchy 取 TransformNode 后调试构建会 assert 非空，随即解引用。本函数也不判断 getTransformNode() 是否为空
         */
        void onPostLoad() override;
        
    private:
        /**
         * \brief 替换运行时根骨骼
         * \param [in] rootBoneGameObject : 新的根，可为 nullptr
         */
        void setRootBoneGameObject(GameObjectPtr rootBoneGameObject)
        {
            mRootBoneGameObject = rootBoneGameObject;
        }

        /// 返回 mBoneGameObjects 的常量引用
        TPROPERTY(RTTRFuncName="BoneGameObjects", RTTRFuncType="getter")
        const GameObjects &getBoneGameObjects() const { return mBoneGameObjects; }

        /// 用 boneGameObjects 整体替换 mBoneGameObjects
        TPROPERTY(RTTRFuncName="BoneGameObjects", RTTRFuncType="setter")
        void setBoneGameObjects(const GameObjects &boneGameObjects) { mBoneGameObjects = boneGameObjects; }

        /// 返回 mRootBoneUUID 的常量引用
        TPROPERTY(RTTRFuncName="RootBoneUUID", RTTRFuncType="getter")
        const UUID &getRootBoneUUID() const { return mRootBoneUUID; }

        /// 用 uuid 替换 mRootBoneUUID
        TPROPERTY(RTTRFuncName="RootBoneUUID", RTTRFuncType="setter")
        void setRootBoneUUID(const UUID &uuid) { mRootBoneUUID = uuid; }
        
    protected:
        /// 运行时根骨骼；无对应 TPROPERTY，由 onPostLoad 按根 UUID 恢复
        GameObjectPtr mRootBoneGameObject;
        /// 骨骼子树扁平表，键为 GameObject 的 UUID，经 BoneGameObjects 属性读写
        GameObjects mBoneGameObjects {};
        /// 根骨骼 UUID，经 RootBoneUUID 属性读写
        UUID mRootBoneUUID {};
    };
}


#endif    /*__T3D_SKELETON_H__*/
