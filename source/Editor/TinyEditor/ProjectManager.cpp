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


#include "ProjectManager.h"
#include "EditorSceneImpl.h"
#include "EditorEventDefine.h"
#include "PlayModeController.h"
#include "ExternalIDELauncher.h"
#include "Documents/EditorDocumentManager.h"
#include "Tasks/EditorTaskManager.h"
#include "SelectionManager.h"
#include "Undo/UndoManager.h"
#include "Edit/EditorEditService.h"



namespace Tiny3D
{
    NS_BEGIN(Editor)
    
    //--------------------------------------------------------------------------

    const char *ProjectManager::ASSETS = "Assets";
    const char *ProjectManager::SCENES = "Scenes";
    const char *ProjectManager::TEMP = "Temp";

    const char *ProjectManager::BUILTIN_CUBE_MESH_NAME = "cube.tmesh";
    const char *ProjectManager::BUILTIN_CUBE_SUBMESH_NAME = "#0";
    const char *ProjectManager::BUILTIN_SPHERE_MESH_NAME = "sphere.tmesh";
    const char *ProjectManager::BUILTIN_SPHERE_SUBMESH_NAME = "#0";
    const char *ProjectManager::BUILTIN_CAPSULE_MESH_NAME = "capsule.tmesh";
    const char *ProjectManager::BUILTIN_CAPSULE_SUBMESH_NAME = "#0";
    const char *ProjectManager::BUILTIN_CYLINDER_MESH_NAME = "cylinder.tmesh";
    const char *ProjectManager::BUILTIN_CYLINDER_SUBMESH_NAME = "#0";
    const char *ProjectManager::BUILTIN_QUAD_MESH_NAME = "quad.tmesh";
    const char *ProjectManager::BUILTIN_QUAD_SUBMESH_NAME = "#0";
    const char *ProjectManager::BUILTIN_PLANE_MESH_NAME = "plane.tmesh";
    const char *ProjectManager::BUILTIN_PLANE_SUBMESH_NAME = "#0";
    const char *ProjectManager::BUILTIN_SKYBOX_MATERIAL_NAME = "Skybox-Cubemap.tmat";
    
    //--------------------------------------------------------------------------

    ProjectManager::ProjectManager()
    {
        // mFSMonitor = new FileSystemMonitor();
    }
    
    //--------------------------------------------------------------------------

