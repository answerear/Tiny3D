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

#include "PointLightShadowApp.h"
#include "PointLightShadowShaders.h"


using namespace Tiny3D;

namespace
{
    const char *const kSubMeshScene  = "#scene";
    const char *const kSubMeshShadow = "#shadow";

    /// D3D / GL 标准 Cubemap 六面朝向（左手世界坐标系，与 ReflectionProbeApp 一致）
    struct CubeFaceBasis
    {
        const char *name;
        Vector3     dir;
        Vector3     up;
    };

    const CubeFaceBasis kCubeFaces[6] =
    {
        { "+X", Vector3( 1.0f,  0.0f,  0.0f), Vector3(0.0f, 1.0f,  0.0f) },
        { "-X", Vector3(-1.0f,  0.0f,  0.0f), Vector3(0.0f, 1.0f,  0.0f) },
        { "+Y", Vector3( 0.0f,  1.0f,  0.0f), Vector3(0.0f, 0.0f, -1.0f) },
        { "-Y", Vector3( 0.0f, -1.0f,  0.0f), Vector3(0.0f, 0.0f,  1.0f) },
        { "+Z", Vector3( 0.0f,  0.0f,  1.0f), Vector3(0.0f, 1.0f,  0.0f) },
        { "-Z", Vector3( 0.0f,  0.0f, -1.0f), Vector3(0.0f, 1.0f,  0.0f) },
    };

    const Real kRoomHalf   = 6.0f;
    const Real kRoomHeight = 6.0f;

    const uint32_t kMarkerStacks = 12u;
    const uint32_t kMarkerSlices = 24u;

    const Vector3 kInitialLightPos(2.6f, 2.4f, 0.0f);

    Buffer makeOwnedBuffer(const void *src, size_t bytes)
    {
        Buffer buf;
        if (src != nullptr && bytes > 0)
        {
            buf.DataSize = bytes;
            buf.Data = T3D_POD_NEW_ARRAY(uint8_t, bytes);
            std::memcpy(buf.Data, src, bytes);
        }
        return buf;
    }

    float halfToFloat(uint16_t h)
    {
        const uint32_t sign = (static_cast<uint32_t>(h & 0x8000u)) << 16;
        uint32_t exp = (h >> 10) & 0x1Fu;
        uint32_t mant = h & 0x03FFu;
        uint32_t f = 0;
        if (exp == 0)
        {
            if (mant == 0)
            {
                f = sign;
            }
            else
            {
                exp = 127 - 14;
                while ((mant & 0x0400u) == 0)
                {
                    mant <<= 1;
                    --exp;
                }
                mant &= 0x03FFu;
                f = sign | (exp << 23) | (mant << 13);
            }
        }
        else if (exp == 31)
        {
            f = sign | 0x7F800000u | (mant << 13);
        }
        else
        {
            f = sign | ((exp + (127 - 15)) << 23) | (mant << 13);
        }
        float out = 0.0f;
        std::memcpy(&out, &f, sizeof(out));
        return out;
    }
}

PointLightShadowApp theApp;

//------------------------------------------------------------------------------

PointLightShadowApp::PointLightShadowApp()
{
}

PointLightShadowApp::~PointLightShadowApp()
{
}

//------------------------------------------------------------------------------

TResult PointLightShadowApp::applicationDidFinishLaunching(int32_t /*argc*/, char * /*argv*/[])
{
    ScenePtr scene = T3D_SCENE_MGR.createScene("PointLightShadow");
    scene->init();
    T3D_SCENE_MGR.setCurrentScene(scene);

    // 根节点需要覆盖全部渲染层，避免 ForwardRenderPipeline::cull() 在根节点提前裁掉子树
    scene->getRootGameObject()->setCameraMask(kShadowLayerMask | kSceneLayerMask);

    GameObjectPtr rootObj = GameObject::create("SceneRoot");
    rootObj->setCameraMask(kShadowLayerMask | kSceneLayerMask);
    Transform3DPtr root = rootObj->addComponent<Transform3D>();
    scene->getRootTransform()->addChild(root);

    // 1. 查询后端能力并创建距离矩 Cube RT + 深度 Cube RT + 6 面 RenderTarget（G-03 / G-04）
    setupShadowCubeTextures();

    // 2. 按需创建标准 ForwardBase Shader 与 3 套材质（不支持浮点 Cube RT 或无源码后端安全降级）
    setupShadersAndMaterials();

    // 3. 构建房间场景双 SubMesh 节点与 PointLightRig（含静态发光小球节点）
    buildSceneObjects(root.get());

    // 4. 构建 6 台阴影面相机（挂在 PointLightRig 下，order = 1..6）与主相机（order = 10）
    buildCameras(root.get());

    return T3D_OK;
}

