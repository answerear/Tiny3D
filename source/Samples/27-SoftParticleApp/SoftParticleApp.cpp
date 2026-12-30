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

#include "SoftParticleApp.h"
#include "SoftParticleBehaviour.h"
#include "SoftParticleShaders.h"

#include <algorithm>
#include <cstring>


using namespace Tiny3D;

SoftParticleApp theApp;

namespace
{
    constexpr uint32_t kCampLayerMask        = 1u << 0;
    constexpr uint32_t kParticleLayerMask    = 1u << 1;
    constexpr uint32_t kPresentQuadLayerMask = 1u << 2;
    constexpr uint32_t kAllLayerMasks        = kCampLayerMask | kParticleLayerMask | kPresentQuadLayerMask;

    void configurePointClampSampler(RenderTexture *tex)
    {
        if (tex == nullptr)
        {
            return;
        }
        SamplerDesc desc;
        desc.MinFilter = FilterOptions::kPoint;
        desc.MagFilter = FilterOptions::kPoint;
        desc.MipFilter = FilterOptions::kNone;
        desc.AddressU = TextureAddressMode::kClamp;
        desc.AddressV = TextureAddressMode::kClamp;
        desc.AddressW = TextureAddressMode::kClamp;
        desc.IsComparison = false;
        tex->setSamplerDesc(desc);
    }

    void computeCampBounds(const TArray<SoftParticleBehaviour::SceneVertex> &verts, Vector3 &outMin, Vector3 &outMax)
    {
        if (verts.empty())
        {
            outMin = Vector3::ZERO;
            outMax = Vector3::ZERO;
            return;
        }
        outMin = verts[0].position;
        outMax = verts[0].position;
        for (const auto &v : verts)
        {
            outMin = Vector3(
                std::min(outMin.x(), v.position.x()),
                std::min(outMin.y(), v.position.y()),
                std::min(outMin.z(), v.position.z()));
            outMax = Vector3(
                std::max(outMax.x(), v.position.x()),
                std::max(outMax.y(), v.position.y()),
                std::max(outMax.z(), v.position.z()));
        }
    }

    MeshPtr createCampMesh(const String &meshName, const TArray<SoftParticleBehaviour::SceneVertex> &verts, const Tiny3D::UUID &matUUID)
    {
        if (verts.empty())
        {
            return nullptr;
        }

        using SceneVertex = SoftParticleBehaviour::SceneVertex;

        VertexAttributes attrs;
        attrs.push_back(VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_POSITION, 0));
        attrs.push_back(VertexAttribute(0, sizeof(Vector3), VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_NORMAL, 0));
        attrs.push_back(VertexAttribute(0, sizeof(Vector3) * 2, VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_DIFFUSE, 0));

        Buffer vb;
        vb.DataSize = sizeof(SceneVertex) * verts.size();
        vb.Data = T3D_POD_NEW_ARRAY(uint8_t, vb.DataSize);
        std::memcpy(vb.Data, verts.data(), vb.DataSize);

        Vertices vbs(1);
        vbs[0] = vb;
        VertexStrides strides(1, sizeof(SceneVertex));
        VertexOffsets offsets(1, 0);

        SubMeshes subs;
        SubMeshPtr sub = SubMesh::create("Camp", matUUID, PrimitiveType::kTriangleList, Buffer(), false);
        sub->setVertexRange(0, static_cast<uint32_t>(verts.size()));
        subs.emplace("Camp", sub);

