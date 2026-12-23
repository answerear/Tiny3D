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

#include "ClearColorMRTApp.h"
#include "ClearColorMRTBehaviour.h"
#include "ClearColorMRTShaders.h"
#include "../Common/BarSceneGeometry.h"
#include "T3DRmlCanvas.h"
#include "UI/T3DUISystem.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/EventListener.h>

#define ARCHIVE_TYPE_FS         "FileSystem"
#define ARCHIVE_TYPE_ANDROID    "AndroidAsset"


using namespace Tiny3D;

ClearColorMRTApp theApp;

namespace
{
    using BarVertex = SampleBarScene::BarVertexRGBA;

    constexpr uint32_t kOpaqueLayerMask      = 1u << 0;
    constexpr uint32_t kBottleLayerMask      = 1u << 1;
    constexpr uint32_t kResolveLayerMask     = 1u << 2;
    constexpr uint32_t kGlassLayerMask       = 1u << 3;
    constexpr uint32_t kPresentQuadLayerMask = 1u << 4;
    constexpr uint32_t kAllLayerMasks        = kOpaqueLayerMask | kBottleLayerMask
        | kResolveLayerMask | kGlassLayerMask | kPresentQuadLayerMask;

    const ColorRGBA kSceneClearColor(0.02f, 0.02f, 0.025f, 0.0f);

    void computeBounds(const TArray<BarVertex> &verts, Vector3 &outMin, Vector3 &outMax)
    {
        if (verts.empty())
        {
            outMin = Vector3::ZERO;
            outMax = Vector3::ZERO;
            return;
        }
        outMin = verts[0].position;
        outMax = verts[0].position;
        for (const BarVertex &v : verts)
        {
            outMin = Vector3(std::min(outMin.x(), v.position.x()), std::min(outMin.y(), v.position.y()), std::min(outMin.z(), v.position.z()));
            outMax = Vector3(std::max(outMax.x(), v.position.x()), std::max(outMax.y(), v.position.y()), std::max(outMax.z(), v.position.z()));
        }
    }

    MeshPtr createBarMeshFromArrays(const String &meshName, const TArray<BarVertex> &allVerts, SubMeshes &&subMeshes)
    {
        if (allVerts.empty() || subMeshes.empty())
        {
            return nullptr;
        }

        VertexAttributes attributes;
        attributes.push_back(VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_POSITION, 0));
        attributes.push_back(VertexAttribute(0, sizeof(Vector3), VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_NORMAL, 0));
        attributes.push_back(VertexAttribute(0, sizeof(Vector3) * 2, VertexAttribute::Type::E_VAT_FLOAT4,
            VertexAttribute::Semantic::E_VAS_DIFFUSE, 0));

        Buffer vb;
        vb.DataSize = sizeof(BarVertex) * allVerts.size();
        vb.Data = T3D_POD_NEW_ARRAY(uint8_t, vb.DataSize);
        memcpy(vb.Data, allVerts.data(), vb.DataSize);

        Vertices vertexBuffers(1);
        vertexBuffers[0] = vb;
        VertexStrides strides(1, sizeof(BarVertex));
        VertexOffsets offsets(1, 0);

