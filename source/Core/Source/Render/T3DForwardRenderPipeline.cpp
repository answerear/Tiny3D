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


#include "Render/T3DForwardRenderPipeline.h"
#include "Kernel/T3DAgent.h"
#include "UI/T3DUISystem.h"
#include "Behaviour/T3DCameraBehaviour.h"
#include "Behaviour/T3DCameraEffectBehaviour.h"
#include "Material/T3DTechniqueInstance.h"
#include "Material/T3DTechnique.h"
#include "Material/T3DPass.h"
#include "Material/T3DPassInstance.h"
#include "Material/T3DShaderVariantInstance.h"
#include "Component/T3DCamera.h"
#include "Light/T3DLight.h"
#include "Component/T3DRenderable.h"
#include "Component/T3DGeometry.h"
#include "Component/T3DSkinnedGeometry.h"
#include "Component/T3DSkybox.h"
#include "Component/T3DTransform3D.h"
#include "Resource/T3DMesh.h"
#include "Resource/T3DSubMesh.h"
#include "Bound/T3DBound.h"
#include "Bound/T3DSphereBound.h"
#include "Bound/T3DAabbBound.h"
#include "Bound/T3DObbBound.h"
#include "Bound/T3DCapsuleBound.h"
#include "Bound/T3DFrustumBound.h"
#include "Kernel/T3DGameObject.h"
#include "Render/T3DRenderTarget.h"
#include "Render/T3DRenderTexture.h"
#include "RHI/T3DRHIContext.h"
#include "RHI/T3DRHICapabilities.h"
#include "Resource/T3DScene.h"
#include "Resource/T3DMaterial.h"
#include "Render/T3DVertexBuffer.h"
#include "Render/T3DIndexBuffer.h"
#include "Render/T3DConstantBuffer.h"
#include "Render/T3DVertexDeclaration.h"
#include "Render/T3DRenderResourceManager.h"
#include "Render/T3DRenderState.h"
#include "Render/T3DRasterizerState.h"
#include "Render/T3DBlendState.h"
#include "Render/T3DDepthStencilState.h"
#include "Light/T3DAmbientLight.h"
#include "Light/T3DDirectionalLight.h"
#include "Light/T3DPointLight.h"
#include "Light/T3DSpotLight.h"
#include "Resource/T3DTextureManager.h"
#include "Render/T3DPixelBuffer.h"
#include "Render/T3DStructuredBuffer.h"
#include "Render/T3DRenderWindow.h"
#include "Resource/T3DShader.h"
#include "Resource/T3DShaderManager.h"
#include "Material/T3DShaderKeyword.h"
#include "Material/T3DShaderVariant.h"
#include "RHI/T3DRHIRenderer.h"
#include "T3DErrorDef.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <string>


namespace Tiny3D
{
    namespace
    {
        const char *kOITFullscreenVSHLSL = R"(
float4 main(float3 position : POSITION) : SV_POSITION
{
    return float4(position.xy, 0.0f, 1.0f);
}
)";

        const char *kOITClearPSHLSL = R"(
RWTexture2D<uint> gHeads : register(u1);
float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    gHeads[uint2(position.xy)] = 0xFFFFFFFFu;
    return float4(0.0f, 0.0f, 0.0f, 0.0f);
}
)";

        const char *kOITResolvePSHLSL = R"(
struct OITNode
{
    uint color;
    float depth;
    uint next;
    uint pad;
};
static const uint kOITEnd = 0xFFFFFFFFu;
RWTexture2D<uint> gHeads : register(u1);
RWStructuredBuffer<OITNode> gNodes : register(u2);
float4 unpackColor(uint c)
{
    return float4(c & 0xFFu, (c >> 8) & 0xFFu, (c >> 16) & 0xFFu, c >> 24) / 255.0f;
}
float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    uint index = gHeads[uint2(position.xy)];
    if (index == kOITEnd)
        discard;

    uint colors[16];
    float depths[16];
    uint count = 0;
    [loop] while (index != kOITEnd && count < 16)
    {
        OITNode node = gNodes[index];
        colors[count] = node.color;
        depths[count] = node.depth;
        ++count;
        index = node.next;
    }

    // Insertion sort, farthest first (standard [0, 1] depth: larger depth is farther)
    [loop] for (uint i = 1; i < count; ++i)
    {
        uint c = colors[i];
        float d = depths[i];
        int j = int(i) - 1;
        [loop] while (j >= 0)
        {
            if (depths[j] >= d)
                break;
            colors[j + 1] = colors[j];
            depths[j + 1] = depths[j];
            --j;
        }
        colors[j + 1] = c;
        depths[j + 1] = d;
    }

    float3 color = float3(0.0f, 0.0f, 0.0f);
    float transmit = 1.0f;
    [loop] for (uint k = 0; k < count; ++k)
    {
        float4 c = unpackColor(colors[k]);
        color = lerp(color, c.rgb, c.a);
        transmit *= 1.0f - c.a;
    }
    return float4(color, transmit);
}
)";

        const char *kOITResolveReversedZPSHLSL = R"(
struct OITNode
{
    uint color;
    float depth;
    uint next;
    uint pad;
};
static const uint kOITEnd = 0xFFFFFFFFu;
RWTexture2D<uint> gHeads : register(u1);
RWStructuredBuffer<OITNode> gNodes : register(u2);
float4 unpackColor(uint c)
{
    return float4(c & 0xFFu, (c >> 8) & 0xFFu, (c >> 16) & 0xFFu, c >> 24) / 255.0f;
}
float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    uint index = gHeads[uint2(position.xy)];
    if (index == kOITEnd)
        discard;

    uint colors[16];
    float depths[16];
    uint count = 0;
    [loop] while (index != kOITEnd && count < 16)
    {
        OITNode node = gNodes[index];
        colors[count] = node.color;
        depths[count] = node.depth;
        ++count;
        index = node.next;
    }

    // Insertion sort, farthest first (Reversed-Z [0, 1] depth: smaller depth is farther)
    [loop] for (uint i = 1; i < count; ++i)
    {
        uint c = colors[i];
        float d = depths[i];
        int j = int(i) - 1;
        [loop] while (j >= 0)
        {
            if (depths[j] <= d)
                break;
            colors[j + 1] = colors[j];
            depths[j + 1] = depths[j];
            --j;
        }
        colors[j + 1] = c;
        depths[j + 1] = d;
    }

    float3 color = float3(0.0f, 0.0f, 0.0f);
    float transmit = 1.0f;
    [loop] for (uint k = 0; k < count; ++k)
    {
        float4 c = unpackColor(colors[k]);
        color = lerp(color, c.rgb, c.a);
        transmit *= 1.0f - c.a;
    }
    return float4(color, transmit);
}
)";

        const char *kOITFullscreenVSGL = R"(#version 430
layout(location = 0) in vec3 in_var_POSITION;
void main()
{
    gl_Position = vec4(in_var_POSITION.xy, 0.0, 1.0);
}
)";

        const char *kOITClearPSGL = R"(#version 430
layout(r32ui, binding = 1) uniform writeonly uimage2D gHeads;
layout(location = 0) out vec4 out_var_SV_Target;
void main()
{
    imageStore(gHeads, ivec2(gl_FragCoord.xy), uvec4(0xFFFFFFFFu));
    out_var_SV_Target = vec4(0.0);
}
)";

        const char *kOITResolvePSGL = R"(#version 430
struct OITNode
{
    uint color;
    float depth;
    uint next;
    uint pad;
};
const uint kOITEnd = 0xFFFFFFFFu;
layout(r32ui, binding = 1) uniform readonly uimage2D gHeads;
layout(std430, binding = 2) readonly buffer OITNodes
{
    OITNode gNodes[];
};
layout(location = 0) out vec4 out_var_SV_Target;
void main()
{
    uint index = imageLoad(gHeads, ivec2(gl_FragCoord.xy)).r;
    if (index == kOITEnd)
    {
        discard;
    }

    uint colors[16];
    float depths[16];
    int count = 0;
    while (index != kOITEnd && count < 16)
    {
        colors[count] = gNodes[index].color;
        depths[count] = gNodes[index].depth;
        ++count;
        index = gNodes[index].next;
    }

    for (int i = 1; i < count; ++i)
    {
        uint c = colors[i];
        float d = depths[i];
        int j = i - 1;
        while (j >= 0 && depths[j] < d)
        {
            colors[j + 1] = colors[j];
            depths[j + 1] = depths[j];
            --j;
        }
        colors[j + 1] = c;
        depths[j + 1] = d;
    }

    vec3 color = vec3(0.0);
    float transmit = 1.0;
    for (int k = 0; k < count; ++k)
    {
        vec4 c = unpackUnorm4x8(colors[k]);
        color = mix(color, c.rgb, c.a);
        transmit *= 1.0 - c.a;
    }
    out_var_SV_Target = vec4(color, transmit);
}
)";

        const char *kOITResolveReversedZPSGL = R"(#version 430
