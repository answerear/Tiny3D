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

#ifndef __T3D_ANIMATION_MANAGER_H__
#define __T3D_ANIMATION_MANAGER_H__


#include "Resource/T3DResourceManager.h"


namespace Tiny3D
{
    /**
     * \brief 骨骼动画资源管理器，经 ResourceManager 的缓存创建、加载并保存 SkeletalAnimation
     */
    class T3D_ENGINE_API AnimationManager
        : public Singleton<AnimationManager>
        , public ResourceManager
    {
    public:
        /**
         * \brief 创建 AnimationManager，并由 Singleton 构造登记为当前实例
         * \return 新建的 AnimationManager 智能指针
         * \note 构造时把 this 登记为 Singleton 实例；调试构建下若已有实例则 assert
         */
        static AnimationManagerPtr create();

        /**
         * \brief 创建带片段数据的 SkeletalAnimation 并纳入资源缓存
         * \param [in] name : 资源名称；LUT 中已有同名项时直接返回缓存，不使用 clips 与 uuid
         * \param [in] clips : 仅新建时写入的动画片段
         * \param [in] uuid : 默认 UUID::INVALID。仅 T3D_EDITOR 且实际新建时传入；非 INVALID 才覆盖生成的 UUID。非编辑器构建忽略该参数
         * \return 新建或缓存中的 SkeletalAnimation；入缓存或 onCreate 失败时返回 nullptr
         */
        SkeletalAnimationPtr createSkeletalAnimation(const String &name, const AnimationClips &clips, const UUID &uuid = UUID::INVALID);

        /**
         * \brief 按文件名加载 SkeletalAnimation
         * \param [in] archive : 来源档案；基类 load 不判空
         * \param [in] filename : LUT 查找键，并传给读档
         * \return 文件名命中缓存或加载成功时返回 SkeletalAnimation；读档、入缓存或 onLoad 失败时返回 nullptr
         * \remarks 文件名未命中、但反序列化得到的 UUID 已在缓存中时，卸载刚读出的对象并返回已有实例，同时补上该文件名映射
         */
        SkeletalAnimationPtr loadSkeletalAnimation(Archive *archive, const String &filename);

        /**
         * \brief 按 UUID 加载 SkeletalAnimation
         * \param [in] archive : 来源档案；基类 load 不判空
         * \param [in] uuid : 缓存查找键，并传给读档
         * \return UUID 命中缓存或加载成功时返回 SkeletalAnimation；读档、入缓存或 onLoad 失败时返回 nullptr
         */
        SkeletalAnimationPtr loadSkeletalAnimation(Archive *archive, const UUID &uuid);

        /**
         * \brief 按文件名把 SkeletalAnimation 写入 Archive
         * \param [in] archive : 目标档案；为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \param [in] filename : 保存文件名；为空时返回 T3D_ERR_INVALID_PARAM
         * \param [in] skeletalAni : 待保存对象；为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \return 调用成功返回 T3D_OK；参数非法返回 T3D_ERR_INVALID_PARAM；写档或序列化失败时返回对应错误码
         * \remarks 成功后基类把 filename 写回资源，删除以资源名为键的 LUT 项，再以文件名插入 LUT
         */
        TResult saveSkeletalAnimation(Archive *archive, const String &filename, SkeletalAnimation *skeletalAni);

        /**
         * \brief 按资源自身 UUID 把 SkeletalAnimation 写入 Archive
         * \param [in] archive : 目标档案；为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \param [in] skeletalAni : 待保存对象；为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \return 调用成功返回 T3D_OK；参数非法返回 T3D_ERR_INVALID_PARAM；写档或序列化失败时返回对应错误码
         */
        TResult saveSkeletalAnimation(Archive *archive, SkeletalAnimation *skeletalAni);

    protected:
        /**
         * \brief 用 AnimationClips 构造 SkeletalAnimation；T3D_EDITOR 且 argc 为 2 时再套用创建 UUID
         * \param [in] name : 资源名称
         * \param [in] argc : 调试构建下断言必须为 1 或 2
         * \param [in] args : 第 1 个为 AnimationClips*，随即解引用，调用方须保证非空。仅 T3D_EDITOR 且 argc 为 2 时再取 const UUID*：指针非空且值不是 UUID::INVALID 才覆盖 UUID
         * \return SkeletalAnimation::create 得到的智能指针
         */
        ResourcePtr newResource(const String &name, int32_t argc, va_list args) override;

        /**
         * \brief 从数据流反序列化 SkeletalAnimation；name 不参与查找或赋值
         * \param [in] name : 未使用
         * \param [in,out] stream : 输入数据流
         * \return 反序列化成功且类型匹配时返回 SkeletalAnimation 智能指针；失败或类型不匹配时返回 nullptr
         */
        ResourcePtr loadResource(const String &name, DataStream &stream) override;

        /**
         * \brief 从数据流反序列化 SkeletalAnimation
         * \param [in,out] stream : 输入数据流
         * \return 反序列化成功且类型匹配时返回 SkeletalAnimation 智能指针；失败或类型不匹配时返回 nullptr
         */
        ResourcePtr loadResource(DataStream &stream) override;

        /**
         * \brief 调试构建下断言 res 为 kSkeletalAnimation，再 static_cast 后序列化到 stream
         * \param [in,out] stream : 输出数据流
         * \param [in] res : 待保存对象；会读取 getType()，不可为 nullptr
         * \return SerializerManager::serialize 的结果
         * \note 当前序列化器为空时 serialize 仍返回 T3D_OK，且不会写出数据
         */
        TResult saveResource(DataStream &stream, Resource *res) override;
    };

    #define T3D_ANIMATION_MGR    (AnimationManager::getInstance())

    T3D_EXTERN_SINGLETON(AnimationManager)
}


#endif    /*__T3D_ANIMATION_MANAGER_H__*/
