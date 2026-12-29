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

#include "OITApp.h"
#include "OITBehaviour.h"
#include "OITShaders.h"
#include "../Common/BarSceneGeometry.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#define LOG_TAG_APP             "APP"
#define ARCHIVE_TYPE_FS         "FileSystem"
#define ARCHIVE_TYPE_ANDROID    "AndroidAsset"


using namespace Tiny3D;

OITApp theApp;

namespace
{
    using BarVertex = SampleBarScene::BarVertexRGBA;

    const Vector3 kTrayCenter(-0.9f, 1.14f, 1.6f);
    const Real kTrayRadius = 0.39f;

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

    void buildBarSceneVertices(TArray<BarVertex> &opaque, TArray<BarVertex> &bottles,
        TArray<BarVertex> &window, TArray<BarVertex> &caseGlass, TArray<BarVertex> &frontPane)
    {
        // 共用酒吧基础场景几何（房间/庭院/彩色窗/后吧台/主吧台/吊灯/51 只酒瓶/展柜底座与 5 面展柜玻璃）
        SampleBarScene::buildBarScene<BarVertex>(opaque, bottles, window, caseGlass, nullptr, 0.45f);

        // OITApp 独有：前景黄铜立柱 + BlendConstant 护栏玻璃（位于旋转托盘前方 z=1.08，验证 A-前 在 OIT Resolve 之后绘制）
        const Real fpX0 = -1.52f, fpX1 = -0.28f, fpY0 = 1.14f, fpY1 = 1.56f, fpZ = 1.08f;
        SampleBarScene::addBeam(opaque, { fpX0, fpY0, fpZ }, { fpX0, fpY1, fpZ }, 0.025f, SampleBarScene::kBrass);
        SampleBarScene::addBeam(opaque, { fpX1, fpY0, fpZ }, { fpX1, fpY1, fpZ }, 0.025f, SampleBarScene::kBrass);
        SampleBarScene::addBeam(opaque, { fpX0, fpY1, fpZ }, { fpX1, fpY1, fpZ }, 0.022f, SampleBarScene::kBrass);
        SampleBarScene::addQuad(frontPane, { fpX0, fpY0, fpZ }, { fpX1, fpY0, fpZ }, { fpX1, fpY1, fpZ }, { fpX0, fpY1, fpZ },
            Vector3(0.0f, 0.0f, -1.0f), Vector3(0.58f, 0.78f, 0.82f));
    }

    void buildTrayVertices(TArray<BarVertex> &tray, TArray<BarVertex> &glass)
    {
        const Real floor = 0.012f;
        SampleBarScene::addLathe(tray, Vector3::ZERO, { { 0.0f, 0.0f }, { kTrayRadius - 0.01f, 0.0f }, { kTrayRadius, 0.03f },
            { kTrayRadius - 0.02f, 0.03f }, { kTrayRadius - 0.03f, floor }, { 0.0f, floor } },
            Vector3(0.62f, 0.62f, 0.64f), 1.0f, 28);

        const Vector3 shell(0.85f, 0.93f, 0.95f);
        const float shellAlpha = 0.16f;
        auto wineGlass = [&](const Vector3 &p, const Vector3 &wine)
        {
            SampleBarScene::addLathe(glass, p, { { 0.0f, 0.0f }, { 0.04f, 0.0f }, { 0.04f, 0.006f }, { 0.008f, 0.014f }, { 0.006f, 0.09f },
                { 0.022f, 0.1f }, { 0.043f, 0.13f }, { 0.046f, 0.17f }, { 0.041f, 0.21f } }, shell, shellAlpha, 28);
            SampleBarScene::addLathe(glass, p, { { 0.0f, 0.103f }, { 0.02f, 0.104f }, { 0.039f, 0.13f }, { 0.042f, 0.155f }, { 0.0f, 0.155f } },
                wine, 0.72f, 28);
        };
        auto tumbler = [&](const Vector3 &p, const Vector3 &drink, Real level, float alpha)
        {
            SampleBarScene::addLathe(glass, p, { { 0.0f, 0.0f }, { 0.042f, 0.0f }, { 0.047f, 0.11f } }, shell, shellAlpha, 28);
            SampleBarScene::addLathe(glass, p, { { 0.0f, 0.006f }, { 0.04f, 0.006f }, { 0.04f + 0.005f * level / 0.11f, level }, { 0.0f, level } },
                drink, alpha, 28);
        };
        auto highball = [&](const Vector3 &p, const Vector3 &drink, float alpha)
        {
            SampleBarScene::addLathe(glass, p, { { 0.0f, 0.0f }, { 0.032f, 0.0f }, { 0.035f, 0.18f } }, shell, shellAlpha, 28);
            SampleBarScene::addLathe(glass, p, { { 0.0f, 0.008f }, { 0.03f, 0.008f }, { 0.033f, 0.13f }, { 0.0f, 0.13f } }, drink, alpha, 28);
        };

        const Real ring = 0.25f;
        auto onRing = [&](Real degrees)
        {
            const Real a = degrees * Math::PI / 180.0f;
            return Vector3(ring * std::cos(a), floor, ring * std::sin(a));
        };
        wineGlass(onRing(0.0f), Vector3(0.55f, 0.03f, 0.08f));
        tumbler(onRing(60.0f), Vector3(0.9f, 0.52f, 0.1f), 0.07f, 0.6f);
        highball(onRing(120.0f), Vector3(0.15f, 0.7f, 0.3f), 0.55f);
        wineGlass(onRing(180.0f), Vector3(0.95f, 0.85f, 0.35f));
        tumbler(onRing(240.0f), Vector3(0.6f, 0.25f, 0.06f), 0.05f, 0.75f);
        highball(onRing(300.0f), Vector3(0.2f, 0.4f, 0.95f), 0.5f);

        SampleBarScene::addLathe(glass, Vector3(0.0f, floor, 0.0f), { { 0.0f, 0.0f }, { 0.07f, 0.0f }, { 0.075f, 0.16f }, { 0.05f, 0.22f },
            { 0.022f, 0.27f }, { 0.02f, 0.33f }, { 0.026f, 0.34f } }, Vector3(0.3f, 0.5f, 0.95f), 0.3f, 28);
    }

