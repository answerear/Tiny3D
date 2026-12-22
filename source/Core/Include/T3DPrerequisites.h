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

#ifndef __T3D_PREREQUISITES_H__
#define __T3D_PREREQUISITES_H__


#include "T3DMacro.h"


/**
 * \brief Core 动态库符号的导出或导入宏
 * \remarks 定义了 T3D_CORE_STATIC 时展开为空。
 *          否则在定义了 T3DCORE_EXPORT 时展开为 T3D_EXPORT_API，未定义时展开为 T3D_IMPORT_API。
 *          T3D_EXPORT_API / T3D_IMPORT_API 在 Windows 上分别是 dllexport / dllimport；
 *          Android 上导出为 default visibility、导入为空；iOS、macOS 与 Linux 上两者都为空。
 *          Core 的动态库工程通过 CMake 定义 T3DCORE_EXPORT。
 */
#if defined(T3D_CORE_STATIC)
    #define T3D_ENGINE_API
#else
    #if defined T3DCORE_EXPORT
        #define T3D_ENGINE_API T3D_EXPORT_API
    #else
        #define T3D_ENGINE_API T3D_IMPORT_API
    #endif 
#endif


#include <T3DPlatformLib.h>
#include <T3DSystemLib.h>
#include <T3DMathLib.h>
#include <T3DLog.h>
#include <T3DUtils.h>
#include <T3DFramework.h>
#include <rttr/registration>
#include <rttr/registration_friend>


#if defined (T3D_OS_IOS) || defined (T3D_OS_OSX)
#include <SDL_main.h>
#else
#endif

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <new>
#include <tuple>
#include <algorithm>
#undef min

namespace Tiny3D
{
    /// 字符串字面量 "ConfigFile"
    #define LOG_TAG_CONFIG_FILE         "ConfigFile"
    /// 传给 T3D_LOG_* 的标签，字面量为 "Agent"
    #define LOG_TAG_ENGINE              "Agent"
    /// 字符串字面量 "Input"
    #define LOG_TAG_INPUT               "Input"
    /// 字符串字面量 "Image"
    #define LOG_TAG_IMAGE               "Image"
    /// 传给 T3D_LOG_* 的标签，字面量为 "Render"
    #define LOG_TAG_RENDER              "Render"
    /// 传给 T3D_LOG_* 的标签，字面量为 "Plugin"
    #define LOG_TAG_PLUGIN              "Plugin"
    /// 传给 T3D_LOG_* 的标签，字面量为 "ImageCodec"
    #define LOG_TAG_IMAGE_CODEC         "ImageCodec"
    /// 字符串字面量 "Scene"
    #define LOG_TAG_SCENE               "Scene"
    /// 传给 T3D_LOG_* 的标签，字面量为 "Resource"
    #define LOG_TAG_RESOURCE            "Resource"
    /// 传给 T3D_LOG_* 的标签，字面量为 "Component"
    #define LOG_TAG_COMPONENT           "Component"
    /// 传给 T3D_LOG_* 的标签，字面量为 "Serialize"
    #define LOG_TAG_SERIALIZE           "Serialize"
    /// 传给 T3D_LOG_* 的标签，字面量为 "Animation"
    #define LOG_TAG_ANIMATION           "Animation"

    /// 字符串字面量 "Description"
    #define TXT_DESCRIPTION             "Description"

    /**
     * \brief 声明当前成员函数的 RHI 接口不受支持，并返回 T3D_ERR_NOT_IMPLEMENT
     * \param [in] capField : getCapabilities() 所返回对象上的能力位成员名
     * \remarks 展开后先 T3D_ASSERT(!getCapabilities().capField)。T3D_ASSERT 只在 T3D_DEBUG 下调用 assert。
     *          然后用 LOG_TAG_RENDER 打一条警告，格式串里带 __FUNCTION__，最后 return T3D_ERR_NOT_IMPLEMENT。
     *          调用处必须能访问 getCapabilities()。RHIContext 提供该函数。
     */
    #define T3D_RHI_UNSUPPORTED(capField)                                       \
        do {                                                                    \
            T3D_ASSERT(!getCapabilities().capField);                            \
            T3D_LOG_WARNING(LOG_TAG_RENDER,                                     \
                "%s is not supported by this RHI backend", __FUNCTION__);        \
            return T3D_ERR_NOT_IMPLEMENT;                                       \
        } while (false)

    /**
     * \brief 与 T3D_RHI_UNSUPPORTED 相同的断言和警告，然后 return nullptr
     * \param [in] capField : getCapabilities() 所返回对象上的能力位成员名
     */
    #define T3D_RHI_UNSUPPORTED_PTR(capField)                                   \
        do {                                                                    \
            T3D_ASSERT(!getCapabilities().capField);                            \
            T3D_LOG_WARNING(LOG_TAG_RENDER,                                     \
                "%s is not supported by this RHI backend", __FUNCTION__);        \
            return nullptr;                                                     \
        } while (false)

    /**
     * \brief 与 T3D_RHI_UNSUPPORTED 相同的断言和警告，然后 return value
     * \param [in] capField : getCapabilities() 所返回对象上的能力位成员名
     * \param [in] value : 不受支持时返回的表达式
     */
    #define T3D_RHI_UNSUPPORTED_VALUE(capField, value)                          \
        do {                                                                    \
            T3D_ASSERT(!getCapabilities().capField);                            \
            T3D_LOG_WARNING(LOG_TAG_RENDER,                                     \
                "%s is not supported by this RHI backend", __FUNCTION__);        \
            return value;                                                       \
        } while (false)

