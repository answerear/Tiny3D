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


#ifndef __TINY3D_H__
#define __TINY3D_H__

/**
 * \brief Core 公开头的聚合入口
 * \remarks 本文件由下面的 #include 组成。
 *          先包含全局基础（Prerequisites、ErrorDef、Typedef、Config），
 *          再按 Kernel（含 Input、UI）、Resource（含 Scene）、骨骼动画、Material、
 *          Component、Light、Bound、Performance、Serialize、ImageCodec、Render、RHI 引入对应头。
 *          定义了 T3D_OS_DESKTOP 时再包含 Meta 头。
 */

/** \brief 全局基础头：Prerequisites、ErrorDef、Typedef、Config */
// Global
#include <T3DPrerequisites.h>
#include <T3DErrorDef.h>
#include <T3DTypedef.h>
#include <T3DConfig.h>

/** \brief Kernel，以及 Input、UI */
// Kernel
#include <Kernel/T3DAgent.h>
#include <Kernel/T3DArchive.h>
#include <Kernel/T3DArchiveManager.h>
#include <Kernel/T3DCompositeArchive.h>
#include <Kernel/T3DPlugin.h>
#include <Kernel/T3DSettings.h>
#include <Kernel/T3DGameObject.h>
#include <Kernel/T3DTransform.h>
#include <Kernel/T3DPixelFormat.h>
#include <Kernel/T3DTime.h>
#include <Input/T3DInput.h>
#include <UI/T3DUIModel.h>
#include <UI/T3DUICanvas.h>
#include <UI/T3DUISystem.h>

/** \brief Resource，其中包含 Scene 与 SceneManager */
// Resource
#include <Resource/T3DResource.h>
#include <Resource/T3DResourceManager.h>
#include <Resource/T3DAssetManager.h>
#include <Resource/T3DDylib.h>
#include <Resource/T3DMaterial.h>
#include <Resource/T3DMaterialManager.h>
#include <Resource/T3DShader.h>
#include <Resource/T3DShaderManager.h>
#include <Resource/T3DTexture.h>
#include <Resource/T3DTextureManager.h>
#include <Resource/T3DPrefab.h>
#include <Resource/T3DPrefabManager.h>
#include <Resource/T3DImage.h>
#include <Resource/T3DImageManager.h>
#include <Resource/T3DScene.h>
#include <Resource/T3DSceneManager.h>
#include <Resource/T3DMesh.h>
#include <Resource/T3DSkinnedMesh.h>
#include <Resource/T3DMeshManager.h>
#include <Resource/T3DSkeleton.h>
#include <Resource/T3DSkeletonManager.h>
#include <Resource/T3DSubMesh.h>
#include <Resource/T3DSkeletalAnimation.h>
#include <Resource/T3DAnimationManager.h>


/** \brief 骨骼动画的关键帧、轨道与剪辑 */
// Skeletal Animation
#include <Animation/T3DKeyframe.h>
#include <Animation/T3DAnimationTrack.h>
#include <Animation/T3DAnimationClip.h>

/** \brief Material：Pass、Technique、着色器参数、关键字、变体与绑定 */
// Material
#include <Material/T3DPass.h>
#include <Material/T3DTechnique.h>
#include <Material/T3DShaderConstantParam.h>
#include <Material/T3DShaderSamplerParam.h>
#include <Material/T3DShaderResourceParam.h>
#include <Material/T3DShaderKeyword.h>
#include <Material/T3DShaderVariant.h>
#include <Material/T3DShaderVariantInstance.h>
#include <Material/T3DShaderBinding.h>

/** \brief Component，含 Prefab 实例、相机、变换、可渲染体与天空盒 */
// Component
#include <Component/T3DComponent.h>
#include <Component/T3DBehaviour.h>
#include <Component/T3DPropertyModification.h>
#include <Component/T3DPrefabInstance.h>
#include <Component/T3DPrefabOverrideUtil.h>
#include <Component/T3DPrefabUtility.h>
#include <Component/T3DCamera.h>
#include <Component/T3DTransformNode.h>
#include <Component/T3DTransform3D.h>
#include <Component/T3DRenderable.h>
#include <Component/T3DGeometry.h>
#include <Component/T3DSkinnedGeometry.h>
#include <Component/T3DSkybox.h>

/** \brief Light：间接光、环境光、局部光、方向光、点光与聚光 */
// Light
#include <Light/T3DLight.h>
#include <Light/T3DIndirectLight.h>
#include <Light/T3DAmbientLight.h>
#include <Light/T3DLocalLight.h>
#include <Light/T3DDirectionalLight.h>
#include <Light/T3DPointLight.h>
#include <Light/T3DSpotLight.h>