        return T3D_MESH_MGR.createMesh(meshName, std::move(attributes),
            std::move(vertexBuffers), std::move(strides), std::move(offsets), std::move(subMeshes));
    }

    MeshPtr createFullscreenTriangleMesh(const String &meshName, const String &subName, const Tiny3D::UUID &matUUID)
    {
        const TArray<BarVertex> verts =
        {
            { Vector3(-1.0f, -1.0f, 0.0f), Vector3::ZERO, { 1.0f, 1.0f, 1.0f, 1.0f } },
            { Vector3(-1.0f,  3.0f, 0.0f), Vector3::ZERO, { 1.0f, 1.0f, 1.0f, 1.0f } },
            { Vector3( 3.0f, -1.0f, 0.0f), Vector3::ZERO, { 1.0f, 1.0f, 1.0f, 1.0f } },
        };
        SubMeshes subMeshes;
        SubMeshPtr sub = SubMesh::create(subName, matUUID, PrimitiveType::kTriangleList, Buffer(), false);
        sub->setVertexRange(0, static_cast<uint32_t>(verts.size()));
        subMeshes.emplace(subName, sub);
        return createBarMeshFromArrays(meshName, verts, std::move(subMeshes));
    }

    GeometryPtr createSceneGeometryObject(const String &name, Transform3D *parent,
        Mesh *mesh, const String &subMeshName, uint32_t cameraMask,
        const Vector3 *minPt, const Vector3 *maxPt, bool useSharedMaterial)
    {
        GameObjectPtr go = GameObject::create(name);
        go->setCameraMask(cameraMask);
        Transform3DPtr xform = go->addComponent<Transform3D>();
        parent->addChild(xform);

        GeometryPtr geom = go->addComponent<Geometry>();
        geom->setUseSharedMaterial(useSharedMaterial);
        SubMeshPtr subMesh = (mesh != nullptr) ? mesh->getSubMesh(subMeshName) : nullptr;
        geom->setMeshObject(mesh, subMesh.get());

        if (minPt != nullptr && maxPt != nullptr)
        {
            AabbBoundPtr bound = go->addComponent<AabbBound>();
            bound->setParams(minPt->x(), maxPt->x(), minPt->y(), maxPt->y(), minPt->z(), maxPt->z());
            geom->setRenderBound(bound.get());
        }
        return geom;
    }

    void configureSingleMipClampSampler(RenderTexture *tex, FilterOptions filter)
    {
        if (tex == nullptr)
        {
            return;
        }
        SamplerDesc desc;
        desc.MinFilter = filter;
        desc.MagFilter = filter;
        desc.MipFilter = FilterOptions::kNone;
        desc.AddressU = TextureAddressMode::kClamp;
        desc.AddressV = TextureAddressMode::kClamp;
        desc.AddressW = TextureAddressMode::kClamp;
        tex->setSamplerDesc(desc);
    }

    class ClearMRTHudClickListener : public Rml::EventListener
    {
    public:
        explicit ClearMRTHudClickListener(std::function<void()> callback)
            : mCallback(std::move(callback))
        {
        }

        void ProcessEvent(Rml::Event &event) override
        {
            event.StopPropagation();
            if (mCallback)
            {
                mCallback();
            }
        }

    private:
        std::function<void()> mCallback;
    };

    float halfToFloat(uint16_t h)
    {
        const uint32_t sign = (static_cast<uint32_t>(h & 0x8000u)) << 16;
        const uint32_t exp = (h >> 10) & 0x1Fu;
        const uint32_t mant = h & 0x03FFu;
        uint32_t bits = 0;
        if (exp == 0)
        {
            if (mant == 0)
            {
                bits = sign;
            }
            else
            {
                uint32_t e = 127 - 14;
                uint32_t m = mant;
                while ((m & 0x0400u) == 0)
                {
                    m <<= 1;
                    --e;
                }
                m &= 0x03FFu;
                bits = sign | (e << 23) | (m << 13);
            }
        }
        else if (exp == 31)
        {
            bits = sign | 0x7F800000u | (mant << 13);
        }
        else
        {
            bits = sign | ((exp + (127 - 15)) << 23) | (mant << 13);
        }
        float out = 0.0f;
        std::memcpy(&out, &bits, sizeof(out));
        return out;
    }

    uint8_t normToU8(float v)
    {
        const float clamped = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
        return static_cast<uint8_t>(std::lround(clamped * 255.0f));
    }

    bool verifyUniformRGBA8(const Buffer &buf, uint32_t w, uint32_t h, const ColorRGBA &expected,
        uint32_t &outMismatches)
    {
        outMismatches = 0;
        if (buf.Data == nullptr || buf.DataSize < static_cast<size_t>(w) * h * 4u)
            return false;

        const uint8_t exp[4] = {
            normToU8(expected.red()), normToU8(expected.green()),
            normToU8(expected.blue()), normToU8(expected.alpha())
        };
        for (uint32_t i = 0; i < w * h; ++i)
        {
            const uint8_t *px = buf.Data + static_cast<size_t>(i) * 4u;
            for (int c = 0; c < 4; ++c)
            {
                const int diff = std::abs(static_cast<int>(px[c]) - static_cast<int>(exp[c]));
                if (diff > 1)
                {
                    ++outMismatches;
                    break;
                }
            }
        }
        return outMismatches == 0;
    }

    bool verifyUniformRGBA16F(const Buffer &buf, uint32_t w, uint32_t h, const ColorRGBA &expected,
        uint32_t &outMismatches)
    {
        outMismatches = 0;
        if (buf.Data == nullptr || buf.DataSize < static_cast<size_t>(w) * h * 8u)
            return false;

        const float exp[4] = { expected.red(), expected.green(), expected.blue(), expected.alpha() };
        const uint16_t *px16 = reinterpret_cast<const uint16_t *>(buf.Data);
        for (uint32_t i = 0; i < w * h; ++i)
        {
            for (int c = 0; c < 4; ++c)
            {
                const float v = halfToFloat(px16[i * 4u + c]);
                if (std::fabs(v - exp[c]) > 0.01f)
                {
                    ++outMismatches;
                    break;
                }
            }
        }
        return outMismatches == 0;
    }

    bool verifyUniformR32U(const Buffer &buf, uint32_t w, uint32_t h, uint32_t expected,
        uint32_t &outMismatches)
    {
        outMismatches = 0;
        if (buf.Data == nullptr || buf.DataSize < static_cast<size_t>(w) * h * 4u)
            return false;

        const uint32_t *px = reinterpret_cast<const uint32_t *>(buf.Data);
        for (uint32_t i = 0; i < w * h; ++i)
        {
            if (px[i] != expected)
            {
                ++outMismatches;
            }
        }
        return outMismatches == 0;
    }

    bool verifyRectRGBA8(const Buffer &buf, uint32_t w, uint32_t h,
        const ClearRect &rect, const ColorRGBA &inside, const ColorRGBA &outside,
        uint32_t &outMismatches)
    {
        outMismatches = 0;
        if (buf.Data == nullptr || buf.DataSize < static_cast<size_t>(w) * h * 4u)
            return false;

        const uint8_t expIn[4] = {
            normToU8(inside.red()), normToU8(inside.green()),
            normToU8(inside.blue()), normToU8(inside.alpha())
        };
        const uint8_t expOut[4] = {
            normToU8(outside.red()), normToU8(outside.green()),
            normToU8(outside.blue()), normToU8(outside.alpha())
        };

        for (uint32_t y = 0; y < h; ++y)
        {
            for (uint32_t x = 0; x < w; ++x)
            {
                const bool in = (static_cast<int32_t>(x) >= rect.x
                    && static_cast<int32_t>(x) < rect.x + static_cast<int32_t>(rect.width)
                    && static_cast<int32_t>(y) >= rect.y
                    && static_cast<int32_t>(y) < rect.y + static_cast<int32_t>(rect.height));
                const uint8_t *exp = in ? expIn : expOut;
                const uint8_t *px = buf.Data + (static_cast<size_t>(y) * w + x) * 4u;
                for (int c = 0; c < 4; ++c)
                {
                    if (std::abs(static_cast<int>(px[c]) - static_cast<int>(exp[c])) > 1)
                    {
                        ++outMismatches;
                        break;
                    }
                }
            }
        }
        return outMismatches == 0;
    }

    bool verifyRectRGBA16F(const Buffer &buf, uint32_t w, uint32_t h,
        const ClearRect &rect, const ColorRGBA &inside, const ColorRGBA &outside,
        uint32_t &outMismatches)
    {
        outMismatches = 0;
        if (buf.Data == nullptr || buf.DataSize < static_cast<size_t>(w) * h * 8u)
            return false;

        const float expIn[4] = { inside.red(), inside.green(), inside.blue(), inside.alpha() };
        const float expOut[4] = { outside.red(), outside.green(), outside.blue(), outside.alpha() };
        const uint16_t *px16 = reinterpret_cast<const uint16_t *>(buf.Data);

        for (uint32_t y = 0; y < h; ++y)
        {
            for (uint32_t x = 0; x < w; ++x)
            {
                const bool in = (static_cast<int32_t>(x) >= rect.x
                    && static_cast<int32_t>(x) < rect.x + static_cast<int32_t>(rect.width)
                    && static_cast<int32_t>(y) >= rect.y
                    && static_cast<int32_t>(y) < rect.y + static_cast<int32_t>(rect.height));
                const float *exp = in ? expIn : expOut;
                const size_t base = (static_cast<size_t>(y) * w + x) * 4u;
                for (int c = 0; c < 4; ++c)
                {
                    if (std::fabs(halfToFloat(px16[base + c]) - exp[c]) > 0.01f)
                    {
                        ++outMismatches;
                        break;
                    }
                }
            }
        }
        return outMismatches == 0;
    }

    bool verifyRectR32U(const Buffer &buf, uint32_t w, uint32_t h,
        const ClearRect &rect, uint32_t inside, uint32_t outside,
        uint32_t &outMismatches)
    {
        outMismatches = 0;
        if (buf.Data == nullptr || buf.DataSize < static_cast<size_t>(w) * h * 4u)
            return false;

        const uint32_t *px = reinterpret_cast<const uint32_t *>(buf.Data);
        for (uint32_t y = 0; y < h; ++y)
        {
            for (uint32_t x = 0; x < w; ++x)
            {
                const bool in = (static_cast<int32_t>(x) >= rect.x
                    && static_cast<int32_t>(x) < rect.x + static_cast<int32_t>(rect.width)
                    && static_cast<int32_t>(y) >= rect.y
                    && static_cast<int32_t>(y) < rect.y + static_cast<int32_t>(rect.height));
                const uint32_t exp = in ? inside : outside;
                if (px[static_cast<size_t>(y) * w + x] != exp)
                {
                    ++outMismatches;
                }
            }
        }
        return outMismatches == 0;
    }
}

//------------------------------------------------------------------------------

void ClearColorMRTApp::ClearColorSelfCheck::releaseResources()
{
    mrtTarget = nullptr;
    mip1Target = nullptr;
    depthOnlyTarget = nullptr;

    auto unloadTex = [](RenderTexturePtr &tex)
    {
        if (tex != nullptr)
        {
            T3D_TEXTURE_MGR.unload(tex);
            tex = nullptr;
        }
    };
    unloadTex(rtRGBA8);
    unloadTex(rtRGBA16F);
    unloadTex(rtR32U);
    unloadTex(rtMip);
    unloadTex(rtDepth);
}

//------------------------------------------------------------------------------

ClearColorMRTApp::ClearColorMRTApp()
{
}

ClearColorMRTApp::~ClearColorMRTApp()
{
    for (int i = 0; i < 4; ++i)
    {
        delete mModeListeners[i];
        mModeListeners[i] = nullptr;
    }
    delete mCycleListener;
    mCycleListener = nullptr;
    delete mPauseListener;
    mPauseListener = nullptr;
    delete mToggleHudListener;
    mToggleHudListener = nullptr;
    delete mShowHudListener;
    mShowHudListener = nullptr;
}

//------------------------------------------------------------------------------