        return T3D_MESH_MGR.createMesh(meshName, std::move(attrs), std::move(vbs),
            std::move(strides), std::move(offsets), std::move(subs));
    }

    MeshPtr createDynamicParticleMesh(const String &meshName, const String &subName,
        uint32_t maxVertexCount, const Tiny3D::UUID &matUUID)
    {
        using ParticleVertex = SoftParticleBehaviour::ParticleVertex;

        VertexAttributes attrs;
        attrs.push_back(VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_POSITION, 0));
        attrs.push_back(VertexAttribute(0, sizeof(Vector3), VertexAttribute::Type::E_VAT_FLOAT4,
            VertexAttribute::Semantic::E_VAS_DIFFUSE, 0));
        attrs.push_back(VertexAttribute(0, sizeof(Vector3) + sizeof(float) * 4, VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_TEXCOORD, 0));

        Buffer vb;
        vb.DataSize = sizeof(ParticleVertex) * maxVertexCount;
        vb.Data = T3D_POD_NEW_ARRAY(uint8_t, vb.DataSize);
        std::memset(vb.Data, 0, vb.DataSize);

        Vertices vbs(1);
        vbs[0] = vb;
        VertexStrides strides(1, sizeof(ParticleVertex));
        VertexOffsets offsets(1, 0);

        SubMeshes subs;
        SubMeshPtr sub = SubMesh::create(subName, matUUID, PrimitiveType::kTriangleList, Buffer(), false);
        sub->setVertexRange(0, maxVertexCount);
        sub->setActiveVertexCount(0);
        subs.emplace(subName, sub);

        return T3D_MESH_MGR.createMesh(meshName, std::move(attrs), std::move(vbs),
            std::move(strides), std::move(offsets), std::move(subs),
            Vector3::ZERO, Quaternion::IDENTITY, Vector3::UNIT_SCALE, "",
            Tiny3D::UUID::INVALID, /*dynamicVertices=*/true);
    }

    MeshPtr createPresentTriangleMesh(const String &meshName, const Tiny3D::UUID &matUUID)
    {
        const Vector3 verts[3] =
        {
            Vector3(-1.0f, -1.0f, 0.0f),
            Vector3(-1.0f,  3.0f, 0.0f),
            Vector3( 3.0f, -1.0f, 0.0f),
        };

        VertexAttributes attrs;
        attrs.push_back(VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_POSITION, 0));

        Buffer vb;
        vb.DataSize = sizeof(verts);
        vb.Data = T3D_POD_NEW_ARRAY(uint8_t, vb.DataSize);
        std::memcpy(vb.Data, verts, vb.DataSize);

        Vertices vbs(1);
        vbs[0] = vb;
        VertexStrides strides(1, sizeof(Vector3));
        VertexOffsets offsets(1, 0);

        SubMeshes subs;
        SubMeshPtr sub = SubMesh::create("PresentQuad", matUUID, PrimitiveType::kTriangleList, Buffer(), false);
        sub->setVertexRange(0, 3);
        subs.emplace("PresentQuad", sub);

        return T3D_MESH_MGR.createMesh(meshName, std::move(attrs), std::move(vbs),
            std::move(strides), std::move(offsets), std::move(subs));
    }

    GeometryPtr createGeometryNode(const String &name, Transform3D *parent, Mesh *mesh,
        const String &subName, uint32_t cameraMask, const Vector3 *minPt, const Vector3 *maxPt,
        bool occlusionCullable = true)
    {
        GameObjectPtr go = GameObject::create(name);
        go->setCameraMask(cameraMask);
        Transform3DPtr xform = go->addComponent<Transform3D>();
        parent->addChild(xform);

        GeometryPtr geom = go->addComponent<Geometry>();
        geom->setUseSharedMaterial(true);
        geom->setOcclusionCullable(occlusionCullable);
        SubMesh *sub = (mesh != nullptr) ? mesh->getSubMesh(subName) : nullptr;
        geom->setMeshObject(mesh, sub);

        if (minPt != nullptr && maxPt != nullptr)
        {
            AabbBoundPtr bound = go->addComponent<AabbBound>();
            bound->setParams(minPt->x(), maxPt->x(), minPt->y(), maxPt->y(), minPt->z(), maxPt->z());
            geom->setRenderBound(bound.get());
        }
        return geom;
    }
}

//------------------------------------------------------------------------------

SoftParticleApp::SoftParticleApp()
{
}

SoftParticleApp::~SoftParticleApp()
{
}

//------------------------------------------------------------------------------