//------------------------------------------------------------------------------

void PointLightShadowApp::applicationWillTerminate()
{
    mSyncBehaviour = nullptr;
    mOrbitBehaviour = nullptr;
    mLightRig = nullptr;

    mMaterials.clear();
    mRoomShadowMat = nullptr;
    mRoomSceneMat = nullptr;
    mLightMarkerMat = nullptr;

    for (auto &rt : mFaceTargets)
    {
        rt = nullptr;
    }
    mDistanceCube = nullptr;
    mDepthCube = nullptr;

    mShadowShader = nullptr;
    mLitRoomShader = nullptr;
    mLightMarkerShader = nullptr;
    mFallbackShader = nullptr;
}

//------------------------------------------------------------------------------

void PointLightShadowApp::setupShadowCubeTextures()
{
    const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();
    const uint32_t colorNeeds = kFormatSupportRenderTarget | kFormatSupportLinearFilter | kFormatSupportTexture;
    PixelFormat distFormat = PixelFormat::E_PF_UNKNOWN;

    if (caps.supportsFormat(PixelFormat::E_PF_R32G32_FLOAT, colorNeeds))
    {
        distFormat = PixelFormat::E_PF_R32G32_FLOAT;
    }
    else if (caps.supportsFormat(PixelFormat::E_PF_R16G16_FLOAT, colorNeeds))
    {
        distFormat = PixelFormat::E_PF_R16G16_FLOAT;
    }

    const bool depthOk = caps.supportsFormat(PixelFormat::E_PF_D24_UNORM_S8_UINT, kFormatSupportDepthStencil);
    if (distFormat == PixelFormat::E_PF_UNKNOWN || !depthOk)
    {
        T3D_LOG_WARNING(LOG_TAG_APP,
            "PointLightShadowApp : filterable float cube RT or depth cube unsupported on current backend, degrading to unshadowed lighting !");
        mShadowEnabled = false;
        return;
    }

    mDistanceFormat = distFormat;
    mDistanceMipCount = TextureSubresource::getFullMipCount(kShadowSize, kShadowSize);
    const uint32_t cpuAccess = caps.supportsReadback ? kCPURead : kCPUNone;

    // 完整 mip 链每帧由 PointLightShadowSyncBehaviour::onPreRender 触发 generateMips() 过滤
    mDistanceCube = T3D_TEXTURE_MGR.createRenderTexture(
        "PLDistanceCube", TEXTURE_TYPE::TT_CUBE, kShadowSize, kShadowSize, 1,
        distFormat, mDistanceMipCount, true, cpuAccess, kGPUGenerateMips);

    mDepthCube = T3D_TEXTURE_MGR.createRenderTexture(
        "PLDepthCube", TEXTURE_TYPE::TT_CUBE, kShadowSize, kShadowSize, 1,
        PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, false, kCPUNone, kGPUNone);

    if (mDistanceCube == nullptr || mDepthCube == nullptr)
    {
        T3D_LOG_WARNING(LOG_TAG_APP,
            "PointLightShadowApp : failed to create shadow cube render textures, degrading to unshadowed lighting !");
        mDistanceCube = nullptr;
        mDepthCube = nullptr;
        mShadowEnabled = false;
        return;
    }

    // Clamp + 三线性过滤采样器直接配置在纹理自身
    SamplerDesc clampTrilinear;
    clampTrilinear.MinFilter = FilterOptions::kLinear;
    clampTrilinear.MagFilter = FilterOptions::kLinear;
    clampTrilinear.MipFilter = FilterOptions::kLinear;
    clampTrilinear.AddressU = TextureAddressMode::kClamp;
    clampTrilinear.AddressV = TextureAddressMode::kClamp;
    clampTrilinear.AddressW = TextureAddressMode::kClamp;
    mDistanceCube->setSamplerDesc(clampTrilinear);

    for (uint32_t face = 0; face < 6u; ++face)
    {
        const TextureSubresource sub = TextureSubresource::slice(face, 0u);
        mFaceTargets[face] = RenderTarget::create(mDistanceCube, sub, mDepthCube, sub);
        if (mFaceTargets[face] == nullptr)
        {
            T3D_LOG_WARNING(LOG_TAG_APP,
                "PointLightShadowApp : failed to create render target for cube face %u, degrading to unshadowed lighting !",
                face);
            for (auto &rt : mFaceTargets)
            {
                rt = nullptr;
            }
            mDistanceCube = nullptr;
            mDepthCube = nullptr;
            mShadowEnabled = false;
            return;
        }
    }

    mShadowEnabled = true;
    T3D_LOG_INFO(LOG_TAG_APP,
        "PointLightShadowApp : %ux%u distance cube in %s with %u mips ready (6 shadow cameras + generateMips).",
        kShadowSize, kShadowSize, PixelFormatUtil::getName(distFormat), mDistanceCube->getMipmaps());
}