bool ClearColorMRTApp::recreateOffscreenTargets(uint32_t width, uint32_t height)
{
    if (width == 0 || height == 0)
    {
        return false;
    }

    releaseOffscreenTargets();

    ++mOffscreenGen;
    const String suffix = "_" + std::to_string(mOffscreenGen);

    mSceneColorTex = T3D_TEXTURE_MGR.createRenderTexture("ClearMRTSceneColor" + suffix, width, height,
        PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
    mSceneDepthTex = T3D_TEXTURE_MGR.createRenderTexture("ClearMRTSceneDepth" + suffix, width, height,
        PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, true);
    mWboitAccum = T3D_TEXTURE_MGR.createRenderTexture("ClearMRTWboitAccum" + suffix, width, height,
        PixelFormat::E_PF_R16G16B16A16_FLOAT, 1, 1, 0, true);
    mWboitReveal = T3D_TEXTURE_MGR.createRenderTexture("ClearMRTWboitReveal" + suffix, width, height,
        PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);

    if (mSceneColorTex == nullptr || mSceneDepthTex == nullptr
        || mWboitAccum == nullptr || mWboitReveal == nullptr)
    {
        T3D_LOG_ERROR(LOG_TAG_APP,
            "ClearColorMRT : failed to create %ux%u offscreen 1x scene/WBOIT render textures.", width, height);
        releaseOffscreenTargets();
        return false;
    }

    configureSingleMipClampSampler(mSceneColorTex.get(), FilterOptions::kPoint);
    configureSingleMipClampSampler(mWboitAccum.get(), FilterOptions::kPoint);
    configureSingleMipClampSampler(mWboitReveal.get(), FilterOptions::kPoint);

    mSceneTarget = RenderTarget::create(mSceneColorTex, mSceneDepthTex);
    RenderTextures wboitColors;
    wboitColors.push_back(mWboitAccum);
    wboitColors.push_back(mWboitReveal);
    mWboitTarget = RenderTarget::create(wboitColors, mSceneDepthTex);

    if (mSceneTarget == nullptr || mWboitTarget == nullptr)
    {
        T3D_LOG_ERROR(LOG_TAG_APP, "ClearColorMRT : failed to create scene/WBOIT RenderTargets.");
        releaseOffscreenTargets();
        return false;
    }

    mOffscreenWidth = width;
    mOffscreenHeight = height;

    const Real aspect = Real(width) / Real(height);
    if (mOpaqueCamera != nullptr)
    {
        mOpaqueCamera->setRenderTarget(mSceneTarget);
        mOpaqueCamera->setAspectRatio(aspect);
    }
    if (mWboitCamera != nullptr)
    {
        mWboitCamera->setRenderTarget(mWboitTarget);
        mWboitCamera->setAspectRatio(aspect);
    }
    if (mGlassAndResolveCamera != nullptr)
    {
        mGlassAndResolveCamera->setRenderTarget(mSceneTarget);
        mGlassAndResolveCamera->setAspectRatio(aspect);
    }
    if (mMainCamera != nullptr)
    {
        mMainCamera->setAspectRatio(aspect);
    }

    if (mWboitResolveMaterial != nullptr)
    {
        mWboitResolveMaterial->setTexture("gWboitAccum", mWboitAccum->getUUID());
        mWboitResolveMaterial->setTexture("gWboitReveal", mWboitReveal->getUUID());
    }
    if (mPresentMaterial != nullptr)
    {
        mPresentMaterial->setTexture("gSceneColor", mSceneColorTex->getUUID());
    }
    if (mBehaviour != nullptr)
    {
        mBehaviour->setWboitTarget(mWboitTarget);
    }

    return true;
}

//------------------------------------------------------------------------------

void ClearColorMRTApp::releaseOffscreenTargets()
{
    if (mOpaqueCamera != nullptr)
    {
        mOpaqueCamera->setRenderTarget(nullptr);
    }
    if (mWboitCamera != nullptr)
    {
        mWboitCamera->setRenderTarget(nullptr);
    }
    if (mGlassAndResolveCamera != nullptr)
    {
        mGlassAndResolveCamera->setRenderTarget(nullptr);
    }
    if (mBehaviour != nullptr)
    {
        mBehaviour->setWboitTarget(nullptr);
    }

    mWboitTarget = nullptr;
    mSceneTarget = nullptr;

    auto unloadTex = [](RenderTexturePtr &tex)
    {
        if (tex != nullptr)
        {
            T3D_TEXTURE_MGR.unload(tex);
            tex = nullptr;
        }
    };
    unloadTex(mWboitReveal);
    unloadTex(mWboitAccum);
    unloadTex(mSceneDepthTex);
    unloadTex(mSceneColorTex);
    mOffscreenWidth = 0;
    mOffscreenHeight = 0;
}

//------------------------------------------------------------------------------

TResult ClearColorMRTApp::applicationDidFinishLaunching(int32_t argc, char *argv[])
{
#if defined(T3D_OS_ANDROID)
    ArchivePtr archive = T3D_ARCHIVE_MGR.getArchive(ARCHIVE_TYPE_ANDROID, "", Archive::AccessMode::kRead);
#else
    ArchivePtr archive = T3D_ARCHIVE_MGR.getArchive(ARCHIVE_TYPE_FS, Dir::getAppPath(), Archive::AccessMode::kRead);
#endif
    if (archive != nullptr)
    {
        T3D_ASSET_MGR.init(AssetManager::Mode::kRuntime);
        T3D_ASSET_MGR.mount(archive, 0);
    }

    // 解析 CLI 启动参数
    ClearColorMRTBehaviour::BottleClearMode initialMode = ClearColorMRTBehaviour::BottleClearMode::kNormalMRT;
    bool startPaused = false;
    for (int32_t i = 1; i < argc; ++i)
    {
        if (argv[i] == nullptr)
        {
            continue;
        }
        const String arg(argv[i]);
        if (arg == "--clear-mode=1")
        {
            initialMode = ClearColorMRTBehaviour::BottleClearMode::kNormalMRT;
        }
        else if (arg == "--clear-mode=2")
        {
            initialMode = ClearColorMRTBehaviour::BottleClearMode::kBugAlphaOne;
        }
        else if (arg == "--clear-mode=3")
        {
            initialMode = ClearColorMRTBehaviour::BottleClearMode::kBugUniformZero;
        }
        else if (arg == "--clear-mode=4")
        {
            initialMode = ClearColorMRTBehaviour::BottleClearMode::kClearRectWindow;
        }
        else if (arg == "--pause")
        {
            startPaused = true;
        }
        else if (arg == "--hide-hud")
        {
            mHudVisible = false;
        }
    }

    ScenePtr scene = T3D_SCENE_MGR.createScene("ClearColorMRT");
    scene->init();
    T3D_SCENE_MGR.setCurrentScene(scene);

    GameObject *rootGO = scene->getRootGameObject();
    rootGO->setCameraMask(kAllLayerMasks);
    Transform3D *root = scene->getRootTransform();

    // 1. 标准引擎光源（1 AmbientLight + 4 PointLight：3 盏吊灯 + 1 盏展柜射灯）
    {
        AmbientLightPtr ambient = rootGO->addComponent<AmbientLight>();
        ambient->setColor(ColorRGB(0.14f, 0.12f, 0.10f));

        for (int i = 0; i < 3; ++i)
        {
            GameObjectPtr lgo = GameObject::create("BarLamp_" + std::to_string(i));
            lgo->setCameraMask(kAllLayerMasks);
            Transform3DPtr lxform = lgo->addComponent<Transform3D>();
            lxform->setPosition(SampleBarScene::kLampPos[i]);
            root->addChild(lxform);

            PointLightPtr light = lgo->addComponent<PointLight>();
            light->setColor(ColorRGB(1.0f, 0.72f, 0.42f));
            light->setDiffuseIntensity(1.85f);
            light->setSpecularIntensity(1.2f);
            light->setAttenuationConstant(1.0f);
            light->setAttenuationLinear(0.22f);
            light->setAttenuationQuadratic(0.20f);
        }

        GameObjectPtr cgo = GameObject::create("CaseLamp");
        cgo->setCameraMask(kAllLayerMasks);
        Transform3DPtr cxform = cgo->addComponent<Transform3D>();
        cxform->setPosition(SampleBarScene::kCaseLightPos);
        root->addChild(cxform);

        PointLightPtr caseLight = cgo->addComponent<PointLight>();
        caseLight->setColor(ColorRGB(0.92f, 0.96f, 1.0f));
        caseLight->setDiffuseIntensity(1.6f);
        caseLight->setSpecularIntensity(1.1f);
        caseLight->setAttenuationConstant(1.0f);
        caseLight->setAttenuationLinear(0.28f);
        caseLight->setAttenuationQuadratic(0.24f);
    }

    // 2. 创建主窗口 PresentCamera（始终创建，保证 RmlCanvas HUD 与第 2 帧 23 项 Core 自检在任意后端都能工作）
    RenderWindowPtr rw = T3D_AGENT.getDefaultRenderWindow();
    RenderTargetPtr windowRT = RenderTarget::create(rw);
    const uint32_t winW = rw->getDescriptor().Width;
    const uint32_t winH = rw->getDescriptor().Height;
    const Real winAspect = (winH > 0) ? (Real(winW) / Real(winH)) : (16.0f / 9.0f);
    const Viewport fullVp {0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f};

    GameObjectPtr presentCamGO = GameObject::create("PresentCamera");
    presentCamGO->setCameraMask(kAllLayerMasks);
    Transform3DPtr presentCamXform = presentCamGO->addComponent<Transform3D>();
    root->addChild(presentCamXform);

    CameraPtr presentCam = presentCamGO->addComponent<Camera>();
    mMainCamera = presentCam;
    presentCam->setOrder(40);
    presentCam->setCullingMask(kPresentQuadLayerMask);
    presentCam->setViewport(fullVp);
    presentCam->setClearFlags(Camera::ClearFlags::kSolidColor);
    presentCam->setClearColor(kSceneClearColor);
    presentCam->setRenderTarget(windowRT);
    presentCam->setProjectionType(Camera::Projection::kOrthographic);
    presentCam->setAspectRatio(winAspect);
    presentCam->setNearPlaneDistance(0.1f);
    presentCam->setFarPlaneDistance(10.0f);
    presentCam->lookAt(Vector3(0.0f, 0.0f, 2.0f), Vector3::ZERO, Vector3::UP);

    // 3. 创建标准引擎 Shader 与 Material（不支持的后端返回 nullptr 并安全降级）
    const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();
    const bool dualSource = caps.supportsDualSourceBlend;
    if (!dualSource)
    {
        T3D_LOG_WARNING(LOG_TAG_APP,
            "ClearColorMRT : active backend lacks dual-source blending, stained glass window uses multiply fallback (Zero, SrcColor).");
    }

    ShaderPtr opaqueShader = createClearMRTBarOpaqueShader();
    ShaderPtr wboitAccumShader = createClearMRTWboitAccumShader();
    ShaderPtr wboitResolveShader = createClearMRTWboitResolveShader();
    ShaderPtr windowShader = createClearMRTStainedWindowShader(dualSource);
    ShaderPtr caseGlassShader = createClearMRTCaseGlassShader();
    ShaderPtr presentShader = createClearMRTPresentShader();

    if (opaqueShader == nullptr || wboitAccumShader == nullptr || wboitResolveShader == nullptr
        || windowShader == nullptr || caseGlassShader == nullptr || presentShader == nullptr)
    {
        T3D_LOG_WARNING(LOG_TAG_APP,
            "ClearColorMRT : bar scene shaders unavailable on active backend; degrading gracefully (Core G-16 self-check remains active).");
        setupUI(presentCamGO.get());
        return T3D_OK;
    }

    mOpaqueMaterial = T3D_MATERIAL_MGR.createMaterial("ClearMRTBarOpaqueMat", opaqueShader.get());
    mWboitAccumMaterial = T3D_MATERIAL_MGR.createMaterial("ClearMRTWboitAccumMat", wboitAccumShader.get());
    mWboitResolveMaterial = T3D_MATERIAL_MGR.createMaterial("ClearMRTWboitResolveMat", wboitResolveShader.get());
    mWindowMaterial = T3D_MATERIAL_MGR.createMaterial("ClearMRTStainedWindowMat", windowShader.get());
    mCaseGlassMaterial = T3D_MATERIAL_MGR.createMaterial("ClearMRTCaseGlassMat", caseGlassShader.get());
    mPresentMaterial = T3D_MATERIAL_MGR.createMaterial("ClearMRTPresentMat", presentShader.get());

    if (mOpaqueMaterial == nullptr || mWboitAccumMaterial == nullptr || mWboitResolveMaterial == nullptr
        || mWindowMaterial == nullptr || mCaseGlassMaterial == nullptr || mPresentMaterial == nullptr)
    {
        T3D_LOG_ERROR(LOG_TAG_APP, "ClearColorMRT : failed to create scene materials !");
        return T3D_ERR_RES_LOAD_FAILED;
    }

    mCaseGlassMaterial->setBlendConstant(ColorRGBA(0.5f, 0.5f, 0.5f, 0.5f));

    // 4. 构建酒吧静态场景网格 + WBOIT Resolve / Present 全屏网格并挂入场景树
    TArray<SampleBarScene::BottleBounds> bottleBounds;
    Material *caseGlassInstanceMat = nullptr;
    {
        TArray<BarVertex> opaqueVerts, bottleVerts, windowVerts, caseGlassVerts;
        SampleBarScene::buildBarScene<BarVertex>(opaqueVerts, bottleVerts, windowVerts, caseGlassVerts, &bottleBounds);

        TArray<BarVertex> allBarVerts;
        SubMeshes barSubMeshes;

        auto appendSub = [&](const String &subName, const Tiny3D::UUID &matUUID, const TArray<BarVertex> &src,
            Vector3 &outMin, Vector3 &outMax)
        {
            computeBounds(src, outMin, outMax);
            const uint32_t start = static_cast<uint32_t>(allBarVerts.size());
            const uint32_t count = static_cast<uint32_t>(src.size());
            allBarVerts.insert(allBarVerts.end(), src.begin(), src.end());
            SubMeshPtr sub = SubMesh::create(subName, matUUID, PrimitiveType::kTriangleList, Buffer(), false);
            sub->setVertexRange(start, count);
            barSubMeshes.emplace(subName, sub);
        };

        Vector3 opMin, opMax, botMin, botMax, winMin, winMax, caseMin, caseMax;
        appendSub("BarOpaque", mOpaqueMaterial->getUUID(), opaqueVerts, opMin, opMax);
        appendSub("BarBottles", mWboitAccumMaterial->getUUID(), bottleVerts, botMin, botMax);
        appendSub("StainedWindow", mWindowMaterial->getUUID(), windowVerts, winMin, winMax);
        appendSub("DisplayCaseGlass", mCaseGlassMaterial->getUUID(), caseGlassVerts, caseMin, caseMax);

        mBarMesh = createBarMeshFromArrays("ClearMRTBarMesh", allBarVerts, std::move(barSubMeshes));
        mResolveQuadMesh = createFullscreenTriangleMesh("ClearMRTResolveQuadMesh", "ResolveQuad", mWboitResolveMaterial->getUUID());
        mPresentQuadMesh = createFullscreenTriangleMesh("ClearMRTPresentQuadMesh", "PresentQuad", mPresentMaterial->getUUID());
        if (mBarMesh == nullptr || mResolveQuadMesh == nullptr || mPresentQuadMesh == nullptr)
        {
            return T3D_ERR_RES_LOAD_FAILED;
        }

        createSceneGeometryObject("BarOpaque", root, mBarMesh.get(), "BarOpaque", kOpaqueLayerMask, &opMin, &opMax, true);
        createSceneGeometryObject("BarBottles", root, mBarMesh.get(), "BarBottles", kBottleLayerMask, &botMin, &botMax, true);
        createSceneGeometryObject("StainedWindow", root, mBarMesh.get(), "StainedWindow", kGlassLayerMask, &winMin, &winMax, true);
        GeometryPtr caseGeom = createSceneGeometryObject("DisplayCaseGlass", root, mBarMesh.get(), "DisplayCaseGlass",
            kGlassLayerMask, &caseMin, &caseMax, false);
        caseGlassInstanceMat = (caseGeom != nullptr) ? caseGeom->getMaterial() : mCaseGlassMaterial.get();

        // 全屏 Resolve / Present 三角形不挂包围盒，保证任何巡游位姿下都不被视锥剔除
        createSceneGeometryObject("WboitResolveQuad", root, mResolveQuadMesh.get(), "ResolveQuad",
            kResolveLayerMask, nullptr, nullptr, true);
        createSceneGeometryObject("PresentQuad", root, mPresentQuadMesh.get(), "PresentQuad",
            kPresentQuadLayerMask, nullptr, nullptr, true);
    }

    // 5. 构建三台离屏透视相机（order 10 -> 20 -> 30）与 1x 共享深度离屏 RenderTarget
    auto createTourCamera = [&](const String &name, uint32_t order, uint32_t cullingMask,
        Camera::ClearFlags clearFlags, GameObjectPtr &outGO) -> CameraPtr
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
        cam->setClearColor(kSceneClearColor);
        cam->setProjectionType(Camera::Projection::kPerspective);
        cam->setFovY(Radian(Math::PI / 3.0f));
        cam->setAspectRatio(winAspect);
        cam->setNearPlaneDistance(0.05f);
        cam->setFarPlaneDistance(40.0f);
        cam->lookAt(Vector3(-6.5f, 1.7f, -4.5f), Vector3(-1.0f, 1.6f, 3.0f), Vector3::UP);
        outGO = go;
        return cam;
    };

    GameObjectPtr opaqueCamGO, wboitCamGO, glassCamGO;
    mOpaqueCamera = createTourCamera("OpaqueCamera", 10, kOpaqueLayerMask,
        Camera::ClearFlags::kSolidColor, opaqueCamGO);
    mWboitCamera = createTourCamera("WboitCamera", 20, kBottleLayerMask,
        Camera::ClearFlags::kColorOnly, wboitCamGO);
    mGlassAndResolveCamera = createTourCamera("GlassAndResolveCamera", 30,
        kResolveLayerMask | kGlassLayerMask, Camera::ClearFlags::kNothing, glassCamGO);

    // 6. 挂载巡游与 WBOIT 清屏控制器到 WboitCamera（便于在模式 [4] 下通过 onPreRender 驱动 clearColorRect）
    ClearColorMRTBehaviourPtr behaviour = wboitCamGO->addComponent<ClearColorMRTBehaviour>();
    mBehaviour = behaviour.get();
    if (behaviour != nullptr)
    {
        behaviour->setSupportsClearRect(caps.supportsClearColorRect);
        behaviour->setBottleBounds(std::move(bottleBounds));
        behaviour->setCaseGlassMaterial(caseGlassInstanceMat);
        behaviour->setPaused(startPaused);
        behaviour->setBottleClearMode(initialMode);
        behaviour->setCameras(mOpaqueCamera, mWboitCamera, mGlassAndResolveCamera);
    }

    if (!recreateOffscreenTargets(winW, winH))
    {
        return T3D_ERR_RES_LOAD_FAILED;
    }
    mSceneReady = true;

    T3D_LOG_INFO(LOG_TAG_APP,
        "ClearColorMRT : native ForwardRenderPipeline 4-camera 2-RT WBOIT ready (%ux%u, bottles=51, dualSource=%s, clearRect=%s). "
        "Keys: [1] Normal G-16 MRT clear, [2] Bug: alpha=1, [3] Bug: uniform clear(0), [4] Live clearColorRect, [G] Cycle, [P] Pause, [H] HUD.",
        winW, winH,
        dualSource ? "yes" : "fallback",
        caps.supportsClearColorRect ? "yes" : "no");

    setupUI(presentCamGO.get());

    return T3D_OK;
}

