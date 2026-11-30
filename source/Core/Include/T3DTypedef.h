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


#ifndef __T3D_TYPEDEF_H__
#define __T3D_TYPEDEF_H__


#include "T3DPrerequisites.h"


namespace Tiny3D
{
    /**
     * \brief 渲染资源内存驻留位置的前向声明
     * \remarks 定义在 T3DRenderConstant.h：kBoth 为 CPU 与 GPU 各一份，kRAM 仅 CPU，kVRAM 仅 GPU。
     */
    enum class MemoryType : uint32_t;

    /**
     * \brief 把类名展开成 SmartPtr 别名
     * \remarks 宏定义在 T3DSmartPtr.h：classnamePtr 与 classnameSafePtr 都是 SmartPtr<classname>，类型相同。
     *          本文件里每一次 T3D_DECLARE_SMART_PTR 都只做这一展开。
     */
    T3D_DECLARE_SMART_PTR(Object);

    // Kernel
    T3D_DECLARE_SMART_PTR(GameObject);
    T3D_DECLARE_SMART_PTR(SceneObject);
    T3D_DECLARE_SMART_PTR(Plugin);
    T3D_DECLARE_SMART_PTR(Archive);
    T3D_DECLARE_SMART_PTR(ArchiveManager);
    T3D_DECLARE_SMART_PTR(CompositeArchive);

    // Serializer
    T3D_DECLARE_SMART_PTR(Serializer);
    T3D_DECLARE_SMART_PTR(BinSerializer);
    T3D_DECLARE_SMART_PTR(JsonSerializer);
    T3D_DECLARE_SMART_PTR(SerializerManager);
    
    // Image
    T3D_DECLARE_SMART_PTR(ImageCodec);
    T3D_DECLARE_SMART_PTR(ImageCodecBase);

    // Resource
    T3D_DECLARE_SMART_PTR(Resource);
    T3D_DECLARE_SMART_PTR(ResourceManager);
    T3D_DECLARE_SMART_PTR(AssetManager);
    T3D_DECLARE_SMART_PTR(Prefab);
    T3D_DECLARE_SMART_PTR(PrefabManager);
    T3D_DECLARE_SMART_PTR(Dylib);
    T3D_DECLARE_SMART_PTR(DylibManager);
    T3D_DECLARE_SMART_PTR(Material);
    T3D_DECLARE_SMART_PTR(MaterialManager);
    T3D_DECLARE_SMART_PTR(Texture);
    T3D_DECLARE_SMART_PTR(Texture1D);
    T3D_DECLARE_SMART_PTR(Texture1DArray);
    T3D_DECLARE_SMART_PTR(Texture2D);
    T3D_DECLARE_SMART_PTR(Texture2DArray);
    T3D_DECLARE_SMART_PTR(Texture3D);
    T3D_DECLARE_SMART_PTR(Cubemap);
    T3D_DECLARE_SMART_PTR(CubemapArray);
    T3D_DECLARE_SMART_PTR(TextureManager);
    T3D_DECLARE_SMART_PTR(Image);
    T3D_DECLARE_SMART_PTR(ImageManager);
    T3D_DECLARE_SMART_PTR(Shader);
    T3D_DECLARE_SMART_PTR(ShaderManager);
    T3D_DECLARE_SMART_PTR(Mesh);
    T3D_DECLARE_SMART_PTR(MeshManager);
    T3D_DECLARE_SMART_PTR(SubMesh);
    T3D_DECLARE_SMART_PTR(SkinnedMesh);
    T3D_DECLARE_SMART_PTR(Skeleton);
    T3D_DECLARE_SMART_PTR(SkeletonManager);
    T3D_DECLARE_SMART_PTR(SkeletalAnimation);
    T3D_DECLARE_SMART_PTR(AnimationManager);

    // Skeletal Animation
    T3D_DECLARE_SMART_PTR(Keyframe);
    T3D_DECLARE_SMART_PTR(KfTranslation);
    T3D_DECLARE_SMART_PTR(KfOrientation);
    T3D_DECLARE_SMART_PTR(KfScaling);
    T3D_DECLARE_SMART_PTR(AnimationTrack);
    T3D_DECLARE_SMART_PTR(AnimationClip);
    T3D_DECLARE_SMART_PTR(AnimationPlayer);
    T3D_DECLARE_SMART_PTR(AnimationPlayerMgr);

