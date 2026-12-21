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

#include "ReflectionProbeApp.h"
#include "ReflectionProbeShaders.h"

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace Tiny3D;

namespace
{
    const char *const kSubMeshName = "#0";

    /// D3D / GL 标准 Cubemap 六面朝向（左手坐标系，与 PointLightShadowApp 一致）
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

    /// 读回自检 6 个面的标志色（RGBA8，唯一且区分度高）
    const uint8_t kFaceTestColors[6][4] =
    {
        { 230,  45,  45, 255 }, // +X 红
        {  45, 210,  75, 255 }, // -X 绿
        {  50, 110, 240, 255 }, // +Y 蓝
        { 240, 205,  40, 255 }, // -Y 黄
        {  40, 215, 225, 255 }, // +Z 青
        { 225,  60, 215, 255 }, // -Z 品红
    };

    Buffer makeOwnedBuffer(const std::vector<uint8_t> &src)
    {
        Buffer buf;
        if (!src.empty())
        {
            buf.DataSize = src.size();
            buf.Data = T3D_POD_NEW_ARRAY(uint8_t, buf.DataSize);
            std::memcpy(buf.Data, src.data(), buf.DataSize);
        }
        return buf;
    }

    void setClampLinearSampler(Texture *tex, bool mipLinear)
    {
        if (tex == nullptr)
        {
            return;
        }
        SamplerDesc desc;
        desc.MinFilter = FilterOptions::kLinear;
        desc.MagFilter = FilterOptions::kLinear;
        desc.MipFilter = mipLinear ? FilterOptions::kLinear : FilterOptions::kNone;
        desc.AddressU = TextureAddressMode::kClamp;
        desc.AddressV = TextureAddressMode::kClamp;
        desc.AddressW = TextureAddressMode::kClamp;
        tex->setSamplerDesc(desc);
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

ReflectionProbeApp theApp;

//------------------------------------------------------------------------------

ReflectionProbeApp::ReflectionProbeApp()
{
}

ReflectionProbeApp::~ReflectionProbeApp()
{
}

//------------------------------------------------------------------------------

TResult ReflectionProbeApp::applicationDidFinishLaunching(int32_t /*argc*/, char * /*argv*/[])
{
    ScenePtr scene = T3D_SCENE_MGR.createScene("AutoShowroom");
    scene->init();
    T3D_SCENE_MGR.setCurrentScene(scene);

    // 根节点需要同时覆盖展厅层与展品层，否则 ForwardRenderPipeline::cull() 在根节点就会把整棵子树裁掉
    scene->getRootGameObject()->setCameraMask(kShowroomLayerMask | kExhibitLayerMask);

    GameObjectPtr rootObj = GameObject::create("ShowroomRoot");
    rootObj->setCameraMask(kShowroomLayerMask | kExhibitLayerMask);
    Transform3DPtr root = rootObj->addComponent<Transform3D>();
    scene->getRootTransform()->addChild(root);

    // 1. 创建自定义着色器（无源码后端返回 nullptr 并打 WARNING，按 §7.1 第 8 条安全降级）
    mShowroomShader   = createReflectionProbeShader(ReflectionProbeShaderKind::kShowroomSurface, false);
    mReflectiveShader = createReflectionProbeShader(ReflectionProbeShaderKind::kReflectiveExhibit, false);
    mFallbackShader   = createReflectionProbeShader(ReflectionProbeShaderKind::kReflectiveFallback, false);

    // 2. 创建实时反射探针高分辨率 Cube RT (G-03 / G-04) 与低分辨率环境光 Cube RT (G-14)
    setupProbeTextures();

    // 3. 构建主相机 + 6 台反射探针面相机 + 巡航与同步 Behaviour
    buildCameras(root);

    // 4. 搭建汽车展厅：四面彩色主题墙、天花灯带、大理石地砖、4 块移动彩色灯箱广告
    buildShowroom(root);

    // 5. 搭建中央旋转转台与跑车（sRGB 基础色贴图 + 车漆反射 + 低分辨率环境光）
    buildTurntableAndCar(root);

    // 6. 搭建四周金属展品（镀铬、拉丝铝、磨砂金属、金色清漆球与圆环）
    buildMetalExhibits(root);

    // 7. 构建补充读回与负向自检用的 Cubemap 资源
    buildSelfCheckResources();

    return T3D_OK;
}

//------------------------------------------------------------------------------

void ReflectionProbeApp::applicationWillTerminate()
{
    mSyncBehaviour = nullptr;
    mShowroomBehaviour = nullptr;
    mMaterials.clear();
    mSRGBTextures.clear();

    for (auto &rt : mProbeFaceRTs)
    {
        rt = nullptr;
    }
    mProbeEnvCube = nullptr;
    mProbeDepthCube = nullptr;
    mProbeIrradCube = nullptr;

    mCheckSrcCube = nullptr;
    mCheckScaledCube = nullptr;
    mCheckSingleFaceCube = nullptr;
    mCheckCrossFmtCube = nullptr;
    mCheckImmutableCube = nullptr;

    mShowroomShader = nullptr;
    mReflectiveShader = nullptr;
    mFallbackShader = nullptr;
}

//------------------------------------------------------------------------------

void ReflectionProbeApp::setupProbeTextures()
{
    const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();
    const bool colorOk = caps.supportsFormat(PixelFormat::E_PF_R8G8B8A8,
        kFormatSupportTexture | kFormatSupportLinearFilter | kFormatSupportRenderTarget);
    const bool depthOk = caps.supportsFormat(PixelFormat::E_PF_D24_UNORM_S8_UINT,
        kFormatSupportDepthStencil);

    if (!colorOk || !depthOk || mReflectiveShader == nullptr)
    {
        T3D_LOG_WARNING(LOG_TAG_APP,
            "ReflectionProbeApp : cube render target or shader unavailable on current backend, degrading to non-reflective fallback !");
        mProbeEnabled = false;
        return;
    }

    // G-03 & G-04：256² 带完整 mip 链的 Cube 颜色渲染纹理 + 配套 256² Cube 深度纹理
    mProbeMipCount = TextureSubresource::getFullMipCount(kProbeSize, kProbeSize);
    mProbeEnvCube = T3D_TEXTURE_MGR.createRenderTexture(
        "ProbeEnvCube", TEXTURE_TYPE::TT_CUBE, kProbeSize, kProbeSize, 1,
        PixelFormat::E_PF_R8G8B8A8, mProbeMipCount, true, kCPURead, kGPUGenerateMips);

    mProbeDepthCube = T3D_TEXTURE_MGR.createRenderTexture(
        "ProbeDepthCube", TEXTURE_TYPE::TT_CUBE, kProbeSize, kProbeSize, 1,
        PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, false, kCPUNone, kGPUNone);

    // G-14：16² 低分辨率 Cube 颜色渲染纹理，用于接收 Cube 带缩放 blit 作为漫反射环境光
    mProbeIrradCube = T3D_TEXTURE_MGR.createRenderTexture(
        "ProbeIrradCube", TEXTURE_TYPE::TT_CUBE, kIrradSize, kIrradSize, 1,
        PixelFormat::E_PF_R8G8B8A8, 1, true, kCPURead, kGPUNone);

    if (mProbeEnvCube == nullptr || mProbeDepthCube == nullptr || mProbeIrradCube == nullptr)
    {
        T3D_LOG_WARNING(LOG_TAG_APP,
            "ReflectionProbeApp : failed to create probe cube render textures, degrading to fallback !");
        mProbeEnvCube = nullptr;
        mProbeDepthCube = nullptr;
        mProbeIrradCube = nullptr;
        mProbeEnabled = false;
        return;
    }

    setClampLinearSampler(mProbeEnvCube.get(), true);
    setClampLinearSampler(mProbeIrradCube.get(), false);

    for (uint32_t face = 0; face < 6u; ++face)
    {
        const TextureSubresource sub = TextureSubresource::slice(face, 0u);
        mProbeFaceRTs[face] = RenderTarget::create(mProbeEnvCube, sub, mProbeDepthCube, sub);
    }

    mProbeEnabled = true;
    T3D_LOG_INFO(LOG_TAG_APP,
        "ReflectionProbeApp : realtime probe ready (env=%u^2 mips=%u, irrad=%u^2 via Cube scaled blit)",
        kProbeSize, mProbeMipCount, kIrradSize);
}

//------------------------------------------------------------------------------

void ReflectionProbeApp::buildCameras(Transform3D *root)
{
    RenderWindowPtr rw = T3D_AGENT.getDefaultRenderWindow();
    RenderTargetPtr winRT = RenderTarget::create(rw);

    // 1. 6 台实时反射探针面相机（order = -10..-5，位于转台汽车中心 (0, 1.35, 0)）
    //    仅渲染 kShowroomLayerMask，避免把自身展品渲染进反射探针
    if (mProbeEnabled)
    {
        const Vector3 probePos(0.0f, 1.35f, 0.0f);
        for (uint32_t face = 0; face < 6u; ++face)
        {
            GameObjectPtr faceGO = GameObject::create(String("ProbeCam_") + kCubeFaces[face].name);
            faceGO->setCameraMask(kShowroomLayerMask | kExhibitLayerMask);
            Transform3DPtr faceXform = faceGO->addComponent<Transform3D>();
            root->addChild(faceXform);

            CameraPtr faceCam = faceGO->addComponent<Camera>();
            faceCam->setOrder(-10 + static_cast<int32_t>(face));
            faceCam->setCullingMask(kShowroomLayerMask);
            faceCam->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
            faceCam->setClearFlags(Camera::ClearFlags::kSolidColor);
            faceCam->setClearColor(ColorRGBA(0.06f, 0.07f, 0.09f, 1.0f));
            faceCam->setRenderTarget(mProbeFaceRTs[face]);
            faceCam->setAspectRatio(1.0f);
            faceCam->setProjectionType(Camera::Projection::kPerspective);
            faceCam->setFovY(Radian(Math::HALF_PI));
            faceCam->setNearPlaneDistance(0.1f);
            faceCam->setFarPlaneDistance(60.0f);
            faceCam->lookAt(probePos, probePos + kCubeFaces[face].dir, kCubeFaces[face].up);

            auto frustum = faceGO->addComponent<FrustumBound>();
            T3D_ASSERT(frustum != nullptr);
        }
    }

    // 2. 主相机（order = 0，渲染展厅层 + 展品层到窗口）
    GameObjectPtr camGO = GameObject::create("MainCamera");
    camGO->setCameraMask(kShowroomLayerMask | kExhibitLayerMask);
    Transform3DPtr camXform = camGO->addComponent<Transform3D>();
    root->addChild(camXform);

    CameraPtr mainCam = camGO->addComponent<Camera>();
    mainCam->setOrder(0);
    mainCam->setCullingMask(kShowroomLayerMask | kExhibitLayerMask);
    mainCam->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
    mainCam->setClearFlags(Camera::ClearFlags::kSolidColor);
    mainCam->setClearColor(ColorRGBA(0.07f, 0.08f, 0.11f, 1.0f));
    mainCam->setRenderTarget(winRT);

    const Real aspect = Real(rw->getDescriptor().Width) / Real(rw->getDescriptor().Height);
    mainCam->setAspectRatio(aspect);
    mainCam->setProjectionType(Camera::Projection::kPerspective);
    mainCam->setFovY(Radian(Math::PI / 3.0f));
    mainCam->setNearPlaneDistance(0.1f);
    mainCam->setFarPlaneDistance(100.0f);
    mainCam->lookAt(Vector3(0.0f, 3.0f, -8.2f), Vector3(0.0f, 1.25f, 0.0f), Vector3::UP);

    auto frustum = camGO->addComponent<FrustumBound>();
    T3D_ASSERT(frustum != nullptr);

    // 挂载探针同步 CameraBehaviour：在 6 个面渲染完毕后执行 generateMips + Cube 缩放 blit
    if (mProbeEnabled)
    {
        auto syncBeh = camGO->addComponent<ReflectionProbeSyncBehaviour>();
        T3D_ASSERT(syncBeh != nullptr);
        syncBeh->setProbeTextures(mProbeEnvCube.get(), mProbeIrradCube.get(), mProbeMipCount);
        mSyncBehaviour = syncBeh.get();
    }

    // 挂载展厅动态驱动 Behaviour + 预设环绕路线（涵盖远景全景、贴近车身侧面、贴近镀铬/拉丝铝/磨砂金属展品）
    auto showroomBeh = camGO->addComponent<ReflectionProbeShowroomBehaviour>();
    T3D_ASSERT(showroomBeh != nullptr);
    showroomBeh->setMainCamera(mainCam.get());
    showroomBeh->addWaypoint(Vector3( 0.0f, 3.1f, -8.2f), Vector3( 0.0f, 1.25f,  0.0f));
    showroomBeh->addWaypoint(Vector3( 6.8f, 2.3f, -5.0f), Vector3( 0.0f, 1.25f,  0.0f));
    showroomBeh->addWaypoint(Vector3( 7.6f, 2.0f,  2.2f), Vector3( 2.2f, 1.35f,  1.6f));
    showroomBeh->addWaypoint(Vector3( 2.6f, 2.7f,  7.6f), Vector3( 0.0f, 1.20f,  0.0f));
    showroomBeh->addWaypoint(Vector3(-5.8f, 2.1f,  5.6f), Vector3(-2.4f, 1.35f,  1.4f));
    showroomBeh->addWaypoint(Vector3(-7.4f, 2.4f, -3.6f), Vector3( 0.0f, 1.25f,  0.0f));
    mShowroomBehaviour = showroomBeh.get();
}

//------------------------------------------------------------------------------

void ReflectionProbeApp::buildShowroom(Transform3D *root)
{
    if (mShowroomShader == nullptr)
    {
        return;
    }

    const Real roomHalfW = 11.0f;
    const Real roomHalfD = 11.0f;
    const Real roomH     = 7.2f;

    // 1. 展厅大理石棋盘地砖
    {
        MaterialPtr floorMat = createShowroomMaterial("ShowroomFloorMat",
            Vector4(1.0f, 0.0f, 0.0f, 0.0f),
            Vector3(0.20f, 0.21f, 0.24f),
            Vector3(0.32f, 0.34f, 0.39f));
        std::vector<Vertex> verts =
        {
            { Vector3(-roomHalfW, 0.0f, -roomHalfD), Vector3(0, 1, 0), Vector2(0, 0) },
            { Vector3( roomHalfW, 0.0f, -roomHalfD), Vector3(0, 1, 0), Vector2(1, 0) },
            { Vector3( roomHalfW, 0.0f,  roomHalfD), Vector3(0, 1, 0), Vector2(1, 1) },
            { Vector3(-roomHalfW, 0.0f,  roomHalfD), Vector3(0, 1, 0), Vector2(0, 1) },
        };
        std::vector<uint16_t> indices = { 0, 2, 1, 0, 3, 2 };
        MeshPtr mesh = createMeshFromData("ShowroomFloorMesh", floorMat->getUUID(), verts, indices);
        attachMesh(root, "ShowroomFloor", Vector3::ZERO, mesh.get(), verts, kShowroomLayerMask);
    }

    // 2. 四面强辨识度主题色墙 + 天花板，使实时反射方向与低分辨率漫反射环境光在车身不同朝向一目了然：
    //    -X 暖珊瑚红墙、+X 钴蓝科技墙、+Z 暖琥珀金墙、-Z 翡翠青墙、+Y 柔和天光顶
    auto addWall = [&](const String &name, const Vector3 &pos, const Vector3 &halfExtents,
        const Vector3 &baseCol, const Vector3 &accentCol, Real stripeFreq)
    {
        MaterialPtr mat = createShowroomMaterial(name + "Mat",
            Vector4(0.0f, 0.0f, 0.0f, stripeFreq), baseCol, accentCol);
        MeshPtr mesh = buildBoxMesh(name + "Mesh", mat->getUUID(), halfExtents);
        std::vector<Vertex> bounds =
        {
            { Vector3(-halfExtents.x(), -halfExtents.y(), -halfExtents.z()), Vector3::UP, Vector2::ZERO },
            { Vector3( halfExtents.x(),  halfExtents.y(),  halfExtents.z()), Vector3::UP, Vector2::ZERO },
        };
        attachMesh(root, name, pos, mesh.get(), bounds, kShowroomLayerMask);
    };

    const Real wallT = 0.25f;
    // +X 墙（右墙）：鲜明钴蓝
    addWall("Wall_PosX", Vector3( roomHalfW, roomH * 0.5f, 0.0f), Vector3(wallT, roomH * 0.5f, roomHalfD),
        Vector3(0.10f, 0.34f, 0.78f), Vector3(0.22f, 0.56f, 0.96f), 25.0f);
    // -X 墙（左墙）：鲜明暖红橙
    addWall("Wall_NegX", Vector3(-roomHalfW, roomH * 0.5f, 0.0f), Vector3(wallT, roomH * 0.5f, roomHalfD),
        Vector3(0.80f, 0.16f, 0.12f), Vector3(0.98f, 0.42f, 0.18f), 25.0f);
    // +Z 墙（前墙）：暖琥珀金
    addWall("Wall_PosZ", Vector3(0.0f, roomH * 0.5f,  roomHalfD), Vector3(roomHalfW, roomH * 0.5f, wallT),
        Vector3(0.76f, 0.52f, 0.10f), Vector3(0.96f, 0.78f, 0.26f), 25.0f);
    // -Z 墙（后墙）：翡翠青绿
    addWall("Wall_NegZ", Vector3(0.0f, roomH * 0.5f, -roomHalfD), Vector3(roomHalfW, roomH * 0.5f, wallT),
        Vector3(0.08f, 0.58f, 0.44f), Vector3(0.20f, 0.82f, 0.66f), 25.0f);
    // 天花板：明亮浅冷白
    addWall("Ceiling",   Vector3(0.0f, roomH, 0.0f), Vector3(roomHalfW, wallT, roomHalfD),
        Vector3(0.55f, 0.60f, 0.68f), Vector3(0.70f, 0.74f, 0.82f), 0.0f);

    // 3. 四角展厅立柱
    const Real pillarX = roomHalfW - 1.0f;
    const Real pillarZ = roomHalfD - 1.0f;
    const Vector3 pillarCoords[4] =
    {
        Vector3( pillarX, roomH * 0.5f,  pillarZ),
        Vector3(-pillarX, roomH * 0.5f,  pillarZ),
        Vector3( pillarX, roomH * 0.5f, -pillarZ),
        Vector3(-pillarX, roomH * 0.5f, -pillarZ),
    };
    MaterialPtr pillarMat = createShowroomMaterial("ShowroomPillarMat",
        Vector4(0.0f, 0.0f, 0.0f, 0.0f), Vector3(0.22f, 0.24f, 0.28f), Vector3(0.28f, 0.30f, 0.36f));
    MeshPtr pillarMesh = buildBoxMesh("ShowroomPillarMesh", pillarMat->getUUID(), Vector3(0.42f, roomH * 0.5f, 0.42f));
    std::vector<Vertex> pillarBounds =
    {
        { Vector3(-0.42f, -roomH * 0.5f, -0.42f), Vector3::UP, Vector2::ZERO },
        { Vector3( 0.42f,  roomH * 0.5f,  0.42f), Vector3::UP, Vector2::ZERO },
    };
    for (int i = 0; i < 4; ++i)
    {
        attachMesh(root, "ShowroomPillar_" + std::to_string(i), pillarCoords[i], pillarMesh.get(), pillarBounds, kShowroomLayerMask);
    }

    // 4. 天花板高亮度矩形灯带（在车身引擎盖与车顶形成极具质感的展厅顶灯反射条）
    for (int i = -1; i <= 1; ++i)
    {
        MaterialPtr stripMat = createShowroomMaterial("CeilingLightStripMat_" + std::to_string(i + 1),
            Vector4(2.0f, 1.45f, 0.0f, 0.0f), Vector3(0.95f, 0.97f, 1.0f), Vector3(0.75f, 0.88f, 1.0f));
        const Vector3 ext(3.8f, 0.08f, 0.38f);
        MeshPtr stripMesh = buildBoxMesh("CeilingLightStripMesh_" + std::to_string(i + 1), stripMat->getUUID(), ext);
        std::vector<Vertex> b =
        {
            { Vector3(-ext.x(), -ext.y(), -ext.z()), Vector3::UP, Vector2::ZERO },
            { Vector3( ext.x(),  ext.y(),  ext.z()), Vector3::UP, Vector2::ZERO },
        };
        attachMesh(root, "CeilingLightStrip_" + std::to_string(i + 1),
            Vector3(0.0f, roomH - 0.36f, static_cast<Real>(i) * 3.4f), stripMesh.get(), b, kShowroomLayerMask);
    }

    // 5. 四块可移动高饱和灯箱广告（绕展厅墙面往复滑动，方便肉眼验证实时反射方向与同步变化）
    auto addMovingLightbox = [&](const String &name, const Vector3 &basePos, const Vector3 &halfExtents,
        const Vector3 &colA, const Vector3 &colB, const Vector3 &travelAxis, Real amplitude, Real speed, Real phase)
    {
        MaterialPtr lbMat = createShowroomMaterial(name + "Mat",
            Vector4(2.0f, 1.35f, phase, 0.0f), colA, colB);
        MeshPtr lbMesh = buildBoxMesh(name + "Mesh", lbMat->getUUID(), halfExtents);
        std::vector<Vertex> b =
        {
            { Vector3(-halfExtents.x(), -halfExtents.y(), -halfExtents.z()), Vector3::UP, Vector2::ZERO },
            { Vector3( halfExtents.x(),  halfExtents.y(),  halfExtents.z()), Vector3::UP, Vector2::ZERO },
        };
        Transform3DPtr xform = attachMesh(root, name, basePos, lbMesh.get(), b, kShowroomLayerMask);
        if (mShowroomBehaviour != nullptr)
        {
            ReflectionProbeShowroomBehaviour::LightboxTrack track;
            track.transform = xform.get();
            track.material = lbMat.get();
            track.basePos = basePos;
            track.travelAxis = travelAxis;
            track.amplitude = amplitude;
            track.speed = speed;
            track.phase = phase;
            mShowroomBehaviour->addLightboxTrack(track);
        }
    };

    // 左侧滑行灯箱（高饱和霓虹红/金）
    addMovingLightbox("Lightbox_Left", Vector3(-roomHalfW + 0.55f, 3.2f, 0.0f), Vector3(0.14f, 1.15f, 2.1f),
        Vector3(1.0f, 0.16f, 0.10f), Vector3(1.0f, 0.80f, 0.18f), Vector3(0.0f, 0.0f, 1.0f), 5.0f, 0.75f, 0.0f);
    // 右侧滑行灯箱（电光青/钴蓝）
    addMovingLightbox("Lightbox_Right", Vector3( roomHalfW - 0.55f, 3.2f, 0.0f), Vector3(0.14f, 1.15f, 2.1f),
        Vector3(0.05f, 0.90f, 1.0f), Vector3(0.15f, 0.35f, 1.0f), Vector3(0.0f, 0.0f, 1.0f), 5.0f, 0.85f, 1.8f);
    // 前墙滑行灯箱（亮绿/柠黄）
    addMovingLightbox("Lightbox_Front", Vector3(0.0f, 3.3f,  roomHalfD - 0.55f), Vector3(2.2f, 1.10f, 0.14f),
        Vector3(0.18f, 0.96f, 0.36f), Vector3(0.95f, 0.95f, 0.18f), Vector3(1.0f, 0.0f, 0.0f), 5.2f, 0.65f, 0.9f);
    // 后墙滑行灯箱（紫罗兰/品红）
    addMovingLightbox("Lightbox_Back",  Vector3(0.0f, 3.3f, -roomHalfD + 0.55f), Vector3(2.2f, 1.10f, 0.14f),
        Vector3(0.92f, 0.14f, 0.82f), Vector3(0.45f, 0.22f, 1.0f), Vector3(1.0f, 0.0f, 0.0f), 5.2f, 0.70f, 3.1f);
}

//------------------------------------------------------------------------------

void ReflectionProbeApp::buildTurntableAndCar(Transform3D *root)
{
    // 1. 静态底座环（进 kShowroomLayerMask，探针里也能看见展台）
    if (mShowroomShader != nullptr)
    {
        MaterialPtr baseMat = createShowroomMaterial("TurntableBaseMat",
            Vector4(0.0f, 0.0f, 0.0f, 0.0f), Vector3(0.14f, 0.15f, 0.18f), Vector3(0.20f, 0.22f, 0.26f));
        MeshPtr baseMesh = buildCylinderMesh("TurntableBaseMesh", baseMat->getUUID(), 3.25f, 0.24f, 48);
        std::vector<Vertex> b =
        {
            { Vector3(-3.25f, 0.0f, -3.25f), Vector3::UP, Vector2::ZERO },
            { Vector3( 3.25f, 0.24f, 3.25f), Vector3::UP, Vector2::ZERO },
        };
        attachMesh(root, "TurntableBase", Vector3(0.0f, 0.0f, 0.0f), baseMesh.get(), b, kShowroomLayerMask);

        // 展台外圈发光灯环
        MaterialPtr ringMat = createShowroomMaterial("TurntableGlowRingMat",
            Vector4(2.0f, 1.25f, 0.0f, 0.0f), Vector3(0.35f, 0.75f, 1.0f), Vector3(0.85f, 0.95f, 1.0f));
        MeshPtr ringMesh = buildTorusMesh("TurntableGlowRingMesh", ringMat->getUUID(), 3.16f, 0.045f, 64, 12);
        std::vector<Vertex> rb =
        {
            { Vector3(-3.25f, -0.05f, -3.25f), Vector3::UP, Vector2::ZERO },
            { Vector3( 3.25f,  0.05f,  3.25f), Vector3::UP, Vector2::ZERO },
        };
        attachMesh(root, "TurntableGlowRing", Vector3(0.0f, 0.24f, 0.0f), ringMesh.get(), rb, kShowroomLayerMask);
    }

    // 2. 旋转转台根节点（汽车挂在其下，属于 kExhibitLayerMask，不被探针自身拍进去）
    GameObjectPtr ttGO = GameObject::create("TurntableRoot");
    ttGO->setCameraMask(kExhibitLayerMask);
    Transform3DPtr ttXform = ttGO->addComponent<Transform3D>();
    ttXform->setPosition(Vector3(0.0f, 0.24f, 0.0f));
    root->addChild(ttXform);

    if (mShowroomBehaviour != nullptr)
    {
        mShowroomBehaviour->setTurntable(ttXform.get());
    }

    // sRGB 车漆贴图（G-02）：亮宝石红 + 双白赛车条纹；暗部环境光会非常明显地叠加展厅四面墙的色光
    Texture2DPtr carPaintTex   = createSolidSRGBTexture("CarPaintSRGB", 215, 28, 32, true);
    Texture2DPtr carGlassTex   = createSolidSRGBTexture("CarGlassSRGB", 38, 48, 62, false);
    Texture2DPtr carRimTex     = createSolidSRGBTexture("CarRimSRGB",   235, 238, 242, false);
    Texture2DPtr carTireTex    = createSolidSRGBTexture("CarTireSRGB",  34, 36, 40, false);

    // 车身车漆材质：光滑清漆（roughness=0.12，强实时反射 + 强低分辨率漫反射环境光展示 G-14）
    MaterialPtr carPaintMat = createReflectiveMaterial("CarPaintMat", carPaintTex.get(), 0.12f, 0.15f, 1.35f);
    // 座舱玻璃材质：近镜面深色反射
    MaterialPtr carGlassMat = createReflectiveMaterial("CarGlassMat", carGlassTex.get(), 0.04f, 0.85f, 0.65f);
    // 轮毂镀铬金属
    MaterialPtr carRimMat   = createReflectiveMaterial("CarRimMat",   carRimTex.get(),   0.06f, 0.96f, 0.55f);
    // 橡胶轮胎（高粗糙度，纯由低分辨率环境 Cube 漫反射照亮）
    MaterialPtr carTireMat  = createReflectiveMaterial("CarTireMat",  carTireTex.get(),  0.88f, 0.02f, 1.25f);

    if (carPaintMat == nullptr)
    {
        return;
    }

    // 流线曲面跑车主体（程序化多段剖面扫描体，平滑法线让四面墙与灯箱的反射及暗部环境光清晰连续）
    {
        MeshPtr bodyMesh = buildRoundedCarBodyMesh("CarBodyMesh", carPaintMat->getUUID());
        std::vector<Vertex> b =
        {
            { Vector3(-1.05f, 0.25f, -2.35f), Vector3::UP, Vector2::ZERO },
            { Vector3( 1.05f, 1.25f,  2.35f), Vector3::UP, Vector2::ZERO },
        };
        attachMesh(ttXform.get(), "CarBody", Vector3::ZERO, bodyMesh.get(), b, kExhibitLayerMask);
    }

    // 曲面座舱玻璃罩（略压扁的椭球体，法线四向平滑，倒影极其直观）
    {
        MeshPtr cabinMesh = buildSphereMesh("CarCabinMesh", carGlassMat->getUUID(), 1.0f, 22, 36);
        std::vector<Vertex> b =
        {
            { Vector3(-1.0f, -1.0f, -1.0f), Vector3::UP, Vector2::ZERO },
            { Vector3( 1.0f,  1.0f,  1.0f), Vector3::UP, Vector2::ZERO },
        };
        Transform3DPtr cabinXform = attachMesh(ttXform.get(), "CarCabin", Vector3(0.0f, 1.02f, -0.18f), cabinMesh.get(), b, kExhibitLayerMask);
        cabinXform->setScaling(Vector3(0.84f, 0.44f, 1.22f));
    }

    // 后扰流尾翼（车漆材质）
    {
        const Vector3 ext(0.92f, 0.05f, 0.22f);
        MeshPtr wingMesh = buildBoxMesh("CarSpoilerMesh", carPaintMat->getUUID(), ext);
        std::vector<Vertex> b =
        {
            { Vector3(-ext.x(), -ext.y(), -ext.z()), Vector3::UP, Vector2::ZERO },
            { Vector3( ext.x(),  ext.y(),  ext.z()), Vector3::UP, Vector2::ZERO },
        };
        attachMesh(ttXform.get(), "CarSpoiler", Vector3(0.0f, 1.15f, -2.02f), wingMesh.get(), b, kExhibitLayerMask);
    }

    // 4 个车轮（轮胎 + 镀铬轮毂）
    const Vector3 wheelPositions[4] =
    {
        Vector3( 0.96f, 0.38f,  1.32f),
        Vector3(-0.96f, 0.38f,  1.32f),
        Vector3( 0.96f, 0.38f, -1.32f),
        Vector3(-0.96f, 0.38f, -1.32f),
    };
    Quaternion wheelRot;
    wheelRot.fromAngleAxis(Radian(Math::HALF_PI), Vector3::UNIT_Z);

    MeshPtr tireMesh = buildCylinderMesh("CarTireMesh", carTireMat->getUUID(), 0.38f, 0.28f, 28);
    MeshPtr rimMesh  = buildCylinderMesh("CarRimMesh",  carRimMat->getUUID(),  0.24f, 0.31f, 24);
    std::vector<Vertex> wb =
    {
        { Vector3(-0.4f, -0.4f, -0.4f), Vector3::UP, Vector2::ZERO },
        { Vector3( 0.4f,  0.4f,  0.4f), Vector3::UP, Vector2::ZERO },
    };
    for (int i = 0; i < 4; ++i)
    {
        attachMesh(ttXform.get(), "CarTire_" + std::to_string(i), wheelPositions[i], tireMesh.get(), wb, kExhibitLayerMask, wheelRot);
        attachMesh(ttXform.get(), "CarRim_" + std::to_string(i),  wheelPositions[i], rimMesh.get(),  wb, kExhibitLayerMask, wheelRot);
    }

    // 车头与车尾灯条
    if (mShowroomShader != nullptr)
    {
        MaterialPtr headMat = createShowroomMaterial("CarHeadlightMat",
            Vector4(2.0f, 1.5f, 0.0f, 0.0f), Vector3(0.95f, 0.97f, 1.0f), Vector3(0.8f, 0.9f, 1.0f));
        MaterialPtr tailMat = createShowroomMaterial("CarTaillightMat",
            Vector4(2.0f, 1.5f, 0.0f, 0.0f), Vector3(1.0f, 0.08f, 0.06f), Vector3(1.0f, 0.28f, 0.12f));
        const Vector3 ext(0.76f, 0.06f, 0.06f);
        MeshPtr headMesh = buildBoxMesh("CarHeadlightMesh", headMat->getUUID(), ext);
        MeshPtr tailMesh = buildBoxMesh("CarTaillightMesh", tailMat->getUUID(), ext);
        std::vector<Vertex> lb =
        {
            { Vector3(-ext.x(), -ext.y(), -ext.z()), Vector3::UP, Vector2::ZERO },
            { Vector3( ext.x(),  ext.y(),  ext.z()), Vector3::UP, Vector2::ZERO },
        };
        attachMesh(ttXform.get(), "CarHeadlight", Vector3(0.0f, 0.66f,  2.24f), headMesh.get(), lb, kExhibitLayerMask);
        attachMesh(ttXform.get(), "CarTaillight", Vector3(0.0f, 0.72f, -2.24f), tailMesh.get(), lb, kExhibitLayerMask);
    }
}

//------------------------------------------------------------------------------

void ReflectionProbeApp::buildMetalExhibits(Transform3D *root)
{
    if (mReflectiveShader == nullptr && mFallbackShader == nullptr)
    {
        return;
    }

    struct ExhibitSpec
    {
        const char *name;
        Vector3     pos;
        uint8_t     r, g, b;
        Real        roughness;
        Real        metallic;
        Real        diffuseEnvW;
        bool        isTorus;
    };

    // 围绕中央转台摆放 4 座展品台，构成从镜面镀铬 -> 拉丝铝 -> 磨砂金属 -> 亚光陶瓷球（纯验证 G-14 低分辨率环境光）的完整对比阶梯
    const ExhibitSpec specs[4] =
    {
        { "ChromeSphere",       Vector3( 4.6f, 0.0f, -2.6f), 245, 247, 250, 0.02f, 0.98f, 0.40f, false }, // 镀铬镜面（mip 0，清晰倒影）
        { "BrushedAlumTorus",   Vector3( 4.6f, 0.0f,  2.6f), 215, 222, 232, 0.36f, 0.92f, 0.65f, true  }, // 拉丝铝圆环（中等 mip，略模糊）
        { "FrostedGoldSphere",  Vector3(-4.6f, 0.0f,  2.6f), 235, 195,  95, 0.76f, 0.88f, 0.90f, false }, // 磨砂哑光金属（高 mip，柔和明暗）
        { "MatteAmbientSphere", Vector3(-4.6f, 0.0f, -2.6f), 230, 230, 235, 0.98f, 0.00f, 1.55f, false }, // 哑光白雕像球（几乎全由 G-14 低分辨率 Cube 环境光照亮，六向色光清晰）
    };

    MaterialPtr pedMat = (mShowroomShader != nullptr)
        ? createShowroomMaterial("ExhibitPedestalMat", Vector4(0.0f, 0.0f, 0.0f, 0.0f),
            Vector3(0.18f, 0.20f, 0.24f), Vector3(0.24f, 0.26f, 0.32f))
        : nullptr;

    MeshPtr pedMesh = (pedMat != nullptr)
        ? buildCylinderMesh("ExhibitPedestalMesh", pedMat->getUUID(), 0.92f, 0.85f, 32)
        : nullptr;
    std::vector<Vertex> pedBounds =
    {
        { Vector3(-0.92f, 0.0f, -0.92f), Vector3::UP, Vector2::ZERO },
        { Vector3( 0.92f, 0.85f, 0.92f), Vector3::UP, Vector2::ZERO },
    };

    for (const auto &spec : specs)
    {
        if (pedMesh != nullptr)
        {
            attachMesh(root, String(spec.name) + "_Pedestal", spec.pos, pedMesh.get(), pedBounds, kExhibitLayerMask);
        }

        Texture2DPtr albedo = createSolidSRGBTexture(String(spec.name) + "_AlbedoSRGB", spec.r, spec.g, spec.b, false);
        MaterialPtr mat = createReflectiveMaterial(String(spec.name) + "_Mat", albedo.get(),
            spec.roughness, spec.metallic, spec.diffuseEnvW);
        if (mat == nullptr)
        {
            continue;
        }

        if (spec.isTorus)
        {
            MeshPtr mesh = buildTorusMesh(String(spec.name) + "_Mesh", mat->getUUID(), 0.62f, 0.24f, 48, 24);
            std::vector<Vertex> b =
            {
                { Vector3(-0.9f, -0.9f, -0.9f), Vector3::UP, Vector2::ZERO },
                { Vector3( 0.9f,  0.9f,  0.9f), Vector3::UP, Vector2::ZERO },
            };
            Vector3 torusAxis(1.0f, 0.0f, 0.3f);
            torusAxis.normalize();
            Quaternion rot;
            rot.fromAngleAxis(Radian(Math::HALF_PI * 0.65f), torusAxis);
            attachMesh(root, spec.name, spec.pos + Vector3(0.0f, 1.68f, 0.0f), mesh.get(), b, kExhibitLayerMask, rot);
        }
        else
        {
            MeshPtr mesh = buildSphereMesh(String(spec.name) + "_Mesh", mat->getUUID(), 0.72f, 28, 44);
            std::vector<Vertex> b =
            {
                { Vector3(-0.72f, -0.72f, -0.72f), Vector3::UP, Vector2::ZERO },
                { Vector3( 0.72f,  0.72f,  0.72f), Vector3::UP, Vector2::ZERO },
            };
            attachMesh(root, spec.name, spec.pos + Vector3(0.0f, 1.62f, 0.0f), mesh.get(), b, kExhibitLayerMask);
        }
    }
}

//------------------------------------------------------------------------------

void ReflectionProbeApp::buildSelfCheckResources()
{
    const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();
    if (!caps.supportsReadback)
    {
        return;
    }

    // 1. 构造 64² 源 Cubemap（6 个面各自填充唯一颜色，用于精确校验 Cube 缩放 blit 无丢面、无错位）
    constexpr uint32_t kSrcSize = 64u;
    const size_t faceBytes = static_cast<size_t>(kSrcSize) * kSrcSize * 4u;
    std::vector<uint8_t> cubeData(faceBytes * 6u, 0u);
    for (uint32_t face = 0; face < 6u; ++face)
    {
        uint8_t *dst = cubeData.data() + static_cast<size_t>(face) * faceBytes;
        for (uint32_t p = 0; p < kSrcSize * kSrcSize; ++p)
        {
            dst[p * 4u + 0u] = kFaceTestColors[face][0];
            dst[p * 4u + 1u] = kFaceTestColors[face][1];
            dst[p * 4u + 2u] = kFaceTestColors[face][2];
            dst[p * 4u + 3u] = kFaceTestColors[face][3];
        }
    }

    mCheckSrcCube = T3D_TEXTURE_MGR.createCubemap("CheckSrcCube64", kSrcSize, kSrcSize,
        PixelFormat::E_PF_R8G8B8A8, makeOwnedBuffer(cubeData), 1, 1, 0,
        Tiny3D::UUID::INVALID, Usage::kStatic, kCPUNone);

    // 2. 16² 整张 6 面缩放目标（RGBA8）
    mCheckScaledCube = T3D_TEXTURE_MGR.createRenderTexture("CheckScaledCube16", TEXTURE_TYPE::TT_CUBE,
        16, 16, 1, PixelFormat::E_PF_R8G8B8A8, 1, true, kCPURead, kGPUNone);

    // 3. 8² 单面缩放目标（RGBA8，先用纯黑 0x11 清空，仅把源 face 4 缩放到目标 face 2）
    mCheckSingleFaceCube = T3D_TEXTURE_MGR.createRenderTexture("CheckSingleFaceCube8", TEXTURE_TYPE::TT_CUBE,
        8, 8, 1, PixelFormat::E_PF_R8G8B8A8, 1, true, kCPURead, kGPUNone);

    // 4. 16² 跨格式缩放目标（RGBA8 -> RGBA16F）
    if (caps.supportsFormat(PixelFormat::E_PF_R16G16B16A16_FLOAT, kFormatSupportTexture | kFormatSupportRenderTarget))
    {
        mCheckCrossFmtCube = T3D_TEXTURE_MGR.createRenderTexture("CheckCrossFmtCube16F", TEXTURE_TYPE::TT_CUBE,
            16, 16, 1, PixelFormat::E_PF_R16G16B16A16_FLOAT, 1, true, kCPURead, kGPUNone);
    }

    // 5. 负向测试用 kImmutable 目标 Cubemap
    std::vector<uint8_t> smallCube(16u * 16u * 4u * 6u, 0x33u);
    mCheckImmutableCube = T3D_TEXTURE_MGR.createCubemap("CheckImmutableCube16", 16, 16,
        PixelFormat::E_PF_R8G8B8A8, makeOwnedBuffer(smallCube), 1, 1, 0,
        Tiny3D::UUID::INVALID, Usage::kImmutable, kCPUNone);
}

//------------------------------------------------------------------------------

Texture2DPtr ReflectionProbeApp::createSolidSRGBTexture(const String &name, uint8_t r, uint8_t g, uint8_t b, bool striped)
{
    constexpr uint32_t kSize = 64u;
    std::vector<uint8_t> pixels(kSize * kSize * 4u, 255u);
    for (uint32_t y = 0; y < kSize; ++y)
    {
        for (uint32_t x = 0; x < kSize; ++x)
        {
            uint8_t pr = r, pg = g, pb = b;
            if (striped)
            {
                // 车身双赛车白条纹（沿车身纵向 UV.x 居中）
                const bool stripeA = (x >= 24u && x <= 29u);
                const bool stripeB = (x >= 34u && x <= 39u);
                if (stripeA || stripeB)
                {
                    pr = 242; pg = 244; pb = 248;
                }
            }
            const size_t off = (static_cast<size_t>(y) * kSize + x) * 4u;
            pixels[off + 0] = pr;
            pixels[off + 1] = pg;
            pixels[off + 2] = pb;
            pixels[off + 3] = 255u;
        }
    }

    const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();
    const PixelFormat fmt = caps.supportsFormat(PixelFormat::E_PF_R8G8B8A8_SRGB, kFormatSupportTexture | kFormatSupportLinearFilter)
        ? PixelFormat::E_PF_R8G8B8A8_SRGB
        : PixelFormat::E_PF_R8G8B8A8;

    Texture2DPtr tex = T3D_TEXTURE_MGR.createTexture2D(name, kSize, kSize, fmt,
        makeOwnedBuffer(pixels), 1, 1, 0, Tiny3D::UUID::INVALID, Usage::kImmutable, kCPUNone);
    setClampLinearSampler(tex.get(), false);
    mSRGBTextures.push_back(tex);
    return tex;
}

//------------------------------------------------------------------------------

MaterialPtr ReflectionProbeApp::createShowroomMaterial(const String &name, const Vector4 &params,
    const Vector3 &baseColor, const Vector3 &accentColor)
{
    if (mShowroomShader == nullptr)
    {
        return nullptr;
    }

    MaterialPtr mat = T3D_MATERIAL_MGR.createMaterial(name, mShowroomShader.get());
    mat->setVector("gMatParams", params);
    mat->setVector("gBaseColor", Vector4(baseColor.x(), baseColor.y(), baseColor.z(), 1.0f));
    mat->setVector("gAccentColor", Vector4(accentColor.x(), accentColor.y(), accentColor.z(), 1.0f));
    mat->setVector("gCameraPos", Vector4(0.0f, 3.0f, -8.0f, 1.0f));
    mMaterials.push_back(mat);
    return mat;
}

//------------------------------------------------------------------------------

MaterialPtr ReflectionProbeApp::createReflectiveMaterial(const String &name, Texture2D *albedoTex,
    Real roughness, Real metallic, Real diffuseEnvWeight, const Vector3 &baseTint)
{
    Shader *shader = (mProbeEnabled && mReflectiveShader != nullptr) ? mReflectiveShader.get() : mFallbackShader.get();
    if (shader == nullptr)
    {
        return nullptr;
    }

    MaterialPtr mat = T3D_MATERIAL_MGR.createMaterial(name, shader);
    const Real maxMip = static_cast<Real>(mProbeMipCount > 1u ? (mProbeMipCount - 1u) : 0u);
    mat->setVector("gMatParams", Vector4(roughness, metallic, maxMip, diffuseEnvWeight));
    mat->setVector("gBaseTint", Vector4(baseTint.x(), baseTint.y(), baseTint.z(), 1.0f));
    mat->setVector("gCameraPos", Vector4(0.0f, 3.0f, -8.0f, 1.0f));
    mat->setVector("gLightDir", Vector4(0.35f, 0.90f, -0.25f, 0.0f));

    if (mProbeEnabled && shader == mReflectiveShader.get())
    {
        mat->setTexture("gEnvCube", mProbeEnvCube->getUUID());
        mat->setTexture("gIrradCube", mProbeIrradCube->getUUID());
        if (albedoTex != nullptr)
        {
            mat->setTexture("gAlbedoTex", albedoTex->getUUID());
        }
    }

    mMaterials.push_back(mat);
    if (mShowroomBehaviour != nullptr)
    {
        mShowroomBehaviour->addReflectiveMaterial(mat.get());
    }
    return mat;
}

//------------------------------------------------------------------------------

MeshPtr ReflectionProbeApp::createMeshFromData(const String &name, const Tiny3D::UUID &matUUID,
    const std::vector<Vertex> &verts, const std::vector<uint16_t> &indices)
{
    VertexAttributes attrs(3);
    attrs[0] = VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3, VertexAttribute::Semantic::E_VAS_POSITION, 0);
    attrs[1] = VertexAttribute(0, sizeof(Vector3), VertexAttribute::Type::E_VAT_FLOAT3, VertexAttribute::Semantic::E_VAS_NORMAL, 0);
    attrs[2] = VertexAttribute(0, sizeof(Vector3) * 2, VertexAttribute::Type::E_VAT_FLOAT2, VertexAttribute::Semantic::E_VAS_TEXCOORD, 0);

    Buffer vb;
    vb.DataSize = sizeof(Vertex) * verts.size();
    vb.Data = T3D_POD_NEW_ARRAY(uint8_t, vb.DataSize);
    std::memcpy(vb.Data, verts.data(), vb.DataSize);
    Vertices vbs(1, vb);

    VertexStrides strides(1, sizeof(Vertex));
    VertexOffsets offsets(1, 0);

    Buffer ib;
    ib.DataSize = sizeof(uint16_t) * indices.size();
    ib.Data = T3D_POD_NEW_ARRAY(uint8_t, ib.DataSize);
    std::memcpy(ib.Data, indices.data(), ib.DataSize);

    String subName = kSubMeshName;
    SubMeshPtr sub = SubMesh::create(subName, matUUID, PrimitiveType::kTriangleList, std::move(ib), true);
    SubMeshes subs;
    subs.emplace(subName, sub);

    return T3D_MESH_MGR.createMesh(name, std::move(attrs), std::move(vbs), std::move(strides), std::move(offsets), std::move(subs));
}

//------------------------------------------------------------------------------

MeshPtr ReflectionProbeApp::buildBoxMesh(const String &name, const Tiny3D::UUID &matUUID, const Vector3 &e, bool inward)
{
    std::vector<Vertex> verts;
    std::vector<uint16_t> indices;
    auto addFace = [&](const Vector3 &n, const Vector3 &p0, const Vector3 &p1, const Vector3 &p2, const Vector3 &p3)
    {
        const uint16_t base = static_cast<uint16_t>(verts.size());
        const Vector3 fn = inward ? -n : n;
        verts.push_back({ p0, fn, Vector2(0, 0) });
        verts.push_back({ p1, fn, Vector2(1, 0) });
        verts.push_back({ p2, fn, Vector2(1, 1) });
        verts.push_back({ p3, fn, Vector2(0, 1) });
        if (inward)
        {
            indices.push_back(base + 0); indices.push_back(base + 2); indices.push_back(base + 1);
            indices.push_back(base + 0); indices.push_back(base + 3); indices.push_back(base + 2);
        }
        else
        {
            indices.push_back(base + 0); indices.push_back(base + 1); indices.push_back(base + 2);
            indices.push_back(base + 0); indices.push_back(base + 2); indices.push_back(base + 3);
        }
    };

    const Real x = e.x(), y = e.y(), z = e.z();
    addFace(Vector3( 0,  0, -1), Vector3(-x,  y, -z), Vector3( x,  y, -z), Vector3( x, -y, -z), Vector3(-x, -y, -z));
    addFace(Vector3( 0,  0,  1), Vector3( x,  y,  z), Vector3(-x,  y,  z), Vector3(-x, -y,  z), Vector3( x, -y,  z));
    addFace(Vector3( 1,  0,  0), Vector3( x,  y, -z), Vector3( x,  y,  z), Vector3( x, -y,  z), Vector3( x, -y, -z));
    addFace(Vector3(-1,  0,  0), Vector3(-x,  y,  z), Vector3(-x,  y, -z), Vector3(-x, -y, -z), Vector3(-x, -y,  z));
    addFace(Vector3( 0,  1,  0), Vector3(-x,  y,  z), Vector3( x,  y,  z), Vector3( x,  y, -z), Vector3(-x,  y, -z));
    addFace(Vector3( 0, -1,  0), Vector3(-x, -y, -z), Vector3( x, -y, -z), Vector3( x, -y,  z), Vector3(-x, -y,  z));

    return createMeshFromData(name, matUUID, verts, indices);
}

//------------------------------------------------------------------------------

MeshPtr ReflectionProbeApp::buildCylinderMesh(const String &name, const Tiny3D::UUID &matUUID, Real radius, Real height, uint32_t slices)
{
    std::vector<Vertex> verts;
    std::vector<uint16_t> indices;

    // 侧面
    for (uint32_t i = 0; i <= slices; ++i)
    {
        const Real u = static_cast<Real>(i) / static_cast<Real>(slices);
        const Real ang = u * Math::TWO_PI;
        const Real cx = std::cos(ang);
        const Real sz = std::sin(ang);
        const Vector3 n(cx, 0.0f, sz);
        verts.push_back({ Vector3(cx * radius, height, sz * radius), n, Vector2(u, 0.0f) });
        verts.push_back({ Vector3(cx * radius, 0.0f,   sz * radius), n, Vector2(u, 1.0f) });
    }
    for (uint32_t i = 0; i < slices; ++i)
    {
        const uint16_t b = static_cast<uint16_t>(i * 2u);
        indices.push_back(b + 0); indices.push_back(b + 2); indices.push_back(b + 1);
        indices.push_back(b + 2); indices.push_back(b + 3); indices.push_back(b + 1);
    }

    // 顶盖
    const uint16_t topCenter = static_cast<uint16_t>(verts.size());
    verts.push_back({ Vector3(0.0f, height, 0.0f), Vector3(0, 1, 0), Vector2(0.5f, 0.5f) });
    for (uint32_t i = 0; i <= slices; ++i)
    {
        const Real ang = (static_cast<Real>(i) / static_cast<Real>(slices)) * Math::TWO_PI;
        const Real cx = std::cos(ang);
        const Real sz = std::sin(ang);
        verts.push_back({ Vector3(cx * radius, height, sz * radius), Vector3(0, 1, 0), Vector2(0.5f + 0.5f * cx, 0.5f + 0.5f * sz) });
    }
    for (uint32_t i = 0; i < slices; ++i)
    {
        indices.push_back(topCenter);
        indices.push_back(static_cast<uint16_t>(topCenter + 1u + i + 1u));
        indices.push_back(static_cast<uint16_t>(topCenter + 1u + i));
    }

    // 底盖
    const uint16_t botCenter = static_cast<uint16_t>(verts.size());
    verts.push_back({ Vector3(0.0f, 0.0f, 0.0f), Vector3(0, -1, 0), Vector2(0.5f, 0.5f) });
    for (uint32_t i = 0; i <= slices; ++i)
    {
        const Real ang = (static_cast<Real>(i) / static_cast<Real>(slices)) * Math::TWO_PI;
        const Real cx = std::cos(ang);
        const Real sz = std::sin(ang);
        verts.push_back({ Vector3(cx * radius, 0.0f, sz * radius), Vector3(0, -1, 0), Vector2(0.5f + 0.5f * cx, 0.5f + 0.5f * sz) });
    }
    for (uint32_t i = 0; i < slices; ++i)
    {
        indices.push_back(botCenter);
        indices.push_back(static_cast<uint16_t>(botCenter + 1u + i));
        indices.push_back(static_cast<uint16_t>(botCenter + 1u + i + 1u));
    }

    return createMeshFromData(name, matUUID, verts, indices);
}

//------------------------------------------------------------------------------

MeshPtr ReflectionProbeApp::buildSphereMesh(const String &name, const Tiny3D::UUID &matUUID, Real radius, uint32_t stacks, uint32_t slices)
{
    std::vector<Vertex> verts;
    std::vector<uint16_t> indices;

    for (uint32_t iy = 0; iy <= stacks; ++iy)
    {
        const Real v = static_cast<Real>(iy) / static_cast<Real>(stacks);
        const Real phi = v * Math::PI;
        const Real sinPhi = std::sin(phi);
        const Real cosPhi = std::cos(phi);

        for (uint32_t ix = 0; ix <= slices; ++ix)
        {
            const Real u = static_cast<Real>(ix) / static_cast<Real>(slices);
            const Real theta = u * Math::TWO_PI;
            const Vector3 n(sinPhi * std::cos(theta), cosPhi, sinPhi * std::sin(theta));
            verts.push_back({ n * radius, n, Vector2(u, v) });
        }
    }

    const uint32_t ring = slices + 1u;
    for (uint32_t iy = 0; iy < stacks; ++iy)
    {
        for (uint32_t ix = 0; ix < slices; ++ix)
        {
            const uint16_t a = static_cast<uint16_t>(iy * ring + ix);
            const uint16_t b = static_cast<uint16_t>(a + 1u);
            const uint16_t c = static_cast<uint16_t>((iy + 1u) * ring + ix);
            const uint16_t d = static_cast<uint16_t>(c + 1u);
            indices.push_back(a); indices.push_back(b); indices.push_back(c);
            indices.push_back(b); indices.push_back(d); indices.push_back(c);
        }
    }

    return createMeshFromData(name, matUUID, verts, indices);
}

//------------------------------------------------------------------------------

MeshPtr ReflectionProbeApp::buildTorusMesh(const String &name, const Tiny3D::UUID &matUUID, Real majorR, Real minorR, uint32_t segU, uint32_t segV)
{
    std::vector<Vertex> verts;
    std::vector<uint16_t> indices;

    for (uint32_t iu = 0; iu <= segU; ++iu)
    {
        const Real u = static_cast<Real>(iu) / static_cast<Real>(segU);
        const Real theta = u * Math::TWO_PI;
        const Real ct = std::cos(theta);
        const Real st = std::sin(theta);

        for (uint32_t iv = 0; iv <= segV; ++iv)
        {
            const Real v = static_cast<Real>(iv) / static_cast<Real>(segV);
            const Real phi = v * Math::TWO_PI;
            const Real cp = std::cos(phi);
            const Real sp = std::sin(phi);

            const Real r = majorR + minorR * cp;
            const Vector3 pos(r * ct, minorR * sp, r * st);
            const Vector3 n(cp * ct, sp, cp * st);
            verts.push_back({ pos, n, Vector2(u, v) });
        }
    }

    const uint32_t ring = segV + 1u;
    for (uint32_t iu = 0; iu < segU; ++iu)
    {
        for (uint32_t iv = 0; iv < segV; ++iv)
        {
            const uint16_t a = static_cast<uint16_t>(iu * ring + iv);
            const uint16_t b = static_cast<uint16_t>((iu + 1u) * ring + iv);
            const uint16_t c = static_cast<uint16_t>(a + 1u);
            const uint16_t d = static_cast<uint16_t>(b + 1u);
            indices.push_back(a); indices.push_back(c); indices.push_back(b);
            indices.push_back(b); indices.push_back(c); indices.push_back(d);
        }
    }

    return createMeshFromData(name, matUUID, verts, indices);
}

//------------------------------------------------------------------------------

MeshPtr ReflectionProbeApp::buildRoundedCarBodyMesh(const String &name, const Tiny3D::UUID &matUUID)
{
    // 使用平滑双曲面超椭球跑车主体（沿车长 z∈[-2.25, 2.25]、车宽 x∈[-0.98, 0.98]），
    // 确保车身各朝向具有连续平滑的法线分布，从而完整展现反射探针与低分辨率漫反射环境光
    const uint32_t segZ = 28u;
    const uint32_t segA = 32u;
    std::vector<Vertex> verts;
    std::vector<uint16_t> indices;

    auto evalCarPoint = [](Real tZ, Real angle) -> Vector3
    {
        // tZ in [-1, 1] 沿车尾(-1)到车头(+1)
        const Real z = tZ * 2.22f;
        const Real endTaper = std::sqrt(std::max<Real>(0.02f, 1.0f - tZ * tZ * 0.94f));
        const Real halfW = (0.98f - 0.10f * std::max<Real>(0.0f, tZ)) * endTaper;
        // 车顶弧线：尾部略高、中部最丰满、车头低伏流线
        const Real deckH = 0.34f + (0.62f - 0.18f * tZ) * endTaper;
        const Real bellyH = 0.30f;

        const Real ca = std::cos(angle);
        const Real sa = std::sin(angle);
        // 超椭圆剖面（方圆过渡），让车身既有跑车肩线又有光滑圆角反射面
        const Real sx = (ca >= 0.0f ? 1.0f : -1.0f) * std::pow(std::abs(ca), 0.72f);
        const Real sy = (sa >= 0.0f ? 1.0f : -1.0f) * std::pow(std::abs(sa), 0.72f);

        const Real x = sx * halfW;
        const Real y = bellyH + (sy >= 0.0f ? sy * deckH : sy * 0.10f);
        return Vector3(x, y, z);
    };

    for (uint32_t iz = 0; iz <= segZ; ++iz)
    {
        const Real v = static_cast<Real>(iz) / static_cast<Real>(segZ);
        const Real tZ = -1.0f + 2.0f * v;
        for (uint32_t ia = 0; ia <= segA; ++ia)
        {
            const Real u = static_cast<Real>(ia) / static_cast<Real>(segA);
            const Real angle = u * Math::TWO_PI;
            const Vector3 p = evalCarPoint(tZ, angle);

            // 数值偏导求平滑外法线
            const Real epsZ = 0.02f;
            const Real epsA = 0.02f;
            const Vector3 pZ0 = evalCarPoint(std::max<Real>(-0.995f, tZ - epsZ), angle);
            const Vector3 pZ1 = evalCarPoint(std::min<Real>( 0.995f, tZ + epsZ), angle);
            const Vector3 pA0 = evalCarPoint(tZ, angle - epsA);
            const Vector3 pA1 = evalCarPoint(tZ, angle + epsA);
            Vector3 dZ = pZ1 - pZ0;
            Vector3 dA = pA1 - pA0;
            Vector3 n = dA.cross(dZ);
            if (n.length2() < 1e-6f)
            {
                n = Vector3(0.0f, 0.0f, tZ >= 0.0f ? 1.0f : -1.0f);
            }
            else
            {
                n.normalize();
            }

            // UV.x 按车身横向映射（便于双白赛车条纹沿引擎盖和车顶居中）
            const Real uvX = 0.5f + p.x() / 2.0f;
            verts.push_back({ p, n, Vector2(uvX, v) });
        }
    }

    const uint32_t ring = segA + 1u;
    for (uint32_t iz = 0; iz < segZ; ++iz)
    {
        for (uint32_t ia = 0; ia < segA; ++ia)
        {
            const uint16_t a = static_cast<uint16_t>(iz * ring + ia);
            const uint16_t b = static_cast<uint16_t>(a + 1u);
            const uint16_t c = static_cast<uint16_t>((iz + 1u) * ring + ia);
            const uint16_t d = static_cast<uint16_t>(c + 1u);
            indices.push_back(a); indices.push_back(b); indices.push_back(c);
            indices.push_back(b); indices.push_back(d); indices.push_back(c);
        }
    }

    // 前后端闭合圆角封口（消除车头/车尾开口漏面，同时让法线平滑过渡至 ±Z）
    auto appendEndCap = [&](Real tZEnd, bool isFront)
    {
        const Real zBase = tZEnd * 2.22f;
        const Real zSign = isFront ? 1.0f : -1.0f;
        const Real vTex = isFront ? 1.0f : 0.0f;

        const Vector3 pTop = evalCarPoint(tZEnd, Math::HALF_PI);
        const Vector3 pBot = evalCarPoint(tZEnd, Math::HALF_PI * 3.0f);
        const Vector3 centerBase(0.0f, 0.5f * (pTop.y() + pBot.y()), zBase);

        constexpr uint32_t kCapRings = 2u;
        const Real ringScale[kCapRings] = { 1.0f, 0.55f };
        const Real ringBulge[kCapRings] = { 0.0f, 0.025f };
        const Real centerBulge = 0.038f;

        const uint16_t baseVertex = static_cast<uint16_t>(verts.size());
        for (uint32_t ir = 0; ir < kCapRings; ++ir)
        {
            const Real s = ringScale[ir];
            const Real z = zBase + zSign * ringBulge[ir];
            for (uint32_t ia = 0; ia <= segA; ++ia)
            {
                const Real u = static_cast<Real>(ia) / static_cast<Real>(segA);
                const Real angle = u * Math::TWO_PI;
                const Vector3 edgeP = evalCarPoint(tZEnd, angle);
                const Vector3 radial = edgeP - centerBase;
                const Vector3 pos(centerBase.x() + radial.x() * s, centerBase.y() + radial.y() * s, z);

                Vector3 n(radial.x(), radial.y(), 0.0f);
                if (n.length2() > 1e-6f)
                {
                    n.normalize();
                }
                const Real axialWeight = (ir == 0u) ? 0.65f : 0.90f;
                n = n * (1.0f - axialWeight) + Vector3(0.0f, 0.0f, zSign) * axialWeight;
                n.normalize();

                const Real uvX = 0.5f + pos.x() / 2.0f;
                verts.push_back({ pos, n, Vector2(uvX, vTex) });
            }
        }

        for (uint32_t ia = 0; ia < segA; ++ia)
        {
            const uint16_t r0a = static_cast<uint16_t>(baseVertex + ia);
            const uint16_t r0b = static_cast<uint16_t>(r0a + 1u);
            const uint16_t r1a = static_cast<uint16_t>(baseVertex + ring + ia);
            const uint16_t r1b = static_cast<uint16_t>(r1a + 1u);
            if (isFront)
            {
                indices.push_back(r0a); indices.push_back(r0b); indices.push_back(r1a);
                indices.push_back(r0b); indices.push_back(r1b); indices.push_back(r1a);
            }
            else
            {
                indices.push_back(r0a); indices.push_back(r1a); indices.push_back(r0b);
                indices.push_back(r0b); indices.push_back(r1a); indices.push_back(r1b);
            }
        }

        const uint16_t centerIdx = static_cast<uint16_t>(verts.size());
        verts.push_back({ Vector3(centerBase.x(), centerBase.y(), zBase + zSign * centerBulge),
            Vector3(0.0f, 0.0f, zSign), Vector2(0.5f, vTex) });

        const uint16_t innerRingStart = static_cast<uint16_t>(baseVertex + ring);
        for (uint32_t ia = 0; ia < segA; ++ia)
        {
            const uint16_t v0 = static_cast<uint16_t>(innerRingStart + ia);
            const uint16_t v1 = static_cast<uint16_t>(innerRingStart + ia + 1u);
            if (isFront)
            {
                indices.push_back(centerIdx); indices.push_back(v0); indices.push_back(v1);
            }
            else
            {
                indices.push_back(centerIdx); indices.push_back(v1); indices.push_back(v0);
            }
        }
    };

    appendEndCap(-1.0f, false);
    appendEndCap( 1.0f, true);

    return createMeshFromData(name, matUUID, verts, indices);
}

//------------------------------------------------------------------------------

Transform3DPtr ReflectionProbeApp::attachMesh(Transform3D *parent, const String &name, const Vector3 &localPos,
    Mesh *mesh, const std::vector<Vertex> &verts, uint32_t cameraMask, const Quaternion &rot)
{
    GameObjectPtr go = GameObject::create(name);
    go->setCameraMask(cameraMask);
    Transform3DPtr xform = go->addComponent<Transform3D>();
    xform->setPosition(localPos);
    xform->setOrientation(rot);
    parent->addChild(xform);

    GeometryPtr geom = go->addComponent<Geometry>();
    geom->setMeshObject(mesh, mesh->getSubMesh(kSubMeshName));

    AabbBoundPtr bound = go->addComponent<AabbBound>();
    if (!verts.empty())
    {
        Real minX = verts[0].position.x(), maxX = minX;
        Real minY = verts[0].position.y(), maxY = minY;
        Real minZ = verts[0].position.z(), maxZ = minZ;
        for (const auto &v : verts)
        {
            minX = std::min(minX, v.position.x()); maxX = std::max(maxX, v.position.x());
            minY = std::min(minY, v.position.y()); maxY = std::max(maxY, v.position.y());
            minZ = std::min(minZ, v.position.z()); maxZ = std::max(maxZ, v.position.z());
        }
        bound->setParams(minX - 0.1f, maxX + 0.1f, minY - 0.1f, maxY + 0.1f, minZ - 0.1f, maxZ + 0.1f);
    }
    return xform;
}

//------------------------------------------------------------------------------

void ReflectionProbeApp::onRender()
{
    ++mFrameCount;
    if (mSelfCheckEnqueued || mFrameCount < 3u)
    {
        return;
    }
    if (mProbeEnabled && (mSyncBehaviour == nullptr || mSyncBehaviour->getSyncCount() == 0u))
    {
        return;
    }

    runSelfCheckBlitsAndReadbacks();
    mSelfCheckEnqueued = true;
}

//------------------------------------------------------------------------------

void ReflectionProbeApp::onPostRender()
{
    if (!mSelfCheckEnqueued || mSelfCheckCompleted)
    {
        return;
    }

    verifySelfCheckReadbacks();
    mSelfCheckCompleted = true;

    T3D_LOG_INFO(LOG_TAG_APP,
        "ReflectionProbeApp : G-14 self-check summary -> PASS=%u, FAIL=%u, SKIP=%u",
        mPassCount, mFailCount, mSkipCount);
    T3D_ASSERT(mFailCount == 0u);
}

//------------------------------------------------------------------------------

void ReflectionProbeApp::runSelfCheckBlitsAndReadbacks()
{
    auto recordCheck = [this](const char *label, bool ok)
    {
        if (ok)
        {
            ++mPassCount;
            T3D_LOG_INFO(LOG_TAG_APP, "ReflectionProbeApp : [PASS] %s", label);
        }
        else
        {
            ++mFailCount;
            T3D_LOG_ERROR(LOG_TAG_APP, "ReflectionProbeApp : [FAIL] %s", label);
        }
    };

    if (!T3D_AGENT.getRenderCapabilities().supportsReadback)
    {
        ++mSkipCount;
        T3D_LOG_INFO(LOG_TAG_APP, "ReflectionProbeApp : [SKIP] GPU readback unavailable on current backend");
        return;
    }

    // 1. 负向契约检查（子资源越界、层数不匹配、kImmutable 目标、同资源缩放、普通 Cubemap 作缩放目标）
    if (mCheckSrcCube != nullptr && mCheckScaledCube != nullptr && mCheckImmutableCube != nullptr)
    {
        const TResult rOutMip = mCheckSrcCube->blitTo(mCheckScaledCube.get(), Vector3::ZERO, Vector3::ZERO, Vector3::ZERO,
            TextureSubresource::mip(5), TextureSubresource::mip(0));
        const TResult rOutSlice = mCheckSrcCube->blitTo(mCheckScaledCube.get(), Vector3::ZERO, Vector3::ZERO, Vector3::ZERO,
            TextureSubresource::slice(6, 0), TextureSubresource::slice(0, 0));
        const TResult rSliceMismatch = mCheckSrcCube->blitTo(mCheckScaledCube.get(), Vector3::ZERO, Vector3::ZERO, Vector3::ZERO,
            TextureSubresource::slice(0, 0), TextureSubresource{0, 1, 0, 6});
        const TResult rImmutable = mCheckSrcCube->blitTo(mCheckImmutableCube.get());
        const TResult rSameTex = mCheckScaledCube->blitTo(mCheckScaledCube.get());
        const TResult rNegOffset = mCheckSrcCube->blitTo(mCheckScaledCube.get(), Vector3(-1, 0, 0), Vector3::ZERO, Vector3::ZERO);

        recordCheck("Neg: Cube blit invalid mip/slice/mismatch/immutable/self/negative rejected",
            T3D_FAILED(rOutMip) && T3D_FAILED(rOutSlice) && T3D_FAILED(rSliceMismatch)
            && T3D_FAILED(rImmutable) && T3D_FAILED(rSameTex) && T3D_FAILED(rNegOffset));
    }

    // 2. 整张 6 面 Cube 缩放 blit：64² (kStatic Cubemap) -> 16² (Cube RenderTexture, RGBA8)
    if (mCheckSrcCube != nullptr && mCheckScaledCube != nullptr)
    {
        const TResult ret = mCheckSrcCube->blitTo(mCheckScaledCube.get());
        recordCheck("Cube full 6-face scaled blit (64x64 -> 16x16 RGBA8) enqueued", T3D_SUCCEEDED(ret));
        if (T3D_SUCCEEDED(ret))
        {
            for (uint32_t f = 0; f < 6u; ++f)
            {
                ReadbackRegion r;
                r.mipLevel = 0;
                r.arraySlice = f;
                mScaledFaceHandles[f] = mCheckScaledCube->map(r);
            }
        }
    }

    // 3. 单面指定缩放 blit：先用统一底色填充 mCheckSingleFaceCube，再仅把源 face 4 (+Z 青) 缩放到目标 face 2 (+Y)
    if (mCheckSrcCube != nullptr && mCheckSingleFaceCube != nullptr)
    {
        std::vector<uint8_t> initFace(8u * 8u * 4u, 0x18u);
        for (uint32_t f = 0; f < 6u; ++f)
        {
            mCheckSingleFaceCube->update(0, f, TextureBox{}, initFace.data(), 8u * 4u, 0);
        }
        const TResult ret = mCheckSrcCube->blitTo(mCheckSingleFaceCube.get(),
            Vector3::ZERO, Vector3::ZERO, Vector3::ZERO,
            TextureSubresource::slice(4u, 0u), TextureSubresource::slice(2u, 0u));
        recordCheck("Cube single-face scaled blit (src face 4 -> dst face 2, 64 -> 8) enqueued", T3D_SUCCEEDED(ret));
        if (T3D_SUCCEEDED(ret))
        {
            ReadbackRegion rWritten; rWritten.mipLevel = 0; rWritten.arraySlice = 2;
            ReadbackRegion rUntouched; rUntouched.mipLevel = 0; rUntouched.arraySlice = 0;
            mSingleFaceHandle = mCheckSingleFaceCube->map(rWritten);
            mSingleFaceUntouchedHandle = mCheckSingleFaceCube->map(rUntouched);
        }
    }

    // 4. 整张 6 面跨格式缩放 blit：64² RGBA8 -> 16² RGBA16F
    if (mCheckSrcCube != nullptr && mCheckCrossFmtCube != nullptr)
    {
        const TResult ret = mCheckSrcCube->blitTo(mCheckCrossFmtCube.get());
        recordCheck("Cube 6-face cross-format scaled blit (RGBA8 64 -> RGBA16F 16) enqueued", T3D_SUCCEEDED(ret));
        if (T3D_SUCCEEDED(ret))
        {
            for (uint32_t f = 0; f < 6u; ++f)
            {
                ReadbackRegion r;
                r.mipLevel = 0;
                r.arraySlice = f;
                mCrossFmtFaceHandles[f] = mCheckCrossFmtCube->map(r);
            }
        }
    }
    else
    {
        ++mSkipCount;
        T3D_LOG_INFO(LOG_TAG_APP, "ReflectionProbeApp : [SKIP] RGBA16F cross-format cube blit (format unsupported)");
    }

    // 5. 实时反射探针低分辨率环境光 Cube 6 面读回（确认场景探针 6 个面均已非空且随四面彩色墙有区分度）
    if (mProbeEnabled && mProbeIrradCube != nullptr)
    {
        for (uint32_t f = 0; f < 6u; ++f)
        {
            ReadbackRegion r;
            r.mipLevel = 0;
            r.arraySlice = f;
            mIrradFaceHandles[f] = mProbeIrradCube->map(r);
        }
    }
}

//------------------------------------------------------------------------------

void ReflectionProbeApp::verifySelfCheckReadbacks()
{
    auto recordCheck = [this](const char *label, bool ok)
    {
        if (ok)
        {
            ++mPassCount;
            T3D_LOG_INFO(LOG_TAG_APP, "ReflectionProbeApp : [PASS] %s", label);
        }
        else
        {
            ++mFailCount;
            T3D_LOG_ERROR(LOG_TAG_APP, "ReflectionProbeApp : [FAIL] %s", label);
        }
    };

    // 1. 校验 64² -> 16² 6 面缩放结果（中心像素逐面核对，容忍 ±2 线性过滤舍入）
    if (mCheckScaledCube != nullptr && mScaledFaceHandles[0].isValid())
    {
        bool allFacesOk = true;
        for (uint32_t f = 0; f < 6u; ++f)
        {
            Buffer buf;
            const TResult ret = mCheckScaledCube->unmap(mScaledFaceHandles[f], buf);
            mScaledFaceHandles[f] = ReadbackHandle::invalid();
            bool faceOk = T3D_SUCCEEDED(ret) && buf.Data != nullptr && buf.DataSize >= 16u * 16u * 4u;
            if (faceOk)
            {
                // 取中心 12x12（避开极边缘跨面无缝混合）检查颜色匹配
                for (uint32_t y = 2u; y < 14u && faceOk; ++y)
                {
                    for (uint32_t x = 2u; x < 14u && faceOk; ++x)
                    {
                        const uint8_t *px = buf.Data + (y * 16u + x) * 4u;
                        for (int c = 0; c < 4; ++c)
                        {
                            const int diff = std::abs(static_cast<int>(px[c]) - static_cast<int>(kFaceTestColors[f][c]));
                            if (diff > 2)
                            {
                                T3D_LOG_ERROR(LOG_TAG_APP,
                                    "ReflectionProbeApp : scaled 6-face blit mismatch face=%u (%s) at (%u,%u) got=(%u,%u,%u,%u) exp=(%u,%u,%u,%u)",
                                    f, kCubeFaces[f].name, x, y,
                                    px[0], px[1], px[2], px[3],
                                    kFaceTestColors[f][0], kFaceTestColors[f][1], kFaceTestColors[f][2], kFaceTestColors[f][3]);
                                faceOk = false;
                                break;
                            }
                        }
                    }
                }
            }
            else
            {
                T3D_LOG_ERROR(LOG_TAG_APP,
                    "ReflectionProbeApp : scaled 6-face unmap failed face=%u ret=%d size=%zu",
                    f, static_cast<int>(ret), buf.DataSize);
            }
            buf.release();
            if (!faceOk)
            {
                allFacesOk = false;
            }
        }
        recordCheck("Readback: Cube 6-face scaled blit (64 -> 16 RGBA8) all 6 faces exact", allFacesOk);
    }

    // 2. 校验单面指定缩放 blit（face 2 写入源 face 4 的青色，face 0 保持原底色 0x18 不受污染）
    if (mCheckSingleFaceCube != nullptr && mSingleFaceHandle.isValid() && mSingleFaceUntouchedHandle.isValid())
    {
        Buffer bufWritten, bufUntouched;
        const TResult r1 = mCheckSingleFaceCube->unmap(mSingleFaceHandle, bufWritten);
        const TResult r2 = mCheckSingleFaceCube->unmap(mSingleFaceUntouchedHandle, bufUntouched);
        mSingleFaceHandle = ReadbackHandle::invalid();
        mSingleFaceUntouchedHandle = ReadbackHandle::invalid();

        bool okWritten = T3D_SUCCEEDED(r1) && bufWritten.Data != nullptr && bufWritten.DataSize >= 8u * 8u * 4u;
        if (okWritten)
        {
            const uint8_t *px = bufWritten.Data + (4u * 8u + 4u) * 4u;
            for (int c = 0; c < 4; ++c)
            {
                if (std::abs(static_cast<int>(px[c]) - static_cast<int>(kFaceTestColors[4][c])) > 2)
                {
                    T3D_LOG_ERROR(LOG_TAG_APP,
                        "ReflectionProbeApp : single-face written mismatch got=(%u,%u,%u,%u) exp=(%u,%u,%u,%u)",
                        px[0], px[1], px[2], px[3],
                        kFaceTestColors[4][0], kFaceTestColors[4][1], kFaceTestColors[4][2], kFaceTestColors[4][3]);
                    okWritten = false;
                    break;
                }
            }
        }
        else
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "ReflectionProbeApp : single-face written unmap failed ret=%d size=%zu",
                static_cast<int>(r1), bufWritten.DataSize);
        }

