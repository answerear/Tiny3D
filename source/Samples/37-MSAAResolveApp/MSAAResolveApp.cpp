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

#include "MSAAResolveApp.h"
#include "MSAAResolveShaders.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace Tiny3D;

MSAAResolveApp theApp;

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

    void configureLinearClampNoMip(RenderTexture *rt)
    {
        if (rt == nullptr)
        {
            return;
        }
        SamplerDesc sd;
        sd.MinFilter = FilterOptions::kLinear;
        sd.MagFilter = FilterOptions::kLinear;
        sd.MipFilter = FilterOptions::kNone;
        sd.AddressU  = TextureAddressMode::kClamp;
        sd.AddressV  = TextureAddressMode::kClamp;
        sd.AddressW  = TextureAddressMode::kClamp;
        rt->setSamplerDesc(sd);
    }

    bool nearU8(const uint8_t px[4], uint8_t r, uint8_t g, uint8_t b, int tol = 6)
    {
        return std::abs(static_cast<int>(px[0]) - static_cast<int>(r)) <= tol
            && std::abs(static_cast<int>(px[1]) - static_cast<int>(g)) <= tol
            && std::abs(static_cast<int>(px[2]) - static_cast<int>(b)) <= tol;
    }
}

//------------------------------------------------------------------------------

MSAAResolveApp::MSAAResolveApp()
{
}

MSAAResolveApp::~MSAAResolveApp()
{
}

//------------------------------------------------------------------------------

MeshPtr MSAAResolveApp::getOrCreateMesh(ShapeKind shape, const Tiny3D::UUID &matUUID, const String &tag)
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
        appendQuad(Vector3(-h, -h,  h), Vector3( h, -h,  h), Vector3( h,  h,  h), Vector3(-h,  h,  h), Vector3( 0,  0,  1), false);
        appendQuad(Vector3( h, -h, -h), Vector3(-h, -h, -h), Vector3(-h,  h, -h), Vector3( h,  h, -h), Vector3( 0,  0, -1), false);
        appendQuad(Vector3( h, -h,  h), Vector3( h, -h, -h), Vector3( h,  h, -h), Vector3( h,  h,  h), Vector3( 1,  0,  0), false);
        appendQuad(Vector3(-h, -h, -h), Vector3(-h, -h,  h), Vector3(-h,  h,  h), Vector3(-h,  h, -h), Vector3(-1,  0,  0), false);
        appendQuad(Vector3(-h,  h,  h), Vector3( h,  h,  h), Vector3( h,  h, -h), Vector3(-h,  h, -h), Vector3( 0,  1,  0), false);
        appendQuad(Vector3(-h, -h, -h), Vector3( h, -h, -h), Vector3( h, -h,  h), Vector3(-h, -h,  h), Vector3( 0, -1,  0), false);
    }
    else
    {
        // kUnitQuad: 左手系朝 -Z 观察时，+X 在屏幕左、-X 在屏幕右；
        // 故左上(+h,+h)->(0,0), 右上(-h,+h)->(1,0), 右下(-h,-h)->(1,1), 左下(+h,-h)->(0,1)，与 RT/blit 方向 1:1 对齐
        appendQuad(Vector3( h,  h, 0.0f), Vector3(-h,  h, 0.0f), Vector3(-h, -h, 0.0f), Vector3( h, -h, 0.0f), Vector3(0, 0, 1), true);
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

    const String meshName = "MSAAResolveMesh_" + tag + "_" + std::to_string(mCreatedMeshes.size());
    MeshPtr mesh = T3D_MESH_MGR.createMesh(meshName, std::move(attrs), std::move(vbs),
        std::move(strides), std::move(offsets), std::move(subs));
    mCreatedMeshes.push_back(mesh);
    mMeshCache[key] = mesh;
    return mesh;
}

//------------------------------------------------------------------------------

MaterialPtr MSAAResolveApp::createSurfaceMaterial(const String &name, const ColorRGBA &albedo,
    Real patternMode, Real emissiveBoost, bool enableMS)
{
    ShaderPtr shader = enableMS ? mSurfaceShaderMS : mSurfaceShader1x;
    MaterialPtr mat = (shader != nullptr)
        ? T3D_MATERIAL_MGR.createMaterial(name, shader.get())
        : MaterialPtr();
    if (mat != nullptr)
    {
        mat->setVector("gBaseColor", Vector4(albedo.red(), albedo.green(), albedo.blue(), patternMode));
        mat->setVector("gSurfaceCfg", Vector4(0.45f, 0.25f, emissiveBoost, 0.0f));
        Vector3 ldir(0.48f, 0.68f, 0.55f);
        ldir.normalize();
        mat->setVector("gLightDir", Vector4(ldir.x(), ldir.y(), ldir.z(), 0.0f));
    }
    mCreatedMaterials.push_back(mat);
    return mat;
}

MaterialPtr MSAAResolveApp::createMonitorMaterial(const String &name,
    const RenderTexturePtr &feedRT, const ColorRGB &accentColor)
{
    MaterialPtr mat = (mMonitorShader != nullptr)
        ? T3D_MATERIAL_MGR.createMaterial(name, mMonitorShader.get())
        : MaterialPtr();
    if (mat != nullptr && feedRT != nullptr)
    {
        mat->setTexture("gFeedTex", feedRT->getUUID());
        mat->setVector("gMonitorParams", Vector4(0.0f, 0.0f, 0.0f, 0.0f));
        mat->setVector("gAccentColor", Vector4(accentColor.red(), accentColor.green(), accentColor.blue(), 1.0f));
    }
    mCreatedMaterials.push_back(mat);
    return mat;
}

MaterialPtr MSAAResolveApp::createDirectCopyMaterial(const String &name, const RenderTexturePtr &srcRT)
{
    MaterialPtr mat = (mDirectCopyShader != nullptr)
        ? T3D_MATERIAL_MGR.createMaterial(name, mDirectCopyShader.get())
        : MaterialPtr();
    if (mat != nullptr && srcRT != nullptr)
    {
        mat->setTexture("gSourceTex", srcRT->getUUID());
        mat->setVector("gCopyParams", Vector4(0.0f, 0.0f, 0.0f, 0.0f));
    }
    mCreatedMaterials.push_back(mat);
    return mat;
}