    // 以下为不完整类型，供其它头互相引用。各类职责写在各自的定义头里。

    class Object;
    class ObjectTracer;

    // Kernel
    class Agent;
    class Time;
    class Input;
    class UISystem;
    class GameObject;
    class SceneObject;
    class Plugin;
    class Archive;
    class ArchiveManager;
    class CompositeArchive;
    
    struct Transform;
    struct Settings;
    struct MeshData;

    // Serializer
    class Serializer;
    class BinSerializer;
    class JsonSerializer;
    class SerializerManager;

    // Image
    class ImageCodec;
    class ImageCodecBase;

    // Resource
    class Resource;
    class ResourceManager;
    class AssetManager;
    class Dylib;
    class DylibManager;
    class Material;
    class MaterialManager;
    class Texture;
    class Texture1D;
    class Texture1DArray;
    class Texture2D;
    class Texture2DArray;
    class Texture3D;
    class Cubemap;
    class CubemapArray;
    class TextureManager;
    class Image;
    class ImageManager;
    class Prefab;
    class PrefabManager;
    class PrefabInstance;
    struct PropertyModification;
    class Shader;
    class ShaderManager;
    class Mesh;
    class MeshManager;
    class SubMesh;
    class SkinnedMesh;
    class Skeleton;
    class SkeletonManager;
    class SkeletalAnimation;
    class AnimationManager;

    // Skeletal Animation
    class Keyframe;
    class KfTranslation;
    class KfOrientation;
    class KfScaling;
    class AnimationTrack;
    class AnimationClip;
    class AnimationPlayer;
    class AnimationPlayerMgr;
    
    // Material
    class ShaderConstantParam;
    class ShaderConstantValue;
    class ShaderSamplerParam;
    class ShaderSamplerValue;
    class ShaderResourceParam;
    class ShaderVariant;
    class ShaderVariantSet;
    enum class SHADER_LANGUAGE : uint32_t;
    class Technique;
    class Pass;
    class ShaderVariantInstance;
    class PassInstance;
    class TechniqueInstance;
    struct ShaderKeyword;

    // Scene
    class Scene;
    class SceneManager;
    class SceneManagerImpl;
    class BuiltinSceneManager;

    // Component
    class Component;
    class Behaviour;
    class CameraBehaviour;
    class CameraEffectBehaviour;
    class Camera;
    class TransformNode;
    class Transform3D;
    class Renderable;
    class Geometry;
    class SkinnedGeometry;
    class Bone;
    class Skybox;

    // Bound
    class Bound;
    class SphereBound;
    class AabbBound;
    class ObbBound;
    class CapsuleBound;
    class FrustumBound;

    // Light
    class Light;
    class IndirectLight;
    class AmbientLight;
    class LocalLight;
    class DirectionalLight;
    class PointLight;
    class SpotLight;

    // Performance
    class Performance;
    struct FPSStats;
    class FPSCounter;
    
    // Render
    class RenderContext;
    class RenderPipeline;
    class ForwardRenderPipeline;
    class Graphics;
    class GPUProfiler;

    class RenderResource;
    
    struct BlendDesc;
    struct DepthStencilDesc;
    struct RasterizerDesc;
    struct SamplerDesc;

    struct VertexBufferDesc;
    struct IndexBufferDesc;
    struct PixelBufferDesc;
    struct PixelBuffer1DDesc;
    struct PixelBuffer2DDesc;
    struct PixelBuffer3DDesc;
    struct StructuredBufferDesc;

    class BlendState;
    class DepthStencilState;
    class RasterizerState;
    class SamplerState;
    class RenderState;
    class VertexDeclaration;
    class RenderBuffer;
    class VertexBuffer;
    class IndexBuffer;
    class PixelBuffer;
    class PixelBuffer1D;
    class PixelBuffer2D;
    class PixelBuffer3D;
    class PixelBufferCubemap;
    class ConstantBuffer;
    class StructuredBuffer;

    struct VertexAttribute;

    class RenderStateManager;
    class RenderBufferManager;
    class RenderTargetManager;
    
    class RenderTarget;
    class RenderTexture;
    class RenderWindow;
    class NullRenderWindow;
    
    struct Viewport;

    // RHI
    class RHIRenderer;
    class RHIContext;
    class RHIResource;
    class RHIBlendState;
    class RHIDepthStencilState;
    class RHIRasterizerState;
    class RHISamplerState;
    class RHIBuffer;
    class RHIVertexBuffer;
    class RHIIndexBuffer;
    class RHIPixelBuffer1D;
    class RHIPixelBuffer2D;
    class RHIPixelBuffer3D;
    class RHIPixelBufferCubemap;
    class RHIConstantBuffer;
    class RHIStructuredBuffer;
    class RHIQuery;
    class RHIVertexDeclaration;
    class RHIRenderTarget;
    class RHIRenderWindow;
    class RHIRenderTexture;
    class RHIShader;
    class RHIThread;
    class RHICommand;

#if defined(T3D_OS_DESKTOP)
    // 桌面端 Meta 的不完整类型，仅在定义了 T3D_OS_DESKTOP 时可见。
    class Meta;
    class MetaFolder;
    class MetaFile;
    class MetaTxt;
    class MetaBin;
    class MetaDylib;
    class MetaMaterial;
    class MetaTexture;
    class MetaShader;
    class MetaMesh;
    class MetaPrefab;
    class MetaScene;
    class MetaShader;
    class MetaShaderLab;
    class MetaAnimation;
    class MetaSkeleton;
#endif
} // namespace Tiny3D

#endif    /*__T3D_PREREQUISITES_H__*/
