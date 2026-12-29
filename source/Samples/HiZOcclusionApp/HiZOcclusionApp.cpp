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

#include "HiZOcclusionApp.h"
#include "HiZOcclusionShaders.h"

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace Tiny3D;

#define LOG_TAG_APP     "APP"

namespace
{
    const char *const kSubMeshMain  = "#0";
    const char *const kSubMeshDepth = "#depth";

    // 4x4 已知测试模式（4 个 2x2 块，每块的 min / max / mean 各不相同）
    // 纹理行顺序（y=0..3）：
    //   y=0: [0.10, 0.40 | 0.20, 0.30]
    //   y=1: [0.60, 0.90 | 0.70, 0.80]
    //   y=2: [0.05, 0.50 | 0.25, 0.35]
    //   y=3: [0.55, 0.95 | 0.45, 0.75]
    // 归约至 2x2 精确期望：
    //   Min: (0,0)=0.10, (1,0)=0.20, (0,1)=0.05, (1,1)=0.25
    //   Max: (0,0)=0.90, (1,0)=0.80, (0,1)=0.95, (1,1)=0.75
    //   若错误退化为普通双线性平均，4 块均值分别为 0.50 / 0.50 / 0.5125 / 0.45，误差 > 0.20！
    const float kPattern4x4[16] =
    {
        0.10f, 0.40f, 0.20f, 0.30f,
        0.60f, 0.90f, 0.70f, 0.80f,
        0.05f, 0.50f, 0.25f, 0.35f,
        0.55f, 0.95f, 0.45f, 0.75f,
    };
    const float kExpectedMin2x2[4] = { 0.10f, 0.20f, 0.05f, 0.25f };
    const float kExpectedMax2x2[4] = { 0.90f, 0.80f, 0.95f, 0.75f };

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

    Buffer makeOwnedBuffer(const std::vector<uint8_t> &src)
    {
        return makeOwnedBuffer(src.data(), src.size());
    }

    void writeRGBA(std::vector<uint8_t> &img, uint32_t w, uint32_t x, uint32_t y,
        uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255u)
    {
        const size_t off = (static_cast<size_t>(y) * w + x) * 4u;
        img[off + 0] = r;
        img[off + 1] = g;
        img[off + 2] = b;
        img[off + 3] = a;
    }

    void encodeBC3SolidBlock(uint8_t dst[16], uint8_t r, uint8_t g, uint8_t b, uint8_t a)
    {
        dst[0] = a;
        dst[1] = a;
        for (int i = 2; i < 8; ++i) { dst[i] = 0; }
        const uint16_t c565 = static_cast<uint16_t>(
            ((static_cast<uint16_t>(r >> 3) & 0x1Fu) << 11)
            | ((static_cast<uint16_t>(g >> 2) & 0x3Fu) << 5)
            | (static_cast<uint16_t>(b >> 3) & 0x1Fu));
        dst[8]  = static_cast<uint8_t>(c565 & 0xFFu);
        dst[9]  = static_cast<uint8_t>((c565 >> 8) & 0xFFu);
        dst[10] = dst[8];
        dst[11] = dst[9];
        dst[12] = 0; dst[13] = 0; dst[14] = 0; dst[15] = 0;
    }

    size_t countByteMismatches(const uint8_t *actual, size_t actualSize, const std::vector<uint8_t> &expected)
    {
        if (actual == nullptr || actualSize < expected.size())
        {
            return expected.size();
        }
        size_t bad = 0;
        for (size_t i = 0; i < expected.size(); ++i)
        {
            if (actual[i] != expected[i])
            {
                ++bad;
            }
        }
        return bad;
    }

    SamplerDesc makeClampLinearDesc(SamplerReductionMode reduction, bool mipPoint = true)
    {
        SamplerDesc d;
        d.MinFilter = FilterOptions::kLinear;
        d.MagFilter = FilterOptions::kLinear;
        d.MipFilter = mipPoint ? FilterOptions::kPoint : FilterOptions::kLinear;
        d.AddressU = TextureAddressMode::kClamp;
        d.AddressV = TextureAddressMode::kClamp;
        d.AddressW = TextureAddressMode::kClamp;
        d.ReductionMode = reduction;
        return d;
    }
}

HiZOcclusionApp theApp;

//------------------------------------------------------------------------------

HiZOcclusionApp::HiZOcclusionApp()
{
}

HiZOcclusionApp::~HiZOcclusionApp()
{
}

//------------------------------------------------------------------------------

TResult HiZOcclusionApp::applicationDidFinishLaunching(int32_t argc, char *argv[])
{
    for (int32_t i = 1; i < argc; ++i)
    {
        if (argv[i] == nullptr)
        {
            continue;
        }
        const String arg(argv[i]);
        if (arg == "--force-sw-reduce")
        {
            mForceSWReduction = true;
        }
        else if (arg == "--force-fallback")
        {
            mForceFallbackSurface = true;
        }
    }

    ScenePtr scene = T3D_SCENE_MGR.createScene("HarborHiZPier");
    scene->init();
    T3D_SCENE_MGR.setCurrentScene(scene);

    scene->getRootGameObject()->setCameraMask(kAllLayerMasks);

    GameObjectPtr rootObj = GameObject::create("HarborRoot");
    rootObj->setCameraMask(kAllLayerMasks);
    Transform3DPtr root = rootObj->addComponent<Transform3D>();
    scene->getRootTransform()->addChild(root);

    // 1. 按当前能力与路径按需创建自定义着色器（避免未使用的 Shader 处于未加载态在退出时打警告）
    mUseHardwareMinMax   = !mForceSWReduction && T3D_AGENT.getRenderCapabilities().supportsSamplerMinMax;
    mLinearDepthShader   = createHiZOcclusionShader(HiZShaderKind::kLinearDepth, false, false);
    if (mUseHardwareMinMax)
    {
        mHiZReduceHWShader = createHiZOcclusionShader(HiZShaderKind::kHiZReduceHW, true, true);
    }
    else
    {
        mHiZReduceSWShader = createHiZOcclusionShader(HiZShaderKind::kHiZReduceSW, true, true);
    }
    if (!mForceFallbackSurface)
    {
        mHarborSurfaceShader = createHiZOcclusionShader(HiZShaderKind::kHarborSurface, false, false);
    }
    mDroneBeaconShader   = createHiZOcclusionShader(HiZShaderKind::kDroneBeacon, false, false);
    mMonitorBoardShader  = createHiZOcclusionShader(HiZShaderKind::kMonitorBoard, true, false);
    if (mHarborSurfaceShader == nullptr)
    {
        mFallbackShader = createHiZOcclusionShader(HiZShaderKind::kSurfaceFallback, false, false);
    }

    // 2. 创建共享线性深度材质
    if (mLinearDepthShader != nullptr)
    {
        mLinearDepthMat = T3D_MATERIAL_MGR.createMaterial("HarborLinearDepthMat", mLinearDepthShader.get());
        mLinearDepthMat->setVector("gDepthRange", Vector4(kDepthNear, kDepthFar, 0.0f, 0.0f));
        mMaterials.push_back(mLinearDepthMat);
    }

    // 3. 创建 Hi-Z Min/Max 金字塔与双路安防监控大屏纹理
    setupHiZAndMonitorTextures();

    // 4. 创建主相机、安防相机、前置深度相机及 5 级硬件 Min/Max 降采样 Pass
    buildCamerasAndHiZPasses(root.get());

    // 5. 搭建黄昏/夜间港湾货场、集装箱群、龙门吊、哨塔、旋转雷达、航标无人机与监控大屏
    buildHarborScene(root.get());

    // 6. 构建第 3 帧补充 GPU 读回与负向契约自检资源
    buildSelfCheckResources(root.get());

    return T3D_OK;
}

//------------------------------------------------------------------------------

void HiZOcclusionApp::applicationWillTerminate()
{
    mHarborBehaviour = nullptr;
    mMaterials.clear();
    mLinearDepthMat = nullptr;
    mMonitorMat = nullptr;

    mDepthTarget = nullptr;
    mDepthColorRT = nullptr;
    mDepthStencilRT = nullptr;
    for (auto &rt : mHiZMaxMipRTs) { rt = nullptr; }
    for (auto &rt : mHiZMinMipRTs) { rt = nullptr; }
    mHiZMaxSrc = nullptr;
    mHiZMaxDst = nullptr;
    mHiZMinSrc = nullptr;
    mHiZMinDst = nullptr;

    mSecWestTarget = nullptr;
    mSecWestColor = nullptr;
    mSecWestDepth = nullptr;
    mSecEastTarget = nullptr;
    mSecEastColor = nullptr;
    mSecEastDepth = nullptr;
    mMonitorBoardTex = nullptr;

    mCheckMinRT = nullptr;
    mCheckMaxRT = nullptr;
    mCheckPatternTex = nullptr;
    mCheckMinSrc = nullptr;
    mCheckMaxSrc = nullptr;
    mCheckMinOut = nullptr;
    mCheckMaxOut = nullptr;

    mCopy2DSrc = nullptr;
    mCopy2DDst = nullptr;
    mCopyMipSrc = nullptr;
    mCopyMipDst = nullptr;
    mCopySliceSrc = nullptr;
    mCopyArrayDst = nullptr;
    mCopyCubeSrc = nullptr;
    mCopyCubeFaceDst = nullptr;
    mCopyBC3Src = nullptr;
    mCopyBC3Dst = nullptr;
    mCopyImmutableDst = nullptr;
    mCopyFloatDst = nullptr;

    mLinearDepthShader = nullptr;
    mHiZReduceHWShader = nullptr;
    mHiZReduceSWShader = nullptr;
    mHarborSurfaceShader = nullptr;
    mDroneBeaconShader = nullptr;
    mMonitorBoardShader = nullptr;
    mFallbackShader = nullptr;
}

//------------------------------------------------------------------------------