//------------------------------------------------------------------------------

void ClearColorMRTApp::setupUI(GameObject *cameraObject)
{
    if (cameraObject == nullptr || T3D_AGENT.getUISystem() == nullptr)
    {
        return;
    }

    RmlCanvasPtr canvas = cameraObject->addComponent<RmlCanvas>();
    if (canvas == nullptr || canvas->getContext() == nullptr)
    {
        return;
    }

    mCanvas = canvas.get();
    mCanvas->setDocumentsLoaded(true);
}

//------------------------------------------------------------------------------

void ClearColorMRTApp::ensureHudDocument()
{
    if (mHudDoc != nullptr || mCanvas == nullptr || mCanvas->getContext() == nullptr)
    {
        return;
    }

    const char *rmlSource = R"(
<rml>
<head>
    <title>ClearColorMRTApp G-16 HUD</title>
    <style>
        body {
            font-family: "Noto Sans SC";
            font-size: 14dp;
            color: #f0f4f8;
            width: 100%;
            height: 100%;
            pointer-events: none;
        }
        #hud_panel {
            display: block;
            position: absolute;
            top: 14dp;
            left: 14dp;
            width: 396dp;
            padding: 12dp 14dp;
            background-color: #101724d8;
            border-width: 1dp;
            border-color: #466185;
            border-radius: 6dp;
            pointer-events: auto;
        }
        #hud_panel.hidden {
            display: none;
        }
        #hud_mini {
            display: none;
            position: absolute;
            top: 14dp;
            left: 14dp;
            padding: 6dp 12dp;
            background-color: #101724cc;
            border-width: 1dp;
            border-color: #466185;
            border-radius: 5dp;
            color: #cfe0f5;
            font-size: 13dp;
            pointer-events: auto;
        }
        #hud_mini.visible {
            display: block;
        }
        #hud_mini:hover {
            background-color: #1d2b42e6;
            border-color: #7ea8d9;
        }
        .header {
            display: block;
            margin-bottom: 6dp;
            padding-bottom: 6dp;
            border-bottom-width: 1dp;
            border-bottom-color: #2b3d57;
        }
        .title {
            font-size: 16dp;
            color: #ffd166;
        }
        .status {
            display: block;
            margin-bottom: 8dp;
            padding: 5dp 8dp;
            background-color: #182336;
            border-radius: 4dp;
            font-size: 13dp;
            color: #d8e6f5;
        }
        .mode_btn {
            display: block;
            width: 100%;
            box-sizing: border-box;
            text-align: left;
            padding: 6dp 8dp;
            margin-bottom: 5dp;
            background-color: #1c293dcc;
            color: #d4e0ed;
            border-width: 1dp;
            border-color: #324866;
            border-radius: 4dp;
            font-size: 13dp;
        }
        .mode_btn:hover {
            background-color: #283b57e6;
            border-color: #6b8eb8;
        }
        .mode_btn.active_ok {
            background-color: #184a32ee;
            border-color: #52e580;
            color: #ffffff;
        }
        .mode_btn.active_warn {
            background-color: #54222aee;
            border-color: #ff6b6b;
            color: #ffffff;
        }
        .mode_btn.active_rect {
            background-color: #352354ee;
            border-color: #b580ff;
            color: #ffffff;
        }
        .key {
            color: #ffd166;
        }
        .desc {
            color: #9cb4cf;
            font-size: 12dp;
        }
        .mode_btn.active_ok .desc,
        .mode_btn.active_warn .desc,
        .mode_btn.active_rect .desc {
            color: #e6f0fa;
        }
        .actions {
            display: block;
            margin-top: 8dp;
            padding-top: 8dp;
            border-top-width: 1dp;
            border-top-color: #2b3d57;
        }
        .act_btn {
            display: inline-block;
            width: 118dp;
            height: 28dp;
            line-height: 28dp;
            text-align: center;
            margin-right: 6dp;
            background-color: #22334a;
            color: #e8f1fa;
            border-width: 1dp;
            border-color: #466185;
            border-radius: 4dp;
            font-size: 13dp;
        }
        .act_btn.last {
            margin-right: 0dp;
        }
        .act_btn:hover {
            background-color: #314969;
        }
        .act_btn.paused {
            background-color: #5c4319;
            border-color: #ffd166;
            color: #ffffff;
        }
    </style>