        bool okUntouched = T3D_SUCCEEDED(r2) && bufUntouched.Data != nullptr && bufUntouched.DataSize >= 8u * 8u * 4u;
        if (okUntouched)
        {
            const uint8_t *px = bufUntouched.Data + (4u * 8u + 4u) * 4u;
            for (int c = 0; c < 4; ++c)
            {
                if (px[c] != 0x18u)
                {
                    T3D_LOG_ERROR(LOG_TAG_APP,
                        "ReflectionProbeApp : single-face untouched mismatch got=(%u,%u,%u,%u) exp=(24,24,24,24)",
                        px[0], px[1], px[2], px[3]);
                    okUntouched = false;
                    break;
                }
            }
        }
        else
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "ReflectionProbeApp : single-face untouched unmap failed ret=%d size=%zu",
                static_cast<int>(r2), bufUntouched.DataSize);
        }

        bufWritten.release();
        bufUntouched.release();
        recordCheck("Readback: Cube single-face scaled blit wrote target face 2 without contaminating face 0",
            okWritten && okUntouched);
    }

    // 3. 校验跨格式缩放 blit (RGBA8 -> RGBA16F)
    if (mCheckCrossFmtCube != nullptr && mCrossFmtFaceHandles[0].isValid())
    {
        bool allFacesOk = true;
        for (uint32_t f = 0; f < 6u; ++f)
        {
            Buffer buf;
            const TResult ret = mCheckCrossFmtCube->unmap(mCrossFmtFaceHandles[f], buf);
            mCrossFmtFaceHandles[f] = ReadbackHandle::invalid();
            bool faceOk = T3D_SUCCEEDED(ret) && buf.Data != nullptr && buf.DataSize >= 16u * 16u * 8u;
            if (faceOk)
            {
                const uint16_t *px = reinterpret_cast<const uint16_t *>(buf.Data + (8u * 16u + 8u) * 8u);
                for (int c = 0; c < 4; ++c)
                {
                    const float actual = halfToFloat(px[c]);
                    const float expected = static_cast<float>(kFaceTestColors[f][c]) / 255.0f;
                    if (std::fabs(actual - expected) > 0.02f)
                    {
                        faceOk = false;
                        break;
                    }
                }
            }
            buf.release();
            if (!faceOk)
            {
                allFacesOk = false;
                T3D_LOG_ERROR(LOG_TAG_APP, "ReflectionProbeApp : cross-format RGBA16F cube blit mismatch on face %u !", f);
            }
        }
        recordCheck("Readback: Cube 6-face cross-format scaled blit (RGBA8 -> RGBA16F) all 6 faces match", allFacesOk);
    }

    // 4. 校验实时探针漫反射环境 Cube（16²）6 面均已正常填充且 +X 偏蓝、-X 偏红
    if (mProbeEnabled && mProbeIrradCube != nullptr && mIrradFaceHandles[0].isValid())
    {
        float avgR[6] = {}, avgG[6] = {}, avgB[6] = {};
        bool allValid = true;
        for (uint32_t f = 0; f < 6u; ++f)
        {
            Buffer buf;
            const TResult ret = mProbeIrradCube->unmap(mIrradFaceHandles[f], buf);
            mIrradFaceHandles[f] = ReadbackHandle::invalid();
            if (T3D_FAILED(ret) || buf.Data == nullptr || buf.DataSize < kIrradSize * kIrradSize * 4u)
            {
                allValid = false;
            }
            else
            {
                double sr = 0.0, sg = 0.0, sb = 0.0;
                const uint32_t n = kIrradSize * kIrradSize;
                for (uint32_t p = 0; p < n; ++p)
                {
                    sr += buf.Data[p * 4u + 0u];
                    sg += buf.Data[p * 4u + 1u];
                    sb += buf.Data[p * 4u + 2u];
                }
                avgR[f] = static_cast<float>(sr / n);
                avgG[f] = static_cast<float>(sg / n);
                avgB[f] = static_cast<float>(sb / n);
                if (avgR[f] + avgG[f] + avgB[f] < 10.0f)
                {
                    allValid = false;
                }
            }
            buf.release();
        }

        // 校验四面彩色主题墙在实时低分辨率漫反射 Cube 上的方向区分度：
        // +X 钴蓝（B > R）、-X 暖红（R > B）、+Z 琥珀金（R > B）、-Z 翡翠青（G > R）
        const bool orientationOk = allValid
            && (avgB[0] > avgR[0] + 15.0f)
            && (avgR[1] > avgB[1] + 15.0f)
            && (avgR[4] > avgB[4] + 8.0f)
            && (avgG[5] > avgR[5] + 10.0f);
        T3D_LOG_INFO(LOG_TAG_APP,
            "ReflectionProbeApp : live probe irrad avg RGB -> +X(%.0f,%.0f,%.0f) -X(%.0f,%.0f,%.0f) +Y(%.0f,%.0f,%.0f) -Y(%.0f,%.0f,%.0f) +Z(%.0f,%.0f,%.0f) -Z(%.0f,%.0f,%.0f)",
            avgR[0], avgG[0], avgB[0], avgR[1], avgG[1], avgB[1],
            avgR[2], avgG[2], avgB[2], avgR[3], avgG[3], avgB[3],
            avgR[4], avgG[4], avgB[4], avgR[5], avgG[5], avgB[5]);
        recordCheck("Readback: Live probe irrad Cube 6 faces non-black & +X blue / -X red orientation correct", orientationOk);
    }
}