void HiZOcclusionApp::setupHiZAndMonitorTextures()
{
    const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();
    const bool r32fOk = caps.supportsFormat(PixelFormat::E_PF_R32_FLOAT,
        kFormatSupportTexture | kFormatSupportLinearFilter | kFormatSupportRenderTarget);
    const bool rgba8Ok = caps.supportsFormat(PixelFormat::E_PF_R8G8B8A8,
        kFormatSupportTexture | kFormatSupportLinearFilter | kFormatSupportRenderTarget);
    const bool depthOk = caps.supportsFormat(PixelFormat::E_PF_D24_UNORM_S8_UINT,
        kFormatSupportDepthStencil);

    mUseHardwareMinMax = !mForceSWReduction && caps.supportsSamplerMinMax;
    if (!mUseHardwareMinMax)
    {
        T3D_LOG_WARNING(LOG_TAG_APP,
            "HiZOcclusionApp : %s, falling back to 4-tap software Hi-Z reduction !",
            mForceSWReduction ? "--force-sw-reduce enabled" : "RHICapabilities::supportsSamplerMinMax == false");
    }

    const bool reduceShaderOk = mUseHardwareMinMax
        ? (mHiZReduceHWShader != nullptr)
        : (mHiZReduceSWShader != nullptr);
    if (!r32fOk || !rgba8Ok || !depthOk || mLinearDepthShader == nullptr
        || !reduceShaderOk || mHarborSurfaceShader == nullptr)
    {
        T3D_LOG_WARNING(LOG_TAG_APP,
            "HiZOcclusionApp : required R32F/RGBA8/Depth RT or shader unavailable, degrading to fallback surface !");
        if (mFallbackShader == nullptr)
        {
            mFallbackShader = createHiZOcclusionShader(HiZShaderKind::kSurfaceFallback, false, false);
        }
        mHiZEnabled = false;
        return;
    }

    // 1. 前置主视角线性深度 RT (256x256 R32_FLOAT + D24S8)
    mDepthColorRT = T3D_TEXTURE_MGR.createRenderTexture(
        "HarborDepthColorRT", kHiZSize, kHiZSize, PixelFormat::E_PF_R32_FLOAT, 1, 1, 0, true);
    mDepthStencilRT = T3D_TEXTURE_MGR.createRenderTexture(
        "HarborDepthStencilRT", kHiZSize, kHiZSize, PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, false);

    // 2. Hi-Z Max / Min 金字塔（各配 Src 与 Dst 双缓冲以彻底规避全 mip SRV 与单 mip RTV 绑定冲突，
    //    且每帧在实战中由 Texture::copyTo 完成精确子资源同步）
    mHiZMaxSrc = T3D_TEXTURE_MGR.createRenderTexture(
        "HiZMaxSrc", kHiZSize, kHiZSize, PixelFormat::E_PF_R32_FLOAT, kHiZMipCount, 1, 0, true, kCPURead);
    mHiZMaxDst = T3D_TEXTURE_MGR.createRenderTexture(
        "HiZMaxDst", kHiZSize, kHiZSize, PixelFormat::E_PF_R32_FLOAT, kHiZMipCount, 1, 0, true);
    mHiZMinSrc = T3D_TEXTURE_MGR.createRenderTexture(
        "HiZMinSrc", kHiZSize, kHiZSize, PixelFormat::E_PF_R32_FLOAT, kHiZMipCount, 1, 0, true, kCPURead);
    mHiZMinDst = T3D_TEXTURE_MGR.createRenderTexture(
        "HiZMinDst", kHiZSize, kHiZSize, PixelFormat::E_PF_R32_FLOAT, kHiZMipCount, 1, 0, true);

    // 3. 两台码头安防监控相机 RT (256x256 RGBA8) + 指挥中心大屏纹理 (512x256 RGBA8)
    mSecWestColor = T3D_TEXTURE_MGR.createRenderTexture(
        "SecCamWestColor", kSecCamSize, kSecCamSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
    mSecWestDepth = T3D_TEXTURE_MGR.createRenderTexture(
        "SecCamWestDepth", kSecCamSize, kSecCamSize, PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, false);
    mSecEastColor = T3D_TEXTURE_MGR.createRenderTexture(
        "SecCamEastColor", kSecCamSize, kSecCamSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
    mSecEastDepth = T3D_TEXTURE_MGR.createRenderTexture(
        "SecCamEastDepth", kSecCamSize, kSecCamSize, PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, false);
    mMonitorBoardTex = T3D_TEXTURE_MGR.createRenderTexture(
        "MonitorBoardTex", kMonitorW, kMonitorH, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);

    if (mDepthColorRT == nullptr || mDepthStencilRT == nullptr
        || mHiZMaxSrc == nullptr || mHiZMaxDst == nullptr
        || mHiZMinSrc == nullptr || mHiZMinDst == nullptr
        || mSecWestColor == nullptr || mSecEastColor == nullptr || mMonitorBoardTex == nullptr)
    {
        T3D_LOG_WARNING(LOG_TAG_APP, "HiZOcclusionApp : failed to create Hi-Z / monitor render textures !");
        mHiZEnabled = false;
        return;
    }

    // 关键：为 mHiZMaxSrc 绑定硬件 kMax 归约采样器，为 mHiZMinSrc 绑定硬件 kMin 归约采样器！
    if (mUseHardwareMinMax)
    {
        const bool maxOk = mHiZMaxSrc->applySamplerDesc(makeClampLinearDesc(SamplerReductionMode::kMax, true));
        const bool minOk = mHiZMinSrc->applySamplerDesc(makeClampLinearDesc(SamplerReductionMode::kMin, true));
        if (!maxOk || !minOk)
        {
            T3D_LOG_WARNING(LOG_TAG_APP,
                "HiZOcclusionApp : hardware Min/Max sampler creation failed unexpectedly, falling back to 4-tap SW !");
            mUseHardwareMinMax = false;
            if (mHiZReduceSWShader == nullptr)
            {
                mHiZReduceSWShader = createHiZOcclusionShader(HiZShaderKind::kHiZReduceSW, true, true);
            }
        }
    }
    if (!mUseHardwareMinMax)
    {
        mHiZMaxSrc->applySamplerDesc(makeClampLinearDesc(SamplerReductionMode::kStandard, true));
        mHiZMinSrc->applySamplerDesc(makeClampLinearDesc(SamplerReductionMode::kStandard, true));
    }

    mMonitorBoardTex->applySamplerDesc(makeClampLinearDesc(SamplerReductionMode::kStandard, true));

    mDepthTarget = RenderTarget::create(mDepthColorRT, TextureSubresource::mip(0),
        mDepthStencilRT, TextureSubresource::mip(0));
    mSecWestTarget = RenderTarget::create(mSecWestColor, TextureSubresource::mip(0),
        mSecWestDepth, TextureSubresource::mip(0));
    mSecEastTarget = RenderTarget::create(mSecEastColor, TextureSubresource::mip(0),
        mSecEastDepth, TextureSubresource::mip(0));

    for (uint32_t m = 0; m < kHiZMipCount; ++m)
    {
        mHiZMaxMipRTs[m] = RenderTarget::create(mHiZMaxDst, TextureSubresource::mip(m),
            nullptr, TextureSubresource());
        mHiZMinMipRTs[m] = RenderTarget::create(mHiZMinDst, TextureSubresource::mip(m),
            nullptr, TextureSubresource());
    }

    mHiZEnabled = true;
    T3D_LOG_INFO(LOG_TAG_APP,
        "HiZOcclusionApp : Hi-Z pyramid ready (%u^2 x %u mips, reduction=%s) & dual monitor board (%ux%u via copyTo)",
        kHiZSize, kHiZMipCount, mUseHardwareMinMax ? "HW_MINMAX" : "SW_4TAP", kMonitorW, kMonitorH);
}

//------------------------------------------------------------------------------

void HiZOcclusionApp::addFullscreenReducePass(Transform3D *root, const String &passName,
    uint32_t order, uint32_t layerMask, RenderTarget *rt, Material *mat,
    std::function<void()> preRenderCb)
{
    std::vector<Vertex> qVerts;
    MeshPtr quadMesh = buildFullscreenQuadMesh(passName + "_QuadMesh", mat->getUUID(), qVerts);
    attachMesh(root, passName + "_Quad", Vector3::ZERO, quadMesh.get(), qVerts, layerMask, false);

    GameObjectPtr camGO = GameObject::create(passName + "_Cam");
    camGO->setCameraMask(kAllLayerMasks);
    Transform3DPtr camXform = camGO->addComponent<Transform3D>();
    root->addChild(camXform);

    CameraPtr cam = camGO->addComponent<Camera>();
    cam->setOrder(order);
    cam->setCullingMask(layerMask);
    cam->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
    cam->setClearFlags(Camera::ClearFlags::kNothing);
    cam->setRenderTarget(rt);
    cam->setProjectionType(Camera::Projection::kOrthographic);
    cam->setAspectRatio(1.0f);
    cam->setNearPlaneDistance(0.1f);
    cam->setFarPlaneDistance(10.0f);
    cam->lookAt(Vector3(0.0f, 0.0f, 2.0f), Vector3::ZERO, Vector3::UP);

    auto frustum = camGO->addComponent<FrustumBound>();
    T3D_ASSERT(frustum != nullptr);

    if (preRenderCb)
    {
        auto stage = camGO->addComponent<HiZStageCallbackBehaviour>();
        T3D_ASSERT(stage != nullptr);
        stage->setPreRenderCallback(std::move(preRenderCb));
    }
}

//------------------------------------------------------------------------------

void HiZOcclusionApp::buildCamerasAndHiZPasses(Transform3D *root)
{
    RenderWindowPtr rw = T3D_AGENT.getDefaultRenderWindow();
    RenderTargetPtr winRT = RenderTarget::create(rw);
    const Real winAspect = (rw != nullptr && rw->getDescriptor().Height > 0)
        ? (static_cast<Real>(rw->getDescriptor().Width) / static_cast<Real>(rw->getDescriptor().Height))
        : (16.0f / 9.0f);

    // 先创建主相机节点与动态巡航 Behaviour，确保后续各阶段回调都能访问 mHarborBehaviour
    GameObjectPtr mainGO = GameObject::create("MainCamera");
    mainGO->setCameraMask(kAllLayerMasks);
    Transform3DPtr mainXform = mainGO->addComponent<Transform3D>();
    root->addChild(mainXform);

    auto harborBeh = mainGO->addComponent<HiZHarborBehaviour>();
    T3D_ASSERT(harborBeh != nullptr);
    mHarborBehaviour = harborBeh.get();
    mHarborBehaviour->setPathDuration(26.0f);
    // 精心设计的港湾开阔高空全景闭合巡航路线（居高临下俯瞰全港，绝不穿模）：
    // 完整纳入波纹海面、码头集装箱叠堆、整座黄色龙门吊、东侧红白灯塔、穿梭无人机，
    // 以及无遮挡高架在指挥中心屋顶的双路实时监控巨幕与 Hi-Z 三联态势条！
    mHarborBehaviour->addWaypoint(Vector3( -7.5f, 11.2f,  26.5f), Vector3(  0.5f, 4.6f, -3.5f));
    mHarborBehaviour->addWaypoint(Vector3(  8.5f, 11.0f,  26.0f), Vector3(  0.0f, 4.6f, -4.0f));
    mHarborBehaviour->addWaypoint(Vector3( 22.5f, 12.6f,  18.5f), Vector3(  0.0f, 4.2f, -3.0f));
    mHarborBehaviour->addWaypoint(Vector3( 24.5f, 13.0f,   4.5f), Vector3( -1.0f, 4.0f, -3.0f));
    mHarborBehaviour->addWaypoint(Vector3(-23.0f, 12.8f,   6.5f), Vector3(  1.0f, 4.2f, -3.5f));
    mHarborBehaviour->addWaypoint(Vector3(-21.5f, 11.8f,  19.5f), Vector3(  0.0f, 4.6f, -3.5f));
    mHarborBehaviour->setFrameTickCallback([this](uint32_t frame) { onFrameTick(frame); });

    CameraPtr depthCam = nullptr;

    if (mHiZEnabled)
    {
        // ---- Stage 1 (order 10 & 11)：两台港口安防监控相机 ----
        auto createSecurityCam = [&](const String &name, uint32_t order, RenderTarget *rt,
            const Vector3 &eye, const Vector3 &target, bool disableHiZEdge)
        {
            GameObjectPtr go = GameObject::create(name);
            go->setCameraMask(kAllLayerMasks);
            Transform3DPtr xf = go->addComponent<Transform3D>();
            root->addChild(xf);

            CameraPtr cam = go->addComponent<Camera>();
            cam->setOrder(order);
            cam->setCullingMask(kSceneLayerMask);
            cam->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
            cam->setClearFlags(Camera::ClearFlags::kSolidColor);
            cam->setClearColor(ColorRGBA(0.08f, 0.11f, 0.18f, 1.0f));
            cam->setRenderTarget(rt);
            cam->setAspectRatio(1.0f);
            cam->setProjectionType(Camera::Projection::kPerspective);
            cam->setFovY(Radian(Math::PI * 0.34f));
            cam->setNearPlaneDistance(kDepthNear);
            cam->setFarPlaneDistance(kDepthFar);
            cam->lookAt(eye, target, Vector3::UP);

            auto frustum = go->addComponent<FrustumBound>();
            T3D_ASSERT(frustum != nullptr);

            if (disableHiZEdge)
            {
                auto stage = go->addComponent<HiZStageCallbackBehaviour>();
                T3D_ASSERT(stage != nullptr);
                stage->setPreRenderCallback([this]()
                {
                    if (mHarborBehaviour != nullptr) { mHarborBehaviour->setHarborHiZEdgeGain(0.0f); }
                });
            }
        };

        // 西侧龙门吊高空俯瞰货场 + 东侧哨塔仰望集装箱通道与无人机
        createSecurityCam("SecCamWest", 10, mSecWestTarget.get(),
            Vector3(-15.0f, 11.5f, 11.0f), Vector3(1.5f, 2.5f, -2.0f), true);
        createSecurityCam("SecCamEast", 11, mSecEastTarget.get(),
            Vector3(14.0f, 8.5f, 10.0f), Vector3(-2.0f, 3.0f, -3.0f), false);

        // ---- Stage 2 (order 20)：前置主视角线性深度相机 ----
        {
            GameObjectPtr go = GameObject::create("LinearDepthCamera");
            go->setCameraMask(kAllLayerMasks);
            Transform3DPtr xf = go->addComponent<Transform3D>();
            root->addChild(xf);

            depthCam = go->addComponent<Camera>();
            depthCam->setOrder(20);
            depthCam->setCullingMask(kDepthLayerMask);
            depthCam->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
            depthCam->setClearFlags(Camera::ClearFlags::kSolidColor);
            // 背景清为 1.0（远平面），确保剪影外侧 maxZ = 1.0、内侧 minZ < 0.5
            depthCam->setClearColor(ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f));
            depthCam->setRenderTarget(mDepthTarget);
            depthCam->setAspectRatio(winAspect);
            depthCam->setProjectionType(Camera::Projection::kPerspective);
            depthCam->setFovY(Radian(Math::PI * 0.30f));
            depthCam->setNearPlaneDistance(kDepthNear);
            depthCam->setFarPlaneDistance(kDepthFar);

            auto frustum = go->addComponent<FrustumBound>();
            T3D_ASSERT(frustum != nullptr);
        }

        // ---- Stage 3 (order 30..39)：5 级硬件 Min / Max Hi-Z 金字塔降采样 Pass ----
        for (uint32_t k = 1u; k < kHiZMipCount; ++k)
        {
            const uint32_t srcMip = k - 1u;
            const uint32_t srcSize = TextureSubresource::getMipSize(kHiZSize, srcMip);
            const uint32_t maxMask = 1u << (kReduceBaseBit + (k - 1u) * 2u);
            const uint32_t minMask = 1u << (kReduceBaseBit + (k - 1u) * 2u + 1u);

            MaterialPtr maxMat = createReduceMaterial(
                "HiZMaxReduceMat_" + std::to_string(k), mHiZMaxSrc.get(), srcMip, srcSize, true);
            MaterialPtr minMat = createReduceMaterial(
                "HiZMinReduceMat_" + std::to_string(k), mHiZMinSrc.get(), srcMip, srcSize, false);

            // 每级开始前，用 Texture::copyTo 将上一级结果精确拷贝到只读采样源 Src 的 srcMip：
            //   k == 1: 从 mDepthColorRT mip 0 拷到 mHiZMaxSrc / mHiZMinSrc mip 0
            //   k >  1: 从 mHiZMaxDst / mHiZMinDst mip(k-1) 拷到 mHiZMaxSrc / mHiZMinSrc mip(k-1)
            addFullscreenReducePass(root, "HiZMaxPass_" + std::to_string(k),
                30u + (k - 1u) * 2u, maxMask, mHiZMaxMipRTs[k].get(), maxMat.get(),
                [this, k, srcMip]()
                {
                    if (k == 1u)
                    {
                        mDepthColorRT->copyTo(mHiZMaxSrc.get(), TextureSubresource::mip(0), TextureSubresource::mip(0));
                        mDepthColorRT->copyTo(mHiZMinSrc.get(), TextureSubresource::mip(0), TextureSubresource::mip(0));
                    }
                    else
                    {
                        const TextureSubresource sub = TextureSubresource::mip(srcMip);
                        mHiZMaxDst->copyTo(mHiZMaxSrc.get(), sub, sub);
                        mHiZMinDst->copyTo(mHiZMinSrc.get(), sub, sub);
                    }
                });

            addFullscreenReducePass(root, "HiZMinPass_" + std::to_string(k),
                30u + (k - 1u) * 2u + 1u, minMask, mHiZMinMipRTs[k].get(), minMat.get(),
                nullptr);
        }
    }

    // ---- Stage 4 (order 100)：主相机（渲染整个黄昏码头 + 双路监控大屏到主窗口） ----
    CameraPtr mainCam = mainGO->addComponent<Camera>();
    mainCam->setOrder(100);
    mainCam->setCullingMask(kSceneLayerMask | kMonitorLayerMask);
    mainCam->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
    mainCam->setClearFlags(Camera::ClearFlags::kSolidColor);
    // 黄昏港湾深暮蓝天空
    mainCam->setClearColor(ColorRGBA(0.08f, 0.12f, 0.21f, 1.0f));
    mainCam->setRenderTarget(winRT);
    mainCam->setAspectRatio(winAspect);
    mainCam->setProjectionType(Camera::Projection::kPerspective);
    mainCam->setFovY(Radian(Math::PI * 0.30f));
    mainCam->setNearPlaneDistance(kDepthNear);
    mainCam->setFarPlaneDistance(kDepthFar);
    mainCam->lookAt(Vector3(-7.5f, 11.2f, 26.5f), Vector3(0.5f, 4.6f, -3.5f), Vector3::UP);
    if (depthCam != nullptr)
    {
        depthCam->lookAt(Vector3(-7.5f, 11.2f, 26.5f), Vector3(0.5f, 4.6f, -3.5f), Vector3::UP);
    }

    auto frustum = mainGO->addComponent<FrustumBound>();
    T3D_ASSERT(frustum != nullptr);

    mHarborBehaviour->setMainCamera(mainCam.get());
    mHarborBehaviour->setDepthCamera(depthCam.get());

    // 主相机 onPreRender：
    // 1. 同步最后一级 Hi-Z mip (mip 5) 从 Dst -> Src
    // 2. 使用 Texture::copyTo 局部子区域 (TextureBox + dstX/dstY) 实时拼接双路安防监控大屏！
    // 3. 开启主视角 Hi-Z 深度边缘丁达尔散射轮廓光
    if (mHiZEnabled)
    {
        auto mainStage = mainGO->addComponent<HiZStageCallbackBehaviour>();
        T3D_ASSERT(mainStage != nullptr);
        mainStage->setPreRenderCallback([this]()
        {
            const TextureSubresource lastSub = TextureSubresource::mip(kHiZMipCount - 1u);
            mHiZMaxDst->copyTo(mHiZMaxSrc.get(), lastSub, lastSub);
            mHiZMinDst->copyTo(mHiZMinSrc.get(), lastSub, lastSub);

            // 局部子区域精确 GPU 拷贝（不经渲染管线、不缩放）：
            // 西侧安防相机 (x=16, y=16, w=224, h=224) -> 大屏左半幅 (16, 16)
            // 东侧安防相机 (x=16, y=16, w=224, h=224) -> 大屏右半幅 (272, 16)
            const TextureBox feedBox {16u, 16u, 0u, 224u, 224u, 1u};
            mSecWestColor->copyTo(mMonitorBoardTex.get(),
                TextureSubresource::mip(0), TextureSubresource::mip(0), feedBox, 16u, 16u, 0u);
            mSecEastColor->copyTo(mMonitorBoardTex.get(),
                TextureSubresource::mip(0), TextureSubresource::mip(0), feedBox, 272u, 16u, 0u);

            if (mHarborBehaviour != nullptr)
            {
                mHarborBehaviour->setHarborHiZEdgeGain(1.0f);
            }
        });
    }
}

//------------------------------------------------------------------------------

void HiZOcclusionApp::buildHarborScene(Transform3D *root)
{
    const Tiny3D::UUID depthUUID = (mLinearDepthMat != nullptr) ? mLinearDepthMat->getUUID() : Tiny3D::UUID::INVALID;

    // 各类港湾真实工业材质
    MaterialPtr pierMat       = createHarborMaterial("PierConcreteMat",   Vector4(0.32f, 0.34f, 0.38f, 0.30f), 0.0f, 8.0f);
    MaterialPtr seaMat        = createHarborMaterial("HarborSeaMat",      Vector4(0.05f, 0.14f, 0.24f, 0.90f), 2.0f, 12.0f);
    MaterialPtr steelMat      = createHarborMaterial("GantrySteelMat",    Vector4(0.58f, 0.62f, 0.68f, 0.65f), 3.0f, 10.0f);
    MaterialPtr gantryYellow  = createHarborMaterial("GantryYellowMat",   Vector4(0.86f, 0.62f, 0.14f, 0.55f), 3.0f, 8.0f);
    MaterialPtr towerWhite    = createHarborMaterial("WatchtowerMat",     Vector4(0.76f, 0.78f, 0.80f, 0.35f), 0.0f, 6.0f);
    MaterialPtr towerRed      = createHarborMaterial("LighthouseRedMat",  Vector4(0.82f, 0.20f, 0.18f, 0.40f), 1.0f, 4.0f);
    MaterialPtr containerRed  = createHarborMaterial("ContainerRedMat",   Vector4(0.78f, 0.22f, 0.18f, 0.35f), 1.0f, 14.0f);
    MaterialPtr containerBlue = createHarborMaterial("ContainerBlueMat",  Vector4(0.16f, 0.42f, 0.70f, 0.38f), 1.0f, 14.0f);
    MaterialPtr containerTeal = createHarborMaterial("ContainerTealMat",  Vector4(0.14f, 0.56f, 0.52f, 0.38f), 1.0f, 14.0f);
    MaterialPtr containerGold = createHarborMaterial("ContainerGoldMat",  Vector4(0.82f, 0.56f, 0.16f, 0.40f), 1.0f, 14.0f);
    MaterialPtr darkTrimMat   = createHarborMaterial("DarkSteelTrimMat",  Vector4(0.16f, 0.19f, 0.24f, 0.50f), 3.0f, 6.0f);

    auto addBox = [&](Transform3D *parent, const String &name, const Vector3 &pos,
        const Vector3 &halfExt, Material *mat, bool castDepth = true,
        const Quaternion &rot = Quaternion::IDENTITY) -> Transform3DPtr
    {
        if (mat == nullptr) { return nullptr; }
        std::vector<Vertex> verts;
        MeshPtr mesh = buildBoxMesh(name + "_Mesh", mat->getUUID(),
            castDepth ? depthUUID : Tiny3D::UUID::INVALID, halfExt, verts);
        return attachMesh(parent, name, pos, mesh.get(), verts, kSceneLayerMask, castDepth, rot);
    };

    auto addCyl = [&](Transform3D *parent, const String &name, const Vector3 &pos,
        Real radius, Real height, Material *mat, bool castDepth = true) -> Transform3DPtr
    {
        if (mat == nullptr) { return nullptr; }
        std::vector<Vertex> verts;
        MeshPtr mesh = buildCylinderMesh(name + "_Mesh", mat->getUUID(),
            castDepth ? depthUUID : Tiny3D::UUID::INVALID, radius, height, 28, verts);
        return attachMesh(parent, name, pos, mesh.get(), verts, kSceneLayerMask, castDepth);
    };

    auto addSphere = [&](Transform3D *parent, const String &name, const Vector3 &pos,
        Real radius, Material *mat, bool castDepth = true) -> Transform3DPtr
    {
        if (mat == nullptr) { return nullptr; }
        std::vector<Vertex> verts;
        MeshPtr mesh = buildSphereMesh(name + "_Mesh", mat->getUUID(),
            castDepth ? depthUUID : Tiny3D::UUID::INVALID, radius, 18, 28, verts);
        return attachMesh(parent, name, pos, mesh.get(), verts, kSceneLayerMask, castDepth);
    };

    // 1. 广阔港湾海面与主混凝土码头栈桥
    addBox(root, "HarborSea",     Vector3(0.0f, -1.10f, 0.0f), Vector3(70.0f, 0.20f, 70.0f), seaMat.get(), true);
    addBox(root, "MainPierDeck",  Vector3(0.0f, -0.35f, 0.0f), Vector3(18.0f, 0.35f, 15.0f), pierMat.get(), true);
    addBox(root, "PierCurbFront", Vector3(0.0f,  0.12f, 14.7f), Vector3(18.0f, 0.16f, 0.30f), darkTrimMat.get(), true);
    addBox(root, "PierCurbBack",  Vector3(0.0f,  0.12f,-14.7f), Vector3(18.0f, 0.16f, 0.30f), darkTrimMat.get(), true);

    // 2. 多组真实大型集装箱叠堆（核心 Hi-Z 遮挡物与深景轮廓源）
    Quaternion yawSmall;  yawSmall.fromAngleAxis(Radian( 0.14f), Vector3::UP);
    Quaternion yawSmallN; yawSmallN.fromAngleAxis(Radian(-0.18f), Vector3::UP);

    // 西侧双层集装箱堆
    addBox(root, "Container_W1", Vector3(-6.8f, 1.30f,  2.2f), Vector3(3.0f, 1.30f, 1.25f), containerRed.get(),  true);
    addBox(root, "Container_W2", Vector3(-6.5f, 3.90f,  2.1f), Vector3(3.0f, 1.30f, 1.25f), containerGold.get(), true, yawSmall);
    addBox(root, "Container_W3", Vector3(-7.4f, 1.30f, -1.8f), Vector3(1.30f, 1.30f, 3.1f), containerBlue.get(), true);

    // 中央通道大型集装箱壁垒（无人机频繁在其前后穿梭触发 Hi-Z 深度跳变）
    addBox(root, "Container_C1", Vector3( 0.6f, 1.30f,  3.6f), Vector3(3.1f, 1.30f, 1.25f), containerTeal.get(), true);
    addBox(root, "Container_C2", Vector3( 1.2f, 3.90f,  3.5f), Vector3(2.8f, 1.30f, 1.20f), containerRed.get(),  true, yawSmallN);

    // 东侧三叠集装箱塔
    addBox(root, "Container_E1", Vector3( 7.6f, 1.30f, -0.8f), Vector3(1.30f, 1.30f, 3.1f), containerBlue.get(), true);
    addBox(root, "Container_E2", Vector3( 7.6f, 3.90f, -0.8f), Vector3(1.30f, 1.30f, 3.0f), containerTeal.get(), true);
    addBox(root, "Container_E3", Vector3( 7.6f, 6.50f, -1.2f), Vector3(1.25f, 1.30f, 2.4f), containerGold.get(), true, yawSmall);

    // 3. 港口巨型黄色龙门吊（高大立柱 + 高架横梁，从指挥中心监控巨幕正上方优雅跨过，在天空背景下形成极其锐利的 Hi-Z Max-Min 轮廓！）
    addBox(root, "GantryLeg_FL", Vector3(-12.2f, 6.4f,  6.5f), Vector3(0.55f, 6.4f, 0.55f), gantryYellow.get(), true);
    addBox(root, "GantryLeg_BL", Vector3(-12.2f, 6.4f, -6.5f), Vector3(0.55f, 6.4f, 0.55f), gantryYellow.get(), true);
    addBox(root, "GantryLeg_FR", Vector3( 12.2f, 6.4f,  6.5f), Vector3(0.55f, 6.4f, 0.55f), gantryYellow.get(), true);
    addBox(root, "GantryLeg_BR", Vector3( 12.2f, 6.4f, -6.5f), Vector3(0.55f, 6.4f, 0.55f), gantryYellow.get(), true);
    addBox(root, "GantryBeam_F", Vector3(  0.0f, 13.0f, 6.5f), Vector3(13.6f, 0.55f, 0.60f), gantryYellow.get(), true);
    addBox(root, "GantryBeam_B", Vector3(  0.0f, 13.0f,-6.5f), Vector3(13.6f, 0.55f, 0.60f), gantryYellow.get(), true);
    addBox(root, "GantryBridge", Vector3( -5.2f, 13.3f, 0.0f), Vector3(0.75f, 0.45f, 7.20f), steelMat.get(),     true);
    addBox(root, "GantryCab",    Vector3( -5.2f, 11.9f, 1.0f), Vector3(1.05f, 0.85f, 1.20f), darkTrimMat.get(),  true);

    // 4. 港湾北侧指挥中心大楼 + 高架双路实时监控巨幕（Texture::copyTo 子区域装配可视化主焦点！）
    addBox(root, "CommandBase",   Vector3(0.0f, 2.2f, -9.8f), Vector3(6.2f, 2.2f, 2.4f), towerWhite.get(),  true);
    addBox(root, "CommandRoof",   Vector3(0.0f, 4.6f, -9.8f), Vector3(6.5f, 0.25f, 2.7f), darkTrimMat.get(), true);
    addBox(root, "BoardPillarL",  Vector3(-3.8f, 5.4f, -8.8f), Vector3(0.32f, 0.75f, 0.32f), steelMat.get(), true);
    addBox(root, "BoardPillarR",  Vector3( 3.8f, 5.4f, -8.8f), Vector3(0.32f, 0.75f, 0.32f), steelMat.get(), true);
    addBox(root, "BoardFrame",    Vector3(0.0f, 8.3f, -8.82f), Vector3(5.65f, 2.90f, 0.18f), darkTrimMat.get(), true);

    if (mHiZEnabled && mMonitorBoardShader != nullptr)
    {
        mMonitorMat = T3D_MATERIAL_MGR.createMaterial("HarborMonitorBoardMat", mMonitorBoardShader.get());
        mMonitorMat->setTexture("gBoardTex", mMonitorBoardTex->getUUID());
        mMonitorMat->setTexture("gHiZMax", mHiZMaxSrc->getUUID());
        mMonitorMat->setTexture("gHiZMin", mHiZMinSrc->getUUID());
        mMonitorMat->setVector("gMonitorInfo", Vector4(0.0f, 2.0f, mUseHardwareMinMax ? 1.0f : 0.0f, 0.0f));
        mMaterials.push_back(mMonitorMat);
        mHarborBehaviour->setMonitorMaterial(mMonitorMat.get());

        std::vector<Vertex> monVerts;
        MeshPtr monMesh = buildMonitorQuadMesh("MonitorScreen_Mesh", mMonitorMat->getUUID(),
            Tiny3D::UUID::INVALID, 5.40f, 2.68f, monVerts);
        attachMesh(root, "CommandMonitorScreen", Vector3(0.0f, 8.3f, -8.60f),
            monMesh.get(), monVerts, kMonitorLayerMask, false);
    }

    // 指挥楼顶西侧旋转雷达 A（错开高架大屏）
    Transform3DPtr radarAPivot = addCyl(root, "RadarAPost", Vector3(-6.0f, 4.8f, -9.8f), 0.22f, 1.5f, steelMat.get(), true);
    if (radarAPivot != nullptr)
    {
        GameObjectPtr spinGO = GameObject::create("RadarASpin");
        spinGO->setCameraMask(kAllLayerMasks);
        Transform3DPtr spinXf = spinGO->addComponent<Transform3D>();
        spinXf->setPosition(Vector3(0.0f, 1.35f, 0.0f));
        radarAPivot->addChild(spinXf);
        addBox(spinXf.get(), "RadarABar", Vector3::ZERO, Vector3(1.55f, 0.16f, 0.22f), gantryYellow.get(), true);

        // 东侧哨塔与旋转雷达 B
        Transform3DPtr towerB = addCyl(root, "EastLighthouseBase", Vector3(13.5f, 0.0f, -9.8f), 1.65f, 6.2f, towerWhite.get(), true);
        addCyl(root, "EastLighthouseBand", Vector3(13.5f, 6.2f, -9.8f), 1.45f, 2.4f, towerRed.get(), true);
        addCyl(root, "EastLighthouseCap",  Vector3(13.5f, 8.6f, -9.8f), 1.55f, 0.6f, darkTrimMat.get(), true);

        GameObjectPtr spinBGO = GameObject::create("RadarBSpin");
        spinBGO->setCameraMask(kAllLayerMasks);
        Transform3DPtr spinBXf = spinBGO->addComponent<Transform3D>();
        spinBXf->setPosition(Vector3(13.5f, 9.5f, -9.8f));
        root->addChild(spinBXf);
        addBox(spinBXf.get(), "RadarBBar", Vector3::ZERO, Vector3(1.9f, 0.22f, 0.26f), steelMat.get(), true);

        mHarborBehaviour->setRadarTransforms(spinXf.get(), spinBXf.get());

        // 灯塔发光信标与旋转光束臂
        MaterialPtr lighthouseGlow = createBeaconMaterial("LighthouseGlowMat", Vector4(1.0f, 0.86f, 0.48f, 2.6f));
        addSphere(root, "LighthouseLamp", Vector3(13.5f, 8.95f, -9.8f), 0.72f, lighthouseGlow.get(), false);

        GameObjectPtr beamGO = GameObject::create("LighthouseBeamPivot");
        beamGO->setCameraMask(kAllLayerMasks);
        Transform3DPtr beamXf = beamGO->addComponent<Transform3D>();
        beamXf->setPosition(Vector3(13.5f, 8.95f, -9.8f));
        root->addChild(beamXf);
        addBox(beamXf.get(), "LighthouseBeamWing", Vector3(3.2f, 0.0f, 0.0f), Vector3(2.8f, 0.14f, 0.14f), lighthouseGlow.get(), false);
        mHarborBehaviour->setLighthouseBeam(beamXf.get());
        (void)towerB;
    }

    // 5. 四架高亮巡检无人机（沿不同轨道不断在集装箱与立柱后方穿行遮挡与重现）
    const struct DroneSpec
    {
        const char *name;
        Vector4     color;
        Vector3     center;
        Real        rx, rz, baseY, bob, speed, phase;
        bool        fig8;
    } droneSpecs[4] =
    {
        { "DroneAmber", Vector4(1.00f, 0.62f, 0.16f, 2.8f), Vector3(-2.0f, 0.0f,  1.5f), 8.2f, 4.6f, 2.8f, 0.75f,  0.75f, 0.0f, true  },
        { "DroneCyan",  Vector4(0.18f, 0.88f, 1.00f, 2.8f), Vector3( 2.2f, 0.0f, -0.5f), 7.4f, 5.2f, 4.8f, 0.90f, -0.62f, 1.5f, false },
        { "DroneMint",  Vector4(0.24f, 0.96f, 0.56f, 2.6f), Vector3( 0.0f, 0.0f,  2.0f), 9.6f, 3.6f, 6.6f, 0.65f,  0.52f, 3.1f, true  },
        { "DroneCoral", Vector4(1.00f, 0.30f, 0.42f, 2.8f), Vector3(-1.0f, 0.0f, -2.5f), 6.5f, 6.2f, 2.2f, 0.55f,  0.88f, 4.7f, false },
    };

    for (const auto &ds : droneSpecs)
    {
        GameObjectPtr dGO = GameObject::create(ds.name);
        dGO->setCameraMask(kAllLayerMasks);
        Transform3DPtr dXf = dGO->addComponent<Transform3D>();
        dXf->setPosition(ds.center + Vector3(ds.rx, ds.baseY, 0.0f));
        root->addChild(dXf);

        MaterialPtr bMat = createBeaconMaterial(String(ds.name) + "_GlowMat", ds.color);
        addSphere(dXf.get(), String(ds.name) + "_Core", Vector3::ZERO, 0.48f, bMat.get(), true);
        addBox(dXf.get(), String(ds.name) + "_ArmX", Vector3::ZERO, Vector3(0.95f, 0.08f, 0.14f), darkTrimMat.get(), true);
        addBox(dXf.get(), String(ds.name) + "_ArmZ", Vector3::ZERO, Vector3(0.14f, 0.08f, 0.95f), darkTrimMat.get(), true);

        HiZHarborBehaviour::DroneTrack track;
        track.transform   = dXf.get();
        track.center      = ds.center;
        track.radiusX     = ds.rx;
        track.radiusZ     = ds.rz;
        track.baseY       = ds.baseY;
        track.bobAmp      = ds.bob;
        track.speed       = ds.speed;
        track.phase       = ds.phase;
        track.figureEight = ds.fig8;
        mHarborBehaviour->addDroneTrack(track);
    }
}

//------------------------------------------------------------------------------

void HiZOcclusionApp::buildSelfCheckResources(Transform3D *root)
{
    const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();

    // -------------------------------------------------------------------------
    // A. 硬件 Min / Max 归约精确数值读回验证（4x4 -> 2x2 R32_FLOAT）
    // -------------------------------------------------------------------------
    if (mHiZEnabled)
    {
        mCheckPatternTex = T3D_TEXTURE_MGR.createTexture2D(
            "CheckMinMaxPattern4x4", 4u, 4u, PixelFormat::E_PF_R32_FLOAT,
            makeOwnedBuffer(kPattern4x4, sizeof(kPattern4x4)),
            1u, 1u, 0u, Tiny3D::UUID::INVALID, Usage::kStatic, kCPUNone);

        mCheckMinSrc = T3D_TEXTURE_MGR.createRenderTexture(
            "CheckMinSrc4x4", 4u, 4u, PixelFormat::E_PF_R32_FLOAT, 1u, 1u, 0u, true);
        mCheckMaxSrc = T3D_TEXTURE_MGR.createRenderTexture(
            "CheckMaxSrc4x4", 4u, 4u, PixelFormat::E_PF_R32_FLOAT, 1u, 1u, 0u, true);
        mCheckMinOut = T3D_TEXTURE_MGR.createRenderTexture(
            "CheckMinOut2x2", 2u, 2u, PixelFormat::E_PF_R32_FLOAT, 1u, 1u, 0u, true, kCPURead);
        mCheckMaxOut = T3D_TEXTURE_MGR.createRenderTexture(
            "CheckMaxOut2x2", 2u, 2u, PixelFormat::E_PF_R32_FLOAT, 1u, 1u, 0u, true, kCPURead);

        if (mCheckPatternTex != nullptr && mCheckMinSrc != nullptr && mCheckMaxSrc != nullptr
            && mCheckMinOut != nullptr && mCheckMaxOut != nullptr)
        {
            if (mUseHardwareMinMax)
            {
                mCheckMinSrc->applySamplerDesc(makeClampLinearDesc(SamplerReductionMode::kMin, true));
                mCheckMaxSrc->applySamplerDesc(makeClampLinearDesc(SamplerReductionMode::kMax, true));
            }
            else
            {
                mCheckMinSrc->applySamplerDesc(makeClampLinearDesc(SamplerReductionMode::kStandard, true));
                mCheckMaxSrc->applySamplerDesc(makeClampLinearDesc(SamplerReductionMode::kStandard, true));
            }

            mCheckMinRT = RenderTarget::create(mCheckMinOut, TextureSubresource::mip(0), nullptr, TextureSubresource());
            mCheckMaxRT = RenderTarget::create(mCheckMaxOut, TextureSubresource::mip(0), nullptr, TextureSubresource());

            MaterialPtr minCheckMat = createReduceMaterial("CheckMinReduceMat", mCheckMinSrc.get(), 0u, 4u, false);
            MaterialPtr maxCheckMat = createReduceMaterial("CheckMaxReduceMat", mCheckMaxSrc.get(), 0u, 4u, true);

            const uint32_t minCheckMask = 1u << (kReduceBaseBit + 10u);
            const uint32_t maxCheckMask = 1u << (kReduceBaseBit + 11u);

            addFullscreenReducePass(root, "CheckMinReducePass", 60u, minCheckMask, mCheckMinRT.get(), minCheckMat.get(),
                [this]()
                {
                    mCheckPatternTex->copyTo(mCheckMinSrc.get());
                    mCheckPatternTex->copyTo(mCheckMaxSrc.get());
                });
            addFullscreenReducePass(root, "CheckMaxReducePass", 61u, maxCheckMask, mCheckMaxRT.get(), maxCheckMat.get(),
                nullptr);
        }
    }

    // -------------------------------------------------------------------------
    // B. copyTexture 全场景 GPU 精确读回验证资源
    // -------------------------------------------------------------------------
    // B1: 2D 局部 TextureBox (12,8,44,36) -> 目标 (16,20)
    {
        const uint32_t w = 64u, h = 64u;
        std::vector<uint8_t> srcData(w * h * 4u, 0u);
        std::vector<uint8_t> dstInit(w * h * 4u, 0u);
        for (uint32_t y = 0; y < h; ++y)
        {
            for (uint32_t x = 0; x < w; ++x)
            {
                writeRGBA(srcData, w, x, y,
                    static_cast<uint8_t>(20u + x * 3u),
                    static_cast<uint8_t>(40u + y * 3u),
                    static_cast<uint8_t>((x ^ y) * 3u), 255u);
                writeRGBA(dstInit, w, x, y, 17u, 29u, 43u, 255u);
            }
        }
        mExp2DPartial = dstInit;
        for (uint32_t dy = 0; dy < 28u; ++dy)
        {
            for (uint32_t dx = 0; dx < 32u; ++dx)
            {
                const size_t sOff = ((8u + dy) * w + (12u + dx)) * 4u;
                const size_t dOff = ((20u + dy) * w + (16u + dx)) * 4u;
                std::memcpy(&mExp2DPartial[dOff], &srcData[sOff], 4u);
            }
        }
        mCopy2DSrc = T3D_TEXTURE_MGR.createTexture2D("G19_Copy2DSrc", w, h, PixelFormat::E_PF_R8G8B8A8,
            makeOwnedBuffer(srcData), 1u, 1u, 0u, Tiny3D::UUID::INVALID, Usage::kStatic, kCPUNone);
        mCopy2DDst = T3D_TEXTURE_MGR.createTexture2D("G19_Copy2DDst", w, h, PixelFormat::E_PF_R8G8B8A8,
            makeOwnedBuffer(dstInit), 1u, 1u, 0u, Tiny3D::UUID::INVALID, Usage::kStatic, kCPURead);
    }

    // B2: 多 mip 整链一次性拷贝（64x64, 3 mips: 64 / 32 / 16）
    {
        auto fillMip = [](uint32_t sz, uint8_t r, uint8_t g, uint8_t b)
        {
            std::vector<uint8_t> buf(sz * sz * 4u);
            for (uint32_t y = 0; y < sz; ++y)
            {
                for (uint32_t x = 0; x < sz; ++x)
                {
                    writeRGBA(buf, sz, x, y,
                        static_cast<uint8_t>(r + (x & 15u)),
                        static_cast<uint8_t>(g + (y & 15u)), b, 255u);
                }
            }
            return buf;
        };
        mExpMip0 = fillMip(64u, 180u, 40u, 60u);
        mExpMip1 = fillMip(32u, 40u, 180u, 80u);
        mExpMip2 = fillMip(16u, 50u, 90u, 210u);

        std::vector<uint8_t> allSrc;
        allSrc.insert(allSrc.end(), mExpMip0.begin(), mExpMip0.end());
        allSrc.insert(allSrc.end(), mExpMip1.begin(), mExpMip1.end());
        allSrc.insert(allSrc.end(), mExpMip2.begin(), mExpMip2.end());
        std::vector<uint8_t> allZero(allSrc.size(), 9u);

        mCopyMipSrc = T3D_TEXTURE_MGR.createTexture2D("G19_CopyMipSrc", 64u, 64u, PixelFormat::E_PF_R8G8B8A8,
            makeOwnedBuffer(allSrc), 3u, 1u, 0u, Tiny3D::UUID::INVALID, Usage::kStatic, kCPUNone);
        mCopyMipDst = T3D_TEXTURE_MGR.createTexture2D("G19_CopyMipDst", 64u, 64u, PixelFormat::E_PF_R8G8B8A8,
            makeOwnedBuffer(allZero), 3u, 1u, 0u, Tiny3D::UUID::INVALID, Usage::kStatic, kCPURead);
    }

    // B3 & B5: 2D -> 2DArray slice 2 拷贝 + 同资源跨子资源拷贝（slice 0 -> slice 1）
    {
        const uint32_t sz = 32u;
        const size_t sliceBytes = sz * sz * 4u;
        mExpArraySlice0.resize(sliceBytes);
        mExpArraySlice2.resize(sliceBytes);
        std::vector<uint8_t> initArr(sliceBytes * 3u, 33u);

        for (uint32_t y = 0; y < sz; ++y)
        {
            for (uint32_t x = 0; x < sz; ++x)
            {
                writeRGBA(mExpArraySlice0, sz, x, y, 215u, static_cast<uint8_t>(x * 6u), 45u, 255u);
                writeRGBA(mExpArraySlice2, sz, x, y, 35u, 195u, static_cast<uint8_t>(y * 7u), 255u);
            }
        }
        // 初始 slice 0 为 mExpArraySlice0，之后同资源拷 slice 0 -> slice 1，故 slice 1 期望与 slice 0 相同
        std::memcpy(initArr.data(), mExpArraySlice0.data(), sliceBytes);
        mExpArraySlice1 = mExpArraySlice0;

        mCopySliceSrc = T3D_TEXTURE_MGR.createTexture2D("G19_CopySliceSrc", sz, sz, PixelFormat::E_PF_R8G8B8A8,
            makeOwnedBuffer(mExpArraySlice2), 1u, 1u, 0u, Tiny3D::UUID::INVALID, Usage::kStatic, kCPUNone);
        mCopyArrayDst = T3D_TEXTURE_MGR.createTexture2DArray("G19_CopyArrayDst", sz, sz, PixelFormat::E_PF_R8G8B8A8,
            3u, makeOwnedBuffer(initArr), 1u, 1u, 0u, Usage::kStatic, kCPURead);
    }

    // B4: Cubemap face 4 (+Z) -> 2D 拷贝
    {
        const uint32_t sz = 32u;
        const size_t faceBytes = sz * sz * 4u;
        std::vector<uint8_t> cubeAll(faceBytes * 6u, 0u);
        for (uint32_t f = 0; f < 6u; ++f)
        {
            for (uint32_t y = 0; y < sz; ++y)
            {
                for (uint32_t x = 0; x < sz; ++x)
                {
                    const size_t off = f * faceBytes + (y * sz + x) * 4u;
                    cubeAll[off + 0] = static_cast<uint8_t>(30u + f * 35u);
                    cubeAll[off + 1] = static_cast<uint8_t>(20u + x * 5u);
                    cubeAll[off + 2] = static_cast<uint8_t>(20u + y * 5u);
                    cubeAll[off + 3] = 255u;
                }
            }
        }
        mExpCubeFace4.assign(cubeAll.begin() + 4u * faceBytes, cubeAll.begin() + 5u * faceBytes);
        std::vector<uint8_t> dstZero(faceBytes, 11u);

        mCopyCubeSrc = T3D_TEXTURE_MGR.createCubemap("G19_CopyCubeSrc", sz, sz, PixelFormat::E_PF_R8G8B8A8,
            makeOwnedBuffer(cubeAll), 1u, 1u, 0u, Tiny3D::UUID::INVALID, Usage::kStatic, kCPUNone);
        mCopyCubeFaceDst = T3D_TEXTURE_MGR.createTexture2D("G19_CopyCubeFaceDst", sz, sz, PixelFormat::E_PF_R8G8B8A8,
            makeOwnedBuffer(dstZero), 1u, 1u, 0u, Tiny3D::UUID::INVALID, Usage::kStatic, kCPURead);
    }

    // B6: BC3 压缩格式 4x4 块对齐局部拷贝（64x64: box(8,8,40,32) -> dst(16,16)）
    if (caps.supportsFormat(PixelFormat::E_PF_BC3_UNORM, kFormatSupportTexture))
    {
        const uint32_t sz = 64u;
        const uint32_t bx = sz / 4u;
        const uint32_t by = sz / 4u;
        std::vector<uint8_t> bcSrc(bx * by * 16u, 0u);
        std::vector<uint8_t> bcDst(bx * by * 16u, 0u);
        for (uint32_t y = 0; y < by; ++y)
        {
            for (uint32_t x = 0; x < bx; ++x)
            {
                encodeBC3SolidBlock(&bcSrc[(y * bx + x) * 16u],
                    static_cast<uint8_t>(200u - x * 8u), static_cast<uint8_t>(40u + y * 12u), 220u, 255u);
                encodeBC3SolidBlock(&bcDst[(y * bx + x) * 16u], 24u, 48u, 72u, 255u);
            }
        }
        mExpBC3Partial = bcDst;
        for (uint32_t dy = 0; dy < 6u; ++dy)      // (32 - 8) / 4 = 6 块高
        {
            for (uint32_t dx = 0; dx < 8u; ++dx)  // (40 - 8) / 4 = 8 块宽
            {
                const size_t sOff = ((2u + dy) * bx + (2u + dx)) * 16u;
                const size_t dOff = ((4u + dy) * bx + (4u + dx)) * 16u;
                std::memcpy(&mExpBC3Partial[dOff], &bcSrc[sOff], 16u);
            }
        }
        mCopyBC3Src = T3D_TEXTURE_MGR.createTexture2D("G19_CopyBC3Src", sz, sz, PixelFormat::E_PF_BC3_UNORM,
            makeOwnedBuffer(bcSrc), 1u, 1u, 0u, Tiny3D::UUID::INVALID, Usage::kStatic, kCPUNone);
        mCopyBC3Dst = T3D_TEXTURE_MGR.createTexture2D("G19_CopyBC3Dst", sz, sz, PixelFormat::E_PF_BC3_UNORM,
            makeOwnedBuffer(bcDst), 1u, 1u, 0u, Tiny3D::UUID::INVALID, Usage::kStatic, kCPURead);
    }

    // 负向自检辅助纹理：kImmutable 目标 & R32_FLOAT 跨格式目标
    {
        std::vector<uint8_t> d32(32u * 32u * 4u, 77u);
        mCopyImmutableDst = T3D_TEXTURE_MGR.createTexture2D("G19_CopyImmutableDst", 32u, 32u, PixelFormat::E_PF_R8G8B8A8,
            makeOwnedBuffer(d32), 1u, 1u, 0u, Tiny3D::UUID::INVALID, Usage::kImmutable, kCPUNone);
        std::vector<float> f32(32u * 32u, 0.25f);
        mCopyFloatDst = T3D_TEXTURE_MGR.createTexture2D("G19_CopyFloatDst", 32u, 32u, PixelFormat::E_PF_R32_FLOAT,
            makeOwnedBuffer(f32.data(), f32.size() * sizeof(float)), 1u, 1u, 0u, Tiny3D::UUID::INVALID, Usage::kStatic, kCPUNone);
    }
}

//------------------------------------------------------------------------------

void HiZOcclusionApp::onFrameTick(uint32_t frameCount)
{
    if (!mChecksScheduled && frameCount == 3u)
    {
        mChecksScheduled = true;
        runNegativeAndCopyChecks();
        scheduleReadbacks();
    }
    else if (mChecksScheduled && !mChecksVerified && frameCount >= 5u)
    {
        mChecksVerified = true;
        verifyReadbacks();
        T3D_LOG_INFO(LOG_TAG_APP,
            "HiZOcclusionApp : G-19 self-check summary => PASS=%u, FAIL=%u, SKIP=%u",
            mPassCount, mFailCount, mSkipCount);
    }
}

//------------------------------------------------------------------------------

void HiZOcclusionApp::recordCheck(const char *label, bool passed)
{
    if (passed)
    {
        ++mPassCount;
        T3D_LOG_INFO(LOG_TAG_APP, "HiZOcclusionApp : [PASS] %s", label);
    }
    else
    {
        ++mFailCount;
        T3D_LOG_ERROR(LOG_TAG_APP, "HiZOcclusionApp : [FAIL] %s", label);
    }
}

//------------------------------------------------------------------------------

void HiZOcclusionApp::runNegativeAndCopyChecks()
{
    // ---- 1. 采样器归约负向契约自检（IsComparison 与 kMin / kMax 互斥，且失败不破坏原有采样器） ----
    if (mCopySliceSrc != nullptr)
    {
        const bool okInit = mCopySliceSrc->applySamplerDesc(makeClampLinearDesc(SamplerReductionMode::kStandard, true));
        SamplerStatePtr origState = mCopySliceSrc->getSamplerState();

        SamplerDesc badMin = makeClampLinearDesc(SamplerReductionMode::kMin, true);
        badMin.IsComparison = true;
        const bool minRejected = !mCopySliceSrc->applySamplerDesc(badMin);

        SamplerDesc badMax = makeClampLinearDesc(SamplerReductionMode::kMax, true);
        badMax.IsComparison = true;
        const bool maxRejected = !mCopySliceSrc->applySamplerDesc(badMax);

        const bool preserved = (mCopySliceSrc->getSamplerState() == origState && origState != nullptr);
        recordCheck("Neg: Sampler IsComparison + kMin/kMax rejected & original preserved",
            okInit && minRejected && maxRejected && preserved);
    }

    // ---- 2. copyTexture 负向契约自检 ----
    if (mCopySliceSrc != nullptr && mCopyImmutableDst != nullptr)
    {
        const TResult ret = mCopySliceSrc->copyTo(mCopyImmutableDst.get());
        recordCheck("Neg: copyTo Usage::kImmutable destination rejected", T3D_FAILED(ret));
    }
    if (mCopyArrayDst != nullptr)
    {
        const TResult ret = mCopyArrayDst->copyTo(mCopyArrayDst.get(),
            TextureSubresource::slice(0u, 0u), TextureSubresource::slice(0u, 0u));
        recordCheck("Neg: copyTo overlapping same-resource subresource rejected", T3D_FAILED(ret));
    }
    if (mCopySliceSrc != nullptr && mCopyFloatDst != nullptr)
    {
        const TResult ret = mCopySliceSrc->copyTo(mCopyFloatDst.get());
        recordCheck("Neg: copyTo cross-format (RGBA8 -> R32F) rejected", T3D_FAILED(ret));
    }
    if (mCopy2DSrc != nullptr && mCopy2DDst != nullptr)
    {
        const TResult ret = mCopy2DSrc->copyTo(mCopy2DDst.get(),
            TextureSubresource::mip(0), TextureSubresource::mip(0),
            TextureBox{0u, 0u, 0u, 40u, 40u, 1u}, 40u, 0u, 0u);
        recordCheck("Neg: copyTo out-of-bounds dst offset rejected", ret == T3D_ERR_OUT_OF_BOUND);
    }
    if (mCopyBC3Src != nullptr && mCopyBC3Dst != nullptr)
    {
        const TResult ret = mCopyBC3Src->copyTo(mCopyBC3Dst.get(),
            TextureSubresource::mip(0), TextureSubresource::mip(0),
            TextureBox{2u, 0u, 0u, 16u, 16u, 1u}, 0u, 0u, 0u);
        recordCheck("Neg: copyTo BC3 non-4x4-aligned TextureBox rejected", T3D_FAILED(ret));
    }
    else
    {
        ++mSkipCount;
        T3D_LOG_INFO(LOG_TAG_APP, "HiZOcclusionApp : [SKIP] Neg BC3 alignment check (BC3 unavailable)");
    }

    // ---- 3. 执行正向 copyTexture GPU 拷贝（随后由 scheduleReadbacks 异步读回逐字节校验） ----
    if (mCopy2DSrc != nullptr && mCopy2DDst != nullptr)
    {
        const TResult ret = mCopy2DSrc->copyTo(mCopy2DDst.get(),
            TextureSubresource::mip(0), TextureSubresource::mip(0),
            TextureBox{12u, 8u, 0u, 32u, 28u, 1u}, 16u, 20u, 0u);
        recordCheck("Copy2D partial TextureBox + dstX/dstY submit", T3D_SUCCEEDED(ret));
    }
    if (mCopyMipSrc != nullptr && mCopyMipDst != nullptr)
    {
        TextureSubresource allMips;
        allMips.mipLevel = 0u;
        allMips.mipCount = 3u;
        allMips.firstSlice = 0u;
        allMips.sliceCount = 1u;
        const TResult ret = mCopyMipSrc->copyTo(mCopyMipDst.get(), allMips, allMips);
        recordCheck("Copy2D multi-mip chain (3 mips) submit", T3D_SUCCEEDED(ret));
    }
    if (mCopySliceSrc != nullptr && mCopyArrayDst != nullptr)
    {
        const TResult ret1 = mCopySliceSrc->copyTo(mCopyArrayDst.get(),
            TextureSubresource::slice(0u, 0u), TextureSubresource::slice(2u, 0u));
        const TResult ret2 = mCopyArrayDst->copyTo(mCopyArrayDst.get(),
            TextureSubresource::slice(0u, 0u), TextureSubresource::slice(1u, 0u));
        recordCheck("Copy 2D->2DArray slice2 & same-resource slice0->slice1 submit",
            T3D_SUCCEEDED(ret1) && T3D_SUCCEEDED(ret2));
    }
    if (mCopyCubeSrc != nullptr && mCopyCubeFaceDst != nullptr)
    {
        const TResult ret = mCopyCubeSrc->copyTo(mCopyCubeFaceDst.get(),
            TextureSubresource::slice(4u, 0u), TextureSubresource::mip(0u));
        recordCheck("Copy Cubemap face4(+Z) -> 2D submit", T3D_SUCCEEDED(ret));
    }
    if (mCopyBC3Src != nullptr && mCopyBC3Dst != nullptr)
    {
        const TResult ret = mCopyBC3Src->copyTo(mCopyBC3Dst.get(),
            TextureSubresource::mip(0), TextureSubresource::mip(0),
            TextureBox{8u, 8u, 0u, 32u, 24u, 1u}, 16u, 16u, 0u);
        recordCheck("Copy BC3 4x4 block-aligned partial TextureBox submit", T3D_SUCCEEDED(ret));
    }
}

//------------------------------------------------------------------------------

void HiZOcclusionApp::scheduleReadbacks()
{
    if (!T3D_AGENT.getRenderCapabilities().supportsReadback)
    {
        ++mSkipCount;
        T3D_LOG_INFO(LOG_TAG_APP, "HiZOcclusionApp : [SKIP] GPU readback not supported on current backend");
        return;
    }

    if (mCheckMinOut != nullptr) { mHCheckMin = mCheckMinOut->map(ReadbackRegion{}); }
    if (mCheckMaxOut != nullptr) { mHCheckMax = mCheckMaxOut->map(ReadbackRegion{}); }

    if (mHiZMaxSrc != nullptr && mHiZMinSrc != nullptr)
    {
        ReadbackRegion mip2; mip2.mipLevel = 2u;
        mHSceneHiZMax = mHiZMaxSrc->map(mip2);
        mHSceneHiZMin = mHiZMinSrc->map(mip2);
    }

    if (mCopy2DDst != nullptr) { mHCopy2D = mCopy2DDst->map(ReadbackRegion{}); }
    if (mCopyMipDst != nullptr)
    {
        ReadbackRegion r0; r0.mipLevel = 0u;
        ReadbackRegion r1; r1.mipLevel = 1u;
        ReadbackRegion r2; r2.mipLevel = 2u;
        mHCopyMip0 = mCopyMipDst->map(r0);
        mHCopyMip1 = mCopyMipDst->map(r1);
        mHCopyMip2 = mCopyMipDst->map(r2);
    }
    if (mCopyArrayDst != nullptr)
    {
        ReadbackRegion s0; s0.arraySlice = 0u;
        ReadbackRegion s1; s1.arraySlice = 1u;
        ReadbackRegion s2; s2.arraySlice = 2u;
        mHCopyArrS0 = mCopyArrayDst->map(s0);
        mHCopyArrS1 = mCopyArrayDst->map(s1);
        mHCopyArrS2 = mCopyArrayDst->map(s2);
    }
    if (mCopyCubeFaceDst != nullptr) { mHCopyCubeFace = mCopyCubeFaceDst->map(ReadbackRegion{}); }
    if (mCopyBC3Dst != nullptr)      { mHCopyBC3      = mCopyBC3Dst->map(ReadbackRegion{}); }
}

//------------------------------------------------------------------------------

void HiZOcclusionApp::verifyReadbacks()
{
    if (!T3D_AGENT.getRenderCapabilities().supportsReadback)
    {
        return;
    }

    auto verifyBytes = [this](const char *label, Texture *tex, ReadbackHandle handle,
        const std::vector<uint8_t> &expected)
    {
        if (tex == nullptr || !handle.isValid())
        {
            ++mSkipCount;
            T3D_LOG_INFO(LOG_TAG_APP, "HiZOcclusionApp : [SKIP] %s", label);
            return;
        }
        Buffer dst;
        const TResult ret = tex->unmap(handle, dst);
        if (T3D_FAILED(ret))
        {
            recordCheck(label, false);
            return;
        }
        const size_t bad = countByteMismatches(dst.Data, dst.DataSize, expected);
        dst.release();
        if (bad == 0u)
        {
            ++mPassCount;
            T3D_LOG_INFO(LOG_TAG_APP, "HiZOcclusionApp : [PASS] %s (mismatched=0, bytes=%zu)", label, expected.size());
        }
        else
        {
            ++mFailCount;
            T3D_LOG_ERROR(LOG_TAG_APP, "HiZOcclusionApp : [FAIL] %s (mismatched=%zu / %zu)", label, bad, expected.size());
        }
    };

    // 1. 硬件 Min / Max 归约采样器精确数值读回验证（与普通线性均值形成鲜明对比）
    auto verifyFloat2x2 = [this](const char *label, Texture *tex, ReadbackHandle handle, const float expected[4])
    {
        if (tex == nullptr || !handle.isValid())
        {
            ++mSkipCount;
            T3D_LOG_INFO(LOG_TAG_APP, "HiZOcclusionApp : [SKIP] %s", label);
            return;
        }
        Buffer dst;
        const TResult ret = tex->unmap(handle, dst);
        if (T3D_FAILED(ret) || dst.Data == nullptr || dst.DataSize < 4u * sizeof(float))
        {
            dst.release();
            recordCheck(label, false);
            return;
        }
        float actual[4] = { 0, 0, 0, 0 };
        std::memcpy(actual, dst.Data, sizeof(actual));
        dst.release();

        float maxErr = 0.0f;
        for (int i = 0; i < 4; ++i)
        {
            maxErr = std::max(maxErr, std::fabs(actual[i] - expected[i]));
        }
        if (maxErr < 2e-3f)
        {
            ++mPassCount;
            T3D_LOG_INFO(LOG_TAG_APP,
                "HiZOcclusionApp : [PASS] %s => [%.3f, %.3f, %.3f, %.3f] (maxErr=%.5f, mode=%s)",
                label, actual[0], actual[1], actual[2], actual[3], maxErr,
                mUseHardwareMinMax ? "HW_MINMAX" : "SW_4TAP");
        }
        else
        {
            ++mFailCount;
            T3D_LOG_ERROR(LOG_TAG_APP,
                "HiZOcclusionApp : [FAIL] %s => got [%.3f, %.3f, %.3f, %.3f], exp [%.3f, %.3f, %.3f, %.3f]",
                label, actual[0], actual[1], actual[2], actual[3],
                expected[0], expected[1], expected[2], expected[3]);
        }
    };

    verifyFloat2x2("SamplerReduction kMin 4x4->2x2 exact values", mCheckMinOut.get(), mHCheckMin, kExpectedMin2x2);
    verifyFloat2x2("SamplerReduction kMax 4x4->2x2 exact values", mCheckMaxOut.get(), mHCheckMax, kExpectedMax2x2);

    // 2. 实时场景 Hi-Z 金字塔 mip 2 (64x64) 物理约束校验：全图 minZ <= maxZ 且剪影处存在真实深度跳变
    if (mHiZMaxSrc != nullptr && mHiZMinSrc != nullptr && mHSceneHiZMax.isValid() && mHSceneHiZMin.isValid())
    {
        Buffer bufMax, bufMin;
        const TResult rMax = mHiZMaxSrc->unmap(mHSceneHiZMax, bufMax);
        const TResult rMin = mHiZMinSrc->unmap(mHSceneHiZMin, bufMin);
        const size_t count = 64u * 64u;
        if (T3D_SUCCEEDED(rMax) && T3D_SUCCEEDED(rMin)
            && bufMax.DataSize >= count * sizeof(float) && bufMin.DataSize >= count * sizeof(float))
        {
            const float *pMax = reinterpret_cast<const float *>(bufMax.Data);
            const float *pMin = reinterpret_cast<const float *>(bufMin.Data);
            uint32_t violations = 0;
            uint32_t edgeTexels = 0;
            float peakSpread = 0.0f;
            for (size_t i = 0; i < count; ++i)
            {
                if (pMin[i] > pMax[i] + 1e-3f) { ++violations; }
                const float sp = pMax[i] - pMin[i];
                if (sp > peakSpread) { peakSpread = sp; }
                if (sp > 0.08f) { ++edgeTexels; }
            }
            const bool ok = (violations == 0u && edgeTexels > 16u && peakSpread > 0.15f);
            if (ok)
            {
                ++mPassCount;
                T3D_LOG_INFO(LOG_TAG_APP,
                    "HiZOcclusionApp : [PASS] Scene Hi-Z mip2 (64x64) invariant minZ<=maxZ (violations=0, edgeTexels=%u, peakSpread=%.3f)",
                    edgeTexels, peakSpread);
            }
            else
            {
                ++mFailCount;
                T3D_LOG_ERROR(LOG_TAG_APP,
                    "HiZOcclusionApp : [FAIL] Scene Hi-Z mip2 invariant (violations=%u, edgeTexels=%u, peakSpread=%.3f)",
                    violations, edgeTexels, peakSpread);
            }
        }
        else
        {
            recordCheck("Scene Hi-Z mip2 unmap", false);
        }
        bufMax.release();
        bufMin.release();
    }

    // 3. copyTexture 全场景逐字节读回校验
    verifyBytes("CopyTexture 2D partial TextureBox + dstX/dstY", mCopy2DDst.get(), mHCopy2D, mExp2DPartial);
    verifyBytes("CopyTexture 2D multi-mip chain mip0 (64x64)", mCopyMipDst.get(), mHCopyMip0, mExpMip0);
    verifyBytes("CopyTexture 2D multi-mip chain mip1 (32x32)", mCopyMipDst.get(), mHCopyMip1, mExpMip1);
    verifyBytes("CopyTexture 2D multi-mip chain mip2 (16x16)", mCopyMipDst.get(), mHCopyMip2, mExpMip2);
    verifyBytes("CopyTexture 2DArray slice0 untouched", mCopyArrayDst.get(), mHCopyArrS0, mExpArraySlice0);
    verifyBytes("CopyTexture same-resource 2DArray slice0->slice1", mCopyArrayDst.get(), mHCopyArrS1, mExpArraySlice1);
    verifyBytes("CopyTexture 2D -> 2DArray slice2", mCopyArrayDst.get(), mHCopyArrS2, mExpArraySlice2);
    verifyBytes("CopyTexture Cubemap face4(+Z) -> 2D", mCopyCubeFaceDst.get(), mHCopyCubeFace, mExpCubeFace4);
    verifyBytes("CopyTexture BC3 4x4 block-aligned partial Box", mCopyBC3Dst.get(), mHCopyBC3, mExpBC3Partial);
}

//------------------------------------------------------------------------------
// 材质构建辅助
//------------------------------------------------------------------------------

MaterialPtr HiZOcclusionApp::createHarborMaterial(const String &name, const Vector4 &baseColor,
    Real surfaceType, Real tile)
{
    ShaderPtr sh = (mHiZEnabled && mHarborSurfaceShader != nullptr) ? mHarborSurfaceShader : mFallbackShader;
    if (sh == nullptr)
    {
        return nullptr;
    }

    MaterialPtr mat = T3D_MATERIAL_MGR.createMaterial(name, sh.get());
    mat->setVector("gBaseColor", baseColor);
    mat->setVector("gCameraPos", Vector4(0.0f, 6.0f, 16.0f, 0.0f));
    mat->setVector("gLightDir", Vector4(-0.55f, 0.42f, -0.72f, mHiZEnabled ? 1.0f : 0.0f));
    mat->setVector("gSurfaceParams", Vector4(surfaceType, tile, 2.0f, 1.0f));
    if (mHiZEnabled && sh == mHarborSurfaceShader)
    {
        mat->setTexture("gHiZMax", mHiZMaxSrc->getUUID());
        mat->setTexture("gHiZMin", mHiZMinSrc->getUUID());
    }
    mMaterials.push_back(mat);
    if (mHarborBehaviour != nullptr)
    {
        mHarborBehaviour->addSurfaceMaterial(mat.get());
    }
    return mat;
}

MaterialPtr HiZOcclusionApp::createBeaconMaterial(const String &name, const Vector4 &color)
{
    ShaderPtr sh = (mHiZEnabled && mDroneBeaconShader != nullptr) ? mDroneBeaconShader : mFallbackShader;
    if (sh == nullptr)
    {
        return nullptr;
    }

    MaterialPtr mat = T3D_MATERIAL_MGR.createMaterial(name, sh.get());
    if (mHiZEnabled && sh == mDroneBeaconShader)
    {
        mat->setVector("gBeaconColor", color);
        mat->setVector("gBeaconMisc", Vector4(0.0f, kDepthNear, kDepthFar, 2.0f));
        mat->setTexture("gHiZMax", mHiZMaxSrc->getUUID());
        mat->setTexture("gHiZMin", mHiZMinSrc->getUUID());
        if (mHarborBehaviour != nullptr)
        {
            mHarborBehaviour->addBeaconMaterial(mat.get());
        }
    }
    else
    {
        mat->setVector("gBaseColor", color);
        mat->setVector("gLightDir", Vector4(0.0f, 1.0f, 0.0f, 0.0f));
    }
    mMaterials.push_back(mat);
    return mat;
}

MaterialPtr HiZOcclusionApp::createReduceMaterial(const String &name, Texture *srcTex,
    uint32_t srcMip, uint32_t srcSize, bool isMax)
{
    ShaderPtr sh = mUseHardwareMinMax ? mHiZReduceHWShader : mHiZReduceSWShader;
    MaterialPtr mat = T3D_MATERIAL_MGR.createMaterial(name, sh.get());
    mat->setTexture("gSrcDepth", srcTex->getUUID());
    const Real inv = 1.0f / static_cast<Real>(std::max(srcSize, 1u));
    mat->setVector("gReduceParams", Vector4(static_cast<Real>(srcMip), inv, inv, isMax ? 1.0f : 0.0f));
    mMaterials.push_back(mat);
    return mat;
}

//------------------------------------------------------------------------------
// 几何构建与挂接辅助
//------------------------------------------------------------------------------

MeshPtr HiZOcclusionApp::createMeshFromData(const String &name, const Tiny3D::UUID &matUUID,
    const Tiny3D::UUID &depthMatUUID,
    const std::vector<Vertex> &verts, const std::vector<uint16_t> &indices)
{
    VertexAttributes attrs(3);
    attrs[0] = VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3, VertexAttribute::Semantic::E_VAS_POSITION, 0);
    attrs[1] = VertexAttribute(0, sizeof(Vector3), VertexAttribute::Type::E_VAT_FLOAT3, VertexAttribute::Semantic::E_VAS_NORMAL, 0);
    attrs[2] = VertexAttribute(0, sizeof(Vector3) * 2, VertexAttribute::Type::E_VAT_FLOAT2, VertexAttribute::Semantic::E_VAS_TEXCOORD, 0);

    Buffer vb = makeOwnedBuffer(verts.data(), sizeof(Vertex) * verts.size());
    Vertices vbs(1, vb);
    VertexStrides strides(1, sizeof(Vertex));
    VertexOffsets offsets(1, 0);

    Buffer ibMain = makeOwnedBuffer(indices.data(), sizeof(uint16_t) * indices.size());
    String mainName = kSubMeshMain;
    SubMeshPtr subMain = SubMesh::create(mainName, matUUID, PrimitiveType::kTriangleList, std::move(ibMain), true);
    SubMeshes subs;
    subs.emplace(mainName, subMain);

    if (depthMatUUID != Tiny3D::UUID::INVALID)
    {
        Buffer ibDepth = makeOwnedBuffer(indices.data(), sizeof(uint16_t) * indices.size());
        String depthName = kSubMeshDepth;
        SubMeshPtr subDepth = SubMesh::create(depthName, depthMatUUID, PrimitiveType::kTriangleList, std::move(ibDepth), true);
        subs.emplace(depthName, subDepth);
    }

    return T3D_MESH_MGR.createMesh(name, std::move(attrs), std::move(vbs), std::move(strides), std::move(offsets), std::move(subs));
}