//------------------------------------------------------------------------------

void PointLightShadowApp::setupShadersAndMaterials()
{
    if (mShadowEnabled)
    {
        mShadowShader = createPointLightShadowShader(PointLightShadowShaderKind::kShadowDistance);
        mLitRoomShader = createPointLightShadowShader(PointLightShadowShaderKind::kLitRoom);
        if (mShadowShader == nullptr || mLitRoomShader == nullptr)
        {
            mShadowShader = nullptr;
            mLitRoomShader = nullptr;
            for (auto &rt : mFaceTargets)
            {
                rt = nullptr;
            }
            mDistanceCube = nullptr;
            mDepthCube = nullptr;
            mShadowEnabled = false;
        }
    }

    if (!mShadowEnabled)
    {
        mFallbackShader = createPointLightShadowShader(PointLightShadowShaderKind::kFallback);
    }

    mLightMarkerShader = createPointLightShadowShader(PointLightShadowShaderKind::kLightMarker);

    const Vector4 initLightPosRange(kInitialLightPos.x(), kInitialLightPos.y(), kInitialLightPos.z(), kLightRange);
    const Vector4 lightColor(1.0f, 0.92f, 0.78f, 1.0f);
    const Vector4 shadowParams(kShadowMip, 0.00002f, 0.3f, mShadowEnabled ? 1.0f : 0.0f);

    if (mShadowEnabled && mShadowShader != nullptr)
    {
        mRoomShadowMat = T3D_MATERIAL_MGR.createMaterial("RoomShadowMaterial", mShadowShader.get());
        if (mRoomShadowMat != nullptr)
        {
            mRoomShadowMat->setVector("gLightPosRange", initLightPosRange);
            mMaterials.push_back(mRoomShadowMat);
        }
    }

    Shader *roomShader = (mShadowEnabled && mLitRoomShader != nullptr)
        ? mLitRoomShader.get()
        : mFallbackShader.get();
    if (roomShader != nullptr)
    {
        mRoomSceneMat = T3D_MATERIAL_MGR.createMaterial("RoomSceneMaterial", roomShader);
        if (mRoomSceneMat != nullptr)
        {
            mRoomSceneMat->setVector("gLightPosRange", initLightPosRange);
            mRoomSceneMat->setVector("gLightColor", lightColor);
            mRoomSceneMat->setVector("gShadowParams", shadowParams);
            if (mShadowEnabled && mDistanceCube != nullptr)
            {
                mRoomSceneMat->setTexture("gDistanceCube", mDistanceCube->getUUID());
            }
            mMaterials.push_back(mRoomSceneMat);
        }
    }

    if (mLightMarkerShader != nullptr)
    {
        mLightMarkerMat = T3D_MATERIAL_MGR.createMaterial("LightMarkerMaterial", mLightMarkerShader.get());
        if (mLightMarkerMat != nullptr)
        {
            mMaterials.push_back(mLightMarkerMat);
        }
    }
}

//------------------------------------------------------------------------------