    // Material
    T3D_DECLARE_SMART_PTR(ShaderConstantParam);
    T3D_DECLARE_SMART_PTR(ShaderConstantValue);
    T3D_DECLARE_SMART_PTR(ShaderSamplerParam);
    T3D_DECLARE_SMART_PTR(ShaderSamplerValue);
    T3D_DECLARE_SMART_PTR(ShaderResourceParam);
    T3D_DECLARE_SMART_PTR(Technique);
    T3D_DECLARE_SMART_PTR(Pass);
    T3D_DECLARE_SMART_PTR(ShaderVariant);
    T3D_DECLARE_SMART_PTR(ShaderVariantSet);
    T3D_DECLARE_SMART_PTR(ShaderVariantInstance);
    T3D_DECLARE_SMART_PTR(PassInstance);
    T3D_DECLARE_SMART_PTR(TechniqueInstance);

    // Scene
    T3D_DECLARE_SMART_PTR(Scene);
    T3D_DECLARE_SMART_PTR(SceneManager);
    T3D_DECLARE_SMART_PTR(SceneManagerImpl);
    T3D_DECLARE_SMART_PTR(BuiltinSceneManager);

    // Component
    T3D_DECLARE_SMART_PTR(Component);
    T3D_DECLARE_SMART_PTR(Behaviour);
    T3D_DECLARE_SMART_PTR(CameraBehaviour);
    T3D_DECLARE_SMART_PTR(CameraEffectBehaviour);
    T3D_DECLARE_SMART_PTR(PrefabInstance);
    T3D_DECLARE_SMART_PTR(Camera);
    T3D_DECLARE_SMART_PTR(TransformNode);
    T3D_DECLARE_SMART_PTR(Transform3D);
    T3D_DECLARE_SMART_PTR(Renderable);
    T3D_DECLARE_SMART_PTR(Geometry);
    T3D_DECLARE_SMART_PTR(SkinnedGeometry);
    T3D_DECLARE_SMART_PTR(Bone);
    T3D_DECLARE_SMART_PTR(Skybox);

    // Bound
    T3D_DECLARE_SMART_PTR(Bound);
    T3D_DECLARE_SMART_PTR(SphereBound);
    T3D_DECLARE_SMART_PTR(AabbBound);
    T3D_DECLARE_SMART_PTR(ObbBound);
    T3D_DECLARE_SMART_PTR(CapsuleBound);
    T3D_DECLARE_SMART_PTR(FrustumBound);

    // Light
    T3D_DECLARE_SMART_PTR(Light);
    T3D_DECLARE_SMART_PTR(IndirectLight);
    T3D_DECLARE_SMART_PTR(AmbientLight);
    T3D_DECLARE_SMART_PTR(LocalLight);
    T3D_DECLARE_SMART_PTR(PointLight);
    T3D_DECLARE_SMART_PTR(SpotLight);
    T3D_DECLARE_SMART_PTR(DirectionalLight);

    // Render
    T3D_DECLARE_SMART_PTR(RenderContext);
    T3D_DECLARE_SMART_PTR(RenderPipeline);
    T3D_DECLARE_SMART_PTR(ForwardRenderPipeline);
    T3D_DECLARE_SMART_PTR(GPUProfiler);

    T3D_DECLARE_SMART_PTR(RenderResource);
    
    T3D_DECLARE_SMART_PTR(BlendState);
    T3D_DECLARE_SMART_PTR(DepthStencilState);
    T3D_DECLARE_SMART_PTR(RasterizerState);
    T3D_DECLARE_SMART_PTR(SamplerState);
    T3D_DECLARE_SMART_PTR(RenderState);
    T3D_DECLARE_SMART_PTR(VertexDeclaration);
    T3D_DECLARE_SMART_PTR(RenderBuffer);
    T3D_DECLARE_SMART_PTR(VertexBuffer);
    T3D_DECLARE_SMART_PTR(IndexBuffer);
    T3D_DECLARE_SMART_PTR(PixelBuffer);
    T3D_DECLARE_SMART_PTR(PixelBuffer1D);
    T3D_DECLARE_SMART_PTR(PixelBuffer2D);
    T3D_DECLARE_SMART_PTR(PixelBuffer3D);
    T3D_DECLARE_SMART_PTR(PixelBufferCubemap);
    T3D_DECLARE_SMART_PTR(ConstantBuffer);
    T3D_DECLARE_SMART_PTR(StructuredBuffer);
    
    T3D_DECLARE_SMART_PTR(RenderStateManager);
    T3D_DECLARE_SMART_PTR(RenderBufferManager);
    T3D_DECLARE_SMART_PTR(RenderTargetManager);