MeshPtr HiZOcclusionApp::buildBoxMesh(const String &name, const Tiny3D::UUID &matUUID,
    const Tiny3D::UUID &depthMatUUID, const Vector3 &e, std::vector<Vertex> &outVerts)
{
    outVerts.clear();
    std::vector<uint16_t> indices;
    auto addFace = [&](const Vector3 &n, const Vector3 &p0, const Vector3 &p1, const Vector3 &p2, const Vector3 &p3)
    {
        const uint16_t base = static_cast<uint16_t>(outVerts.size());
        outVerts.push_back({ p0, n, Vector2(0, 0) });
        outVerts.push_back({ p1, n, Vector2(1, 0) });
        outVerts.push_back({ p2, n, Vector2(1, 1) });
        outVerts.push_back({ p3, n, Vector2(0, 1) });
        indices.push_back(base + 0); indices.push_back(base + 1); indices.push_back(base + 2);
        indices.push_back(base + 0); indices.push_back(base + 2); indices.push_back(base + 3);
    };

    addFace(Vector3( 0,  0,  1), Vector3(-e.x(), -e.y(),  e.z()), Vector3( e.x(), -e.y(),  e.z()), Vector3( e.x(),  e.y(),  e.z()), Vector3(-e.x(),  e.y(),  e.z()));
    addFace(Vector3( 0,  0, -1), Vector3( e.x(), -e.y(), -e.z()), Vector3(-e.x(), -e.y(), -e.z()), Vector3(-e.x(),  e.y(), -e.z()), Vector3( e.x(),  e.y(), -e.z()));
    addFace(Vector3( 1,  0,  0), Vector3( e.x(), -e.y(),  e.z()), Vector3( e.x(), -e.y(), -e.z()), Vector3( e.x(),  e.y(), -e.z()), Vector3( e.x(),  e.y(),  e.z()));
    addFace(Vector3(-1,  0,  0), Vector3(-e.x(), -e.y(), -e.z()), Vector3(-e.x(), -e.y(),  e.z()), Vector3(-e.x(),  e.y(),  e.z()), Vector3(-e.x(),  e.y(), -e.z()));
    addFace(Vector3( 0,  1,  0), Vector3(-e.x(),  e.y(),  e.z()), Vector3( e.x(),  e.y(),  e.z()), Vector3( e.x(),  e.y(), -e.z()), Vector3(-e.x(),  e.y(), -e.z()));
    addFace(Vector3( 0, -1,  0), Vector3(-e.x(), -e.y(), -e.z()), Vector3( e.x(), -e.y(), -e.z()), Vector3( e.x(), -e.y(),  e.z()), Vector3(-e.x(), -e.y(),  e.z()));

    return createMeshFromData(name, matUUID, depthMatUUID, outVerts, indices);
}