MeshPtr PointLightShadowApp::buildRoomMesh() const
{
    if (mRoomSceneMat == nullptr)
    {
        return nullptr;
    }

    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;

    // 轴对齐立方体；inward == true 时法线朝内（用于房间外壳）
    auto addBox = [&vertices, &indices](const Vector3 &minPos, const Vector3 &maxPos, const Vector3 &color, bool inward)
    {
        const Vector3 c[8] =
        {
            Vector3(minPos.x(), minPos.y(), minPos.z()), Vector3(maxPos.x(), minPos.y(), minPos.z()),
            Vector3(maxPos.x(), maxPos.y(), minPos.z()), Vector3(minPos.x(), maxPos.y(), minPos.z()),
            Vector3(minPos.x(), minPos.y(), maxPos.z()), Vector3(maxPos.x(), minPos.y(), maxPos.z()),
            Vector3(maxPos.x(), maxPos.y(), maxPos.z()), Vector3(minPos.x(), maxPos.y(), maxPos.z()),
        };
        struct Quad { int a, b, cc, d; Vector3 n; };
        const Quad quads[6] =
        {
            { 0, 1, 2, 3, Vector3( 0, 0,-1) },
            { 5, 4, 7, 6, Vector3( 0, 0, 1) },
            { 4, 0, 3, 7, Vector3(-1, 0, 0) },
            { 1, 5, 6, 2, Vector3( 1, 0, 0) },
            { 3, 2, 6, 7, Vector3( 0, 1, 0) },
            { 4, 5, 1, 0, Vector3( 0,-1, 0) },
        };
        for (const Quad &q : quads)
        {
            const Vector3 n = inward ? -q.n : q.n;
            const uint16_t base = static_cast<uint16_t>(vertices.size());
            vertices.push_back({ c[q.a],  n, color });
            vertices.push_back({ c[q.b],  n, color });
            vertices.push_back({ c[q.cc], n, color });
            vertices.push_back({ c[q.d],  n, color });

            indices.push_back(base + 0);
            indices.push_back(base + 1);
            indices.push_back(base + 2);
            indices.push_back(base + 0);
            indices.push_back(base + 2);
            indices.push_back(base + 3);
        }
    };

    // 房间外壳
    addBox(Vector3(-kRoomHalf, 0.0f, -kRoomHalf), Vector3(kRoomHalf, kRoomHeight, kRoomHalf), Vector3(0.8f, 0.78f, 0.74f), true);

    // 环绕光源轨道的柱子、箱子与悬空搁板
    addBox(Vector3(-0.35f, 0.0f, -0.35f), Vector3( 0.35f, 4.2f,  0.35f), Vector3(0.85f, 0.40f, 0.30f), false);
    addBox(Vector3( 3.40f, 0.0f, -0.40f), Vector3( 4.20f, 3.0f,  0.40f), Vector3(0.30f, 0.60f, 0.85f), false);
    addBox(Vector3(-4.20f, 0.0f,  1.60f), Vector3(-3.00f, 1.2f,  2.80f), Vector3(0.40f, 0.80f, 0.35f), false);
    addBox(Vector3( 1.20f, 0.0f,  3.20f), Vector3( 2.40f, 1.6f,  4.40f), Vector3(0.85f, 0.75f, 0.30f), false);
    addBox(Vector3(-2.60f, 0.0f, -4.00f), Vector3(-1.40f, 2.2f, -2.80f), Vector3(0.70f, 0.45f, 0.80f), false);
    addBox(Vector3( 1.80f, 1.8f, -2.60f), Vector3( 2.80f, 2.1f, -1.60f), Vector3(0.90f, 0.90f, 0.90f), false);

    VertexAttributes attrs(3);
    attrs[0] = VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3, VertexAttribute::Semantic::E_VAS_POSITION, 0);
    attrs[1] = VertexAttribute(0, sizeof(Vector3), VertexAttribute::Type::E_VAT_FLOAT3, VertexAttribute::Semantic::E_VAS_NORMAL, 0);
    attrs[2] = VertexAttribute(0, sizeof(Vector3) * 2, VertexAttribute::Type::E_VAT_FLOAT3, VertexAttribute::Semantic::E_VAS_DIFFUSE, 0);

    Buffer vb = makeOwnedBuffer(vertices.data(), sizeof(Vertex) * vertices.size());
    Vertices vbs(1, vb);
    VertexStrides strides(1, sizeof(Vertex));
    VertexOffsets offsets(1, 0);

    SubMeshes subs;
    {
        Buffer ibScene = makeOwnedBuffer(indices.data(), sizeof(uint16_t) * indices.size());
        String subName = kSubMeshScene;
        SubMeshPtr subScene = SubMesh::create(subName, mRoomSceneMat->getUUID(), PrimitiveType::kTriangleList, std::move(ibScene), true);
        subs.emplace(subName, subScene);
    }
    if (mShadowEnabled && mRoomShadowMat != nullptr)
    {
        Buffer ibShadow = makeOwnedBuffer(indices.data(), sizeof(uint16_t) * indices.size());
        String subName = kSubMeshShadow;
        SubMeshPtr subShadow = SubMesh::create(subName, mRoomShadowMat->getUUID(), PrimitiveType::kTriangleList, std::move(ibShadow), true);
        subs.emplace(subName, subShadow);
    }

    return T3D_MESH_MGR.createMesh("PointLightRoomMesh",
        std::move(attrs), std::move(vbs), std::move(strides), std::move(offsets), std::move(subs));
}

