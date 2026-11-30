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


#ifndef __T3D_ASSET_MANAGER_H__
#define __T3D_ASSET_MANAGER_H__


#include "T3DTypedef.h"


namespace Tiny3D
{
    /**
     * \brief 资源加载门面，持有一条 CompositeArchive 搜索链，并把加载转给各类 ResourceManager
     * \remarks load 系列（除 loadDylib）以及 savePrefab、mount、init 会在档案尚未创建时调用 ensureArchive。createPrefab 与 loadDylib 不使用这条搜索链
     */
    class T3D_ENGINE_API AssetManager
        : public Object
        , public Singleton<AssetManager>
    {
    public:
        /**
         * \brief 决定首次创建组合档案时的访问模式
         */
        enum class Mode : uint32_t
        {
            /// 运行时：首次创建组合档案时使用 Archive::AccessMode::kReadOnly
            kRuntime = 0,
            /// 编辑器：首次创建组合档案时使用 Archive::AccessMode::kReadTruncate
            kEditor
        };

        /**
         * \brief 构造 AssetManager 并登记为 Singleton 实例
         * \return 新建对象的智能指针
         * \remarks Singleton 构造函数断言当前尚无实例
         */
        static AssetManagerPtr create();

        /**
         * \brief 析构并卸下组合档案上的全部挂载
         * \remarks 组合档案已创建时调用其 unmountAll 并释放指针。不卸载各 ResourceManager 中的资源
         */
        ~AssetManager() override;

        /**
         * \brief 记录运行模式，并在组合档案尚未创建时按该模式创建
         * \param [in] mode : 写入 mMode，并参与首次 ensureArchive 的访问模式选择
         * \remarks 档案已经存在时只更新 mMode，不重建档案，访问模式保持创建时的值。本函数不挂载具体档案
         */
        void init(Mode mode);

        /// 返回当前运行模式
        Mode getMode() const { return mMode; }

        /**
         * \brief 确保组合档案已创建后，按优先级挂载档案
         * \param [in] archive : 要挂载的档案；为 nullptr 时组合档案记错误日志并返回
         * \param [in] priority : 搜索优先级，数值越小越先被搜索
         * \remarks 不检查重复挂载
         */
        void mount(Archive *archive, int32_t priority);

        /**
         * \brief 从组合档案卸载指定档案
         * \param [in] archive : 要卸载的档案
         * \remarks 组合档案尚未创建时直接返回。已创建时移除第一处指针相同的挂载项，没有匹配则不变
         */
        void unmount(Archive *archive);

        /**
         * \brief 卸载组合档案上的全部挂载
         * \remarks 组合档案尚未创建时直接返回。不释放组合档案对象本身
         */
        void unmountAll();

        /**
         * \brief 返回内部组合档案
         * \return 已创建时返回裸指针；尚未创建时返回 nullptr
         * \remarks 本函数不会创建档案
         */
        Archive *getArchive() const;

        /**
         * \brief 确保组合档案已创建后，按文件名转调 MeshManager::loadMesh
         * \param [in] filename : 资源文件名，作为 MeshManager 的 LUT 键
         * \return 缓存命中或加载成功返回 Mesh；读档或 onLoad 失败时返回 nullptr
         */
        MeshPtr loadMesh(const String &filename);

        /**
         * \brief 确保组合档案已创建后，按 UUID 转调 MeshManager::loadMesh
         * \param [in] uuid : 资源 UUID
         * \return 缓存命中或加载成功返回 Mesh；读档或 onLoad 失败时返回 nullptr
         */
        MeshPtr loadMesh(const UUID &uuid);

        /**
         * \brief 确保组合档案已创建后，按文件名转调 TextureManager::loadTexture
         * \param [in] filename : 资源文件名，作为 TextureManager 的 LUT 键
         * \return 缓存命中或加载成功返回 Texture；读档或 onLoad 失败时返回 nullptr
         */
        TexturePtr loadTexture(const String &filename);

        /**
         * \brief 确保组合档案已创建后，按 UUID 转调 TextureManager::loadTexture
         * \param [in] uuid : 资源 UUID
         * \return 缓存命中或加载成功返回 Texture；读档或 onLoad 失败时返回 nullptr
         */
        TexturePtr loadTexture(const UUID &uuid);

        /**
         * \brief 确保组合档案已创建后，按文件名转调 MaterialManager::loadMaterial
         * \param [in] filename : 资源文件名，作为 MaterialManager 的 LUT 键
         * \return 缓存命中或加载成功返回 Material；读档或 onLoad 失败时返回 nullptr
         */
        MaterialPtr loadMaterial(const String &filename);

        /**
         * \brief 确保组合档案已创建后，按 UUID 转调 MaterialManager::loadMaterial
         * \param [in] uuid : 资源 UUID
         * \return 缓存命中或加载成功返回 Material；读档或 onLoad 失败时返回 nullptr
         */
        MaterialPtr loadMaterial(const UUID &uuid);

        /**
         * \brief 确保组合档案已创建后，按文件名转调 ShaderManager::loadShader
         * \param [in] filename : 资源文件名，作为 ShaderManager 的 LUT 键
         * \return 缓存命中或加载成功返回 Shader；读档或 onLoad 失败时返回 nullptr
         */
        ShaderPtr loadShader(const String &filename);

        /**
         * \brief 确保组合档案已创建后，按 UUID 转调 ShaderManager::loadShader
         * \param [in] uuid : 资源 UUID
         * \return 缓存命中或加载成功返回 Shader；读档或 onLoad 失败时返回 nullptr
         */
        ShaderPtr loadShader(const UUID &uuid);

        /**
         * \brief 确保组合档案已创建后，按文件名转调 ImageManager::loadImage
         * \param [in] filename : 资源文件名，作为 ImageManager 的 LUT 键
         * \return 缓存命中或加载成功返回 Image；读档或 onLoad 失败时返回 nullptr
         */
        ImagePtr loadImage(const String &filename);

        /**
         * \brief 确保组合档案已创建后，按 UUID 转调 ImageManager::loadImage
         * \param [in] uuid : 资源 UUID
         * \return 缓存命中或加载成功返回 Image；读档或 onLoad 失败时返回 nullptr
         */
        ImagePtr loadImage(const UUID &uuid);

        /**
         * \brief 转调 PrefabManager::createPrefab，不创建组合档案
         * \param [in] name : 资源名称，作为 createResource 的 LUT 键
         * \param [in] root : 根 GameObject；为 nullptr 时不调用 setRootGameObject，默认 nullptr
         * \return 创建成功返回 Prefab；createResource 失败时返回 nullptr
         */
        PrefabPtr createPrefab(const String &name, GameObjectPtr root = nullptr);

        /**
         * \brief 确保组合档案已创建后，按文件名转调 PrefabManager::loadPrefab
         * \param [in] name : 预制体文件名，作为 PrefabManager 的 LUT 键
         * \return 缓存命中或加载成功返回 Prefab；读档或 onLoad 失败时返回 nullptr
         */
        PrefabPtr loadPrefab(const String &name);

        /**
         * \brief 确保组合档案已创建后，按 UUID 转调 PrefabManager::loadPrefab
         * \param [in] uuid : 预制体资源 UUID
         * \return 缓存命中或加载成功返回 Prefab；读档或 onLoad 失败时返回 nullptr
         */
        PrefabPtr loadPrefab(const UUID &uuid);

        /**
         * \brief 确保组合档案已创建后，按文件名转调 PrefabManager::savePrefab
         * \param [in] name : 保存用的文件名；为空时底层返回 T3D_ERR_INVALID_PARAM
         * \param [in] prefab : 要保存的预制体；为 nullptr 时底层返回 T3D_ERR_INVALID_PARAM
         * \return 调用成功返回 T3D_OK；参数无效、onSave 或写档失败时返回其错误码
         * \remarks 保存成功后 PrefabManager 会把尚未按 UUID 入缓存的 prefab 插入缓存
         */
        TResult savePrefab(const String &name, Prefab *prefab);

        /**
         * \brief 确保组合档案已创建后，按文件名转调 SceneManager::loadScene
         * \param [in] name : 场景文件名
         * \return SceneManager 未设置实现时返回 nullptr。当前实现为 BuiltinSceneManager 时，缓存命中返回已有 Scene，读档或 onLoad 失败返回 nullptr
         */
        ScenePtr loadScene(const String &name);

        /**
         * \brief 确保组合档案已创建后，按 UUID 转调 SceneManager::loadScene
         * \param [in] uuid : 资源 UUID
         * \return SceneManager 未设置实现时返回 nullptr。当前实现为 BuiltinSceneManager 时，缓存命中返回已有 Scene，读档或 onLoad 失败返回 nullptr
         */
        ScenePtr loadScene(const UUID &uuid);

        /**
         * \brief 确保组合档案已创建后，按文件名转调 MeshManager::loadSkinnedMesh
         * \param [in] filename : 资源文件名
         * \return MeshManager::load 得到非空资源且 getType() 为 kSkinnedMesh 时返回 SkinnedMesh；否则返回 nullptr
         * \remarks 类型不符时，该资源仍可能已经进入 MeshManager 缓存
         */
        SkinnedMeshPtr loadSkinnedMesh(const String &filename);

        /**
         * \brief 确保组合档案已创建后，按 UUID 转调 MeshManager::loadSkinnedMesh
         * \param [in] uuid : 资源 UUID
         * \return MeshManager::load 得到非空资源且 getType() 为 kSkinnedMesh 时返回 SkinnedMesh；否则返回 nullptr
         * \remarks 类型不符时，该资源仍可能已经进入 MeshManager 缓存
         */
        SkinnedMeshPtr loadSkinnedMesh(const UUID &uuid);

        /**
         * \brief 确保组合档案已创建后，按文件名转调 SkeletonManager::loadSkeleton
         * \param [in] filename : 资源文件名，作为 SkeletonManager 的 LUT 键
         * \return 缓存命中或加载成功返回 Skeleton；读档或 onLoad 失败时返回 nullptr
         */
        SkeletonPtr loadSkeleton(const String &filename);

        /**
         * \brief 确保组合档案已创建后，按 UUID 转调 SkeletonManager::loadSkeleton
         * \param [in] uuid : 资源 UUID
         * \return 缓存命中或加载成功返回 Skeleton；读档或 onLoad 失败时返回 nullptr
         */
        SkeletonPtr loadSkeleton(const UUID &uuid);

        /**
         * \brief 确保组合档案已创建后，按文件名转调 AnimationManager::loadSkeletalAnimation
         * \param [in] filename : 资源文件名，作为 AnimationManager 的 LUT 键
         * \return 缓存命中或加载成功返回 SkeletalAnimation；读档或 onLoad 失败时返回 nullptr
         */
        SkeletalAnimationPtr loadAnimation(const String &filename);

        /**
         * \brief 确保组合档案已创建后，按 UUID 转调 AnimationManager::loadSkeletalAnimation
         * \param [in] uuid : 资源 UUID
         * \return 缓存命中或加载成功返回 SkeletalAnimation；读档或 onLoad 失败时返回 nullptr
         */
        SkeletalAnimationPtr loadAnimation(const UUID &uuid);

        /**
         * \brief 按名称转调 DylibManager::loadDylib，不使用组合档案
         * \param [in] name : 动态库逻辑名称，同时作为 LUT 键
         * \param [in] searchPath : 加载目录，默认空字符串。非 Android 且为空时，Dylib::onLoad 使用 Agent::getInstance().getPluginsPath()；Android 忽略该路径，只按文件名加载
         * \return LUT 命中或打开动态库成功返回 Dylib；onLoad 打开失败时返回 nullptr
         * \note 缓存命中时不再使用本次 searchPath
         */
        DylibPtr loadDylib(const String &name, const String &searchPath = "");

    protected:
        /// 默认构造，模式为 kRuntime，组合档案为空
        AssetManager() = default;

        /**
         * \brief 组合档案为空时创建名为 "AssetManager" 的 CompositeArchive
         * \remarks mMode 为 kEditor 时访问模式为 kReadTruncate，否则为 kReadOnly。档案已存在时不重建
         */
        void ensureArchive();

    protected:
        /// 当前运行模式，默认 kRuntime。档案已创建后修改它不会改变档案访问模式
        Mode                    mMode {Mode::kRuntime};
        /// 组合档案；未创建时为 nullptr
        CompositeArchivePtr     mArchive {nullptr};
    };

    #define T3D_ASSET_MGR   (AssetManager::getInstance())

    T3D_EXTERN_SINGLETON(AssetManager)
}


#endif  /*__T3D_ASSET_MANAGER_H__*/