MeshPtr HiZOcclusionApp::buildSphereMesh(const String &name, const Tiny3D::UUID &matUUID,
    const Tiny3D::UUID &depthMatUUID, Real radius, uint32_t stacks, uint32_t slices,
    std::vector<Vertex> &outVerts)
{
    outVerts.clear();
    std::vector<uint16_t> indices;
    for (uint32_t i = 0; i <= stacks; ++i)
    {
        const Real v = static_cast<Real>(i) / static_cast<Real>(stacks);
        const Real phi = v * Math::PI;
        const Real sinP = std::sin(phi);
        const Real cosP = std::cos(phi);
        for (uint32_t j = 0; j <= slices; ++j)
        {
            const Real u = static_cast<Real>(j) / static_cast<Real>(slices);
            const Real theta = u * Math::TWO_PI;
            const Vector3 n(sinP * std::cos(theta), cosP, sinP * std::sin(theta));
            outVerts.push_back({ n * radius, n, Vector2(u, v) });
        }
    }
    const uint32_t stride = slices + 1u;
    for (uint32_t i = 0; i < stacks; ++i)
    {
        for (uint32_t j = 0; j < slices; ++j)
        {
            const uint16_t a = static_cast<uint16_t>(i * stride + j);
            const uint16_t b = static_cast<uint16_t>((i + 1u) * stride + j);
            const uint16_t c = static_cast<uint16_t>((i + 1u) * stride + j + 1u);
            const uint16_t d = static_cast<uint16_t>(i * stride + j + 1u);
            indices.push_back(a); indices.push_back(b); indices.push_back(c);
            indices.push_back(a); indices.push_back(c); indices.push_back(d);
        }
    }
    return createMeshFromData(name, matUUID, depthMatUUID, outVerts, indices);
}