    T3D_DECLARE_SMART_PTR(RenderTarget);
    T3D_DECLARE_SMART_PTR(RenderTexture);
    T3D_DECLARE_SMART_PTR(RenderWindow);
    T3D_DECLARE_SMART_PTR(NullRenderWindow);

    // RHI
    T3D_DECLARE_SMART_PTR(RHIRenderer);
    T3D_DECLARE_SMART_PTR(UISystem);
    T3D_DECLARE_SMART_PTR(RHIContext);
    T3D_DECLARE_SMART_PTR(RHIResource);
    T3D_DECLARE_SMART_PTR(RHIBlendState);
    T3D_DECLARE_SMART_PTR(RHIDepthStencilState);
    T3D_DECLARE_SMART_PTR(RHIRasterizerState);
    T3D_DECLARE_SMART_PTR(RHISamplerState);
    T3D_DECLARE_SMART_PTR(RHIBuffer);
    T3D_DECLARE_SMART_PTR(RHIVertexBuffer);
    T3D_DECLARE_SMART_PTR(RHIIndexBuffer);
    T3D_DECLARE_SMART_PTR(RHIPixelBuffer1D);
    T3D_DECLARE_SMART_PTR(RHIPixelBuffer2D);
    T3D_DECLARE_SMART_PTR(RHIPixelBuffer3D);
    T3D_DECLARE_SMART_PTR(RHIPixelBufferCubemap);
    T3D_DECLARE_SMART_PTR(RHIConstantBuffer);
    T3D_DECLARE_SMART_PTR(RHIStructuredBuffer);
    T3D_DECLARE_SMART_PTR(RHIQuery);
    T3D_DECLARE_SMART_PTR(RHIVertexDeclaration);
    T3D_DECLARE_SMART_PTR(RHIRenderTarget);
    T3D_DECLARE_SMART_PTR(RHIRenderWindow);
    T3D_DECLARE_SMART_PTR(RHIRenderTexture);
    T3D_DECLARE_SMART_PTR(RHIShader);
    T3D_DECLARE_SMART_PTR(RHIThread);
    T3D_DECLARE_SMART_PTR(RHICommand);

#if defined(T3D_OS_DESKTOP)
    T3D_DECLARE_SMART_PTR(Meta);
    T3D_DECLARE_SMART_PTR(MetaFolder);
    T3D_DECLARE_SMART_PTR(MetaFile);
    T3D_DECLARE_SMART_PTR(MetaTxt);
    T3D_DECLARE_SMART_PTR(MetaBin);
    T3D_DECLARE_SMART_PTR(MetaDylib);
    T3D_DECLARE_SMART_PTR(MetaMaterial);
    T3D_DECLARE_SMART_PTR(MetaTexture);
    T3D_DECLARE_SMART_PTR(MetaShader);
    T3D_DECLARE_SMART_PTR(MetaMesh);
    T3D_DECLARE_SMART_PTR(MetaPrefab);
    T3D_DECLARE_SMART_PTR(MetaScene);
    T3D_DECLARE_SMART_PTR(MetaShader);
    T3D_DECLARE_SMART_PTR(MetaShaderLab);
    T3D_DECLARE_SMART_PTR(MetaAnimation);
    T3D_DECLARE_SMART_PTR(MetaSkeleton);
#endif
    

    /// 以渲染器名为键的 RHIRendererPtr 映射。Agent 按 RHIRenderer::getName 登记和查找
    using RHIRenderers = TMap<String, RHIRendererPtr>;
    /// RHIRenderers 的 iterator
    using RHIRenderersItr = RHIRenderers::iterator;
    /// RHIRenderers 的 const_iterator
    using RHIRenderersConstItr = RHIRenderers::const_iterator;
    /// RHIRenderers 的 value_type
    using RHIRenderersValue = RHIRenderers::value_type;

    /// bool 数组。ShaderVariantInstance 用它读写布尔常量数组
    using BoolArray = TArray<bool>;
    /// int32_t 数组。ShaderVariantInstance 用它读写整数常量数组
    using IntArray = TArray<int32_t>;
    /// float32_t 数组。ShaderVariantInstance 用它读写浮点常量数组
    using FloatArray = TArray<float32_t>;
    /// ColorRGBA 数组。ShaderVariantInstance 与前向管线的光源批数据都使用它
    using ColorArray = TArray<ColorRGBA>;
    /// Vector4f 数组。ShaderVariantInstance 与前向管线的光源批数据都使用它
    using Vector4Array = TArray<Vector4f>;
    /// Matrix4 数组。ShaderVariantInstance 的矩阵常量，以及蒙皮矩阵列表使用它
    using Matrix4Array = TArray<Matrix4>;
    
