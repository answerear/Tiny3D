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

#include "TextureUpdateApp.h"
#include "TextureUpdateShaders.h"

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace Tiny3D;

namespace
{
    const char *const kSubMeshName = "#0";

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

    void writePixel(std::vector<uint8_t> &img, uint32_t width, uint32_t x, uint32_t y,
        uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255)
    {
        const size_t off = (static_cast<size_t>(y) * width + x) * 4u;
        img[off + 0] = r;
        img[off + 1] = g;
        img[off + 2] = b;
        img[off + 3] = a;
    }

    void setMipSampler(Texture *tex, bool pointFilter = false)
    {
        if (tex == nullptr)
        {
            return;
        }
        SamplerDesc desc;
        desc.MinFilter = pointFilter ? FilterOptions::kPoint : FilterOptions::kLinear;
        desc.MagFilter = pointFilter ? FilterOptions::kPoint : FilterOptions::kLinear;
        desc.MipFilter = FilterOptions::kLinear;
        desc.AddressU = TextureAddressMode::kClamp;
        desc.AddressV = TextureAddressMode::kClamp;
        desc.AddressW = TextureAddressMode::kClamp;
        tex->setSamplerDesc(desc);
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
}

TextureUpdateApp theApp;

//------------------------------------------------------------------------------

TextureUpdateApp::TextureUpdateApp()
{
}

TextureUpdateApp::~TextureUpdateApp()
{
}

//------------------------------------------------------------------------------

TResult TextureUpdateApp::applicationDidFinishLaunching(int32_t /*argc*/, char * /*argv*/[])
{
    ScenePtr scene = T3D_SCENE_MGR.createScene("TextureUpdateGallery");
    scene->init();
    T3D_SCENE_MGR.setCurrentScene(scene);

    GameObjectPtr rootObj = GameObject::create("GalleryRoot");
    Transform3DPtr root = rootObj->addComponent<Transform3D>();
    scene->getRootTransform()->addChild(root);

    // 1. 创建全部自定义着色器（不支持后端返回 nullptr 并安全降级）
    mSolidShader      = createTextureUpdateShader(TextureUpdateShaderKind::kSolidLit, false);
    mTex2DShader      = createTextureUpdateShader(TextureUpdateShaderKind::kTex2DSample, true);
    mTex2DArrayShader = createTextureUpdateShader(TextureUpdateShaderKind::kTex2DArray, true);
    mTex3DShader      = createTextureUpdateShader(TextureUpdateShaderKind::kTex3DSlice, true);
    mTexCubeShader    = createTextureUpdateShader(TextureUpdateShaderKind::kTexCubeReflect, false);

    // 2. 相机与巡航行为
    buildCamera(root);

    // 3. 展厅地面与 6 个动态展台
    buildGalleryFloor(root);
    buildBooths(root);

    // 4. 读回冒烟与引擎层负向对照纹理
    buildReadbackSmokeTextures();

    return T3D_OK;
}

//------------------------------------------------------------------------------

void TextureUpdateApp::applicationWillTerminate()
{
    mBehaviour = nullptr;
    mMaterials.clear();

    mBooth1Tex = nullptr;
    mBooth1ReadbackDst = nullptr;
    mBooth2Tex = nullptr;
    mBooth3Tex = nullptr;
    mBooth4Tex = nullptr;
    mBooth5Tex = nullptr;
    mBooth6Tex = nullptr;

    mSmokeReadbackTex = nullptr;
    mSmokeDeniedTex = nullptr;
    mImmutableTex = nullptr;

    mSolidShader = nullptr;
    mTex2DShader = nullptr;
    mTex2DArrayShader = nullptr;
    mTex3DShader = nullptr;
    mTexCubeShader = nullptr;
}

//------------------------------------------------------------------------------

void TextureUpdateApp::buildCamera(Transform3D *root)
{
    RenderWindowPtr rw = T3D_AGENT.getDefaultRenderWindow();
    RenderTargetPtr rt = RenderTarget::create(rw);

    GameObjectPtr go = GameObject::create("Camera");
    Transform3DPtr xform = go->addComponent<Transform3D>();
    root->addChild(xform);

    CameraPtr camera = go->addComponent<Camera>();
    camera->setOrder(0);
    Viewport vp {0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f};
    camera->setViewport(vp);
    camera->setClearColor(ColorRGB(0.08f, 0.10f, 0.14f));
    camera->setRenderTarget(rt);

    Real aspect = Real(rw->getDescriptor().Width) / Real(rw->getDescriptor().Height);
    camera->setAspectRatio(aspect);
    camera->setProjectionType(Camera::Projection::kPerspective);
    camera->setFovY(Radian(Math::PI / 3.0f));
    camera->setNearPlaneDistance(0.1f);
    camera->setFarPlaneDistance(100.0f);
    camera->lookAt(Vector3(0.0f, 3.6f, -4.6f), Vector3(0.0f, 1.6f, 4.5f), Vector3::UP);

    auto frustum = go->addComponent<FrustumBound>();
    T3D_ASSERT(frustum != nullptr);

    auto behaviour = go->addComponent<TextureUpdateBehaviour>();
    T3D_ASSERT(behaviour != nullptr);
    behaviour->setCamera(camera.get());
    mBehaviour = behaviour.get();
}

//------------------------------------------------------------------------------

void TextureUpdateApp::buildGalleryFloor(Transform3D *root)
{
    if (mSolidShader == nullptr)
    {
        return;
    }

    MaterialPtr floorMat = createSolidMaterial("GalleryFloorMat", Vector3(0.18f, 0.20f, 0.24f), true);
    if (floorMat == nullptr)
    {
        return;
    }

    // 地面大平板（水平）
    std::vector<Vertex> verts =
    {
        { Vector3(-14.0f, 0.0f, -10.0f), Vector3(0.0f, 1.0f, 0.0f), Vector2(0.0f, 0.0f) },
        { Vector3( 14.0f, 0.0f, -10.0f), Vector3(0.0f, 1.0f, 0.0f), Vector2(1.0f, 0.0f) },
        { Vector3( 14.0f, 0.0f,  14.0f), Vector3(0.0f, 1.0f, 0.0f), Vector2(1.0f, 1.0f) },
        { Vector3(-14.0f, 0.0f,  14.0f), Vector3(0.0f, 1.0f, 0.0f), Vector2(0.0f, 1.0f) },
    };
    std::vector<uint16_t> indices = { 0, 2, 1, 0, 3, 2 };
    MeshPtr mesh = createMeshFromData("GalleryFloorMesh", floorMat->getUUID(), verts, indices);
    attachMesh(root, "GalleryFloor", Vector3::ZERO, mesh.get(), verts);
}

//------------------------------------------------------------------------------

Transform3DPtr TextureUpdateApp::createBoothPedestal(Transform3D *root, const String &name,
    const Vector3 &pos, Real yawRad, const Vector3 &accentColor)
{
    GameObjectPtr boothObj = GameObject::create(name);
    Transform3DPtr boothXform = boothObj->addComponent<Transform3D>();
    boothXform->setPosition(pos);
    boothXform->setOrientation(Radian(yawRad), Vector3::UP);
    root->addChild(boothXform);

    if (mSolidShader != nullptr)
    {
        MaterialPtr baseMat = createSolidMaterial(name + "-BaseMat", Vector3(0.26f, 0.28f, 0.33f), false);
        MaterialPtr accentMat = createSolidMaterial(name + "-AccentMat", accentColor, false);

        if (baseMat != nullptr)
        {
            const Vector3 halfExt(1.25f, 0.32f, 0.65f);
            MeshPtr baseMesh = buildBoxMesh(name + "-BaseMesh", baseMat->getUUID(), halfExt);
            std::vector<Vertex> dummyVerts = { { -halfExt, Vector3::UP, Vector2::ZERO }, { halfExt, Vector3::UP, Vector2::ZERO } };
            attachMesh(boothXform.get(), name + "-Base", Vector3(0.0f, 0.32f, 0.0f), baseMesh.get(), dummyVerts);
        }
        if (accentMat != nullptr)
        {
            const Vector3 halfExt(1.28f, 0.05f, 0.68f);
            MeshPtr stripMesh = buildBoxMesh(name + "-StripMesh", accentMat->getUUID(), halfExt);
            std::vector<Vertex> dummyVerts = { { -halfExt, Vector3::UP, Vector2::ZERO }, { halfExt, Vector3::UP, Vector2::ZERO } };
            attachMesh(boothXform.get(), name + "-Strip", Vector3(0.0f, 0.67f, 0.0f), stripMesh.get(), dummyVerts);
        }
    }

    return boothXform;
}

//------------------------------------------------------------------------------

void TextureUpdateApp::buildBooths(Transform3D *root)
{
    // 6 个展台呈半圆弧排列在 z > 0 前方，从左到右一字排开、全部面朝展厅中心
    const Real radius = 6.8f;
    static const Real kAnglesDeg[6] = { -62.0f, -37.0f, -12.5f, 12.5f, 37.0f, 62.0f };
    static const Vector3 kAccents[6] =
    {
        Vector3(0.95f, 0.65f, 0.15f), // 1: 橙黄（非对齐动态）
        Vector3(0.20f, 0.85f, 0.55f), // 2: 翠绿（多 Mip 局部）
        Vector3(0.90f, 0.30f, 0.35f), // 3: 绯红（BC3 压缩）
        Vector3(0.30f, 0.65f, 0.98f), // 4: 天蓝（2DArray）
        Vector3(0.85f, 0.35f, 0.95f), // 5: 紫罗兰（Texture3D）
        Vector3(0.95f, 0.90f, 0.30f), // 6: 金黄（Cubemap）
    };

    Vector3 boothPos[6];
    Real boothYaw[6];
    Transform3DPtr boothXforms[6];

    for (int i = 0; i < 6; ++i)
    {
        const Real rad = kAnglesDeg[i] * Math::PI / 180.0f;
        boothPos[i] = Vector3(radius * std::sin(rad), 0.0f, radius * std::cos(rad));
        // 局部 +Z 指向展厅外侧，局部 -Z 朝向中心原点 (0, 0, 0)
        boothYaw[i] = rad;
        boothXforms[i] = createBoothPedestal(root, "Booth" + std::to_string(i + 1), boothPos[i], boothYaw[i], kAccents[i]);
    }

    // 相机巡航路径：全景起手 -> 依次到 6 个展台正前方 2.7m 特写 -> 回到全景
    if (mBehaviour != nullptr)
    {
        mBehaviour->addWaypoint(Vector3(0.0f, 3.8f, -4.6f), Vector3(0.0f, 1.5f, 5.0f));
        for (int i = 0; i < 6; ++i)
        {
            Vector3 toOrigin(-boothPos[i].x(), 0.0f, -boothPos[i].z());
            toOrigin.normalize();
            const Vector3 eye = boothPos[i] + toOrigin * 2.85f + Vector3(0.0f, 1.75f, 0.0f);
            const Vector3 target = boothPos[i] + Vector3(0.0f, 1.55f, 0.0f);
            mBehaviour->addWaypoint(eye, target);
        }
        mBehaviour->addWaypoint(Vector3(0.0f, 4.2f, -3.5f), Vector3(0.0f, 1.4f, 4.5f));
    }

    // -------------------------------------------------------------------------
    // 展台 1：非对齐动态电子看板（61x37, Usage::kDynamic, kCPUWrite）
    // -------------------------------------------------------------------------
    {
        const uint32_t w = TextureUpdateBehaviour::kBooth1Width;
        const uint32_t h = TextureUpdateBehaviour::kBooth1Height;
        std::vector<uint8_t> initPixels(static_cast<size_t>(w) * h * 4u, 32u);
        mBooth1Tex = T3D_TEXTURE_MGR.createTexture2D(
            "Booth1_Dyn61x37", w, h, PixelFormat::E_PF_R8G8B8A8,
            makeOwnedBuffer(initPixels), 1, 1, 0, Tiny3D::UUID::INVALID,
            Usage::kDynamic, kCPUWrite);

        // 用于 §4.4 引擎层 blitTo -> map 读回校验的目标静态纹理
        mBooth1ReadbackDst = T3D_TEXTURE_MGR.createTexture2D(
            "Booth1_DynReadbackDst", w, h, PixelFormat::E_PF_R8G8B8A8,
            Buffer{}, 1, 1, 0, Tiny3D::UUID::INVALID,
            Usage::kStatic, kCPURead);

        if (mBooth1Tex != nullptr && mTex2DShader != nullptr)
        {
            SamplerDesc sdesc;
            sdesc.MinFilter = FilterOptions::kPoint;
            sdesc.MagFilter = FilterOptions::kPoint;
            sdesc.MipFilter = FilterOptions::kNone;
            sdesc.AddressU = TextureAddressMode::kClamp;
            sdesc.AddressV = TextureAddressMode::kClamp;
            mBooth1Tex->setSamplerDesc(sdesc);

            MaterialPtr mat = createTexturedMaterial("Booth1Mat", mTex2DShader.get(), mBooth1Tex.get(), Vector4(-1.0f, 0, 0, 0));
            if (mat != nullptr)
            {
                MeshPtr quad = buildQuadMesh("Booth1ScreenMesh", mat->getUUID(), 2.1f, 1.3f, false);
                std::vector<Vertex> b = { { Vector3(-1.05f, -0.65f, -0.05f), Vector3::UNIT_Z, Vector2::ZERO },
                                          { Vector3( 1.05f,  0.65f,  0.05f), Vector3::UNIT_Z, Vector2::ZERO } };
                attachMesh(boothXforms[0].get(), "Booth1Screen", Vector3(0.0f, 1.55f, 0.0f), quad.get(), b);
            }
        }
        if (mBehaviour != nullptr)
        {
            mBehaviour->setBooth1(mBooth1Tex.get());
        }
    }

    // -------------------------------------------------------------------------
    // 展台 2：多 Mip 局部刷新双联屏（64x48, mipmaps=3, Usage::kStatic, kCPURead）
    // -------------------------------------------------------------------------
    std::vector<uint8_t> b2Mip0, b2Mip1;
    {
        const uint32_t w = TextureUpdateBehaviour::kBooth2Width;
        const uint32_t h = TextureUpdateBehaviour::kBooth2Height;
        const uint32_t mips = TextureUpdateBehaviour::kBooth2Mips;

        b2Mip0.resize(static_cast<size_t>(w) * h * 4u);
        for (uint32_t y = 0; y < h; ++y)
        {
            for (uint32_t x = 0; x < w; ++x)
            {
                const bool chk = (((x / 4u) + (y / 4u)) & 1u) != 0;
                writePixel(b2Mip0, w, x, y, chk ? 55 : 22, chk ? 75 : 32, chk ? 95 : 46);
            }
        }

        const uint32_t w1 = w / 2u, h1 = h / 2u;
        b2Mip1.resize(static_cast<size_t>(w1) * h1 * 4u);
        for (uint32_t y = 0; y < h1; ++y)
        {
            for (uint32_t x = 0; x < w1; ++x)
            {
                const bool chk = (((x / 2u) + (y / 2u)) & 1u) != 0;
                writePixel(b2Mip1, w1, x, y, chk ? 65 : 26, chk ? 85 : 36, chk ? 105 : 50);
            }
        }

        const uint32_t w2 = w / 4u, h2 = h / 4u;
        std::vector<uint8_t> b2Mip2(static_cast<size_t>(w2) * h2 * 4u, 60u);

        std::vector<uint8_t> chain;
        chain.insert(chain.end(), b2Mip0.begin(), b2Mip0.end());
        chain.insert(chain.end(), b2Mip1.begin(), b2Mip1.end());
        chain.insert(chain.end(), b2Mip2.begin(), b2Mip2.end());

        mBooth2Tex = T3D_TEXTURE_MGR.createTexture2D(
            "Booth2_MultiMip64x48", w, h, PixelFormat::E_PF_R8G8B8A8,
            makeOwnedBuffer(chain), mips, 1, 0, Tiny3D::UUID::INVALID,
            Usage::kStatic, kCPURead);

        if (mBooth2Tex != nullptr && mTex2DShader != nullptr)
        {
            setMipSampler(mBooth2Tex.get(), true);
            MaterialPtr matL = createTexturedMaterial("Booth2MatMip0", mTex2DShader.get(), mBooth2Tex.get(), Vector4(0.0f, 0, 0, 0));
            MaterialPtr matR = createTexturedMaterial("Booth2MatMip1", mTex2DShader.get(), mBooth2Tex.get(), Vector4(1.0f, 0, 0, 0));

            std::vector<Vertex> b = { { Vector3(-0.55f, -0.45f, -0.05f), Vector3::UNIT_Z, Vector2::ZERO },
                                      { Vector3( 0.55f,  0.45f,  0.05f), Vector3::UNIT_Z, Vector2::ZERO } };
            if (matL != nullptr)
            {
                MeshPtr qL = buildQuadMesh("Booth2LeftMesh", matL->getUUID(), 1.05f, 0.85f, false);
                attachMesh(boothXforms[1].get(), "Booth2LeftMip0", Vector3(-0.58f, 1.50f, 0.0f), qL.get(), b);
            }
            if (matR != nullptr)
            {
                MeshPtr qR = buildQuadMesh("Booth2RightMesh", matR->getUUID(), 1.05f, 0.85f, false);
                attachMesh(boothXforms[1].get(), "Booth2RightMip1", Vector3( 0.58f, 1.50f, 0.0f), qR.get(), b);
            }
        }
        if (mBehaviour != nullptr)
        {
            mBehaviour->setBooth2(mBooth2Tex.get());
        }
    }

    // -------------------------------------------------------------------------
    // 展台 3：BC3 压缩拼图展板（64x64, mipmaps=2, E_PF_BC3_UNORM, kStatic, kCPURead）
    // -------------------------------------------------------------------------
    std::vector<uint8_t> b3Mip0, b3Mip1;
    {
        const uint32_t sz = TextureUpdateBehaviour::kBooth3Size;
        const uint32_t bx0 = sz / 4u;
        const uint32_t bx1 = (sz / 2u) / 4u;
        b3Mip0.resize(static_cast<size_t>(bx0) * bx0 * 16u);
        b3Mip1.resize(static_cast<size_t>(bx1) * bx1 * 16u);

        for (uint32_t y = 0; y < bx0; ++y)
        {
            for (uint32_t x = 0; x < bx0; ++x)
            {
                const bool alt = ((x + y) & 1u) != 0;
                const uint8_t r = alt ? 45u : static_cast<uint8_t>(50u + x * 10u);
                const uint8_t g = alt ? 55u : static_cast<uint8_t>(70u + y * 9u);
                const uint8_t b = alt ? 95u : 150u;
                encodeBC3SolidBlock(b3Mip0.data() + (static_cast<size_t>(y) * bx0 + x) * 16u, r, g, b, 255u);
            }
        }
        for (uint32_t y = 0; y < bx1; ++y)
        {
            for (uint32_t x = 0; x < bx1; ++x)
            {
                const bool alt = ((x + y) & 1u) != 0;
                encodeBC3SolidBlock(b3Mip1.data() + (static_cast<size_t>(y) * bx1 + x) * 16u,
                    alt ? 50u : 90u, alt ? 70u : 130u, alt ? 110u : 170u, 255u);
            }
        }

        std::vector<uint8_t> chain;
        chain.insert(chain.end(), b3Mip0.begin(), b3Mip0.end());
        chain.insert(chain.end(), b3Mip1.begin(), b3Mip1.end());

        mBooth3Tex = T3D_TEXTURE_MGR.createTexture2D(
            "Booth3_BC3_64x64", sz, sz, PixelFormat::E_PF_BC3_UNORM,
            makeOwnedBuffer(chain), TextureUpdateBehaviour::kBooth3Mips, 1, 0, Tiny3D::UUID::INVALID,
            Usage::kStatic, kCPURead);

        if (mBooth3Tex != nullptr && mBooth3Tex->getPixelBuffer() != nullptr && mTex2DShader != nullptr)
        {
            setMipSampler(mBooth3Tex.get(), true);
            MaterialPtr matL = createTexturedMaterial("Booth3MatMip0", mTex2DShader.get(), mBooth3Tex.get(), Vector4(0.0f, 0, 0, 0));
            MaterialPtr matR = createTexturedMaterial("Booth3MatMip1", mTex2DShader.get(), mBooth3Tex.get(), Vector4(1.0f, 0, 0, 0));

            std::vector<Vertex> b = { { Vector3(-0.55f, -0.55f, -0.05f), Vector3::UNIT_Z, Vector2::ZERO },
                                      { Vector3( 0.55f,  0.55f,  0.05f), Vector3::UNIT_Z, Vector2::ZERO } };
            if (matL != nullptr)
            {
                MeshPtr qL = buildQuadMesh("Booth3LeftMesh", matL->getUUID(), 1.05f, 1.05f, false);
                attachMesh(boothXforms[2].get(), "Booth3LeftMip0", Vector3(-0.58f, 1.55f, 0.0f), qL.get(), b);
            }
            if (matR != nullptr)
            {
                MeshPtr qR = buildQuadMesh("Booth3RightMesh", matR->getUUID(), 1.05f, 1.05f, false);
                attachMesh(boothXforms[2].get(), "Booth3RightMip1", Vector3( 0.58f, 1.55f, 0.0f), qR.get(), b);
            }
        }
        else
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "TextureUpdateApp : Booth3 BC3 texture unavailable, using solid placeholder !");
            if (mSolidShader != nullptr)
            {
                MaterialPtr ph = createSolidMaterial("Booth3Placeholder", Vector3(0.5f, 0.25f, 0.25f), false);
                if (ph != nullptr)
                {
                    MeshPtr q = buildQuadMesh("Booth3PhMesh", ph->getUUID(), 1.8f, 1.1f, false);
                    std::vector<Vertex> b = { { Vector3(-0.9f, -0.55f, -0.05f), Vector3::UNIT_Z, Vector2::ZERO },
                                              { Vector3( 0.9f,  0.55f,  0.05f), Vector3::UNIT_Z, Vector2::ZERO } };
                    attachMesh(boothXforms[2].get(), "Booth3Placeholder", Vector3(0.0f, 1.55f, 0.0f), q.get(), b);
                }
            }
        }
        if (mBehaviour != nullptr)
        {
            mBehaviour->setBooth3(mBooth3Tex.get());
        }
    }

    // -------------------------------------------------------------------------
    // 展台 4：多层纹理数组广告牌（64x64, arraySize=3, mipmaps=2, kStatic, kCPURead）
    // -------------------------------------------------------------------------
    std::vector<uint8_t> b4Slice0, b4Slice1, b4Slice2Mip1;
    {
        const uint32_t sz = TextureUpdateBehaviour::kBooth4Size;
        const uint32_t m1 = sz / 2u;

        b4Slice0.resize(static_cast<size_t>(sz) * sz * 4u);
        b4Slice1.resize(static_cast<size_t>(sz) * sz * 4u);
        std::vector<uint8_t> b4Slice2Mip0(static_cast<size_t>(sz) * sz * 4u);
        std::vector<uint8_t> m1Empty(static_cast<size_t>(m1) * m1 * 4u, 40u);
        b4Slice2Mip1.assign(static_cast<size_t>(m1) * m1 * 4u, 80u);

        for (uint32_t y = 0; y < sz; ++y)
        {
            for (uint32_t x = 0; x < sz; ++x)
            {
                // Slice 0：静态红白蓝十字基准（永不更新，用于目视及读回证明无串层）
                const bool cross = (std::abs(static_cast<int>(x) - 32) < 5) || (std::abs(static_cast<int>(y) - 32) < 5);
                writePixel(b4Slice0, sz, x, y, cross ? 245 : 30, cross ? 80 : 60, cross ? 70 : 150);

                // Slice 1：暗绿边框底图（中间 [12..52) 由 Behaviour 局部写波纹）
                writePixel(b4Slice1, sz, x, y, 25, 95, 55);

                // Slice 2 mip 0：深紫底（展牌 2 固定采 mip 1）
                writePixel(b4Slice2Mip0, sz, x, y, 75, 35, 110);
            }
        }

        // slice-major 排列: [slice0 mip0, slice0 mip1, slice1 mip0, slice1 mip1, slice2 mip0, slice2 mip1]
        std::vector<uint8_t> chain;
        chain.insert(chain.end(), b4Slice0.begin(), b4Slice0.end());
        chain.insert(chain.end(), m1Empty.begin(), m1Empty.end());
        chain.insert(chain.end(), b4Slice1.begin(), b4Slice1.end());
        chain.insert(chain.end(), m1Empty.begin(), m1Empty.end());
        chain.insert(chain.end(), b4Slice2Mip0.begin(), b4Slice2Mip0.end());
        chain.insert(chain.end(), b4Slice2Mip1.begin(), b4Slice2Mip1.end());

        mBooth4Tex = T3D_TEXTURE_MGR.createTexture2DArray(
            "Booth4_Array64x64x3", sz, sz, PixelFormat::E_PF_R8G8B8A8,
            TextureUpdateBehaviour::kBooth4Layers, makeOwnedBuffer(chain),
            TextureUpdateBehaviour::kBooth4Mips, 1, 0, Usage::kStatic, kCPURead);

        if (mBooth4Tex != nullptr && mTex2DArrayShader != nullptr)
        {
            setMipSampler(mBooth4Tex.get(), false);
            const Real offsetsX[3] = { -0.78f, 0.0f, 0.78f };
            const Real mipSel[3]   = {  0.0f,  0.0f, 1.0f  };

            std::vector<Vertex> b = { { Vector3(-0.36f, -0.52f, -0.05f), Vector3::UNIT_Z, Vector2::ZERO },
                                      { Vector3( 0.36f,  0.52f,  0.05f), Vector3::UNIT_Z, Vector2::ZERO } };
            for (int s = 0; s < 3; ++s)
            {
                MaterialPtr mat = createTexturedMaterial(
                    "Booth4MatSlice" + std::to_string(s), mTex2DArrayShader.get(),
                    mBooth4Tex.get(), Vector4(static_cast<Real>(s), mipSel[s], 0.0f, 0.0f));
                if (mat != nullptr)
                {
                    MeshPtr q = buildQuadMesh("Booth4Mesh" + std::to_string(s), mat->getUUID(), 0.70f, 1.00f, false);
                    attachMesh(boothXforms[3].get(), "Booth4Panel" + std::to_string(s), Vector3(offsetsX[s], 1.52f, 0.0f), q.get(), b);
                }
            }
        }
        if (mBehaviour != nullptr)
        {
            mBehaviour->setBooth4(mBooth4Tex.get());
        }
    }

    // -------------------------------------------------------------------------
    // 展台 5：体积能量切片柱（32x32x16, Usage::kStatic, kCPURead）
    // -------------------------------------------------------------------------
    std::vector<uint8_t> b5Volume;
    {
        const uint32_t vw = TextureUpdateBehaviour::kBooth5Width;
        const uint32_t vh = TextureUpdateBehaviour::kBooth5Height;
        const uint32_t vd = TextureUpdateBehaviour::kBooth5Depth;
        b5Volume.resize(static_cast<size_t>(vw) * vh * vd * 4u);

        for (uint32_t z = 0; z < vd; ++z)
        {
            for (uint32_t y = 0; y < vh; ++y)
            {
                for (uint32_t x = 0; x < vw; ++x)
                {
                    const size_t off = ((static_cast<size_t>(z) * vh + y) * vw + x) * 4u;
                    const bool outerGrid = (x == 0 || y == 0 || x + 1 == vw || y + 1 == vh);
                    b5Volume[off + 0] = outerGrid ? 70u : static_cast<uint8_t>(18u + z * 4u);
                    b5Volume[off + 1] = outerGrid ? 90u : 25u;
                    b5Volume[off + 2] = outerGrid ? 130u : static_cast<uint8_t>(48u + z * 6u);
                    b5Volume[off + 3] = 255u;
                }
            }
        }

        mBooth5Tex = T3D_TEXTURE_MGR.createTexture3D(
            "Booth5_Volume32x32x16", vw, vh, vd, PixelFormat::E_PF_R8G8B8A8,
            makeOwnedBuffer(b5Volume), 1, Usage::kStatic, kCPURead);

        Transform3DPtr movingSliceXform = nullptr;
        MaterialPtr movingSliceMat = nullptr;
        const Real baseY = 0.85f;
        const Real colH = 1.65f;

        if (mBooth5Tex != nullptr && mBooth5Tex->getPixelBuffer() != nullptr && mTex3DShader != nullptr)
        {
            // 3 层固定高度对照切片（z=0.10 暗色底、z=0.50 核心亮区、z=0.90 暗色顶）
            static const Real kFixedW[3] = { 0.10f, 0.50f, 0.90f };
            std::vector<Vertex> b = { { Vector3(-0.48f, -0.05f, -0.48f), Vector3::UP, Vector2::ZERO },
                                      { Vector3( 0.48f,  0.05f,  0.48f), Vector3::UP, Vector2::ZERO } };
            for (int k = 0; k < 3; ++k)
            {
                MaterialPtr mat = createTexturedMaterial(
                    "Booth5FixedMat" + std::to_string(k), mTex3DShader.get(),
                    mBooth5Tex.get(), Vector4(kFixedW[k], 0, 0, 0), Vector4(0.45f, 0.55f, 0.70f, 1.0f));
                if (mat != nullptr)
                {
                    MeshPtr q = buildQuadMesh("Booth5FixedMesh" + std::to_string(k), mat->getUUID(), 0.92f, 0.92f, true);
                    attachMesh(boothXforms[4].get(), "Booth5Fixed" + std::to_string(k),
                        Vector3(-0.55f, baseY + kFixedW[k] * colH, 0.0f), q.get(), b);
                }
            }

            // 1 张上下往复扫描的动态切面（位于右侧，略大并带金色边框）
            movingSliceMat = createTexturedMaterial(
                "Booth5MovingMat", mTex3DShader.get(),
                mBooth5Tex.get(), Vector4(0.5f, 0, 0, 0), Vector4(1.0f, 0.85f, 0.25f, 1.0f));
            if (movingSliceMat != nullptr)
            {
                MeshPtr q = buildQuadMesh("Booth5MovingMesh", movingSliceMat->getUUID(), 1.05f, 1.05f, true);
                GameObjectPtr obj = GameObject::create("Booth5MovingSlice");
                movingSliceXform = obj->addComponent<Transform3D>();
                movingSliceXform->setPosition(Vector3(0.55f, baseY + 0.5f * colH, 0.0f));
                boothXforms[4]->addChild(movingSliceXform);

                GeometryPtr geom = obj->addComponent<Geometry>();
                geom->setMeshObject(q, q->getSubMesh(kSubMeshName));
                AabbBoundPtr bound = obj->addComponent<AabbBound>();
                bound->setParams(-0.55f, 0.55f, -0.10f, 0.10f, -0.55f, 0.55f);
            }
        }
        else
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "TextureUpdateApp : Booth5 Texture3D unavailable, degrading !");
        }

        if (mBehaviour != nullptr)
        {
            mBehaviour->setBooth5(mBooth5Tex.get(), movingSliceXform.get(), movingSliceMat.get(), baseY, colH);
        }
    }

    // -------------------------------------------------------------------------
    // 展台 6：动态环境反射金属球（Cubemap 64x64, mipmaps=2, kStatic, kCPURead）
    // -------------------------------------------------------------------------
    std::vector<uint8_t> b6Face4Mip0, b6Face2Mip1;
    {
        const uint32_t sz = TextureUpdateBehaviour::kBooth6Size;
        const uint32_t m1 = sz / 2u;
        // 6 个面鲜明底色：+X 红, -X 青, +Y 黄, -Y 紫, +Z 蓝, -Z 绿
        static const uint8_t kFaceCol[6][3] =
        {
            {210,  60,  60},
            { 50, 200, 210},
            {230, 210,  65},
            {160,  70, 210},
            { 55, 110, 230},
            { 65, 205,  90},
        };

        std::vector<uint8_t> chain;
        for (uint32_t face = 0; face < 6u; ++face)
        {
            std::vector<uint8_t> f0(static_cast<size_t>(sz) * sz * 4u);
            for (uint32_t y = 0; y < sz; ++y)
            {
                for (uint32_t x = 0; x < sz; ++x)
                {
                    const bool grid = (x % 16u == 0) || (y % 16u == 0);
                    const uint8_t r = grid ? 245u : kFaceCol[face][0];
                    const uint8_t g = grid ? 245u : kFaceCol[face][1];
                    const uint8_t b = grid ? 245u : kFaceCol[face][2];
                    writePixel(f0, sz, x, y, r, g, b);
                }
            }

            std::vector<uint8_t> f1(static_cast<size_t>(m1) * m1 * 4u);
            for (uint32_t y = 0; y < m1; ++y)
            {
                for (uint32_t x = 0; x < m1; ++x)
                {
                    writePixel(f1, m1, x, y, kFaceCol[face][0], kFaceCol[face][1], kFaceCol[face][2]);
                }
            }

            if (face == 4u)
            {
                b6Face4Mip0 = f0;
            }
            if (face == 2u)
            {
                b6Face2Mip1 = f1;
            }

            chain.insert(chain.end(), f0.begin(), f0.end());
            chain.insert(chain.end(), f1.begin(), f1.end());
        }

        mBooth6Tex = T3D_TEXTURE_MGR.createCubemap(
            "Booth6_Cube64x64", sz, sz, PixelFormat::E_PF_R8G8B8A8,
            makeOwnedBuffer(chain), TextureUpdateBehaviour::kBooth6Mips, 1, 0, Tiny3D::UUID::INVALID,
            Usage::kStatic, kCPURead);

        MaterialPtr matMip0 = nullptr;
        MaterialPtr matMip1 = nullptr;

        if (mBooth6Tex != nullptr && mTexCubeShader != nullptr)
        {
            setMipSampler(mBooth6Tex.get(), false);
            matMip0 = createTexturedMaterial("Booth6SphereMip0Mat", mTexCubeShader.get(), mBooth6Tex.get(), Vector4(0.0f, 0, 0, 0));
            matMip1 = createTexturedMaterial("Booth6SphereMip1Mat", mTexCubeShader.get(), mBooth6Tex.get(), Vector4(1.0f, 0, 0, 0));

            std::vector<Vertex> b = { { Vector3(-0.55f, -0.55f, -0.55f), Vector3::UP, Vector2::ZERO },
                                      { Vector3( 0.55f,  0.55f,  0.55f), Vector3::UP, Vector2::ZERO } };
            if (matMip0 != nullptr)
            {
                MeshPtr s0 = buildSphereMesh("Booth6Sphere0", matMip0->getUUID(), 0.52f);
                attachMesh(boothXforms[5].get(), "Booth6LeftSphereMip0", Vector3(-0.60f, 1.45f, 0.0f), s0.get(), b);
            }
            if (matMip1 != nullptr)
            {
                MeshPtr s1 = buildSphereMesh("Booth6Sphere1", matMip1->getUUID(), 0.52f);
                attachMesh(boothXforms[5].get(), "Booth6RightSphereMip1", Vector3( 0.60f, 1.45f, 0.0f), s1.get(), b);
            }
        }
        if (mBehaviour != nullptr)
        {
            mBehaviour->setBooth6(mBooth6Tex.get(), matMip0.get(), matMip1.get());
        }
    }

    // 注入初始基准快照给 Behaviour，确保读回核对与 GPU 初始状态完全同步
    if (mBehaviour != nullptr)
    {
        mBehaviour->initExpectedSnapshots(
            b2Mip0, b2Mip1,
            b3Mip0, b3Mip1,
            b4Slice0, b4Slice1, b4Slice2Mip1,
            b5Volume,
            b6Face4Mip0, b6Face2Mip1);
    }
}