struct OITNode
{
    uint color;
    float depth;
    uint next;
    uint pad;
};
const uint kOITEnd = 0xFFFFFFFFu;
layout(r32ui, binding = 1) uniform readonly uimage2D gHeads;
layout(std430, binding = 2) readonly buffer OITNodes
{
    OITNode gNodes[];
};
layout(location = 0) out vec4 out_var_SV_Target;
void main()
{
    uint index = imageLoad(gHeads, ivec2(gl_FragCoord.xy)).r;
    if (index == kOITEnd)
    {
        discard;
    }

    uint colors[16];
    float depths[16];
    int count = 0;
    while (index != kOITEnd && count < 16)
    {
        colors[count] = gNodes[index].color;
        depths[count] = gNodes[index].depth;
        ++count;
        index = gNodes[index].next;
    }

    for (int i = 1; i < count; ++i)
    {
        uint c = colors[i];
        float d = depths[i];
        int j = i - 1;
        while (j >= 0 && depths[j] > d)
        {
            colors[j + 1] = colors[j];
            depths[j + 1] = depths[j];
            --j;
        }
        colors[j + 1] = c;
        depths[j + 1] = d;
    }

    vec3 color = vec3(0.0);
    float transmit = 1.0;
    for (int k = 0; k < count; ++k)
    {
        vec4 c = unpackUnorm4x8(colors[k]);
        color = mix(color, c.rgb, c.a);
        transmit *= 1.0 - c.a;
    }
    out_var_SV_Target = vec4(color, transmit);
}
)";

        ShaderVariantPtr compileBuiltinOITShader(const char *nameSuffix, SHADER_STAGE stage,
            const char *hlsl, const char *gl, ShaderPtr &outDummyShader)
        {
            outDummyShader = nullptr;
            RHIRendererPtr renderer = (Agent::getInstancePtr() != nullptr) ? T3D_AGENT.getActiveRHIRenderer() : nullptr;
            if (renderer == nullptr)
            {
                return nullptr;
            }

            const String &rendererName = renderer->getName();
            const char *code = nullptr;
            if (rendererName == RHIRenderer::DIRECT3D11)
            {
                code = hlsl;
            }
            else if (rendererName == RHIRenderer::OPENGL4)
            {
                code = gl;
            }
            if (code == nullptr)
            {
                return nullptr;
            }

            ShaderKeyword keyword;
            keyword.addKeyword("");
            keyword.generate();

            ShaderVariantPtr variant = ShaderVariant::create(std::move(keyword), code, strlen(code));
            if (variant == nullptr)
            {
                return nullptr;
            }
            variant->setShaderStage(stage);
            variant->setLanguage(renderer->getShadingLanguage());

            static uint32_t sCounter = 0;
            const String name = String("T3DOITBuiltin_") + nameSuffix + "_" + std::to_string(++sCounter);
            ShaderPtr shader = T3D_SHADER_MGR.createShader("Hidden-" + name);
            TechniquePtr tech = Technique::create(name);
            PassPtr pass = Pass::create(name);
            if (shader == nullptr || tech == nullptr || pass == nullptr
                || !tech->addPass(pass) || !shader->addTechnique(tech))
            {
                return nullptr;
            }
            variant->setPass(pass);

            TResult ret = variant->compile();
            if (T3D_SUCCEEDED(ret))
            {
                ret = variant->reflect();
            }
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_RENDER, "ForwardRenderPipeline : failed to build OIT shader %s [%d]", name.c_str(), ret);
                return nullptr;
            }

            outDummyShader = shader;
            return variant;
        }
    }

    //--------------------------------------------------------------------------

    ForwardRenderPipelinePtr ForwardRenderPipeline::create()
    {
        return T3D_NEW ForwardRenderPipeline();
    }

    //--------------------------------------------------------------------------

    TResult ForwardRenderPipeline::init()
    {
        RenderTexturePtr shadowMap = T3D_TEXTURE_MGR.createRenderTexture("__@$ShadowMap$@__", 2048, 2048, PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, true);
        if (shadowMap == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "Failed to create shadow map !");
            return T3D_ERR_RENDER_CRATE_SHADOWMAP;
        }

        RenderTexture *colorRT = nullptr;
        mShadowMapRT = RenderTarget::create(colorRT, shadowMap);
        SamplerDesc samplerDesc;
        samplerDesc.MinFilter = FilterOptions::kLinear;
        samplerDesc.MagFilter = FilterOptions::kLinear;
        samplerDesc.MipFilter = FilterOptions::kNone;
        samplerDesc.AddressU = TextureAddressMode::kBorder;
        samplerDesc.AddressV = TextureAddressMode::kBorder;
        samplerDesc.AddressW = TextureAddressMode::kBorder;
        samplerDesc.CompareFunc = CompareFunction::kLessEqual;
        samplerDesc.IsComparison = true;
        shadowMap->setSamplerDesc(samplerDesc);

        return mOcclusionCuller.init();
    }
    
    //--------------------------------------------------------------------------

    void ForwardRenderPipeline::destroy()
    {
        mOcclusionCuller.destroy();

        mTmpUniqueRenderables.clear();
        mTmpUniqueRenderables.shrink_to_fit();
        mTmpOcProxyCandidates.clear();
        mTmpOcProxyCandidates.shrink_to_fit();
        mTmpSeenRenderables.clear();
        mTmpSeenOcCandidates.clear();
        mTmpVSConstantBuffers.clear();
        mTmpVSConstantBuffers.shrink_to_fit();
        mTmpVSConstantBufferRanges.clear();
        mTmpVSConstantBufferRanges.shrink_to_fit();

        if (mShadowMapRT != nullptr)
        {
            mShadowMapRT->releaseAllResources();
            mShadowMapRT = nullptr;
        }

        mSceneSkybox = nullptr;
        mSkyboxVB = nullptr;
        mSkyboxVertexDecl = nullptr;
        mSkyboxVertexDeclShader = nullptr;
        mPostProcessVertexDecl = nullptr;
        mPostProcessVertexDeclShader = nullptr;
        mPreparedGroups.clear();
        mBatchVBPool.clear();
        mBatchVBPool.shrink_to_fit();
        mBatchIBPool.clear();
        mBatchIBPool.shrink_to_fit();
        mBatchPoolUsedCount = 0;
        mBatchCPUertices.clear();
        mBatchCPUertices.shrink_to_fit();
        mBatchCPUIndices.clear();
        mBatchCPUIndices.shrink_to_fit();
        mTransparentItems.clear();
        mTransparentItems.shrink_to_fit();
        clearTempRTPool();
        clearOITResources();
    }

    //--------------------------------------------------------------------------

    TResult ForwardRenderPipeline::addRenderable(Camera *camera, Renderable *renderable)
    {
        auto itCamera = mRenderQueue.find(camera);
        if (itCamera == mRenderQueue.end())
        {
            RenderQueue q;
            const auto rval = mRenderQueue.emplace(camera, q);
            itCamera = rval.first;
        }

        Material *material = renderable->getMaterial();
        if (material == nullptr || material->getCurrentTechnique() == nullptr)
        {
            return T3D_OK;
        }
        const uint32_t queue = material->getCurrentTechnique()->getTechnique()->getRenderQueue();

        // 仅不透明队列尝试退回共享材质以合批；透明队列始终保留实例材质，避免丢失实例 BlendConstant 等参数
        const bool batchEnabled = (isDynamicBatchEnabled()
            || (Agent::getInstancePtr() != nullptr && T3D_AGENT.getSettings().renderSettings.enableDynamicBatch))
            && (camera == nullptr || !camera->isOcclusionCullingEnabled());
        if (batchEnabled && queue < ShaderLab::kBuiltinQueueTransparent)
        {
            Material *sharedMaterial = renderable->getSharedMaterial();
            if (sharedMaterial != nullptr && sharedMaterial->getCurrentTechnique() != nullptr)
            {
                material = sharedMaterial;
            }
        }

        if (camera != nullptr && camera->isOcclusionCullingEnabled()
            && queue >= ShaderLab::kBuiltinQueueGeometry && queue < ShaderLab::kBuiltinQueueTransparent)
        {
            mOcclusionCuller.markFrustumVisible(camera, renderable);
        }

        auto itr = itCamera->second.find(queue);

        if (itr == itCamera->second.end())
        {
            // 没有对应的渲染队列
            RenderGroup group;
            Renderables renderables;
            renderables.emplace_back(renderable);
            group.emplace(material, renderables);
            itCamera->second.emplace(queue, group);
        }
        else
        {
            // 已经存在对应的渲染队列
            auto it = itr->second.find(material);

            if (it == itr->second.end())
            {
                // 没有对应的材质
                Renderables renderables;
                renderables.emplace_back(renderable);
                itr->second.emplace(material, renderables);
            }
            else
            {
                // 已有材质，合并 draw call
                it->second.emplace_back(renderable);
            }
        }
        
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult ForwardRenderPipeline::removeRenderable(Renderable *renderable)
    {
        if (renderable == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        for (auto itCam = mRenderQueue.begin(); itCam != mRenderQueue.end(); ++itCam)
        {
            RenderQueue &queueMap = itCam->second;
            for (auto itQueue = queueMap.begin(); itQueue != queueMap.end(); )
            {
                RenderGroup &groupMap = itQueue->second;
                for (auto itGroup = groupMap.begin(); itGroup != groupMap.end(); )
                {
                    Renderables &list = itGroup->second;
                    list.remove(renderable);
                    if (list.empty())
                    {
                        itGroup = groupMap.erase(itGroup);
                    }
                    else
                    {
                        ++itGroup;
                    }
                }

                if (groupMap.empty())
                {
                    itQueue = queueMap.erase(itQueue);
                }
                else
                {
                    ++itQueue;
                }
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult ForwardRenderPipeline::addLight(Light *light)
    {
        if (light == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "Invalid light when adding light !");
            return T3D_ERR_INVALID_PARAM;
        }
        
        const auto itr = mLights.find(light->getUUID());
        if (itr != mLights.end())
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "Light in game object [%s] already exists when adding light !", light->getGameObject()->getName().c_str());
            return T3D_ERR_DUPLICATED_ITEM;
        }

        mLights.emplace(light->getUUID(), light);
        mOrderedLights.push_back(light);

        
        if (mImportantDirLight == nullptr)
        {
            if (light->getLightType() == LightType::kDirectional)
            {
                // 取第一个方向光作为重要方向光，以产生阴影
                mImportantDirLight = static_cast<DirectionalLight*>(light);
            }
        }
        
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult ForwardRenderPipeline::removeLight(Light *light)
    {
        if (light == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "Invalid light when removing light !");
            return T3D_ERR_INVALID_PARAM;
        }

        const auto itr = mLights.find(light->getUUID());
        if (itr == mLights.end())
        {
            return T3D_ERR_NOT_FOUND;
        }
        
        mLights.erase(itr);
        mOrderedLights.erase(std::remove(mOrderedLights.begin(), mOrderedLights.end(), light), mOrderedLights.end());
        
        return T3D_OK;
    }
    
    //--------------------------------------------------------------------------

    TResult ForwardRenderPipeline::cull(Scene *scene)
    {
        if (scene == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }
        
        mCameras.clear();
        mRenderQueue.clear();
        mLights.clear();
        mOrderedLights.clear();
        mLightBatches.clear();
        mFrameStats = FrameStats {};

        mOcclusionCuller.beginFrame();

        mImportantDirLight = nullptr;
        mSceneSkybox = nullptr;

        GameObjectPtr go;
        
#if defined (T3D_EDITOR)
        mEditorCamera = scene->getEditorCamera();
        mEditorDrawMode = static_cast<uint32_t>(SceneDrawMode::kShaded);
        if (EditorScene::getInstancePtr() != nullptr)
        {
            mEditorDrawMode = static_cast<uint32_t>(EditorScene::getInstance().getDrawMode());
        }

        Camera *camera = mEditorCamera;
        if (camera != nullptr && camera->getGameObject() != nullptr)
        {
            FrustumBound *frustum = camera->getGameObject()->getComponent<FrustumBound>();
            if (frustum != nullptr && frustum->isEnabled())
            {
                frustum->syncFromCamera();
            }
        }
        mCameras.emplace_back(camera);
        go = scene->getEditorGameObject();
        go->frustumCulling(camera, this);
#endif

        go = scene->getRootGameObject();

        if (go == nullptr)
        {
            return T3D_OK;
        }

        // 场景根节点上的 Skybox 充当全局天空盒（对标 RenderSettings.skybox）
        mSceneSkybox = go->getComponent<Skybox>();

        for (auto item : scene->getCameras())
        {
            // 相机是登记在场景的相机表里的，不参与场景树遍历，所属对象的 active
            // 因此不会被自动裁掉，需要在这里连同组件开关一起判断
            Camera * const sceneCamera = item.second;
            GameObject * const owner = sceneCamera->getGameObject();

            if (!sceneCamera->isEnabled()
                || (owner != nullptr && !owner->isActiveInHierarchy()))
            {
                continue;
            }

            mCameras.emplace_back(sceneCamera);

            uint32_t cullingMask = sceneCamera->getCullingMask();
            uint32_t cameraMask = go->getCameraMask();
            if (cullingMask & cameraMask)
            {
                if (owner != nullptr)
                {
                    FrustumBound *frustum = owner->getComponent<FrustumBound>();
                    if (frustum != nullptr && frustum->isEnabled())
                    {
                        frustum->syncFromCamera();
                    }
                }
                go->frustumCulling(sceneCamera, this);
            }
        }

        // 光源与相机无关，整个场景只收集一次。放在循环外，这样首台相机被禁用、
        // 乃至场景里一台相机都没有时，光源列表依然是完整的
        go->setupLights(this);
        buildLightBatches();
        setupBatch();
        mOcclusionCuller.pruneStaleStates();

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    ForwardRenderPipeline::Section::Section(RHIContext *ctx, GPUProfiler *profiler, const String &name)
        : mContext(ctx)
        , mProfiler(profiler)
    {
        T3D_RHI_DEBUG_GROUP_BEGIN(mContext, name);
        if (mProfiler != nullptr)
        {
            mProfiler->beginScope(mContext, name);
        }
    }

    //--------------------------------------------------------------------------

    ForwardRenderPipeline::Section::~Section()
    {
        if (mProfiler != nullptr)
        {
            mProfiler->endScope(mContext);
        }
        T3D_RHI_DEBUG_GROUP_END(mContext);
    }

    //--------------------------------------------------------------------------

    void ForwardRenderPipeline::enableGPUProfiling(bool enabled)
    {
        if (enabled && mGPUProfiler == nullptr)
        {
            mGPUProfiler = GPUProfiler::create();
        }
        mGPUProfilingEnabled = enabled;
    }

    //--------------------------------------------------------------------------

    GPUProfiler *ForwardRenderPipeline::getGPUProfiler() const
    {
        return activeProfiler();
    }

    //--------------------------------------------------------------------------

    TResult ForwardRenderPipeline::render(RHIContext *ctx)
    {
        ++mOITFrameCounter;

        GPUProfiler *profiler = activeProfiler();
        if (profiler != nullptr)
        {
            profiler->beginFrame(ctx);
        }

        prepareFrameRingConstantBuffer(ctx);

        TResult ret = T3D_OK;
        for (const auto &camera : mCameras)
        {
            const GameObject *go = camera->getGameObject();
            Section cameraSection(ctx, profiler, (go != nullptr && !go->getName().empty()) ? "Camera " + go->getName() : String("Camera"));

#if defined(T3D_EDITOR)
            const bool skipShadow = (camera == mEditorCamera
                && mEditorDrawMode == static_cast<uint32_t>(SceneDrawMode::kWireframe));
            if (!skipShadow)
#endif
            {
                // 渲染阴影贴图
                Section shadowSection(ctx, profiler, "Shadow");
                ret = renderShadowMap(ctx, camera);
                if (T3D_FAILED(ret))
                {
                    continue;
                }
            }

            // 前向渲染
            ret = renderForward(ctx, camera);
            if (T3D_FAILED(ret))
            {
                continue;
            }
        }

        if (profiler != nullptr)
        {
            profiler->endFrame(ctx);
        }

        pruneOITResourcePool();

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult ForwardRenderPipeline::renderShadowMap(RHIContext *ctx, Camera *camera)
    {
        // 方向光阴影贴图采用正交投影线性深度，保持 Standard-Z（清 1.0 + LessEqual），
        // 保证无论主相机是否启用 Reversed-Z，阴影比较采样器与 Tiny3DStandard 着色器行为均一致。
        mActiveCameraReversedZ = false;
        ctx->setReversedZActive(false);

        // 只对平行光计算阴影贴图
        ctx->setRenderTarget(mShadowMapRT);

        ctx->clearDepth(1.0f);
        
        if (mImportantDirLight == nullptr)
        {
            // 没有平行光
            ctx->reset();
            return T3D_OK;
        }

        Viewport vp {0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f};
        ctx->setViewport(vp);
        
        // 构造光源的范围
        const Real kShadowDistance = 15.0f;

        const Real kTwo = 2 * REAL_ONE;

        // Transform3D *node = mImportantDirLight->getGameObject()->getComponent<Transform3D>();
        Transform3D *node = static_cast<Transform3D *>(mImportantDirLight->getGameObject()->getTransformNode());
        const Matrix4 &lightMat = node->getLocalToWorldTransform().getAffineMatrix();
        Vector3 lightDir(lightMat[0][2], lightMat[1][2], lightMat[2][2]);
        Vector3 lightPos = node->getLocalToWorldTransform().getTranslation();
        lightPos = lightPos - lightDir * kShadowDistance;
        Vector3 targetPos = lightPos + lightDir * kShadowDistance * kTwo;

        // 把相机放到光源位置，构造 View Matrix
        Matrix4 matView;
#if (T3D_COORDINATION_RH)
        matView.lookAt_RH(lightPos, targetPos, Vector3::UP);
#else
        matView.lookAt_LH(lightPos, targetPos, Vector3::UP);
#endif

        // 平型光，使用正交投影，构造 Projection Matrix
        Real w = kShadowDistance * kTwo;//static_cast<Real>(mShadowMapRT->getDepthStencil()->getWidth());
        Real h = kShadowDistance * kTwo;//static_cast<Real>(mShadowMapRT->getDepthStencil()->getHeight());
        Real zNear = 0.1f;
        Real zFar = kShadowDistance * kTwo;
        Matrix4 matProj;
#if (T3D_COORDINATION_RH)
        matProj.orthographic_RH(w, h, zNear, zFar);
#else
        matProj.orthographic_LH(w, h, zNear, zFar);
#endif

        // 設置 view matrix & projection matrix
        ctx->setViewProjectionTransform(matView, matProj);

        // 存储光空间 VP 矩阵，供 forward pass 做阴影深度比较。
        // D3D11 投影矩阵已内含 Z remap（[0,1]），getDepthRemapMatrix() 返回 IDENTITY。
        // GL 系列保持原生 NDC [-1,1]，getDepthRemapMatrix() 返回 Z remap 矩阵，
        // 将光空间 Z 从 [-1,1] 重映射到 [0,1]，匹配深度缓冲的存储范围。
        mLightSpaceMatrix = ctx->getDepthRemapMatrix() * ctx->getProjViewMatrix();
        mShadowMapFlipped = ctx->isProjectionFlipped();

        ctx->beginPass();
        invalidateRHIStateCache();

        const auto itr = mRenderQueue.find(camera);

        if (itr != mRenderQueue.end())
        {
            for (const auto &itemQueue : itr->second)
            {
                const uint32_t queue = itemQueue.first;
                const RenderGroup &group = itemQueue.second;

                for (const auto &itemGroup : group)
                {
                    Material *material = itemGroup.first;
                    const Renderables &renderables = itemGroup.second;

                    TechniqueInstancePtr tech = material->getCurrentTechnique();
                    if (tech == nullptr)
                    {
                        continue;
                    }

                    // 设置 material 对应的矩阵
                    setupShadowPassMatrices(ctx, material);

                    // 设置光照
                    setupLights(ctx, material);

                    const auto itrPass = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeShadowCaster);
                    if (itrPass == tech->getPassInstances().end())
                    {
                        continue;
                    }
                    
                    PassInstance *pass = itrPass->second;
                    if (pass == nullptr)
                    {
                        continue;
                    }

                    RenderState *renderState = pass->getPass()->getRenderState();
                    if (renderState == nullptr)
                    {
                        // pass 没有设置 render state，使用 technique 的 render state
                        renderState = tech->getTechnique()->getRenderState();
                    }

                    // 设置对应的渲染状态
                    setupRenderState(ctx, renderState);

                    // 设置着色器
                    setupShaders(ctx, material, pass);

                    const uint32_t beforeDraws = mFrameStats.totalDrawCalls;
                    submitRenderGroup(ctx, camera, queue, material, renderables, pass);
                    mFrameStats.shadowDrawCalls += (mFrameStats.totalDrawCalls - beforeDraws);
                }
            }
        }
        
        ctx->endPass();
        ctx->reset();
        invalidateRHIStateCache();
        
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult ForwardRenderPipeline::renderForward(RHIContext *ctx, Camera *camera)
    {
        // Transform3D *xformCamera = camera->getGameObject()->getComponent<Transform3D>();
        Transform3D *xformCamera = static_cast<Transform3D *>(camera->getGameObject()->getTransformNode());
        Vector4 cameraWorldPos(xformCamera->getLocalToWorldTransform().getTranslation(), 1.0f);

        // 设置渲染目标为相机对应纹理
        RenderTarget *rt = camera->getSrcRenderTarget();
        if (rt == nullptr)
        {
            // 直接渲染到屏幕窗口上，而不是渲染到紋理
            rt = camera->getRenderTarget();
        }

        GPUProfiler *profiler = activeProfiler();

        // 清屏之前：此时尚未绑 srcRT，回调可以改 viewport / clear，不要自己 setRenderTarget
        {
            Section section(ctx, profiler, "PreRender Behaviours");
            invokeCameraBehaviours(ctx, camera, true);
        }

        ctx->setRenderTarget(rt);
        
        // 设置 viewport
        ctx->setViewport(camera->getViewport());

        // 同步本相机的 Reversed-Z 激活状态并下发视图 / 投影矩阵
        mActiveCameraReversedZ = camera->isReversedZActive();
        ctx->setReversedZActive(mActiveCameraReversedZ);
        ctx->setViewProjectionTransform(camera->getViewMatrix(), camera->getProjectionMatrix(),
            camera->isProjectionDepthZeroToOne());

        Material *skyboxMaterial = resolveSkyboxMaterial(camera);
        Camera::ClearFlags clearFlags = camera->getClearFlags();
        if (clearFlags == Camera::ClearFlags::kSkybox && skyboxMaterial == nullptr)
        {
            // 没有天空盒材质时退化成纯色，避免出现未定义的背景内容
            clearFlags = Camera::ClearFlags::kSolidColor;
        }

        if (clearFlags == Camera::ClearFlags::kSkybox
            || clearFlags == Camera::ClearFlags::kSolidColor)
        {
            // 清除 color（支持按颜色附件分别清除及带 Alpha 清除色）
            if (camera->hasAttachmentClearColors())
            {
                const ColorArray &attachColors = camera->getAttachmentClearColors();
                const uint32_t colorCount = RHICapabilities::getColorOutputCount(rt);
                if (attachColors.size() <= colorCount)
                {
                    ctx->clearColor(attachColors);
                }
                else if (colorCount > 0)
                {
                    T3D_LOG_WARNING(LOG_TAG_RENDER,
                        "ForwardRenderPipeline : camera attachment clear color count (%zu) exceeds render target color attachment count (%u), clamping !",
                        attachColors.size(), colorCount);
                    ColorArray clamped(attachColors.begin(), attachColors.begin() + colorCount);
                    ctx->clearColor(clamped);
                }
            }
            else
            {
                ctx->clearColor(camera->getClearColor());
            }
        }

        if (clearFlags != Camera::ClearFlags::kNothing)
        {
            // 清除 depth buffer、stencil buffer（Reversed-Z 下有效清屏深度自动从 1.0 映射为 0.0）
            ctx->clearDepthStencil(camera->getEffectiveClearDepth(), camera->getClearStencil());
        }

        const bool isSkyboxClear = (clearFlags == Camera::ClearFlags::kSkybox);
        bool drawSkybox = isSkyboxClear;
        RasterizerOverride rasterizerOverride = RasterizerOverride::kNone;

#if defined(T3D_EDITOR)
        const bool isEditorCamera = (camera == mEditorCamera);
        if (isEditorCamera && mEditorDrawMode == static_cast<uint32_t>(SceneDrawMode::kWireframe))
        {
            // 天空盒是全屏三角形，线框模式会画出巨大三角边
            rasterizerOverride = RasterizerOverride::kWireframe;
            drawSkybox = false;
        }
#endif

        // Pre-Pass PPLL OIT 检查与头指针 UAV 清零（必须在 beginPass() 之前执行）
        OITResources *activeOIT = nullptr;
        bool oitHeadsCleared = false;
        if (camera->getTransparentMode() == TransparentMode::kOITLinkedList
            && rasterizerOverride == RasterizerOverride::kNone
            && cameraHasOITBuildRenderables(camera))
        {
            const RHICapabilities &caps = ctx->getCapabilities();
            if (!caps.supportsOITLinkedList())
            {
                if (!mOITCapFallbackLogged)
                {
                    mOITCapFallbackLogged = true;
                    T3D_LOG_WARNING(LOG_TAG_RENDER,
                        "ForwardRenderPipeline : active RHI does not satisfy PPLL OIT capabilities (PS UAV / Structured / Counter / R32_UINT UAV / UAV slots), falling back to kSortedAlpha.");
                }
            }
            else
            {
                const uint32_t colorCount = RHICapabilities::getColorOutputCount(rt);
                uint32_t rtWidth = 0;
                uint32_t rtHeight = 0;
                uint32_t maxSamples = 1;
                const bool validSize = resolveRenderTargetSizeAndMSAA(rt, rtWidth, rtHeight, maxSamples);
                if (colorCount != 1 || !validSize || maxSamples > 1)
                {
                    if (!mOITTargetFallbackLogged)
                    {
                        mOITTargetFallbackLogged = true;
                        T3D_LOG_WARNING(LOG_TAG_RENDER,
                            "ForwardRenderPipeline : PPLL OIT requires a single-color 1x render target (got colorCount=%u, %ux%u, maxSamples=%u), falling back to kSortedAlpha.",
                            colorCount, rtWidth, rtHeight, maxSamples);
                    }
                }
                else if (ensureOITPipelineResources(ctx))
                {
                    activeOIT = acquireOITResources(rtWidth, rtHeight);
                    if (activeOIT != nullptr && caps.supportsUnorderedAccessClear)
                    {
                        const uint32_t clearVal[4] = {0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu};
                        if (T3D_SUCCEEDED(ctx->clearUnorderedAccess(activeOIT->heads->getPixelBuffer(), clearVal)))
                        {
                            oitHeadsCleared = true;
                        }
                    }
                }
            }
        }

        ctx->beginPass();
        invalidateRHIStateCache();

        drawCameraQueue(ctx, camera, cameraWorldPos, drawSkybox, skyboxMaterial, rasterizerOverride, activeOIT, oitHeadsCleared);

#if defined(T3D_EDITOR)
        if (isEditorCamera && mEditorDrawMode == static_cast<uint32_t>(SceneDrawMode::kShadedWireframe))
        {
            drawCameraQueue(ctx, camera, cameraWorldPos, false, nullptr, RasterizerOverride::kWireframeOverlay, nullptr, false);
        }
#endif

        ctx->endPass();

        {
            Section section(ctx, profiler, "PostRender Behaviours");
            invokeCameraBehaviours(ctx, camera, false);
        }

        if (UISystem *uiSystem = T3D_AGENT.getUISystem())
        {
            Section section(ctx, profiler, "UI");
            uiSystem->render(ctx, camera, rt, UIRenderPhase::kBeforePostProcess);
        }

        RenderTexture *srcColor = (rt != nullptr) ? rt->getRenderTexture().get() : nullptr;
        RenderTexture *finalColor = (camera->getRenderTarget() != nullptr)
            ? camera->getRenderTarget()->getRenderTexture().get()
            : nullptr;
        RenderTexture *result = srcColor;

        // 只对「源 RT ≠ 最终目标」的相机跑效果链；直接画到纹理的相机第一期不偷建中间 RT
        if (srcColor != nullptr && finalColor != srcColor)
        {
            Section section(ctx, profiler, "PostProcess");
            result = runCameraPostprocessing(ctx, camera, srcColor);
        }

        if (result != nullptr && finalColor != result)
        {
            Section section(ctx, profiler, "Blit");
            T3D_ASSERT(rt->getType() == RenderTarget::Type::E_RT_TEXTURE);
            const Viewport &vp = camera->getViewport();
            Real left = Real(result->getWidth()) * vp.Left;
            Real top = Real(result->getHeight()) * vp.Top;
            Real width = Real(result->getWidth()) * vp.Width;
            Real height = Real(result->getHeight()) * vp.Height;
            Vector3 offset(left, top, 0.0f);
            Vector3 box(width, height, 0.0f);

            ctx->blit(result, camera->getRenderTarget(), offset, box, offset);
        }

        if (UISystem *uiSystem = T3D_AGENT.getUISystem())
        {
            Section section(ctx, profiler, "UI Overlay");
            uiSystem->render(ctx, camera, camera->getRenderTarget(), UIRenderPhase::kOverlay);
        }

        // 重置所有状态后再还池，避免临时 RT 还绑着
        mActiveCameraReversedZ = false;
        ctx->setReversedZActive(false);
        ctx->reset();

        if (result != srcColor)
        {
            releaseTempRT(result);
        }
        
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void ForwardRenderPipeline::prepareFrameRingConstantBuffer(RHIContext *ctx)
    {
        mTmpUniqueRenderables.clear();
        mTmpOcProxyCandidates.clear();
        mTmpSeenRenderables.clear();
        mTmpSeenOcCandidates.clear();

        for (const auto &camPair : mRenderQueue)
        {
            Camera *camera = camPair.first;
            const bool camOC = (camera != nullptr && camera->isOcclusionCullingEnabled());

            for (const auto &queuePair : camPair.second)
            {
                const uint32_t queue = queuePair.first;
                const bool isOCQueue = camOC
                    && (queue >= ShaderLab::kBuiltinQueueGeometry && queue < ShaderLab::kBuiltinQueueTransparent);

                for (const auto &groupPair : queuePair.second)
                {
                    for (Renderable *r : groupPair.second)
                    {
                        if (r == nullptr)
                        {
                            continue;
                        }
                        if (mTmpSeenRenderables.insert(r).second)
                        {
                            mTmpUniqueRenderables.push_back(r);
                        }
                        if (isOCQueue && r->isOcclusionCullable() && mTmpSeenOcCandidates.insert(r).second)
                        {
                            mTmpOcProxyCandidates.push_back(r);
                        }
                    }
                }
            }
        }

        mOcclusionCuller.prepareRingConstantBuffer(ctx, mTmpUniqueRenderables, mTmpOcProxyCandidates);
    }

    //--------------------------------------------------------------------------

    TResult ForwardRenderPipeline::drawCameraQueue(RHIContext *ctx, Camera *camera, const Vector4 &cameraWorldPos,
        bool drawSkybox, Material *skyboxMaterial, RasterizerOverride rasterizerOverride,
        OITResources *activeOIT, bool oitHeadsCleared)
    {
        bool skyboxDrawn = false;
        const Vector3 camPos(cameraWorldPos.x(), cameraWorldPos.y(), cameraWorldPos.z());

        GPUProfiler *profiler = activeProfiler();
        // 连续的不透明队列共用一个分组，透明队列同理；Section 不能跨循环迭代，所以手工开关
        enum class QueueSection { kNone, kOpaque, kTransparent };
        QueueSection openSection = QueueSection::kNone;
        auto closeSection = [&]()
        {
            if (openSection != QueueSection::kNone)
            {
                if (profiler != nullptr)
                {
                    profiler->endScope(ctx);
                }
                T3D_RHI_DEBUG_GROUP_END(ctx);
                openSection = QueueSection::kNone;
            }
        };
        auto openQueueSection = [&](QueueSection section)
        {
            if (section == openSection)
            {
                return;
            }
            closeSection();
            const String name = (section == QueueSection::kOpaque) ? "Opaque" : "Transparent";
            T3D_RHI_DEBUG_GROUP_BEGIN(ctx, name);
            if (profiler != nullptr)
            {
                profiler->beginScope(ctx, name);
            }
            openSection = section;
        };

        const bool ocActive = (rasterizerOverride == RasterizerOverride::kNone)
            && mOcclusionCuller.beginCamera(ctx, camera, mOcclusionValidationEnabled);
        bool opaqueOCProcessed = false;
        bool ocFlushed = false;
        bool transparentOITProcessed = false;
        TArray<OcclusionBucketItem> ocItems;
        TMap<uint32_t, RenderGroup> noDepthWriteGroups;
        TUnorderedSet<Material *> preparedMaterials;

        auto ensureMaterialCameraParams = [&](Material *material)
        {
            if (preparedMaterials.insert(material).second)
            {
                material->setTexture("shadowMap", mShadowMapRT->getDepthStencil()->getUUID());
                setupForwardPassMatrices(ctx, material);
                setupLights(ctx, material);
                material->setVector("tiny3d_CameraWorldPos", cameraWorldPos);
            }
        };

        const auto itr = mRenderQueue.find(camera);

        if (itr != mRenderQueue.end())
        {
            for (const auto &itemQueue : itr->second)
            {
                const uint32_t queue = itemQueue.first;
                const RenderGroup &group = itemQueue.second;

                if (ocActive && !ocFlushed && queue >= ShaderLab::kBuiltinQueueTransparent)
                {
                    openQueueSection(QueueSection::kOpaque);
                    flushOcclusionPasses(ctx, camera, cameraWorldPos, rasterizerOverride,
                        ocItems, noDepthWriteGroups, preparedMaterials);
                    ocFlushed = true;
                }

                if (drawSkybox && !skyboxDrawn
                    && queue >= ShaderLab::kBuiltinQueueTransparent)
                {
                    // 不透明物体已经写好深度，此时画天空盒能把被挡住的像素剔掉
                    closeSection();
                    renderSkybox(ctx, camera, skyboxMaterial);
                    skyboxDrawn = true;
                }

                openQueueSection(queue < ShaderLab::kBuiltinQueueTransparent
                    ? QueueSection::kOpaque : QueueSection::kTransparent);

                if (ocActive && queue >= ShaderLab::kBuiltinQueueGeometry && queue < ShaderLab::kBuiltinQueueTransparent)
                {
                    if (opaqueOCProcessed)
                    {
                        continue;
                    }
                    opaqueOCProcessed = true;

                    const Real nearSafeSq = mOcclusionCuller.computeNearSafeThresholdSq(camera);
                    TMap<uint32_t, RenderGroup> directOpaqueGroups;
                    Real minDistSq = std::numeric_limits<Real>::max();
                    Real maxDistSq = Real(0.0);

                    for (const auto &qPair : itr->second)
                    {
                        const uint32_t oq = qPair.first;
                        if (oq < ShaderLab::kBuiltinQueueGeometry || oq >= ShaderLab::kBuiltinQueueTransparent)
                        {
                            continue;
                        }
                        for (const auto &gPair : qPair.second)
                        {
                            Material *material = gPair.first;
                            if (material == nullptr)
                            {
                                continue;
                            }
                            TechniqueInstancePtr tech = material->getCurrentTechnique();
                            if (tech == nullptr)
                            {
                                continue;
                            }
                            const auto itrPass = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeForwardBase);
                            if (itrPass == tech->getPassInstances().end() || itrPass->second == nullptr)
                            {
                                continue;
                            }
                            PassInstance *pass = itrPass->second;
                            RenderState *renderState = pass->getPass()->getRenderState();
                            if (renderState == nullptr)
                            {
                                renderState = tech->getTechnique()->getRenderState();
                            }
                            const bool depthWrite = (renderState == nullptr) || renderState->getDepthStencilDesc().DepthWriteEnable;

                            for (Renderable *r : gPair.second)
                            {
                                if (r == nullptr)
                                {
                                    continue;
                                }
                                if (!depthWrite)
                                {
                                    noDepthWriteGroups[oq][material].push_back(r);
                                    continue;
                                }

                                OcclusionBucketItem item;
                                item.renderable = r;
                                item.material = material;
                                item.queue = oq;
                                if (mOcclusionCuller.classifyRenderable(
                                        camera, r, camPos, nearSafeSq,
                                        item.ocClass, item.distSq, item.aabbMin, item.aabbMax))
                                {
                                    item.hasValidBounds = true;
                                    minDistSq = std::min(minDistSq, item.distSq);
                                    maxDistSq = std::max(maxDistSq, item.distSq);
                                    ocItems.push_back(item);
                                }
                                else
                                {
                                    directOpaqueGroups[oq][material].push_back(r);
                                }
                            }
                        }
                    }

                    // 先画不可剔除但写深度的不透明物体（例如地面、无包围盒物件），保证早期深度
                    for (const auto &dqPair : directOpaqueGroups)
                    {
                        for (const auto &dgPair : dqPair.second)
                        {
                            Material *material = dgPair.first;
                            const Renderables &renderables = dgPair.second;
                            TechniqueInstancePtr tech = material->getCurrentTechnique();
                            PassInstance *pass = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeForwardBase)->second;
                            RenderState *renderState = pass->getPass()->getRenderState();
                            if (renderState == nullptr)
                            {
                                renderState = tech->getTechnique()->getRenderState();
                            }
                            ensureMaterialCameraParams(material);
                            setupRenderState(ctx, renderState, rasterizerOverride, material);
                            setupShaders(ctx, material, pass);

                            const uint32_t beforeBaseDraws = mFrameStats.totalDrawCalls;
                            for (Renderable *r : renderables)
                            {
                                submitRenderable(ctx, r, material, pass);
                            }
                            mFrameStats.forwardDrawCalls += (mFrameStats.totalDrawCalls - beforeBaseDraws);

                            if (mLightBatches.size() > 1)
                            {
                                const auto itrAddPass = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeForwardAdd);
                                if (itrAddPass != tech->getPassInstances().end() && itrAddPass->second != nullptr)
                                {
                                    PassInstance *addPass = itrAddPass->second;
                                    RenderState *addRenderState = addPass->getPass()->getRenderState();
                                    if (addRenderState == nullptr)
                                    {
                                        addRenderState = tech->getTechnique()->getRenderState();
                                    }
                                    setupForwardAddRenderState(ctx, addRenderState, rasterizerOverride, material);
                                    for (size_t batchIdx = 1; batchIdx < mLightBatches.size(); ++batchIdx)
                                    {
                                        applyLightBatch(material, batchIdx);
                                        setupShaders(ctx, material, addPass);
                                        const uint32_t beforeAddDraws = mFrameStats.totalDrawCalls;
                                        for (Renderable *r : renderables)
                                        {
                                            submitRenderable(ctx, r, material, addPass);
                                        }
                                        mFrameStats.forwardDrawCalls += (mFrameStats.totalDrawCalls - beforeAddDraws);
                                    }
                                    applyLightBatch(material, 0);
                                }
                            }
                        }
                    }

                    // 为参与 OC 的物体分配深度桶并按 (bucket, queue, material) 排序
                    for (OcclusionBucketItem &item : ocItems)
                    {
                        item.bucket = OcclusionCuller::computeDepthBucket(
                            item.distSq, minDistSq, maxDistSq, OcclusionCuller::kDefaultBucketCount);
                    }
                    std::sort(ocItems.begin(), ocItems.end(),
                        [](const OcclusionBucketItem &a, const OcclusionBucketItem &b)
                        {
                            if (a.bucket != b.bucket)
                            {
                                return a.bucket < b.bucket;
                            }
                            if (a.queue != b.queue)
                            {
                                return a.queue < b.queue;
                            }
                            return a.material < b.material;
                        });

                    // Pass 1：按深度桶从近到远绘制 N / U / V（跳过 H）
                    size_t idx = 0;
                    while (idx < ocItems.size())
                    {
                        const uint32_t curBucket = ocItems[idx].bucket;
                        const uint32_t curQueue = ocItems[idx].queue;
                        Material *material = ocItems[idx].material;

                        size_t groupEnd = idx + 1;
                        while (groupEnd < ocItems.size()
                            && ocItems[groupEnd].bucket == curBucket
                            && ocItems[groupEnd].queue == curQueue
                            && ocItems[groupEnd].material == material)
                        {
                            ++groupEnd;
                        }

                        bool hasPass1Item = false;
                        for (size_t k = idx; k < groupEnd; ++k)
                        {
                            if (ocItems[k].ocClass != OcclusionClass::kPrevOccluded)
                            {
                                hasPass1Item = true;
                                break;
                            }
                        }

                        if (hasPass1Item)
                        {
                            TechniqueInstancePtr tech = material->getCurrentTechnique();
                            PassInstance *pass = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeForwardBase)->second;
                            RenderState *renderState = pass->getPass()->getRenderState();
                            if (renderState == nullptr)
                            {
                                renderState = tech->getTechnique()->getRenderState();
                            }

                            ensureMaterialCameraParams(material);
                            setupRenderState(ctx, renderState, rasterizerOverride, material);
                            setupShaders(ctx, material, pass);

                            const uint32_t beforeBaseDraws = mFrameStats.totalDrawCalls;
                            for (size_t k = idx; k < groupEnd; ++k)
                            {
                                if (ocItems[k].ocClass != OcclusionClass::kPrevOccluded)
                                {
                                    submitRenderable(ctx, ocItems[k].renderable, material, pass);
                                }
                            }
                            mFrameStats.forwardDrawCalls += (mFrameStats.totalDrawCalls - beforeBaseDraws);

                            if (mLightBatches.size() > 1)
                            {
                                const auto itrAddPass = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeForwardAdd);
                                if (itrAddPass != tech->getPassInstances().end() && itrAddPass->second != nullptr)
                                {
                                    PassInstance *addPass = itrAddPass->second;
                                    RenderState *addRenderState = addPass->getPass()->getRenderState();
                                    if (addRenderState == nullptr)
                                    {
                                        addRenderState = tech->getTechnique()->getRenderState();
                                    }
                                    setupForwardAddRenderState(ctx, addRenderState, rasterizerOverride, material);

                                    for (size_t batchIdx = 1; batchIdx < mLightBatches.size(); ++batchIdx)
                                    {
                                        applyLightBatch(material, batchIdx);
                                        setupShaders(ctx, material, addPass);
                                        const uint32_t beforeAddDraws = mFrameStats.totalDrawCalls;
                                        for (size_t k = idx; k < groupEnd; ++k)
                                        {
                                            if (ocItems[k].ocClass != OcclusionClass::kPrevOccluded)
                                            {
                                                submitRenderable(ctx, ocItems[k].renderable, material, addPass);
                                            }
                                        }
                                        mFrameStats.forwardDrawCalls += (mFrameStats.totalDrawCalls - beforeAddDraws);
                                    }
                                    applyLightBatch(material, 0);
                                }
                            }
                        }

                        idx = groupEnd;
                    }

                    continue;
                }

                if (queue < ShaderLab::kBuiltinQueueTransparent)
                {
                    // 不透明队列（Background / Geometry / AlphaTest）：保持按材质聚合绘制快路
                    for (const auto &itemGroup : group)
                    {
                        Material *material = itemGroup.first;
                        const Renderables &renderables = itemGroup.second;

                        TechniqueInstancePtr tech = material->getCurrentTechnique();
                        if (tech == nullptr)
                        {
                            continue;
                        }

                        // 设置 shadow map 纹理
                        material->setTexture("shadowMap", mShadowMapRT->getDepthStencil()->getUUID());

                        // 设置 material 对应的矩阵
                        setupForwardPassMatrices(ctx, material);

                        // 设置光照
                        setupLights(ctx, material);

                        // 设置相机世界位置
                        material->setVector("tiny3d_CameraWorldPos", cameraWorldPos);

                        const auto itrPass = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeForwardBase);
                        if (itrPass == tech->getPassInstances().end())
                        {
                            continue;
                        }

                        PassInstance *pass = itrPass->second;
                        if (pass == nullptr)
                        {
                            continue;
                        }

                        RenderState *renderState = pass->getPass()->getRenderState();
                        if (renderState == nullptr)
                        {
                            // pass 没有设置 render state，使用 technique 的 render state
                            renderState = tech->getTechnique()->getRenderState();
                        }

                        // 设置对应的渲染状态
                        setupRenderState(ctx, renderState, rasterizerOverride, material);

                        // 设置着色器
                        setupShaders(ctx, material, pass);

                        const uint32_t beforeBaseDraws = mFrameStats.totalDrawCalls;
                        submitRenderGroup(ctx, camera, queue, material, renderables, pass);
                        mFrameStats.forwardDrawCalls += (mFrameStats.totalDrawCalls - beforeBaseDraws);

                        // ForwardAdd 多光源分批叠加：当存在第 2 个及以上 LightBatch 且非线框覆盖模式时执行
                        if (mLightBatches.size() > 1 && rasterizerOverride == RasterizerOverride::kNone)
                        {
                            const auto itrAddPass = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeForwardAdd);
                            if (itrAddPass != tech->getPassInstances().end() && itrAddPass->second != nullptr)
                            {
                                PassInstance *addPass = itrAddPass->second;
                                RenderState *addRenderState = addPass->getPass()->getRenderState();
                                if (addRenderState == nullptr)
                                {
                                    addRenderState = tech->getTechnique()->getRenderState();
                                }

                                setupForwardAddRenderState(ctx, addRenderState, rasterizerOverride, material);

                                for (size_t batchIdx = 1; batchIdx < mLightBatches.size(); ++batchIdx)
                                {
                                    applyLightBatch(material, batchIdx);
                                    setupShaders(ctx, material, addPass);

                                    const uint32_t beforeAddDraws = mFrameStats.totalDrawCalls;
                                    submitRenderGroup(ctx, camera, queue, material, renderables, addPass);
                                    mFrameStats.forwardDrawCalls += (mFrameStats.totalDrawCalls - beforeAddDraws);
                                }
                            }
                        }
                    }
                }
                else if (activeOIT != nullptr && queue < ShaderLab::kBuiltinQueueOverlay)
                {
                    if (transparentOITProcessed)
                    {
                        continue;
                    }
                    transparentOITProcessed = true;

                    // 计算相机单位视线方向（RH 下 View 空间沿 -Z 看，LH 下沿 +Z 看）
                    const Matrix4 &viewMat = camera->getViewMatrix();
#if (T3D_COORDINATION_RH)
                    Vector3 camForward(-viewMat[2][0], -viewMat[2][1], -viewMat[2][2]);
#else
                    Vector3 camForward(viewMat[2][0], viewMat[2][1], viewMat[2][2]);
#endif
                    if (camForward.length2() > Real(1e-12))
                    {
                        camForward.normalize();
                    }
                    else
                    {
                        camForward = Vector3(REAL_ZERO, REAL_ZERO, -REAL_ONE);
                    }

                    struct SubqueueACandidate
                    {
                        TransparentSortItem sortItem {};
                        Real dMin {REAL_ZERO};
                        Real dMax {REAL_ZERO};
                        Real dCenter {REAL_ZERO};
                    };

                    TArray<SubqueueACandidate> subqueueA;
                    TMap<Material *, Renderables> subqueueB;
                    Real dMinB = std::numeric_limits<Real>::max();
                    Real dMaxB = std::numeric_limits<Real>::lowest();
                    uint32_t enqueueOrder = 0;

                    // 聚合 [kBuiltinQueueTransparent, kBuiltinQueueOverlay) 区间内的全部透明物体
                    for (const auto &qPair : itr->second)
                    {
                        const uint32_t tq = qPair.first;
                        if (tq < ShaderLab::kBuiltinQueueTransparent || tq >= ShaderLab::kBuiltinQueueOverlay)
                        {
                            continue;
                        }

                        for (const auto &gPair : qPair.second)
                        {
                            Material *material = gPair.first;
                            if (material == nullptr || material->getCurrentTechnique() == nullptr)
                            {
                                continue;
                            }

                            if (materialSupportsOITBuild(material))
                            {
                                Renderables &bList = subqueueB[material];
                                for (Renderable *renderable : gPair.second)
                                {
                                    if (renderable == nullptr)
                                    {
                                        continue;
                                    }
                                    bList.push_back(renderable);
                                    Real itemMin = REAL_ZERO;
                                    Real itemMax = REAL_ZERO;
                                    computeRenderableViewDepthRange(renderable, camPos, camForward, itemMin, itemMax);
                                    dMinB = std::min(dMinB, itemMin);
                                    dMaxB = std::max(dMaxB, itemMax);
                                }
                            }
                            else
                            {
                                TechniqueInstancePtr tech = material->getCurrentTechnique();
                                const auto itrPass = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeForwardBase);
                                if (itrPass == tech->getPassInstances().end() || itrPass->second == nullptr)
                                {
                                    continue;
                                }

                                for (Renderable *renderable : gPair.second)
                                {
                                    if (renderable == nullptr)
                                    {
                                        continue;
                                    }
                                    const Vector3 worldCenter = computeRenderableWorldCenter(renderable);
                                    SubqueueACandidate cand;
                                    cand.sortItem.renderable = renderable;
                                    cand.sortItem.material = material;
                                    cand.sortItem.distanceSq = (worldCenter - camPos).length2();
                                    cand.sortItem.order = enqueueOrder++;
                                    computeRenderableViewDepthRange(renderable, camPos, camForward, cand.dMin, cand.dMax);
                                    cand.dCenter = (worldCenter - camPos).dot(camForward);
                                    subqueueA.push_back(cand);
                                }
                            }
                        }
                    }

                    // 拆分 A-后（在 B 之前绘制）与 A-前（在 OIT Resolve 之后绘制）
                    TArray<TransparentSortItem> aBackItems;
                    TArray<TransparentSortItem> aFrontItems;
                    const bool hasB = (dMinB <= dMaxB);
                    const Real dCenterB = hasB ? Real(0.5) * (dMinB + dMaxB) : REAL_ZERO;
                    for (const SubqueueACandidate &cand : subqueueA)
                    {
                        if (!hasB)
                        {
                            aBackItems.push_back(cand.sortItem);
                        }
                        else if (cand.dMin >= dMaxB)
                        {
                            aBackItems.push_back(cand.sortItem);
                        }
                        else if (cand.dMax <= dMinB)
                        {
                            aFrontItems.push_back(cand.sortItem);
                        }
                        else if (cand.dCenter >= dCenterB)
                        {
                            aBackItems.push_back(cand.sortItem);
                        }
                        else
                        {
                            aFrontItems.push_back(cand.sortItem);
                        }
                    }

                    // 1. 绘制 A-后（常规 Back-to-Front 距离排序）
                    if (!aBackItems.empty())
                    {
                        drawSortedTransparentItems(ctx, cameraWorldPos, rasterizerOverride, aBackItems);
                    }

                    // 2. 执行 PPLL OIT（Bind UAV -> 可选 Clear 兜底 -> Build -> Resolve -> Unbind UAV）
                    if (hasB && !subqueueB.empty())
                    {
                        UnorderedAccessBuffers oitUAVs;
                        oitUAVs.push_back(activeOIT->heads->getPixelBuffer());
                        oitUAVs.push_back(activeOIT->nodes);
                        const TArray<uint32_t> oitInitialCounts = { kKeepUAVCounter, 0u };
                        ctx->setPSUnorderedAccessBuffers(kOITHeadSlot, oitUAVs, oitInitialCounts);

                        if (!oitHeadsCleared && mOITClearPS != nullptr)
                        {
                            Section clearSection(ctx, profiler, "OIT Clear");
                            setCachedRasterizerState(ctx, mOITFullscreenRasterizer.get());
                            setCachedDepthStencilState(ctx, mOITNoDepthState.get());
                            setCachedBlendState(ctx, mOITNoColorBlendState.get());
                            ctx->setVertexShader(mOITFullscreenVS.get());
                            ctx->setPixelShader(mOITClearPS.get());
                            setCachedPrimitiveType(ctx, PrimitiveType::kTriangleList);
                            setCachedVertexDeclaration(ctx, mOITFullscreenVertexDecl.get());
                            setCachedVertexBuffer(ctx, mSkyboxVB.get(), sizeof(Vector3), 0);
                            ctx->render(3, 0);
                            mFrameStats.totalDrawCalls++;
                            ctx->uavBarrier(UnorderedAccessBuffers());
                        }

                        {
                            Section buildSection(ctx, profiler, "OIT Build");
                            const Vector4 oitParams(
                                static_cast<Real>(activeOIT->capacity),
                                static_cast<Real>(activeOIT->width),
                                static_cast<Real>(activeOIT->height),
                                REAL_ZERO);

                            for (const auto &bPair : subqueueB)
                            {
                                Material *material = bPair.first;
                                const Renderables &renderables = bPair.second;
                                if (material == nullptr || renderables.empty())
                                {
                                    continue;
                                }

                                TechniqueInstancePtr tech = material->getCurrentTechnique();
                                const auto itrOitPass = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeOITBuild);
                                if (itrOitPass == tech->getPassInstances().end() || itrOitPass->second == nullptr)
                                {
                                    continue;
                                }
                                PassInstance *oitPass = itrOitPass->second;

                                material->setTexture("shadowMap", mShadowMapRT->getDepthStencil()->getUUID());
                                setupForwardPassMatrices(ctx, material);
                                setupLights(ctx, material);
                                material->setVector("tiny3d_CameraWorldPos", cameraWorldPos);
                                material->setVector("tiny3d_OITParams", oitParams);

                                // 保留原材质/Pass 的 RasterizerState 与模板配置，仅强制覆盖深度（测试开/写关/LessEqual）与颜色掩码（0）
                                RenderState *rs = oitPass->getPass()->getRenderState();
                                if (rs == nullptr)
                                {
                                    rs = tech->getTechnique()->getRenderState();
                                }

                                DepthStencilDesc buildDepthDesc;
                                RasterizerStatePtr defaultRaster;
                                RasterizerState *buildRaster = nullptr;
                                if (rs != nullptr)
                                {
                                    buildDepthDesc = rs->getDepthStencilDesc();
                                    buildRaster = rs->getRasterizerState();
                                }
                                if (buildRaster == nullptr)
                                {
                                    defaultRaster = T3D_RENDER_STATE_MGR.loadRasterizerState(RasterizerDesc());
                                    buildRaster = defaultRaster.get();
                                }
                                buildDepthDesc.DepthTestEnable = true;
                                buildDepthDesc.DepthWriteEnable = false;
                                buildDepthDesc.DepthFunc = mActiveCameraReversedZ
                                    ? CompareFunction::kGreaterEqual : CompareFunction::kLessEqual;
                                DepthStencilStatePtr buildDepth = T3D_RENDER_STATE_MGR.loadDepthStencilState(buildDepthDesc);

                                setCachedBlendState(ctx, mOITNoColorBlendState.get());
                                if (buildDepth != nullptr)
                                {
                                    setCachedDepthStencilState(ctx, buildDepth.get());
                                }
                                if (buildRaster != nullptr)
                                {
                                    setCachedRasterizerState(ctx, buildRaster);
                                }

                                setupShaders(ctx, material, oitPass);

                                const uint32_t beforeBuildDraws = mFrameStats.totalDrawCalls;
                                for (Renderable *renderable : renderables)
                                {
                                    submitRenderable(ctx, renderable, material, oitPass);
                                }
                                mFrameStats.forwardDrawCalls += (mFrameStats.totalDrawCalls - beforeBuildDraws);
                            }

                            ctx->uavBarrier(UnorderedAccessBuffers());
                        }

                        {
                            Section resolveSection(ctx, profiler, "OIT Resolve");
                            setCachedRasterizerState(ctx, mOITFullscreenRasterizer.get());
                            setCachedDepthStencilState(ctx, mOITNoDepthState.get());
                            setCachedBlendState(ctx, mOITResolveBlendState.get());
                            ctx->setVertexShader(mOITFullscreenVS.get());
                            ctx->setPixelShader((mActiveCameraReversedZ && mOITResolveReversedZPS != nullptr)
                                ? mOITResolveReversedZPS.get() : mOITResolvePS.get());
                            setCachedPrimitiveType(ctx, PrimitiveType::kTriangleList);
                            setCachedVertexDeclaration(ctx, mOITFullscreenVertexDecl.get());
                            setCachedVertexBuffer(ctx, mSkyboxVB.get(), sizeof(Vector3), 0);
                            ctx->render(3, 0);
                            mFrameStats.totalDrawCalls++;

                            // 必须显式传入含 nullptr 的定长数组解绑 u1/u2，避免污染后续 A-前 / Overlay / UI / PostProcess
                            ctx->setPSUnorderedAccessBuffers(kOITHeadSlot, UnorderedAccessBuffers(2, nullptr));
                            invalidateRHIStateCache();
                        }
                    }

                    // 3. 绘制 A-前（在 OIT Resolve 之后按 Back-to-Front 距离排序绘制）
                    if (!aFrontItems.empty())
                    {
                        drawSortedTransparentItems(ctx, cameraWorldPos, rasterizerOverride, aFrontItems);
                    }
                }
                else
                {
                    // 常规排序透明队列（kSortedAlpha、不支持 OIT 回退、编辑器线框或 Overlay >= 4000）：
                    // 复用 mTransparentItems 连续缓冲区，按到相机距离平方从远到近排序
                    mTransparentItems.clear();
                    uint32_t enqueueOrder = 0;

                    for (const auto &itemGroup : group)
                    {
                        Material *material = itemGroup.first;
                        const Renderables &renderables = itemGroup.second;
                        if (material == nullptr)
                        {
                            continue;
                        }

                        TechniqueInstancePtr tech = material->getCurrentTechnique();
                        if (tech == nullptr)
                        {
                            continue;
                        }

                        const auto itrPass = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeForwardBase);
                        if (itrPass == tech->getPassInstances().end() || itrPass->second == nullptr)
                        {
                            continue;
                        }

                        for (Renderable *renderable : renderables)
                        {
                            if (renderable == nullptr)
                            {
                                continue;
                            }

                            const Vector3 worldCenter = computeRenderableWorldCenter(renderable);
                            TransparentSortItem sortItem;
                            sortItem.renderable = renderable;
                            sortItem.material = material;
                            sortItem.distanceSq = (worldCenter - camPos).length2();
                            sortItem.order = enqueueOrder++;
                            mTransparentItems.push_back(sortItem);
                        }
                    }

                    drawSortedTransparentItems(ctx, cameraWorldPos, rasterizerOverride, mTransparentItems);
                }
            }
        }

        if (ocActive && !ocFlushed)
        {
            openQueueSection(QueueSection::kOpaque);
            flushOcclusionPasses(ctx, camera, cameraWorldPos, rasterizerOverride,
                ocItems, noDepthWriteGroups, preparedMaterials);
            ocFlushed = true;
        }

        closeSection();

        if (drawSkybox && !skyboxDrawn)
        {
            // 场景里一个透明队列的物体都没有（包括空场景），天空盒仍要画出来
            renderSkybox(ctx, camera, skyboxMaterial);
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void ForwardRenderPipeline::flushOcclusionPasses(
        RHIContext *ctx,
        Camera *camera,
        const Vector4 &cameraWorldPos,
        RasterizerOverride rasterizerOverride,
        TArray<OcclusionBucketItem> &ocItems,
        const TMap<uint32_t, RenderGroup> &noDepthWriteGroups,
        TUnorderedSet<Material *> &preparedMaterials)
    {
        GPUProfiler *profiler = activeProfiler();

        auto ensureMaterialCameraParams = [&](Material *material)
        {
            if (preparedMaterials.insert(material).second)
            {
                material->setTexture("shadowMap", mShadowMapRT->getDepthStencil()->getUUID());
                setupForwardPassMatrices(ctx, material);
                setupLights(ctx, material);
                material->setVector("tiny3d_CameraWorldPos", cameraWorldPos);
            }
        };

        if (!ocItems.empty())
        {
            // Pass 2：当前 RenderPass 原地发代理立方体查询（先 H，再 U / V）
            mOcclusionCuller.issueProxyQueries(ctx, camera, ocItems, profiler);
            invalidateRHIStateCache();

            // 按 (queue, material) 聚合 H 类项供 Pass 3 与可选 Validation Pass 共用
            TArray<size_t> hIndices;
            for (size_t i = 0; i < ocItems.size(); ++i)
            {
                if (ocItems[i].ocClass == OcclusionClass::kPrevOccluded && ocItems[i].query != nullptr)
                {
                    hIndices.push_back(i);
                }
            }

            if (!hIndices.empty())
            {
                std::sort(hIndices.begin(), hIndices.end(),
                    [&ocItems](size_t a, size_t b)
                    {
                        if (ocItems[a].queue != ocItems[b].queue)
                        {
                            return ocItems[a].queue < ocItems[b].queue;
                        }
                        if (ocItems[a].material != ocItems[b].material)
                        {
                            return ocItems[a].material < ocItems[b].material;
                        }
                        return ocItems[a].distSq < ocItems[b].distSq;
                    });

                {
                    T3D_RHI_DEBUG_GROUP(ctx, "OC Pass3 H-Class");
                    if (profiler != nullptr)
                    {
                        profiler->beginScope(ctx, "OC Pass3 H-Class");
                    }

                    size_t idx = 0;
                    while (idx < hIndices.size())
                    {
                        const uint32_t curQueue = ocItems[hIndices[idx]].queue;
                        Material *material = ocItems[hIndices[idx]].material;

                        size_t groupEnd = idx + 1;
                        while (groupEnd < hIndices.size()
                            && ocItems[hIndices[groupEnd]].queue == curQueue
                            && ocItems[hIndices[groupEnd]].material == material)
                        {
                            ++groupEnd;
                        }

                        TechniqueInstancePtr tech = material->getCurrentTechnique();
                        PassInstance *pass = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeForwardBase)->second;
                        RenderState *renderState = pass->getPass()->getRenderState();
                        if (renderState == nullptr)
                        {
                            renderState = tech->getTechnique()->getRenderState();
                        }

                        ensureMaterialCameraParams(material);
                        setupRenderState(ctx, renderState, rasterizerOverride, material);
                        setupShaders(ctx, material, pass);

                        const uint32_t beforeBaseDraws = mFrameStats.totalDrawCalls;
                        for (size_t k = idx; k < groupEnd; ++k)
                        {
                            const OcclusionBucketItem &item = ocItems[hIndices[k]];
                            ctx->setPredication(item.query);
                            submitRenderable(ctx, item.renderable, material, pass);
                        }
                        ctx->setPredication(nullptr);
                        mFrameStats.forwardDrawCalls += (mFrameStats.totalDrawCalls - beforeBaseDraws);

                        if (mLightBatches.size() > 1 && rasterizerOverride == RasterizerOverride::kNone)
                        {
                            const auto itrAddPass = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeForwardAdd);
                            if (itrAddPass != tech->getPassInstances().end() && itrAddPass->second != nullptr)
                            {
                                PassInstance *addPass = itrAddPass->second;
                                RenderState *addRenderState = addPass->getPass()->getRenderState();
                                if (addRenderState == nullptr)
                                {
                                    addRenderState = tech->getTechnique()->getRenderState();
                                }
                                setupForwardAddRenderState(ctx, addRenderState, rasterizerOverride, material);

                                for (size_t batchIdx = 1; batchIdx < mLightBatches.size(); ++batchIdx)
                                {
                                    applyLightBatch(material, batchIdx);
                                    setupShaders(ctx, material, addPass);
                                    const uint32_t beforeAddDraws = mFrameStats.totalDrawCalls;
                                    for (size_t k = idx; k < groupEnd; ++k)
                                    {
                                        const OcclusionBucketItem &item = ocItems[hIndices[k]];
                                        ctx->setPredication(item.query);
                                        submitRenderable(ctx, item.renderable, material, addPass);
                                    }
                                    ctx->setPredication(nullptr);
                                    mFrameStats.forwardDrawCalls += (mFrameStats.totalDrawCalls - beforeAddDraws);
                                }
                                applyLightBatch(material, 0);
                            }
                        }

                        idx = groupEnd;
                    }

                    if (profiler != nullptr)
                    {
                        profiler->endScope(ctx);
                    }
                }

                // 可选的穿帮校验 Pass：对所有 H 类物体用真实网格以 kLess + 禁写深度/颜色再测一次
                if (mOcclusionValidationEnabled)
                {
                    T3D_RHI_DEBUG_GROUP(ctx, "OC Validation Check");
                    if (profiler != nullptr)
                    {
                        profiler->beginScope(ctx, "OC Validation Check");
                    }

                    size_t idx = 0;
                    while (idx < hIndices.size())
                    {
                        const uint32_t curQueue = ocItems[hIndices[idx]].queue;
                        Material *material = ocItems[hIndices[idx]].material;

                        size_t groupEnd = idx + 1;
                        while (groupEnd < hIndices.size()
                            && ocItems[hIndices[groupEnd]].queue == curQueue
                            && ocItems[hIndices[groupEnd]].material == material)
                        {
                            ++groupEnd;
                        }

                        TechniqueInstancePtr tech = material->getCurrentTechnique();
                        PassInstance *pass = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeForwardBase)->second;
                        RenderState *renderState = pass->getPass()->getRenderState();
                        if (renderState == nullptr)
                        {
                            renderState = tech->getTechnique()->getRenderState();
                        }

                        // 保留材质的 RasterizerState（如双面/剔除模式），仅覆盖深度和混合状态
                        setupRenderState(ctx, renderState, rasterizerOverride);
                        setupShaders(ctx, material, pass);

                        if (mOcclusionCuller.beginValidationChecks(ctx))
                        {
                            invalidateRHIStateCache();
                            for (size_t k = idx; k < groupEnd; ++k)
                            {
                                const OcclusionBucketItem &item = ocItems[hIndices[k]];
                                RHIQuery *cq = mOcclusionCuller.beginObjectValidationQuery(ctx, camera, item.renderable);
                                submitRenderable(ctx, item.renderable, material, pass);
                                mOcclusionCuller.endObjectValidationQuery(ctx, camera, item.renderable, cq);
                            }
                        }

                        idx = groupEnd;
                    }

                    mOcclusionCuller.endValidationChecks(ctx);
                    invalidateRHIStateCache();

                    if (profiler != nullptr)
                    {
                        profiler->endScope(ctx);
                    }
                }
            }

            mOcclusionCuller.recordCameraFrameStats(camera,
                static_cast<uint32_t>(ocItems.size()),
                static_cast<uint32_t>(hIndices.size()));
        }

        // 不写深度的 [2000, 3000) 物体在全部写深度不透明物体之后绘制
        for (const auto &nqPair : noDepthWriteGroups)
        {
            for (const auto &ngPair : nqPair.second)
            {
                Material *material = ngPair.first;
                const Renderables &renderables = ngPair.second;
                TechniqueInstancePtr tech = material->getCurrentTechnique();
                PassInstance *pass = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeForwardBase)->second;
                RenderState *renderState = pass->getPass()->getRenderState();
                if (renderState == nullptr)
                {
                    renderState = tech->getTechnique()->getRenderState();
                }
                ensureMaterialCameraParams(material);
                setupRenderState(ctx, renderState, rasterizerOverride, material);
                setupShaders(ctx, material, pass);

                const uint32_t beforeBaseDraws = mFrameStats.totalDrawCalls;
                for (Renderable *r : renderables)
                {
                    submitRenderable(ctx, r, material, pass);
                }
                mFrameStats.forwardDrawCalls += (mFrameStats.totalDrawCalls - beforeBaseDraws);

                if (mLightBatches.size() > 1 && rasterizerOverride == RasterizerOverride::kNone)
                {
                    const auto itrAddPass = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeForwardAdd);
                    if (itrAddPass != tech->getPassInstances().end() && itrAddPass->second != nullptr)
                    {
                        PassInstance *addPass = itrAddPass->second;
                        RenderState *addRenderState = addPass->getPass()->getRenderState();
                        if (addRenderState == nullptr)
                        {
                            addRenderState = tech->getTechnique()->getRenderState();
                        }
                        setupForwardAddRenderState(ctx, addRenderState, rasterizerOverride, material);
                        for (size_t batchIdx = 1; batchIdx < mLightBatches.size(); ++batchIdx)
                        {
                            applyLightBatch(material, batchIdx);
                            setupShaders(ctx, material, addPass);
                            const uint32_t beforeAddDraws = mFrameStats.totalDrawCalls;
                            for (Renderable *r : renderables)
                            {
                                submitRenderable(ctx, r, material, addPass);
                            }
                            mFrameStats.forwardDrawCalls += (mFrameStats.totalDrawCalls - beforeAddDraws);
                        }
                        applyLightBatch(material, 0);
                    }
                }
            }
        }
    }

    //--------------------------------------------------------------------------

    Material *ForwardRenderPipeline::resolveSkyboxMaterial(Camera *camera) const
    {
        if (camera != nullptr && camera->getGameObject() != nullptr)
        {
            SkyboxPtr skybox = camera->getGameObject()->getComponent<Skybox>();
            if (skybox != nullptr && skybox->isEnabled() && skybox->getMaterial() != nullptr)
            {
                return skybox->getMaterial();
            }
        }

        if (mSceneSkybox != nullptr && mSceneSkybox->isEnabled())
        {
            return mSceneSkybox->getMaterial();
        }

        return nullptr;
    }

    //--------------------------------------------------------------------------

    TResult ForwardRenderPipeline::renderSkybox(RHIContext *ctx, Camera *camera, Material *skyboxMaterial)
    {
        if (skyboxMaterial == nullptr)
        {
            return T3D_OK;
        }

        Section skyboxSection(ctx, activeProfiler(), "Skybox");

        TechniqueInstancePtr tech = skyboxMaterial->getCurrentTechnique();
        if (tech == nullptr)
        {
            return T3D_OK;
        }

        const auto itrPass = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeForwardBase);
        if (itrPass == tech->getPassInstances().end() || itrPass->second == nullptr)
        {
            return T3D_OK;
        }

        PassInstance *pass = itrPass->second;

        ShaderVariantInstance *vsInstance = pass->getCurrentVertexShader();
        if (vsInstance == nullptr || vsInstance->getShaderVariant() == nullptr)
        {
            return T3D_OK;
        }

        TResult vbRet = ensureFullscreenVB();
        if (T3D_FAILED(vbRet))
        {
            return vbRet;
        }

        // InputLayout 是跟 VS 字节码绑定的，shader 变体一换就得重建
        if (mSkyboxVertexDecl == nullptr
            || mSkyboxVertexDeclShader != vsInstance->getShaderVariant())
        {
            VertexAttributes attrs;
            attrs.push_back(VertexAttribute(
                0, 0,
                VertexAttribute::Type::E_VAT_FLOAT3,
                VertexAttribute::Semantic::E_VAS_POSITION, 0));

            mSkyboxVertexDecl = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attrs, vsInstance->getShaderVariant());
            mSkyboxVertexDeclShader = vsInstance->getShaderVariant();

            if (mSkyboxVertexDecl == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_RENDER, "Failed to create skybox vertex declaration !");
                return T3D_ERR_RES_LOAD_FAILED;
            }
        }

        // 天空盒 VS 靠 inverse(VP) 把裁剪空间的角点反投影回世界空间求采样方向
        const Matrix4 &matVP = ctx->getProjViewMatrix();
        skyboxMaterial->setMatrix("tiny3d_MatrixInvVP", matVP.inverse());

        Transform3D *xformCamera = static_cast<Transform3D *>(camera->getGameObject()->getTransformNode());
        Vector4 cameraWorldPos(xformCamera->getLocalToWorldTransform().getTranslation(), REAL_ONE);
        skyboxMaterial->setVector("tiny3d_CameraWorldPos", cameraWorldPos);

        Real flipSign = ctx->isProjectionFlipped() ? -REAL_ONE : REAL_ONE;
        Real reversedZFlag = mActiveCameraReversedZ ? REAL_ONE : REAL_ZERO;
        Real farNdcZ = mActiveCameraReversedZ ? REAL_ZERO : REAL_ONE;
        skyboxMaterial->setVector("tiny3d_ProjectionParams", Vector4(flipSign, REAL_ONE, reversedZFlag, farNdcZ));

        RenderState *renderState = pass->getPass()->getRenderState();
        if (renderState == nullptr)
        {
            renderState = tech->getTechnique()->getRenderState();
        }

        setupRenderState(ctx, renderState);
        setupShaders(ctx, skyboxMaterial, pass);

        setCachedPrimitiveType(ctx, PrimitiveType::kTriangleList);
        setCachedVertexDeclaration(ctx, mSkyboxVertexDecl);
        ctx->setVertexBuffer(0, mSkyboxVB.get(), sizeof(Vector3), 0);

        ctx->render(3, 0);
        mFrameStats.totalDrawCalls++;
        mFrameStats.forwardDrawCalls++;
        invalidateRHIStateCache();

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult ForwardRenderPipeline::setupForwardPassMatrices(RHIContext *ctx, Material *material)
    {
        material->setMatrix("tiny3d_MatrixV", ctx->getViewMatrix());
        material->setMatrix("tiny3d_MatrixP", ctx->getProjMatrix());
        material->setMatrix("tiny3d_MatrixVP", ctx->getProjViewMatrix());
        material->setMatrix("tiny3d_MatrixLightSpaceVP", mLightSpaceMatrix);

        // tiny3d_ProjectionParams:
        //   x = +1.0 正常, -1.0 forward pass 投影 Y 翻转（OpenGL RTT）
        //   y = +1.0 shadow map 未翻转, -1.0 shadow map Y 翻转
        //   z = +1.0 Reversed-Z 激活, 0.0 Standard-Z
        //   w = 远平面 NDC Z（Standard-Z: 1.0, Reversed-Z: 0.0）
        Real flipSign = ctx->isProjectionFlipped() ? -REAL_ONE : REAL_ONE;
        Real shadowFlipSign = mShadowMapFlipped ? -REAL_ONE : REAL_ONE;
        Real reversedZFlag = mActiveCameraReversedZ ? REAL_ONE : REAL_ZERO;
        Real farNdcZ = mActiveCameraReversedZ ? REAL_ZERO : REAL_ONE;
        material->setVector("tiny3d_ProjectionParams", Vector4(flipSign, shadowFlipSign, reversedZFlag, farNdcZ));

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult ForwardRenderPipeline::setupShadowPassMatrices(RHIContext *ctx, Material *material)
    {
        material->setMatrix("tiny3d_MatrixLightSpaceVP", ctx->getProjViewMatrix());
        return T3D_OK;
    }
    
    //--------------------------------------------------------------------------

    void ForwardRenderPipeline::buildLightBatches()
    {
        ColorRGBA ambientColor(0.0f, 0.0f, 0.0f, 0.0f);
        TArray<DirectionalLight *> dirLights;
        TArray<PointLight *> pointLights;
        TArray<SpotLight *> spotLights;

        if (mImportantDirLight != nullptr)
        {
            dirLights.push_back(mImportantDirLight);
        }

        for (Light *light : mOrderedLights)
        {
            if (light == nullptr)
            {
                continue;
            }

            switch (light->getLightType())
            {
            case LightType::kAmbient:
                {
                    AmbientLight *amb = static_cast<AmbientLight *>(light);
                    ambientColor = amb->getColor();
                    ambientColor.alpha() = amb->getIntensity();
                }
                break;
            case LightType::kDirectional:
                {
                    DirectionalLight *dir = static_cast<DirectionalLight *>(light);
                    if (dir != mImportantDirLight)
                    {
                        dirLights.push_back(dir);
                    }
                }
                break;
            case LightType::kPoint:
                pointLights.push_back(static_cast<PointLight *>(light));
                break;
            case LightType::kSpot:
                spotLights.push_back(static_cast<SpotLight *>(light));
                break;
            default:
                break;
            }
        }

        const size_t dirBatchCount = dirLights.size();
        const size_t pointBatchCount = (pointLights.size() + kMaxPointLights - 1) / kMaxPointLights;
        const size_t spotBatchCount = (spotLights.size() + kMaxSpotLights - 1) / kMaxSpotLights;
        const size_t totalBatches = std::max<size_t>({1, dirBatchCount, pointBatchCount, spotBatchCount});

        mLightBatches.clear();
        mLightBatches.resize(totalBatches);

        // 环境光仅在第 0 批（ForwardBase）生效，ForwardAdd 批次保持为 0 避免重复累加
        mLightBatches[0].ambientColor = ambientColor;

        // 填充各批次方向光
        for (size_t i = 0; i < dirLights.size(); ++i)
        {
            DirectionalLight *light = dirLights[i];
            LightBatch &batch = mLightBatches[i];

            ColorRGBA color = light->getColor();
            color.alpha() = light->getDiffuseIntensity();
            batch.dirLightColor = color;

            Transform3D *xform = static_cast<Transform3D *>(light->getGameObject()->getTransformNode());
            const Matrix4 &mat = xform->getLocalToWorldTransform().getAffineMatrix();
            const float specularIntensity = light->getSpecularIntensity();
            batch.dirLightDir = Vector4(mat[0][2], mat[1][2], mat[2][2], specularIntensity);
        }

        // 填充各批次点光源（每批最多 kMaxPointLights = 4 盏）
        for (size_t i = 0; i < pointLights.size(); ++i)
        {
            PointLight *light = pointLights[i];
            const size_t batchIdx = i / kMaxPointLights;
            const size_t slot = i % kMaxPointLights;
            LightBatch &batch = mLightBatches[batchIdx];

            ColorRGBA &lightColor = batch.pointLightColor[slot];
            lightColor.red() = light->getColor().red();
            lightColor.green() = light->getColor().green();
            lightColor.blue() = light->getColor().blue();
            lightColor.alpha() = light->getDiffuseIntensity();

            Vector4f &lightPos = batch.pointLightPos[slot];
            Transform3D *xform = static_cast<Transform3D *>(light->getGameObject()->getTransformNode());
            const Vector3 &pos = xform->getLocalToWorldTransform().getTranslation();
            lightPos[0] = pos[0];
            lightPos[1] = pos[1];
            lightPos[2] = pos[2];
            lightPos[3] = light->getSpecularIntensity();

            Vector4f &lightAttenuation = batch.pointLightAttenuation[slot];
            lightAttenuation[0] = light->getAttenuationConstant();
            lightAttenuation[1] = light->getAttenuationLinear();
            lightAttenuation[2] = light->getAttenuationQuadratic();
            lightAttenuation[3] = 0.0f;

            batch.pointLightCount++;
        }

        // 填充各批次聚光灯（每批最多 kMaxSpotLights = 4 盏）
        for (size_t i = 0; i < spotLights.size(); ++i)
        {
            SpotLight *light = spotLights[i];
            const size_t batchIdx = i / kMaxSpotLights;
            const size_t slot = i % kMaxSpotLights;
            LightBatch &batch = mLightBatches[batchIdx];

            ColorRGBA &lightColor = batch.spotLightColor[slot];
            lightColor.red() = light->getColor().red();
            lightColor.green() = light->getColor().green();
            lightColor.blue() = light->getColor().blue();
            lightColor.alpha() = light->getDiffuseIntensity();

            Vector4f &lightPos = batch.spotLightPos[slot];
            Transform3D *xform = static_cast<Transform3D *>(light->getGameObject()->getTransformNode());
            const Vector3 &pos = xform->getLocalToWorldTransform().getTranslation();
            lightPos[0] = pos[0];
            lightPos[1] = pos[1];
            lightPos[2] = pos[2];
            lightPos[3] = light->getSpecularIntensity();

            Vector4f &lightDir = batch.spotLightDir[slot];
            const Matrix4 &mat = xform->getLocalTransform().getAffineMatrix();
            lightDir[0] = mat[0][2];
            lightDir[1] = mat[1][2];
            lightDir[2] = mat[2][2];
            lightDir[3] = Math::cos(light->getInnerCutoffAngle() * 0.5f);

            Vector4f &attenuation = batch.spotLightAttenuation[slot];
            attenuation[0] = light->getAttenuationConstant();
            attenuation[1] = light->getAttenuationLinear();
            attenuation[2] = light->getAttenuationQuadratic();
            attenuation[3] = Math::cos(light->getCutoffAngle() * 0.5f);

            batch.spotLightCount++;
        }

        // 同步缓存第 0 批数组成员
        mPointLightColor = mLightBatches[0].pointLightColor;
        mPointLightPos = mLightBatches[0].pointLightPos;
        mPointLightAttenuation = mLightBatches[0].pointLightAttenuation;
        mSpotLightColor = mLightBatches[0].spotLightColor;
        mSpotLightPos = mLightBatches[0].spotLightPos;
        mSpotLightDir = mLightBatches[0].spotLightDir;
        mSpotLightAttenuation = mLightBatches[0].spotLightAttenuation;
    }

    //--------------------------------------------------------------------------

    TResult ForwardRenderPipeline::applyLightBatch(Material *material, size_t batchIndex)
    {
        if (material == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        if (mLightBatches.empty())
        {
            buildLightBatches();
        }

        if (batchIndex >= mLightBatches.size())
        {
            return T3D_ERR_OUT_OF_BOUND;
        }

        const LightBatch &batch = mLightBatches[batchIndex];

        material->setColor("tiny3d_AmbientLight", batch.ambientColor);
        material->setColor("tiny3d_DirLightColor", batch.dirLightColor);
        material->setVector("tiny3d_DirLightDir", batch.dirLightDir);

        material->setColorArray("tiny3d_PointLightColor", batch.pointLightColor);
        material->setVectorArray("tiny3d_PointLightPos", batch.pointLightPos);
        material->setVectorArray("tiny3d_PointLightAttenuation", batch.pointLightAttenuation);

        material->setColorArray("tiny3d_SpotLightColor", batch.spotLightColor);
        material->setVectorArray("tiny3d_SpotLightPos", batch.spotLightPos);
        material->setVectorArray("tiny3d_SpotLightDir", batch.spotLightDir);
        material->setVectorArray("tiny3d_SpotLightAttenuation", batch.spotLightAttenuation);

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult ForwardRenderPipeline::setupLights(RHIContext *ctx, Material *material)
    {
        (void)ctx;
        return applyLightBatch(material, 0);
    }

    //--------------------------------------------------------------------------

    TResult ForwardRenderPipeline::setupRenderState(RHIContext *ctx, RenderState *renderState,
        RasterizerOverride rasterizerOverride, const Material *material)
    {
        if (renderState != nullptr)
        {
            BlendStatePtr overlayBlend;
            DepthStencilStatePtr overlayDepth;
            RasterizerStatePtr overrideRaster;

            BlendState *blendState = renderState->getBlendState();
            DepthStencilState *depthStencilState = renderState->getDepthStencilState();
            RasterizerState *rasterState = renderState->getRasterizerState();

            if (rasterizerOverride != RasterizerOverride::kNone)
            {
                RasterizerDesc rasterDesc = renderState->getRasterizerDesc();
                rasterDesc.FillMode = PolygonMode::kWireframe;
                rasterDesc.SlopeScaledDepthBias = 0.0f;
                // D3D11 线框把 MaxDepthSlope 当成 1.0。SlopeScaledDepthBias 一旦到 -1，
                // 深度会被减出 [0,1] 再被 DepthClip 裁掉，叠线整层消失。
                // Reversed-Z 下深度靠近相机方向为正（更大），因此叠加线框偏移取 +1.0f。
                const Real overlayBias = mActiveCameraReversedZ ? REAL_ONE : -REAL_ONE;
                rasterDesc.DepthBias = (rasterizerOverride == RasterizerOverride::kWireframeOverlay) ? overlayBias : 0.0f;
                overrideRaster = T3D_RENDER_STATE_MGR.loadRasterizerState(rasterDesc);
                rasterState = overrideRaster.get();
            }
            else if (mActiveCameraReversedZ)
            {
                const RasterizerDesc &srcRaster = renderState->getRasterizerDesc();
                if (srcRaster.DepthBias != REAL_ZERO || srcRaster.SlopeScaledDepthBias != REAL_ZERO)
                {
                    RasterizerDesc reversedRaster = srcRaster;
                    reversedRaster.DepthBias = -reversedRaster.DepthBias;
                    reversedRaster.SlopeScaledDepthBias = -reversedRaster.SlopeScaledDepthBias;
                    reversedRaster.DepthBiasClamp = -reversedRaster.DepthBiasClamp;
                    overrideRaster = T3D_RENDER_STATE_MGR.loadRasterizerState(reversedRaster);
                    rasterState = overrideRaster.get();
                }
            }

            if (rasterizerOverride == RasterizerOverride::kWireframeOverlay)
            {
                // 材质默认 DepthFunc 是 Less。第一遍已经写过同等深度，线框片元会被丢掉。
                DepthStencilDesc depthDesc = renderState->getDepthStencilDesc();
                depthDesc.DepthWriteEnable = false;
                depthDesc.DepthFunc = mActiveCameraReversedZ
                    ? CompareFunction::kGreaterEqual : CompareFunction::kLessEqual;
                overlayDepth = T3D_RENDER_STATE_MGR.loadDepthStencilState(depthDesc);
                depthStencilState = overlayDepth.get();

                // 原材质着色和表面同色，线叠上去看不见。Zero+Zero 画出黑线。
                BlendDesc blendDesc = renderState->getBlendDesc();
                BlendDesc::RTBlendDesc &rt = blendDesc.RenderTargetStates[0];
                rt.BlendEnable = true;
                rt.SrcBlend = BlendFactor::kZero;
                rt.DestBlend = BlendFactor::kZero;
                rt.BlendOp = BlendOperation::kAdd;
                rt.SrcBlendAlpha = BlendFactor::kZero;
                rt.DstBlendAlpha = BlendFactor::kOne;
                overlayBlend = T3D_RENDER_STATE_MGR.loadBlendState(blendDesc);
                blendState = overlayBlend.get();
            }
            else if (mActiveCameraReversedZ)
            {
                const DepthStencilDesc &srcDepth = renderState->getDepthStencilDesc();
                if (srcDepth.DepthTestEnable)
                {
                    const CompareFunction reversedFunc = reverseCompareFunction(srcDepth.DepthFunc);
                    if (reversedFunc != srcDepth.DepthFunc)
                    {
                        DepthStencilDesc reversedDepth = srcDepth;
                        reversedDepth.DepthFunc = reversedFunc;
                        overlayDepth = T3D_RENDER_STATE_MGR.loadDepthStencilState(reversedDepth);
                        depthStencilState = overlayDepth.get();
                    }
                }
            }

            if (blendState != nullptr)
            {
                setCachedBlendState(ctx, blendState);
            }

            if (depthStencilState != nullptr)
            {
                setCachedDepthStencilState(ctx, depthStencilState);
            }

            if (rasterState != nullptr)
            {
                setCachedRasterizerState(ctx, rasterState);
            }
        }

        // 独立于 BlendState* 缓存下发材质实例 BlendConstant，避免共享同一 BlendState 的材质互相覆盖
        if (material != nullptr && rasterizerOverride != RasterizerOverride::kWireframeOverlay)
        {
            setCachedBlendConstant(ctx, material->getBlendConstant());
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult ForwardRenderPipeline::setupForwardAddRenderState(RHIContext *ctx, RenderState *renderState,
        RasterizerOverride rasterizerOverride, const Material *material)
    {
        BlendDesc blendDesc;
        DepthStencilDesc depthDesc;
        RasterizerDesc rasterDesc;

        if (renderState != nullptr)
        {
            blendDesc = renderState->getBlendDesc();
            depthDesc = renderState->getDepthStencilDesc();
            rasterDesc = renderState->getRasterizerDesc();
        }

        // 若 Pass 未显式开启混合，默认强制使用 One + One 加法混合
        BlendDesc::RTBlendDesc &rt = blendDesc.RenderTargetStates[0];
        if (!rt.BlendEnable)
        {
            rt.BlendEnable = true;
            rt.SrcBlend = BlendFactor::kOne;
            rt.DestBlend = BlendFactor::kOne;
            rt.BlendOp = BlendOperation::kAdd;
            rt.SrcBlendAlpha = BlendFactor::kOne;
            rt.DstBlendAlpha = BlendFactor::kOne;
            rt.BlendOpAlpha = BlendOperation::kAdd;
        }

        // ForwardAdd 叠加在已有表面上：关闭深度写入，并将默认的 Less 提升为 LessEqual（Reversed-Z 下翻转为 GreaterEqual）以通过相同深度片元
        depthDesc.DepthWriteEnable = false;
        if (depthDesc.DepthFunc == CompareFunction::kLess)
        {
            depthDesc.DepthFunc = CompareFunction::kLessEqual;
        }
        if (mActiveCameraReversedZ && depthDesc.DepthTestEnable)
        {
            depthDesc.DepthFunc = reverseCompareFunction(depthDesc.DepthFunc);
        }

        if (rasterizerOverride != RasterizerOverride::kNone)
        {
            rasterDesc.FillMode = PolygonMode::kWireframe;
        }
        else if (mActiveCameraReversedZ && (rasterDesc.DepthBias != REAL_ZERO || rasterDesc.SlopeScaledDepthBias != REAL_ZERO))
        {
            rasterDesc.DepthBias = -rasterDesc.DepthBias;
            rasterDesc.SlopeScaledDepthBias = -rasterDesc.SlopeScaledDepthBias;
            rasterDesc.DepthBiasClamp = -rasterDesc.DepthBiasClamp;
        }

        BlendStatePtr addBlend = T3D_RENDER_STATE_MGR.loadBlendState(blendDesc);
        DepthStencilStatePtr addDepth = T3D_RENDER_STATE_MGR.loadDepthStencilState(depthDesc);
        RasterizerStatePtr addRaster = T3D_RENDER_STATE_MGR.loadRasterizerState(rasterDesc);

        if (addBlend != nullptr)
        {
            setCachedBlendState(ctx, addBlend.get());
        }
        if (material != nullptr)
        {
            setCachedBlendConstant(ctx, material->getBlendConstant());
        }
        if (addDepth != nullptr)
        {
            setCachedDepthStencilState(ctx, addDepth.get());
        }
        if (addRaster != nullptr)
        {
            setCachedRasterizerState(ctx, addRaster.get());
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult ForwardRenderPipeline::setupWorldMatrix(RHIContext *ctx, Renderable *renderable, Material *material, PassInstance *pass)
    {
        ShaderVariantInstance *vertexShader = (pass != nullptr) ? pass->getCurrentVertexShader() : nullptr;
        if (vertexShader != nullptr)
        {
            const int32_t perDrawIdx = vertexShader->findConstantBufferIndex("Tiny3DPerDraw");
            ConstantBufferRange ringRange;
            if (perDrawIdx >= 0 && mOcclusionCuller.getPerDrawRange(renderable, ringRange))
            {
                const ConstantBuffers &origCBs = vertexShader->getConstantBuffers();
                if (static_cast<size_t>(perDrawIdx) < origCBs.size() && origCBs[perDrawIdx] != nullptr)
                {
                    if (vertexShader->hasDirtyConstantBuffersExcluding(static_cast<size_t>(perDrawIdx)))
                    {
                        uint32_t startSlot = 0;
                        vertexShader->updateConstantBuffersExcluding(static_cast<size_t>(perDrawIdx), startSlot);
                        mTmpVSConstantBuffers.assign(origCBs.begin(), origCBs.end());
                        mTmpVSConstantBufferRanges.assign(origCBs.size(), ConstantBufferRange{});
                        mTmpVSConstantBuffers[perDrawIdx] = mOcclusionCuller.getRingConstantBuffer();
                        mTmpVSConstantBufferRanges[perDrawIdx] = ringRange;
                        ctx->setVSConstantBuffers(startSlot, mTmpVSConstantBuffers, mTmpVSConstantBufferRanges);
                    }
                    else
                    {
                        ctx->setVSConstantBuffer(origCBs[perDrawIdx]->getBinding(),
                            mOcclusionCuller.getRingConstantBuffer(), ringRange);
                    }
                }
                return T3D_OK;
            }
        }

        Transform3D *xformNode = static_cast<Transform3D *>(renderable->getGameObject()->getTransformNode());
        if (xformNode != nullptr)
        {
            const Transform &xform = xformNode->getLocalToWorldTransform();
            material->setMatrix("tiny3d_ObjectToWorld", xform.getAffineMatrix());
            Matrix4 matWorld2Obj = xform.getAffineMatrix().inverse();
            material->setMatrix("tiny3d_WorldToObject", matWorld2Obj);

            if (vertexShader != nullptr)
            {
                uint32_t startSlot = 0;
                vertexShader->updateConstantBuffers(startSlot);
                if (!vertexShader->getConstantBuffers().empty())
                {
                    ctx->setVSConstantBuffers(startSlot, vertexShader->getConstantBuffers());
                }
            }
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void ForwardRenderPipeline::bindIdentityWorldMatrix(RHIContext *ctx, Material *material, PassInstance *pass)
    {
        ShaderVariantInstance *vertexShader = (pass != nullptr) ? pass->getCurrentVertexShader() : nullptr;
        if (vertexShader != nullptr)
        {
            const int32_t perDrawIdx = vertexShader->findConstantBufferIndex("Tiny3DPerDraw");
            ConstantBufferRange ringRange;
            if (perDrawIdx >= 0 && mOcclusionCuller.getIdentityPerDrawRange(ringRange))
            {
                const ConstantBuffers &origCBs = vertexShader->getConstantBuffers();
                if (static_cast<size_t>(perDrawIdx) < origCBs.size() && origCBs[perDrawIdx] != nullptr)
                {
                    if (vertexShader->hasDirtyConstantBuffersExcluding(static_cast<size_t>(perDrawIdx)))
                    {
                        uint32_t startSlot = 0;
                        vertexShader->updateConstantBuffersExcluding(static_cast<size_t>(perDrawIdx), startSlot);
                        mTmpVSConstantBuffers.assign(origCBs.begin(), origCBs.end());
                        mTmpVSConstantBufferRanges.assign(origCBs.size(), ConstantBufferRange{});
                        mTmpVSConstantBuffers[perDrawIdx] = mOcclusionCuller.getRingConstantBuffer();
                        mTmpVSConstantBufferRanges[perDrawIdx] = ringRange;
                        ctx->setVSConstantBuffers(startSlot, mTmpVSConstantBuffers, mTmpVSConstantBufferRanges);
                    }
                    else
                    {
                        ctx->setVSConstantBuffer(origCBs[perDrawIdx]->getBinding(),
                            mOcclusionCuller.getRingConstantBuffer(), ringRange);
                    }
                }
                return;
            }
        }

        material->setMatrix("tiny3d_ObjectToWorld", Matrix4::IDENTITY);
        material->setMatrix("tiny3d_WorldToObject", Matrix4::IDENTITY);

        if (vertexShader != nullptr)
        {
            uint32_t startSlot = 0;
            vertexShader->updateConstantBuffers(startSlot);
            if (!vertexShader->getConstantBuffers().empty())
            {
                ctx->setVSConstantBuffers(startSlot, vertexShader->getConstantBuffers());
            }
        }
    }

    //--------------------------------------------------------------------------

    bool ForwardRenderPipeline::canDynamicBatch(const Renderable *renderable) const
    {
        if (renderable == nullptr)
        {
            return false;
        }

        const bool batchEnabled = isDynamicBatchEnabled()
            || (Agent::getInstancePtr() != nullptr && T3D_AGENT.getSettings().renderSettings.enableDynamicBatch);
        if (!batchEnabled)
        {
            return false;
        }

        if (renderable->getPrimitiveType() != PrimitiveType::kTriangleList)
        {
            return false;
        }

        // 必须是普通静态 Geometry，排除 SkinnedGeometry 派生类
        if (rttr::rttr_cast<const Geometry *>(renderable) == nullptr
            || rttr::rttr_cast<const SkinnedGeometry *>(renderable) != nullptr)
        {
            return false;
        }

        const Geometry *geometry = static_cast<const Geometry *>(renderable);
        const Mesh *mesh = geometry->getMeshObject();
        const SubMesh *submesh = geometry->getSubMeshObject();
        if (mesh == nullptr || submesh == nullptr)
        {
            return false;
        }

        if (renderable->getVertexBuffers().size() != 1 || renderable->getVertexDeclaration() == nullptr)
        {
            return false;
        }

        if (mesh->getVertices().size() != 1
            || mesh->getVertices()[0].Data == nullptr
            || mesh->getVertices()[0].DataSize == 0
            || mesh->getVertexStrides().empty()
            || mesh->getVertexStrides()[0] == 0)
        {
            return false;
        }

        const Buffer &ibData = submesh->getIndices();
        if (ibData.Data == nullptr || ibData.DataSize == 0 || renderable->getIndexBuffer() == nullptr)
        {
            return false;
        }

        const uint32_t stride = mesh->getVertexStrides()[0];
        const uint32_t vertexCount = static_cast<uint32_t>(mesh->getVertices()[0].DataSize / stride);
        const uint32_t maxObjVerts = (mMaxNumOfVertexInMethForDynamicBatch > 0)
            ? mMaxNumOfVertexInMethForDynamicBatch
            : kMaxBatchObjectVertices;
        if (vertexCount == 0 || vertexCount > maxObjVerts || vertexCount > kMaxBatchVertices)
        {
            return false;
        }

        const uint32_t idxElemSize = submesh->is16Bits() ? sizeof(uint16_t) : sizeof(uint32_t);
        const uint32_t indexCount = static_cast<uint32_t>(ibData.DataSize / idxElemSize);
        if (indexCount == 0 || indexCount > kMaxBatchIndices)
        {
            return false;
        }

        bool hasPos = false;
        for (const auto &attr : renderable->getVertexDeclaration()->getAttributes())
        {
            if (attr.getSlot() != 0 || attr.getInputRate() != VertexAttribute::InputRate::kPerVertex)
            {
                return false;
            }
            const auto sem = attr.getSemantic();
            if (sem == VertexAttribute::Semantic::E_VAS_BLENDWEIGHT
                || sem == VertexAttribute::Semantic::E_VAS_BLENDINDICES)
            {
                return false;
            }
            if (sem == VertexAttribute::Semantic::E_VAS_POSITION && attr.getSemanticIndex() == 0)
            {
                if (attr.getType() != VertexAttribute::Type::E_VAT_FLOAT3
                    && attr.getType() != VertexAttribute::Type::E_VAT_FLOAT4)
                {
                    return false;
                }
                hasPos = true;
            }
            else if (sem == VertexAttribute::Semantic::E_VAS_NORMAL
                || sem == VertexAttribute::Semantic::E_VAS_TANGENT
                || sem == VertexAttribute::Semantic::E_VAS_BINORMAL)
            {
                if (attr.getType() != VertexAttribute::Type::E_VAT_FLOAT3
                    && attr.getType() != VertexAttribute::Type::E_VAT_FLOAT4)
                {
                    return false;
                }
            }
        }

        if (!hasPos)
        {
            return false;
        }

        GameObject *go = renderable->getGameObject();
        Transform3D *xform = (go != nullptr) ? static_cast<Transform3D *>(go->getTransformNode()) : nullptr;
        if (xform == nullptr)
        {
            return false;
        }

        Matrix3 mat3x3;
        xform->getLocalToWorldTransform().getAffineMatrix().extractMatrix(mat3x3);
        if (Math::abs(mat3x3.determinant()) <= Real(1e-6))
        {
            return false;
        }

        return true;
    }

    //--------------------------------------------------------------------------

    TResult ForwardRenderPipeline::setupBatch()
    {
        mPreparedGroups.clear();
        mBatchPoolUsedCount = 0;

        const bool batchEnabled = isDynamicBatchEnabled()
            || (Agent::getInstancePtr() != nullptr && T3D_AGENT.getSettings().renderSettings.enableDynamicBatch);
        if (!batchEnabled)
        {
            for (const auto &camPair : mRenderQueue)
            {
                for (const auto &queuePair : camPair.second)
                {
                    for (const auto &groupPair : queuePair.second)
                    {
                        mFrameStats.unbatchedObjects += static_cast<uint32_t>(groupPair.second.size());
                    }
                }
            }
            return T3D_OK;
        }

        struct BucketKey
        {
            uint32_t declHash   {0};
            uint32_t stride     {0};
            bool     negScaling {false};

            bool operator<(const BucketKey &rhs) const
            {
                if (declHash != rhs.declHash)
                {
                    return declHash < rhs.declHash;
                }
                if (stride != rhs.stride)
                {
                    return stride < rhs.stride;
                }
                return negScaling < rhs.negScaling;
            }
        };

        auto flushChunk = [this](const TArray<Renderable *> &chunk,
            VertexDeclaration *vertexDecl, uint32_t stride,
            uint32_t totalVertices, uint32_t totalIndices,
            PreparedRenderGroup &outPrepared)
        {
            if (chunk.size() <= 1)
            {
                for (Renderable *r : chunk)
                {
                    outPrepared.unbatched.emplace_back(r);
                }
                return;
            }

            const size_t vbDataSize = static_cast<size_t>(totalVertices) * stride;
            const size_t ibDataSize = static_cast<size_t>(totalIndices) * sizeof(uint16_t);

            mBatchCPUertices.resize(vbDataSize);
            mBatchCPUIndices.resize(totalIndices);

            const VertexAttribute *posAttr = nullptr;
            const VertexAttribute *normalAttr = nullptr;
            const VertexAttribute *tangentAttr = nullptr;
            const VertexAttribute *binormalAttr = nullptr;

            for (const auto &attr : vertexDecl->getAttributes())
            {
                if (attr.getSemanticIndex() != 0)
                {
                    continue;
                }
                switch (attr.getSemantic())
                {
                case VertexAttribute::Semantic::E_VAS_POSITION:
                    posAttr = &attr;
                    break;
                case VertexAttribute::Semantic::E_VAS_NORMAL:
                    normalAttr = &attr;
                    break;
                case VertexAttribute::Semantic::E_VAS_TANGENT:
                    tangentAttr = &attr;
                    break;
                case VertexAttribute::Semantic::E_VAS_BINORMAL:
                    binormalAttr = &attr;
                    break;
                default:
                    break;
                }
            }

            uint32_t baseVertexOffset = 0;
            uint32_t baseIndexOffset = 0;

            for (Renderable *r : chunk)
            {
                const Geometry *geometry = static_cast<const Geometry *>(r);
                const Mesh *mesh = geometry->getMeshObject();
                const SubMesh *submesh = geometry->getSubMeshObject();

                const Buffer &srcVB = mesh->getVertices()[0];
                const Buffer &srcIB = submesh->getIndices();
                const uint32_t vCount = static_cast<uint32_t>(srcVB.DataSize / stride);
                const bool is16Bit = submesh->is16Bits();
                const uint32_t iCount = static_cast<uint32_t>(srcIB.DataSize / (is16Bit ? sizeof(uint16_t) : sizeof(uint32_t)));

                uint8_t *dstVtxBase = mBatchCPUertices.data() + static_cast<size_t>(baseVertexOffset) * stride;
                memcpy(dstVtxBase, srcVB.Data, static_cast<size_t>(vCount) * stride);

                Transform3D *xform = static_cast<Transform3D *>(r->getGameObject()->getTransformNode());
                const Matrix4 &worldMat = xform->getLocalToWorldTransform().getAffineMatrix();
                Matrix3 world3x3;
                worldMat.extractMatrix(world3x3);
                Matrix3 normalMat = world3x3.inverse().transpose();
                if (normalMat == Matrix3::ZERO)
                {
                    normalMat = world3x3;
                }

                for (uint32_t v = 0; v < vCount; ++v)
                {
                    uint8_t *vtxPtr = dstVtxBase + static_cast<size_t>(v) * stride;

                    if (posAttr != nullptr)
                    {
                        float *p = reinterpret_cast<float *>(vtxPtr + posAttr->getOffset());
                        const Vector3 worldPos = worldMat.transformAffine(Vector3(p[0], p[1], p[2]));
                        p[0] = static_cast<float>(worldPos.x());
                        p[1] = static_cast<float>(worldPos.y());
                        p[2] = static_cast<float>(worldPos.z());
                    }

                    auto transformDirAttr = [&normalMat](uint8_t *basePtr, const VertexAttribute *attr)
                    {
                        if (attr == nullptr)
                        {
                            return;
                        }
                        float *d = reinterpret_cast<float *>(basePtr + attr->getOffset());
                        Vector3 worldDir = normalMat * Vector3(d[0], d[1], d[2]);
                        worldDir.normalize();
                        d[0] = static_cast<float>(worldDir.x());
                        d[1] = static_cast<float>(worldDir.y());
                        d[2] = static_cast<float>(worldDir.z());
                    };

                    transformDirAttr(vtxPtr, normalAttr);
                    transformDirAttr(vtxPtr, tangentAttr);
                    transformDirAttr(vtxPtr, binormalAttr);
                }

                uint16_t *dstIdxBase = mBatchCPUIndices.data() + baseIndexOffset;
                if (is16Bit)
                {
                    const uint16_t *srcIndices16 = reinterpret_cast<const uint16_t *>(srcIB.Data);
                    for (uint32_t idx = 0; idx < iCount; ++idx)
                    {
                        dstIdxBase[idx] = static_cast<uint16_t>(srcIndices16[idx] + baseVertexOffset);
                    }
                }
                else
                {
                    const uint32_t *srcIndices32 = reinterpret_cast<const uint32_t *>(srcIB.Data);
                    for (uint32_t idx = 0; idx < iCount; ++idx)
                    {
                        dstIdxBase[idx] = static_cast<uint16_t>(srcIndices32[idx] + baseVertexOffset);
                    }
                }

                baseVertexOffset += vCount;
                baseIndexOffset += iCount;
            }

            const size_t slotIdx = mBatchPoolUsedCount++;
            if (mBatchVBPool.size() <= slotIdx)
            {
                mBatchVBPool.resize(slotIdx + 1, nullptr);
            }
            if (mBatchIBPool.size() <= slotIdx)
            {
                mBatchIBPool.resize(slotIdx + 1, nullptr);
            }

            VertexBufferPtr &batchVB = mBatchVBPool[slotIdx];
            if (batchVB == nullptr || batchVB->getBufferSize() < vbDataSize || batchVB->getVertexSize() != stride)
            {
                const uint32_t allocVerts = std::max<uint32_t>(kMaxBatchVertices, totalVertices);
                Buffer initVB;
                initVB.DataSize = static_cast<size_t>(allocVerts) * stride;
                initVB.Data = T3D_POD_NEW_ARRAY(uint8_t, initVB.DataSize);
                memcpy(initVB.Data, mBatchCPUertices.data(), vbDataSize);
                if (initVB.DataSize > vbDataSize)
                {
                    memset(initVB.Data + vbDataSize, 0, initVB.DataSize - vbDataSize);
                }

                batchVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
                    stride, allocVerts, initVB, MemoryType::kBoth, Usage::kDynamic, kCPUWrite);
                initVB.release();
                if (batchVB != nullptr)
                {
                    batchVB->setDebugName("Dynamic Batch VB " + std::to_string(slotIdx));
                }
            }
            else
            {
                Buffer writeVB;
                writeVB.Data = mBatchCPUertices.data();
                writeVB.DataSize = vbDataSize;
                batchVB->writeData(0, writeVB, true);
                writeVB.Data = nullptr;
            }

            IndexBufferPtr &batchIB = mBatchIBPool[slotIdx];
            if (batchIB == nullptr || batchIB->getBufferSize() < ibDataSize)
            {
                const uint32_t allocIndices = std::max<uint32_t>(kMaxBatchIndices, totalIndices);
                Buffer initIB;
                initIB.DataSize = static_cast<size_t>(allocIndices) * sizeof(uint16_t);
                initIB.Data = T3D_POD_NEW_ARRAY(uint8_t, initIB.DataSize);
                memcpy(initIB.Data, mBatchCPUIndices.data(), ibDataSize);
                if (initIB.DataSize > ibDataSize)
                {
                    memset(initIB.Data + ibDataSize, 0, initIB.DataSize - ibDataSize);
                }

                batchIB = T3D_RENDER_BUFFER_MGR.loadIndexBuffer(
                    IndexType::E_IT_16BITS, allocIndices, initIB, MemoryType::kBoth, Usage::kDynamic, kCPUWrite);
                initIB.release();
                if (batchIB != nullptr)
                {
                    batchIB->setDebugName("Dynamic Batch IB " + std::to_string(slotIdx));
                }
            }
            else
            {
                Buffer writeIB;
                writeIB.Data = reinterpret_cast<uint8_t *>(mBatchCPUIndices.data());
                writeIB.DataSize = ibDataSize;
                batchIB->writeData(0, writeIB, true);
                writeIB.Data = nullptr;
            }

            if (batchVB != nullptr && batchIB != nullptr)
            {
                DynamicBatchDrawItem drawItem;
                drawItem.vertexDecl = vertexDecl;
                drawItem.vb = batchVB;
                drawItem.ib = batchIB;
                drawItem.stride = stride;
                drawItem.indexCount = totalIndices;
                outPrepared.batches.push_back(drawItem);

                mFrameStats.dynamicBatchCount++;
                mFrameStats.batchedObjects += static_cast<uint32_t>(chunk.size());
                mFrameStats.batchedVertices += totalVertices;
                mFrameStats.batchedIndices += totalIndices;
            }
            else
            {
                for (Renderable *r : chunk)
                {
                    outPrepared.unbatched.emplace_back(r);
                }
            }
        };

        for (const auto &camPair : mRenderQueue)
        {
            Camera *camera = camPair.first;
            if (camera != nullptr && camera->isOcclusionCullingEnabled())
            {
                for (const auto &queuePair : camPair.second)
                {
                    for (const auto &groupPair : queuePair.second)
                    {
                        mFrameStats.unbatchedObjects += static_cast<uint32_t>(groupPair.second.size());
                    }
                }
                continue;
            }
            for (const auto &queuePair : camPair.second)
            {
                const uint32_t queue = queuePair.first;
                // 透明队列需要按物体深度从后往前逐个混合绘制，仅对不透明队列做动态合批
                if (queue >= ShaderLab::kBuiltinQueueTransparent)
                {
                    for (const auto &groupPair : queuePair.second)
                    {
                        mFrameStats.unbatchedObjects += static_cast<uint32_t>(groupPair.second.size());
                    }
                    continue;
                }

                for (const auto &groupPair : queuePair.second)
                {
                    Material *material = groupPair.first;
                    const Renderables &renderables = groupPair.second;
                    if (renderables.size() <= 1)
                    {
                        mFrameStats.unbatchedObjects += static_cast<uint32_t>(renderables.size());
                        continue;
                    }

                    PreparedRenderGroup prepared;
                    TMap<BucketKey, TArray<Renderable *>> buckets;

                    for (Renderable *r : renderables)
                    {
                        if (!canDynamicBatch(r))
                        {
                            prepared.unbatched.emplace_back(r);
                            continue;
                        }

                        const Geometry *geometry = static_cast<const Geometry *>(r);
                        const Mesh *mesh = geometry->getMeshObject();
                        VertexDeclaration *decl = r->getVertexDeclaration();
                        Transform3D *xform = static_cast<Transform3D *>(r->getGameObject()->getTransformNode());
                        Matrix3 mat3x3;
                        xform->getLocalToWorldTransform().getAffineMatrix().extractMatrix(mat3x3);

                        BucketKey key;
                        key.declHash = decl->hash();
                        key.stride = mesh->getVertexStrides()[0];
                        key.negScaling = (mat3x3.determinant() < REAL_ZERO);

                        buckets[key].push_back(r);
                    }

                    for (const auto &bucketPair : buckets)
                    {
                        const TArray<Renderable *> &bucketList = bucketPair.second;
                        if (bucketList.size() <= 1)
                        {
                            for (Renderable *r : bucketList)
                            {
                                prepared.unbatched.emplace_back(r);
                            }
                            continue;
                        }

                        TArray<Renderable *> currentChunk;
                        currentChunk.reserve(bucketList.size());
                        uint32_t currentVerts = 0;
                        uint32_t currentIndices = 0;
                        const uint32_t stride = bucketPair.first.stride;
                        VertexDeclaration *decl = bucketList[0]->getVertexDeclaration();

                        for (Renderable *r : bucketList)
                        {
                            const Geometry *geometry = static_cast<const Geometry *>(r);
                            const Mesh *mesh = geometry->getMeshObject();
                            const SubMesh *submesh = geometry->getSubMeshObject();
                            const uint32_t vCount = static_cast<uint32_t>(mesh->getVertices()[0].DataSize / stride);
                            const uint32_t idxElemSize = submesh->is16Bits() ? sizeof(uint16_t) : sizeof(uint32_t);
                            const uint32_t iCount = static_cast<uint32_t>(submesh->getIndices().DataSize / idxElemSize);

                            if (!currentChunk.empty()
                                && (currentVerts + vCount > kMaxBatchVertices
                                    || currentIndices + iCount > kMaxBatchIndices))
                            {
                                flushChunk(currentChunk, decl, stride, currentVerts, currentIndices, prepared);
                                currentChunk.clear();
                                currentVerts = 0;
                                currentIndices = 0;
                            }

                            currentChunk.push_back(r);
                            currentVerts += vCount;
                            currentIndices += iCount;
                        }

                        if (!currentChunk.empty())
                        {
                            flushChunk(currentChunk, decl, stride, currentVerts, currentIndices, prepared);
                        }
                    }

                    mFrameStats.unbatchedObjects += static_cast<uint32_t>(prepared.unbatched.size());

                    if (!prepared.batches.empty())
                    {
                        PreparedGroupKey groupKey {camera, queue, material};
                        mPreparedGroups.emplace(groupKey, std::move(prepared));
                    }
                }
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void ForwardRenderPipeline::submitRenderGroup(RHIContext *ctx, Camera *camera, uint32_t queue,
        Material *material, const Renderables &renderables, PassInstance *pass)
    {
        PreparedGroupKey key {camera, queue, material};
        const auto itr = mPreparedGroups.find(key);
        if (itr == mPreparedGroups.end() || itr->second.batches.empty())
        {
            for (const auto &renderable : renderables)
            {
                submitRenderable(ctx, renderable, material, pass);
            }
            return;
        }

        const PreparedRenderGroup &prepared = itr->second;

        // 合批顶点已在 CPU 变换至世界空间，将模型矩阵设为单位矩阵并刷新 VS 常量缓冲
        bindIdentityWorldMatrix(ctx, material, pass);

        setCachedPrimitiveType(ctx, PrimitiveType::kTriangleList);

        for (const DynamicBatchDrawItem &batch : prepared.batches)
        {
            setCachedVertexDeclaration(ctx, batch.vertexDecl);
            setCachedVertexBuffer(ctx, batch.vb.get(), batch.stride, 0);
            ctx->setIndexBuffer(batch.ib);
            ctx->render(batch.indexCount, 0, 0);
            mFrameStats.totalDrawCalls++;
        }

        for (Renderable *renderable : prepared.unbatched)
        {
            submitRenderable(ctx, renderable, material, pass);
        }
    }

    //--------------------------------------------------------------------------

    void ForwardRenderPipeline::invalidateRHIStateCache()
    {
        mCachedBlendState = nullptr;
        mHasCachedBlendConstant = false;
        mCachedDepthStencilState = nullptr;
        mCachedRasterizerState = nullptr;
        mCachedVertexDecl = nullptr;
        mCachedVertexBuffer = nullptr;
        mCachedVertexStride = 0;
        mCachedVertexOffset = 0;
        mHasCachedPrimitiveType = false;
        mHasCachedVertexDecl = false;
        mHasCachedVertexBuffer = false;
    }

    void ForwardRenderPipeline::setCachedBlendState(RHIContext *ctx, BlendState *state)
    {
        if (state != mCachedBlendState)
        {
            mCachedBlendState = state;
            ctx->setBlendState(state);
        }
    }

    void ForwardRenderPipeline::setCachedBlendConstant(RHIContext *ctx, const ColorRGBA &color)
    {
        if (!mHasCachedBlendConstant || color != mCachedBlendConstant)
        {
            mCachedBlendConstant = color;
            mHasCachedBlendConstant = true;
            ctx->setBlendConstant(color);
        }
    }

    void ForwardRenderPipeline::setCachedDepthStencilState(RHIContext *ctx, DepthStencilState *state)
    {
        if (state != mCachedDepthStencilState)
        {
            mCachedDepthStencilState = state;
            ctx->setDepthStencilState(state);
        }
    }

    void ForwardRenderPipeline::setCachedRasterizerState(RHIContext *ctx, RasterizerState *state)
    {
        if (state != mCachedRasterizerState)
        {
            mCachedRasterizerState = state;
            ctx->setRasterizerState(state);
        }
    }

    void ForwardRenderPipeline::setCachedPrimitiveType(RHIContext *ctx, PrimitiveType primitive)
    {
        if (!mHasCachedPrimitiveType || primitive != mCachedPrimitiveType)
        {
            mCachedPrimitiveType = primitive;
            mHasCachedPrimitiveType = true;
            ctx->setPrimitiveType(primitive);
        }
    }

    void ForwardRenderPipeline::setCachedVertexDeclaration(RHIContext *ctx, VertexDeclaration *decl)
    {
        if (!mHasCachedVertexDecl || decl != mCachedVertexDecl)
        {
            mCachedVertexDecl = decl;
            mHasCachedVertexDecl = true;
            ctx->setVertexDeclaration(decl);
        }
    }

    void ForwardRenderPipeline::setCachedVertexBuffer(RHIContext *ctx, VertexBuffer *vb, uint32_t stride, uint32_t offset)
    {
        if (!mHasCachedVertexBuffer
            || vb != mCachedVertexBuffer
            || stride != mCachedVertexStride
            || offset != mCachedVertexOffset)
        {
            mCachedVertexBuffer = vb;
            mCachedVertexStride = stride;
            mCachedVertexOffset = offset;
            mHasCachedVertexBuffer = true;
            ctx->setVertexBuffer(0, vb, stride, offset);
        }
    }

    //--------------------------------------------------------------------------

    void ForwardRenderPipeline::submitRenderable(RHIContext *ctx, Renderable *renderable, Material *material, PassInstance *pass)
    {
        // 设置渲染对象的世界变换
        setupWorldMatrix(ctx, renderable, material, pass);

        // 设置渲染图元类型
        setCachedPrimitiveType(ctx, renderable->getPrimitiveType());

        // 设置 vertex declaration
        setCachedVertexDeclaration(ctx, renderable->getVertexDeclaration());

        // 设置 vertex buffer（单流走缓存 + 零堆分配单槽位路径）
        const VertexBuffers &vbs = renderable->getVertexBuffers();
        const VertexStrides &strides = renderable->getVertexStrides();
        const VertexOffsets &offsets = renderable->getVertexOffsets();
        if (vbs.size() == 1 && strides.size() == 1 && offsets.size() == 1)
        {
            setCachedVertexBuffer(ctx, vbs[0].get(), strides[0], offsets[0]);
        }
        else
        {
            mHasCachedVertexBuffer = false;
            mCachedVertexBuffer = nullptr;
            ctx->setVertexBuffers(0, vbs, strides, offsets);
        }

        IndexBuffer *ib = renderable->getIndexBuffer();
        if (ib != nullptr)
        {
            // 需要索引缓冲区，设置 index buffer
            ctx->setIndexBuffer(ib);
            // render
            ctx->render(ib->getIndexCount(), 0, 0);
            mFrameStats.totalDrawCalls++;
        }
        else
        {
            VertexBuffer *vb = renderable->getVertexBuffers().front();
            const uint32_t vertexCount = renderable->getVertexCount();
            const uint32_t startVertex = renderable->getVertexStart();

            // 没有索引缓冲区，直接非索引 render（支持共享 VB 子范围）
            ctx->render((vertexCount > 0) ? vertexCount : vb->getVertexCount(), startVertex);
            mFrameStats.totalDrawCalls++;
        }
    }

    //--------------------------------------------------------------------------

    Vector3 ForwardRenderPipeline::computeRenderableWorldCenter(Renderable *renderable) const
    {
        if (renderable == nullptr)
        {
            return Vector3::ZERO;
        }

        GameObject *go = renderable->getGameObject();
        Transform3D *xform = (go != nullptr) ? static_cast<Transform3D *>(go->getTransformNode()) : nullptr;

        Bound *bound = renderable->getRenderBound();
        if (bound == nullptr && go != nullptr)
        {
            const auto bounds = go->getComponents<Bound>();
            for (const auto &candidate : bounds)
            {
                if (candidate != nullptr && candidate->isEnabled())
                {
                    bound = candidate.get();
                    break;
                }
            }
        }
        else if (bound != nullptr && !bound->isEnabled())
        {
            bound = nullptr;
        }

        if (bound != nullptr)
        {
            switch (bound->getType())
            {
            case Bound::Type::SPHERE:
                {
                    SphereBound *sphereBound = static_cast<SphereBound *>(bound);
                    if (xform != nullptr)
                    {
                        return xform->getLocalToWorldTransform().getAffineMatrix() * sphereBound->getOriginalSphere().getCenter();
                    }
                    return sphereBound->getSphere().getCenter();
                }
            case Bound::Type::AABB:
                {
                    AabbBound *aabbBound = static_cast<AabbBound *>(bound);
                    if (xform != nullptr)
                    {
                        return xform->getLocalToWorldTransform().getAffineMatrix() * aabbBound->getOriginalAabb().getCenter();
                    }
                    return aabbBound->getAabb().getCenter();
                }
            case Bound::Type::OBB:
                {
                    ObbBound *obbBound = static_cast<ObbBound *>(bound);
                    if (xform != nullptr)
                    {
                        return xform->getLocalToWorldTransform().getAffineMatrix() * obbBound->getOriginalObb().getCenter();
                    }
                    return obbBound->getObb().getCenter();
                }
            case Bound::Type::CAPSULE:
                {
                    CapsuleBound *capsuleBound = static_cast<CapsuleBound *>(bound);
                    if (xform != nullptr)
                    {
                        return xform->getLocalToWorldTransform().getAffineMatrix() * capsuleBound->getOriginalCapsule().getCenter();
                    }
                    return capsuleBound->getCapsule().getCenter();
                }
            default:
                break;
            }
        }

        if (xform != nullptr)
        {
            return xform->getLocalToWorldTransform().getTranslation();
        }

        return Vector3::ZERO;
    }

    //--------------------------------------------------------------------------

    TResult ForwardRenderPipeline::setupShaders(RHIContext *ctx, Material *material, PassInstance *pass)
    {
        if (pass == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }
        return pass->bind(ctx, material);
    }

    //--------------------------------------------------------------------------

    void ForwardRenderPipeline::invokeCameraBehaviours(RHIContext *ctx, Camera *camera, bool preRender)
    {
        if (camera == nullptr || camera->getGameObject() == nullptr)
        {
            return;
        }

        auto behaviours = camera->getGameObject()->getComponents<CameraBehaviour>();
        for (auto &b : behaviours)
        {
            if (b != nullptr && b->isActiveAndEnabled())
            {
                if (preRender)
                {
                    b->onPreRender(ctx);
                }
                else
                {
                    b->onPostRender(ctx);
                }
            }
        }
    }

    //--------------------------------------------------------------------------

    RenderTexture *ForwardRenderPipeline::runCameraPostprocessing(
        RHIContext *ctx, Camera *camera, RenderTexture *src)
    {
        if (src == nullptr || camera == nullptr || camera->getGameObject() == nullptr)
        {
            return src;
        }

        TArray<CameraEffectBehaviour *> enabled;
        for (const auto &item : camera->getGameObject()->getAllComponents())
        {
            if (item.second == nullptr)
            {
                continue;
            }

            Behaviour *behaviour = item.second->asBehaviour();
            if (behaviour == nullptr)
            {
                continue;
            }

            CameraEffectBehaviour *effect = behaviour->asCameraEffectBehaviour();
            if (effect != nullptr && effect->isActiveAndEnabled())
            {
                enabled.push_back(effect);
            }
        }

        if (enabled.empty())
        {
            return src;
        }

        // TUnorderedMultimap 返回顺序不保证稳定，必须显式排序
        std::stable_sort(enabled.begin(), enabled.end(),
            [](const CameraEffectBehaviour *a, const CameraEffectBehaviour *b)
            {
                return a->getEffectOrder() < b->getEffectOrder();
            });

        RenderTexture *cur = resolveIfMultisampled(ctx, src);

        for (CameraEffectBehaviour *effect : enabled)
        {
            RenderTexture *dst = acquireTempRT(cur->getWidth(), cur->getHeight(), cur->getPixelFormat());
            if (dst == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_RENDER, "Failed to acquire temp RT for camera post-processing");
                break;
            }

            RenderTexture *depth = nullptr;
            if (camera->getSrcRenderTarget() != nullptr)
            {
                depth = camera->getSrcRenderTarget()->getDepthStencil().get();
            }

            effect->onRenderImage(ctx, cur, dst, depth);

            if (cur != src)
            {
                releaseTempRT(cur);
            }
            cur = dst;
        }

        return cur;
    }

    //--------------------------------------------------------------------------

    RenderTexture *ForwardRenderPipeline::resolveIfMultisampled(RHIContext *ctx, RenderTexture *src)
    {
        if (src == nullptr || ctx == nullptr)
        {
            return src;
        }

        PixelBuffer *pixelBuffer = src->getPixelBuffer();
        const bool canSample = pixelBuffer != nullptr
            && (pixelBuffer->getGPUAccess() & kGPUShaderResource) != 0;
        if (src->getMSAADesc().Count <= 1 && canSample)
        {
            return src;
        }

        RenderTexture *resolved = acquireTempRT(src->getWidth(), src->getHeight(), src->getPixelFormat());
        if (resolved == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "Failed to acquire temp RT for MSAA resolve");
            return src;
        }

        const Vector3 fullSize(static_cast<Real>(src->getWidth()),
            static_cast<Real>(src->getHeight()), REAL_ONE);
        ctx->blit(src, resolved, Vector3::ZERO, fullSize, Vector3::ZERO);
        return resolved;
    }

    //--------------------------------------------------------------------------

    RenderTexture *ForwardRenderPipeline::acquireTempRT(uint32_t width, uint32_t height, PixelFormat format)
    {
        TempRTKey key;
        key.width = width;
        key.height = height;
        key.format = format;

        TArray<RenderTexturePtr> &bucket = mTempRTPool[key];
        RenderTexturePtr rt;
        if (!bucket.empty())
        {
            rt = bucket.back();
            bucket.pop_back();
        }
        else
        {
            String name = "__@$TempRT_";
            name += std::to_string(mTempRTSerial++);
            name += "$@__";
            rt = T3D_TEXTURE_MGR.createRenderTexture(name, width, height, format, 1, 1, 0, true, kCPUNone);
            if (rt == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_RENDER, "Failed to create temp render texture %ux%u", width, height);
                return nullptr;
            }
        }

        mTempRTInUse.push_back(rt);
        return rt.get();
    }

    //--------------------------------------------------------------------------

    void ForwardRenderPipeline::releaseTempRT(RenderTexture *rt)
    {
        if (rt == nullptr)
        {
            return;
        }

        for (auto it = mTempRTInUse.begin(); it != mTempRTInUse.end(); ++it)
        {
            if (it->get() == rt)
            {
                TempRTKey key;
                key.width = rt->getWidth();
                key.height = rt->getHeight();
                key.format = rt->getPixelFormat();
                mTempRTPool[key].push_back(*it);
                mTempRTInUse.erase(it);
                return;
            }
        }
    }

    //--------------------------------------------------------------------------

    void ForwardRenderPipeline::clearTempRTPool()
    {
        for (auto &rt : mTempRTInUse)
        {
            if (rt != nullptr)
            {
                T3D_TEXTURE_MGR.unload(rt);
            }
        }
        mTempRTInUse.clear();

        for (auto &bucket : mTempRTPool)
        {
            for (auto &rt : bucket.second)
            {
                if (rt != nullptr)
                {
                    T3D_TEXTURE_MGR.unload(rt);
                }
            }
        }
        mTempRTPool.clear();
    }

    //--------------------------------------------------------------------------

    TResult ForwardRenderPipeline::ensureFullscreenVB()
    {
        if (mSkyboxVB != nullptr)
        {
            return T3D_OK;
        }

        const Vector3 vertices[3] =
        {
            Vector3(-REAL_ONE, -REAL_ONE, REAL_ONE),
            Vector3( 3 * REAL_ONE, -REAL_ONE, REAL_ONE),
            Vector3(-REAL_ONE,  3 * REAL_ONE, REAL_ONE),
        };

        Buffer vbData;
        vbData.DataSize = sizeof(vertices);
        vbData.Data = T3D_POD_NEW_ARRAY(uint8_t, vbData.DataSize);
        memcpy(vbData.Data, vertices, vbData.DataSize);

        mSkyboxVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
            sizeof(Vector3), 3, vbData,
            MemoryType::kVRAM, Usage::kImmutable, kCPUNone);

        if (mSkyboxVB == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "Failed to create fullscreen vertex buffer !");
            return T3D_ERR_RES_LOAD_FAILED;
        }
        mSkyboxVB->setDebugName("Fullscreen Triangle VB");

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult ForwardRenderPipeline::drawFullscreen(RHIContext *ctx, Material *material, RenderTexture *src, RenderTexture *dst)
    {
        if (ctx == nullptr || material == nullptr || src == nullptr || dst == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        TResult vbRet = ensureFullscreenVB();
        if (T3D_FAILED(vbRet))
        {
            return vbRet;
        }

        TechniqueInstancePtr tech = material->getCurrentTechnique();
        if (tech == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "drawFullscreen: material has no current technique");
            return T3D_ERR_INVALID_PARAM;
        }

        const auto itrPass = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeForwardBase);
        if (itrPass == tech->getPassInstances().end() || itrPass->second == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "drawFullscreen: material has no ForwardBase pass");
            return T3D_ERR_INVALID_PARAM;
        }

        PassInstance *pass = itrPass->second;
        ShaderVariantInstance *vsInstance = pass->getCurrentVertexShader();
        if (vsInstance == nullptr || vsInstance->getShaderVariant() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "drawFullscreen: material has no vertex shader");
            return T3D_ERR_INVALID_PARAM;
        }

        if (mPostProcessVertexDecl == nullptr
            || mPostProcessVertexDeclShader != vsInstance->getShaderVariant())
        {
            VertexAttributes attrs;
            attrs.push_back(VertexAttribute(
                0, 0,
                VertexAttribute::Type::E_VAT_FLOAT3,
                VertexAttribute::Semantic::E_VAS_POSITION, 0));

            mPostProcessVertexDecl = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attrs, vsInstance->getShaderVariant());
            mPostProcessVertexDeclShader = vsInstance->getShaderVariant();
            if (mPostProcessVertexDecl == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_RENDER, "Failed to create post-process vertex declaration !");
                return T3D_ERR_RES_LOAD_FAILED;
            }
        }

        // 后处理源是单 mip RT。默认 SamplerDesc.MipFilter=kLinear 在 GL 上会
        // 绑成 GL_LINEAR_MIPMAP_LINEAR，缺 mip 链时 texture() 恒返回黑
        //（灰度/染色=黑屏，反相=白屏）。全屏 pass 是 1:1 逐像素，用 Point。
        SamplerDesc samplerDesc;
        samplerDesc.MinFilter = FilterOptions::kPoint;
        samplerDesc.MagFilter = FilterOptions::kPoint;
        samplerDesc.MipFilter = FilterOptions::kNone;
        samplerDesc.AddressU = TextureAddressMode::kClamp;
        samplerDesc.AddressV = TextureAddressMode::kClamp;
        samplerDesc.AddressW = TextureAddressMode::kClamp;
        src->setSamplerDesc(samplerDesc);
        material->setTexture("_MainTex", src->getUUID());

        RenderTargetPtr rt = RenderTarget::create(dst);
        if (rt == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        ctx->setRenderTarget(rt);
        Viewport vp;
        ctx->setViewport(vp);
        ctx->clearColor(ColorRGB::BLACK);

        RenderState *renderState = pass->getPass()->getRenderState();
        if (renderState == nullptr)
        {
            renderState = tech->getTechnique()->getRenderState();
        }

        setupRenderState(ctx, renderState);
        setupShaders(ctx, material, pass);

        ctx->beginPass();
        invalidateRHIStateCache();
        setCachedPrimitiveType(ctx, PrimitiveType::kTriangleList);
        setCachedVertexDeclaration(ctx, mPostProcessVertexDecl);
        ctx->setVertexBuffer(0, mSkyboxVB.get(), sizeof(Vector3), 0);
        ctx->render(3, 0);
        ctx->endPass();
        ctx->reset();
        invalidateRHIStateCache();

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    bool ForwardRenderPipeline::isSpecialBlendFactor(BlendFactor factor)
    {
        switch (factor)
        {
        case BlendFactor::kBlendConstant:
        case BlendFactor::kOneMinusBlendConstant:
        case BlendFactor::kSrc1Color:
        case BlendFactor::kOneMinusSrc1Color:
        case BlendFactor::kSrc1Alpha:
        case BlendFactor::kOneMinusSrc1Alpha:
            return true;
        default:
            return false;
        }
    }

    //--------------------------------------------------------------------------

    bool ForwardRenderPipeline::materialUsesSpecialBlend(const Material *material)
    {
        if (material == nullptr)
        {
            return false;
        }

        TechniqueInstancePtr tech = material->getCurrentTechnique();
        if (tech == nullptr)
        {
            return false;
        }

        RenderState *rs = nullptr;
        const auto itrPass = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeForwardBase);
        if (itrPass != tech->getPassInstances().end() && itrPass->second != nullptr)
        {
            rs = itrPass->second->getPass()->getRenderState();
        }
        if (rs == nullptr)
        {
            rs = tech->getTechnique()->getRenderState();
        }
        if (rs == nullptr)
        {
            return false;
        }

        const BlendDesc::RTBlendDesc &rt = rs->getBlendDesc().RenderTargetStates[0];
        if (!rt.BlendEnable)
        {
            return false;
        }

        return isSpecialBlendFactor(rt.SrcBlend)
            || isSpecialBlendFactor(rt.DestBlend)
            || isSpecialBlendFactor(rt.SrcBlendAlpha)
            || isSpecialBlendFactor(rt.DstBlendAlpha);
    }

    //--------------------------------------------------------------------------

    bool ForwardRenderPipeline::materialSupportsOITBuild(const Material *material)
    {
        if (material == nullptr)
        {
            return false;
        }

        TechniqueInstancePtr tech = material->getCurrentTechnique();
        if (tech == nullptr)
        {
            return false;
        }

        const auto itrOit = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeOITBuild);
        if (itrOit == tech->getPassInstances().end() || itrOit->second == nullptr)
        {
            return false;
        }

        return !materialUsesSpecialBlend(material);
    }

    //--------------------------------------------------------------------------

    bool ForwardRenderPipeline::cameraHasOITBuildRenderables(Camera *camera) const
    {
        const auto itr = mRenderQueue.find(camera);
        if (itr == mRenderQueue.end())
        {
            return false;
        }

        for (const auto &qPair : itr->second)
        {
            const uint32_t queue = qPair.first;
            if (queue < ShaderLab::kBuiltinQueueTransparent || queue >= ShaderLab::kBuiltinQueueOverlay)
            {
                continue;
            }

            for (const auto &gPair : qPair.second)
            {
                Material *material = gPair.first;
                if (!gPair.second.empty() && materialSupportsOITBuild(material))
                {
                    return true;
                }
            }
        }

        return false;
    }

    //--------------------------------------------------------------------------

    bool ForwardRenderPipeline::resolveRenderTargetSizeAndMSAA(RenderTarget *rt,
        uint32_t &outWidth, uint32_t &outHeight, uint32_t &outMaxSamples)
    {
        outWidth = 0;
        outHeight = 0;
        outMaxSamples = 1;

        if (rt == nullptr)
        {
            return false;
        }

        if (rt->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            RenderWindow *win = rt->getRenderWindow();
            if (win == nullptr)
            {
                return false;
            }
            const RenderWindowDesc &desc = win->getDescriptor();
            outWidth = desc.Width;
            outHeight = desc.Height;
            outMaxSamples = std::max<uint32_t>(1u, desc.MSAA.Count);
            if (rt->getDepthStencil() != nullptr)
            {
                outMaxSamples = std::max(outMaxSamples, rt->getDepthStencil()->getMSAADesc().Count);
            }
            return (outWidth > 0 && outHeight > 0);
        }

        if (!rt->getAttachmentSize(outWidth, outHeight) || outWidth == 0 || outHeight == 0)
        {
            return false;
        }

        if (rt->getNumOfRenderTextures() > 0 && rt->getRenderTexture(0) != nullptr)
        {
            outMaxSamples = std::max(outMaxSamples, rt->getRenderTexture(0)->getMSAADesc().Count);
        }
        if (rt->getDepthStencil() != nullptr)
        {
            outMaxSamples = std::max(outMaxSamples, rt->getDepthStencil()->getMSAADesc().Count);
        }

        return true;
    }

    //--------------------------------------------------------------------------

    bool ForwardRenderPipeline::ensureOITPipelineResources(RHIContext *ctx)
    {
        (void)ctx;

        if (mOITShadersAttempted)
        {
            return mOITShadersReady;
        }
        mOITShadersAttempted = true;

        if (T3D_FAILED(ensureFullscreenVB()))
        {
            return false;
        }

        ShaderPtr dummyVS;
        ShaderPtr dummyClearPS;
        ShaderPtr dummyResolvePS;
        ShaderPtr dummyResolveReversedZPS;
        mOITFullscreenVS = compileBuiltinOITShader("FullscreenVS", SHADER_STAGE::kVertex,
            kOITFullscreenVSHLSL, kOITFullscreenVSGL, dummyVS);
        mOITClearPS = compileBuiltinOITShader("ClearPS", SHADER_STAGE::kPixel,
            kOITClearPSHLSL, kOITClearPSGL, dummyClearPS);
        mOITResolvePS = compileBuiltinOITShader("ResolvePS", SHADER_STAGE::kPixel,
            kOITResolvePSHLSL, kOITResolvePSGL, dummyResolvePS);
        mOITResolveReversedZPS = compileBuiltinOITShader("ResolveReversedZPS", SHADER_STAGE::kPixel,
            kOITResolveReversedZPSHLSL, kOITResolveReversedZPSGL, dummyResolveReversedZPS);

        if (dummyVS != nullptr)
        {
            mOITDummyShaders.push_back(dummyVS);
        }
        if (dummyClearPS != nullptr)
        {
            mOITDummyShaders.push_back(dummyClearPS);
        }
        if (dummyResolvePS != nullptr)
        {
            mOITDummyShaders.push_back(dummyResolvePS);
        }
        if (dummyResolveReversedZPS != nullptr)
        {
            mOITDummyShaders.push_back(dummyResolveReversedZPS);
        }

        if (mOITFullscreenVS == nullptr || mOITClearPS == nullptr
            || mOITResolvePS == nullptr || mOITResolveReversedZPS == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "ForwardRenderPipeline : failed to compile builtin PPLL OIT shaders !");
            return false;
        }

        VertexAttributes attrs;
        attrs.push_back(VertexAttribute(
            0, 0,
            VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_POSITION, 0));
        mOITFullscreenVertexDecl = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attrs, mOITFullscreenVS);

        RasterizerDesc rasterDesc;
        rasterDesc.CullMode = CullingMode::kNone;
        rasterDesc.FillMode = PolygonMode::kSolid;
        mOITFullscreenRasterizer = T3D_RENDER_STATE_MGR.loadRasterizerState(rasterDesc);

        DepthStencilDesc noDepthDesc;
        noDepthDesc.DepthTestEnable = false;
        noDepthDesc.DepthWriteEnable = false;
        mOITNoDepthState = T3D_RENDER_STATE_MGR.loadDepthStencilState(noDepthDesc);

        BlendDesc noColorDesc;
        noColorDesc.RenderTargetStates[0].BlendEnable = false;
        noColorDesc.RenderTargetStates[0].ColorMask = 0;
        mOITNoColorBlendState = T3D_RENDER_STATE_MGR.loadBlendState(noColorDesc);

        BlendDesc resolveDesc;
        BlendDesc::RTBlendDesc &rt = resolveDesc.RenderTargetStates[0];
        rt.BlendEnable = true;
        rt.SrcBlend = BlendFactor::kOne;
        rt.DestBlend = BlendFactor::kSrcAlpha;
        rt.BlendOp = BlendOperation::kAdd;
        rt.SrcBlendAlpha = BlendFactor::kZero;
        rt.DstBlendAlpha = BlendFactor::kOne;
        rt.BlendOpAlpha = BlendOperation::kAdd;
        mOITResolveBlendState = T3D_RENDER_STATE_MGR.loadBlendState(resolveDesc);

        mOITShadersReady = (mOITFullscreenVertexDecl != nullptr
            && mOITFullscreenRasterizer != nullptr
            && mOITNoDepthState != nullptr
            && mOITNoColorBlendState != nullptr
            && mOITResolveBlendState != nullptr);

        if (!mOITShadersReady)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "ForwardRenderPipeline : failed to create PPLL OIT pipeline states !");
        }

        return mOITShadersReady;
    }

    //--------------------------------------------------------------------------

    ForwardRenderPipeline::OITResources *ForwardRenderPipeline::acquireOITResources(uint32_t width, uint32_t height)
    {
        if (width == 0 || height == 0)
        {
            return nullptr;
        }

        const OITSizeKey key { width, height };
        auto itr = mOITResourcePool.find(key);
        if (itr != mOITResourcePool.end())
        {
            itr->second.lastUsedFrame = mOITFrameCounter;
            return &itr->second;
        }

        const uint64_t totalNodes64 = static_cast<uint64_t>(width) * static_cast<uint64_t>(height) * static_cast<uint64_t>(mOITNodesPerPixel);
        if (totalNodes64 == 0 || totalNodes64 > static_cast<uint64_t>(std::numeric_limits<uint32_t>::max()))
        {
            return nullptr;
        }
        const uint32_t capacity = static_cast<uint32_t>(totalNodes64);

        const String headsName = "__@$OITHeads_" + std::to_string(++mOITResourceSerial) + "$@__";
        RenderTexturePtr heads = T3D_TEXTURE_MGR.createRenderTexture(
            headsName, width, height, PixelFormat::E_PF_R32_UINT,
            1, 1, 0, false, kCPUNone, kGPUUnorderedAccess);

        StructuredBufferDesc nodesDesc;
        nodesDesc.kind = StructuredBufferKind::kStructured;
        nodesDesc.elementSize = kOITNodeSize;
        nodesDesc.elementCount = capacity;
        nodesDesc.hasCounter = true;
        StructuredBufferPtr nodes = T3D_RENDER_BUFFER_MGR.loadStructuredBuffer(
            nodesDesc, MemoryType::kVRAM, Usage::kStatic, kCPUNone, kGPUUnorderedAccess);

        if (heads == nullptr || heads->getPixelBuffer() == nullptr || nodes == nullptr)
        {
            if (heads != nullptr)
            {
                T3D_TEXTURE_MGR.unload(heads);
            }
            if (!mOITAllocFallbackLogged)
            {
                mOITAllocFallbackLogged = true;
                T3D_LOG_WARNING(LOG_TAG_RENDER,
                    "ForwardRenderPipeline : failed to allocate PPLL OIT resources (%ux%u, %u nodes), falling back to kSortedAlpha.",
                    width, height, capacity);
            }
            return nullptr;
        }

        OITResources res;
        res.heads = heads;
        res.nodes = nodes;
        res.width = width;
        res.height = height;
        res.capacity = capacity;
        res.lastUsedFrame = mOITFrameCounter;

        auto inserted = mOITResourcePool.emplace(key, std::move(res));
        T3D_LOG_INFO(LOG_TAG_RENDER,
            "ForwardRenderPipeline : created PPLL OIT resources (%ux%u R32_UINT heads at u%u, %u nodes x %uB at u%u).",
            width, height, kOITHeadSlot, capacity, kOITNodeSize, kOITNodeSlot);
        return &inserted.first->second;
    }

    //--------------------------------------------------------------------------

    void ForwardRenderPipeline::pruneOITResourcePool()
    {
        for (auto itr = mOITResourcePool.begin(); itr != mOITResourcePool.end(); )
        {
            if (mOITFrameCounter > itr->second.lastUsedFrame + kOITIdleFramesBeforeEvict)
            {
                if (itr->second.heads != nullptr)
                {
                    T3D_TEXTURE_MGR.unload(itr->second.heads);
                }
                itr = mOITResourcePool.erase(itr);
            }
            else
            {
                ++itr;
            }
        }
    }

    //--------------------------------------------------------------------------

    void ForwardRenderPipeline::clearOITResourcePool()
    {
        for (auto &pair : mOITResourcePool)
        {
            if (pair.second.heads != nullptr)
            {
                T3D_TEXTURE_MGR.unload(pair.second.heads);
            }
        }
        mOITResourcePool.clear();
    }

    //--------------------------------------------------------------------------

    void ForwardRenderPipeline::clearOITResources()
    {
        clearOITResourcePool();

        mOITFullscreenVertexDecl = nullptr;
        mOITFullscreenRasterizer = nullptr;
        mOITNoDepthState = nullptr;
        mOITNoColorBlendState = nullptr;
        mOITResolveBlendState = nullptr;
        mOITFullscreenVS = nullptr;
        mOITClearPS = nullptr;
        mOITResolvePS = nullptr;
        mOITResolveReversedZPS = nullptr;
        mOITDummyShaders.clear();
        mOITShadersAttempted = false;
        mOITShadersReady = false;
        mOITCapFallbackLogged = false;
        mOITTargetFallbackLogged = false;
        mOITAllocFallbackLogged = false;
    }

    //--------------------------------------------------------------------------

    void ForwardRenderPipeline::computeRenderableViewDepthRange(Renderable *renderable,
        const Vector3 &camPos, const Vector3 &camForward, Real &outMin, Real &outMax) const
    {
        Vector3 aabbMin;
        Vector3 aabbMax;
        if (OcclusionCuller::resolveRenderableWorldAabb(renderable, aabbMin, aabbMax))
        {
            const Vector3 minCorner(
                camForward.x() >= REAL_ZERO ? aabbMin.x() : aabbMax.x(),
                camForward.y() >= REAL_ZERO ? aabbMin.y() : aabbMax.y(),
                camForward.z() >= REAL_ZERO ? aabbMin.z() : aabbMax.z());
            const Vector3 maxCorner(
                camForward.x() >= REAL_ZERO ? aabbMax.x() : aabbMin.x(),
                camForward.y() >= REAL_ZERO ? aabbMax.y() : aabbMin.y(),
                camForward.z() >= REAL_ZERO ? aabbMax.z() : aabbMin.z());
            outMin = (minCorner - camPos).dot(camForward);
            outMax = (maxCorner - camPos).dot(camForward);
            return;
        }

        const Vector3 center = computeRenderableWorldCenter(renderable);
        const Real d = (center - camPos).dot(camForward);
        outMin = d;
        outMax = d;
    }

    //--------------------------------------------------------------------------

    void ForwardRenderPipeline::drawSortedTransparentItems(RHIContext *ctx, const Vector4 &cameraWorldPos,
        RasterizerOverride rasterizerOverride, TArray<TransparentSortItem> &items)
    {
        if (items.empty())
        {
            return;
        }

        std::sort(items.begin(), items.end(),
            [](const TransparentSortItem &a, const TransparentSortItem &b)
            {
                if (a.distanceSq != b.distanceSq)
                {
                    return a.distanceSq > b.distanceSq;
                }
                return a.order < b.order;
            });

        Material *lastMaterial = nullptr;
        PassInstance *lastPass = nullptr;

        for (const TransparentSortItem &item : items)
        {
            Material *material = item.material;
            Renderable *renderable = item.renderable;

            if (material != lastMaterial)
            {
                TechniqueInstancePtr tech = material->getCurrentTechnique();
                const auto itrPass = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeForwardBase);
                PassInstance *pass = itrPass->second;

                // 设置 shadow map 纹理
                material->setTexture("shadowMap", mShadowMapRT->getDepthStencil()->getUUID());

                // 设置 material 对应的矩阵
                setupForwardPassMatrices(ctx, material);

                // 设置光照
                setupLights(ctx, material);

                // 设置相机世界位置
                material->setVector("tiny3d_CameraWorldPos", cameraWorldPos);

                RenderState *renderState = pass->getPass()->getRenderState();
                if (renderState == nullptr)
                {
                    // pass 没有设置 render state，使用 technique 的 render state
                    renderState = tech->getTechnique()->getRenderState();
                }

                // 设置对应的渲染状态（含独立缓存的 BlendConstant）
                setupRenderState(ctx, renderState, rasterizerOverride, material);

                // 设置着色器
                setupShaders(ctx, material, pass);

                lastMaterial = material;
                lastPass = pass;
            }

            const uint32_t beforeTransDraws = mFrameStats.totalDrawCalls;
            submitRenderable(ctx, renderable, material, lastPass);
            mFrameStats.forwardDrawCalls += (mFrameStats.totalDrawCalls - beforeTransDraws);

            if (mLightBatches.size() > 1 && rasterizerOverride == RasterizerOverride::kNone)
            {
                TechniqueInstancePtr tech = material->getCurrentTechnique();
                const auto itrAddPass = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeForwardAdd);
                if (itrAddPass != tech->getPassInstances().end() && itrAddPass->second != nullptr)
                {
                    PassInstance *addPass = itrAddPass->second;
                    RenderState *addRenderState = addPass->getPass()->getRenderState();
                    if (addRenderState == nullptr)
                    {
                        addRenderState = tech->getTechnique()->getRenderState();
                    }

                    setupForwardAddRenderState(ctx, addRenderState, rasterizerOverride, material);

                    for (size_t batchIdx = 1; batchIdx < mLightBatches.size(); ++batchIdx)
                    {
                        applyLightBatch(material, batchIdx);
                        setupShaders(ctx, material, addPass);
                        const uint32_t beforeTransAddDraws = mFrameStats.totalDrawCalls;
                        submitRenderable(ctx, renderable, material, addPass);
                        mFrameStats.forwardDrawCalls += (mFrameStats.totalDrawCalls - beforeTransAddDraws);
                    }

                    // 状态已被 ForwardAdd 修改，下一件透明物体需重新绑定 ForwardBase 状态与第 0 批光源
                    lastMaterial = nullptr;
                    lastPass = nullptr;
                }
            }
        }
    }

    //--------------------------------------------------------------------------
}