</head>
<body>
    <div id="hud_panel">
        <div class="header">
            <span class="title">G-16 按附件清屏 · 视觉对照快捷键</span>
        </div>
        <div id="line_status" class="status">当前: [1] 正常 MRT 清屏 | 镜头: 漫游中</div>
        <button id="btn_m1" class="mode_btn active_ok" type="button">
            <span class="key">[1]</span> 正常 MRT 清屏 <span class="desc">— RT0(a=0) / RT1=1，彩色酒瓶通透</span>
        </button>
        <button id="btn_m2" class="mode_btn" type="button">
            <span class="key">[2]</span> 故障对照：Alpha=1 <span class="desc">— RT0.a=1，酒瓶明显发黑</span>
        </button>
        <button id="btn_m3" class="mode_btn" type="button">
            <span class="key">[3]</span> 故障对照：统一清 0 <span class="desc">— RT1=0，酒吧背景全黑</span>
        </button>
        <button id="btn_m4" class="mode_btn" type="button">
            <span class="key">[4]</span> 实时 clearColorRect <span class="desc">— 仅清除酒瓶屏幕包围矩形</span>
        </button>
        <div class="actions">
            <button id="btn_cycle" class="act_btn" type="button">[G] 下一模式</button>
            <button id="btn_pause" class="act_btn" type="button">[P] 暂停镜头</button>
            <button id="btn_hide" class="act_btn last" type="button">[H] 隐藏提示</button>
        </div>
    </div>
    <button id="hud_mini" type="button">[H] 显示快捷键提示</button>
</body>
</rml>
)";

    mHudDoc = mCanvas->getContext()->LoadDocumentFromMemory(rmlSource);
    if (mHudDoc != nullptr)
    {
        attachHudListeners();
        mHudDoc->Show();
        syncHudDisplay(true);
    }
}

//------------------------------------------------------------------------------

