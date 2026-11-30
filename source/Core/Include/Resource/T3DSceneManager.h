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

#ifndef __T3D_SCENE_MANAGER_H__
#define __T3D_SCENE_MANAGER_H__


#include "Resource/T3DResourceManager.h"


namespace Tiny3D
{
#if defined (T3D_EDITOR)
    /// 接收场景名并返回 ScenePtr 的函数
    using EditorSceneCreator = TFunction<ScenePtr(const String &name)>;
#endif
    
    /**
     * \brief 场景资源管理的可替换实现，SceneManager 把操作转给它
     */
    class T3D_ENGINE_API SceneManagerImpl : public ResourceManager
    {
    public:
        /**
         * \brief 创建场景
         * \param [in] name : 交给派生类的场景名
         * \return 由派生类返回；BuiltinSceneManager 可能返回已缓存实例或 nullptr
         */
        virtual ScenePtr createScene(const String &name) = 0;

#if defined (T3D_EDITOR)
        /**
         * \brief 创建编辑器场景
         * \param [in] name : 交给派生类的场景名
         * \param [in] creator : 交给派生类的创建函数
         * \return 由派生类返回
         */
        virtual ScenePtr createEditorScene(const String &name, const EditorSceneCreator &creator) = 0;
#endif

        /**
         * \brief 按名称加载场景
         * \param [in] archive : 交给派生类的档案
         * \param [in] name : 交给派生类的名称或路径
         * \return 由派生类返回
         */
        virtual ScenePtr loadScene(Archive *archive, const String &name) = 0;

        /**
         * \brief 按 UUID 加载场景
         * \param [in] archive : 交给派生类的档案
         * \param [in] uuid : 交给派生类的 UUID
         * \return 由派生类返回
         */
        virtual ScenePtr loadScene(Archive *archive, const UUID &uuid) = 0;

        /**
         * \brief 保存场景
         * \param [in] archive : 交给派生类的档案
         * \param [in] scene : 交给派生类的场景
         * \return 由派生类返回
         */
        virtual TResult saveScene(Archive *archive, Scene *scene) = 0;

        /**
         * \brief 按文件名保存场景
         * \param [in] archive : 交给派生类的档案
         * \param [in] filename : 交给派生类的文件名
         * \param [in] scene : 交给派生类的场景
         * \return 由派生类返回
         */
        virtual TResult saveScene(Archive *archive, const String &filename, Scene *scene) = 0;

        /**
         * \brief 转调 ResourceManager::unload
         * \param [in,out] scene : 传给 unload；本函数不把它置空
         * \return scene 为空时返回 T3D_ERR_RES_INVALID_OBJECT；onUnload 失败时返回其错误码；成功返回 T3D_OK 并从缓存移除
         */
        virtual TResult unloadScene(ScenePtr &scene);
    };

    /**
     * \brief 场景管理单例；mImpl 为空时创建/加载返回 nullptr，保存/卸载返回 T3D_ERR_NOT_IMPLEMENT
     */
    class T3D_ENGINE_API SceneManager : public Object, public Singleton<SceneManager>
    {
    public:
        /**
         * \brief 构造 SceneManager
         * \return 新建的 SceneManager 智能指针；不设置 mImpl
         */
        static SceneManagerPtr create();

        /// 默认析构
        ~SceneManager() override = default;

        /// 把 mImpl 设为 impl，可为 nullptr
        void setSceneManagerImpl(SceneManagerImpl *impl) { mImpl = impl; }

        /**
         * \brief 转调 mImpl->createScene
         * \param [in] name : 原样传给实现
         * \return mImpl 为空时返回 nullptr，否则返回实现的结果
         */
        ScenePtr createScene(const String &name);

#if defined (T3D_EDITOR)
        /**
         * \brief 转调 mImpl->createEditorScene
         * \param [in] name : 原样传给实现
         * \param [in] creator : 原样传给实现
         * \return mImpl 为空时返回 nullptr，否则返回实现的结果
         */
        ScenePtr createEditorScene(const String &name, const EditorSceneCreator &creator);
#endif