    GeometryPtr createSceneGeometryObject(const String &name, Transform3D *parent,
        Mesh *mesh, const String &subMeshName,
        const Vector3 &minPt, const Vector3 &maxPt, bool useSharedMaterial)
    {
        GameObjectPtr go = GameObject::create(name);
        Transform3DPtr xform = go->addComponent<Transform3D>();
        parent->addChild(xform);

        GeometryPtr geom = go->addComponent<Geometry>();
        geom->setUseSharedMaterial(useSharedMaterial);
        SubMeshPtr subMesh = (mesh != nullptr) ? mesh->getSubMesh(subMeshName) : nullptr;
        geom->setMeshObject(mesh, subMesh.get());

        AabbBoundPtr bound = go->addComponent<AabbBound>();
        bound->setParams(minPt.x(), maxPt.x(), minPt.y(), maxPt.y(), minPt.z(), maxPt.z());
        geom->setRenderBound(bound.get());
        return geom;
    }
}

//------------------------------------------------------------------------------

OITApp::OITApp()
{
}

OITApp::~OITApp()
{
}

TResult OITApp::applicationDidFinishLaunching(int32_t argc, char *argv[])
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

    TransparentMode initialMode = TransparentMode::kOITLinkedList;
    bool startPaused = false;
    bool forceNoDualSource = false;
    for (int32_t i = 1; i < argc; ++i)
    {
        if (argv[i] == nullptr)
        {
            continue;
        }
        const String arg(argv[i]);
        if (arg == "--mode=sorted")
        {
            initialMode = TransparentMode::kSortedAlpha;
        }
        else if (arg == "--mode=oit")
        {
            initialMode = TransparentMode::kOITLinkedList;
        }
        else if (arg == "--pause")
        {
            startPaused = true;
        }
        else if (arg == "--dynamic-batch")
        {
            T3D_AGENT.getSettings().renderSettings.enableDynamicBatch = true;
        }
        else if (arg == "--no-dual-source")
        {
            forceNoDualSource = true;
        }
    }

    ScenePtr scene = T3D_SCENE_MGR.createScene("OITNative");
    scene->init();
    T3D_SCENE_MGR.setCurrentScene(scene);

    Transform3D *root = scene->getRootTransform();

    // 1. 标准引擎光源（1 AmbientLight + 4 PointLight：3 盏吊灯 + 1 盏展柜射灯）
    {
        AmbientLightPtr ambient = scene->getRootGameObject()->addComponent<AmbientLight>();
        ambient->setColor(ColorRGB(0.14f, 0.12f, 0.10f));

        for (int i = 0; i < 3; ++i)
        {
            GameObjectPtr lgo = GameObject::create("BarLamp_" + std::to_string(i));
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

    // 2. 创建标准 Shader 与 Material（按能力选择双源或回退材质）
    const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();
    const bool dualSource = caps.supportsDualSourceBlend && !forceNoDualSource;
    if (!dualSource)
    {
        T3D_LOG_WARNING(LOG_TAG_APP,
            "OITApp : active backend lacks dual-source blending, stained glass window uses multiply fallback (Zero, SrcColor).");
    }

    ShaderPtr opaqueShader = createOITBarOpaqueShader();
    ShaderPtr windowShader = createOITStainedWindowShader(dualSource);
    ShaderPtr caseGlassShader = createOITCaseGlassShader();
    ShaderPtr glassPPLLShader = createOITGlassPPLLShader();
    if (opaqueShader == nullptr || windowShader == nullptr || caseGlassShader == nullptr || glassPPLLShader == nullptr)
    {
        T3D_LOG_ERROR(LOG_TAG_APP, "OITApp : failed to create native OIT shaders !");
        return T3D_ERR_RES_LOAD_FAILED;
    }

    mOpaqueMaterial = T3D_MATERIAL_MGR.createMaterial("OITBarOpaqueMat", opaqueShader.get());
    mWindowMaterial = T3D_MATERIAL_MGR.createMaterial("OITStainedWindowMat", windowShader.get());
    mCaseGlassMaterial = T3D_MATERIAL_MGR.createMaterial("OITCaseGlassMat", caseGlassShader.get());
    mFrontPaneMaterial = T3D_MATERIAL_MGR.createMaterial("OITFrontPaneMat", caseGlassShader.get());
    mGlassPPLLMaterial = T3D_MATERIAL_MGR.createMaterial("OITGlassPPLLMat", glassPPLLShader.get());
    if (mOpaqueMaterial == nullptr || mWindowMaterial == nullptr
        || mCaseGlassMaterial == nullptr || mFrontPaneMaterial == nullptr || mGlassPPLLMaterial == nullptr)
    {
        return T3D_ERR_RES_LOAD_FAILED;
    }

    mCaseGlassMaterial->setBlendConstant(ColorRGBA(0.5f, 0.5f, 0.5f, 0.5f));
    mFrontPaneMaterial->setBlendConstant(ColorRGBA(0.28f, 0.28f, 0.28f, 0.28f));

    // 3. 构建酒吧静态场景网格（不透明建筑 + 彩色玻璃窗 + 展柜玻璃 + 前景护栏玻璃 + 酒吧酒瓶）
    Material *caseGlassInstanceMat = nullptr;
    Material *frontPaneInstanceMat = nullptr;
    {
        TArray<BarVertex> opaqueVerts, bottleVerts, windowVerts, caseGlassVerts, frontPaneVerts;
        buildBarSceneVertices(opaqueVerts, bottleVerts, windowVerts, caseGlassVerts, frontPaneVerts);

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

        Vector3 opMin, opMax, botMin, botMax, winMin, winMax, caseMin, caseMax, fpMin, fpMax;
        appendSub("BarOpaque", mOpaqueMaterial->getUUID(), opaqueVerts, opMin, opMax);
        appendSub("BarBottles", mGlassPPLLMaterial->getUUID(), bottleVerts, botMin, botMax);
        appendSub("StainedWindow", mWindowMaterial->getUUID(), windowVerts, winMin, winMax);
        appendSub("DisplayCaseGlass", mCaseGlassMaterial->getUUID(), caseGlassVerts, caseMin, caseMax);
        appendSub("FrontGuardPane", mFrontPaneMaterial->getUUID(), frontPaneVerts, fpMin, fpMax);

        mBarMesh = createBarMeshFromArrays("OITBarMesh", allBarVerts, std::move(barSubMeshes));
        if (mBarMesh == nullptr)
        {
            return T3D_ERR_RES_LOAD_FAILED;
        }

        createSceneGeometryObject("BarOpaque", root, mBarMesh.get(), "BarOpaque", opMin, opMax, true);
        createSceneGeometryObject("BarBottles", root, mBarMesh.get(), "BarBottles", botMin, botMax, true);
        createSceneGeometryObject("StainedWindow", root, mBarMesh.get(), "StainedWindow", winMin, winMax, true);
        GeometryPtr caseGeom = createSceneGeometryObject("DisplayCaseGlass", root, mBarMesh.get(), "DisplayCaseGlass", caseMin, caseMax, false);
        GeometryPtr frontGeom = createSceneGeometryObject("FrontGuardPane", root, mBarMesh.get(), "FrontGuardPane", fpMin, fpMax, false);
        caseGlassInstanceMat = (caseGeom != nullptr) ? caseGeom->getMaterial() : mCaseGlassMaterial.get();
        frontPaneInstanceMat = (frontGeom != nullptr) ? frontGeom->getMaterial() : mFrontPaneMaterial.get();
    }

    // 4. 构建旋转托盘与 6 只酒杯 + 蓝玻璃醒酒瓶（标准 Transform3D 层级）
    Transform3D *trayRootXform = nullptr;
    {
        TArray<BarVertex> trayVerts, glassVerts;
        buildTrayVertices(trayVerts, glassVerts);

        Vector3 trayMin, trayMax, glassMin, glassMax;
        computeBounds(trayVerts, trayMin, trayMax);
        computeBounds(glassVerts, glassMin, glassMax);

        TArray<BarVertex> allTrayVerts;
        SubMeshes traySubMeshes;

        SubMeshPtr subTray = SubMesh::create("TrayMetal", mOpaqueMaterial->getUUID(), PrimitiveType::kTriangleList, Buffer(), false);
        subTray->setVertexRange(0, static_cast<uint32_t>(trayVerts.size()));
        traySubMeshes.emplace("TrayMetal", subTray);
        allTrayVerts.insert(allTrayVerts.end(), trayVerts.begin(), trayVerts.end());

        SubMeshPtr subGlass = SubMesh::create("TrayGlasses", mGlassPPLLMaterial->getUUID(), PrimitiveType::kTriangleList, Buffer(), false);
        subGlass->setVertexRange(static_cast<uint32_t>(trayVerts.size()), static_cast<uint32_t>(glassVerts.size()));
        traySubMeshes.emplace("TrayGlasses", subGlass);
        allTrayVerts.insert(allTrayVerts.end(), glassVerts.begin(), glassVerts.end());

        mTrayMesh = createBarMeshFromArrays("OITTrayMesh", allTrayVerts, std::move(traySubMeshes));
        if (mTrayMesh == nullptr)
        {
            return T3D_ERR_RES_LOAD_FAILED;
        }

        GameObjectPtr trayRoot = GameObject::create("RotatingTray");
        Transform3DPtr trayXform = trayRoot->addComponent<Transform3D>();
        trayXform->setPosition(kTrayCenter);
        root->addChild(trayXform);
        trayRootXform = trayXform.get();

        createSceneGeometryObject("TrayMetal", trayRootXform, mTrayMesh.get(), "TrayMetal", trayMin, trayMax, true);
        createSceneGeometryObject("TrayGlasses", trayRootXform, mTrayMesh.get(), "TrayGlasses", glassMin, glassMax, true);
    }

    // 5. 配置主相机，开启引擎原生 PPLL OIT 模式
    RenderWindowPtr rw = T3D_AGENT.getDefaultRenderWindow();
    RenderTargetPtr rt = RenderTarget::create(rw);

    GameObjectPtr camGo = GameObject::create("MainCamera");
    Transform3DPtr camXform = camGo->addComponent<Transform3D>();
    root->addChild(camXform);

    CameraPtr camera = camGo->addComponent<Camera>();
    mMainCamera = camera;
    camera->setOrder(0);
    Viewport vp {0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f};
    camera->setViewport(vp);
    camera->setClearColor(ColorRGBA(0.02f, 0.02f, 0.025f, 1.0f));
    camera->setTransparentMode(initialMode);
    camera->setRenderTarget(rt);
    camera->setProjectionType(Camera::Projection::kPerspective);
    camera->setFovY(Radian(Math::PI / 3.0f));
    Real as = Real(rw->getDescriptor().Width) / Real(rw->getDescriptor().Height);
    camera->setAspectRatio(as);
    camera->setNearPlaneDistance(0.05f);
    camera->setFarPlaneDistance(40.0f);
    camera->lookAt(Vector3(-6.5f, 1.7f, -4.5f), Vector3(-1.0f, 1.6f, 3.0f), Vector3::UP);

    OITBehaviourPtr behaviour = camGo->addComponent<OITBehaviour>();
    if (behaviour != nullptr)
    {
        behaviour->setTrayTransform(trayRootXform);
        behaviour->setCaseGlassMaterial(caseGlassInstanceMat);
        behaviour->setFrontPaneMaterial(frontPaneInstanceMat);
        behaviour->setPaused(startPaused);
    }

    T3D_LOG_INFO(LOG_TAG_APP,
        "OITApp : native ForwardRenderPipeline PPLL OIT ready (mode=%s, dualSource=%s, psUAV=%s, dynamicBatch=%s). "
        "Hotkeys: [O] Toggle PPLL/SortedAlpha, [P] Pause, [B] Toggle DynamicBatch.",
        initialMode == TransparentMode::kOITLinkedList ? "kOITLinkedList" : "kSortedAlpha",
        dualSource ? "yes" : "fallback",
        caps.supportsOITLinkedList() ? "yes" : "no",
        T3D_AGENT.getSettings().renderSettings.enableDynamicBatch ? "ON" : "OFF");

    return T3D_OK;
}

//------------------------------------------------------------------------------

void OITApp::applicationWillTerminate()
{
    mMainCamera = nullptr;
    mTrayMesh = nullptr;
    mBarMesh = nullptr;
    mGlassPPLLMaterial = nullptr;
    mFrontPaneMaterial = nullptr;
    mCaseGlassMaterial = nullptr;
    mWindowMaterial = nullptr;
    mOpaqueMaterial = nullptr;
}