bool SoftParticleApp::recreateOffscreenTargets(uint32_t width, uint32_t height)
{
    if (width == 0 || height == 0)
    {
        return false;
    }

    releaseOffscreenTargets();

    ++mOffscreenGen;
    const String suffix = "_" + std::to_string(mOffscreenGen);

    mColorTex = T3D_TEXTURE_MGR.createRenderTexture("SPColor" + suffix, width, height,
        PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
    mDepthTex = T3D_TEXTURE_MGR.createRenderTexture("SPDepth" + suffix, width, height,
        PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, true);
    if (mColorTex == nullptr || mDepthTex == nullptr)
    {
        T3D_LOG_ERROR(LOG_TAG_APP,
            "SoftParticle : failed to create %ux%u offscreen color/depth render textures.", width, height);
        releaseOffscreenTargets();
        return false;
    }

    configurePointClampSampler(mColorTex.get());
    configurePointClampSampler(mDepthTex.get());

    mOpaqueTarget = RenderTarget::create(mColorTex, mDepthTex);
    mParticleTarget = RenderTarget::create(mColorTex, mDepthTex);
    if (mOpaqueTarget == nullptr || mParticleTarget == nullptr)
    {
        T3D_LOG_ERROR(LOG_TAG_APP, "SoftParticle : failed to create opaque/particle RenderTargets.");
        releaseOffscreenTargets();
        return false;
    }

    if (mSoftParticles)
    {
        mParticleTarget->setDepthStencilReadOnly(kReadOnlyDepthStencil);
    }

    mOffscreenWidth = width;
    mOffscreenHeight = height;

    const Real aspect = Real(width) / Real(height);
    if (mOpaqueCamera != nullptr)
    {
        mOpaqueCamera->setRenderTarget(mOpaqueTarget);
        mOpaqueCamera->setAspectRatio(aspect);
    }
    if (mParticleCamera != nullptr)
    {
        mParticleCamera->setRenderTarget(mParticleTarget);
        mParticleCamera->setAspectRatio(aspect);
    }
    if (mPresentCamera != nullptr)
    {
        mPresentCamera->setAspectRatio(aspect);
    }

    // 仅在启用只读深度视图时将离屏深度纹理绑定到粒子材质；
    // 回退硬粒子模式时绑定独立的 1x1 占位纹理，既避免 DSV/SRV 反馈冲突，也避免 OpenGL 报未绑定纹理单元提示。
    if (mSoftParticles)
    {
        if (mSmokeMaterial != nullptr)
        {
            mSmokeMaterial->setTexture("gSceneDepth", mDepthTex->getUUID());
        }
        if (mFireMaterial != nullptr)
        {
            mFireMaterial->setTexture("gSceneDepth", mDepthTex->getUUID());
        }
    }
    else
    {
        if (mFallbackDepthTex == nullptr)
        {
            Buffer dummyBuf;
            dummyBuf.DataSize = 4;
            dummyBuf.Data = T3D_POD_NEW_ARRAY(uint8_t, dummyBuf.DataSize);
            dummyBuf.Data[0] = 0xFF;
            dummyBuf.Data[1] = 0xFF;
            dummyBuf.Data[2] = 0xFF;
            dummyBuf.Data[3] = 0xFF;
            mFallbackDepthTex = T3D_TEXTURE_MGR.createTexture2D(
                "SPFallbackDepthTex", 1, 1, PixelFormat::E_PF_R8G8B8A8, dummyBuf, 1);
            if (mFallbackDepthTex != nullptr)
            {
                SamplerDesc fallbackSampler;
                fallbackSampler.MinFilter = FilterOptions::kPoint;
                fallbackSampler.MagFilter = FilterOptions::kPoint;
                fallbackSampler.MipFilter = FilterOptions::kNone;
                fallbackSampler.AddressU = TextureAddressMode::kClamp;
                fallbackSampler.AddressV = TextureAddressMode::kClamp;
                fallbackSampler.AddressW = TextureAddressMode::kClamp;
                fallbackSampler.IsComparison = false;
                mFallbackDepthTex->setSamplerDesc(fallbackSampler);
            }
        }
        if (mFallbackDepthTex != nullptr)
        {
            if (mSmokeMaterial != nullptr)
            {
                mSmokeMaterial->setTexture("gSceneDepth", mFallbackDepthTex->getUUID());
            }
            if (mFireMaterial != nullptr)
            {
                mFireMaterial->setTexture("gSceneDepth", mFallbackDepthTex->getUUID());
            }
        }
    }

    if (mPresentMaterial != nullptr)
    {
        mPresentMaterial->setTexture("gSceneColor", mColorTex->getUUID());
    }

    return true;
}

//------------------------------------------------------------------------------

void SoftParticleApp::releaseOffscreenTargets()
{
    if (mOpaqueCamera != nullptr)
    {
        mOpaqueCamera->setRenderTarget(nullptr);
    }
    if (mParticleCamera != nullptr)
    {
        mParticleCamera->setRenderTarget(nullptr);
    }

    mParticleTarget = nullptr;
    mOpaqueTarget = nullptr;

    if (mDepthTex != nullptr)
    {
        T3D_TEXTURE_MGR.unload(mDepthTex);
        mDepthTex = nullptr;
    }
    if (mColorTex != nullptr)
    {
        T3D_TEXTURE_MGR.unload(mColorTex);
        mColorTex = nullptr;
    }

    mOffscreenWidth = 0;
    mOffscreenHeight = 0;
}

//------------------------------------------------------------------------------

TResult SoftParticleApp::applicationDidFinishLaunching(int32_t argc, char *argv[])
{
    bool useReversedZ = false;
    bool simulateNoReadOnlyDepth = false;
    for (int32_t i = 1; i < argc; ++i)
    {
        if (argv[i] == nullptr)
        {
            continue;
        }
        const String arg(argv[i]);
        if (arg == "--reversed-z")
        {
            useReversedZ = true;
        }
        else if (arg == "--standard-z")
        {
            useReversedZ = false;
        }
        else if (arg == "--simulate-no-ro-depth")
        {
            simulateNoReadOnlyDepth = true;
        }
    }

    ScenePtr scene = T3D_SCENE_MGR.createScene("SoftParticle");
    scene->init();
    T3D_SCENE_MGR.setCurrentScene(scene);

    GameObject *rootGO = scene->getRootGameObject();
    rootGO->setCameraMask(kAllLayerMasks);
    Transform3D *root = scene->getRootTransform();

    RenderWindowPtr rw = T3D_AGENT.getDefaultRenderWindow();
    RenderTargetPtr windowRT = RenderTarget::create(rw);
    const uint32_t winW = rw->getDescriptor().Width;
    const uint32_t winH = rw->getDescriptor().Height;
    const Real winAspect = (winH > 0) ? (Real(winW) / Real(winH)) : Real(16.0f / 9.0f);
    const Viewport fullVp {0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f};

    // 1. 创建主窗口 PresentCamera（order = 30）
    GameObjectPtr presentCamGO = GameObject::create("PresentCamera");
    presentCamGO->setCameraMask(kAllLayerMasks);
    Transform3DPtr presentCamXform = presentCamGO->addComponent<Transform3D>();
    root->addChild(presentCamXform);

    mPresentCamera = presentCamGO->addComponent<Camera>();
    mPresentCamera->setOrder(30);
    mPresentCamera->setCullingMask(kPresentQuadLayerMask);
    mPresentCamera->setViewport(fullVp);
    mPresentCamera->setClearFlags(Camera::ClearFlags::kSolidColor);
    mPresentCamera->setClearColor(SoftParticleBehaviour::kSkyColor);
    mPresentCamera->setRenderTarget(windowRT);
    mPresentCamera->setProjectionType(Camera::Projection::kOrthographic);
    mPresentCamera->setAspectRatio(winAspect);
    mPresentCamera->setNearPlaneDistance(0.1f);
    mPresentCamera->setFarPlaneDistance(10.0f);
    mPresentCamera->lookAt(Vector3(0.0f, 0.0f, 2.0f), Vector3::ZERO, Vector3::UP);

    // 2. 创建标准引擎 Shader 与 Material（不支持的后端安全降级）
    ShaderPtr campShader = createSPCampShader();
    ShaderPtr smokeShader = createSPParticleShader(false);
    ShaderPtr fireShader = createSPParticleShader(true);
    ShaderPtr presentShader = createSPPresentShader();
    if (campShader == nullptr || smokeShader == nullptr || fireShader == nullptr || presentShader == nullptr)
    {
        T3D_LOG_WARNING(LOG_TAG_APP,
            "SoftParticle : custom shaders unavailable on active backend, degrading gracefully.");
        return T3D_OK;
    }

    mCampMaterial = T3D_MATERIAL_MGR.createMaterial("SPCampMaterial", campShader.get());
    mSmokeMaterial = T3D_MATERIAL_MGR.createMaterial("SPSmokeMaterial", smokeShader.get());
    mFireMaterial = T3D_MATERIAL_MGR.createMaterial("SPFireMaterial", fireShader.get());
    mPresentMaterial = T3D_MATERIAL_MGR.createMaterial("SPPresentMaterial", presentShader.get());
    if (mCampMaterial == nullptr || mSmokeMaterial == nullptr || mFireMaterial == nullptr || mPresentMaterial == nullptr)
    {
        T3D_LOG_ERROR(LOG_TAG_APP, "SoftParticle : failed to create scene materials !");
        return T3D_ERR_RES_LOAD_FAILED;
    }

    // 初始化静态营地材质常量
    mCampMaterial->setVector("gFirePosRange", Vector4(
        SoftParticleBehaviour::kFireLightPos.x(),
        SoftParticleBehaviour::kFireLightPos.y(),
        SoftParticleBehaviour::kFireLightPos.z(),
        SoftParticleBehaviour::kFireLightRange));
    mCampMaterial->setVector("gMoonDir", Vector4(
        SoftParticleBehaviour::kMoonDir.x(),
        SoftParticleBehaviour::kMoonDir.y(),
        SoftParticleBehaviour::kMoonDir.z(),
        0.0f));
    mCampMaterial->setVector("gMoonColor", Vector4(
        SoftParticleBehaviour::kMoonColor.x(),
        SoftParticleBehaviour::kMoonColor.y(),
        SoftParticleBehaviour::kMoonColor.z(),
        0.0f));
    mCampMaterial->setVector("gAmbient", Vector4(
        SoftParticleBehaviour::kAmbientColor.x(),
        SoftParticleBehaviour::kAmbientColor.y(),
        SoftParticleBehaviour::kAmbientColor.z(),
        0.0f));
    mCampMaterial->setVector("gFogColor", Vector4(
        SoftParticleBehaviour::kSkyColor.red(),
        SoftParticleBehaviour::kSkyColor.green(),
        SoftParticleBehaviour::kSkyColor.blue(),
        0.0f));

    // 3. 查询只读深度模板能力（统一走引擎能力门面 T3D_AGENT.getRenderCapabilities()）
    const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();
    mSoftParticles = caps.supportsReadOnlyDepthStencil && !simulateNoReadOnlyDepth;
    if (!mSoftParticles)
    {
        const String rendererName = (T3D_AGENT.getActiveRHIRenderer() != nullptr)
            ? T3D_AGENT.getActiveRHIRenderer()->getName()
            : String("Unknown");
        T3D_LOG_WARNING(LOG_TAG_APP,
            "SoftParticle : %s has no read-only depth stencil views%s, falling back to hard particles.",
            rendererName.c_str(),
            simulateNoReadOnlyDepth ? " (simulated via --simulate-no-ro-depth)" : "");
    }

    // 4. 构建静态营地网格、动态烟雾/火焰粒子网格与全屏显示网格，并挂入 Scene
    TArray<SoftParticleBehaviour::SceneVertex> campVerts;
    SoftParticleBehaviour::buildCamp(campVerts);
    Vector3 campMin, campMax;
    computeCampBounds(campVerts, campMin, campMax);

    mCampMesh = createCampMesh("SPCampMesh", campVerts, mCampMaterial->getUUID());
    mSmokeMesh = createDynamicParticleMesh("SPSmokeMesh", "Smoke",
        SoftParticleBehaviour::kSmokeVertexCount, mSmokeMaterial->getUUID());
    mFireMesh = createDynamicParticleMesh("SPFireMesh", "Fire",
        SoftParticleBehaviour::kFireVertexCount, mFireMaterial->getUUID());
    mPresentQuadMesh = createPresentTriangleMesh("SPPresentQuadMesh", mPresentMaterial->getUUID());
    if (mCampMesh == nullptr || mSmokeMesh == nullptr || mFireMesh == nullptr || mPresentQuadMesh == nullptr)
    {
        T3D_LOG_ERROR(LOG_TAG_APP, "SoftParticle : failed to create scene or dynamic particle meshes !");
        return T3D_ERR_RES_LOAD_FAILED;
    }

    createGeometryNode("NightCamp", root, mCampMesh.get(), "Camp", kCampLayerMask, &campMin, &campMax, true);

    const Vector3 smokeMin(-20.0f, -2.0f, -20.0f);
    const Vector3 smokeMax( 20.0f, 20.0f,  20.0f);
    createGeometryNode("CampSmoke", root, mSmokeMesh.get(), "Smoke", kParticleLayerMask, &smokeMin, &smokeMax, false);

    const Vector3 fireMin(-5.0f, -1.0f, -5.0f);
    const Vector3 fireMax( 5.0f,  6.0f,  5.0f);
    createGeometryNode("CampFire", root, mFireMesh.get(), "Fire", kParticleLayerMask, &fireMin, &fireMax, false);

    // 全屏 Present 三角形不挂包围盒，防止被视锥剔除
    createGeometryNode("PresentQuad", root, mPresentQuadMesh.get(), "PresentQuad",
        kPresentQuadLayerMask, nullptr, nullptr, false);

    // 5. 构建 OpaqueCamera (order 10) 与 ParticleCamera (order 20)
    auto createSceneCamera = [&](const String &name, uint32_t order, uint32_t cullingMask,
        Camera::ClearFlags clearFlags) -> CameraPtr
    {
        GameObjectPtr go = GameObject::create(name);
        go->setCameraMask(kAllLayerMasks);
        Transform3DPtr xform = go->addComponent<Transform3D>();
        root->addChild(xform);

        CameraPtr cam = go->addComponent<Camera>();
        cam->setOrder(order);
        cam->setCullingMask(cullingMask);
        cam->setViewport(fullVp);
        cam->setClearFlags(clearFlags);
        cam->setClearColor(SoftParticleBehaviour::kSkyColor);
        cam->setProjectionType(Camera::Projection::kPerspective);
        cam->setFovY(Radian(Math::PI / 3.0f));
        cam->setAspectRatio(winAspect);
        cam->setNearPlaneDistance(0.1f);
        cam->setFarPlaneDistance(60.0f);
        cam->setUseReversedZ(useReversedZ);
        cam->lookAt(Vector3(6.0f, 2.0f, -4.0f), Vector3(0.5f, 1.2f, 0.5f), Vector3::UP);
        return cam;
    };

    mOpaqueCamera = createSceneCamera("OpaqueCamera", 10, kCampLayerMask, Camera::ClearFlags::kSolidColor);
    mParticleCamera = createSceneCamera("ParticleCamera", 20, kParticleLayerMask, Camera::ClearFlags::kNothing);

    if (!recreateOffscreenTargets(winW, winH))
    {
        return T3D_ERR_RES_LOAD_FAILED;
    }

    // 6. 挂载纯引擎 SoftParticleBehaviour 控制器并同步首帧粒子与材质参数
    GameObjectPtr ctrlGO = GameObject::create("SoftParticleController");
    ctrlGO->setCameraMask(kAllLayerMasks);
    Transform3DPtr ctrlXform = ctrlGO->addComponent<Transform3D>();
    root->addChild(ctrlXform);

    SoftParticleBehaviourPtr behaviour = ctrlGO->addComponent<SoftParticleBehaviour>();
    mBehaviour = behaviour.get();
    if (mBehaviour != nullptr)
    {
        mBehaviour->setCameras(mOpaqueCamera, mParticleCamera);
        mBehaviour->setCampMaterial(mCampMaterial);
        mBehaviour->setSmokeObjects(mSmokeMesh, mSmokeMesh->getSubMesh("Smoke"), mSmokeMaterial);
        mBehaviour->setFireObjects(mFireMesh, mFireMesh->getSubMesh("Fire"), mFireMaterial);
        mBehaviour->setSoftParticlesSupported(mSoftParticles);
        mBehaviour->setSoftParticlesEnabled(mSoftParticles);
        mBehaviour->syncFrameState();
    }

    mSceneReady = true;

    T3D_LOG_INFO(LOG_TAG_APP,
        "SoftParticle : native ForwardRenderPipeline 3-camera setup ready (%ux%u, D24S8 depth, %s, depthMode=%s). "
        "Keys: [Z] Toggle Standard-Z/Reversed-Z, [S] Toggle Soft/Hard, [P] Pause.",
        winW, winH,
        mSoftParticles ? "read-only depth soft particles" : "hard particles fallback",
        (mOpaqueCamera != nullptr && mOpaqueCamera->isReversedZActive()) ? "Reversed-Z" : "Standard-Z");

    return T3D_OK;
}

//------------------------------------------------------------------------------

void SoftParticleApp::onPreRender()
{
    if (!mSceneReady)
    {
        return;
    }

    RenderWindowPtr rw = T3D_AGENT.getDefaultRenderWindow();
    if (rw != nullptr)
    {
        const uint32_t curW = rw->getDescriptor().Width;
        const uint32_t curH = rw->getDescriptor().Height;
        if (curW > 0 && curH > 0 && (curW != mOffscreenWidth || curH != mOffscreenHeight))
        {
            recreateOffscreenTargets(curW, curH);
        }
    }
}

//------------------------------------------------------------------------------

void SoftParticleApp::applicationWillTerminate()
{
    mSceneReady = false;
    mBehaviour = nullptr;

    releaseOffscreenTargets();

    if (mFallbackDepthTex != nullptr)
    {
        T3D_TEXTURE_MGR.unload(mFallbackDepthTex);
        mFallbackDepthTex = nullptr;
    }

    mOpaqueCamera = nullptr;
    mParticleCamera = nullptr;
    mPresentCamera = nullptr;

    mPresentQuadMesh = nullptr;
    mFireMesh = nullptr;
    mSmokeMesh = nullptr;
    mCampMesh = nullptr;

    mPresentMaterial = nullptr;
    mFireMaterial = nullptr;
    mSmokeMaterial = nullptr;
    mCampMaterial = nullptr;
}
