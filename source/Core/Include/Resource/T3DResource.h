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


#ifndef __T3D_RESOURCE_H__
#define __T3D_RESOURCE_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"


namespace Tiny3D
{
    /**
     * \brief 完成回调的函数类型，参数为结果码和资源裸指针
     * \remarks Resource 只保存该回调，并在 cloneProperties 中复制；本类实现不会调用它
     */
    typedef TFunction<void(TResult result, Resource *resource)> CompletedCallback;

    /**
     * \brief 资源基类，保存 UUID、名称、文件名与加载状态，并提供创建、加载、保存、卸载钩子
     * \remarks 克隆标记和缓存索引由 ResourceManager 维护
     */
    TCLASS()
    class T3D_ENGINE_API Resource : public Object
    {
        friend class ResourceManager;

        TRTTI_ENABLE(Object)
        TRTTI_FRIEND
        
    public:
        /// 材质资源扩展名，字面量为 "tmat"
        static const char *EXT_MATERIAL;
        /// 纹理资源扩展名，字面量为 "ttex"
        static const char *EXT_TEXTURE;
        /// 图像资源扩展名，字面量为 "timg"
        static const char *EXT_IMAGE;
        /// 着色器资源扩展名，字面量为 "tshader"
        static const char *EXT_SHADER;
        /// 网格资源扩展名，字面量为 "tmesh"
        static const char *EXT_MESH;
        /// 预制体资源扩展名，字面量为 "tprefab"
        static const char *EXT_PREFAB;
        /// 场景资源扩展名，字面量为 "tscene"
        static const char *EXT_SCENE;
        /// 文本资源扩展名，字面量为 "txt"
        static const char *EXT_TXT;
        /// 二进制资源扩展名，字面量为 "bin"
        static const char *EXT_BIN;
        /// ShaderLab 源文件扩展名，字面量为 "shader"
        static const char *EXT_SHADERLAB;
        /// 动态库扩展名：Windows 为 "dll"，macOS / iOS 为 "dylib"，Linux / Android 为 "so"
        static const char *EXT_DYLIB;
        /// 骨骼动画资源扩展名，字面量为 "tani"
        static const char *EXT_ANIMATION;
        /// 骨架资源扩展名，字面量为 "tskel"
        static const char *EXT_SKELETON;
        
        /**
         * \brief 资源类型标识，由派生类的 getType 返回
         */
        TENUM()
        enum class Type : uint32_t
        {
            /// 未知类型，显式值为 0
            kUnknown = 0,
            /// 动态库
            kDylib,
            /// 材质
            kMaterial,
            /// 纹理
            kTexture,
            /// 图像
            kImage,
            /// 着色器
            kShader,
            /// 网格
            kMesh,
            /// 蒙皮网格
            kSkinnedMesh,
            /// 骨架
            kSkeleton,
            /// 骨骼动画
            kSkeletalAnimation,
            /// 预制体
            kPrefab,
            /// 场景
            kScene,
        };

        /**
         * \brief 资源加载状态
         */
        TENUM()
        enum class State : uint32_t
        {
            /// 未加载；构造默认值，onUnload 也会写成该状态
            kUnloaded = 0,
            /// 加载进行中；Resource 基类钩子不写该状态，Dylib::onLoad 在打开动态库前会写成该状态
            kLoading,
            /// 已加载；onCreate 与 onLoad 会写成该状态
            kLoaded
        };

        /**
         * \brief 析构资源
         * \remarks 定义 T3D_DEBUG 时断言当前状态为 kUnloaded。析构函数本身不调用 onUnload
         */
        ~Resource() override;

        /**
         * \brief 由派生类返回资源类型
         * \return 资源类型
         */
        virtual Type getType() const = 0;

        /// 返回资源 UUID
        TPROPERTY(RTTRFuncName="UUID", RTTRFuncType="getter")
        const UUID &getUUID() const { return mUUID; }

        /// 返回资源逻辑名称
        TPROPERTY(RTTRFuncName="Name", RTTRFuncType="getter")
        const String &getName() const { return mName; }

        /// 返回档案文件名；尚未设置时为空字符串
        const String &getFilename() const { return mFilename; }