    ProjectManager::~ProjectManager()
    {
        // T3D_SAFE_DELETE(mFSMonitor);
        closeProject();
        AssetNode::GC();
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::setupBuiltinAssets(const String &tempPath)
    {
        TResult ret = T3D_OK;

        do
        {
            // 复制 builtin assets 到 temp 文件夹
            String builtinPath = Dir::getAppPath() + Dir::getNativeSeparator() + "Editor" + Dir::getNativeSeparator() + "builtin";
            
            // textures
            String srcPath = builtinPath + Dir::getNativeSeparator() + "textures";
            String dstPath = tempPath + Dir::getNativeSeparator() + "builtin";
            bool rval = Dir::copyDir(srcPath, dstPath, false);
            if (!rval)
            {
                EDITOR_LOG_ERROR("Copy builtin textures from editor [%s] to temporary folder [%s] failed !", srcPath.c_str(), dstPath.c_str());
                ret = T3D_ERR_COPY_DIR;
                break;
            }
            
            // shaders
            srcPath = builtinPath + Dir::getNativeSeparator() + "shaders";
            rval = Dir::copyDir(srcPath, dstPath, false);
            if (!rval)
            {
                EDITOR_LOG_ERROR("Copy builtin shaders from editor [%s] to temporary folder [%s] failed !", srcPath.c_str(), dstPath.c_str());
                ret = T3D_ERR_COPY_DIR;
                break;
            }
            
            // materials
            srcPath = builtinPath + Dir::getNativeSeparator() + "materials";
            rval = Dir::copyDir(srcPath, dstPath, false);
            if (!rval)
            {
                EDITOR_LOG_ERROR("Copy builtin materials from editor [%s] to temporary folder [%s] failed !", srcPath.c_str(), dstPath.c_str());
                ret = T3D_ERR_COPY_DIR;
                break;
            }

            // meshes
            srcPath = builtinPath + Dir::getNativeSeparator() + "meshes";
            rval = Dir::copyDir(srcPath, dstPath, false);
            if (!rval)
            {
                EDITOR_LOG_ERROR("Copy builtin meshes from editor [%s] to temporary folder [%s] failed !", srcPath.c_str(), dstPath.c_str());
                ret = T3D_ERR_COPY_DIR;
                break;
            }

            // fonts
            srcPath = builtinPath + Dir::getNativeSeparator() + "fonts";
            if (Dir::exists(srcPath))
            {
                rval = Dir::copyDir(srcPath, dstPath, false);
                if (!rval)
                {
                    EDITOR_LOG_ERROR("Copy builtin fonts from editor [%s] to temporary folder [%s] failed !", srcPath.c_str(), dstPath.c_str());
                    ret = T3D_ERR_COPY_DIR;
                    break;
                }
            }

            // Builtin 资源档案系统
            mBuiltinArchive = T3D_ARCHIVE_MGR.loadArchive(dstPath, ARCHIVE_TYPE_METAFS, Archive::AccessMode::kReadOnly);
            if (mBuiltinArchive == nullptr)
            {
                EDITOR_LOG_ERROR("Failed to load builtin fs archive [%s]", builtinPath.c_str());
                ret = T3D_ERR_RES_LOAD_FAILED;
                break;
            }

            mBuiltinPath = dstPath;
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    String ProjectManager::sanitizeIdentifier(const String &name)
    {
        String result;
        result.reserve(name.size());

        for (char c : name)
        {
            const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
                || (c >= '0' && c <= '9') || c == '_';
            result += ok ? c : '_';
        }

        if (result.empty())
        {
            result = "Game";
        }
        else if (result[0] >= '0' && result[0] <= '9')
        {
            result = "Game" + result;
        }

        return result;
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::replaceTemplatePlaceholders(const String &filepath,
        const String &pluginName)
    {
        static const String kPlaceholder = "{ProjectName}";

        String content;

        {
            FileDataStream fs;
            if (!fs.open(filepath.c_str(), FileDataStream::E_MODE_READ_ONLY))
            {
                EDITOR_LOG_ERROR("Failed to open template file [%s] !", filepath.c_str());
                return T3D_ERR_FILE_NOT_EXIST;
            }

            const size_t size = static_cast<size_t>(fs.size());
            content.resize(size);

            if (size > 0)
            {
                fs.read(&content[0], size);
            }

            fs.close();
        }

        size_t pos = content.find(kPlaceholder);
        if (pos == String::npos)
        {
            return T3D_OK;
        }

        while (pos != String::npos)
        {
            content.replace(pos, kPlaceholder.size(), pluginName);
            pos = content.find(kPlaceholder, pos + pluginName.size());
        }

        FileDataStream fs;
        if (!fs.open(filepath.c_str(), FileDataStream::E_MODE_TRUNCATE
            | FileDataStream::E_MODE_WRITE_ONLY))
        {
            EDITOR_LOG_ERROR("Failed to write template file [%s] !", filepath.c_str());
            return T3D_ERR_FAIL;
        }

        fs.write(content.data(), content.size());
        fs.close();

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::replaceTemplatePlaceholdersInDir(const String &dir,
        const String &pluginName)
    {
        TArray<String> files;
        TArray<String> subDirs;

        // 先收集再处理，避免边改文件边枚举
        Dir finder;
        if (finder.findFile(dir + Dir::getNativeSeparator() + "*"))
        {
            while (finder.findNextFile())
            {
                if (finder.isDots())
                {
                    continue;
                }

                if (finder.isDirectory())
                {
                    subDirs.push_back(finder.getFilePath());
                }
                else
                {
                    files.push_back(finder.getFilePath());
                }
            }

            finder.close();
        }

        for (const String &file : files)
        {
            TResult ret = replaceTemplatePlaceholders(file, pluginName);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }

        for (const String &subDir : subDirs)
        {
            TResult ret = replaceTemplatePlaceholdersInDir(subDir, pluginName);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::createGamePluginScaffold()
    {
        const String sep(1, Dir::getNativeSeparator());
        const String templatePath = Dir::getAppPath() + sep + "Editor" + sep
            + "templates" + sep + "GamePlugin";

        if (!Dir::exists(templatePath))
        {
            EDITOR_LOG_ERROR("Game plugin template [%s] not found, the new project will "
                "have no C++ source folder.", templatePath.c_str());
            return T3D_ERR_FILE_NOT_EXIST;
        }

        const String sourcePath = mAssetsPath + sep + "Source";

        if (!Dir::copyDir(templatePath, sourcePath, false))
        {
            EDITOR_LOG_ERROR("Failed to copy game plugin template [%s] -> [%s] !",
                templatePath.c_str(), sourcePath.c_str());
            return T3D_ERR_COPY_DIR;
        }

        const String pluginName = sanitizeIdentifier(mName);

        TResult ret = replaceTemplatePlaceholdersInDir(sourcePath, pluginName);
        if (T3D_FAILED(ret))
        {
            EDITOR_LOG_ERROR("Failed to fill in the game plugin template !");
            return ret;
        }

        mProjectSettings.GamePluginName = pluginName;
        mProjectSettings.CppSourceRelativePath = String("Assets") + sep + "Source";

        EDITOR_LOG_INFO("Created game plugin scaffold at [%s].", sourcePath.c_str());

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void ProjectManager::mountAssetArchives()
    {
        // 编辑器模式，第一个（assets）为可写工程路径
        T3D_ASSET_MGR.init(AssetManager::Mode::kEditor);
        T3D_ASSET_MGR.unmountAll();

        // 优先级：assets > compiledShaders > builtin
        if (mAssetsArchive != nullptr)
        {
            T3D_ASSET_MGR.mount(mAssetsArchive, 0);
        }

        if (mCompiledShadersArchive != nullptr)
        {
            T3D_ASSET_MGR.mount(mCompiledShadersArchive, 1);
        }

        if (mBuiltinArchive != nullptr)
        {
            T3D_ASSET_MGR.mount(mBuiltinArchive, 2);
        }
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::createSimpleScene(const String &assetsPath)
    {
        TResult ret = T3D_OK;

        do
        {
            ScenePtr scene = T3D_SCENE_MGR.createScene("SimpleScene");
            EDITOR_SCENE.setRuntimeScene(scene);
            scene->init();

            // 根节点
            EDITOR_SCENE.getRuntimeRootTransform()->addChild(scene->getRootTransform());

            Transform3D *gameNode = scene->getRootTransform();

            // render window for render target in camera
            RenderWindowPtr rw = T3D_AGENT.getDefaultRenderWindow();
            RenderTargetPtr rt = RenderTarget::create(rw);

            // transform node for camera
            GameObjectPtr go = GameObject::create("Camera");
            Transform3DPtr xform = go->addComponent<Transform3D>();
            gameNode->addChild(xform);
        
            // camera component
            CameraPtr camera = go->addComponent<Camera>();
            camera->setOrder(0);
            Viewport vp {0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f};
            camera->setViewport(vp);
            camera->setClearFlags(Camera::ClearFlags::kSkybox);
            camera->setClearColor(ColorRGB(0.133f, 0.231f, 0.329f));
            camera->setRenderTarget(rt);
            Real as = Real(rw->getDescriptor().Width) / Real(rw->getDescriptor().Height);
            camera->setAspectRatio(as);
        
            // camera for perspective
            camera->setProjectionType(Camera::Projection::kPerspective);
            camera->setFovY(Radian(Math::PI / 3.0f));
            camera->setNearPlaneDistance(0.1f);
            camera->setFarPlaneDistance(1000.0f);
        
            // construct camera position & orientation & scaling
            Vector3 eye(2.0f, 2.0f, -4.0f);
            Vector3 obj(0.0f, 0.0f, 0.0f);
            camera->lookAt(eye, obj, Vector3::UP);

            // construct frustum bound
            auto frustum = go->addComponent<FrustumBound>();
            T3D_ASSERT(frustum != nullptr);

            // camera-level skybox (builtin material; load failure falls back to ClearColor)
            MaterialPtr skyMat = T3D_ASSET_MGR.loadMaterial(BUILTIN_SKYBOX_MATERIAL_NAME);
            if (skyMat != nullptr)
            {
                SkyboxPtr skybox = go->addComponent<Skybox>();
                skybox->setMaterial(skyMat);
            }
            else
            {
                EDITOR_LOG_WARNING("Failed to load skybox material, fallback to solid color");
            }

            // Ambient Light
            go = GameObject::create("Ambient Light");
            xform = go->addComponent<Transform3D>();
            gameNode->addChild(xform);
            AmbientLightPtr ambientLight = go->addComponent<AmbientLight>();
            ambientLight->setIntensity(0.2f);

            // Directional Light
            go = GameObject::create("Directional Light");
            xform = go->addComponent<Transform3D>();
            gameNode->addChild(xform);
            xform->rotate(Degree(50), Degree(-30), Degree(0));
            DirectionalLightPtr dirLight = go->addComponent<DirectionalLight>();

            const String sceneFolder = "Scenes";
            String scenePath = assetsPath + Dir::getNativeSeparator() + sceneFolder;
            // if (!Dir::makeDir(scenePath))
            // {
            //     EDITOR_LOG_ERROR("Failed to create scene directory [%s]", scenePath.c_str());
            //     ret = T3D_ERR_FAIL;
            //     break;
            // }

            AssetNode *folderNode = nullptr;
            ret = makeFolder(mAssetRoot, scenePath, folderNode);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to create scene directory [%s]", scenePath.c_str());
                ret = T3D_ERR_FAIL;
                break;
            }

            ArchivePtr archive = T3D_ARCHIVE_MGR.loadArchive(assetsPath, ARCHIVE_TYPE_METAFS, Archive::AccessMode::kTruncate);
            if (archive == nullptr)
            {
                EDITOR_LOG_ERROR("Failed to load archive [%s]", assetsPath.c_str());
                ret = T3D_ERR_FAIL;
                break;
            }

            // 保存场景，作为新生成的场景文件
            String filename = sceneFolder + Dir::getNativeSeparator() + scene->getName() + "." + Resource::EXT_SCENE;
            ret = T3D_SCENE_MGR.saveScene(archive, filename, scene);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to save scene [%s]", filename.c_str());
                break;
            }

            AssetNode *node = nullptr;
            String metaPath = filename + ".meta";
            ret = addFile(folderNode, metaPath, node);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to add file [%s]", filename.c_str());
                break;
            }

            // 更新工程设置
            mProjectSettings.StartupSceneUUID = scene->getUUID();
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::createProject(const String &path, const String &name)
    {
        TResult ret = T3D_OK;

        do
        {
            if (isProjectOpened())
            {
                // 工程已经打开了，要先关闭
                ret = T3D_ERR_FAIL;
                break;
            }

            registerAllEvents();
            
            // 创建工程文件夹（只换分隔符，避免 formatPath 吃掉目录名里的 .）
            String projectPath = ExternalIDELauncher::normalizePath(
                path + Dir::getNativeSeparator() + name);
            if (!Dir::makeDir(projectPath))
            {
                EDITOR_LOG_ERROR("Failed to create project folder (%s) !", projectPath.c_str());
                ret = T3D_ERR_FAIL;
                break;
            }

            // 创建资产文件夹
            String assetsPath = projectPath + Dir::getNativeSeparator() + ASSETS;
            if (!Dir::makeDir(assetsPath))
            {
                EDITOR_LOG_ERROR("Failed to create assets folder (%s) !", assetsPath.c_str());
                ret = T3D_ERR_FAIL;
                break;
            }

            // 创建 Temp 文件夹
            String tempPath = projectPath + Dir::getNativeSeparator() + TEMP;
            if (!Dir::makeDir(tempPath))
            {
                EDITOR_LOG_ERROR("Failed to create temporary folder (%s) !", tempPath.c_str());
                ret = T3D_ERR_FAIL;
                break;
            }

            // 尽早填好路径，脚手架复制依赖 mPath / mAssetsPath
            mPath = projectPath;
            mName = name;
            mAssetsPath = assetsPath;
            mTempPath = tempPath;

            mProjectSettings.ensure();

            // 业务 C++ 脚手架放到 Assets/Source，必须在 MetaFS loadArchive 之前完成，
            // 这样 init 时的 generateMeta 会给源码树补上 .meta，Project 窗口才能看见
            if (T3D_FAILED(createGamePluginScaffold()))
            {
                EDITOR_LOG_WARNING("The new project was created without a Source folder.");
            }

            // Assets 档案系统（挂载时全量扫描并生成缺失的 .meta）
            mAssetsArchive = T3D_ARCHIVE_MGR.loadArchive(assetsPath, ARCHIVE_TYPE_METAFS, Archive::AccessMode::kReadTruncate);
            if (mAssetsArchive == nullptr)
            {
                EDITOR_LOG_ERROR("Failed to load assets fs archive [%s]", assetsPath.c_str());
                ret = T3D_ERR_RES_LOAD_FAILED;
                break;
            }

            // 设置内置资产
            ret = setupBuiltinAssets(tempPath);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to setup builtin assets !");
                break;
            }

            // 预编译工程 shaders 和内置 shaders
            ret = compileAllShaders(tempPath, assetsPath);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to compile shaders !");
                break;
            }

            // 把三个档案挂载到资源门面搜索链
            mountAssetArchives();

            // 构建工程文件树
            ret = populate();
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to populate project tree [%s] !", mAssetsPath.c_str());
                break;
            }

            // 构建内置资源文件树
            ret = populateBuiltin();
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to populate builtin tree [%s] !", mBuiltinPath.c_str());
                break;
            }

            // 和打开工程一样，业务插件要赶在任何场景之前加载好，这样脚手架里的
            // 示例脚本类型一开始就在 RTTR 里，用户建完工程立刻就能往物体上挂
            PLAY_MODE_CTRL.onProjectOpened();

#if !defined (TEST_SCENE_ENABLE)
            // 创建简单的场景
            ret = createSimpleScene(assetsPath);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to create simple scene !");
                break;
            }
#endif

            // 保存工程设置
            ret = mProjectSettings.save();
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_WARNING("Failed to save project settings !");
            }

            mAssetRoot->debugOutput();
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::openProject(const String &path, const String &name)
    {
        TResult ret = T3D_OK;

        do
        {
            if (isProjectOpened())
            {
                // 工程已经打开了，要先关闭
                ret = T3D_ERR_FAIL;
                break;
            }

            registerAllEvents();
            
            // 工程目录（只换分隔符，避免 formatPath 吃掉目录名里的 .）
            String projectPath = ExternalIDELauncher::normalizePath(
                path + Dir::getNativeSeparator() + name);
            if (!Dir::exists(projectPath))
            {
                // 工程目录不存在
                EDITOR_LOG_ERROR("Open project [%s] failed !", projectPath.c_str());
                ret = T3D_ERR_FILE_NOT_EXIST;
                break;
            }

            // 资源目录
            String assetsPath = projectPath + Dir::getNativeSeparator() + ASSETS;
            if (!Dir::exists(assetsPath))
            {
                // 资源目录不存在
                EDITOR_LOG_ERROR("Assets folder [%s] did not exist !", assetsPath.c_str());
                ret = T3D_ERR_FILE_NOT_EXIST;
                break;
            }

            // Assets 档案系统
            mAssetsArchive = T3D_ARCHIVE_MGR.loadArchive(assetsPath, ARCHIVE_TYPE_METAFS, Archive::AccessMode::kReadTruncate);
            if (mAssetsArchive == nullptr)
            {
                EDITOR_LOG_ERROR("Failed to load assets fs archive [%s]", assetsPath.c_str());
                ret = T3D_ERR_RES_LOAD_FAILED;
                break;
            }
            
            // 临时目录
            String tempPath = projectPath + Dir::getNativeSeparator() + TEMP;
            if (!Dir::exists(tempPath))
            {
                // 临时目录不存在，重新创建
                EDITOR_LOG_WARNING("Temporary folder [%s] did not exist ! Create that !", tempPath.c_str());
                if (!Dir::makeDir(tempPath))
                {
                    EDITOR_LOG_ERROR("Failed to create temporary folder [%s] !", tempPath.c_str());
                    break;
                }
            }

            // 设置内置资产
            ret = setupBuiltinAssets(tempPath);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to setup builtin assets !");
                break;
            }

            // 预编译工程 shaders 和内置 shaders
            ret = compileAllShaders(tempPath, assetsPath);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to compile shaders !");
                break;
            }

            // 把三个档案挂载到资源门面搜索链
            mountAssetArchives();

            mPath = projectPath;
            mName = name;
            mAssetsPath = assetsPath;
            mTempPath = tempPath;

            mProjectSettings.ensure();

            // 加載工程設置
            ret = mProjectSettings.load();
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_WARNING("Failed to load project settings !");
                break;
            }


            // 构建工程文件树
            ret = populate();
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to populate project tree [%s] !", mAssetsPath.c_str());
                break;
            }

            // 构建内置资源文件树
            ret = populateBuiltin();
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to populate builtin tree [%s] !", mBuiltinPath.c_str());
                break;
            }

            // 业务插件必须在场景之前加载。场景里挂着的自定义 Behaviour，如果反序列化
            // 时类型还没注册进 RTTR 就会被静默丢弃，用户再保存一次场景，挂载信息就
            // 永久没了。顺序不能颠倒。
            PLAY_MODE_CTRL.onProjectOpened();

#if !defined (TEST_SCENE_ENABLE)
            // 加载启动场景
            ret = loadStartupScene();
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to load startup scene !");
                break;
            }

