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

#ifndef __T3D_SKELETON_MANAGER_H__
#define __T3D_SKELETON_MANAGER_H__


#include "Resource/T3DResourceManager.h"
#include "T3DTypedef.h"


namespace Tiny3D
{
    /**
     * \brief 骨架资源管理器，经 ResourceManager 的缓存创建、加载并保存 Skeleton
     */
    class T3D_ENGINE_API SkeletonManager
        : public Singleton<SkeletonManager>
        , public ResourceManager
    {
    public:
        /**
         * \brief 创建 SkeletonManager，并由 Singleton 构造登记为当前实例
         * \return 新建的 SkeletonManager 智能指针
         * \note 构造时把 this 登记为 Singleton 实例；调试构建下若已有实例则 assert
         */
        static SkeletonManagerPtr create();

        /**
         * \brief 创建绑定根骨骼的 Skeleton 并纳入资源缓存
         * \param [in] name : 资源名称；LUT 中已有同名项时直接返回缓存，不使用 rootBoneGameObject 与 uuid
         * \param [in] rootBoneGameObject : 仅新建时写入的根骨骼，可为 nullptr。非空时由 GameObjectPtr 构造 acquire
         * \param [in] uuid : 默认 UUID::INVALID。仅 T3D_EDITOR 且实际新建时传入；非 INVALID 才覆盖生成的 UUID。非编辑器构建忽略该参数
         * \return 新建或缓存中的 Skeleton；入缓存或 onCreate 失败时返回 nullptr
         */
        SkeletonPtr createSkeleton(const String &name, GameObject *rootBoneGameObject, const UUID &uuid = UUID::INVALID);

        /**
         * \brief 按文件名加载 Skeleton
         * \param [in] archive : 来源档案；基类 load 不判空
         * \param [in] filename : LUT 查找键，并传给读档
         * \return 文件名命中缓存或加载成功时返回 Skeleton；读档、入缓存或 onLoad 失败时返回 nullptr
         * \remarks 文件名未命中、但反序列化得到的 UUID 已在缓存中时，对刚读出的对象调用 onUnload（Skeleton 会拆除其根骨骼）并返回已有实例，同时补上该文件名映射
         */
        SkeletonPtr loadSkeleton(Archive *archive, const String &filename);

        /**
         * \brief 按 UUID 加载 Skeleton
         * \param [in] archive : 来源档案；基类 load 不判空
         * \param [in] uuid : 缓存查找键，并传给读档
         * \return UUID 命中缓存或加载成功时返回 Skeleton；读档、入缓存或 onLoad 失败时返回 nullptr
         */
        SkeletonPtr loadSkeleton(Archive *archive, const UUID &uuid);

        /**
         * \brief 按文件名把 Skeleton 写入 Archive
         * \param [in] archive : 目标档案；为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \param [in] filename : 保存文件名；为空时返回 T3D_ERR_INVALID_PARAM
         * \param [in] skeleton : 待保存对象；为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \return 调用成功返回 T3D_OK；参数非法返回 T3D_ERR_INVALID_PARAM；写档或序列化失败时返回对应错误码
         * \remarks 成功后基类把 filename 写回资源，删除以资源名为键的 LUT 项，再以文件名插入 LUT。生命周期回调开启时（默认开启），写出前会调用 Skeleton::onPreSave
         */
        TResult saveSkeleton(Archive *archive, const String &filename, Skeleton *skeleton);

        /**
         * \brief 按资源自身 UUID 把 Skeleton 写入 Archive
         * \param [in] archive : 目标档案；为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \param [in] skeleton : 待保存对象；为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \return 调用成功返回 T3D_OK；参数非法返回 T3D_ERR_INVALID_PARAM；写档或序列化失败时返回对应错误码
         * \remarks 生命周期回调开启时（默认开启），写出前会调用 Skeleton::onPreSave。本路径不改资源文件名，也不调整 LUT
         */
        TResult saveSkeleton(Archive *archive, Skeleton *skeleton);

    protected:
        /**
         * \brief 用根骨骼构造 Skeleton；T3D_EDITOR 且 argc 为 2 时再套用创建 UUID
         * \param [in] name : 资源名称
         * \param [in] argc : 调试构建下断言必须为 1 或 2
         * \param [in] args : 第 1 个为 GameObject*，可为 nullptr，交给 Skeleton::create。仅 T3D_EDITOR 且 argc 为 2 时再取 const UUID*：指针非空且值不是 UUID::INVALID 才覆盖 UUID
         * \return Skeleton::create 得到的智能指针
         */
        ResourcePtr newResource(const String &name, int32_t argc, va_list args) override;

        /**
         * \brief 从数据流反序列化 Skeleton；name 不参与查找或赋值
         * \param [in] name : 未使用
         * \param [in,out] stream : 输入数据流
         * \return 反序列化成功且类型匹配时返回 Skeleton 智能指针；失败或类型不匹配时返回 nullptr
         * \remarks 生命周期回调开启时（默认开启），反序列化末尾会调用 Skeleton::onPostLoad
         */
        ResourcePtr loadResource(const String &name, DataStream &stream) override;

        /**
         * \brief 从数据流反序列化 Skeleton
         * \param [in,out] stream : 输入数据流
         * \return 反序列化成功且类型匹配时返回 Skeleton 智能指针；失败或类型不匹配时返回 nullptr
         * \remarks 生命周期回调开启时（默认开启），反序列化末尾会调用 Skeleton::onPostLoad
         */
        ResourcePtr loadResource(DataStream &stream) override;

        /**
         * \brief 调试构建下断言 res 为 kSkeleton，再 static_cast 后序列化到 stream
         * \param [in,out] stream : 输出数据流
         * \param [in] res : 待保存对象；会读取 getType()，不可为 nullptr
         * \return SerializerManager::serialize 的结果
         * \note 当前序列化器为空时 serialize 仍返回 T3D_OK，且不会写出数据
         */
        TResult saveResource(DataStream &stream, Resource *res) override;
    };

    #define T3D_SKELETON_MGR    (SkeletonManager::getInstance())

    T3D_EXTERN_SINGLETON(SkeletonManager)
}


#endif    /*__T3D_SKELETON_MANAGER_H__*/