//------------------------------------------------------------------------------

MeshPtr PointLightShadowApp::buildMarkerMesh() const
{
    if (mLightMarkerMat == nullptr)
    {
        return nullptr;
    }

    const Real radius = 0.15f;
    const Vector3 color(1.0f, 0.92f, 0.70f);
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;

    for (uint32_t stack = 0; stack <= kMarkerStacks; ++stack)
    {
        const Real theta = Math::PI * static_cast<Real>(stack) / static_cast<Real>(kMarkerStacks);
        const Real sinT = std::sin(theta);
        const Real cosT = std::cos(theta);
        for (uint32_t slice = 0; slice <= kMarkerSlices; ++slice)
        {
            const Real phi = Math::TWO_PI * static_cast<Real>(slice) / static_cast<Real>(kMarkerSlices);
            const Vector3 n(sinT * std::cos(phi), cosT, sinT * std::sin(phi));
            vertices.push_back({ n * radius, n, color });
        }
    }

    const uint32_t ring = kMarkerSlices + 1u;
    for (uint32_t stack = 0; stack < kMarkerStacks; ++stack)
    {
        for (uint32_t slice = 0; slice < kMarkerSlices; ++slice)
        {
            const uint16_t a = static_cast<uint16_t>(stack * ring + slice);
            const uint16_t b = static_cast<uint16_t>(a + 1u);
            const uint16_t c = static_cast<uint16_t>((stack + 1u) * ring + slice);
            const uint16_t d = static_cast<uint16_t>(c + 1u);
            indices.push_back(a); indices.push_back(b); indices.push_back(c);
            indices.push_back(b); indices.push_back(d); indices.push_back(c);
        }
    }

    VertexAttributes attrs(3);
    attrs[0] = VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3, VertexAttribute::Semantic::E_VAS_POSITION, 0);
    attrs[1] = VertexAttribute(0, sizeof(Vector3), VertexAttribute::Type::E_VAT_FLOAT3, VertexAttribute::Semantic::E_VAS_NORMAL, 0);
    attrs[2] = VertexAttribute(0, sizeof(Vector3) * 2, VertexAttribute::Type::E_VAT_FLOAT3, VertexAttribute::Semantic::E_VAS_DIFFUSE, 0);

    Buffer vb = makeOwnedBuffer(vertices.data(), sizeof(Vertex) * vertices.size());
    Vertices vbs(1, vb);
    VertexStrides strides(1, sizeof(Vertex));
    VertexOffsets offsets(1, 0);

    Buffer ib = makeOwnedBuffer(indices.data(), sizeof(uint16_t) * indices.size());
    String subName = kSubMeshScene;
    SubMeshPtr sub = SubMesh::create(subName, mLightMarkerMat->getUUID(), PrimitiveType::kTriangleList, std::move(ib), true);
    SubMeshes subs;
    subs.emplace(subName, sub);

    return T3D_MESH_MGR.createMesh("PointLightMarkerMesh",
        std::move(attrs), std::move(vbs), std::move(strides), std::move(offsets), std::move(subs));
}

//------------------------------------------------------------------------------