void ClearColorMRTApp::attachHudListeners()
{
    if (mHudDoc == nullptr)
    {
        return;
    }

    const char *modeBtnIds[4] = { "btn_m1", "btn_m2", "btn_m3", "btn_m4" };
    for (int i = 0; i < 4; ++i)
    {
        if (mModeListeners[i] == nullptr)
        {
            const auto targetMode = static_cast<ClearColorMRTBehaviour::BottleClearMode>(i);
            mModeListeners[i] = new ClearMRTHudClickListener([this, targetMode]()
            {
                if (mBehaviour != nullptr)
                {
                    mBehaviour->setBottleClearMode(targetMode);
                }
            });
        }
        if (Rml::Element *el = mHudDoc->GetElementById(modeBtnIds[i]))
        {
            el->AddEventListener("click", mModeListeners[i]);
        }
    }

    if (mCycleListener == nullptr)
    {
        mCycleListener = new ClearMRTHudClickListener([this]()
        {
            if (mBehaviour != nullptr)
            {
                const uint32_t next = (static_cast<uint32_t>(mBehaviour->getBottleClearMode()) + 1u)
                    % static_cast<uint32_t>(ClearColorMRTBehaviour::BottleClearMode::kCount);
                mBehaviour->setBottleClearMode(static_cast<ClearColorMRTBehaviour::BottleClearMode>(next));
            }
        });
    }
    if (Rml::Element *el = mHudDoc->GetElementById("btn_cycle"))
    {
        el->AddEventListener("click", mCycleListener);
    }

    if (mPauseListener == nullptr)
    {
        mPauseListener = new ClearMRTHudClickListener([this]()
        {
            if (mBehaviour != nullptr)
            {
                mBehaviour->setPaused(!mBehaviour->isPaused());
            }
        });
    }
    if (Rml::Element *el = mHudDoc->GetElementById("btn_pause"))
    {
        el->AddEventListener("click", mPauseListener);
    }

    if (mToggleHudListener == nullptr)
    {
        mToggleHudListener = new ClearMRTHudClickListener([this]()
        {
            mHudVisible = false;
        });
    }
    if (Rml::Element *el = mHudDoc->GetElementById("btn_hide"))
    {
        el->AddEventListener("click", mToggleHudListener);
    }

    if (mShowHudListener == nullptr)
    {
        mShowHudListener = new ClearMRTHudClickListener([this]()
        {
            mHudVisible = true;
        });
    }
    if (Rml::Element *el = mHudDoc->GetElementById("hud_mini"))
    {
        el->AddEventListener("click", mShowHudListener);
    }
}

//------------------------------------------------------------------------------

void ClearColorMRTApp::detachHudListeners()
{
    if (mHudDoc == nullptr)
    {
        return;
    }

    const char *modeBtnIds[4] = { "btn_m1", "btn_m2", "btn_m3", "btn_m4" };
    for (int i = 0; i < 4; ++i)
    {
        if (mModeListeners[i] != nullptr)
        {
            if (Rml::Element *el = mHudDoc->GetElementById(modeBtnIds[i]))
            {
                el->RemoveEventListener("click", mModeListeners[i]);
            }
        }
    }
    if (mCycleListener != nullptr)
    {
        if (Rml::Element *el = mHudDoc->GetElementById("btn_cycle"))
        {
            el->RemoveEventListener("click", mCycleListener);
        }
    }
    if (mPauseListener != nullptr)
    {
        if (Rml::Element *el = mHudDoc->GetElementById("btn_pause"))
        {
            el->RemoveEventListener("click", mPauseListener);
        }
    }
    if (mToggleHudListener != nullptr)
    {
        if (Rml::Element *el = mHudDoc->GetElementById("btn_hide"))
        {
            el->RemoveEventListener("click", mToggleHudListener);
        }
    }
    if (mShowHudListener != nullptr)
    {
        if (Rml::Element *el = mHudDoc->GetElementById("hud_mini"))
        {
            el->RemoveEventListener("click", mShowHudListener);
        }
    }
}

//------------------------------------------------------------------------------

void ClearColorMRTApp::syncHudDisplay(bool force)
{
    if (mHudDoc == nullptr || mBehaviour == nullptr)
    {
        return;
    }

    const uint32_t mode = static_cast<uint32_t>(mBehaviour->getBottleClearMode());
    const bool paused = mBehaviour->isPaused();
    const bool visible = mHudVisible;
    if (!force && mode == mLastHudMode && paused == mLastHudPaused && visible == mLastHudVisible)
    {
        return;
    }

    mLastHudMode = mode;
    mLastHudPaused = paused;
    mLastHudVisible = visible;

    if (Rml::Element *panel = mHudDoc->GetElementById("hud_panel"))
    {
        panel->SetClass("hidden", !visible);
    }
    if (Rml::Element *mini = mHudDoc->GetElementById("hud_mini"))
    {
        mini->SetClass("visible", !visible);
    }

    static const char *kModeLabels[4] =
    {
        "<span style=\"color: #52e580;\">[1] 正常 MRT 清屏</span>",
        "<span style=\"color: #ff6b6b;\">[2] 故障对照：Alpha=1</span>",
        "<span style=\"color: #ff6b6b;\">[3] 故障对照：统一清 0</span>",
        "<span style=\"color: #c299ff;\">[4] 实时 clearColorRect</span>"
    };
    const char *modeLabel = (mode < 4u) ? kModeLabels[mode] : "未知";
    const char *tourLabel = paused
        ? "<span style=\"color: #ffd166;\">已暂停</span>"
        : "<span style=\"color: #7cc4fa;\">漫游中</span>";

    if (Rml::Element *status = mHudDoc->GetElementById("line_status"))
    {
        status->SetInnerRML(String("当前: ") + modeLabel + "  |  镜头: " + tourLabel);
    }

    const char *modeBtnIds[4] = { "btn_m1", "btn_m2", "btn_m3", "btn_m4" };
    const char *activeClasses[4] = { "active_ok", "active_warn", "active_warn", "active_rect" };
    for (uint32_t i = 0; i < 4u; ++i)
    {
        if (Rml::Element *btn = mHudDoc->GetElementById(modeBtnIds[i]))
        {
            btn->SetClass(activeClasses[i], mode == i);
        }
    }

    if (Rml::Element *btnPause = mHudDoc->GetElementById("btn_pause"))
    {
        btnPause->SetClass("paused", paused);
        btnPause->SetInnerRML(paused ? "[P] 恢复镜头" : "[P] 暂停镜头");
    }

    if (mCanvas != nullptr && mCanvas->getContext() != nullptr)
    {
        mCanvas->getContext()->Update();
    }
}

//------------------------------------------------------------------------------