//------------------------------------------------------------------------------

void TextureUpdateApp::buildReadbackSmokeTextures()
{
    const uint32_t w = 61;
    const uint32_t h = 37;
    mSmokeExpected.resize(static_cast<size_t>(w) * h * 4u);
    for (uint32_t y = 0; y < h; ++y)
    {
        for (uint32_t x = 0; x < w; ++x)
        {
            writePixel(mSmokeExpected, w, x, y,
                static_cast<uint8_t>((x * 7u) & 0xFFu),
                static_cast<uint8_t>((y * 11u) & 0xFFu),
                static_cast<uint8_t>(((x + y) * 5u) & 0xFFu),
                255u);
        }
    }

    mSmokeReadbackTex = T3D_TEXTURE_MGR.createTexture2D(
        "__smoke_rb_src__", w, h, PixelFormat::E_PF_R8G8B8A8,
        makeOwnedBuffer(mSmokeExpected), 1, 1, 0, Tiny3D::UUID::INVALID,
        Usage::kImmutable, kCPURead);

    mSmokeDeniedTex = T3D_TEXTURE_MGR.createTexture2D(
        "__smoke_rb_denied__", w, h, PixelFormat::E_PF_R8G8B8A8,
        makeOwnedBuffer(mSmokeExpected), 1, 1, 0, Tiny3D::UUID::INVALID,
        Usage::kImmutable, kCPUNone);

    std::vector<uint8_t> immut(16u * 16u * 4u, 0x33u);
    mImmutableTex = T3D_TEXTURE_MGR.createTexture2D(
        "__neg_immutable__", 16, 16, PixelFormat::E_PF_R8G8B8A8,
        makeOwnedBuffer(immut), 1, 1, 0, Tiny3D::UUID::INVALID,
        Usage::kImmutable, kCPUNone);
}