    /// Technique 持有的 Pass 列表
    using Passes = TList<PassPtr>;
    /// 以 Pass::getLightMode() 为键的 PassInstancePtr 表。TechniqueInstance 创建实例时写入
    using PassInstances = TUnorderedMap<uint32_t, PassInstancePtr>;

    /// ShaderKeyword 列表
    using ShaderKeywords = TList<ShaderKeyword>;
    /// 以 ShaderKeyword 为键的 ShaderVariantPtr 映射
    using ShaderVariants = TMap<ShaderKeyword, ShaderVariantPtr>;
    /// ShaderVariants 的 value_type
    using ShaderVariantsValue = ShaderVariants::value_type;
    /**
     * \brief 以 ShaderKeyword 为键的 ShaderVariantSetPtr 映射
     * \remarks Pass 按着色阶段各保存一份。ShaderVariantSet 内部再按 SHADER_LANGUAGE 存放变体，
     *          getActiveVariant 取当前渲染后端对应的那一份。
     */
    using ShaderVariantSets = TMap<ShaderKeyword, ShaderVariantSetPtr>;
    /// ShaderVariantSets 的 value_type
    using ShaderVariantSetsValue = ShaderVariantSets::value_type;
    
    /// Technique 与 Pass 上的字符串到字符串标签表
    using ShaderLabTags = TMap<String, String>;
    /// ShaderLabTags 的 value_type
    using ShaderLabTagsValue = ShaderLabTags::value_type;

    /// 以 String 为键的 ShaderConstantParamPtr 表，由 ShaderVariant 持有
    using ShaderConstantParams = TUnorderedMap<String, ShaderConstantParamPtr>;
    /// 以 String 为键的 ShaderConstantValuePtr 表。Shader 与 Material 都持有一份
    using ShaderConstantValues = TUnorderedMap<String, ShaderConstantValuePtr>;
    /// 以 String 为键的 ShaderSamplerParamPtr 表。Shader 与 ShaderVariant 持有
    using ShaderSamplerParams = TUnorderedMap<String, ShaderSamplerParamPtr>;
    /// 以 String 为键的 ShaderSamplerValuePtr 表，由 Material 持有
    using ShaderSamplerValues = TUnorderedMap<String, ShaderSamplerValuePtr>;
    /// 以 String 为键的 ShaderResourceParamPtr 表，由 ShaderVariant 持有
    using ShaderResourceParams = TUnorderedMap<String, ShaderResourceParamPtr>;

    /// 常量缓冲的 CPU 侧字节块数组，元素为 System 的 Buffer。ShaderVariantInstance 用它存放可读写的常量数据
    using ConstBuffers = TArray<Buffer>;
    /// TexturePtr 数组。ShaderVariantInstance 用它存放引擎层纹理
    using Textures = TArray<TexturePtr>;

    /// GameObjectPtr 列表
    using GameObjectList = TList<GameObjectPtr>;
    /// 以 Camera::getOrder() 为键的多重映射。Scene::addCamera 按该顺序登记，同一 order 可以有多台相机
    using CameraList = TMultimap<uint32_t, Camera *>;

    /// 顶点属性数组。Mesh 保存它，并交给 RenderBufferManager::addVertexDeclaration 生成顶点声明
    using VertexAttributes = TArray<VertexAttribute>;
    /// 顶点缓冲智能指针数组。RHIContext::setVertexBuffers 从 startSlot 起按该数组绑定
    using VertexBuffers = TArray<VertexBufferPtr>;

    /// 以子网格名为键的 SubMeshPtr 映射。Mesh 按名字查找
    using SubMeshes = TMap<String, SubMeshPtr>;
    /**
     * \brief 网格各顶点流的 CPU 侧字节块，元素为 System 的 Buffer
     * \note Mesh 析构和 setVertices 只有在对应顶点缓冲不持有同一 Data 指针时才 release。
     *       不能假定本数组与 GPU 顶点缓冲等长。
     */
    using Vertices = TArray<Buffer>;
    /// 与顶点缓冲槽位对应的 stride 数组，元素为 uint32_t。RHIContext::setVertexBuffers 同时接收它
    using VertexStrides = TArray<uint32_t>;
    /// 与顶点缓冲槽位对应的 offset 数组，元素为 uint32_t。RHIContext::setVertexBuffers 同时接收它
    using VertexOffsets = TArray<uint32_t>;