MeshPtr HiZOcclusionApp::buildCylinderMesh(const String &name, const Tiny3D::UUID &matUUID,
    const Tiny3D::UUID &depthMatUUID, Real radius, Real height, uint32_t slices,
    std::vector<Vertex> &outVerts)
{
    outVerts.clear();
    std::vector<uint16_t> indices;
    const uint16_t sideBase = static_cast<uint16_t>(outVerts.size());
    for (uint32_t i = 0; i <= slices; ++i)
    {
        const Real u = static_cast<Real>(i) / static_cast<Real>(slices);
        const Real a = u * Math::TWO_PI;
        const Real cx = std::cos(a), sz = std::sin(a);
        const Vector3 n(cx, 0.0f, sz);
        outVerts.push_back({ Vector3(cx * radius, 0.0f, sz * radius), n, Vector2(u, 0.0f) });
        outVerts.push_back({ Vector3(cx * radius, height, sz * radius), n, Vector2(u, 1.0f) });
    }
    for (uint32_t i = 0; i < slices; ++i)
    {
        const uint16_t b0 = static_cast<uint16_t>(sideBase + i * 2u);
        indices.push_back(b0 + 0); indices.push_back(b0 + 2); indices.push_back(b0 + 3);
        indices.push_back(b0 + 0); indices.push_back(b0 + 3); indices.push_back(b0 + 1);
    }
    // 顶盖
    const uint16_t topCenter = static_cast<uint16_t>(outVerts.size());
    outVerts.push_back({ Vector3(0.0f, height, 0.0f), Vector3::UP, Vector2(0.5f, 0.5f) });
    for (uint32_t i = 0; i <= slices; ++i)
    {
        const Real a = (static_cast<Real>(i) / static_cast<Real>(slices)) * Math::TWO_PI;
        outVerts.push_back({ Vector3(std::cos(a) * radius, height, std::sin(a) * radius),
            Vector3::UP, Vector2(0.5f + 0.5f * std::cos(a), 0.5f + 0.5f * std::sin(a)) });
    }
    for (uint32_t i = 0; i < slices; ++i)
    {
        indices.push_back(topCenter);
        indices.push_back(static_cast<uint16_t>(topCenter + 1u + i + 1u));
        indices.push_back(static_cast<uint16_t>(topCenter + 1u + i));
    }
    return createMeshFromData(name, matUUID, depthMatUUID, outVerts, indices);
}