//------------------------------------------------------------------------------

MaterialPtr TextureUpdateApp::createSolidMaterial(const String &name, const Vector3 &tint, bool gridFloor)
{
    if (mSolidShader == nullptr)
    {
        return nullptr;
    }
    MaterialPtr mat = T3D_MATERIAL_MGR.createMaterial(name, mSolidShader);
    if (mat == nullptr)
    {
        return nullptr;
    }
    StringArray en{""}, dis;
    mat->switchKeywords(en, dis);
    mat->setVector("gParams", Vector4(gridFloor ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f));
    mat->setVector("gCameraPos", Vector4(0.0f, 3.6f, -4.6f, 1.0f));
    mat->setVector("gTint", Vector4(tint.x(), tint.y(), tint.z(), 1.0f));
    mMaterials.push_back(mat);
    return mat;
}

//------------------------------------------------------------------------------

MaterialPtr TextureUpdateApp::createTexturedMaterial(const String &name, Shader *shader,
    Texture *tex, const Vector4 &params, const Vector4 &tint)
{
    if (shader == nullptr || tex == nullptr)
    {
        return nullptr;
    }
    MaterialPtr mat = T3D_MATERIAL_MGR.createMaterial(name, shader);
    if (mat == nullptr)
    {
        return nullptr;
    }
    StringArray en{""}, dis;
    mat->switchKeywords(en, dis);
    mat->setTexture("gTex", tex->getUUID());
    mat->setVector("gParams", params);
    mat->setVector("gCameraPos", Vector4(0.0f, 3.6f, -4.6f, 1.0f));
    mat->setVector("gTint", tint);
    mMaterials.push_back(mat);
    return mat;
}