Transform3DPtr MSAAResolveApp::spawnMeshObject(Transform3D *parent, const String &name, ShapeKind shape,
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
    if (shape == ShapeKind::kUnitQuad)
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

RenderTexturePtr MSAAResolveApp::createColorRT(const String &name, uint32_t w, uint32_t h,
    uint32_t sampleCount, uint32_t cpuAccess)
{
    RenderTexturePtr rt = T3D_TEXTURE_MGR.createRenderTexture(
        name, w, h, PixelFormat::E_PF_R8G8B8A8, 1, sampleCount, 0, true, cpuAccess);
    configureLinearClampNoMip(rt.get());
    return rt;
}

RenderTexturePtr MSAAResolveApp::createDepthRT(const String &name, uint32_t w, uint32_t h, uint32_t sampleCount)
{
    return T3D_TEXTURE_MGR.createRenderTexture(
        name, w, h, PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, sampleCount, 0, false);
}

//------------------------------------------------------------------------------

void MSAAResolveApp::createOffscreenResources()
{
    const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();
    const bool supportsMSAA = caps.supportsFormat(PixelFormat::E_PF_R8G8B8A8, kFormatSupportMultisample);
    mActiveSampleCount = supportsMSAA ? 4u : 1u;

    T3D_LOG_INFO(LOG_TAG_APP,
        "MSAAResolveApp : renderer=[%s], supportsMSAA(RGBA8)=%d, activeSampleCount=%u",
        T3D_AGENT.getActiveRHIRenderer() != nullptr ? T3D_AGENT.getActiveRHIRenderer()->getName().c_str() : "none",
        supportsMSAA ? 1 : 0, mActiveSampleCount);

    // 1. 左屏：4x MSAA 纯材质直采源（永不经过任何 blit，且开启 kCPURead 供抗锯齿对比）
    mStudioMSAA4xRT = createColorRT("Studio_MSAA4x_DirectSrc", kMainFeedW, kMainFeedH, mActiveSampleCount, kCPURead);
    mStudioMSAA4xDepthRT = createDepthRT("Studio_MSAA4x_DirectDepth", kMainFeedW, kMainFeedH, mActiveSampleCount);
    mStudioMSAA4xTarget = RenderTarget::create(mStudioMSAA4xRT, mStudioMSAA4xDepthRT);

    // 2. 中屏：同机位 4x MSAA 显式 T3D_GRAPHICS.blit 对照
    mStudioMSAA4xBlitSrcRT = createColorRT("Studio_MSAA4x_BlitSrc", kMainFeedW, kMainFeedH, mActiveSampleCount, kCPUNone);
    mStudioMSAA4xBlitDepthRT = createDepthRT("Studio_MSAA4x_BlitDepth", kMainFeedW, kMainFeedH, mActiveSampleCount);
    mStudioMSAA4xBlitTarget = RenderTarget::create(mStudioMSAA4xBlitSrcRT, mStudioMSAA4xBlitDepthRT);
    mExplicitBlitRT = createColorRT("Studio_ExplicitBlitOut", kMainFeedW, kMainFeedH, 1u, kCPURead);

    // 3. 右屏：同机位 1x 单采样对照
    mStudioSingle1xRT = createColorRT("Studio_Single1x", kMainFeedW, kMainFeedH, 1u, kCPURead);
    mStudioSingle1xDepthRT = createDepthRT("Studio_Single1x_Depth", kMainFeedW, kMainFeedH, 1u);
    mStudioSingle1xTarget = RenderTarget::create(mStudioSingle1xRT, mStudioSingle1xDepthRT);

    // 4. 下排双联小屏：同帧共享 4x MSAA RT 执行「写 1 -> 读 1 -> 再写 2 -> 再读 2」
    mSharedDynamic4xRT = createColorRT("Shared_Dynamic_MSAA4x", kDynFeedW, kDynFeedH, mActiveSampleCount, kCPUNone);
    mSharedDynamic4xDepthRT = createDepthRT("Shared_Dynamic_MSAA4x_Depth", kDynFeedW, kDynFeedH, mActiveSampleCount);
    mSharedDynamic4xTarget = RenderTarget::create(mSharedDynamic4xRT, mSharedDynamic4xDepthRT);

    mPreviewPass1RT = createColorRT("Preview_Pass1_Out", kDynFeedW, kDynFeedH, 1u, kCPURead);
    mPreviewPass1Target = RenderTarget::create(mPreviewPass1RT);
    mPreviewPass2RT = createColorRT("Preview_Pass2_Out", kDynFeedW, kDynFeedH, 1u, kCPURead);
    mPreviewPass2Target = RenderTarget::create(mPreviewPass2RT);

    // 5. 验证 RT：纯材质直采 mStudioMSAA4xRT 的输出（与 mExplicitBlitRT 逐像素比对）
    mVerifyDirectOutRT = createColorRT("Verify_DirectSampleOut", kMainFeedW, kMainFeedH, 1u, kCPURead);
    mVerifyDirectOutTarget = RenderTarget::create(mVerifyDirectOutRT);

    // 6. 验证 RT：帧间交替颜色直采（帧 3 写橙红 -> 读 A；帧 4 写翡翠绿 -> 读 B，验证零 1 帧滞后）
    mVerifyAlt4xRT = createColorRT("Verify_Alt_MSAA4x", kVerifyW, kVerifyH, mActiveSampleCount, kCPUNone);
    mVerifyAlt4xTarget = RenderTarget::create(mVerifyAlt4xRT);
    mVerifyAltOutART = createColorRT("Verify_Alt_OutA", kVerifyW, kVerifyH, 1u, kCPURead);
    mVerifyAltOutATarget = RenderTarget::create(mVerifyAltOutART);
    mVerifyAltOutBRT = createColorRT("Verify_Alt_OutB", kVerifyW, kVerifyH, 1u, kCPURead);
    mVerifyAltOutBTarget = RenderTarget::create(mVerifyAltOutBRT);

    // 7. 验证 RT：4x MSAA RT 动态 Resize(48, 32) 后直采
    mVerifyResize4xRT = createColorRT("Verify_Resize_MSAA4x", kVerifyW, kVerifyH, mActiveSampleCount, kCPUNone);
    mVerifyResize4xTarget = RenderTarget::create(mVerifyResize4xRT);
    mVerifyResizeOutRT = createColorRT("Verify_Resize_Out", 48u, 32u, 1u, kCPURead);
    mVerifyResizeOutTarget = RenderTarget::create(mVerifyResizeOutRT);
}

//------------------------------------------------------------------------------

void MSAAResolveApp::buildVirtualStudios(Transform3D *root)
{
    // ---- 演播厅 A（z = -40m）：高对比度斜切星轨雕塑 + 斜条纹标定背景，极致凸显 4x MSAA vs 1x 抗锯齿差异 ----
    MaterialPtr brightWhite = createSurfaceMaterial("Studio_White", ColorRGBA(0.96f, 0.97f, 0.99f, 1.0f), 0.0f, 0.35f, true);
    MaterialPtr brightGold  = createSurfaceMaterial("Studio_Gold",  ColorRGBA(0.98f, 0.76f, 0.16f, 1.0f), 0.0f, 0.25f, true);
    MaterialPtr neonCyan    = createSurfaceMaterial("Studio_Cyan",  ColorRGBA(0.14f, 0.90f, 0.96f, 1.0f), 3.0f, 1.00f, true);
    MaterialPtr neonCoral   = createSurfaceMaterial("Studio_Coral", ColorRGBA(0.98f, 0.32f, 0.20f, 1.0f), 3.0f, 1.00f, true);
    MaterialPtr stripeBoard = createSurfaceMaterial("Studio_Stripe",ColorRGBA(0.94f, 0.95f, 0.98f, 1.0f), 2.0f, 0.12f, true);
    MaterialPtr darkStage   = createSurfaceMaterial("Studio_Stage", ColorRGBA(0.06f, 0.08f, 0.12f, 1.0f), 0.0f, 0.00f, true);

    const Vector3 studioCenter(0.0f, 2.0f, -40.0f);

    // 深色背景墙 + 两块高反差斜条纹标定板（形成清晰的高频斜边对比）
    spawnMeshObject(root, "Studio_Backdrop", ShapeKind::kUnitBox, darkStage,
        studioCenter + Vector3(0.0f, 0.0f, -6.5f), Vector3(18.0f, 12.0f, 0.5f),
        Vector3::ZERO, kStudioMainLayerMask);
    spawnMeshObject(root, "Studio_StripeBoardL", ShapeKind::kUnitQuad, stripeBoard,
        studioCenter + Vector3(-4.2f, 0.6f, -5.8f), Vector3(3.8f, 3.8f, 1.0f),
        Vector3(0.0f, 14.0f, 18.0f), kStudioMainLayerMask);
    spawnMeshObject(root, "Studio_StripeBoardR", ShapeKind::kUnitQuad, stripeBoard,
        studioCenter + Vector3(4.2f, -0.4f, -5.8f), Vector3(3.8f, 3.8f, 1.0f),
        Vector3(0.0f, -14.0f, -22.0f), kStudioMainLayerMask);

    // 旋转节点 A：锐利交错白色与金色细长斜杆（1x 下锯齿极明显，4x 下平滑）
    GameObjectPtr rotorAGo = GameObject::create("Studio_RotorA");
    rotorAGo->setCameraMask(kStudioMainLayerMask);
    Transform3DPtr rotorAXf = rotorAGo->addComponent<Transform3D>();
    rotorAXf->setPosition(studioCenter);
    root->addChild(rotorAXf);

    for (int i = 0; i < 6; ++i)
    {
        const Real angle = static_cast<Real>(i) * 30.0f + 15.0f;
        spawnMeshObject(rotorAXf.get(), "Studio_FinA_" + std::to_string(i), ShapeKind::kUnitBox,
            (i % 2 == 0) ? brightWhite : brightGold,
            Vector3(0.0f, 0.0f, 0.0f), Vector3(6.6f, 0.14f, 0.14f),
            Vector3(24.0f, angle, angle * 0.7f), kStudioMainLayerMask);
    }
    // 发光外框棱杆
    spawnMeshObject(rotorAXf.get(), "Studio_FrameTop", ShapeKind::kUnitBox, neonCyan,
        Vector3(0.0f, 2.1f, 0.0f), Vector3(4.5f, 0.12f, 0.12f), Vector3(0.0f, 0.0f, 12.0f), kStudioMainLayerMask);
    spawnMeshObject(rotorAXf.get(), "Studio_FrameBot", ShapeKind::kUnitBox, neonCyan,
        Vector3(0.0f, -2.1f, 0.0f), Vector3(4.5f, 0.12f, 0.12f), Vector3(0.0f, 0.0f, 12.0f), kStudioMainLayerMask);

    // 旋转节点 B：反向旋转的珊瑚红细针阵列
    GameObjectPtr rotorBGo = GameObject::create("Studio_RotorB");
    rotorBGo->setCameraMask(kStudioMainLayerMask);
    Transform3DPtr rotorBXf = rotorBGo->addComponent<Transform3D>();
    rotorBXf->setPosition(studioCenter);
    root->addChild(rotorBXf);

    for (int i = 0; i < 4; ++i)
    {
        const Real angle = static_cast<Real>(i) * 45.0f + 22.5f;
        spawnMeshObject(rotorBXf.get(), "Studio_NeedleB_" + std::to_string(i), ShapeKind::kUnitBox,
            neonCoral,
            Vector3(0.0f, 0.0f, 0.0f), Vector3(5.6f, 0.09f, 0.09f),
            Vector3(angle, 35.0f, -angle), kStudioMainLayerMask);
    }

    // ---- 演播厅 B（z = -80m）：同帧再写 2 专用暖橙特写雕塑（与写 1 冷蓝广角形成强烈色温与构图反差） ----
    MaterialPtr warmOrange  = createSurfaceMaterial("Pass2_Orange", ColorRGBA(1.00f, 0.56f, 0.12f, 1.0f), 3.0f, 1.05f, true);
    MaterialPtr warmAmber   = createSurfaceMaterial("Pass2_Amber",  ColorRGBA(1.00f, 0.84f, 0.24f, 1.0f), 0.0f, 0.35f, true);
    MaterialPtr warmCrimson = createSurfaceMaterial("Pass2_Crimson",ColorRGBA(0.95f, 0.22f, 0.18f, 1.0f), 3.0f, 1.00f, true);

    const Vector3 pass2Center(0.0f, 2.0f, -80.0f);
    GameObjectPtr pass2Go = GameObject::create("Pass2_Rotor");
    pass2Go->setCameraMask(kStudioPass2LayerMask);
    Transform3DPtr pass2Xf = pass2Go->addComponent<Transform3D>();
    pass2Xf->setPosition(pass2Center);
    root->addChild(pass2Xf);

    spawnMeshObject(pass2Xf.get(), "Pass2_Core", ShapeKind::kUnitBox, warmAmber,
        Vector3::ZERO, Vector3(1.5f, 1.5f, 1.5f), Vector3(32.0f, 45.0f, 18.0f), kStudioPass2LayerMask);
    for (int i = 0; i < 4; ++i)
    {
        const Real a = static_cast<Real>(i) * 45.0f;
        spawnMeshObject(pass2Xf.get(), "Pass2_Ring_" + std::to_string(i), ShapeKind::kUnitBox,
            (i % 2 == 0) ? warmOrange : warmCrimson,
            Vector3::ZERO, Vector3(4.8f, 0.20f, 0.20f), Vector3(a, 28.0f, a + 20.0f), kStudioPass2LayerMask);
    }

    if (mStudioBehaviour != nullptr)
    {
        mStudioBehaviour->setStudioRotorA(rotorAXf.get());
        mStudioBehaviour->setStudioRotorB(rotorBXf.get());
        mStudioBehaviour->setPass2Rotor(pass2Xf.get());
    }
}

//------------------------------------------------------------------------------

void MSAAResolveApp::buildControlRoom(Transform3D *root)
{
    MaterialPtr floorMat   = createSurfaceMaterial("Room_Floor",   ColorRGBA(0.11f, 0.14f, 0.19f, 1.0f), 1.0f, 0.0f, false);
    MaterialPtr wallMat    = createSurfaceMaterial("Room_Wall",    ColorRGBA(0.08f, 0.10f, 0.14f, 1.0f), 0.0f, 0.0f, false);
    MaterialPtr trussMat   = createSurfaceMaterial("Room_Truss",   ColorRGBA(0.22f, 0.26f, 0.32f, 1.0f), 0.0f, 0.0f, false);
    MaterialPtr deskMat    = createSurfaceMaterial("Room_Desk",    ColorRGBA(0.16f, 0.19f, 0.24f, 1.0f), 0.0f, 0.0f, false);
    MaterialPtr trimCyan   = createSurfaceMaterial("Room_TrimCyan",ColorRGBA(0.15f, 0.78f, 0.92f, 1.0f), 3.0f, 0.9f, false);
    MaterialPtr trimAmber  = createSurfaceMaterial("Room_TrimAmb", ColorRGBA(0.95f, 0.62f, 0.16f, 1.0f), 3.0f, 0.9f, false);

    // 导播室地板与后墙
    spawnMeshObject(root, "Room_Floor", ShapeKind::kUnitBox, floorMat,
        Vector3(0.0f, -0.5f, -6.0f), Vector3(36.0f, 1.0f, 28.0f), Vector3::ZERO, kControlRoomLayerMask);
    spawnMeshObject(root, "Room_BackWall", ShapeKind::kUnitBox, wallMat,
        Vector3(0.0f, 6.0f, -15.5f), Vector3(36.0f, 14.0f, 0.8f), Vector3::ZERO, kControlRoomLayerMask);

    // 高架金属龙门架（支撑上排三联大屏）
    spawnMeshObject(root, "Gantry_PillarL", ShapeKind::kUnitBox, trussMat,
        Vector3(-8.8f, 4.6f, -11.5f), Vector3(0.55f, 9.2f, 0.55f), Vector3::ZERO, kControlRoomLayerMask);
    spawnMeshObject(root, "Gantry_PillarR", ShapeKind::kUnitBox, trussMat,
        Vector3( 8.8f, 4.6f, -11.5f), Vector3(0.55f, 9.2f, 0.55f), Vector3::ZERO, kControlRoomLayerMask);
    spawnMeshObject(root, "Gantry_TopBeam", ShapeKind::kUnitBox, trussMat,
        Vector3(0.0f, 9.1f, -11.5f), Vector3(18.4f, 0.45f, 0.55f), Vector3::ZERO, kControlRoomLayerMask);
    spawnMeshObject(root, "Gantry_MidBeam", ShapeKind::kUnitBox, trussMat,
        Vector3(0.0f, 4.9f, -11.5f), Vector3(18.0f, 0.30f, 0.40f), Vector3::ZERO, kControlRoomLayerMask);

    // 导播控制台（承载下排同帧双写双读双联小屏）
    // 注意：Tiny3D 为左手坐标系，主相机从 +Z 看向 -Z 时，屏幕左侧为 +X，右侧为 -X
    spawnMeshObject(root, "Desk_Body", ShapeKind::kUnitBox, deskMat,
        Vector3(0.0f, 0.9f, -7.8f), Vector3(11.6f, 1.8f, 2.6f), Vector3::ZERO, kControlRoomLayerMask);
    spawnMeshObject(root, "Desk_TrimL", ShapeKind::kUnitBox, trimCyan,
        Vector3( 3.0f, 1.84f, -6.55f), Vector3(4.2f, 0.08f, 0.12f), Vector3::ZERO, kControlRoomLayerMask);
    spawnMeshObject(root, "Desk_TrimR", ShapeKind::kUnitBox, trimAmber,
        Vector3(-3.0f, 1.84f, -6.55f), Vector3(4.2f, 0.08f, 0.12f), Vector3::ZERO, kControlRoomLayerMask);

    // ---- 上排三联大屏（画面从左到右：左=+X 翡翠绿4x直采 | 中=0 天蓝4x显式Blit | 右=-X 橙红1x单采样） ----
    // 1. 左大屏（翡翠绿顶条）：4x MSAA 材质直采（零 blit！）
    MaterialPtr leftMat = createMonitorMaterial("Mon_4xDirect", mStudioMSAA4xRT, ColorRGB(0.14f, 0.88f, 0.48f));
    // 2. 中大屏（天蓝顶条）：4x MSAA 显式 T3D_GRAPHICS.blit 对照
    MaterialPtr midMat  = createMonitorMaterial("Mon_4xBlit",   mExplicitBlitRT, ColorRGB(0.20f, 0.66f, 0.98f));
    // 3. 右大屏（橙红顶条）：1x 单采样锯齿对照
    MaterialPtr rightMat= createMonitorMaterial("Mon_1xSingle", mStudioSingle1xRT, ColorRGB(0.96f, 0.34f, 0.18f));

    spawnMeshObject(root, "Screen_TopLeft_4xDirect", ShapeKind::kUnitQuad, leftMat,
        Vector3( 5.6f, 7.0f, -11.1f), Vector3(5.2f, 3.3f, 1.0f), Vector3(0.0f, -6.0f, 0.0f), kControlRoomLayerMask);
    spawnMeshObject(root, "Screen_TopMid_4xBlit", ShapeKind::kUnitQuad, midMat,
        Vector3( 0.0f, 7.0f, -11.2f), Vector3(5.2f, 3.3f, 1.0f), Vector3(0.0f,  0.0f, 0.0f), kControlRoomLayerMask);
    spawnMeshObject(root, "Screen_TopRight_1xSingle", ShapeKind::kUnitQuad, rightMat,
        Vector3(-5.6f, 7.0f, -11.1f), Vector3(5.2f, 3.3f, 1.0f), Vector3(0.0f,  6.0f, 0.0f), kControlRoomLayerMask);

    // ---- 下排双联小屏：同帧同一张 4x MSAA RT 的「写 1 -> 读 1 -> 再写 2 -> 再读 2」 ----
    MaterialPtr pass1Mat = createMonitorMaterial("Mon_SameFramePass1", mPreviewPass1RT, ColorRGB(0.16f, 0.85f, 0.95f));
    MaterialPtr pass2Mat = createMonitorMaterial("Mon_SameFramePass2", mPreviewPass2RT, ColorRGB(0.98f, 0.64f, 0.14f));

    spawnMeshObject(root, "Screen_BotLeft_Pass1", ShapeKind::kUnitQuad, pass1Mat,
        Vector3( 2.65f, 3.15f, -7.8f), Vector3(4.3f, 2.55f, 1.0f), Vector3(-10.0f, -4.0f, 0.0f), kControlRoomLayerMask);
    spawnMeshObject(root, "Screen_BotRight_Pass2", ShapeKind::kUnitQuad, pass2Mat,
        Vector3(-2.65f, 3.15f, -7.8f), Vector3(4.3f, 2.55f, 1.0f), Vector3(-10.0f,  4.0f, 0.0f), kControlRoomLayerMask);
}

//------------------------------------------------------------------------------

void MSAAResolveApp::buildFullscreenProxyPlanes(Transform3D *root)
{
    // 全屏直采平面：每个使用独立 layerMask，配合正交相机（width=1, height=1）精准 1:1 采样整张源 RT
    auto addCopyPlane = [&](const String &name, const RenderTexturePtr &srcRT, uint32_t layerMask)
    {
        MaterialPtr copyMat = createDirectCopyMaterial("Mat_" + name, srcRT);
        spawnMeshObject(root, name, ShapeKind::kUnitQuad, copyMat,
            Vector3(0.0f, 0.0f, -2.0f), Vector3(1.0f, 1.0f, 1.0f), Vector3::ZERO, layerMask);
    };

    addCopyPlane("Proxy_Pass1Read",  mSharedDynamic4xRT, kDirectCopyPass1Mask);
    addCopyPlane("Proxy_Pass2Read",  mSharedDynamic4xRT, kDirectCopyPass2Mask);
    addCopyPlane("Proxy_DirectOut",  mStudioMSAA4xRT,    kVerifyDirectOutMask);
    addCopyPlane("Proxy_AltCopy",    mVerifyAlt4xRT,     kVerifyAltCopyMask);
    addCopyPlane("Proxy_ResizeCopy", mVerifyResize4xRT,  kVerifyResizeCopyMask);
}

//------------------------------------------------------------------------------

void MSAAResolveApp::setupCameras(Transform3D *root)
{
    const Real mainFeedAspect = static_cast<Real>(kMainFeedW) / static_cast<Real>(kMainFeedH);
    const Real dynFeedAspect  = static_cast<Real>(kDynFeedW) / static_cast<Real>(kDynFeedH);

    auto makeStudioCam = [&](const String &name, int32_t order, const RenderTargetPtr &rt,
        const Vector3 &eye, const Vector3 &target, Real aspect, Real fovDeg,
        uint32_t cullingMask, const ColorRGBA &clearColor) -> CameraPtr
    {
        GameObjectPtr go = GameObject::create(name);
        go->setCameraMask(0u);
        Transform3DPtr xf = go->addComponent<Transform3D>();
        root->addChild(xf);

        CameraPtr cam = go->addComponent<Camera>();
        cam->setOrder(order);
        cam->setProjectionType(Camera::Projection::kPerspective);
        cam->setFovY(degToRad(fovDeg));
        cam->setAspectRatio(aspect);
        cam->setNearPlaneDistance(0.2f);
        cam->setFarPlaneDistance(120.0f);
        cam->setCullingMask(cullingMask);
        cam->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
        cam->setClearFlags(Camera::ClearFlags::kSolidColor);
        cam->setClearColor(clearColor);
        cam->setRenderTarget(rt);
        cam->lookAt(eye, target, Vector3::UP);
        go->addComponent<FrustumBound>();
        return cam;
    };

    auto makeOrthoCopyCam = [&](const String &name, int32_t order, const RenderTargetPtr &rt,
        uint32_t cullingMask, bool enabled = true) -> CameraPtr
    {
        GameObjectPtr go = GameObject::create(name);
        go->setCameraMask(0u);
        Transform3DPtr xf = go->addComponent<Transform3D>();
        root->addChild(xf);

        CameraPtr cam = go->addComponent<Camera>();
        cam->setOrder(order);
        cam->setProjectionType(Camera::Projection::kOrthographic);
        cam->setOrthographicSize(Real(0.5f));
        cam->setAspectRatio(Real(1.0f));
        cam->setNearPlaneDistance(0.1f);
        cam->setFarPlaneDistance(10.0f);
        cam->setCullingMask(cullingMask);
        cam->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
        cam->setClearFlags(Camera::ClearFlags::kSolidColor);
        cam->setClearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
        cam->setRenderTarget(rt);
        cam->lookAt(Vector3(0.0f, 0.0f, 0.0f), Vector3(0.0f, 0.0f, -2.0f), Vector3::UP);
        cam->setEnabled(enabled);
        go->addComponent<FrustumBound>();
        return cam;
    };

    const Vector3 studioEye(0.0f, 2.3f, -31.8f);
    const Vector3 studioTarget(0.0f, 2.0f, -40.0f);
    const ColorRGBA studioBg(0.05f, 0.07f, 0.11f, 1.0f);

    // Order 10: 演播厅 4x MSAA 纯直采源相机（永不 blit）
    makeStudioCam("Cam_Studio_4xDirect", 10, mStudioMSAA4xTarget,
        studioEye, studioTarget, mainFeedAspect, 46.0f, kStudioMainLayerMask, studioBg);

    // Order 11: 验证用纯材质直采相机（直接采样 mStudioMSAA4xRT -> mVerifyDirectOutRT，零 blit）
    {
        CameraPtr cam = makeOrthoCopyCam("Cam_Verify_DirectOut", 11, mVerifyDirectOutTarget, kVerifyDirectOutMask, true);
        mVerifyDirectOutCam = cam.get();
    }

    // Order 12: 演播厅 4x MSAA 显式 Blit 对照源相机 + onPostRender 显式 T3D_GRAPHICS.blit
    {
        CameraPtr cam = makeStudioCam("Cam_Studio_4xBlitSrc", 12, mStudioMSAA4xBlitTarget,
            studioEye, studioTarget, mainFeedAspect, 46.0f, kStudioMainLayerMask, studioBg);
        auto cb = cam->getGameObject()->addComponent<MSAAResolveStageCallbackBehaviour>();
        cb->setPostRenderCallback([this]()
        {
            if (mStudioMSAA4xBlitSrcRT != nullptr && mExplicitBlitRT != nullptr)
            {
                T3D_GRAPHICS.blit(mStudioMSAA4xBlitSrcRT.get(), mExplicitBlitRT.get());
            }
        });
    }

    // Order 13: 演播厅 1x 单采样对照相机
    makeStudioCam("Cam_Studio_1xSingle", 13, mStudioSingle1xTarget,
        studioEye, studioTarget, mainFeedAspect, 46.0f, kStudioMainLayerMask, studioBg);

    // ---- 同帧共享 mSharedDynamic4xRT：「写 1 -> 读 1 -> 再写 2 -> 再读 2」 ----
    // Order 14: 写 1（冷蓝广角）
    makeStudioCam("Cam_SameFrame_Write1", 14, mSharedDynamic4xTarget,
        Vector3(-2.6f, 3.0f, -29.5f), studioTarget, dynFeedAspect, 54.0f,
        kStudioMainLayerMask, ColorRGBA(0.06f, 0.20f, 0.44f, 1.0f));

    // Order 15: 读 1（纯材质直采 mSharedDynamic4xRT -> mPreviewPass1RT，零 blit）
    makeOrthoCopyCam("Cam_SameFrame_Read1", 15, mPreviewPass1Target, kDirectCopyPass1Mask, true);

    // Order 16: 再写 2（覆写同一张 mSharedDynamic4xRT，暖橙特写）
    makeStudioCam("Cam_SameFrame_Write2", 16, mSharedDynamic4xTarget,
        Vector3(0.0f, 2.2f, -73.8f), Vector3(0.0f, 2.0f, -80.0f), dynFeedAspect, 44.0f,
        kStudioPass2LayerMask, ColorRGBA(0.38f, 0.14f, 0.05f, 1.0f));

    // Order 17: 再读 2（纯材质直采 mSharedDynamic4xRT -> mPreviewPass2RT，零 blit）
    makeOrthoCopyCam("Cam_SameFrame_Read2", 17, mPreviewPass2Target, kDirectCopyPass2Mask, true);

    // ---- 验证用相机：帧间交替颜色直采（默认关闭，由帧 3/4 状态机驱动） ----
    {
        CameraPtr wCam = makeOrthoCopyCam("Cam_Verify_AltWrite", 20, mVerifyAlt4xTarget, 0u, false);
        wCam->setClearColor(ColorRGBA(0.88f, 0.24f, 0.14f, 1.0f)); // 帧 3：橙红
        mVerifyAltWriteCam = wCam.get();

        CameraPtr rCam = makeOrthoCopyCam("Cam_Verify_AltRead", 21, mVerifyAltOutATarget, kVerifyAltCopyMask, false);
        mVerifyAltReadCam = rCam.get();
    }

    // ---- 验证用相机：Resize(48, 32) 后直采（默认关闭，由帧 5 状态机驱动） ----
    {
        CameraPtr wCam = makeOrthoCopyCam("Cam_Verify_ResizeWrite", 22, mVerifyResize4xTarget, 0u, false);
        wCam->setClearColor(ColorRGBA(0.24f, 0.56f, 0.94f, 1.0f)); // 天蓝
        mVerifyResizeWriteCam = wCam.get();

        CameraPtr rCam = makeOrthoCopyCam("Cam_Verify_ResizeRead", 23, mVerifyResizeOutTarget, kVerifyResizeCopyMask, false);
        mVerifyResizeReadCam = rCam.get();
    }

    // ---- Order 30: 主相机（观察导播室三联大屏 + 双联小屏） ----
    {
        RenderWindowPtr rw = T3D_AGENT.getDefaultRenderWindow();
        RenderTargetPtr winRT = RenderTarget::create(rw);
        const Real mainAspect = (rw != nullptr && rw->getDescriptor().Height > 0)
            ? (static_cast<Real>(rw->getDescriptor().Width) / static_cast<Real>(rw->getDescriptor().Height))
            : Real(16.0f / 9.0f);

        GameObjectPtr camGo = GameObject::create("MainCamera");
        camGo->setCameraMask(0u);
        Transform3DPtr camXf = camGo->addComponent<Transform3D>();
        root->addChild(camXf);

        CameraPtr cam = camGo->addComponent<Camera>();
        cam->setOrder(30);
        cam->setProjectionType(Camera::Projection::kPerspective);
        cam->setFovY(degToRad(50.0f));
        cam->setAspectRatio(mainAspect);
        cam->setNearPlaneDistance(0.1f);
        cam->setFarPlaneDistance(120.0f);
        cam->setCullingMask(kControlRoomLayerMask);
        cam->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
        cam->setClearFlags(Camera::ClearFlags::kSolidColor);
        cam->setClearColor(ColorRGBA(0.04f, 0.06f, 0.09f, 1.0f));
        cam->setRenderTarget(winRT);
        camGo->addComponent<FrustumBound>();
        mMainCamera = cam.get();

        if (mStudioBehaviour != nullptr)
        {
            mStudioBehaviour->setMainCamera(mMainCamera);
            mStudioBehaviour->setPathDuration(24.0f);
            // 首帧正面全景：完整收进上排高架三联大屏 + 下排导播台双联小屏
            mStudioBehaviour->addWaypoint(Vector3( 0.0f, 5.2f, 10.0f), Vector3( 0.0f, 5.1f, -10.5f));
            // 推近左/中大屏：细看 4x 直采与 4x 显式 Blit 一致性
            mStudioBehaviour->addWaypoint(Vector3( 2.8f, 6.9f, -1.8f), Vector3( 2.8f, 7.0f, -11.1f));
            // 平移推近中/右大屏：细看 4x MSAA 与 1x 单采样的锯齿对比
            mStudioBehaviour->addWaypoint(Vector3(-2.8f, 6.9f, -1.8f), Vector3(-2.8f, 7.0f, -11.1f));
            // 俯视导播台双联小屏：观察同帧写1读1(冷蓝) vs 再写2再读2(暖橙)
            mStudioBehaviour->addWaypoint(Vector3( 0.0f, 4.6f,  0.2f), Vector3( 0.0f, 3.1f,  -7.8f));
        }

        auto stageCb = camGo->addComponent<MSAAResolveStageCallbackBehaviour>();
        stageCb->setPostRenderCallback([this]()
        {
            // 验证状态机：
            // 帧 2 末：启用帧间交替写 A（橙红）+ 读 A（将在帧 3 执行）
            // 帧 3 末：调度第一批 map（Direct/Explicit/Pass1/Pass2/4x/1x/AltA）；
            //          切换交替写颜色为翡翠绿 + 读目标到 OutB（将在帧 4 执行）；
            //          对 mVerifyResize4xRT 执行 resize(48, 32) 并启用 Resize 写/读相机（将在帧 4 执行）
            // 帧 4 末：关闭一次性验证相机，调度第二批 map（AltB / ResizeOut）
            // 帧 6 末：全部 unmap 并输出 6 项自检汇总
            if (mVerifyStage == 0u && mFrameIndex >= 2u)
            {
                if (mVerifyAltWriteCam != nullptr)
                {
                    mVerifyAltWriteCam->setClearColor(ColorRGBA(0.88f, 0.24f, 0.14f, 1.0f));
                    mVerifyAltWriteCam->setEnabled(true);
                }
                if (mVerifyAltReadCam != nullptr)
                {
                    mVerifyAltReadCam->setRenderTarget(mVerifyAltOutATarget);
                    mVerifyAltReadCam->setEnabled(true);
                }
                mVerifyStage = 1u;
            }
            else if (mVerifyStage == 1u && mFrameIndex >= 3u)
            {
                scheduleVerifyReadbacksStage1();

                // 帧 4：交替写改为翡翠绿并输出到 OutB（验证无 1 帧滞后）
                if (mVerifyAltWriteCam != nullptr)
                {
                    mVerifyAltWriteCam->setClearColor(ColorRGBA(0.12f, 0.82f, 0.56f, 1.0f));
                    mVerifyAltWriteCam->setEnabled(true);
                }
                if (mVerifyAltReadCam != nullptr)
                {
                    mVerifyAltReadCam->setRenderTarget(mVerifyAltOutBTarget);
                    mVerifyAltReadCam->setEnabled(true);
                }

                // 帧 4：验证 4x MSAA RT 动态 resize(48, 32) 后直接采样
                if (mVerifyResize4xRT != nullptr)
                {
                    mResizeSucceeded = T3D_SUCCEEDED(mVerifyResize4xRT->resize(48u, 32u));
                    mVerifyResize4xTarget = RenderTarget::create(mVerifyResize4xRT);
                    if (mVerifyResizeWriteCam != nullptr)
                    {
                        mVerifyResizeWriteCam->setRenderTarget(mVerifyResize4xTarget);
                        mVerifyResizeWriteCam->setEnabled(mResizeSucceeded);
                    }
                    if (mVerifyResizeReadCam != nullptr)
                    {
                        mVerifyResizeReadCam->setEnabled(mResizeSucceeded);
                    }
                }
                mVerifyStage = 2u;
            }
            else if (mVerifyStage == 2u && mFrameIndex >= 4u)
            {
                if (mVerifyAltWriteCam != nullptr)    { mVerifyAltWriteCam->setEnabled(false); }
                if (mVerifyAltReadCam != nullptr)     { mVerifyAltReadCam->setEnabled(false); }
                if (mVerifyResizeWriteCam != nullptr) { mVerifyResizeWriteCam->setEnabled(false); }
                if (mVerifyResizeReadCam != nullptr)  { mVerifyResizeReadCam->setEnabled(false); }
                if (mVerifyDirectOutCam != nullptr)   { mVerifyDirectOutCam->setEnabled(false); }

                scheduleVerifyReadbacksStage2();
                mVerifyStage = 3u;
            }
            else if (mVerifyStage == 3u && mFrameIndex >= 6u)
            {
                mVerifyStage = 4u;
                runSelfChecks();
            }
        });
    }
}

//------------------------------------------------------------------------------

void MSAAResolveApp::scheduleVerifyReadbacksStage1()
{
    if (!T3D_AGENT.getRenderCapabilities().supportsReadback || mShaderDegraded)
    {
        return;
    }
    if (mVerifyDirectOutRT != nullptr) { mHVerifyDirect   = mVerifyDirectOutRT->map(ReadbackRegion{}); }
    if (mExplicitBlitRT != nullptr)    { mHVerifyExplicit = mExplicitBlitRT->map(ReadbackRegion{}); }
    if (mPreviewPass1RT != nullptr)    { mHVerifyPass1    = mPreviewPass1RT->map(ReadbackRegion{}); }
    if (mPreviewPass2RT != nullptr)    { mHVerifyPass2    = mPreviewPass2RT->map(ReadbackRegion{}); }
    if (mStudioMSAA4xRT != nullptr)    { mHVerifyStudio4x = mStudioMSAA4xRT->map(ReadbackRegion{}); }
    if (mStudioSingle1xRT != nullptr)  { mHVerifyStudio1x = mStudioSingle1xRT->map(ReadbackRegion{}); }
    if (mVerifyAltOutART != nullptr)   { mHVerifyAltA     = mVerifyAltOutART->map(ReadbackRegion{}); }
}

void MSAAResolveApp::scheduleVerifyReadbacksStage2()
{
    if (!T3D_AGENT.getRenderCapabilities().supportsReadback || mShaderDegraded)
    {
        return;
    }
    if (mVerifyAltOutBRT != nullptr)   { mHVerifyAltB   = mVerifyAltOutBRT->map(ReadbackRegion{}); }
    if (mVerifyResizeOutRT != nullptr && mResizeSucceeded)
    {
        mHVerifyResize = mVerifyResizeOutRT->map(ReadbackRegion{});
    }
}

//------------------------------------------------------------------------------

void MSAAResolveApp::runSelfChecks()
{
    VerifyStats stats;
    auto record = [&](const char *id, bool passed, const String &detail)
    {
        if (passed)
        {
            ++stats.pass;
            T3D_LOG_INFO(LOG_TAG_APP, "MSAAResolveApp : PASS [%s] %s", id, detail.c_str());
        }
        else
        {
            ++stats.fail;
            T3D_LOG_ERROR(LOG_TAG_APP, "MSAAResolveApp : FAIL [%s] %s", id, detail.c_str());
        }
    };
    auto recordSkip = [&](const char *id, const String &detail)
    {
        ++stats.skip;
        T3D_LOG_WARNING(LOG_TAG_APP, "MSAAResolveApp : SKIP [%s] %s", id, detail.c_str());
    };

    const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();

    // C01: 能力位检查
    {
        const bool supportsMSAA = caps.supportsFormat(PixelFormat::E_PF_R8G8B8A8, kFormatSupportMultisample);
        const bool ok = supportsMSAA && (mActiveSampleCount == 4u);
        char buf[160];
        snprintf(buf, sizeof(buf), "supportsMSAA(RGBA8)=%d activeSampleCount=%u", supportsMSAA ? 1 : 0, mActiveSampleCount);
        record("C01_Capabilities_MSAA4x", ok, buf);
    }

    if (!caps.supportsReadback || mShaderDegraded)
    {
        recordSkip("C02_DirectSample_Matches_ExplicitBlit", "readback or shader unavailable");
        recordSkip("C03_AlternatingFrame_NoOneFrameLag",    "readback or shader unavailable");
        recordSkip("C04_SameFrame_Write1Read1_Write2Read2", "readback or shader unavailable");
        recordSkip("C05_4xMSAA_vs_1x_AntialiasingDiff",     "readback or shader unavailable");
        recordSkip("C06_Resize_4xMSAA_And_DirectSample",    "readback or shader unavailable");
    }
    else
    {
        // C02: 4x MSAA 纯材质直采（零 blit）与显式 T3D_GRAPHICS.blit 逐像素对照
        {
            Buffer bufDirect, bufExplicit;
            const size_t needBytes = static_cast<size_t>(kMainFeedW) * kMainFeedH * 4u;
            const bool okD = mHVerifyDirect.isValid()
                && T3D_SUCCEEDED(mVerifyDirectOutRT->unmap(mHVerifyDirect, bufDirect))
                && bufDirect.Data != nullptr && bufDirect.DataSize >= needBytes;
            const bool okE = mHVerifyExplicit.isValid()
                && T3D_SUCCEEDED(mExplicitBlitRT->unmap(mHVerifyExplicit, bufExplicit))
                && bufExplicit.Data != nullptr && bufExplicit.DataSize >= needBytes;

            if (okD && okE)
            {
                const uint8_t *pD = static_cast<const uint8_t *>(bufDirect.Data);
                const uint8_t *pE = static_cast<const uint8_t *>(bufExplicit.Data);
                double sumAbsDiff = 0.0;
                uint64_t brightCount = 0;
                const uint32_t margin = 4u;
                uint64_t sampleCount = 0;
                for (uint32_t y = margin; y < kMainFeedH - margin; ++y)
                {
                    for (uint32_t x = margin; x < kMainFeedW - margin; ++x)
                    {
                        const size_t idx = (static_cast<size_t>(y) * kMainFeedW + x) * 4u;
                        const int dr = std::abs(static_cast<int>(pD[idx + 0]) - static_cast<int>(pE[idx + 0]));
                        const int dg = std::abs(static_cast<int>(pD[idx + 1]) - static_cast<int>(pE[idx + 1]));
                        const int db = std::abs(static_cast<int>(pD[idx + 2]) - static_cast<int>(pE[idx + 2]));
                        sumAbsDiff += static_cast<double>(dr + dg + db) / 3.0;
                        if (pD[idx + 0] > 80 || pD[idx + 1] > 80 || pD[idx + 2] > 80)
                        {
                            ++brightCount;
                        }
                        ++sampleCount;
                    }
                }
                const double meanDiff = (sampleCount > 0) ? (sumAbsDiff / static_cast<double>(sampleCount)) : 255.0;
                const bool ok = (brightCount > 1000u) && (meanDiff <= 2.5);
                char buf[192];
                snprintf(buf, sizeof(buf), "meanAbsDiff=%.3f brightPixels=%llu", meanDiff, static_cast<unsigned long long>(brightCount));
                record("C02_DirectSample_Matches_ExplicitBlit", ok, buf);
            }
            else
            {
                record("C02_DirectSample_Matches_ExplicitBlit", false, "unmap failed");
            }
            bufDirect.release();
            bufExplicit.release();
        }

        // C03: 帧间交替写不同颜色到同一张 4x MSAA RT 并直接材质采样（验证无 1 帧滞后脏读）
        {
            Buffer bufA, bufB;
            const size_t needBytes = static_cast<size_t>(kVerifyW) * kVerifyH * 4u;
            const bool okA = mHVerifyAltA.isValid()
                && T3D_SUCCEEDED(mVerifyAltOutART->unmap(mHVerifyAltA, bufA))
                && bufA.Data != nullptr && bufA.DataSize >= needBytes;
            const bool okB = mHVerifyAltB.isValid()
                && T3D_SUCCEEDED(mVerifyAltOutBRT->unmap(mHVerifyAltB, bufB))
                && bufB.Data != nullptr && bufB.DataSize >= needBytes;

            if (okA && okB)
            {
                const size_t center = (static_cast<size_t>(kVerifyH / 2u) * kVerifyW + (kVerifyW / 2u)) * 4u;
                const uint8_t *pxA = static_cast<const uint8_t *>(bufA.Data) + center;
                const uint8_t *pxB = static_cast<const uint8_t *>(bufB.Data) + center;
                const bool matchA = nearU8(pxA, 224, 61, 36, 6);   // (0.88, 0.24, 0.14)
                const bool matchB = nearU8(pxB, 31, 209, 143, 6);  // (0.12, 0.82, 0.56)
                char buf[192];
                snprintf(buf, sizeof(buf), "frame3=(%u,%u,%u) frame4=(%u,%u,%u)",
                    pxA[0], pxA[1], pxA[2], pxB[0], pxB[1], pxB[2]);
                record("C03_AlternatingFrame_NoOneFrameLag", matchA && matchB, buf);
            }
            else
            {
                record("C03_AlternatingFrame_NoOneFrameLag", false, "unmap failed");
            }
            bufA.release();
            bufB.release();
        }

        // C04: 同帧共享同一张 4x MSAA RT 执行「写 1(冷蓝广角) -> 读 1 -> 再写 2(暖橙特写) -> 再读 2」
        {
            Buffer bufP1, bufP2;
            const size_t needBytes = static_cast<size_t>(kDynFeedW) * kDynFeedH * 4u;
            const bool ok1 = mHVerifyPass1.isValid()
                && T3D_SUCCEEDED(mPreviewPass1RT->unmap(mHVerifyPass1, bufP1))
                && bufP1.Data != nullptr && bufP1.DataSize >= needBytes;
            const bool ok2 = mHVerifyPass2.isValid()
                && T3D_SUCCEEDED(mPreviewPass2RT->unmap(mHVerifyPass2, bufP2))
                && bufP2.Data != nullptr && bufP2.DataSize >= needBytes;

            if (ok1 && ok2)
            {
                // 取左上角背景像素 (8, 8) 以及全图平均 R/B 通道差
                const uint8_t *p1 = static_cast<const uint8_t *>(bufP1.Data);
                const uint8_t *p2 = static_cast<const uint8_t *>(bufP2.Data);
                const size_t corner = (8u * kDynFeedW + 8u) * 4u;
                const bool pass1Cool = (p1[corner + 2] > p1[corner + 0] + 40); // 冷蓝背景 (B > R)
                const bool pass2Warm = (p2[corner + 0] > p2[corner + 2] + 40); // 暖橙背景 (R > B)
                char buf[192];
                snprintf(buf, sizeof(buf), "pass1Corner=(%u,%u,%u) pass2Corner=(%u,%u,%u)",
                    p1[corner + 0], p1[corner + 1], p1[corner + 2],
                    p2[corner + 0], p2[corner + 1], p2[corner + 2]);
                record("C04_SameFrame_Write1Read1_Write2Read2", pass1Cool && pass2Warm, buf);
            }
            else
            {
                record("C04_SameFrame_Write1Read1_Write2Read2", false, "unmap failed");
            }
            bufP1.release();
            bufP2.release();
        }

        // C05: 4x MSAA 与 1x 单采样在高对比几何边缘的真实亚像素抗锯齿差异
        {
            Buffer buf4x, buf1x;
            const size_t needBytes = static_cast<size_t>(kMainFeedW) * kMainFeedH * 4u;
            const bool ok4 = mHVerifyStudio4x.isValid()
                && T3D_SUCCEEDED(mStudioMSAA4xRT->unmap(mHVerifyStudio4x, buf4x))
                && buf4x.Data != nullptr && buf4x.DataSize >= needBytes;
            const bool ok1 = mHVerifyStudio1x.isValid()
                && T3D_SUCCEEDED(mStudioSingle1xRT->unmap(mHVerifyStudio1x, buf1x))
                && buf1x.Data != nullptr && buf1x.DataSize >= needBytes;

            if (ok4 && ok1)
            {
                const uint8_t *p4 = static_cast<const uint8_t *>(buf4x.Data);
                const uint8_t *p1 = static_cast<const uint8_t *>(buf1x.Data);
                uint32_t edgeDiffPixels = 0;
                for (size_t i = 0; i < static_cast<size_t>(kMainFeedW) * kMainFeedH; ++i)
                {
                    const int d = std::abs(static_cast<int>(p4[i * 4 + 0]) - static_cast<int>(p1[i * 4 + 0]))
                                + std::abs(static_cast<int>(p4[i * 4 + 1]) - static_cast<int>(p1[i * 4 + 1]))
                                + std::abs(static_cast<int>(p4[i * 4 + 2]) - static_cast<int>(p1[i * 4 + 2]));
                    if (d >= 36)
                    {
                        ++edgeDiffPixels;
                    }
                }
                // 同机位同几何：4x MSAA 应在细斜杆与标定板边缘产生大量平滑过渡像素差异（既不全同也不错位）
                const bool ok = (edgeDiffPixels >= 200u) && (edgeDiffPixels < (kMainFeedW * kMainFeedH) / 3u);
                char buf[160];
                snprintf(buf, sizeof(buf), "edgeDiffPixels=%u (out of %u)", edgeDiffPixels, kMainFeedW * kMainFeedH);
                record("C05_4xMSAA_vs_1x_AntialiasingDiff", ok, buf);
            }
            else
            {
                record("C05_4xMSAA_vs_1x_AntialiasingDiff", false, "unmap failed");
            }
            buf4x.release();
            buf1x.release();
        }

        // C06: 4x MSAA RT 动态 resize(48, 32) 后直接材质采样
        {
            Buffer bufR;
            const size_t needBytes = 48u * 32u * 4u;
            const bool okR = mResizeSucceeded && mHVerifyResize.isValid()
                && T3D_SUCCEEDED(mVerifyResizeOutRT->unmap(mHVerifyResize, bufR))
                && bufR.Data != nullptr && bufR.DataSize >= needBytes;
            if (okR)
            {
                const size_t center = (16u * 48u + 24u) * 4u;
                const uint8_t *px = static_cast<const uint8_t *>(bufR.Data) + center;
                const bool match = nearU8(px, 61, 143, 240, 6); // (0.24, 0.56, 0.94)
                const bool sizeOk = (mVerifyResize4xRT->getWidth() == 48u && mVerifyResize4xRT->getHeight() == 32u);
                char buf[192];
                snprintf(buf, sizeof(buf), "resized=%ux%u center=(%u,%u,%u)",
                    mVerifyResize4xRT->getWidth(), mVerifyResize4xRT->getHeight(),
                    px[0], px[1], px[2]);
                record("C06_Resize_4xMSAA_And_DirectSample", match && sizeOk, buf);
            }
            else
            {
                record("C06_Resize_4xMSAA_And_DirectSample", false, "resize or unmap failed");
            }
            bufR.release();
        }
    }

    T3D_LOG_INFO(LOG_TAG_APP,
        "MSAAResolveApp : SELF-CHECK SUMMARY : %u passed, %u failed, %u skipped",
        stats.pass, stats.fail, stats.skip);
}

//------------------------------------------------------------------------------

TResult MSAAResolveApp::applicationDidFinishLaunching(int32_t argc, char *argv[])
{
    (void)argc;
    (void)argv;

    mScene = T3D_SCENE_MGR.createScene("MSAAResolveScene");
    mScene->init();
    T3D_SCENE_MGR.setCurrentScene(mScene);
    mScene->getRootGameObject()->setCameraMask(kAllLayerMasks);

    AmbientLightPtr ambient = mScene->getRootGameObject()->addComponent<AmbientLight>();
    ambient->setColor(ColorRGB(0.85f, 0.90f, 1.0f));
    ambient->setIntensity(0.45f);

    GameObjectPtr rootGo = GameObject::create("BroadcastStudioRoot");
    rootGo->setCameraMask(kAllLayerMasks);
    Transform3DPtr root = rootGo->addComponent<Transform3D>();
    mScene->getRootTransform()->addChild(root);

    auto studioBehaviour = rootGo->addComponent<MSAAResolveStudioBehaviour>();
    mStudioBehaviour = studioBehaviour.get();
    mStudioBehaviour->setFrameTickCallback([this](uint32_t frame)
    {
        mFrameIndex = frame;
    });

    // 编译专用 Shader
    mSurfaceShaderMS  = createMSAAResolveShader(MSAAResolveShaderKind::kSurface, true,  true);
    mSurfaceShader1x  = createMSAAResolveShader(MSAAResolveShaderKind::kSurface, false, true);
    mMonitorShader    = createMSAAResolveShader(MSAAResolveShaderKind::kMonitor, false, true);
    mDirectCopyShader = createMSAAResolveShader(MSAAResolveShaderKind::kDirectCopy, false, true);
    mShaderDegraded   = (mSurfaceShaderMS == nullptr || mMonitorShader == nullptr || mDirectCopyShader == nullptr);

    createOffscreenResources();
    buildVirtualStudios(root.get());
    buildControlRoom(root.get());
    buildFullscreenProxyPlanes(root.get());
    setupCameras(root.get());

    return T3D_OK;
}

void MSAAResolveApp::applicationWillTerminate()
{
    mStudioBehaviour = nullptr;
    mMainCamera = nullptr;
    mVerifyDirectOutCam = nullptr;
    mVerifyAltWriteCam = nullptr;
    mVerifyAltReadCam = nullptr;
    mVerifyResizeWriteCam = nullptr;
    mVerifyResizeReadCam = nullptr;

    mMeshCache.clear();
    mCreatedMeshes.clear();
    mCreatedMaterials.clear();

    mStudioMSAA4xTarget = nullptr;
    mStudioMSAA4xBlitTarget = nullptr;
    mStudioSingle1xTarget = nullptr;
    mSharedDynamic4xTarget = nullptr;
    mPreviewPass1Target = nullptr;
    mPreviewPass2Target = nullptr;
    mVerifyDirectOutTarget = nullptr;
    mVerifyAlt4xTarget = nullptr;
    mVerifyAltOutATarget = nullptr;
    mVerifyAltOutBTarget = nullptr;
    mVerifyResize4xTarget = nullptr;
    mVerifyResizeOutTarget = nullptr;

    auto unloadRT = [](RenderTexturePtr &rt)
    {
        if (rt != nullptr)
        {
            T3D_TEXTURE_MGR.unload(rt);
            rt = nullptr;
        }
    };
    unloadRT(mStudioMSAA4xRT);
    unloadRT(mStudioMSAA4xDepthRT);
    unloadRT(mStudioMSAA4xBlitSrcRT);
    unloadRT(mStudioMSAA4xBlitDepthRT);
    unloadRT(mExplicitBlitRT);
    unloadRT(mStudioSingle1xRT);
    unloadRT(mStudioSingle1xDepthRT);
    unloadRT(mSharedDynamic4xRT);
    unloadRT(mSharedDynamic4xDepthRT);
    unloadRT(mPreviewPass1RT);
    unloadRT(mPreviewPass2RT);
    unloadRT(mVerifyDirectOutRT);
    unloadRT(mVerifyAlt4xRT);
    unloadRT(mVerifyAltOutART);
    unloadRT(mVerifyAltOutBRT);
    unloadRT(mVerifyResize4xRT);
    unloadRT(mVerifyResizeOutRT);

    mSurfaceShaderMS = nullptr;
    mSurfaceShader1x = nullptr;
    mMonitorShader = nullptr;
    mDirectCopyShader = nullptr;
    mScene = nullptr;
}