MeshPtr HiZOcclusionApp::buildFullscreenQuadMesh(const String &name, const Tiny3D::UUID &matUUID,
    std::vector<Vertex> &outVerts)
{
    outVerts =
    {
        { Vector3(-1.0f, -1.0f, 0.0f), Vector3(0, 0, 1), Vector2(0, 0) },
        { Vector3( 1.0f, -1.0f, 0.0f), Vector3(0, 0, 1), Vector2(1, 0) },
        { Vector3( 1.0f,  1.0f, 0.0f), Vector3(0, 0, 1), Vector2(1, 1) },
        { Vector3(-1.0f,  1.0f, 0.0f), Vector3(0, 0, 1), Vector2(0, 1) },
    };
    const std::vector<uint16_t> indices = { 0, 1, 2, 0, 2, 3 };
    return createMeshFromData(name, matUUID, Tiny3D::UUID::INVALID, outVerts, indices);
}

MeshPtr HiZOcclusionApp::buildMonitorQuadMesh(const String &name, const Tiny3D::UUID &matUUID,
    const Tiny3D::UUID &depthMatUUID, Real halfW, Real halfH, std::vector<Vertex> &outVerts)
{
    // 大屏正面朝 +Z，uv.y=0 在大屏顶部（与 D3D11 RT 顶行一致，GL4 Shader 内部翻转）
    outVerts =
    {
        { Vector3(-halfW,  halfH, 0.0f), Vector3(0, 0, 1), Vector2(0.0f, 0.0f) },
        { Vector3( halfW,  halfH, 0.0f), Vector3(0, 0, 1), Vector2(1.0f, 0.0f) },
        { Vector3( halfW, -halfH, 0.0f), Vector3(0, 0, 1), Vector2(1.0f, 1.0f) },
        { Vector3(-halfW, -halfH, 0.0f), Vector3(0, 0, 1), Vector2(0.0f, 1.0f) },
    };
    const std::vector<uint16_t> indices = { 0, 1, 2, 0, 2, 3 };
    return createMeshFromData(name, matUUID, depthMatUUID, outVerts, indices);
}