        /**
         * \brief 转调 mImpl->loadScene
         * \param [in] archive : 原样传给实现
         * \param [in] name : 原样传给实现
         * \return mImpl 为空时返回 nullptr，否则返回实现的结果
         */
        ScenePtr loadScene(Archive *archive, const String &name);

        /**
         * \brief 转调 mImpl->loadScene
         * \param [in] archive : 原样传给实现
         * \param [in] uuid : 原样传给实现
         * \return mImpl 为空时返回 nullptr，否则返回实现的结果
         */
        ScenePtr loadScene(Archive *archive, const UUID &uuid);

        /**
         * \brief 转调 mImpl->saveScene
         * \param [in] archive : 原样传给实现
         * \param [in] scene : 原样传给实现
         * \return mImpl 为空时返回 T3D_ERR_NOT_IMPLEMENT，否则返回实现的结果
         */
        TResult saveScene(Archive *archive, Scene *scene);

        /**
         * \brief 转调 mImpl->saveScene
         * \param [in] archive : 原样传给实现
         * \param [in] filename : 原样传给实现
         * \param [in] scene : 原样传给实现
         * \return mImpl 为空时返回 T3D_ERR_NOT_IMPLEMENT，否则返回实现的结果
         */
        TResult saveScene(Archive *archive, const String &filename, Scene *scene);

        /// 返回 mCurrentScene，未设置时为 nullptr
        ScenePtr getCurrentScene() const { return mCurrentScene; }

        /// 把 mCurrentScene 设为 scene，可为 nullptr
        void setCurrentScene(Scene *scene) { mCurrentScene = scene; }

        /**
         * \brief 卸载当前场景
         * \return mImpl 为空时返回 T3D_ERR_NOT_IMPLEMENT。
         *         定义了 T3D_EDITOR 时，对 mCurrentScene->getRuntimeScene() 调用 unloadScene，
         *         成功后再 setRuntimeScene(nullptr)；mCurrentScene 未判空。
         *         否则把 mCurrentScene 交给 unloadScene
         */
        TResult unloadScene();

        /**
         * \brief 转调 mImpl->unloadScene
         * \param [in,out] scene : 原样传给实现；实现不把它置空
         * \return mImpl 为空时返回 T3D_ERR_NOT_IMPLEMENT，否则返回实现的结果
         */
        TResult unloadScene(ScenePtr &scene);

        /**
         * \brief 转调 mImpl->unloadAllResources
         * \return mImpl 为空时返回 T3D_ERR_NOT_IMPLEMENT，否则返回该调用的结果
         */
        TResult unloadAllScenes();
        
    protected:
        /// 默认构造，mImpl 与 mCurrentScene 均为空
        SceneManager() = default;

    protected:
        /// 实际执行场景操作的实现，默认 nullptr
        SceneManagerImplPtr mImpl {nullptr};
        /// 当前场景，默认 nullptr
        ScenePtr            mCurrentScene {nullptr};
    };

    
    #define T3D_SCENE_MGR   (SceneManager::getInstance())
    

    /**
     * \brief 用 ResourceManager 的缓存、档案读写和序列化实现的 SceneManagerImpl
     */
    class BuiltinSceneManager : public SceneManagerImpl
    {
    public:
        /**
         * \brief 构造 BuiltinSceneManager
         * \return 新建的 BuiltinSceneManager 智能指针
         */
        static BuiltinSceneManagerPtr create();

        /// 默认析构
        ~BuiltinSceneManager() override = default;

        /**
         * \brief 通过 createResource(name, 0) 取得 Scene
         * \param [in] name : 资源名，同时作为名称缓存键
         * \return 名称已缓存时返回已有实例；新建、入缓存或 onCreate 失败时返回 nullptr
         */
        ScenePtr createScene(const String &name) override;

#if defined (T3D_EDITOR)
        /**
         * \brief 通过 createResource(name, 1, &creator) 取得 Scene
         * \param [in] name : 资源名，同时作为名称缓存键
         * \param [in] creator : 其地址传给 newResource；名称已缓存时不会调用
         * \return 名称已缓存时返回已有实例；newResource 得到空指针、入缓存或 onCreate 失败时返回 nullptr
         */
        ScenePtr createEditorScene(const String &name, const EditorSceneCreator &creator) override;
#endif

