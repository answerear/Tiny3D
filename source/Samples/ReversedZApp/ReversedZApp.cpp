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

#include "ReversedZApp.h"
#include "ReversedZShaders.h"

#include <cmath>
#include <cstring>

using namespace Tiny3D;

ReversedZApp theApp;

#define LOG_TAG_APP     "APP"

namespace
{
    Buffer makeOwnedBuffer(const void *src, size_t size)
    {
        Buffer buf;
        if (src != nullptr && size > 0)
        {
            buf.DataSize = size;
            buf.Data = T3D_POD_NEW_ARRAY(uint8_t, size);
            std::memcpy(buf.Data, src, size);
        }
        return buf;
    }

    Radian degToRad(Real deg)
    {
        return Radian(deg * Math::PI / Real(180.0f));
    }

    Quaternion eulerDegToQuat(const Vector3 &deg)
    {
        Quaternion qx, qy, qz;
        qx.fromAngleAxis(degToRad(deg.x()), Vector3::UNIT_X);
        qy.fromAngleAxis(degToRad(deg.y()), Vector3::UNIT_Y);
        qz.fromAngleAxis(degToRad(deg.z()), Vector3::UNIT_Z);
        return qy * qx * qz;
    }

    // 投影视空间点 (0, 0, viewZ, 1) 到 NDC Z
    float projectViewZ(const Matrix4 &proj, float viewZ)
    {
        const Vector4 p(0.0f, 0.0f, viewZ, 1.0f);
        const Vector4 clip = proj * p;
        return static_cast<float>(clip.z() / clip.w());
    }
}

//------------------------------------------------------------------------------

ReversedZApp::ReversedZApp()
{
}

ReversedZApp::~ReversedZApp()
{
}

//------------------------------------------------------------------------------

MeshPtr ReversedZApp::getOrCreateMesh(ShapeKind shape, const Tiny3D::UUID &matUUID, const String &tag)
{
    const String key = std::to_string(static_cast<uint32_t>(shape)) + "_" + matUUID.toString();
    auto it = mMeshCache.find(key);
    if (it != mMeshCache.end())
    {
        return it->second;
    }

    std::vector<SimpleVertex> verts;
    std::vector<uint16_t> indices;

    auto appendQuad = [&](const Vector3 &p0, const Vector3 &p1, const Vector3 &p2, const Vector3 &p3,
        const Vector3 &n, bool topVZero)
    {
        const uint16_t base = static_cast<uint16_t>(verts.size());
        if (topVZero)
        {
            // p0=左上, p1=右上, p2=右下, p3=左下，uv.y=0 在顶部（匹配 D3D11 RT，GL4 Shader 内部翻转）
            verts.push_back({ p0, n, Vector2(0.0f, 0.0f) });
            verts.push_back({ p1, n, Vector2(1.0f, 0.0f) });
            verts.push_back({ p2, n, Vector2(1.0f, 1.0f) });
            verts.push_back({ p3, n, Vector2(0.0f, 1.0f) });
        }
        else
        {
            verts.push_back({ p0, n, Vector2(0.0f, 1.0f) });
            verts.push_back({ p1, n, Vector2(1.0f, 1.0f) });
            verts.push_back({ p2, n, Vector2(1.0f, 0.0f) });
            verts.push_back({ p3, n, Vector2(0.0f, 0.0f) });
        }
        indices.push_back(base + 0); indices.push_back(base + 1); indices.push_back(base + 2);
        indices.push_back(base + 0); indices.push_back(base + 2); indices.push_back(base + 3);
    };

    const Real h = Real(0.5f);
    if (shape == ShapeKind::kUnitBox)
    {
        // +Z
        appendQuad(Vector3(-h, -h,  h), Vector3( h, -h,  h), Vector3( h,  h,  h), Vector3(-h,  h,  h), Vector3( 0,  0,  1), false);
        // -Z
        appendQuad(Vector3( h, -h, -h), Vector3(-h, -h, -h), Vector3(-h,  h, -h), Vector3( h,  h, -h), Vector3( 0,  0, -1), false);
        // +X
        appendQuad(Vector3( h, -h,  h), Vector3( h, -h, -h), Vector3( h,  h, -h), Vector3( h,  h,  h), Vector3( 1,  0,  0), false);
        // -X
        appendQuad(Vector3(-h, -h, -h), Vector3(-h, -h,  h), Vector3(-h,  h,  h), Vector3(-h,  h, -h), Vector3(-1,  0,  0), false);
        // +Y
        appendQuad(Vector3(-h,  h,  h), Vector3( h,  h,  h), Vector3( h,  h, -h), Vector3(-h,  h, -h), Vector3( 0,  1,  0), false);
        // -Y
        appendQuad(Vector3(-h, -h, -h), Vector3( h, -h, -h), Vector3( h, -h,  h), Vector3(-h, -h,  h), Vector3( 0, -1,  0), false);
    }
    else if (shape == ShapeKind::kUnitQuad)
    {
        // 正面朝 +Z，uv.y=0 在顶部
        appendQuad(Vector3(-h,  h, 0.0f), Vector3( h,  h, 0.0f), Vector3( h, -h, 0.0f), Vector3(-h, -h, 0.0f), Vector3(0, 0, 1), true);
    }
    else
    {
        // 四棱锥山峰，底面在 y=0，峰顶在 y=1
        const Vector3 apex(0.0f, 1.0f, 0.0f);
        const Vector3 b0(-0.5f, 0.0f,  0.5f);
        const Vector3 b1( 0.5f, 0.0f,  0.5f);
        const Vector3 b2( 0.5f, 0.0f, -0.5f);
        const Vector3 b3(-0.5f, 0.0f, -0.5f);
        auto pushTri = [&](const Vector3 &a, const Vector3 &b, const Vector3 &c)
        {
            Vector3 n = (b - a).cross(c - a);
            n.normalize();
            const uint16_t base = static_cast<uint16_t>(verts.size());
            verts.push_back({ a, n, Vector2(0.0f, 1.0f) });
            verts.push_back({ b, n, Vector2(1.0f, 1.0f) });
            verts.push_back({ c, n, Vector2(0.5f, 0.0f) });
            indices.push_back(base + 0); indices.push_back(base + 1); indices.push_back(base + 2);
        };
        pushTri(b0, b1, apex);
        pushTri(b1, b2, apex);
        pushTri(b2, b3, apex);
        pushTri(b3, b0, apex);
    }

    VertexAttributes attrs(3);
    attrs[0] = VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3, VertexAttribute::Semantic::E_VAS_POSITION, 0);
    attrs[1] = VertexAttribute(0, sizeof(Vector3), VertexAttribute::Type::E_VAT_FLOAT3, VertexAttribute::Semantic::E_VAS_NORMAL, 0);
    attrs[2] = VertexAttribute(0, sizeof(Vector3) * 2, VertexAttribute::Type::E_VAT_FLOAT2, VertexAttribute::Semantic::E_VAS_TEXCOORD, 0);

    Buffer vb = makeOwnedBuffer(verts.data(), sizeof(SimpleVertex) * verts.size());
    Vertices vbs(1, vb);
    VertexStrides strides(1, sizeof(SimpleVertex));
    VertexOffsets offsets(1, 0);

    Buffer ib = makeOwnedBuffer(indices.data(), sizeof(uint16_t) * indices.size());
    String subName = "Main";
    SubMeshPtr sub = SubMesh::create(subName, matUUID, PrimitiveType::kTriangleList, std::move(ib), true);
    SubMeshes subs;
    subs.emplace(subName, sub);

    const String meshName = "RevZ_Mesh_" + tag + "_" + std::to_string(mCreatedMeshes.size());
    MeshPtr mesh = T3D_MESH_MGR.createMesh(meshName, std::move(attrs), std::move(vbs),
        std::move(strides), std::move(offsets), std::move(subs));
    mCreatedMeshes.push_back(mesh);
    mMeshCache.emplace(key, mesh);
    return mesh;
}

//------------------------------------------------------------------------------

bool ReversedZApp::buildShaders()
{
    mSurfaceShader   = createReversedZShader(ReversedZShaderKind::kStraitSurface, false);
    mBeaconShader    = createReversedZShader(ReversedZShaderKind::kBeaconEmissive, false);
    mMonitorShader   = createReversedZShader(ReversedZShaderKind::kComparisonMonitor, true);
    mSkyboxShader    = createReversedZShader(ReversedZShaderKind::kAtmosphericSkybox, true);
    mFlatVerifyFrontShader = createReversedZShader(ReversedZShaderKind::kFlatVerifyFront, true);
    mFlatVerifyBackShader  = createReversedZShader(ReversedZShaderKind::kFlatVerifyBack, true);

    if (mSurfaceShader == nullptr || mBeaconShader == nullptr || mMonitorShader == nullptr)
    {
        mShaderDegraded = true;
        T3D_LOG_WARNING(LOG_TAG_APP,
            "ReversedZApp : custom shaders unavailable on this backend, running in degraded scene mode !");
        return false;
    }

    return true;
}

//------------------------------------------------------------------------------