    /// 像素缓冲智能指针数组。各阶段的 set*PixelBuffers 从 startSlot 起绑定
    using PixelBuffers = TArray<PixelBufferPtr>;
    /// GPU 常量缓冲智能指针数组。各阶段的 set*ConstantBuffers 从 startSlot 起绑定
    using ConstantBuffers = TArray<ConstantBufferPtr>;
    /// 采样器状态智能指针数组。各阶段的 set*Samplers 从 startSlot 起绑定
    using Samplers = TArray<SamplerStatePtr>;

    /**
     * \brief 只读着色器缓冲绑定数组，元素为 RenderBufferPtr
     * \remarks set*StructuredBuffers 接受 StructuredBuffer，或带 kGPUShaderResource 的
     *          VertexBuffer / IndexBuffer。元素为 nullptr 表示解绑该槽。
     */
    using ShaderResourceBuffers = TArray<RenderBufferPtr>;
    /// ShaderResourceBuffers 的别名，类型相同
    using StructuredBuffers = ShaderResourceBuffers;
    /**
     * \brief CS 无序访问绑定数组，元素为 RenderBufferPtr
     * \remarks setCSUnorderedAccessBuffers 接受像素缓冲、结构化缓冲，或带 kGPUUnorderedAccess 的顶点缓冲。
     *          元素为 nullptr 表示解绑该槽。uavBarrier 也接收该数组。
     */
    using UnorderedAccessBuffers = TArray<RenderBufferPtr>;
    /**
     * \brief 与 UAV 绑定配套的初始计数，元素为 uint32_t
     * \remarks kKeepUAVCounter（0xFFFFFFFF）表示不修改当前计数。
     *          setCSUnorderedAccessBuffers 要求长度为 0 或与 buffers 等长；
     *          长度为 0 时等价于全部保持当前计数。
     */
    using UAVInitialCounts = TArray<uint32_t>;

    /// RenderTexture 裸指针数组。RenderTarget::create 把它当作颜色附件列表
    using RenderTextures = TArray<RenderTexture*>;

    /// 平移关键帧数组，元素为 KfTranslationPtr。AnimationTrack 持有它
    using TranslationTrack = TArray<KfTranslationPtr>;
    /// 旋转关键帧数组，元素为 KfOrientationPtr。AnimationTrack 持有它
    using OrientationTrack = TArray<KfOrientationPtr>;
    /// 缩放关键帧数组，元素为 KfScalingPtr。AnimationTrack 持有它
    using ScalingTrack = TArray<KfScalingPtr>;
    /// 以骨骼名为键的 AnimationTrackPtr 映射。AnimationClip 持有它；导入器按骨骼名写入
    using AnimationTracks = TMap<String, AnimationTrackPtr>;
    /// 以剪辑名为键的 AnimationClipPtr 映射。SkeletalAnimation 持有它，AnimationPlayer 按剪辑名查找
    using AnimationClips = TMap<String, AnimationClipPtr>;
    /**
     * \brief 骨骼名到 GameObject 裸指针的哈希表
     * \remarks SkinnedGeometry::populateAllChildren 遍历克隆出的骨骼子树，
     *          把带 Bone 组件的节点按 GameObject 名写入。
     */
    using BoneGameObjectsMap = TUnorderedMap<String, GameObject*>;
    /**
     * \brief 按模板骨骼子树深度优先顺序排列的 GameObject 裸指针数组
     * \remarks 下标与骨骼索引一致。AnimationPlayer 按该顺序采样姿势并写回 Transform3D。
     */
    using BoneGameObjects = TArray<GameObject*>;

    /**
     * \brief 以 UUID 为键的 GameObjectPtr 哈希表
     * \remarks 哈希与相等比较分别是 UUIDHash、UUIDEqual。
     *          Prefab::instantiate 用 GameObject::collectHierarchy 收集后逐个加入场景。
     */
    using GameObjects = TUnorderedMap<UUID, GameObjectPtr, UUIDHash, UUIDEqual>;
    /**
     * \brief AnimationPlayerMgr 的播放器表
     * \remarks 键是 AnimationPlayer*，值是指向同一播放器的 AnimationPlayerPtr。
     *          登记与查找都用这个裸指针。
     */
    using AnimationPlayers = TUnorderedMap<AnimationPlayer*, AnimationPlayerPtr>;
}


#endif  /*__T3D_TYPEDEF_H__*/