void PointLightShadowApp::buildSceneObjects(Transform3D *root)
{
    // 1. 房间节点（共用同一份 RoomMesh 顶点缓冲，双 SubMesh 分别挂载到 Scene 层与 Shadow 层）
    MeshPtr roomMesh = buildRoomMesh();
    if (roomMesh != nullptr)
    {
        GameObjectPtr roomRootGO = GameObject::create("RoomRoot");
        roomRootGO->setCameraMask(kShadowLayerMask | kSceneLayerMask);
        Transform3DPtr roomRootXform = roomRootGO->addComponent<Transform3D>();
        root->addChild(roomRootXform);

        {
            GameObjectPtr visGO = GameObject::create("RoomVisGO");
            visGO->setCameraMask(kSceneLayerMask);
            Transform3DPtr visXform = visGO->addComponent<Transform3D>();
            roomRootXform->addChild(visXform);

            GeometryPtr geom = visGO->addComponent<Geometry>();
            geom->setUseSharedMaterial(true);
            geom->setMeshObject(roomMesh.get(), roomMesh->getSubMesh(kSubMeshScene));

            AabbBoundPtr bound = visGO->addComponent<AabbBound>();
            bound->setParams(-kRoomHalf - 0.1f, kRoomHalf + 0.1f, -0.1f, kRoomHeight + 0.1f, -kRoomHalf - 0.1f, kRoomHalf + 0.1f);
        }

        if (mShadowEnabled && roomMesh->getSubMesh(kSubMeshShadow) != nullptr)
        {
            GameObjectPtr shadowGO = GameObject::create("RoomShadowGO");
            shadowGO->setCameraMask(kShadowLayerMask);
            Transform3DPtr shadowXform = shadowGO->addComponent<Transform3D>();
            roomRootXform->addChild(shadowXform);

            GeometryPtr geom = shadowGO->addComponent<Geometry>();
            geom->setUseSharedMaterial(true);
            geom->setMeshObject(roomMesh.get(), roomMesh->getSubMesh(kSubMeshShadow));

            AabbBoundPtr bound = shadowGO->addComponent<AabbBound>();
            bound->setParams(-kRoomHalf - 0.1f, kRoomHalf + 0.1f, -0.1f, kRoomHeight + 0.1f, -kRoomHalf - 0.1f, kRoomHalf + 0.1f);
        }
    }

    // 2. PointLightRig（每帧由 PointLightOrbitBehaviour 驱动平移，同步带动光源小球与 6 台阴影面相机）
    GameObjectPtr rigGO = GameObject::create("PointLightRig");
    rigGO->setCameraMask(kShadowLayerMask | kSceneLayerMask);
    mLightRig = rigGO->addComponent<Transform3D>();
    mLightRig->setPosition(kInitialLightPos);
    root->addChild(mLightRig);

    MeshPtr markerMesh = buildMarkerMesh();
    if (markerMesh != nullptr)
    {
        GameObjectPtr markerGO = GameObject::create("LightMarkerGO");
        markerGO->setCameraMask(kSceneLayerMask);
        Transform3DPtr markerXform = markerGO->addComponent<Transform3D>();
        mLightRig->addChild(markerXform);

        GeometryPtr geom = markerGO->addComponent<Geometry>();
        geom->setUseSharedMaterial(true);
        geom->setMeshObject(markerMesh.get(), markerMesh->getSubMesh(kSubMeshScene));

        AabbBoundPtr bound = markerGO->addComponent<AabbBound>();
        bound->setParams(-0.2f, 0.2f, -0.2f, 0.2f, -0.2f, 0.2f);
    }
}

//------------------------------------------------------------------------------