void ClearColorMRTApp::onPreRender()
{
    if (mSceneReady)
    {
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

    if (Input::getInstancePtr() != nullptr && T3D_INPUT.getKeyDown(APP_SCANCODE_H))
    {
        mHudVisible = !mHudVisible;
    }

    ensureHudDocument();
    syncHudDisplay(false);
}

//------------------------------------------------------------------------------

void ClearColorMRTApp::onRender()
{
    ++mClearCheck.frameCount;
    if (mClearCheck.enqueued || mClearCheck.completed || mClearCheck.frameCount < 2u)
    {
        return;
    }

    enqueueClearColorSelfCheck();
}

//------------------------------------------------------------------------------

void ClearColorMRTApp::onPostRender()
{
    if (!mClearCheck.enqueued || mClearCheck.completed)
    {
        return;
    }

    verifyClearColorSelfCheck();
    mClearCheck.releaseResources();
    mClearCheck.completed = true;
}

//------------------------------------------------------------------------------

void ClearColorMRTApp::enqueueClearColorSelfCheck()
{
    const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();
    if (!caps.supportsReadback)
    {
        T3D_LOG_INFO(LOG_TAG_APP, "G-16 ClearColor Core self-check skipped : backend does not support readback.");
        mClearCheck.completed = true;
        return;
    }

    auto recordCheck = [this](const char *label, bool ok)
    {
        if (ok)
        {
            ++mClearCheck.passCount;
            T3D_LOG_INFO(LOG_TAG_APP, "G-16 ClearColor Core [PASS] %s", label);
        }
        else
        {
            ++mClearCheck.failCount;
            T3D_LOG_ERROR(LOG_TAG_APP, "G-16 ClearColor Core [FAIL] %s", label);
        }
    };

    // 0) Core Camera RGBA & per-attachment clear color API contract
    if (mMainCamera != nullptr)
    {
        const ColorRGBA origClear = mMainCamera->getClearColor();
        const bool origAlphaZero = (std::fabs(origClear.alpha()) < 1e-5f);
        mMainCamera->setAttachmentClearColors({
            ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f),
            ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f)
        });
        mMainCamera->setAttachmentClearColor(2, ColorRGBA(0.5f, 0.25f, 0.75f, 0.5f));
        const bool cameraApiOk = origAlphaZero
            && mMainCamera->hasAttachmentClearColors()
            && mMainCamera->getAttachmentClearColors().size() == 3u
            && std::fabs(mMainCamera->getAttachmentClearColors()[0].alpha()) < 1e-5f
            && std::fabs(mMainCamera->getAttachmentClearColors()[1].red() - 1.0f) < 1e-5f
            && std::fabs(mMainCamera->getAttachmentClearColors()[2].alpha() - 0.5f) < 1e-5f;
        mMainCamera->clearAttachmentClearColors();
        recordCheck("Camera ColorRGBA & AttachmentClearColors API",
            cameraApiOk && !mMainCamera->hasAttachmentClearColors());
    }

    const uint32_t kSize = 16u;
    mClearCheck.rtRGBA8 = T3D_TEXTURE_MGR.createRenderTexture("G16-RGBA8", kSize, kSize,
        PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, false, kCPURead);
    mClearCheck.rtRGBA16F = T3D_TEXTURE_MGR.createRenderTexture("G16-RGBA16F", kSize, kSize,
        PixelFormat::E_PF_R16G16B16A16_FLOAT, 1, 1, 0, false, kCPURead);
    mClearCheck.rtR32U = T3D_TEXTURE_MGR.createRenderTexture("G16-R32U", kSize, kSize,
        PixelFormat::E_PF_R32_UINT, 1, 1, 0, false, kCPURead);
    mClearCheck.rtMip = T3D_TEXTURE_MGR.createRenderTexture("G16-Mip", kSize, kSize,
        PixelFormat::E_PF_R8G8B8A8, 2, 1, 0, false, kCPURead);
    mClearCheck.rtDepth = T3D_TEXTURE_MGR.createRenderTexture("G16-Depth", kSize, kSize,
        PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, false, kCPUNone);

    if (mClearCheck.rtRGBA8 == nullptr || mClearCheck.rtRGBA16F == nullptr
        || mClearCheck.rtR32U == nullptr || mClearCheck.rtMip == nullptr || mClearCheck.rtDepth == nullptr)
    {
        recordCheck("create test render textures", false);
        mClearCheck.releaseResources();
        mClearCheck.completed = true;
        return;
    }

    RenderTextures mrtColors;
    mrtColors.push_back(mClearCheck.rtRGBA8);
    mrtColors.push_back(mClearCheck.rtRGBA16F);
    mrtColors.push_back(mClearCheck.rtR32U);
    mClearCheck.mrtTarget = RenderTarget::create(mrtColors, mClearCheck.rtDepth);
    mClearCheck.mip1Target = RenderTarget::create(mClearCheck.rtMip, TextureSubresource::mip(1),
        nullptr, TextureSubresource{});
    mClearCheck.depthOnlyTarget = RenderTarget::create(static_cast<RenderTexture *>(nullptr), mClearCheck.rtDepth);

    const ReadbackRegion fullRegion{0, 0, Vector3::ZERO, Vector3::ZERO};
    const ReadbackRegion mip1Region{1, 0, Vector3::ZERO, Vector3::ZERO};

    // 1) Whole-target RenderTarget::clearColor(ColorRGBA) with alpha == 0.0f
    mClearCheck.mrtTarget->clearColor(ColorRGBA(0.25f, 0.50f, 0.75f, 0.0f));
    mClearCheck.rbAllRGBA8 = mClearCheck.rtRGBA8->map(fullRegion);
    mClearCheck.rbAllRGBA16F = mClearCheck.rtRGBA16F->map(fullRegion);

    // 2) Per-attachment RenderTarget::clearColor(index, ColorRGBA)
    mClearCheck.mrtTarget->clearColor(ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f));
    mClearCheck.mrtTarget->clearColor(0, ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f));
    mClearCheck.mrtTarget->clearColor(1, ColorRGBA(2.5f, -1.25f, 0.5f, 0.25f));
    mClearCheck.mrtTarget->clearColor(2, ColorRGBA(12345.0f, 0.0f, 0.0f, 0.0f));
    mClearCheck.rbPerAttach0 = mClearCheck.rtRGBA8->map(fullRegion);
    mClearCheck.rbPerAttach1 = mClearCheck.rtRGBA16F->map(fullRegion);
    mClearCheck.rbPerAttach2 = mClearCheck.rtR32U->map(fullRegion);

    // 3) Batch RenderTarget::clearColor(ColorArray)
    const ColorArray batchColors = {
        ColorRGBA(0.2f, 0.4f, 0.6f, 0.25f),
        ColorRGBA(-0.5f, 3.0f, 0.0f, 0.75f),
        ColorRGBA(42.0f, 0.0f, 0.0f, 0.0f)
    };
    mClearCheck.mrtTarget->clearColor(batchColors);
    mClearCheck.rbArray0 = mClearCheck.rtRGBA8->map(fullRegion);
    mClearCheck.rbArray1 = mClearCheck.rtRGBA16F->map(fullRegion);
    mClearCheck.rbArray2 = mClearCheck.rtR32U->map(fullRegion);

    // 4) Partial ColorArray clear (only RT0 and RT1; RT2 must stay 42u)
    const ColorArray partialColors = {
        ColorRGBA(0.8f, 0.1f, 0.2f, 0.5f),
        ColorRGBA(0.125f, 0.25f, 0.5f, 0.0f)
    };
    mClearCheck.mrtTarget->clearColor(partialColors);
    mClearCheck.rbPartial0 = mClearCheck.rtRGBA8->map(fullRegion);
    mClearCheck.rbPartial1 = mClearCheck.rtRGBA16F->map(fullRegion);
    mClearCheck.rbPartial2 = mClearCheck.rtR32U->map(fullRegion);

    // 5) Optional RenderTarget::clearColorRect on RGBA8, RGBA16F, R32_UINT, and mip 1 subresource
    if (caps.supportsClearColorRect)
    {
        mClearCheck.testedRect = true;
        mClearCheck.mrtTarget->clearColor(0, ColorRGBA(0.0f, 0.0f, 1.0f, 0.0f));
        mClearCheck.mrtTarget->clearColorRect(0, ColorRGBA(1.0f, 0.5f, 0.0f, 0.5f), ClearRect{4, 2, 8, 6});
        mClearCheck.rbRectRGBA8 = mClearCheck.rtRGBA8->map(fullRegion);

        mClearCheck.mrtTarget->clearColor(1, ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
        mClearCheck.mrtTarget->clearColorRect(1, ColorRGBA(1.5f, -0.5f, 0.25f, 0.0f), ClearRect{2, 4, 6, 5});
        mClearCheck.rbRectRGBA16F = mClearCheck.rtRGBA16F->map(fullRegion);

        mClearCheck.mrtTarget->clearColor(2, ColorRGBA(7.0f, 0.0f, 0.0f, 0.0f));
        mClearCheck.mrtTarget->clearColorRect(2, ColorRGBA(999.0f, 0.0f, 0.0f, 0.0f), ClearRect{3, 3, 5, 4});
        mClearCheck.rbRectR32U = mClearCheck.rtR32U->map(fullRegion);

        mClearCheck.mip1Target->clearColor(0, ColorRGBA(0.0f, 1.0f, 0.0f, 0.25f));
        mClearCheck.mip1Target->clearColorRect(0, ColorRGBA(1.0f, 0.0f, 1.0f, 0.75f), ClearRect{2, 1, 10, 4});
        mClearCheck.rbRectMip1 = mClearCheck.rtMip->map(mip1Region);
    }
    else
    {
        ++mClearCheck.skipCount;
        T3D_LOG_INFO(LOG_TAG_APP, "G-16 ClearColor Core [SKIP] clearColorRect (supportsClearColorRect == false)");
    }

    // 6) Core RenderTarget negative contracts
    recordCheck("RenderTarget reject out-of-range attachmentIndex (3 on 3-RT MRT)",
        mClearCheck.mrtTarget->clearColor(3, ColorRGBA::WHITE) == T3D_ERR_OUT_OF_BOUND);
    recordCheck("RenderTarget reject oversized ColorArray (4 on 3-RT MRT)",
        mClearCheck.mrtTarget->clearColor(ColorArray(4, ColorRGBA::WHITE)) == T3D_ERR_OUT_OF_BOUND);
    if (caps.supportsClearColorRect)
    {
        recordCheck("RenderTarget reject clearColorRect out-of-range attachmentIndex",
            mClearCheck.mrtTarget->clearColorRect(3, ColorRGBA::WHITE, ClearRect{0, 0, 4, 4}) == T3D_ERR_OUT_OF_BOUND);
        recordCheck("RenderTarget reject clearColorRect negative origin",
            mClearCheck.mrtTarget->clearColorRect(0, ColorRGBA::WHITE, ClearRect{-1, 0, 4, 4}) == T3D_ERR_INVALID_PARAM);
        recordCheck("RenderTarget accept clearColorRect empty rect as no-op",
            mClearCheck.mrtTarget->clearColorRect(0, ColorRGBA::WHITE, ClearRect{0, 0, 0, 4}) == T3D_OK);
    }

    recordCheck("depth-only RenderTarget clearColor(color) is no-op T3D_OK",
        mClearCheck.depthOnlyTarget->clearColor(ColorRGBA::BLACK) == T3D_OK);
    recordCheck("depth-only RenderTarget clearColor(0, color) returns T3D_ERR_OUT_OF_BOUND",
        mClearCheck.depthOnlyTarget->clearColor(0, ColorRGBA::BLACK) == T3D_ERR_OUT_OF_BOUND);

    mClearCheck.enqueued = true;
}