/** \brief Bound：球体、AABB、OBB、胶囊与视锥 */
// Bound
#include <Bound/T3DBound.h>
#include <Bound/T3DSphereBound.h>
#include <Bound/T3DAabbBound.h>
#include <Bound/T3DObbBound.h>
#include <Bound/T3DCapsuleBound.h>
#include <Bound/T3DFrustumBound.h>

/** \brief Performance */
// Performance
#include <Performance/T3DPerformance.h>
#include <Performance/T3DFPSCounter.h>

/** \brief 序列化：公共接口、二进制、JSON 与管理器 */
// Serialize
#include <Serializer/T3DSerializer.h>
#include <Serializer/T3DBinSerializer.h>
#include <Serializer/T3DJsonSerializer.h>
#include <Serializer/T3DSerializerManager.h>

/** \brief 图像编解码接口与基类 */
// ImageCodec
#include <ImageCodec/T3DImageCodec.h>
#include <ImageCodec/T3DImageCodecBase.h>

/** \brief Render：状态、缓冲、渲染目标、视口与 GPU 性能计数 */
// Render
#include <Render/T3DRenderConstant.h>
#include <Render/T3DVertexAttribute.h>
#include <Render/T3DRenderResource.h>
#include <Render/T3DBlendState.h>
#include <Render/T3DDepthStencilState.h>
#include <Render/T3DRasterizerState.h>
#include <Render/T3DSamplerState.h>
#include <Render/T3DRenderState.h>
#include <Render/T3DVertexDeclaration.h>
#include <Render/T3DVertexBuffer.h>
#include <Render/T3DIndexBuffer.h>
#include <Render/T3DPixelBuffer.h>
#include <Render/T3DConstantBuffer.h>
#include <Render/T3DStructuredBuffer.h>
#include <Render/T3DRenderResourceManager.h>
#include <Render/T3DRenderTarget.h>
#include <Render/T3DRenderTexture.h>
#include <Render/T3DRenderWindow.h>
#include <Render/T3DViewport.h>
#include <Render/T3DGraphics.h>
#include <Render/T3DRenderPipeline.h>
#include <Render/T3DGPUProfiler.h>

// Behaviour
#include <Behaviour/T3DCameraBehaviour.h>
#include <Behaviour/T3DCameraEffectBehaviour.h>

/** \brief RHI：上下文、资源、缓冲、渲染目标、着色器、线程与命令 */
// RHI
#include <RHI/T3DRHIRenderer.h>
#include <RHI/T3DRHIContext.h>
#include <RHI/T3DRHIResource.h>
#include <RHI/T3DRHIBlendState.h>
#include <RHI/T3DRHIDepthStencilState.h>
#include <RHI/T3DRHIRasterizerState.h>
#include <RHI/T3DRHISamplerState.h>
#include <RHI/T3DRHIVertexDeclaration.h>
#include <RHI/T3DRHIVertexBuffer.h>
#include <RHI/T3DRHIIndexBuffer.h>
#include <RHI/T3DRHIPixelBuffer.h>
#include <RHI/T3DRHIConstantBuffer.h>
#include <RHI/T3DRHIStructuredBuffer.h>
#include <RHI/T3DRHIQuery.h>
#include <RHI/T3DRHICapabilities.h>
#include <RHI/T3DRHIRenderTarget.h>
#include <RHI/T3DRHIRenderWindow.h>
#include <RHI/T3DRHIRenderTexture.h>
#include <RHI/T3DRHIShader.h>
#include <RHI/T3DRHIThread.h>
#include <RHI/T3DRHICommand.h>

#if defined(T3D_OS_DESKTOP)
/** \brief 桌面端 Meta 资源描述头，仅在定义了 T3D_OS_DESKTOP 时包含 */
#include <Meta/T3DMeta.h>
#include <Meta/T3DMetaBin.h>
#include <Meta/T3DMetaDylib.h>
#include <Meta/T3DMetaFile.h>
#include <Meta/T3DMetaFolder.h>
#include <Meta/T3DMetaMaterial.h>
#include <Meta/T3DMetaMesh.h>
#include <Meta/T3DMetaPrefab.h>
#include <Meta/T3DMetaScene.h>
#include <Meta/T3DMetaShader.h>
#include <Meta/T3DMetaShaderLab.h>
#include <Meta/T3DMetaTexture.h>
#include <Meta/T3DMetaTxt.h>
#include <Meta/T3DMetaAnimation.h>
#include <Meta/T3DMetaSkeleton.h>
#endif

#endif  /*__TINY3D_H__*/