//------------------------------------------------------------------------------

MeshPtr TextureUpdateApp::createMeshFromData(const String &name, const Tiny3D::UUID &matUUID,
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

MeshPtr TextureUpdateApp::buildBoxMesh(const String &name, const Tiny3D::UUID &matUUID, const Vector3 &e)
{
    std::vector<Vertex> verts;
    std::vector<uint16_t> indices;
    auto addFace = [&](const Vector3 &n, const Vector3 &p0, const Vector3 &p1, const Vector3 &p2, const Vector3 &p3)
    {
        const uint16_t base = static_cast<uint16_t>(verts.size());
        verts.push_back({ p0, n, Vector2(0, 0) });
        verts.push_back({ p1, n, Vector2(1, 0) });
        verts.push_back({ p2, n, Vector2(1, 1) });
        verts.push_back({ p3, n, Vector2(0, 1) });
        indices.push_back(base + 0); indices.push_back(base + 1); indices.push_back(base + 2);
        indices.push_back(base + 0); indices.push_back(base + 2); indices.push_back(base + 3);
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

MeshPtr TextureUpdateApp::buildQuadMesh(const String &name, const Tiny3D::UUID &matUUID, Real width, Real height, bool horizontal)
{
    const Real hw = width * 0.5f;
    const Real hh = height * 0.5f;
    std::vector<Vertex> verts;
    if (horizontal)
    {
        verts =
        {
            { Vector3(-hw, 0.0f, -hh), Vector3(0.0f, 1.0f, 0.0f), Vector2(0.0f, 0.0f) },
            { Vector3( hw, 0.0f, -hh), Vector3(0.0f, 1.0f, 0.0f), Vector2(1.0f, 0.0f) },
            { Vector3( hw, 0.0f,  hh), Vector3(0.0f, 1.0f, 0.0f), Vector2(1.0f, 1.0f) },
            { Vector3(-hw, 0.0f,  hh), Vector3(0.0f, 1.0f, 0.0f), Vector2(0.0f, 1.0f) },
        };
    }
    else
    {
        // 面朝 -Z（朝向展厅中心）
        verts =
        {
            { Vector3(-hw,  hh, 0.0f), Vector3(0.0f, 0.0f, -1.0f), Vector2(0.0f, 0.0f) },
            { Vector3( hw,  hh, 0.0f), Vector3(0.0f, 0.0f, -1.0f), Vector2(1.0f, 0.0f) },
            { Vector3( hw, -hh, 0.0f), Vector3(0.0f, 0.0f, -1.0f), Vector2(1.0f, 1.0f) },
            { Vector3(-hw, -hh, 0.0f), Vector3(0.0f, 0.0f, -1.0f), Vector2(0.0f, 1.0f) },
        };
    }
    std::vector<uint16_t> indices = { 0, 1, 2, 0, 2, 3 };
    return createMeshFromData(name, matUUID, verts, indices);
}

//------------------------------------------------------------------------------

MeshPtr TextureUpdateApp::buildSphereMesh(const String &name, const Tiny3D::UUID &matUUID, Real radius, uint32_t stacks, uint32_t slices)
{
    std::vector<Vertex> verts;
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
            const Real theta = u * 2.0f * Math::PI;
            const Vector3 n(sinP * std::cos(theta), cosP, sinP * std::sin(theta));
            verts.push_back({ n * radius, n, Vector2(u, v) });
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
            indices.push_back(a); indices.push_back(d); indices.push_back(b);
            indices.push_back(b); indices.push_back(d); indices.push_back(c);
        }
    }

    return createMeshFromData(name, matUUID, verts, indices);
}

//------------------------------------------------------------------------------

void TextureUpdateApp::attachMesh(Transform3D *parent, const String &name, const Vector3 &localPos,
    Mesh *mesh, const std::vector<Vertex> &verts)
{
    if (parent == nullptr || mesh == nullptr)
    {
        return;
    }

    GameObjectPtr go = GameObject::create(name);
    Transform3DPtr xform = go->addComponent<Transform3D>();
    xform->setPosition(localPos);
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
}

//------------------------------------------------------------------------------
// 引擎层补充读回与负向自检（仅在第 2 帧、动态更新已执行一轮后跑一次）
//------------------------------------------------------------------------------

void TextureUpdateApp::onRender()
{
    ++mFrameCount;

    if (mChecksEnqueued || mChecksCompleted)
    {
        return;
    }

    // 确保 Behaviour::onUpdate 至少已执行过 1 轮动态纹理更新
    if (mFrameCount < 2u || (mBehaviour != nullptr && mBehaviour->getUpdateStepCount() == 0u))
    {
        return;
    }

    runNegativeEngineChecks();
    enqueueReadbacks();
    mChecksEnqueued = true;
}

//------------------------------------------------------------------------------

void TextureUpdateApp::onPostRender()
{
    if (!mChecksEnqueued || mChecksCompleted)
    {
        return;
    }

    verifyReadbacks();
    mChecksCompleted = true;

    T3D_LOG_INFO(LOG_TAG_APP,
        "TextureUpdateApp : self-check summary -> PASS=%u, FAIL=%u, SKIP=%u",
        mPassCount, mFailCount, mSkipCount);
    T3D_ASSERT(mFailCount == 0u);
}

//------------------------------------------------------------------------------

void TextureUpdateApp::runNegativeEngineChecks()
{
    auto recordCheck = [this](const char *label, bool ok)
    {
        if (ok)
        {
            ++mPassCount;
            T3D_LOG_INFO(LOG_TAG_APP, "TextureUpdateApp : [PASS] %s", label);
        }
        else
        {
            ++mFailCount;
            T3D_LOG_ERROR(LOG_TAG_APP, "TextureUpdateApp : [FAIL] %s", label);
        }
    };

    std::vector<uint8_t> dummy(64u * 64u * 4u, 0x11u);

    // 1. kImmutable 拒绝 update 且 isUpdatable() == false
    if (mImmutableTex != nullptr)
    {
        const bool apiQueryOk = !mImmutableTex->isUpdatable() && !mImmutableTex->supportsPartialUpdate();
        const TResult ret = mImmutableTex->update(0, 0, TextureBox{}, dummy.data(), 16u * 4u, 0);
        recordCheck("Neg: kImmutable rejected by Texture::update", apiQueryOk && T3D_FAILED(ret));
    }

    // 2. kDynamic 的可移植语义 supportsPartialUpdate() == false；D3D11 进一步验证局部盒被拒
    if (mBooth1Tex != nullptr)
    {
        const bool flagOk = mBooth1Tex->isUpdatable() && !mBooth1Tex->supportsPartialUpdate();
        recordCheck("Neg: kDynamic supportsPartialUpdate() == false", flagOk);

        RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
        if (renderer != nullptr && renderer->getName() == RHIRenderer::DIRECT3D11)
        {
            const TResult ret = mBooth1Tex->update(0, 0, TextureBox{2, 2, 0, 8, 8, 1}, dummy.data(), 8u * 4u, 0);
            recordCheck("Neg: D3D11 kDynamic partial TextureBox rejected", T3D_FAILED(ret));
        }
    }

    // 3. 越界与过小 rowPitch 校验
    if (mBooth2Tex != nullptr)
    {
        const bool flagOk = mBooth2Tex->isUpdatable() && mBooth2Tex->supportsPartialUpdate();
        const TResult retBox   = mBooth2Tex->update(0, 0, TextureBox{60, 0, 0, 8, 8, 1}, dummy.data(), 8u * 4u, 0);
        const TResult retMip   = mBooth2Tex->update(5, 0, TextureBox{}, dummy.data(), 4u, 0);
        const TResult retSlice = mBooth2Tex->update(0, 2, TextureBox{}, dummy.data(), 64u * 4u, 0);
        const TResult retPitch = mBooth2Tex->update(0, 0, TextureBox{0, 0, 0, 16, 8, 1}, dummy.data(), 16u * 4u - 4u, 0);
        recordCheck("Neg: TextureBox/mip/slice out-of-bounds & small rowPitch rejected",
            flagOk && T3D_FAILED(retBox) && T3D_FAILED(retMip) && T3D_FAILED(retSlice) && T3D_FAILED(retPitch));
    }

    // 4. BC3 非 4x4 块对齐局部更新被拒
    if (mBooth3Tex != nullptr && mBooth3Tex->getPixelBuffer() != nullptr)
    {
        const TResult retUnaligned = mBooth3Tex->update(0, 0, TextureBox{2, 0, 0, 8, 8, 1}, dummy.data(), 32u, 0);
        recordCheck("Neg: BC3 unaligned TextureBox rejected", T3D_FAILED(retUnaligned));
    }
    else
    {
        ++mSkipCount;
        T3D_LOG_INFO(LOG_TAG_APP, "TextureUpdateApp : [SKIP] Neg BC3 unaligned check (BC3 unavailable)");
    }

    // 5. 未带 kCPURead 的纹理调用 map 返回 invalid handle
    if (mSmokeDeniedTex != nullptr)
    {
        const ReadbackHandle h = mSmokeDeniedTex->map(ReadbackRegion{});
        recordCheck("Neg: kCPUNone Texture::map rejected", !h.isValid());
    }
}

//------------------------------------------------------------------------------

void TextureUpdateApp::enqueueReadbacks()
{
    if (!T3D_AGENT.getRenderCapabilities().supportsReadback)
    {
        ++mSkipCount;
        T3D_LOG_INFO(LOG_TAG_APP, "TextureUpdateApp : [SKIP] GPU readback not supported on current backend");
        return;
    }

    // 冒烟 2D 纹理读回（承接原 TextureApp）
    if (mSmokeReadbackTex != nullptr)
    {
        mSmokeHandle = mSmokeReadbackTex->map(ReadbackRegion{});
    }

    // 展台 1：kDynamic -> Texture::blitTo -> kStatic|kCPURead -> Texture::map
    if (mBooth1Tex != nullptr && mBooth1ReadbackDst != nullptr)
    {
        const TResult blitRet = mBooth1Tex->blitTo(mBooth1ReadbackDst.get());
        if (T3D_SUCCEEDED(blitRet))
        {
            mBooth1Handle = mBooth1ReadbackDst->map(ReadbackRegion{});
        }
        else
        {
            ++mFailCount;
            T3D_LOG_ERROR(LOG_TAG_APP, "TextureUpdateApp : [FAIL] Booth1 Texture::blitTo returned %d", blitRet);
        }
    }

    // 展台 2：mip 0 与 mip 1
    if (mBooth2Tex != nullptr)
    {
        ReadbackRegion r0; r0.mipLevel = 0;
        ReadbackRegion r1; r1.mipLevel = 1;
        mBooth2Mip0Handle = mBooth2Tex->map(r0);
        mBooth2Mip1Handle = mBooth2Tex->map(r1);
    }

    // 展台 3：BC3 mip 0 与 mip 1
    if (mBooth3Tex != nullptr && mBooth3Tex->getPixelBuffer() != nullptr
        && (mBehaviour == nullptr || mBehaviour->isBooth3Available()))
    {
        ReadbackRegion r0; r0.mipLevel = 0;
        ReadbackRegion r1; r1.mipLevel = 1;
        mBooth3Mip0Handle = mBooth3Tex->map(r0);
        mBooth3Mip1Handle = mBooth3Tex->map(r1);
    }

    // 展台 4：2DArray slice 0 / slice 1 / slice 2 mip 1
    if (mBooth4Tex != nullptr)
    {
        ReadbackRegion s0; s0.mipLevel = 0; s0.arraySlice = 0;
        ReadbackRegion s1; s1.mipLevel = 0; s1.arraySlice = 1;
        ReadbackRegion s2; s2.mipLevel = 1; s2.arraySlice = 2;
        mBooth4Slice0Handle = mBooth4Tex->map(s0);
        mBooth4Slice1Handle = mBooth4Tex->map(s1);
        mBooth4Slice2Mip1Handle = mBooth4Tex->map(s2);
    }

    // 展台 5：3D 体积纹理
    if (mBooth5Tex != nullptr && mBooth5Tex->getPixelBuffer() != nullptr
        && (mBehaviour == nullptr || mBehaviour->isBooth5Available()))
    {
        mBooth5Handle = mBooth5Tex->map(ReadbackRegion{});
    }

    // 展台 6：Cubemap face 4 mip 0 与 face 2 mip 1
    if (mBooth6Tex != nullptr)
    {
        ReadbackRegion f4; f4.mipLevel = 0; f4.arraySlice = 4;
        ReadbackRegion f2; f2.mipLevel = 1; f2.arraySlice = 2;
        mBooth6Face4Handle = mBooth6Tex->map(f4);
        mBooth6Face2Mip1Handle = mBooth6Tex->map(f2);
    }
}

//------------------------------------------------------------------------------

void TextureUpdateApp::verifyReadbacks()
{
    if (!T3D_AGENT.getRenderCapabilities().supportsReadback)
    {
        return;
    }

    auto verifyTex = [this](const char *label, Texture *tex, ReadbackHandle handle,
        const std::vector<uint8_t> &expected, bool testDoubleUnmap = false)
    {
        if (tex == nullptr || !handle.isValid())
        {
            ++mSkipCount;
            T3D_LOG_INFO(LOG_TAG_APP, "TextureUpdateApp : [SKIP] %s (handle invalid or texture unavailable)", label);
            return;
        }

        Buffer dst;
        const TResult ret = tex->unmap(handle, dst);
        if (T3D_FAILED(ret))
        {
            ++mFailCount;
            T3D_LOG_ERROR(LOG_TAG_APP, "TextureUpdateApp : [FAIL] %s unmap failed (ret=%d)", label, ret);
            return;
        }

        const size_t bad = countByteMismatches(dst.Data, dst.DataSize, expected);
        dst.release();

        bool doubleUnmapOk = true;
        if (testDoubleUnmap)
        {
            Buffer dummy;
            const TResult ret2 = tex->unmap(handle, dummy);
            doubleUnmapOk = (ret2 == T3D_ERR_INVALID_PARAM);
            dummy.release();
        }

        if (bad == 0u && doubleUnmapOk)
        {
            ++mPassCount;
            T3D_LOG_INFO(LOG_TAG_APP, "TextureUpdateApp : [PASS] %s (mismatched=0, bytes=%zu)", label, expected.size());
        }
        else
        {
            ++mFailCount;
            T3D_LOG_ERROR(LOG_TAG_APP, "TextureUpdateApp : [FAIL] %s (mismatched=%zu, doubleUnmapOk=%d)",
                label, bad, doubleUnmapOk ? 1 : 0);
        }
    };

    verifyTex("Smoke 2D 61x37 Readback + ConsumedHandle", mSmokeReadbackTex.get(), mSmokeHandle, mSmokeExpected, true);

    if (mBehaviour == nullptr)
    {
        return;
    }

    verifyTex("Booth1 Dynamic 61x37 RowPitch=300 blitTo+map", mBooth1ReadbackDst.get(), mBooth1Handle, mBehaviour->getExpectedBooth1Mip0());
    verifyTex("Booth2 Static 2D Mip0 Partial+RowPitch", mBooth2Tex.get(), mBooth2Mip0Handle, mBehaviour->getExpectedBooth2Mip0());
    verifyTex("Booth2 Static 2D Mip1 Partial+RowPitch", mBooth2Tex.get(), mBooth2Mip1Handle, mBehaviour->getExpectedBooth2Mip1());
    verifyTex("Booth3 BC3 Mip0 Block-Aligned Partial", mBooth3Tex.get(), mBooth3Mip0Handle, mBehaviour->getExpectedBooth3Mip0());
    verifyTex("Booth3 BC3 Mip1 Block-Aligned Partial", mBooth3Tex.get(), mBooth3Mip1Handle, mBehaviour->getExpectedBooth3Mip1());
    verifyTex("Booth4 2DArray Slice0 Unchanged", mBooth4Tex.get(), mBooth4Slice0Handle, mBehaviour->getExpectedBooth4Slice0());
    verifyTex("Booth4 2DArray Slice1 Mip0 Partial", mBooth4Tex.get(), mBooth4Slice1Handle, mBehaviour->getExpectedBooth4Slice1());
    verifyTex("Booth4 2DArray Slice2 Mip1 Full", mBooth4Tex.get(), mBooth4Slice2Mip1Handle, mBehaviour->getExpectedBooth4Slice2Mip1());
    verifyTex("Booth5 Texture3D 32x32x16 Custom Pitches", mBooth5Tex.get(), mBooth5Handle, mBehaviour->getExpectedBooth5Volume());
    verifyTex("Booth6 Cubemap Face4 Mip0 Partial", mBooth6Tex.get(), mBooth6Face4Handle, mBehaviour->getExpectedBooth6Face4Mip0());
    verifyTex("Booth6 Cubemap Face2 Mip1 Full", mBooth6Tex.get(), mBooth6Face2Mip1Handle, mBehaviour->getExpectedBooth6Face2Mip1());
}