void PointLightShadowApp::buildCameras(Transform3D *root)
{
    RenderWindowPtr rw = T3D_AGENT.getDefaultRenderWindow();
    RenderTargetPtr winRT = RenderTarget::create(rw);

    // 1. 6 台阴影面相机（order = 1..6；Camera::setOrder 接受 uint32_t，避免与默认 order = 0 冲突），
    //    挂在 PointLightRig 节点下：局部位置为原点、局部朝向固定为对应 Cubemap 面，随 PointLightRig 平移自动跟随移动
    if (mShadowEnabled && mLightRig != nullptr)
    {
        for (uint32_t face = 0; face < 6u; ++face)
        {
            GameObjectPtr faceGO = GameObject::create(String("ShadowCam_") + kCubeFaces[face].name);
            faceGO->setCameraMask(kShadowLayerMask | kSceneLayerMask);
            Transform3DPtr faceXform = faceGO->addComponent<Transform3D>();
            mLightRig->addChild(faceXform);

            CameraPtr faceCam = faceGO->addComponent<Camera>();
            faceCam->setOrder(1u + face);
            faceCam->setCullingMask(kShadowLayerMask);
            faceCam->setViewport(Viewport {0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
            faceCam->setClearFlags(Camera::ClearFlags::kSolidColor);
            // 超过光源半径的区域不会被遮挡，清除为 (1, 1) 表示最大归一化距离
            faceCam->setClearColor(ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f));
            faceCam->setRenderTarget(mFaceTargets[face]);
            faceCam->setProjectionType(Camera::Projection::kPerspective);
            faceCam->setFovY(Radian(Math::HALF_PI));
            faceCam->setAspectRatio(1.0f);
            faceCam->setNearPlaneDistance(kShadowNear);
            faceCam->setFarPlaneDistance(kLightRange);
            faceCam->lookAt(Vector3::ZERO, kCubeFaces[face].dir, kCubeFaces[face].up);

            auto frustum = faceGO->addComponent<FrustumBound>();
            T3D_ASSERT(frustum != nullptr);
        }
    }

    // 2. 主相机（order = 10，在 6 台阴影面相机完成后渲染 kSceneLayerMask 到默认窗口）
    GameObjectPtr camGO = GameObject::create("MainCamera");
    camGO->setCameraMask(kShadowLayerMask | kSceneLayerMask);
    Transform3DPtr camXform = camGO->addComponent<Transform3D>();
    root->addChild(camXform);

    CameraPtr mainCam = camGO->addComponent<Camera>();
    mainCam->setOrder(10);
    mainCam->setCullingMask(kSceneLayerMask);
    mainCam->setViewport(Viewport {0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
    mainCam->setClearFlags(Camera::ClearFlags::kSolidColor);
    mainCam->setClearColor(ColorRGBA(0.02f, 0.02f, 0.03f, 1.0f));
    mainCam->setRenderTarget(winRT);
    mainCam->setProjectionType(Camera::Projection::kPerspective);
    mainCam->setFovY(Radian(Math::PI / 3.0f));
    const Real aspect = Real(rw->getDescriptor().Width) / Real(rw->getDescriptor().Height);
    mainCam->setAspectRatio(aspect);
    mainCam->setNearPlaneDistance(0.1f);
    mainCam->setFarPlaneDistance(50.0f);
    mainCam->lookAt(Vector3(-3.2f, 4.6f, -5.6f), Vector3(0.6f, 1.0f, 0.8f), Vector3::UP);

    auto frustum = camGO->addComponent<FrustumBound>();
    T3D_ASSERT(frustum != nullptr);

    // 3. 挂载阴影 mip 同步 CameraBehaviour（在 6 台阴影相机完成后、主相机绘制前调 generateMips）
    if (mShadowEnabled && mDistanceCube != nullptr)
    {
        auto syncBeh = camGO->addComponent<PointLightShadowSyncBehaviour>();
        T3D_ASSERT(syncBeh != nullptr);
        syncBeh->setDistanceCube(mDistanceCube.get(), mDistanceMipCount);
        mSyncBehaviour = syncBeh.get();
    }

    // 4. 挂载光源轨道驱动 Behaviour（onUpdate 中更新 PointLightRig 位置与材质 uniform）
    auto orbitBeh = camGO->addComponent<PointLightOrbitBehaviour>();
    T3D_ASSERT(orbitBeh != nullptr);
    orbitBeh->setLightRig(mLightRig.get());
    orbitBeh->setMaterials(mRoomShadowMat.get(), mRoomSceneMat.get());
    orbitBeh->setLightRange(kLightRange);
    orbitBeh->setShadowMip(kShadowMip);
    orbitBeh->setShadowEnabled(mShadowEnabled);
    mOrbitBehaviour = orbitBeh.get();
}

//------------------------------------------------------------------------------

void PointLightShadowApp::onRender()
{
    ++mFrameCount;
    if (!mShadowEnabled || mReadbackEnqueued || mFrameCount < 2u)
    {
        return;
    }
    if (mSyncBehaviour == nullptr || mSyncBehaviour->getSyncCount() == 0u)
    {
        return;
    }
    if (!T3D_AGENT.getRenderCapabilities().supportsReadback)
    {
        mReadbackEnqueued = true;
        mReadbackCompleted = true;
        return;
    }

    enqueueDistanceCubeReadback();
    mReadbackEnqueued = true;
}

//------------------------------------------------------------------------------

void PointLightShadowApp::onPostRender()
{
    if (!mReadbackEnqueued || mReadbackCompleted)
    {
        return;
    }

    verifyDistanceCubeReadback();
    mReadbackCompleted = true;
}

//------------------------------------------------------------------------------

void PointLightShadowApp::enqueueDistanceCubeReadback()
{
    if (mDistanceCube == nullptr || mDistanceMipCount < 3u)
    {
        return;
    }

    ReadbackRegion mip0Region;
    mip0Region.mipLevel = 0u;
    mip0Region.arraySlice = 0u;
    mMip0Handle = mDistanceCube->map(mip0Region);

    ReadbackRegion mip2Region;
    mip2Region.mipLevel = 2u;
    mip2Region.arraySlice = 0u;
    mMip2Handle = mDistanceCube->map(mip2Region);
}

//------------------------------------------------------------------------------

void PointLightShadowApp::verifyDistanceCubeReadback()
{
    auto verifyMip = [this](ReadbackHandle &handle, uint32_t mipLevel, uint32_t expectedDim) -> bool
    {
        if (!handle.isValid() || mDistanceCube == nullptr)
        {
            return false;
        }

        Buffer buf;
        const TResult ret = mDistanceCube->unmap(handle, buf);
        handle = ReadbackHandle::invalid();

        const bool isF32 = (mDistanceFormat == PixelFormat::E_PF_R32G32_FLOAT);
        const size_t pixelBytes = isF32 ? (sizeof(float) * 2u) : (sizeof(uint16_t) * 2u);
        const size_t pixelCount = static_cast<size_t>(expectedDim) * expectedDim;
        const size_t minBytes = pixelCount * pixelBytes;

        if (T3D_FAILED(ret) || buf.Data == nullptr || buf.DataSize < minBytes)
        {
            T3D_LOG_ERROR(LOG_TAG_APP,
                "PointLightShadowApp : [FAIL] distance cube mip %u unmap failed (ret=%d, size=%zu, min=%zu)",
                mipLevel, static_cast<int>(ret), buf.DataSize, minBytes);
            buf.release();
            return false;
        }

        uint32_t validPixels = 0u;
        uint32_t momentOrderOk = 0u;
        double sumM1 = 0.0;
        double sumM2 = 0.0;
        double sumVar = 0.0;

        for (size_t i = 0; i < pixelCount; ++i)
        {
            float m1 = 0.0f;
            float m2 = 0.0f;
            if (isF32)
            {
                const float *px = reinterpret_cast<const float *>(buf.Data + i * pixelBytes);
                m1 = px[0];
                m2 = px[1];
            }
            else
            {
                const uint16_t *px = reinterpret_cast<const uint16_t *>(buf.Data + i * pixelBytes);
                m1 = halfToFloat(px[0]);
                m2 = halfToFloat(px[1]);
            }

            if (std::isfinite(m1) && std::isfinite(m2) && m1 > 0.01f && m1 < 0.99f)
            {
                ++validPixels;
                sumM1 += m1;
                sumM2 += m2;
                const float var = m2 - m1 * m1;
                if (var >= -1e-3f)
                {
                    ++momentOrderOk;
                    sumVar += (var > 0.0f) ? var : 0.0;
                }
            }
        }

        buf.release();

        const bool ok = (validPixels > pixelCount / 4u) && (momentOrderOk == validPixels);
        if (ok)
        {
            const double avgM1 = sumM1 / static_cast<double>(validPixels);
            const double avgM2 = sumM2 / static_cast<double>(validPixels);
            const double avgVar = sumVar / static_cast<double>(validPixels);
            T3D_LOG_INFO(LOG_TAG_APP,
                "PointLightShadowApp : [PASS] distance cube face +X mip %u (%ux%u) readback valid=%u/%zu avg(d=%.4f, d2=%.4f, var=%.6f)",
                mipLevel, expectedDim, expectedDim, validPixels, pixelCount, avgM1, avgM2, avgVar);
        }
        else
        {
            T3D_LOG_ERROR(LOG_TAG_APP,
                "PointLightShadowApp : [FAIL] distance cube face +X mip %u (%ux%u) invalid moments (valid=%u/%zu, orderOk=%u)",
                mipLevel, expectedDim, expectedDim, validPixels, pixelCount, momentOrderOk);
        }
        return ok;
    };

    const bool mip0Ok = verifyMip(mMip0Handle, 0u, kShadowSize);
    const bool mip2Ok = verifyMip(mMip2Handle, 2u, kShadowSize >> 2u);
    T3D_ASSERT(mip0Ok && mip2Ok);
}