        /**
         * \brief 把 ResourceManager::load 的结果转成 ScenePtr
         * \param [in] archive : 未命中缓存时用于 archive->read；本函数未判空
         * \param [in] name : 名称缓存键，也是档案中的读取名
         * \return 已缓存或加载成功返回 Scene；读档、反序列化、入缓存或 onLoad 失败时返回 nullptr
         */
        ScenePtr loadScene(Archive *archive, const String &name) override;

        /**
         * \brief 把 ResourceManager::load 的结果转成 ScenePtr
         * \param [in] archive : 未命中缓存时用于 archive->read；本函数未判空
         * \param [in] uuid : UUID 缓存键
         * \return 已缓存或加载成功返回 Scene；读档、反序列化、入缓存或 onLoad 失败时返回 nullptr
         */
        ScenePtr loadScene(Archive *archive, const UUID &uuid) override;

        /**
         * \brief 转调 ResourceManager::save，按 scene 的 UUID 写入
         * \param [in] archive : 为 nullptr 时 save 返回 T3D_ERR_INVALID_PARAM
         * \param [in] scene : 为 nullptr 时 save 返回 T3D_ERR_INVALID_PARAM
         * \return save 的结果
         */
        TResult saveScene(Archive *archive, Scene *scene) override;

        /**
         * \brief 转调 ResourceManager::save，按 filename 写入
         * \param [in] archive : 为 nullptr 时 save 返回 T3D_ERR_INVALID_PARAM
         * \param [in] filename : 为空时 save 返回 T3D_ERR_INVALID_PARAM；成功后会设为资源文件名
         * \param [in] scene : 为 nullptr 时 save 返回 T3D_ERR_INVALID_PARAM
         * \return save 的结果
         */
        TResult saveScene(Archive *archive, const String &filename, Scene *scene) override;
        
    protected:
        /// 默认构造
        BuiltinSceneManager() = default;
        
        /**
         * \brief 按 argc 创建 Scene
         * \param [in] name : 传给 Scene::create 或 creator
         * \param [in] argc : 非编辑器构建断言必须为 0；编辑器构建断言不超过 1
         * \param [in] args : 编辑器构建且 argc 为 1 时，取出 EditorSceneCreator*
         * \return 非编辑器构建返回 Scene::create(name)。
         *         编辑器构建且 argc 为 1：指针为空则返回空 ScenePtr，否则返回 (*creator)(name)；
         *         argc 不为 1 时返回 Scene::create(name)
         */
        ResourcePtr newResource(const String &name, int32_t argc, va_list args) override;

        /**
         * \brief 忽略 name，转调 loadResource(stream)
         * \param [in] name : 未使用
         * \param [in,out] stream : 原样传给另一重载
         * \return loadResource(stream) 的结果
         */
        ResourcePtr loadResource(const String &name, DataStream &stream) override;

        /**
         * \brief 从数据流反序列化 Scene
         * \param [in,out] stream : 交给 T3D_SERIALIZER_MGR.deserialize<Scene>
         * \return 反序列化失败或类型不匹配时返回 nullptr，否则返回堆上的 Scene
         */
        ResourcePtr loadResource(DataStream &stream) override;
        
        /**
         * \brief 把 Scene 序列化到数据流
         * \param [in,out] stream : 交给 T3D_SERIALIZER_MGR.serialize
         * \param [in] res : 断言 getType() 为 Type::kScene 后静态转换为 Scene*；未判空
         * \return serialize 的结果
         */
        TResult saveResource(DataStream &stream, Resource *res) override;
    };

    T3D_EXTERN_SINGLETON(SceneManager)
}


#endif    /*__T3D_SCENE_MANAGER_H__*/