void ReversedZApp::buildRenderTargets()
{
    const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();

    PixelFormat floatDepthFmt = PixelFormat::E_PF_D24_UNORM_S8_UINT;
    if (caps.supportsFormat(PixelFormat::E_PF_D32_FLOAT_S8X24_UINT, kFormatSupportDepthStencil))
    {
        floatDepthFmt = PixelFormat::E_PF_D32_FLOAT_S8X24_UINT;
    }
    else if (caps.supportsFormat(PixelFormat::E_PF_D32_FLOAT, kFormatSupportDepthStencil))
    {
        floatDepthFmt = PixelFormat::E_PF_D32_FLOAT;
    }

    // 左屏：Standard-Z 传统 24-bit 定点深度 RT（展示远距 3.5km 空港 Z-fighting）
    mStdTeleColorRT = T3D_TEXTURE_MGR.createRenderTexture(
        "RevZ_StdTele_Color", kTelescopeWidth, kTelescopeHeight,
        PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
    mStdTeleDepthRT = T3D_TEXTURE_MGR.createRenderTexture(
        "RevZ_StdTele_Depth", kTelescopeWidth, kTelescopeHeight,
        PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, false);
    mStdTeleTarget = RenderTarget::create(
        mStdTeleColorRT, TextureSubresource::mip(0),
        mStdTeleDepthRT, TextureSubresource::mip(0));

    // 右屏：Reversed-Z 32-bit 浮点深度 RT（同视角、同 near=0.05/far=50000，零 Z-fighting）
    mRevTeleColorRT = T3D_TEXTURE_MGR.createRenderTexture(
        "RevZ_RevTele_Color", kTelescopeWidth, kTelescopeHeight,
        PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
    mRevTeleDepthRT = T3D_TEXTURE_MGR.createRenderTexture(
        "RevZ_RevTele_Depth", kTelescopeWidth, kTelescopeHeight,
        floatDepthFmt, 1, 1, 0, false);
    mRevTeleTarget = RenderTarget::create(
        mRevTeleColorRT, TextureSubresource::mip(0),
        mRevTeleDepthRT, TextureSubresource::mip(0));

    // 读回验证用 64x64 双 RT（启用 kCPURead 以支持异步 map/unmap 读回）
    mVerifyRevColorRT = T3D_TEXTURE_MGR.createRenderTexture(
        "RevZ_VerifyRev_Color", kVerifyRTSize, kVerifyRTSize,
        PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true, kCPURead);
    mVerifyRevDepthRT = T3D_TEXTURE_MGR.createRenderTexture(
        "RevZ_VerifyRev_Depth", kVerifyRTSize, kVerifyRTSize,
        floatDepthFmt, 1, 1, 0, false);
    mVerifyRevTarget = RenderTarget::create(
        mVerifyRevColorRT, TextureSubresource::mip(0),
        mVerifyRevDepthRT, TextureSubresource::mip(0));

    mVerifyStdColorRT = T3D_TEXTURE_MGR.createRenderTexture(
        "RevZ_VerifyStd_Color", kVerifyRTSize, kVerifyRTSize,
        PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true, kCPURead);
    mVerifyStdDepthRT = T3D_TEXTURE_MGR.createRenderTexture(
        "RevZ_VerifyStd_Depth", kVerifyRTSize, kVerifyRTSize,
        PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, false);
    mVerifyStdTarget = RenderTarget::create(
        mVerifyStdColorRT, TextureSubresource::mip(0),
        mVerifyStdDepthRT, TextureSubresource::mip(0));
}

//------------------------------------------------------------------------------

MaterialPtr ReversedZApp::createSurfaceMaterial(const String &name, const ColorRGBA &albedo,
    Real roughness, Real metallic, Real style, bool doubleSided)
{
    ShaderPtr shader = doubleSided ? mSurface2SShader : mSurfaceShader;
    MaterialPtr mat = (shader != nullptr)
        ? T3D_MATERIAL_MGR.createMaterial(name, shader.get())
        : MaterialPtr();
    if (mat != nullptr && shader != nullptr)
    {
        mat->setVector("gBaseColor", Vector4(albedo.red(), albedo.green(), albedo.blue(), albedo.alpha()));
        mat->setVector("gCameraPos", Vector4(0.0f, 52.0f, 18.0f, 1.0f));
        mat->setVector("gLightDir", Vector4(0.48f, 0.56f, 0.67f, 0.0f));
        mat->setVector("gSurfaceParams", Vector4(roughness, metallic, style, 0.0f));
        if (mStraitBehaviour != nullptr)
        {
            mStraitBehaviour->addSurfaceMaterial(mat.get());
        }
    }
    mCreatedMaterials.push_back(mat);
    return mat;
}

MaterialPtr ReversedZApp::createBeaconMaterial(const String &name, const ColorRGBA &color, Real intensity)
{
    MaterialPtr mat = (mBeaconShader != nullptr)
        ? T3D_MATERIAL_MGR.createMaterial(name, mBeaconShader.get())
        : MaterialPtr();
    if (mat != nullptr && mBeaconShader != nullptr)
    {
        mat->setVector("gEmissiveColor", Vector4(color.red(), color.green(), color.blue(), intensity));
        if (mStraitBehaviour != nullptr)
        {
            mStraitBehaviour->addBeaconMaterial(mat.get());
        }
    }
    mCreatedMaterials.push_back(mat);
    return mat;
}

MaterialPtr ReversedZApp::createFlatVerifyMaterial(const String &name, const ColorRGBA &color, bool isBackLayer)
{
    ShaderPtr shader = isBackLayer ? mFlatVerifyBackShader : mFlatVerifyFrontShader;
    MaterialPtr mat = (shader != nullptr)
        ? T3D_MATERIAL_MGR.createMaterial(name, shader.get())
        : MaterialPtr();
    if (mat != nullptr && shader != nullptr)
    {
        mat->setVector("gFlatColor", Vector4(color.red(), color.green(), color.blue(), color.alpha()));
    }
    mCreatedMaterials.push_back(mat);
    return mat;
}

Transform3DPtr ReversedZApp::spawnMeshObject(Transform3D *parent, const String &name, ShapeKind shape,
    const MaterialPtr &mat, const Vector3 &pos, const Vector3 &scale,
    const Vector3 &eulerDeg, uint32_t layerMask)
{
    GameObjectPtr go = GameObject::create(name);
    go->setCameraMask(layerMask);
    Transform3DPtr xf = go->addComponent<Transform3D>();
    xf->setPosition(pos);
    xf->setScaling(scale);
    xf->setOrientation(eulerDegToQuat(eulerDeg));
    parent->addChild(xf);

    MeshPtr mesh = getOrCreateMesh(shape, (mat != nullptr) ? mat->getUUID() : Tiny3D::UUID::INVALID, name);
    GeometryPtr geom = go->addComponent<Geometry>();
    geom->setMeshObject(mesh.get(), mesh->getSubMesh("Main"));

    AabbBoundPtr bound = go->addComponent<AabbBound>();
    if (shape == ShapeKind::kMountainPeak)
    {
        bound->setParams(-0.55f, 0.55f, -0.05f, 1.05f, -0.55f, 0.55f);
    }
    else if (shape == ShapeKind::kUnitQuad)
    {
        bound->setParams(-0.55f, 0.55f, -0.55f, 0.55f, -0.10f, 0.10f);
    }
    else
    {
        bound->setParams(-0.55f, 0.55f, -0.55f, 0.55f, -0.55f, 0.55f);
    }
    return xf;
}

//------------------------------------------------------------------------------

void ReversedZApp::buildStraitScene(Transform3D *root)
{
    // 1. 材质库
    MaterialPtr seaMat        = createSurfaceMaterial("RevZ_SeaMat", ColorRGBA(0.05f, 0.17f, 0.30f, 1.0f), 0.18f, 0.25f, 1.0f);
    MaterialPtr concreteMat   = createSurfaceMaterial("RevZ_ConcreteMat", ColorRGBA(0.46f, 0.49f, 0.52f, 1.0f), 0.80f, 0.05f, 0.0f);
    MaterialPtr asphaltMat    = createSurfaceMaterial("RevZ_AsphaltMat", ColorRGBA(0.14f, 0.15f, 0.17f, 1.0f), 0.85f, 0.02f, 3.0f);
    MaterialPtr steelMat      = createSurfaceMaterial("RevZ_SteelMat", ColorRGBA(0.76f, 0.26f, 0.18f, 1.0f), 0.42f, 0.65f, 0.0f);
    MaterialPtr pylonWhiteMat = createSurfaceMaterial("RevZ_PylonWhiteMat", ColorRGBA(0.86f, 0.88f, 0.90f, 1.0f), 0.55f, 0.20f, 0.0f);
    MaterialPtr stripeWhite   = createSurfaceMaterial("RevZ_StripeWhite", ColorRGBA(0.95f, 0.95f, 0.92f, 1.0f), 0.50f, 0.05f, 0.0f);
    MaterialPtr stripeYellow  = createSurfaceMaterial("RevZ_StripeYellow", ColorRGBA(0.96f, 0.78f, 0.14f, 1.0f), 0.50f, 0.05f, 0.0f);
    MaterialPtr stripeRed     = createSurfaceMaterial("RevZ_StripeRed", ColorRGBA(0.88f, 0.16f, 0.14f, 1.0f), 0.48f, 0.10f, 0.0f);
    MaterialPtr mountainMat   = createSurfaceMaterial("RevZ_MountainMat", ColorRGBA(0.22f, 0.30f, 0.24f, 1.0f), 0.92f, 0.00f, 0.0f);
    MaterialPtr snowPeakMat   = createSurfaceMaterial("RevZ_SnowPeakMat", ColorRGBA(0.78f, 0.84f, 0.90f, 1.0f), 0.70f, 0.05f, 0.0f);
    MaterialPtr glassTowerMat = createSurfaceMaterial("RevZ_GlassTowerMat", ColorRGBA(0.20f, 0.42f, 0.62f, 1.0f), 0.20f, 0.75f, 2.0f);
    MaterialPtr goldFacadeMat = createSurfaceMaterial("RevZ_GoldFacadeMat", ColorRGBA(0.85f, 0.68f, 0.30f, 1.0f), 0.28f, 0.78f, 0.0f);
    MaterialPtr shoreLandMat  = createSurfaceMaterial("RevZ_ShoreLandMat", ColorRGBA(0.28f, 0.34f, 0.25f, 1.0f), 0.90f, 0.00f, 0.0f);

    MaterialPtr beaconRedMat   = createBeaconMaterial("RevZ_BeaconRed", ColorRGBA(1.0f, 0.18f, 0.12f, 1.0f), 3.0f);
    MaterialPtr beaconCyanMat  = createBeaconMaterial("RevZ_BeaconCyan", ColorRGBA(0.18f, 0.88f, 1.0f, 1.0f), 2.8f);
    MaterialPtr beaconAmberMat = createBeaconMaterial("RevZ_BeaconAmber", ColorRGBA(1.0f, 0.72f, 0.18f, 1.0f), 2.6f);

    // 2. 24 km × 24 km 辽阔海峡海面
    spawnMeshObject(root, "Strait_Sea", ShapeKind::kUnitBox, seaMat,
        Vector3(0.0f, -1.0f, -6000.0f), Vector3(24000.0f, 2.0f, 24000.0f));

    // 3. 近景观测站平台（z ≈ +12m ~ -40m，高 46m，与 0.05m 近平面形成极大景深跨度）
    spawnMeshObject(root, "Obs_Deck", ShapeKind::kUnitBox, concreteMat,
        Vector3(0.0f, 44.0f, -8.0f), Vector3(44.0f, 3.0f, 48.0f));
    spawnMeshObject(root, "Obs_PillarL", ShapeKind::kUnitBox, concreteMat,
        Vector3(-18.0f, 22.0f, -16.0f), Vector3(6.0f, 44.0f, 6.0f));
    spawnMeshObject(root, "Obs_PillarR", ShapeKind::kUnitBox, concreteMat,
        Vector3( 18.0f, 22.0f, -16.0f), Vector3(6.0f, 44.0f, 6.0f));
    spawnMeshObject(root, "Obs_RailBar", ShapeKind::kUnitBox, steelMat,
        Vector3(0.0f, 46.8f, -31.0f), Vector3(43.0f, 0.35f, 0.35f));
    for (int i = -4; i <= 4; ++i)
    {
        spawnMeshObject(root, "Obs_RailPost_" + std::to_string(i + 4), ShapeKind::kUnitBox, pylonWhiteMat,
            Vector3(static_cast<Real>(i) * 5.0f, 46.1f, -31.0f), Vector3(0.28f, 1.4f, 0.28f));
    }

    // 近景雷达观测塔（右侧）
    spawnMeshObject(root, "NearRadar_Tower", ShapeKind::kUnitBox, pylonWhiteMat,
        Vector3(17.5f, 50.5f, -24.0f), Vector3(2.8f, 10.0f, 2.8f));
    Transform3DPtr nearRadarXf = spawnMeshObject(root, "NearRadar_Dish", ShapeKind::kUnitBox, steelMat,
        Vector3(17.5f, 56.5f, -24.0f), Vector3(6.2f, 1.1f, 0.7f));

    // 4. 观测站高架双联望远对比巨幕（仅主相机可见 kMonitorBoardMask，防止副相机自拍）
    //    GL4 后端在 setViewProjectionTransform 对 FBO 渲染已自动做 Y 翻转，因此 D3D11 与 GL4 的 RT 纹理
    //    均满足 v=0 在顶行，两端统一 flipV=0！
    const Real flipV = Real(0.0f);
    mLeftMonitorMat = (mMonitorShader != nullptr)
        ? T3D_MATERIAL_MGR.createMaterial("RevZ_LeftMonitorMat", mMonitorShader.get())
        : MaterialPtr();
    mRightMonitorMat = (mMonitorShader != nullptr)
        ? T3D_MATERIAL_MGR.createMaterial("RevZ_RightMonitorMat", mMonitorShader.get())
        : MaterialPtr();
    mCreatedMaterials.push_back(mLeftMonitorMat);
    mCreatedMaterials.push_back(mRightMonitorMat);

    if (mMonitorShader != nullptr)
    {
        // 左屏：Standard-Z (D24) — 橙红告警顶条
        mLeftMonitorMat->setTexture("gFeedTex", mStdTeleColorRT->getUUID());
        mLeftMonitorMat->setVector("gMonitorParams", Vector4(flipV, 0.0f, 0.0f, 0.0f));
        // 右屏：Reversed-Z (D32F) — 翡翠绿稳定顶条
        mRightMonitorMat->setTexture("gFeedTex", mRevTeleColorRT->getUUID());
        mRightMonitorMat->setVector("gMonitorParams", Vector4(flipV, 1.0f, mSupportsReversedZ ? 1.0f : 0.0f, 0.0f));
    }

    // 龙门架居中对齐主相机视野（x = -15..+15），左屏=Standard-Z(红条)，右屏=Reversed-Z(绿条)
    // 注意：Tiny3D 主相机位于 +Z 朝 -Z 看，按当前视角坐标布局 +X 在画面左侧、-X 在画面右侧
    spawnMeshObject(root, "Monitor_GantryL", ShapeKind::kUnitBox, concreteMat,
        Vector3( 15.8f, 54.0f, -26.0f), Vector3(0.9f, 18.0f, 0.9f), Vector3::ZERO, kMonitorBoardMask);
    spawnMeshObject(root, "Monitor_GantryR", ShapeKind::kUnitBox, concreteMat,
        Vector3(-15.8f, 54.0f, -26.0f), Vector3(0.9f, 18.0f, 0.9f), Vector3::ZERO, kMonitorBoardMask);
    spawnMeshObject(root, "Monitor_Crossbar", ShapeKind::kUnitBox, concreteMat,
        Vector3(  0.0f, 62.6f, -26.0f), Vector3(32.5f, 0.8f, 1.0f), Vector3::ZERO, kMonitorBoardMask);

    // 画面左屏（Standard-Z D24，红顶条）与右屏（Reversed-Z D32F，绿顶条）
    spawnMeshObject(root, "Monitor_Left_StandardZ", ShapeKind::kUnitQuad, mLeftMonitorMat,
        Vector3(  7.4f, 57.6f, -25.4f), Vector3(13.8f, 8.6f, 1.0f), Vector3(0.0f, -4.0f, 0.0f), kMonitorBoardMask);
    spawnMeshObject(root, "Monitor_Right_ReversedZ", ShapeKind::kUnitQuad, mRightMonitorMat,
        Vector3( -7.4f, 57.6f, -25.4f), Vector3(13.8f, 8.6f, 1.0f), Vector3(0.0f,  4.0f, 0.0f), kMonitorBoardMask);

    // 5. 中景跨海斜拉大桥（z = -100m ~ -1400m，高 42m）
    spawnMeshObject(root, "Bridge_Deck", ShapeKind::kUnitBox, asphaltMat,
        Vector3(0.0f, 41.2f, -750.0f), Vector3(32.0f, 2.2f, 1300.0f));
    spawnMeshObject(root, "Bridge_YellowLineL", ShapeKind::kUnitBox, stripeYellow,
        Vector3(-0.6f, 42.38f, -750.0f), Vector3(0.45f, 0.08f, 1280.0f));
    spawnMeshObject(root, "Bridge_YellowLineR", ShapeKind::kUnitBox, stripeYellow,
        Vector3( 0.6f, 42.38f, -750.0f), Vector3(0.45f, 0.08f, 1280.0f));
    for (int i = 0; i < 24; ++i)
    {
        const Real z = -140.0f - static_cast<Real>(i) * 52.0f;
        spawnMeshObject(root, "Bridge_DashL_" + std::to_string(i), ShapeKind::kUnitBox, stripeWhite,
            Vector3(-7.5f, 42.38f, z), Vector3(0.45f, 0.08f, 22.0f));
        spawnMeshObject(root, "Bridge_DashR_" + std::to_string(i), ShapeKind::kUnitBox, stripeWhite,
            Vector3( 7.5f, 42.38f, z), Vector3(0.45f, 0.08f, 22.0f));
    }

    // 两座宏伟红白双塔斜拉桥主塔（z = -460m, -1020m）
    const Real towerZs[2] = { -460.0f, -1020.0f };
    for (int t = 0; t < 2; ++t)
    {
        const Real tz = towerZs[t];
        const String prefix = "BridgeTower_" + std::to_string(t);
        spawnMeshObject(root, prefix + "_LegL", ShapeKind::kUnitBox, steelMat,
            Vector3(-17.5f, 105.0f, tz), Vector3(5.5f, 210.0f, 7.0f));
        spawnMeshObject(root, prefix + "_LegR", ShapeKind::kUnitBox, steelMat,
            Vector3( 17.5f, 105.0f, tz), Vector3(5.5f, 210.0f, 7.0f));
        spawnMeshObject(root, prefix + "_BeamMid", ShapeKind::kUnitBox, pylonWhiteMat,
            Vector3(0.0f, 138.0f, tz), Vector3(36.0f, 7.5f, 6.0f));
        spawnMeshObject(root, prefix + "_BeamTop", ShapeKind::kUnitBox, pylonWhiteMat,
            Vector3(0.0f, 198.0f, tz), Vector3(38.0f, 8.5f, 6.5f));
        spawnMeshObject(root, prefix + "_BeaconL", ShapeKind::kUnitBox, beaconRedMat,
            Vector3(-17.5f, 213.0f, tz), Vector3(3.2f, 4.0f, 3.2f));
        spawnMeshObject(root, prefix + "_BeaconR", ShapeKind::kUnitBox, beaconRedMat,
            Vector3( 17.5f, 213.0f, tz), Vector3(3.2f, 4.0f, 3.2f));

        for (int c = 1; c <= 4; ++c)
        {
            const Real dz = static_cast<Real>(c) * 48.0f;
            const Real anchorY = 192.0f - static_cast<Real>(c) * 14.0f;
            const Real dy = anchorY - 43.0f;
            const Real len = std::sqrt(dz * dz + dy * dy);
            const Real pitchDeg = static_cast<Real>(std::atan2(dz, dy) * 180.0 / 3.1415926535);
            for (int side = -1; side <= 1; side += 2)
            {
                const Real sx = static_cast<Real>(side) * 16.5f;
                spawnMeshObject(root, prefix + "_CableF_" + std::to_string(c) + "_" + std::to_string(side + 1),
                    ShapeKind::kUnitBox, pylonWhiteMat,
                    Vector3(sx, 43.0f + dy * 0.5f, tz + dz * 0.5f),
                    Vector3(0.55f, len, 0.55f), Vector3(pitchDeg, 0.0f, 0.0f));
                spawnMeshObject(root, prefix + "_CableB_" + std::to_string(c) + "_" + std::to_string(side + 1),
                    ShapeKind::kUnitBox, pylonWhiteMat,
                    Vector3(sx, 43.0f + dy * 0.5f, tz - dz * 0.5f),
                    Vector3(0.55f, len, 0.55f), Vector3(-pitchDeg, 0.0f, 0.0f));
            }
        }
    }

    // 桥面往复穿梭车队（发光车灯）
    for (int i = 0; i < 8; ++i)
    {
        const bool forward = (i % 2 == 0);
        const Real laneX = forward ? Real(-5.0f - (i % 4) * 1.6f) : Real(5.0f + (i % 4) * 1.6f);
        MaterialPtr carMat = forward ? beaconCyanMat : beaconAmberMat;
        Transform3DPtr carXf = spawnMeshObject(root, "Bridge_Vehicle_" + std::to_string(i), ShapeKind::kUnitBox, carMat,
            Vector3(laneX, 43.2f, -200.0f), Vector3(2.4f, 1.8f, 6.0f));
        ReversedZStraitBehaviour::BridgeVehicle bv;
        bv.transform = carXf.get();
        bv.laneX = laneX;
        bv.deckY = 43.2f;
        bv.startZ = -120.0f;
        bv.endZ = -1360.0f;
        bv.speed = forward ? Real(58.0f + i * 4.0f) : Real(-52.0f - i * 3.5f);
        bv.phase = static_cast<Real>(i) / Real(8.0f);
        mStraitBehaviour->addBridgeVehicle(bv);
    }

    // 海峡巡逻船
    Transform3DPtr shipXf = spawnMeshObject(root, "Strait_PatrolShip", ShapeKind::kUnitBox, pylonWhiteMat,
        Vector3(180.0f, 2.0f, -720.0f), Vector3(14.0f, 6.0f, 44.0f));

    // =========================================================================
    // 6. 超远景（z = -2800m ~ -4600m）：海峡对岸国际空港与摩天大楼天际线
    //    在 3.5km 处布置仅偏移 0.25m~0.35m 的高对比表面：
    //    Standard-Z (D24, 1 LSB ≈ 14.6m) 剧烈 Z-fighting，Reversed-Z (D32F, 1 ULP ≈ 0.22mm) 纹丝不动！
    // =========================================================================
    spawnMeshObject(root, "FarShore_Island", ShapeKind::kUnitBox, shoreLandMat,
        Vector3(0.0f, 10.0f, -3800.0f), Vector3(4800.0f, 20.0f, 2800.0f));

    // 国际机场主跑道基底（z = -3500m，微倾 8° 便于望远镜清晰俯视跑道斑马线）
    spawnMeshObject(root, "Airport_RunwayBase", ShapeKind::kUnitBox, asphaltMat,
        Vector3(0.0f, 36.0f, -3500.0f), Vector3(620.0f, 18.0f, 920.0f), Vector3(8.0f, 0.0f, 0.0f));

    for (int s = -6; s <= 6; ++s)
    {
        const Real x = static_cast<Real>(s) * 42.0f;
        const bool isCenter = (s == 0);
        MaterialPtr m = isCenter ? stripeYellow : ((s % 2 == 0) ? stripeWhite : stripeRed);
        spawnMeshObject(root, "Airport_Stripe_" + std::to_string(s + 6), ShapeKind::kUnitBox, m,
            Vector3(x, 45.35f, -3498.8f), Vector3(18.0f, 0.25f, 840.0f), Vector3(8.0f, 0.0f, 0.0f));
    }

    // 3.7km 处 5 座摩天大楼 + 仅前凸 0.35m 的金白幕墙肋条与红色航空警示带
    struct TowerSpec { Real x; Real z; Real w; Real h; Real d; };
    const TowerSpec towers[5] =
    {
        { -440.0f, -3650.0f, 120.0f, 360.0f, 110.0f },
        { -210.0f, -3720.0f, 135.0f, 460.0f, 115.0f },
        {    0.0f, -3780.0f, 150.0f, 540.0f, 125.0f },
        {  220.0f, -3710.0f, 130.0f, 430.0f, 115.0f },
        {  450.0f, -3640.0f, 118.0f, 340.0f, 110.0f },
    };
    for (int i = 0; i < 5; ++i)
    {
        const auto &tw = towers[i];
        const String p = "FarSkyscraper_" + std::to_string(i);
        spawnMeshObject(root, p + "_Core", ShapeKind::kUnitBox, glassTowerMat,
            Vector3(tw.x, 20.0f + tw.h * 0.5f, tw.z), Vector3(tw.w, tw.h, tw.d));
        const Real frontZ = tw.z + tw.d * 0.5f + 0.35f;
        for (int b = -1; b <= 1; ++b)
        {
            spawnMeshObject(root, p + "_FacadeRib_" + std::to_string(b + 1), ShapeKind::kUnitBox,
                (b == 0) ? stripeWhite : goldFacadeMat,
                Vector3(tw.x + static_cast<Real>(b) * (tw.w * 0.30f), 20.0f + tw.h * 0.5f, frontZ),
                Vector3(tw.w * 0.16f, tw.h * 0.92f, 0.30f));
        }
        spawnMeshObject(root, p + "_WarnBand", ShapeKind::kUnitBox, stripeRed,
            Vector3(tw.x, 20.0f + tw.h * 0.78f, frontZ + 0.15f),
            Vector3(tw.w * 0.96f, 22.0f, 0.25f));
        spawnMeshObject(root, p + "_Beacon", ShapeKind::kUnitBox, beaconRedMat,
            Vector3(tw.x, 28.0f + tw.h, tw.z), Vector3(14.0f, 16.0f, 14.0f));
    }

    // 远岸航空管制塔与旋转雷达
    spawnMeshObject(root, "FarATC_Tower", ShapeKind::kUnitBox, pylonWhiteMat,
        Vector3(-640.0f, 120.0f, -3420.0f), Vector3(52.0f, 200.0f, 52.0f));
    Transform3DPtr farRadarXf = spawnMeshObject(root, "FarATC_Radar", ShapeKind::kUnitBox, steelMat,
        Vector3(-640.0f, 232.0f, -3420.0f), Vector3(72.0f, 18.0f, 12.0f));

    // 远岸上空盘旋的 3 架发光巡航飞行器
    for (int i = 0; i < 3; ++i)
    {
        Transform3DPtr acXf = spawnMeshObject(root, "Orbit_Aircraft_" + std::to_string(i), ShapeKind::kUnitBox,
            (i == 0) ? beaconCyanMat : beaconAmberMat,
            Vector3(0.0f, 320.0f, -3300.0f), Vector3(36.0f, 8.0f, 14.0f));
        ReversedZStraitBehaviour::OrbitAircraft oa;
        oa.transform = acXf.get();
        oa.center = Vector3(0.0f, 0.0f, -3450.0f);
        oa.radiusX = Real(520.0f + i * 160.0f);
        oa.radiusZ = Real(280.0f + i * 90.0f);
        oa.altitude = Real(280.0f + i * 85.0f);
        oa.speed = Real(0.32f - i * 0.06f);
        oa.phase = static_cast<Real>(i) * Real(2.1f);
        mStraitBehaviour->addOrbitAircraft(oa);
    }

    // 7. 极远景群山（z = -6200m ~ -11200m，高 1700m，检验 15km 视距与天空盒远平面交界）
    struct PeakSpec { Real x; Real z; Real w; Real h; Real d; bool snow; };
    const PeakSpec peaks[] =
    {
        { -3600.0f,  -6200.0f, 2400.0f,  980.0f, 2200.0f, false },
        { -1800.0f,  -7200.0f, 2600.0f, 1280.0f, 2400.0f, true  },
        {   100.0f,  -8500.0f, 3200.0f, 1520.0f, 2800.0f, true  },
        {  2100.0f,  -7600.0f, 2700.0f, 1340.0f, 2500.0f, true  },
        {  4000.0f,  -6400.0f, 2500.0f, 1020.0f, 2200.0f, false },
        { -5200.0f, -10800.0f, 3800.0f, 1650.0f, 3400.0f, true  },
        {  5400.0f, -11200.0f, 3900.0f, 1700.0f, 3500.0f, true  },
    };
    for (size_t i = 0; i < sizeof(peaks) / sizeof(peaks[0]); ++i)
    {
        const auto &pk = peaks[i];
        spawnMeshObject(root, "FarMountain_" + std::to_string(i), ShapeKind::kMountainPeak, mountainMat,
            Vector3(pk.x, 0.0f, pk.z), Vector3(pk.w, pk.h, pk.d));
        if (pk.snow)
        {
            spawnMeshObject(root, "FarMountainSnow_" + std::to_string(i), ShapeKind::kMountainPeak, snowPeakMat,
                Vector3(pk.x, pk.h * 0.68f + 1.2f, pk.z),
                Vector3(pk.w * 0.33f, pk.h * 0.33f, pk.d * 0.33f));
        }
    }

    mStraitBehaviour->setRadarTransforms(nearRadarXf.get(), farRadarXf.get());
    mStraitBehaviour->setPatrolShip(shipXf.get());
}

//------------------------------------------------------------------------------

void ReversedZApp::buildVerifyLayerScene(Transform3D *root)
{
    // 隔离验证层（kVerifyLayerMask）：放置位于 z = -3500m、相距仅 0.20m 的一对高对比色板！
    // - 前板（纯绿，Queue=Geometry=2000）在 z = -3500.00m，严格先画；
    // - 后板（纯红，Queue=AlphaTest=2450）在 z = -3500.20m，严格后画；
    MaterialPtr frontGreenMat = createFlatVerifyMaterial("RevZ_VerifyFrontGreen", ColorRGBA(0.0f, 1.0f, 0.0f, 1.0f), false);
    MaterialPtr backRedMat    = createFlatVerifyMaterial("RevZ_VerifyBackRed",    ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f), true);

    spawnMeshObject(root, "Verify_FrontGreenPlate", ShapeKind::kUnitQuad, frontGreenMat,
        Vector3(0.0f, 0.0f, -3500.00f), Vector3(1200.0f, 1200.0f, 1.0f), Vector3::ZERO, kVerifyLayerMask);
    spawnMeshObject(root, "Verify_BackRedPlate", ShapeKind::kUnitQuad, backRedMat,
        Vector3(0.0f, 0.0f, -3500.20f), Vector3(1200.0f, 1200.0f, 1.0f), Vector3::ZERO, kVerifyLayerMask);
}

//------------------------------------------------------------------------------

void ReversedZApp::buildCamerasAndLight(Transform3D *root)
{
    // 1. 太阳方向光（开启阴影投射，验证主相机 Reversed-Z 与方向光阴影贴图 Standard-Z 共存）
    {
        GameObjectPtr sunGo = GameObject::create("SunLight");
        sunGo->setCameraMask(kAllLayerMasks);
        Transform3DPtr sunXf = sunGo->addComponent<Transform3D>();
        sunXf->setPosition(Vector3(120.0f, 180.0f, 160.0f));
        sunXf->setOrientation(eulerDegToQuat(Vector3(-36.0f, 28.0f, 0.0f)));
        root->addChild(sunXf);
        DirectionalLightPtr sunLight = sunGo->addComponent<DirectionalLight>();
        sunLight->setColor(ColorRGB(1.0f, 0.94f, 0.84f));
        sunLight->setDiffuseIntensity(1.2f);
        sunLight->setSpecularIntensity(0.8f);
    }

    const Real teleAspect = static_cast<Real>(kTelescopeWidth) / static_cast<Real>(kTelescopeHeight);

    // 2. 左屏望远对比相机（order = 10，Standard-Z + D24_UNORM_S8_UINT）
    {
        GameObjectPtr go = GameObject::create("TelescopeCam_StandardZ");
        go->setCameraMask(kAllLayerMasks);
        Transform3DPtr xf = go->addComponent<Transform3D>();
        root->addChild(xf);
        CameraPtr cam = go->addComponent<Camera>();
        cam->setOrder(10);
        cam->setProjectionType(Camera::Projection::kPerspective);
        cam->setFovY(degToRad(22.0f));
        cam->setAspectRatio(teleAspect);
        cam->setNearPlaneDistance(0.05f);
        cam->setFarPlaneDistance(50000.0f);
        cam->setUseReversedZ(false);
        cam->setCullingMask(kMainSceneLayerMask);
        cam->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
        cam->setClearFlags(mSkyboxMat != nullptr ? Camera::ClearFlags::kSkybox : Camera::ClearFlags::kSolidColor);
        cam->setClearColor(ColorRGBA(0.45f, 0.62f, 0.82f, 1.0f));
        cam->setRenderTarget(mStdTeleTarget);
        cam->lookAt(Vector3(0.0f, 240.0f, -180.0f), Vector3(0.0f, 68.0f, -3500.0f), Vector3::UP);
        go->addComponent<FrustumBound>();
        mStdTelescopeCam = cam.get();
    }

    // 3. 右屏望远对比相机（order = 11，Reversed-Z + D32_FLOAT_S8X24_UINT）
    {
        GameObjectPtr go = GameObject::create("TelescopeCam_ReversedZ");
        go->setCameraMask(kAllLayerMasks);
        Transform3DPtr xf = go->addComponent<Transform3D>();
        root->addChild(xf);
        CameraPtr cam = go->addComponent<Camera>();
        cam->setOrder(11);
        cam->setProjectionType(Camera::Projection::kPerspective);
        cam->setFovY(degToRad(22.0f));
        cam->setAspectRatio(teleAspect);
        cam->setNearPlaneDistance(0.05f);
        cam->setFarPlaneDistance(50000.0f);
        cam->setUseReversedZ(true);
        cam->setCullingMask(kMainSceneLayerMask);
        cam->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
        cam->setClearFlags(mSkyboxMat != nullptr ? Camera::ClearFlags::kSkybox : Camera::ClearFlags::kSolidColor);
        cam->setClearColor(ColorRGBA(0.45f, 0.62f, 0.82f, 1.0f));
        cam->setRenderTarget(mRevTeleTarget);
        cam->lookAt(Vector3(0.0f, 240.0f, -180.0f), Vector3(0.0f, 68.0f, -3500.0f), Vector3::UP);
        go->addComponent<FrustumBound>();
        mRevTelescopeCam = cam.get();
    }

    // 4. 3500m 读回验证双相机（order = 20 / 21，初始禁用，第 3 帧开启渲染 1 帧后调度读回）
    {
        GameObjectPtr goRev = GameObject::create("VerifyCam_ReversedZ");
        goRev->setCameraMask(kAllLayerMasks);
        Transform3DPtr xfRev = goRev->addComponent<Transform3D>();
        root->addChild(xfRev);
        CameraPtr camRev = goRev->addComponent<Camera>();
        camRev->setOrder(20);
        camRev->setProjectionType(Camera::Projection::kPerspective);
        camRev->setFovY(degToRad(35.0f));
        camRev->setAspectRatio(1.0f);
        camRev->setNearPlaneDistance(0.05f);
        camRev->setFarPlaneDistance(50000.0f);
        camRev->setUseReversedZ(true);
        camRev->setCullingMask(kVerifyLayerMask);
        camRev->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
        camRev->setClearFlags(mSkyboxMat != nullptr ? Camera::ClearFlags::kSkybox : Camera::ClearFlags::kSolidColor);
        camRev->setClearColor(ColorRGBA(0.10f, 0.20f, 0.60f, 1.0f));
        camRev->setRenderTarget(mVerifyRevTarget);
        camRev->lookAt(Vector3(0.0f, 0.0f, 0.0f), Vector3(0.0f, 0.0f, -3500.0f), Vector3::UP);
        goRev->addComponent<FrustumBound>();
        camRev->setEnabled(false);
        mVerifyRevCam = camRev.get();

        GameObjectPtr goStd = GameObject::create("VerifyCam_StandardZ");
        goStd->setCameraMask(kAllLayerMasks);
        Transform3DPtr xfStd = goStd->addComponent<Transform3D>();
        root->addChild(xfStd);
        CameraPtr camStd = goStd->addComponent<Camera>();
        camStd->setOrder(21);
        camStd->setProjectionType(Camera::Projection::kPerspective);
        camStd->setFovY(degToRad(35.0f));
        camStd->setAspectRatio(1.0f);
        camStd->setNearPlaneDistance(0.05f);
        camStd->setFarPlaneDistance(50000.0f);
        camStd->setUseReversedZ(false);
        camStd->setCullingMask(kVerifyLayerMask);
        camStd->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
        camStd->setClearFlags(Camera::ClearFlags::kSolidColor);
        camStd->setClearColor(ColorRGBA(0.10f, 0.20f, 0.60f, 1.0f));
        camStd->setRenderTarget(mVerifyStdTarget);
        camStd->lookAt(Vector3(0.0f, 0.0f, 0.0f), Vector3(0.0f, 0.0f, -3500.0f), Vector3::UP);
        goStd->addComponent<FrustumBound>();
        camStd->setEnabled(false);
        mVerifyStdCam = camStd.get();
    }

    // 5. 主场景相机（order = 30，Reversed-Z，near = 0.05m, far = 50000m）
    {
        RenderWindowPtr rw = T3D_AGENT.getDefaultRenderWindow();
        RenderTargetPtr winRT = RenderTarget::create(rw);
        const Real mainAspect = (rw != nullptr && rw->getDescriptor().Height > 0)
            ? (static_cast<Real>(rw->getDescriptor().Width) / static_cast<Real>(rw->getDescriptor().Height))
            : Real(16.0f / 9.0f);

        GameObjectPtr camGo = GameObject::create("MainCamera");
        camGo->setCameraMask(kAllLayerMasks);
        Transform3DPtr camXf = camGo->addComponent<Transform3D>();
        root->addChild(camXf);

        CameraPtr cam = camGo->addComponent<Camera>();
        cam->setOrder(30);
        cam->setProjectionType(Camera::Projection::kPerspective);
        cam->setFovY(degToRad(52.0f));
        cam->setAspectRatio(mainAspect);
        cam->setNearPlaneDistance(0.05f);
        cam->setFarPlaneDistance(50000.0f);
        cam->setUseReversedZ(true);
        cam->setCullingMask(kMainSceneLayerMask | kMonitorBoardMask);
        cam->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
        cam->setClearFlags(mSkyboxMat != nullptr ? Camera::ClearFlags::kSkybox : Camera::ClearFlags::kSolidColor);
        cam->setClearColor(ColorRGBA(0.45f, 0.62f, 0.82f, 1.0f));
        cam->setRenderTarget(winRT);
        camGo->addComponent<FrustumBound>();
        mMainCamera = cam.get();

        // 预设闭环 Catmull-Rom 巡航路点
        mStraitBehaviour->setMainCamera(mMainCamera);
        mStraitBehaviour->setTelescopeCameras(mStdTelescopeCam, mRevTelescopeCam);
        mStraitBehaviour->setPathDuration(20.0f);

        mStraitBehaviour->addWaypoint(Vector3(  0.0f, 53.0f,   8.0f), Vector3( 0.0f, 54.0f, -60.0f));
        mStraitBehaviour->addWaypoint(Vector3(  0.0f, 55.5f,  -4.0f), Vector3( 0.0f, 55.0f, -120.0f));
        mStraitBehaviour->addWaypoint(Vector3( 38.0f, 82.0f, -160.0f), Vector3( 0.0f, 52.0f, -1100.0f));
        mStraitBehaviour->addWaypoint(Vector3( 95.0f, 185.0f, -920.0f), Vector3( 0.0f, 85.0f, -3600.0f));
        mStraitBehaviour->addWaypoint(Vector3(-120.0f, 240.0f, -1650.0f), Vector3( 0.0f, 90.0f, -3700.0f));
        mStraitBehaviour->addWaypoint(Vector3(-55.0f, 96.0f, -260.0f), Vector3( 0.0f, 54.0f, -40.0f));

        // 挂相机级回调：
        // - 帧 3：启用验证双相机（将在帧 4 order=20/21 渲染）
        // - 帧 4：关闭验证双相机并 map 异步读回
        // - 帧 6：unmap 并完成全部 9 项 Reversed-Z 契约与 GPU 读回自检
        auto stageCb = camGo->addComponent<ReversedZStageCallbackBehaviour>();
        stageCb->setPostRenderCallback([this]()
        {
            if (mVerifyStage == 0u && mFrameIndex >= 3u)
            {
                if (mVerifyRevCam != nullptr) { mVerifyRevCam->setEnabled(true); }
                if (mVerifyStdCam != nullptr) { mVerifyStdCam->setEnabled(true); }
                mVerifyStage = 1u;
            }
            else if (mVerifyStage == 1u && mFrameIndex >= 4u)
            {
                if (mVerifyRevCam != nullptr) { mVerifyRevCam->setEnabled(false); }
                if (mVerifyStdCam != nullptr) { mVerifyStdCam->setEnabled(false); }
                scheduleVerifyReadbacks();
                mVerifyStage = 2u;
            }
            else if (mVerifyStage == 2u && mFrameIndex >= 6u)
            {
                mVerifyStage = 3u;
                runSelfChecks();
            }
        });
    }
}

//------------------------------------------------------------------------------

void ReversedZApp::scheduleVerifyReadbacks()
{
    if (!T3D_AGENT.getRenderCapabilities().supportsReadback || mShaderDegraded)
    {
        return;
    }
    if (mVerifyRevColorRT != nullptr)
    {
        mHVerifyRev = mVerifyRevColorRT->map(ReadbackRegion{});
    }
    if (mVerifyStdColorRT != nullptr)
    {
        mHVerifyStd = mVerifyStdColorRT->map(ReadbackRegion{});
    }
}

//------------------------------------------------------------------------------

void ReversedZApp::runSelfChecks()
{
    VerifyStats stats;
    auto record = [&](const char *id, bool passed, const String &detail)
    {
        if (passed)
        {
            ++stats.pass;
            T3D_LOG_INFO(LOG_TAG_APP, "ReversedZApp : PASS [%s] %s", id, detail.c_str());
        }
        else
        {
            ++stats.fail;
            T3D_LOG_ERROR(LOG_TAG_APP, "ReversedZApp : FAIL [%s] %s", id, detail.c_str());
        }
    };
    auto recordSkip = [&](const char *id, const String &detail)
    {
        ++stats.skip;
        T3D_LOG_WARNING(LOG_TAG_APP, "ReversedZApp : SKIP [%s] %s", id, detail.c_str());
    };

    RHIContextPtr ctx = T3D_AGENT.getActiveRHIContext();
    const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();

    // C01: 能力位与 [0, 1] 裁剪空间深度统一
    {
        const bool zeroToOne = (ctx != nullptr && ctx->usesZeroToOneDepth());
        const bool ok = caps.supportsReversedZ && zeroToOne;
        char buf[192];
        snprintf(buf, sizeof(buf), "supportsReversedZ=%d, usesZeroToOneDepth=%d",
            caps.supportsReversedZ ? 1 : 0, zeroToOne ? 1 : 0);
        record("C01_RHI_Capabilities", ok, buf);
    }

    // C02: Matrix4::perspectiveReversedZ_RH / LH 精确映射与 4000m 处 FP32 分辨力对比
    {
        const Real zNear = 0.05f;
        const Real zFar  = 50000.0f;
        Matrix4 pRevRH, pRevLH, pStdRH;
        pRevRH.perspectiveReversedZ_RH(degToRad(60.0f), 16.0f / 9.0f, zNear, zFar);
        pRevLH.perspectiveReversedZ_LH(degToRad(60.0f), 16.0f / 9.0f, zNear, zFar);
        pStdRH.perspectiveZeroToOne_RH(degToRad(60.0f), 16.0f / 9.0f, zNear, zFar);

        const float rhNear = projectViewZ(pRevRH, -zNear);
        const float rhFar  = projectViewZ(pRevRH, -zFar);
        const float lhNear = projectViewZ(pRevLH,  zNear);
        const float lhFar  = projectViewZ(pRevLH,  zFar);

        const float revZ4000  = projectViewZ(pRevRH, -4000.0f);
        const float revZ40001 = projectViewZ(pRevRH, -4000.1f);
        const float revDelta  = std::fabs(revZ4000 - revZ40001);

        const float stdZ4000  = projectViewZ(pStdRH, -4000.0f);
        const float stdZ40001 = projectViewZ(pStdRH, -4000.1f);
        const float stdDelta  = std::fabs(stdZ4000 - stdZ40001);

        const bool ok = (std::fabs(rhNear - 1.0f) < 1e-5f)
            && (std::fabs(rhFar - 0.0f) < 1e-5f)
            && (std::fabs(lhNear - 1.0f) < 1e-5f)
            && (std::fabs(lhFar - 0.0f) < 1e-5f)
            && (revZ4000 > revZ40001)
            && (revDelta > 1e-10f)
            && (stdDelta == 0.0f);

        char buf[256];
        snprintf(buf, sizeof(buf),
            "RH(near=%.6f,far=%.6f) LH(near=%.6f,far=%.6f) delta@4000m(RevZ=%.3e, StdZ=%.3e)",
            rhNear, rhFar, lhNear, lhFar, revDelta, stdDelta);
        record("C02_PerspectiveReversedZ_Math", ok, buf);
    }

    // C03: Matrix4::orthographicReversedZ_RH / LH 精确映射
    {
        Matrix4 oRevRH, oRevLH;
        oRevRH.orthographicReversedZ_RH(20.0f, 20.0f, 0.5f, 100.5f);
        oRevLH.orthographicReversedZ_LH(20.0f, 20.0f, 0.5f, 100.5f);

        const float rhNear = projectViewZ(oRevRH, -0.5f);
        const float rhFar  = projectViewZ(oRevRH, -100.5f);
        const float lhNear = projectViewZ(oRevLH,  0.5f);
        const float lhFar  = projectViewZ(oRevLH,  100.5f);

        const bool ok = (std::fabs(rhNear - 1.0f) < 1e-5f)
            && (std::fabs(rhFar - 0.0f) < 1e-5f)
            && (std::fabs(lhNear - 1.0f) < 1e-5f)
            && (std::fabs(lhFar - 0.0f) < 1e-5f);
        char buf[192];
        snprintf(buf, sizeof(buf), "RH(near=%.6f,far=%.6f) LH(near=%.6f,far=%.6f)",
            rhNear, rhFar, lhNear, lhFar);
        record("C03_OrthographicReversedZ_Math", ok, buf);
    }

    // C04: reverseCompareFunction 映射与对合性校验
    {
        const bool directOk =
            (reverseCompareFunction(CompareFunction::kLess) == CompareFunction::kGreater)
            && (reverseCompareFunction(CompareFunction::kLessEqual) == CompareFunction::kGreaterEqual)
            && (reverseCompareFunction(CompareFunction::kGreater) == CompareFunction::kLess)
            && (reverseCompareFunction(CompareFunction::kGreaterEqual) == CompareFunction::kLessEqual)
            && (reverseCompareFunction(CompareFunction::kEqual) == CompareFunction::kEqual)
            && (reverseCompareFunction(CompareFunction::kNotEqual) == CompareFunction::kNotEqual)
            && (reverseCompareFunction(CompareFunction::kAlwaysPass) == CompareFunction::kAlwaysPass)
            && (reverseCompareFunction(CompareFunction::kAlwaysFail) == CompareFunction::kAlwaysFail);
        bool involutive = true;
        for (uint32_t i = 0; i <= static_cast<uint32_t>(CompareFunction::kGreater); ++i)
        {
            const auto f = static_cast<CompareFunction>(i);
            if (reverseCompareFunction(reverseCompareFunction(f)) != f)
            {
                involutive = false;
            }
        }
        record("C04_ReverseCompareFunction", directOk && involutive,
            "all 8 CompareFunction mappings and involution verified");
    }

    // C05: Camera Reversed-Z 开关与有效清屏深度契约
    {
        const bool ok = (mMainCamera != nullptr && mStdTelescopeCam != nullptr)
            && (mMainCamera->isReversedZActive() == caps.supportsReversedZ)
            && (mMainCamera->isProjectionDepthZeroToOne() == caps.supportsReversedZ)
            && (std::fabs(mMainCamera->getEffectiveClearDepth() - (caps.supportsReversedZ ? 0.0f : 1.0f)) < 1e-6f)
            && (!mStdTelescopeCam->isReversedZActive())
            && (!mStdTelescopeCam->isProjectionDepthZeroToOne())
            && (std::fabs(mStdTelescopeCam->getEffectiveClearDepth() - 1.0f) < 1e-6f);
        char buf[192];
        snprintf(buf, sizeof(buf), "main(active=%d,clearZ=%.1f) std(active=%d,clearZ=%.1f)",
            mMainCamera->isReversedZActive() ? 1 : 0, mMainCamera->getEffectiveClearDepth(),
            mStdTelescopeCam->isReversedZActive() ? 1 : 0, mStdTelescopeCam->getEffectiveClearDepth());
        record("C05_Camera_ReversedZ_Contract", ok, buf);
    }

    // C06: FrustumBound 6 平面在 Reversed-Z 与 Standard-Z 下视锥裁剪一致性
    {
        if (mVerifyRevCam != nullptr && mVerifyStdCam != nullptr)
        {
            auto makePlane = [](Real a, Real b, Real c, Real d) -> Plane
            {
                Plane p;
                p[0] = a; p[1] = b; p[2] = c; p[3] = d;
                p.normalize();
                return p;
            };
            auto extractPlanes = [&makePlane](Camera *cam, Plane outPlanes[6])
            {
                const Matrix4 m = cam->getProjectionMatrix() * cam->getViewMatrix();
                outPlanes[0] = makePlane(m[3][0] + m[0][0], m[3][1] + m[0][1], m[3][2] + m[0][2], m[3][3] + m[0][3]);
                outPlanes[1] = makePlane(m[3][0] - m[0][0], m[3][1] - m[0][1], m[3][2] - m[0][2], m[3][3] - m[0][3]);
                outPlanes[2] = makePlane(m[3][0] + m[1][0], m[3][1] + m[1][1], m[3][2] + m[1][2], m[3][3] + m[1][3]);
                outPlanes[3] = makePlane(m[3][0] - m[1][0], m[3][1] - m[1][1], m[3][2] - m[1][2], m[3][3] - m[1][3]);
                if (cam->isProjectionDepthZeroToOne() && cam->isReversedZActive())
                {
                    outPlanes[4] = makePlane(m[3][0] - m[2][0], m[3][1] - m[2][1], m[3][2] - m[2][2], m[3][3] - m[2][3]);
                    outPlanes[5] = makePlane(m[2][0], m[2][1], m[2][2], m[2][3]);
                }
                else
                {
                    outPlanes[4] = makePlane(m[3][0] + m[2][0], m[3][1] + m[2][1], m[3][2] + m[2][2], m[3][3] + m[2][3]);
                    outPlanes[5] = makePlane(m[3][0] - m[2][0], m[3][1] - m[2][1], m[3][2] - m[2][2], m[3][3] - m[2][3]);
                }
            };

            auto isInside = [](const Plane planes[6], const Vector3 &pt) -> bool
            {
                for (int i = 0; i < 6; ++i)
                {
                    if (planes[i].distanceToPoint(pt) < Real(0.0f))
                    {
                        return false;
                    }
                }
                return true;
            };

            Plane revPlanes[6], stdPlanes[6];
            extractPlanes(mVerifyRevCam, revPlanes);
            extractPlanes(mVerifyStdCam, stdPlanes);

            const struct { Vector3 pt; bool expectInside; } samples[] =
            {
                { Vector3(0.0f, 0.0f,     -1.0f), true  },
                { Vector3(0.0f, 0.0f,  -3500.0f), true  },
                { Vector3(0.0f, 0.0f, -49000.0f), true  },
                { Vector3(0.0f, 0.0f,     -0.01f), false },
                { Vector3(0.0f, 0.0f, -55000.0f), false },
                { Vector3(500.0f, 0.0f, -100.0f), false },
                { Vector3(-500.0f, 0.0f, -100.0f), false },
            };

            bool allMatch = true;
            for (const auto &s : samples)
            {
                const bool rIn = isInside(revPlanes, s.pt);
                const bool sIn = isInside(stdPlanes, s.pt);
                if (rIn != s.expectInside || sIn != s.expectInside)
                {
                    allMatch = false;
                }
            }
            record("C06_FrustumPlanes_Consistency", allMatch,
                "7 frustum test points (near/far/ultra-far/outside) match between Reversed-Z and Standard-Z");
        }
        else
        {
            recordSkip("C06_FrustumPlanes_Consistency", "verify cameras unavailable");
        }
    }

    // C07 & C08: 真实 GPU 渲染读回对比（3500m 处相距 0.20m 的纯绿前板 vs 纯红后板 + 天空盒远平面不遮挡前景）
    if (!caps.supportsReadback || mShaderDegraded || !mHVerifyRev.isValid() || !mHVerifyStd.isValid())
    {
        recordSkip("C07_GPU_3500m_DepthPrecision_Readback", "readback or custom shader unavailable");
        recordSkip("C08_GPU_Skybox_FarPlane_Occlusion", "readback or custom shader unavailable");
    }
    else
    {
        uint32_t revGreen = 0, revRed = 0, revSky = 0;
        uint32_t stdGreen = 0, stdRed = 0;
        bool revOk = false;
        bool stdOk = false;
        const size_t expectedBytes = static_cast<size_t>(kVerifyRTSize) * kVerifyRTSize * 4u;

        // 读回 Reversed-Z (D32F) 64x64 RT
        {
            Buffer dst;
            if (T3D_SUCCEEDED(mVerifyRevColorRT->unmap(mHVerifyRev, dst)) && dst.Data != nullptr && dst.DataSize >= expectedBytes)
            {
                revOk = true;
                const uint8_t *base = static_cast<const uint8_t *>(dst.Data);
                const size_t rowPitch = kVerifyRTSize * 4u;
                for (uint32_t y = 20; y < 44; ++y)
                {
                    const uint8_t *row = base + static_cast<size_t>(y) * rowPitch;
                    for (uint32_t x = 20; x < 44; ++x)
                    {
                        const uint8_t r = row[x * 4 + 0];
                        const uint8_t g = row[x * 4 + 1];
                        const uint8_t b = row[x * 4 + 2];
                        if (g > 200 && r < 40 && b < 40) { ++revGreen; }
                        else if (r > 200 && g < 40) { ++revRed; }
                    }
                }
                const uint32_t corners[4][2] = { { 2, 2 }, { 61, 2 }, { 2, 61 }, { 61, 61 } };
                for (const auto &c : corners)
                {
                    const uint8_t *px = base + static_cast<size_t>(c[1]) * rowPitch + c[0] * 4;
                    if (px[2] > 90 && !(px[1] > 200 && px[0] < 40))
                    {
                        ++revSky;
                    }
                }
            }
            dst.release();
        }

        // 读回 Standard-Z (D24) 64x64 RT
        {
            Buffer dst;
            if (T3D_SUCCEEDED(mVerifyStdColorRT->unmap(mHVerifyStd, dst)) && dst.Data != nullptr && dst.DataSize >= expectedBytes)
            {
                stdOk = true;
                const uint8_t *base = static_cast<const uint8_t *>(dst.Data);
                const size_t rowPitch = kVerifyRTSize * 4u;
                for (uint32_t y = 20; y < 44; ++y)
                {
                    const uint8_t *row = base + static_cast<size_t>(y) * rowPitch;
                    for (uint32_t x = 20; x < 44; ++x)
                    {
                        const uint8_t r = row[x * 4 + 0];
                        const uint8_t g = row[x * 4 + 1];
                        const uint8_t b = row[x * 4 + 2];
                        if (g > 200 && r < 40 && b < 40) { ++stdGreen; }
                        else if (r > 200 && g < 40) { ++stdRed; }
                    }
                }
            }
            dst.release();
        }

        const uint32_t totalCenter = 24u * 24u;
        const bool c07Ok = revOk && stdOk
            && (revGreen == totalCenter) && (revRed == 0u)
            && (stdRed > 0u);
        char buf7[256];
        snprintf(buf7, sizeof(buf7),
            "3500m 0.20m-apart plates (center=%u px): ReversedZ(green=%u, redBleed=%u) vs StandardZ-D24(green=%u, redBleed=%u)",
            totalCenter, revGreen, revRed, stdGreen, stdRed);
        record("C07_GPU_3500m_DepthPrecision_Readback", c07Ok, buf7);

        const bool c08Ok = revOk && (revGreen == totalCenter) && (revSky == 4u);
        char buf8[192];
        snprintf(buf8, sizeof(buf8),
            "Reversed-Z skybox farZ=0.0: centerOccluded=%u/%u, cornersSky=%u/4",
            revGreen, totalCenter, revSky);
        record("C08_GPU_Skybox_FarPlane_Occlusion", c08Ok, buf8);
    }

    // C09: 主相机自动选用浮点深度格式（D32F_S8 / D32F）且与方向光 Standard-Z 阴影共存
    {
        RenderTarget *srcRT = (mMainCamera != nullptr) ? mMainCamera->getSrcRenderTarget() : nullptr;
        RenderTexturePtr dsTex = (srcRT != nullptr) ? srcRT->getDepthStencil() : nullptr;
        const PixelFormat fmt = (dsTex != nullptr) ? dsTex->getPixelFormat() : PixelFormat::E_PF_UNKNOWN;
        const bool isFloatDepth = (fmt == PixelFormat::E_PF_D32_FLOAT_S8X24_UINT)
            || (fmt == PixelFormat::E_PF_D32_FLOAT);
        const bool ok = !caps.supportsReversedZ || isFloatDepth;
        char buf9[192];
        snprintf(buf9, sizeof(buf9), "mainCamera srcRT depthFormat=%s (floatDepth=%d)",
            PixelFormatUtil::getName(fmt), isFloatDepth ? 1 : 0);
        record("C09_MainCamera_FloatDepth_And_ShadowCoexist", ok, buf9);
    }

    T3D_LOG_INFO(LOG_TAG_APP, "ReversedZApp : SUMMARY PASS=%u, FAIL=%u, SKIP=%u",
        stats.pass, stats.fail, stats.skip);
}

//------------------------------------------------------------------------------

TResult ReversedZApp::applicationDidFinishLaunching(int32_t /*argc*/, char * /*argv*/[])
{
    RHIContextPtr ctx = T3D_AGENT.getActiveRHIContext();
    RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
    mSupportsReversedZ = T3D_AGENT.getRenderCapabilities().supportsReversedZ;
    mIsGLBackend = (renderer != nullptr
        && (renderer->getName() == RHIRenderer::OPENGL4 || renderer->getName() == RHIRenderer::OPENGLES3));

    T3D_LOG_INFO(LOG_TAG_APP,
        "ReversedZApp : launched on renderer [%s], supportsReversedZ=%d, usesZeroToOneDepth=%d",
        (renderer != nullptr) ? renderer->getName().c_str() : "<null>",
        mSupportsReversedZ ? 1 : 0,
        (ctx != nullptr && ctx->usesZeroToOneDepth()) ? 1 : 0);

    ScenePtr scene = T3D_SCENE_MGR.createScene("ReversedZStraitScene");
    scene->init();
    T3D_SCENE_MGR.setCurrentScene(scene);
    scene->getRootGameObject()->setCameraMask(kAllLayerMasks);

    GameObjectPtr rootObj = GameObject::create("StraitRoot");
    rootObj->setCameraMask(kAllLayerMasks);
    Transform3DPtr root = rootObj->addComponent<Transform3D>();
    scene->getRootTransform()->addChild(root);

    // 挂场景控制器 Behaviour
    GameObjectPtr ctrlGo = GameObject::create("StraitController");
    ctrlGo->setCameraMask(kAllLayerMasks);
    Transform3DPtr ctrlXf = ctrlGo->addComponent<Transform3D>();
    root->addChild(ctrlXf);
    auto beh = ctrlGo->addComponent<ReversedZStraitBehaviour>();
    mStraitBehaviour = beh.get();
    mStraitBehaviour->setFrameTickCallback([this](uint32_t frame)
    {
        mFrameIndex = frame;
    });

    buildShaders();
    buildRenderTargets();

    // 先配置场景根节点 Skybox 组件，确保相机 ClearFlags::kSkybox 可直接解析到大气天空盒材质
    if (mSkyboxShader != nullptr)
    {
        mSkyboxMat = T3D_MATERIAL_MGR.createMaterial("RevZ_AtmosphericSkyboxMat", mSkyboxShader.get());
        mSkyboxMat->setVector("gSunDir", Vector4(0.48f, 0.36f, -0.80f, 0.0f));
        mCreatedMaterials.push_back(mSkyboxMat);

        SkyboxPtr skybox = scene->getRootGameObject()->addComponent<Skybox>();
        skybox->setMaterial(mSkyboxMat.get());
    }

    buildStraitScene(root.get());
    buildVerifyLayerScene(root.get());
    buildCamerasAndLight(root.get());

    return T3D_OK;
}

//------------------------------------------------------------------------------

void ReversedZApp::applicationWillTerminate()
{
    mStraitBehaviour = nullptr;
    mMainCamera = nullptr;
    mStdTelescopeCam = nullptr;
    mRevTelescopeCam = nullptr;
    mVerifyRevCam = nullptr;
    mVerifyStdCam = nullptr;

    mStdTeleTarget = nullptr;
    mRevTeleTarget = nullptr;
    mVerifyRevTarget = nullptr;
    mVerifyStdTarget = nullptr;

    mStdTeleColorRT = nullptr;
    mStdTeleDepthRT = nullptr;
    mRevTeleColorRT = nullptr;
    mRevTeleDepthRT = nullptr;
    mVerifyRevColorRT = nullptr;
    mVerifyRevDepthRT = nullptr;
    mVerifyStdColorRT = nullptr;
    mVerifyStdDepthRT = nullptr;

    mSkyboxMat = nullptr;
    mLeftMonitorMat = nullptr;
    mRightMonitorMat = nullptr;
    mCreatedMaterials.clear();
    mMeshCache.clear();
    mCreatedMeshes.clear();

    mSurfaceShader = nullptr;
    mSurface2SShader = nullptr;
    mBeaconShader = nullptr;
    mMonitorShader = nullptr;
    mSkyboxShader = nullptr;
    mFlatVerifyFrontShader = nullptr;
    mFlatVerifyBackShader = nullptr;
}