//------------------------------------------------------------------------------

void ClearColorMRTApp::verifyClearColorSelfCheck()
{
    auto recordCheck = [this](const char *label, bool ok, uint32_t mismatches = 0)
    {
        if (ok)
        {
            ++mClearCheck.passCount;
            T3D_LOG_INFO(LOG_TAG_APP, "G-16 ClearColor Core [PASS] %s (mismatched=%u)", label, mismatches);
        }
        else
        {
            ++mClearCheck.failCount;
            T3D_LOG_ERROR(LOG_TAG_APP, "G-16 ClearColor Core [FAIL] %s (mismatched=%u)", label, mismatches);
        }
    };

    const uint32_t kSize = 16u;
    Buffer dst;
    uint32_t mismatches = 0;

    auto checkRGBA8 = [&](const char *label, RenderTexture *tex, ReadbackHandle handle, const ColorRGBA &expected)
    {
        dst.release();
        const bool ok = (tex != nullptr) && T3D_SUCCEEDED(tex->unmap(handle, dst))
            && verifyUniformRGBA8(dst, kSize, kSize, expected, mismatches);
        recordCheck(label, ok, mismatches);
    };
    auto checkRGBA16F = [&](const char *label, RenderTexture *tex, ReadbackHandle handle, const ColorRGBA &expected)
    {
        dst.release();
        const bool ok = (tex != nullptr) && T3D_SUCCEEDED(tex->unmap(handle, dst))
            && verifyUniformRGBA16F(dst, kSize, kSize, expected, mismatches);
        recordCheck(label, ok, mismatches);
    };
    auto checkR32U = [&](const char *label, RenderTexture *tex, ReadbackHandle handle, uint32_t expected)
    {
        dst.release();
        const bool ok = (tex != nullptr) && T3D_SUCCEEDED(tex->unmap(handle, dst))
            && verifyUniformR32U(dst, kSize, kSize, expected, mismatches);
        recordCheck(label, ok, mismatches);
    };

    checkRGBA8("whole-target RenderTarget::clearColor(RGBA) RT0 RGBA8 alpha=0",
        mClearCheck.rtRGBA8.get(), mClearCheck.rbAllRGBA8, ColorRGBA(0.25f, 0.50f, 0.75f, 0.0f));
    checkRGBA16F("whole-target RenderTarget::clearColor(RGBA) RT1 RGBA16F alpha=0",
        mClearCheck.rtRGBA16F.get(), mClearCheck.rbAllRGBA16F, ColorRGBA(0.25f, 0.50f, 0.75f, 0.0f));

    checkRGBA8("per-attachment RenderTarget::clearColor(0) RGBA8 transparent black",
        mClearCheck.rtRGBA8.get(), mClearCheck.rbPerAttach0, ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f));
    checkRGBA16F("per-attachment RenderTarget::clearColor(1) RGBA16F HDR negative + alpha=0.25",
        mClearCheck.rtRGBA16F.get(), mClearCheck.rbPerAttach1, ColorRGBA(2.5f, -1.25f, 0.5f, 0.25f));
    checkR32U("per-attachment RenderTarget::clearColor(2) R32_UINT = 12345",
        mClearCheck.rtR32U.get(), mClearCheck.rbPerAttach2, 12345u);

    checkRGBA8("ColorArray batch RenderTarget::clearColor RT0",
        mClearCheck.rtRGBA8.get(), mClearCheck.rbArray0, ColorRGBA(0.2f, 0.4f, 0.6f, 0.25f));
    checkRGBA16F("ColorArray batch RenderTarget::clearColor RT1",
        mClearCheck.rtRGBA16F.get(), mClearCheck.rbArray1, ColorRGBA(-0.5f, 3.0f, 0.0f, 0.75f));
    checkR32U("ColorArray batch RenderTarget::clearColor RT2 R32_UINT = 42",
        mClearCheck.rtR32U.get(), mClearCheck.rbArray2, 42u);

    checkRGBA8("partial ColorArray RenderTarget::clearColor RT0 updated",
        mClearCheck.rtRGBA8.get(), mClearCheck.rbPartial0, ColorRGBA(0.8f, 0.1f, 0.2f, 0.5f));
    checkRGBA16F("partial ColorArray RenderTarget::clearColor RT1 updated",
        mClearCheck.rtRGBA16F.get(), mClearCheck.rbPartial1, ColorRGBA(0.125f, 0.25f, 0.5f, 0.0f));
    checkR32U("partial ColorArray RenderTarget::clearColor RT2 preserved = 42",
        mClearCheck.rtR32U.get(), mClearCheck.rbPartial2, 42u);

    if (mClearCheck.testedRect)
    {
        dst.release();
        bool ok = T3D_SUCCEEDED(mClearCheck.rtRGBA8->unmap(mClearCheck.rbRectRGBA8, dst))
            && verifyRectRGBA8(dst, kSize, kSize, ClearRect{4, 2, 8, 6},
                ColorRGBA(1.0f, 0.5f, 0.0f, 0.5f), ColorRGBA(0.0f, 0.0f, 1.0f, 0.0f), mismatches);
        recordCheck("RenderTarget::clearColorRect RT0 RGBA8 [4,2,8,6] with alpha", ok, mismatches);

        dst.release();
        ok = T3D_SUCCEEDED(mClearCheck.rtRGBA16F->unmap(mClearCheck.rbRectRGBA16F, dst))
            && verifyRectRGBA16F(dst, kSize, kSize, ClearRect{2, 4, 6, 5},
                ColorRGBA(1.5f, -0.5f, 0.25f, 0.0f), ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f), mismatches);
        recordCheck("RenderTarget::clearColorRect RT1 RGBA16F [2,4,6,5]", ok, mismatches);

        dst.release();
        ok = T3D_SUCCEEDED(mClearCheck.rtR32U->unmap(mClearCheck.rbRectR32U, dst))
            && verifyRectR32U(dst, kSize, kSize, ClearRect{3, 3, 5, 4},
                999u, 7u, mismatches);
        recordCheck("RenderTarget::clearColorRect RT2 R32_UINT [3,3,5,4]", ok, mismatches);

        dst.release();
        ok = T3D_SUCCEEDED(mClearCheck.rtMip->unmap(mClearCheck.rbRectMip1, dst))
            && verifyRectRGBA8(dst, 8u, 8u, ClearRect{2, 1, 6, 4},
                ColorRGBA(1.0f, 0.0f, 1.0f, 0.75f), ColorRGBA(0.0f, 1.0f, 0.0f, 0.25f), mismatches);
        recordCheck("RenderTarget::clearColorRect mip1 8x8 clipped [2,1,10,4] -> [2,1,6,4]", ok, mismatches);
    }

    dst.release();
    T3D_LOG_INFO(LOG_TAG_APP, "G-16 ClearColor Core self-check summary -> PASS=%u, FAIL=%u, SKIP=%u",
        mClearCheck.passCount, mClearCheck.failCount, mClearCheck.skipCount);
    T3D_ASSERT(mClearCheck.failCount == 0u);
}

//------------------------------------------------------------------------------

void ClearColorMRTApp::applicationWillTerminate()
{
    mSceneReady = false;
    detachHudListeners();
    mHudDoc = nullptr;
    mCanvas = nullptr;
    mBehaviour = nullptr;

    releaseOffscreenTargets();
    mClearCheck.releaseResources();

    mOpaqueCamera = nullptr;
    mWboitCamera = nullptr;
    mGlassAndResolveCamera = nullptr;
    mMainCamera = nullptr;

    mPresentQuadMesh = nullptr;
    mResolveQuadMesh = nullptr;
    mBarMesh = nullptr;

    mPresentMaterial = nullptr;
    mCaseGlassMaterial = nullptr;
    mWindowMaterial = nullptr;
    mWboitResolveMaterial = nullptr;
    mWboitAccumMaterial = nullptr;
    mOpaqueMaterial = nullptr;
}