Transform3DPtr HiZOcclusionApp::attachMesh(Transform3D *parent, const String &name, const Vector3 &pos,
    Mesh *mesh, const std::vector<Vertex> &verts, uint32_t cameraMask,
    bool addDepthProxy, const Quaternion &rot)
{
    Real minX = -1.0f, maxX = 1.0f, minY = -1.0f, maxY = 1.0f, minZ = -1.0f, maxZ = 1.0f;
    if (!verts.empty())
    {
        minX = maxX = verts[0].position.x();
        minY = maxY = verts[0].position.y();
        minZ = maxZ = verts[0].position.z();
        for (const auto &v : verts)
        {
            minX = std::min(minX, v.position.x()); maxX = std::max(maxX, v.position.x());
            minY = std::min(minY, v.position.y()); maxY = std::max(maxY, v.position.y());
            minZ = std::min(minZ, v.position.z()); maxZ = std::max(maxZ, v.position.z());
        }
    }

    GameObjectPtr go = GameObject::create(name);
    go->setCameraMask(addDepthProxy ? (cameraMask | kDepthLayerMask) : cameraMask);
    Transform3DPtr xform = go->addComponent<Transform3D>();
    xform->setPosition(pos);
    xform->setOrientation(rot);
    parent->addChild(xform);

    if (addDepthProxy && mesh->getSubMesh(kSubMeshDepth) != nullptr)
    {
        // 可见几何与深度代理拆成平级子物体，确保深度相机只画深度材质、场景相机只画可见材质
        GameObjectPtr vGO = GameObject::create(name + "_Vis");
        vGO->setCameraMask(cameraMask);
        Transform3DPtr vXf = vGO->addComponent<Transform3D>();
        xform->addChild(vXf);
        GeometryPtr vGeom = vGO->addComponent<Geometry>();
        vGeom->setMeshObject(mesh, mesh->getSubMesh(kSubMeshMain));
        AabbBoundPtr vBound = vGO->addComponent<AabbBound>();
        vBound->setParams(minX - 0.1f, maxX + 0.1f, minY - 0.1f, maxY + 0.1f, minZ - 0.1f, maxZ + 0.1f);

        GameObjectPtr dGO = GameObject::create(name + "_DepthProxy");
        dGO->setCameraMask(kDepthLayerMask);
        Transform3DPtr dXf = dGO->addComponent<Transform3D>();
        xform->addChild(dXf);
        GeometryPtr dGeom = dGO->addComponent<Geometry>();
        dGeom->setMeshObject(mesh, mesh->getSubMesh(kSubMeshDepth));
        AabbBoundPtr dBound = dGO->addComponent<AabbBound>();
        dBound->setParams(minX - 0.1f, maxX + 0.1f, minY - 0.1f, maxY + 0.1f, minZ - 0.1f, maxZ + 0.1f);
    }
    else
    {
        GeometryPtr geom = go->addComponent<Geometry>();
        geom->setMeshObject(mesh, mesh->getSubMesh(kSubMeshMain));
        AabbBoundPtr bound = go->addComponent<AabbBound>();
        bound->setParams(minX - 0.1f, maxX + 0.1f, minY - 0.1f, maxY + 0.1f, minZ - 0.1f, maxZ + 0.1f);
    }

    return xform;
}