        /// 返回当前加载状态
        State getState() const { return mState; }

        /**
         * \brief 返回是否被标记为克隆体
         * \return ResourceManager::clone 设为 true 后返回 true，否则返回 false
         */
        bool isCloned() const { return mIsCloned; }

        /**
         * \brief 检查资源底层对象（如异步 GPU 资源）是否已失效
         * \return 已失效时返回 true；失效资源不会被 ResourceManager 缓存继续复用
         */
        virtual bool isInvalidated() const { return false; }
        
    protected:
        /**
         * \brief 以空名称构造，并生成新的 UUID
         * \remarks 转调 Resource(const String &)。状态为 kUnloaded，完成回调为 nullptr
         */
        Resource();

        /**
         * \brief 以指定名称构造，并生成新的 UUID
         * \param [in] name : 资源逻辑名称，允许为空字符串
         * \remarks 状态为 kUnloaded，文件名为空，完成回调为 nullptr，克隆标记为 false
         */
        Resource(const String &name);

        /**
         * \brief 由派生类创建资源副本
         * \return 派生类返回的新资源智能指针
         */
        virtual ResourcePtr clone() const = 0;

        /**
         * \brief 复制源资源的名称、文件名、状态与完成回调，并重新生成 UUID
         * \param [in] src : 源资源；函数内直接解引用，调用方须保证非空
         * \remarks 不复制克隆标记，也不复制待加载组件集合
         */
        virtual void cloneProperties(const Resource * const src);

        /**
         * \brief 将状态设为 kLoaded
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult onCreate();

        /**
         * \brief 保存前回调
         * \param [in] archive : 基类不使用该参数，可为 nullptr
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult onSave(Archive *archive);

        /**
         * \brief 将状态设为 kLoaded，并通知已登记组件加载依赖资源
         * \param [in] archive : 传给 Component::onLoadResource；基类不检查是否为 nullptr
         * \return 调用成功返回 T3D_OK
         * \remarks 遍历 mNeedToLoadResourceComponents 调用 onLoadResource 后清空该集合。基类不向集合插入元素
         */
        virtual TResult onLoad(Archive *archive);

        /**
         * \brief 将状态设为 kUnloaded
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult onUnload();

        /**
         * \brief 供派生类登记需要在 onLoad 中加载依赖资源的组件
         * \param [in] component : 组件指针；基类忽略该参数，包括 nullptr
         * \remarks 基类函数体为空。Prefab 覆写后无条件插入 mNeedToLoadResourceComponents；Scene 仅在组件类型为 Geometry 及其派生或 Skybox 时插入
         */
        TFUNCTION()
        virtual void onAddComponentForLoadingResource(Component *component);

    private:
        /// 把逻辑名称设为 name，不做校验
        TPROPERTY(RTTRFuncName="Name", RTTRFuncType="setter")
        void setName(const String &name) { mName = name; }

        /// 把 UUID 设为 uuid，不做校验
        TPROPERTY(RTTRFuncName="UUID", RTTRFuncType="setter")
        void setUUID(const UUID &uuid) { mUUID = uuid; }

        /// 把档案文件名设为 filename，不做校验
        void setFilename(const String &filename) { mFilename = filename; }
        
    protected:
        /// 资源 UUID；构造时由 UUID::generate() 生成，cloneProperties 会重新生成
        UUID                mUUID {};
        /// 加载状态，默认 kUnloaded
        State               mState {State::kUnloaded};
        /// 资源逻辑名称
        String              mName {};
        /// 档案文件名；未设置时为空
        String              mFilename {};
        /// 完成回调；构造时为 nullptr，基类不调用
        CompletedCallback   mCompletedCB {nullptr};
        /// 克隆标记，默认 false；由 ResourceManager::clone 设为 true
        bool mIsCloned {false};

        /// 待在 onLoad 中通知的组件指针集合
        using NeedToLoadResourceComponents = TSet<Component*>;

        /// onLoad 遍历并在回调后清空；基类 onAddComponentForLoadingResource 不向其中插入
        NeedToLoadResourceComponents mNeedToLoadResourceComponents {};
    };
}


#endif  /*__T3D_RESOURCE_H__*/