            mAssetRoot->debugOutput();
#endif
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::saveProject()
    {
        TResult ret = T3D_OK;

        // 保存前先收敛所有进行中的连续编辑会话，确保预览值落入历史并参与序列化
        if (EditorEditService::getInstancePtr() != nullptr)
        {
            EDIT_SERVICE.finishAllContinuousEdits(true);
        }

        do
        {
            if (isSceneModified())
            {
                const bool hasDocMgr = (EditorDocumentManager::getInstancePtr() != nullptr);
                const DocumentKey activeDoc = hasDocMgr ? DOCUMENT_MGR.getActiveDocument() : DocumentKey{};

                if (hasDocMgr && activeDoc.isValid()
                    && DOCUMENT_MGR.getStatus(activeDoc) == DocumentStatus::kRecoveryRequired)
                {
                    EDITOR_LOG_ERROR("Cannot save document in kRecoveryRequired state !");
                    ret = T3D_ERR_OBJ_RECOVERY_FAILED;
                    break;
                }

                // 捕获保存前文档版本令牌与历史状态，仅在真正落盘成功后确认保存点
                const DocumentToken saveToken = (hasDocMgr && activeDoc.isValid())
                    ? DOCUMENT_MGR.capture(activeDoc) : DocumentToken{};
                const HistoryStateID savedHistoryState = (UndoManager::getInstancePtr() != nullptr && activeDoc.isValid())
                    ? UNDO_MGR.getCurrentStateID(activeDoc) : kInvalidHistoryStateID;

                // 场景有变化，保存场景
                ArchivePtr archive = T3D_ARCHIVE_MGR.loadArchive(mAssetsPath, ARCHIVE_TYPE_METAFS, Archive::AccessMode::kTruncate);
                if (archive == nullptr)
                {
                    EDITOR_LOG_ERROR("Failed to load archive [%s] !", mPath.c_str());
                    ret = T3D_ERR_RES_LOAD_FAILED;
                    break;
                }

                Scene *scene = EDITOR_SCENE.getRuntimeScene();
                ret = T3D_SCENE_MGR.saveScene(archive, scene);
                if (T3D_FAILED(ret))
                {
                    EDITOR_LOG_ERROR("Failed to save scene (%s) ! ERROR [%d]", scene->getName().c_str(), ret);
                    break;
                }

                // Prefab Mode 下退出时已写回；若仍在 Prefab Mode 则保存当前 Prefab
                if (PrefabUtility::isInPrefabMode())
                {
                    PrefabUtility::exitPrefabMode(true);
                }

                if (hasDocMgr && activeDoc.isValid())
                {
                    SaveReceipt receipt;
                    receipt.ticket = DOCUMENT_MGR.nextSaveTicket();
                    receipt.token = saveToken;
                    receipt.savedState.historyStateID = savedHistoryState;
                    receipt.savedState.atCleanSavePoint = true;
                    receipt.savedState.hasPersistentSavePoint = true;
                    receipt.result = T3D_OK;

                    if (UndoManager::getInstancePtr() != nullptr)
                    {
                        UNDO_MGR.markClean(activeDoc, savedHistoryState);
                    }
                    DOCUMENT_MGR.onSaveCompleted(receipt);
                }
                else
                {
                    EventParamModifyScene param(false);
                    sendEvent(kEvtModifyScene, &param);
                }
            }
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::closeProject()
    {
        if (EditorEditService::getInstancePtr() != nullptr)
        {
            EDIT_SERVICE.finishAllContinuousEdits(false);
        }

        if (EditorDocumentManager::getInstancePtr() != nullptr)
        {
            const ProjectEpoch closingEpoch = DOCUMENT_MGR.getProjectEpoch();
            if (EditorTaskManager::getInstancePtr() != nullptr)
            {
                TASK_MGR.invalidateProject(closingEpoch);
            }
            if (UndoManager::getInstancePtr() != nullptr)
            {
                UNDO_MGR.discardProject(closingEpoch);
            }
            if (SelectionManager::getInstancePtr() != nullptr)
            {
                SELECTION_MGR.clear();
            }
            DOCUMENT_MGR.endProjectSession();
        }

        if (mAssetRoot != nullptr)
        {
            mAssetRoot->destroy();
            mAssetRoot = nullptr;
        }

        if (mBuiltinRoot != nullptr)
        {
            mBuiltinRoot->destroy();
            mBuiltinRoot = nullptr;
        }

        AssetNode::GC();
        
        T3D_SCENE_MGR.unloadScene();
        EDITOR_SCENE.setRuntimeScene(nullptr);

        // 卸插件必须排在场景卸载之后。上面的 unloadScene 只是把对象排进延迟销毁
        // 队列，落实销毁由 onProjectClosing 内部完成，之后才轮到 FreeLibrary，
        // 否则插件定义的组件实例的 vtable 会指向已卸载的代码段
        PLAY_MODE_CTRL.onProjectClosing();
        
        // 先从资源门面搜索链卸载工程档案
        T3D_ASSET_MGR.unmountAll();

        mPath.clear();
        mName.clear();
        mAssetsPath.clear();
        mTempPath.clear();
        mCompiledShadersPath.clear();

        if (mAssetsArchive != nullptr)
        {
            T3D_ARCHIVE_MGR.unloadArchive(mAssetsArchive);
            mAssetsArchive = nullptr;
        }

        if (mBuiltinArchive != nullptr)
        {
            T3D_ARCHIVE_MGR.unloadArchive(mBuiltinArchive);
            mBuiltinArchive = nullptr;
        }

        if (mCompiledShadersArchive != nullptr)
        {
            T3D_ARCHIVE_MGR.unloadArchive(mCompiledShadersArchive);
            mCompiledShadersArchive = nullptr;
        }

        unregisterAllEvent();
        
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::loadStartupScene()
    {
        TResult ret = T3D_OK;

        do
        {
            // 资源门面已挂载工程搜索链（assets > compiledShaders > builtin），
            // 直接按 UUID 一步加载启动场景，无需再感知 archive
            ScenePtr scene = T3D_ASSET_MGR.loadScene(mProjectSettings.StartupSceneUUID);
            if (scene == nullptr)
            {
                EDITOR_LOG_ERROR("Failed to load scene (uuid: %s) !", mProjectSettings.StartupSceneUUID.toString().c_str());
                ret = T3D_ERR_RES_LOAD_FAILED;
                break;
            }

            // 根节点
            EDITOR_SCENE.getRuntimeRootTransform()->addChild(scene->getRootTransform());

            // 渲染目标不参与序列化，磁盘上的相机加载出来是没有目标的，
            // 必须由宿主在装载完成后补上
            EDITOR_SCENE.bindGameRenderTarget();

            // 登记当前场景为 ED-10 活动文档并初始化对应历史栈
            if (EditorDocumentManager::getInstancePtr() != nullptr)
            {
                DOCUMENT_MGR.beginProjectSession();
                const DocumentKey docKey = DOCUMENT_MGR.openDocument(
                    DocumentKind::kScene,
                    scene->getUUID(),
                    scene->getName(),
                    true,
                    []() -> Scene *
                    {
                        return (EditorScene::getInstancePtr() != nullptr)
                            ? EDITOR_SCENE.getRuntimeScene() : nullptr;
                    });
                DOCUMENT_MGR.setActiveDocument(docKey);
                if (UndoManager::getInstancePtr() != nullptr)
                {
                    UNDO_MGR.ensureDocumentHistory(docKey, 1, true);
                }
            }
            
            // EDITOR_SCENE.setRuntimeScene(scene);
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::compileAllShaders(const String &tempPath, const String &assetsPath)
    {
        TResult ret = T3D_OK;

        do
        {
            // 编译后 Shaders 存放路径
            String compiledShadersPath = tempPath + Dir::getNativeSeparator() + "shaders";
            if (!Dir::exists(compiledShadersPath))
            {
                if (!Dir::makeDir(compiledShadersPath))
                {
                    EDITOR_LOG_ERROR("Failed to create shaders folder (%s) !", compiledShadersPath.c_str());
                    ret = T3D_ERR_FAIL;
                    break;
                }
            }

            // 编译内置 shaders
            String builtinPath = tempPath + Dir::getNativeSeparator() + "builtin";
            ret = compileShaders(builtinPath, compiledShadersPath);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to compile builtin shaders !");
                break;
            }

            // 编译工程 shaders
            ret = compileShaders(assetsPath, compiledShadersPath);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to compile project shaders !");
                break;
            }

            // 编译后 shaders 档案系统
            mCompiledShadersArchive = T3D_ARCHIVE_MGR.loadArchive(compiledShadersPath, ARCHIVE_TYPE_METAFS, Archive::AccessMode::kReadOnly);
            if (mCompiledShadersArchive == nullptr)
            {
                EDITOR_LOG_ERROR("Failed to load compiled shaders fs archive [%s]", compiledShadersPath.c_str());
                ret = T3D_ERR_RES_LOAD_FAILED;
                break;
            }

            mCompiledShadersPath = compiledShadersPath;
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::compileShaders(const String &inputPath, const String &outputPath)
    {
        TResult ret = T3D_OK;

        String searchPath = inputPath + Dir::getNativeSeparator() + "*.shader";
        Dir dir;
        bool working = dir.findFile(searchPath);

        while (working)
        {
            if (dir.isDots())
            {
                // . or ..
            }
            else if (dir.isDirectory())
            {
                // directory
                ret = compileShaders(dir.getFilePath(), outputPath);
            }
            else
            {
                // file
                const String filePath = dir.getFilePath();
                ret = compileShader(filePath, outputPath);
            }

            if (T3D_FAILED(ret))
            {
                break;
            }
            
            working = dir.findNextFile();
        }

        dir.close();
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::compileShader(const String &inputPath, const String &outputPath)
    {
        TResult ret = T3D_OK;

        do
        {
            EDITOR_LOG_INFO("Begin compiling shader %s ...", inputPath.c_str());
            
            // 从 meta 中读取出 UUID
            String metaPath = inputPath + ".meta";
            FileDataStream fs;
            if (!fs.open(metaPath.c_str(), FileDataStream::EOpenMode::E_MODE_READ_ONLY))
            {
                EDITOR_LOG_ERROR("Failed to open meta file [%s] !", metaPath.c_str());
                break;
            }

            MetaPtr meta = T3D_SERIALIZER_MGR.deserialize<Meta>(fs);
            T3D_ASSERT(meta->getType() == Meta::Type::kShaderLab);
            
            fs.close();

            MetaShaderLab *metaShaderLab = (MetaShaderLab*)meta.get();

            // 使用 shader cross compiler 工具生成临时编译生成的 shader 文件
            // 根据当前渲染后端选择编译目标语言
            String targetLang = "hlsl";
            {
                RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
                if (renderer != nullptr)
                {
                    const String &name = renderer->getName();
                    if (name == RHIRenderer::OPENGL4 || name == RHIRenderer::OPENGL4_CONSOLE)
                    {
                        targetLang = "glsl";
                    }
                }
            }

#if defined (T3D_OS_WINDOWS)
            String appPath = Dir::getAppPath() + Dir::getNativeSeparator() + "scc.exe";
#elif defined (T3D_OS_LINUX)
            String appPath = Dir::getAppPath() + Dir::getNativeSeparator() + "scc";
#elif defined (T3D_OS_OSX)
            String appPath = Dir::getAppPath() + Dir::getNativeSeparator() + "scc.app/Contents/MacOS/scc";
#endif
            String cmdLine = inputPath + " -t " + targetLang + " -o " + outputPath + " -u " + metaShaderLab->getShaderUUID().toString();

            Process process;
            ret = process.start(appPath, cmdLine);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to start scc.exe from source file (%s) ! ERROR [%d]", inputPath.c_str(), ret);
                break;
            }

            // 等待编译结束
            ret = process.wait();
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to wait process exiting from source file (%s) ! ERROR [%d]", inputPath.c_str(), ret);
                break;
            }

            uint32_t exitCode = process.getExitCode();
            if (exitCode != 0)
            {
                // 编译出错了，只能退出
                EDITOR_LOG_ERROR("Failed to compile shader (%s) ! ERROR [%d]", inputPath.c_str(), ret);
                break;
            }

            EDITOR_LOG_INFO("Completed compiling shader !");
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::populate()
    {
        String path, name;
        Dir::parsePath(mAssetsPath, path, name);
        mAssetRoot = new AssetNode(name, path, MetaFolder::create(UUID::generate()));
        AssetNode *child = nullptr;
        return populate(mAssetsPath, mAssetRoot, false, child);
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::populateBuiltin()
    {
        if (mBuiltinPath.empty())
        {
            EDITOR_LOG_WARNING("Builtin assets path is empty, skip populating !");
            return T3D_OK;
        }

        String path, name;
        Dir::parsePath(mBuiltinPath, path, name);
        mBuiltinRoot = new AssetNode(name, path, MetaFolder::create(UUID::generate()));
        AssetNode *child = nullptr;
        return populate(mBuiltinPath, mBuiltinRoot, false, child);
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::populate(const String &path, AssetNode *parent, bool generateFolderNode, AssetNode *&node)
    {
        // 先生成一个节点
        String folderMetaFilePath = path + ".meta";
        TResult ret = T3D_OK;

        if (generateFolderNode)
        {
            ret = generateAssetNode(folderMetaFilePath, parent, node);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to generate asset node (%s) ! ERROR [%d]", folderMetaFilePath.c_str(), ret);
                return ret;
            }
        }
        else
        {
            node = parent;
        }

        // 递归文件夹生成节点
        String searchPath = path + Dir::getNativeSeparator() + "*.*";
        Dir dir;
        bool working = dir.findFile(searchPath);

        using PathSet = TUnorderedMap<String, AssetNode*>;
        PathSet pathSet;

        auto queryAssetNode = [&pathSet](const String &path, AssetNode *&node) -> bool
        {
            bool ret = false;
            auto it = pathSet.find(path);
            if (it == pathSet.end())
            {
                ret = true;
            }
            else
            {
                node = it->second;
            }
            return ret;
        };

        while (working)
        {
            AssetNode *child = nullptr;
            String metaPath;
            
            if (dir.isDots())
            {
                // . or ..
            }
            else if (dir.isDirectory())
            {
                // directory
                metaPath = dir.getFilePath() + ".meta";
                bool noFolderNode = queryAssetNode(metaPath, child);
                ret = populate(dir.getFilePath(), node, noFolderNode, child);
            }
            else
            {
                // file
                const String filePath = dir.getFilePath();
                if (filePath != folderMetaFilePath)
                {
                    String::size_type pos = filePath.length();
                    if (filePath.at(pos-5) == '.'
                        && filePath.at(pos-4) == 'm'
                        && filePath.at(pos-3) == 'e'
                        && filePath.at(pos-2) == 't'
                        && filePath.at(pos-1) == 'a')
                    {
                        if (queryAssetNode(dir.getFilePath(), child))
                        {
                            metaPath = dir.getFilePath();
                            ret = generateAssetNode(dir.getFilePath(), node, child);
                        }

                        // 源文件不在，删掉 meta 文件
                        String originalPath, originalName, ext;
                        Dir::parsePath(filePath, originalPath, originalName, ext);
                        originalPath = originalPath + Dir::getNativeSeparator() + originalName;
                        if (!Dir::exists(originalPath))
                        {
                            Dir::remove(filePath);
                        }
                    }
                }
            }

            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to populate ! ERROR [%d]", ret);
                break;
            }

            if (child != nullptr)
            {
                pathSet.emplace(metaPath, child);
            }
            
            working = dir.findNextFile();
        }

        dir.close();
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::generateAssetNode(const String &path, AssetNode *parent, AssetNode *&node)
    {
        EDITOR_LOG_DEBUG("Path : %s", path.c_str());
        
        TResult ret = T3D_OK;

        do
        {
            String dir, name;
            if (!Dir::parsePath(path, dir, name))
            {
                ret = T3D_ERR_FAIL;
                EDITOR_LOG_ERROR("Failed to parse path (%s) ! ERROR [%d]", path.c_str(), ret);
                break;
            }

            T3D_ASSERT(parent != nullptr);
            node = new AssetNode(name);
            
            if (!parent->addChild(node))
            {
                ret = T3D_ERR_FAIL;
                EDITOR_LOG_ERROR("Failed to add asset node (%s) ! ERROR [%d]", name.c_str(), ret);
                T3D_SAFE_DELETE(node);
                break;
            }

            if (!node->readMeta())
            {
                ret = T3D_ERR_FAIL;
                EDITOR_LOG_ERROR("Failed to read meta (%s) ! ERROR [%d]", node->getPath().c_str(), ret);
                // 已经挂到 parent 上了，必须先摘掉再删，否则 parent->children 里会留悬空指针
                parent->removeChild(node);
                T3D_SAFE_DELETE(node);
                break;
            }
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    void ProjectManager::update()
    {
        AssetNode::GC();
    }

    //--------------------------------------------------------------------------

    void ProjectManager::applicationDidEnterBackground()
    {
    }

    //--------------------------------------------------------------------------

    void ProjectManager::applicationWillEnterForeground()
    {
        refreshAssets();
    }

    //--------------------------------------------------------------------------

    void ProjectManager::applicationFocusGained()
    {
        refreshAssets();
    }

    //--------------------------------------------------------------------------

    void ProjectManager::refreshAssets()
    {
        if (mAssetRoot == nullptr)
        {
            return;
        }

        // 先销毁旧树并立刻 GC，再重建。若只 destroy 不 GC，等待删除的节点仍占着
        // 路径 LUT；叠一次 refresh 时新树节点可能进不了等待队列，随后 UI 重建若
        // 再踩到已释放指针就会在 populateAssetsTree 里读到 0xDD。
        mAssetRoot->destroy();
        mAssetRoot = nullptr;
        AssetNode::GC();
        populate();
    }

    //--------------------------------------------------------------------------

    void ProjectManager::applicationFocusLost()
    {
        
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::makeFolder(AssetNode *parent, const String &path, AssetNode *&node)
    {
        TResult ret = T3D_OK;

        do
        {
            // 创建文件夹
            if (!Dir::makeDir(path))
            {
                EDITOR_LOG_ERROR("Failed to create folder [%s] !", path.c_str());
                ret = T3D_ERR_FAIL;
                break;
            }

            // 创建文件夹对应的 meta 文件
            String metaPath = path + ".meta";
            ret = writeFolderMeta(path);
            if (T3D_FAILED(ret))
            {
                break;
            }

            // 生成文件夹节点
            ret = generateAssetNode(metaPath, parent, node);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to create folder asset node [%s] ! ERROR [%d]",path.c_str(), ret);
                break;
            }
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::removeFolder(AssetNode *node)
    {
        TResult ret = T3D_OK;

        do
        {
            String path = node->getFullPath();
            if (!Dir::removeDir(path))
            {
                EDITOR_LOG_ERROR("Failed to delete folder [%s] !", path.c_str());
                ret = T3D_ERR_FAIL;
                break;
            }

            // 删除对应的 meta 文件，getPath 返回的就是 meta 的完整路径
            String metaPath = node->getPath();
            if (!Dir::remove(metaPath))
            {
                EDITOR_LOG_ERROR("Failed to delete meta file [%s] !", metaPath.c_str());
                ret = T3D_ERR_FAIL;
                break;
            }

            // 删除节点
            if (node->getParent() != nullptr)
            {
                node->getParent()->removeChild(node);
            }
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::addFile(AssetNode *parent, const String &path, AssetNode *&node)
    {
        return generateAssetNode(path, parent, node);
    }

    //--------------------------------------------------------------------------

    namespace
    {
        const char *kCppClassHeaderFallback =
            "/*******************************************************************************\n"
            " * {ProjectName} —— {ClassName}\n"
            " ******************************************************************************/\n"
            "\n"
            "#pragma once\n"
            "\n"
            "\n"
            "#include \"GamePluginPrerequisites.h\"\n"
            "\n"
            "#include \"Component/T3DBehaviour.h\"\n"
            "\n"
            "\n"
            "TCLASS()\n"
            "class {ClassName} : public Tiny3D::Behaviour\n"
            "{\n"
            "    TRTTI_ENABLE(Tiny3D::Behaviour)\n"
            "    TRTTI_FRIEND\n"
            "\n"
            "public:\n"
            "    ~{ClassName}() override = default;\n"
            "\n"
            "protected:\n"
            "    {ClassName}() = default;\n"
            "    explicit {ClassName}(const Tiny3D::UUID &uuid);\n"
            "\n"
            "    void onAwake() override;\n"
            "    void onEnable() override;\n"
            "    void onStart() override;\n"
            "    void onUpdate() override;\n"
            "    void onLateUpdate() override;\n"
            "    void onFixedUpdate() override;\n"
            "    void onDisable() override;\n"
            "    void onDestroy() override;\n"
            "};\n";

        const char *kCppClassSourceFallback =
            "/*******************************************************************************\n"
            " * {ProjectName} —— {ClassName}\n"
            " ******************************************************************************/\n"
            "\n"
            "#include \"{ClassName}.h\"\n"
            "\n"
            "\n"
            "using namespace Tiny3D;\n"
            "\n"
            "\n"
            "{ClassName}::{ClassName}(const Tiny3D::UUID &uuid)\n"
            "    : Behaviour(uuid)\n"
            "{\n"
            "}\n"
            "\n"
            "//------------------------------------------------------------------------------\n"
            "\n"
            "void {ClassName}::onAwake()\n"
            "{\n"
            "}\n"
            "\n"
            "//------------------------------------------------------------------------------\n"
            "\n"
            "void {ClassName}::onEnable()\n"
            "{\n"
            "}\n"
            "\n"
            "//------------------------------------------------------------------------------\n"
            "\n"
            "void {ClassName}::onStart()\n"
            "{\n"
            "}\n"
            "\n"
            "//------------------------------------------------------------------------------\n"
            "\n"
            "void {ClassName}::onUpdate()\n"
            "{\n"
            "}\n"
            "\n"
            "//------------------------------------------------------------------------------\n"
            "\n"
            "void {ClassName}::onLateUpdate()\n"
            "{\n"
            "}\n"
            "\n"
            "//------------------------------------------------------------------------------\n"
            "\n"
            "void {ClassName}::onFixedUpdate()\n"
            "{\n"
            "}\n"
            "\n"
            "//------------------------------------------------------------------------------\n"
            "\n"
            "void {ClassName}::onDisable()\n"
            "{\n"
            "}\n"
            "\n"
            "//------------------------------------------------------------------------------\n"
            "\n"
            "void {ClassName}::onDestroy()\n"
            "{\n"
            "    // 基类实现负责引擎侧收尾（从全局组件表注销、断开 GameObject 引用），\n"
            "    // 覆盖 onDestroy 时务必保留这一行\n"
            "    Behaviour::onDestroy();\n"
            "}\n";

        void replaceAll(String &content, const String &placeholder, const String &value)
        {
            StringUtil::replaceAll(content, placeholder, value);
        }

        bool readTextFile(const String &path, String &text)
        {
            FileDataStream fs;
            if (!fs.open(path.c_str(), FileDataStream::E_MODE_READ_ONLY))
            {
                return false;
            }

            const size_t size = static_cast<size_t>(fs.size());
            text.resize(size);
            if (size > 0)
            {
                fs.read(&text[0], size);
            }
            fs.close();
            return true;
        }

        bool writeTextFile(const String &path, const String &text)
        {
            FileDataStream fs;
            if (!fs.open(path.c_str(), FileDataStream::E_MODE_TRUNCATE
                | FileDataStream::E_MODE_WRITE_ONLY))
            {
                return false;
            }

            if (!text.empty())
            {
                fs.write(const_cast<char *>(text.data()), text.size());
            }
            fs.close();
            return true;
        }

        String loadCppClassTemplate(const String &filename, const char *fallback)
        {
            const String sep(1, Dir::getNativeSeparator());
            const String path = Dir::getAppPath() + sep + "Editor" + sep
                + "templates" + sep + "CppClass" + sep + filename;

            String content;
            if (readTextFile(path, content) && !content.empty())
            {
                return content;
            }

            EDITOR_LOG_WARNING("C++ class template [%s] not found, using built-in fallback.",
                path.c_str());
            return String(fallback);
        }

        String makeUniqueCppClassName(const String &dir)
        {
            const String sep(1, Dir::getNativeSeparator());
            const String base = "NewBehaviour";

            for (int32_t i = 0; ; ++i)
            {
                String name = base;
                if (i > 0)
                {
                    name += std::to_string(i);
                }

                const String headerPath = dir + sep + name + ".h";
                const String sourcePath = dir + sep + name + ".cpp";
                if (!Dir::exists(headerPath) && !Dir::exists(sourcePath))
                {
                    return name;
                }
            }
        }

        void removeCppClassFile(AssetNode *parent, AssetNode *&node, const String &path)
        {
            Dir::remove(path);
            Dir::remove(path + ".meta");

            if (node != nullptr)
            {
                if (parent != nullptr)
                {
                    parent->removeChild(node);
                }
                T3D_SAFE_DELETE(node);
            }
        }
    }

    //--------------------------------------------------------------------------

    bool ProjectManager::isCppSourceRoot(const AssetNode *node) const
    {
        if (node == nullptr || !isProjectOpened())
        {
            return false;
        }

        const String sep(1, Dir::getNativeSeparator());
        // settings 里没写 CppSourceRelativePath 时，跟 CppBuildSystem 保持一致
        // 回退到默认目录，否则这些工程永远点不到 C++ Class
        const String relative = mProjectSettings.CppSourceRelativePath.empty()
            ? (String("Assets") + sep + "Source")
            : mProjectSettings.CppSourceRelativePath;

        const String cppSourceDir = Dir::formatPath(mPath + sep + relative);
        if (cppSourceDir.empty() || !Dir::exists(cppSourceDir))
        {
            return false;
        }

        return Dir::formatPath(node->getFullPath()) == cppSourceDir;
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::createCppClass(AssetNode *parent, AssetNode *&headerNode,
        AssetNode *&sourceNode)
    {
        headerNode = nullptr;
        sourceNode = nullptr;

        if (!isCppSourceRoot(parent))
        {
            EDITOR_LOG_ERROR("C++ Class can only be created under Assets/Source.");
            return T3D_ERR_INVALID_POINTER;
        }

        const String dir = parent->getFullPath();
        const String className = makeUniqueCppClassName(dir);
        const String pluginName = sanitizeIdentifier(mName);
        const String sep(1, Dir::getNativeSeparator());
        const String headerPath = dir + sep + className + ".h";
        const String sourcePath = dir + sep + className + ".cpp";

        String headerContent = loadCppClassTemplate("NewBehaviour.h", kCppClassHeaderFallback);
        String sourceContent = loadCppClassTemplate("NewBehaviour.cpp", kCppClassSourceFallback);

        replaceAll(headerContent, "{ClassName}", className);
        replaceAll(headerContent, "{ProjectName}", pluginName);
        replaceAll(sourceContent, "{ClassName}", className);
        replaceAll(sourceContent, "{ProjectName}", pluginName);

        TResult ret = T3D_OK;

        do
        {
            if (!writeTextFile(headerPath, headerContent))
            {
                EDITOR_LOG_ERROR("Failed to write C++ header [%s] !", headerPath.c_str());
                ret = T3D_ERR_FAIL;
                break;
            }

            ret = writeFileMeta(headerPath);
            if (T3D_FAILED(ret))
            {
                Dir::remove(headerPath);
                break;
            }

            ret = addFile(parent, headerPath + ".meta", headerNode);
            if (T3D_FAILED(ret))
            {
                removeCppClassFile(parent, headerNode, headerPath);
                break;
            }

            if (!writeTextFile(sourcePath, sourceContent))
            {
                EDITOR_LOG_ERROR("Failed to write C++ source [%s] !", sourcePath.c_str());
                removeCppClassFile(parent, headerNode, headerPath);
                ret = T3D_ERR_FAIL;
                break;
            }

            ret = writeFileMeta(sourcePath);
            if (T3D_FAILED(ret))
            {
                Dir::remove(sourcePath);
                removeCppClassFile(parent, headerNode, headerPath);
                break;
            }

            ret = addFile(parent, sourcePath + ".meta", sourceNode);
            if (T3D_FAILED(ret))
            {
                removeCppClassFile(parent, sourceNode, sourcePath);
                removeCppClassFile(parent, headerNode, headerPath);
                break;
            }
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::writeFolderMeta(const String &path)
    {
        String metaPath = path + ".meta";
        if (Dir::exists(metaPath))
        {
            return T3D_OK;
        }

        MetaFolderPtr meta = MetaFolder::create(UUID::generate());
        FileDataStream fs;
        if (!fs.open(metaPath.c_str(), FileDataStream::EOpenMode::E_MODE_TRUNCATE))
        {
            EDITOR_LOG_ERROR("Failed to create meta file [%s] !", metaPath.c_str());
            return T3D_ERR_FILE_NOT_EXIST;
        }

        TResult ret = T3D_SERIALIZER_MGR.serialize(fs, meta);
        fs.close();

        if (T3D_FAILED(ret))
        {
            EDITOR_LOG_ERROR("Failed to serialize meta file [%s] ! ERROR [%d]", metaPath.c_str(), ret);
        }

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult ProjectManager::writeFileMeta(const String &path)
    {
        String metaPath = path + ".meta";
        if (Dir::exists(metaPath))
        {
            return T3D_OK;
        }

        MetaFilePtr meta = MetaFile::create(UUID::generate());
        FileDataStream fs;
        if (!fs.open(metaPath.c_str(), FileDataStream::EOpenMode::E_MODE_TRUNCATE))
        {
            EDITOR_LOG_ERROR("Failed to create meta file [%s] !", metaPath.c_str());
            return T3D_ERR_FILE_NOT_EXIST;
        }

        TResult ret = T3D_SERIALIZER_MGR.serialize(fs, meta);
        fs.close();

        if (T3D_FAILED(ret))
        {
            EDITOR_LOG_ERROR("Failed to serialize meta file [%s] ! ERROR [%d]", metaPath.c_str(), ret);
        }

        return ret;
    }

    TResult ProjectManager::ensureAssetFolder(const String &relativePath)
    {
        TResult ret = T3D_OK;
        String path = mAssetsPath;
        String::size_type begin = 0;

        while (begin < relativePath.length())
        {
            String::size_type pos = relativePath.find_first_of("/\\", begin);
            String folder = (pos == String::npos)
                ? relativePath.substr(begin)
                : relativePath.substr(begin, pos - begin);

            if (!folder.empty())
            {
                path = path + Dir::getNativeSeparator() + folder;

                if (!Dir::exists(path) && !Dir::makeDir(path))
                {
                    EDITOR_LOG_ERROR("Failed to create asset folder [%s] !", path.c_str());
                    ret = T3D_ERR_FAIL;
                    break;
                }

                ret = writeFolderMeta(path);
                if (T3D_FAILED(ret))
                {
                    break;
                }
            }

            if (pos == String::npos)
            {
                break;
            }

            begin = pos + 1;
        }

        return ret;
    }

    //--------------------------------------------------------------------------

    void ProjectManager::registerAllEvents()
    {
        ON_MEMBER(kEvtModifyScene, ProjectManager::onModifiedScene);
    }

    //--------------------------------------------------------------------------

    bool ProjectManager::isSceneModified() const
    {
        if (EditorDocumentManager::getInstancePtr() != nullptr
            && DOCUMENT_MGR.getActiveDocument().isValid())
        {
            return DOCUMENT_MGR.isActiveSceneDirty();
        }
        return mIsSceneModified;
    }

    //--------------------------------------------------------------------------

    void ProjectManager::setSceneModified(bool modified)
    {
        mIsSceneModified = modified;
    }

    //--------------------------------------------------------------------------

    bool ProjectManager::onModifiedScene(EventParam *param, TINSTANCE sender)
    {
        if (param == nullptr)
        {
            return true;
        }

        EventParamModifyScene *para = static_cast<EventParamModifyScene *>(param);
        setSceneModified(para->arg1);
        
        return true;
    }

    //--------------------------------------------------------------------------

    AssetNode::WaitingForDestroyNodesLUT AssetNode::msWaitingForDestroyNodesLUT;
    AssetNode::WaitingForDestroyNodes AssetNode::msWaitingForDestroyNodes;
    
    //--------------------------------------------------------------------------

    AssetNode::AssetNode(const String &name)
        : TreeNode()
        , mMetaName(name)
    {
        String dir, title, ext;
        Dir::parsePath(mMetaName, dir, title, ext);
        mFilename = title;
        Dir::parsePath(mFilename, dir, title, ext);
        mTitle = title;
    }

    //--------------------------------------------------------------------------

    AssetNode::AssetNode(const String &name, const String &path, Meta *meta)
        : TreeNode()
        , mPath(path)
        , mMetaName(name)
        , mMeta(meta)
    {
        String dir, title, ext;
        Dir::parsePath(mMetaName, dir, title, ext);
        mFilename = title;
        Dir::parsePath(mFilename, dir, title, ext);
        mTitle = title;
    }

    //--------------------------------------------------------------------------

    String AssetNode::getFullPath() const
    {
        const String &path = getPath();

        // 根节点的 mPath 是 Assets 所在的目录，拼上自己的名字才是资产路径；
        // 其余节点的 mPath 已经是 .meta 文件的完整路径，去掉后缀才是资产本身
        if (getParent() == nullptr)
        {
            return path + Dir::getNativeSeparator() + getFilename();
        }

        static const String metaExt(".meta");
        if (path.length() > metaExt.length()
            && path.compare(path.length() - metaExt.length(), metaExt.length(), metaExt) == 0)
        {
            return path.substr(0, path.length() - metaExt.length());
        }

        return path;
    }

    //--------------------------------------------------------------------------

    void AssetNode::buildPath() const
    {
        if (mIsPathDirty)
        {
            const AssetNode *node = this;
            if (getParent() != nullptr)
            {
                const AssetNode *parent = getParent();
                mPath = mMetaName;
                while (parent != nullptr)
                {
                    mPath = parent->getFilename() + Dir::getNativeSeparator() + mPath;
                    node = parent;
                    parent = parent->getParent();
                }

                mPath = node->getPath() + Dir::getNativeSeparator() + mPath;
            }
            
            mIsPathDirty = false;
        }
    }

    //--------------------------------------------------------------------------

    bool AssetNode::addChild(AssetNode *node, const Action &action)
    {
        bool ret = TreeNode::addChild(node, action);
        if (ret)
        {
            mIsPathDirty = true;
        }
        return ret;
    }

    //--------------------------------------------------------------------------

    bool AssetNode::insertAfterChild(AssetNode *prevNode, AssetNode *node, const Action &action)
    {
        bool ret = TreeNode::insertAfterChild(prevNode, node, action);
        if (ret)
        {
            mIsPathDirty = true;
        }
        return ret;
    }

    //--------------------------------------------------------------------------

    bool AssetNode::removeChild(AssetNode *node, const Action &action)
    {
        bool ret = TreeNode::removeChild(node, action);
        if (ret)
        {
            mIsPathDirty = true;
        }
        return ret;
    }

    //--------------------------------------------------------------------------

    AssetNode *AssetNode::removeChild(const String &name, bool destroy)
    {
        AssetNode *node = TreeNode::removeChild(name);
        if (destroy)
        {
            node->destroy();
        }
        return node;
    }

    //--------------------------------------------------------------------------

    void AssetNode::removeAllChildren(const Action &removeAction, const Action &deleteAction)
    {
        TreeNode::removeAllChildren(removeAction, deleteAction);
        mIsPathDirty = true;
    }

    //--------------------------------------------------------------------------

    void AssetNode::removeAllChildren()
    {
        removeAllChildren(nullptr,
                [](AssetNode *node)
                {
                    node->destroy();
                });
    }

    //--------------------------------------------------------------------------

    void AssetNode::putWaitingForDestroyNode(AssetNode *node)
    {
        auto it = msWaitingForDestroyNodesLUT.find(node->getPath());
        if (it == msWaitingForDestroyNodesLUT.end())
        {
            msWaitingForDestroyNodesLUT.emplace(node->getPath(), node);
            msWaitingForDestroyNodes.emplace_back(node);
        }
    }

    //--------------------------------------------------------------------------

    void AssetNode::GC()
    {
        for (auto node : msWaitingForDestroyNodes)
        {
            if (node->getParent() != nullptr)
            {
                node->getParent()->removeChild(node);
            }
            T3D_SAFE_DELETE(node);
        }

        msWaitingForDestroyNodesLUT.clear();
        msWaitingForDestroyNodes.clear();
    }
    
    //--------------------------------------------------------------------------

    void AssetNode::destroy()
    {
        for (auto child : getChildren())
        {
            child->destroy();
        }

        putWaitingForDestroyNode(this);
    }

    //--------------------------------------------------------------------------

    bool AssetNode::readMeta()
    {
        bool ret = true;

        do
        {
            FileDataStream fs;
            
            if (!fs.open(getPath().c_str(), FileDataStream::EOpenMode::E_MODE_READ_ONLY))
            {
                EDITOR_LOG_ERROR("Failed to open file [%s] !", getPath().c_str());
                ret = false;
                break;
            }

            mMeta = T3D_SERIALIZER_MGR.deserialize<Meta>(fs);
            fs.close();

            if (mMeta == nullptr)
            {
                EDITOR_LOG_ERROR("Failed to deserialize meta [%s] !", getPath().c_str());
                ret = false;
                break;
            }
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    void AssetNode::debugOutput(int32_t depth)
    {
        std::stringstream ss;
        for (int32_t i = 0; i < depth; i++)
        {
            ss << "\t";
        }
        
        EDITOR_LOG_DEBUG("%sNode - Path : %s, Filename : %s, MetaName : %s", ss.str().c_str(),
            getPath().c_str(), getFilename().c_str(), getMetaName().c_str());

        for (auto itr = child_begin(); itr != child_end(); ++itr)
        {
            (*itr)->debugOutput(depth + 1);
        }
    }

    //--------------------------------------------------------------------------

    NS_END
}

