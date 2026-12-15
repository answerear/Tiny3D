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

#include "OcclusionCullingApp.h"
#include "OcclusionCullingBehaviour.h"
#include "OcclusionCullingShaders.h"
#include "Render/T3DRenderPipeline.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>
#include <sstream>

#define LOG_TAG_APP     "APP"


using namespace Tiny3D;

namespace
{
    struct CityVertex
    {
        Vector3 position;
        Vector3 normal;
        Vector3 color;
    };

    struct Random
    {
        uint32_t state {0x1234567u};

        Real next()
        {
            state = state * 1664525u + 1013904223u;
            return static_cast<Real>(state >> 8) / static_cast<Real>(1u << 24);
        }

        Real range(Real lo, Real hi) { return lo + (hi - lo) * next(); }
    };

    const uint32_t kBlocks = 8;
    const Real kBlockSize = 40.0f;
    const Real kStreetWidth = 14.0f;
    const Real kPitch = kBlockSize + kStreetWidth;
    const Real kCityOrigin = -0.5f * kPitch * static_cast<Real>(kBlocks);
    const Real kCurbHeight = 0.15f;

    Real streetMin(uint32_t i) { return kCityOrigin + kPitch * static_cast<Real>(i); }
    Real streetCenter(uint32_t i) { return streetMin(i) + 0.5f * kStreetWidth; }
    Real blockMin(uint32_t i) { return streetMin(i) + kStreetWidth; }
    Real blockMax(uint32_t i) { return blockMin(i) + kBlockSize; }

    void addBox(TArray<CityVertex> &vertices, const Vector3 &minPos, const Vector3 &maxPos, const Vector3 &color)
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
            // Tiny3D 左手系默认正面为顺时针（FrontAnticlockwise == false），按 CW 绕序生成外侧面
            const int order[6] = { q.a, q.cc, q.b, q.a, q.d, q.cc };
            for (int idx : order)
            {
                vertices.push_back({ c[idx], q.n, color });
            }
        }
    }

    void addBeam(TArray<CityVertex> &vertices, const Vector3 &a, const Vector3 &b, Real radius, const Vector3 &color)
    {
        Vector3 dir = b - a;
        dir.normalize();
        const Vector3 ref = (std::fabs(dir.y()) < 0.9f) ? Vector3::UNIT_Y : Vector3::UNIT_X;
        Vector3 side = dir.cross(ref);
        side.normalize();
        Vector3 up = side.cross(dir);
        up.normalize();
        const Vector3 offsets[4] = { side + up, up - side, -side - up, side - up };
        const Vector3 normals[4] = { up, -side, -up, side };
        for (int f = 0; f < 4; ++f)
        {
            const Vector3 o0 = offsets[f] * radius;
            const Vector3 o1 = offsets[(f + 1) % 4] * radius;
            const Vector3 quad[6] = { a + o0, b + o0, b + o1, a + o0, b + o1, a + o1 };
            for (const Vector3 &p : quad)
            {
                vertices.push_back({ p, normals[f], color });
            }
        }
    }

    MeshPtr createCityAtlasMesh(const String &meshName, const TArray<CityVertex> &verts, SubMeshes &&subMeshes)
    {
        const uint32_t vertCount = static_cast<uint32_t>(verts.size());
        if (vertCount == 0 || subMeshes.empty())
        {
            return nullptr;
        }

        VertexAttributes attributes;
        attributes.push_back(VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_POSITION, 0));
        attributes.push_back(VertexAttribute(0, sizeof(Vector3), VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_NORMAL, 0));
        attributes.push_back(VertexAttribute(0, sizeof(Vector3) * 2, VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_DIFFUSE, 0));

        Buffer vb;
        vb.DataSize = sizeof(CityVertex) * vertCount;
        vb.Data = T3D_POD_NEW_ARRAY(uint8_t, vb.DataSize);
        memcpy(vb.Data, verts.data(), vb.DataSize);

        Vertices vertexBuffers(1);
        vertexBuffers[0] = vb;
        VertexStrides strides(1, sizeof(CityVertex));
        VertexOffsets offsets(1, 0);

        return T3D_MESH_MGR.createMesh(meshName, std::move(attributes),
            std::move(vertexBuffers), std::move(strides), std::move(offsets), std::move(subMeshes));
    }
}

OcclusionCullingApp theApp;

//------------------------------------------------------------------------------

OcclusionCullingApp::OcclusionCullingApp()
{
}

OcclusionCullingApp::~OcclusionCullingApp()
{
}

TResult OcclusionCullingApp::applicationDidFinishLaunching(int32_t argc, char *argv[])
{
    ScenePtr scene = T3D_SCENE_MGR.createScene("OcclusionCulling");
    scene->init();
    T3D_SCENE_MGR.setCurrentScene(scene);

    RenderWindowPtr rw = T3D_AGENT.getDefaultRenderWindow();
    RenderTargetPtr rt = RenderTarget::create(rw);

    ShaderPtr cityShader = createCityShader();
    if (cityShader == nullptr)
    {
        return T3D_ERR_RES_LOAD_FAILED;
    }

    mCityMaterial = T3D_MATERIAL_MGR.createMaterial("CityMaterial", cityShader.get());
    if (mCityMaterial == nullptr)
    {
        return T3D_ERR_RES_LOAD_FAILED;
    }

    const ColorRGB skyColor(0.62f, 0.72f, 0.84f);
    Vector3 toSun(0.35f, 0.8f, 0.25f);
    toSun.normalize();
    mCityMaterial->setVector("gToSun", Vector4(toSun.x(), toSun.y(), toSun.z(), 0.0f));
    mCityMaterial->setVector("gSkyColor", Vector4(skyColor.red(), skyColor.green(), skyColor.blue(), 0.0042f));

    Transform3D *root = scene->getRootTransform();

    // S3-2：所有城市网格合并进单一共享非索引顶点缓冲（CityAtlas），每个物件只记录 SubMesh 的 (vertexStart, vertexCount)
    TArray<CityVertex> allCityVerts;
    allCityVerts.reserve(260000);
    SubMeshes citySubMeshes;
    struct PendingCityGeom
    {
        String      subName;
        GeometryPtr geom;
    };
    TArray<PendingCityGeom> pendingGeoms;
    pendingGeoms.reserve(1530);

    auto appendCitySubMesh = [&](const String &subName, const TArray<CityVertex> &verts)
    {
        const uint32_t startVert = static_cast<uint32_t>(allCityVerts.size());
        const uint32_t countVert = static_cast<uint32_t>(verts.size());
        allCityVerts.insert(allCityVerts.end(), verts.begin(), verts.end());
        SubMeshPtr submesh = SubMesh::create(subName, mCityMaterial->getUUID(), PrimitiveType::kTriangleList, Buffer(), false);
        submesh->setVertexRange(startVert, countVert);
        citySubMeshes.emplace(subName, submesh);
    };

    // 1. 地面（不参与遮挡剔除，Pass 1 最前直画写入深度）
    {
        TArray<CityVertex> ground;
        const Real lo = kCityOrigin - 40.0f;
        const Real hi = -kCityOrigin + kStreetWidth + 40.0f;
        const Vector3 asphalt(0.16f, 0.16f, 0.18f);
        const Vector3 up(0.0f, 1.0f, 0.0f);
        const Vector3 quad[6] =
        {
            Vector3(lo, 0.0f, lo), Vector3(lo, 0.0f, hi), Vector3(hi, 0.0f, hi),
            Vector3(lo, 0.0f, lo), Vector3(hi, 0.0f, hi), Vector3(hi, 0.0f, lo),
        };
        for (const Vector3 &p : quad)
        {
            ground.push_back({ p, up, asphalt });
        }
        for (uint32_t i = 0; i < kBlocks; ++i)
        {
            for (uint32_t j = 0; j < kBlocks; ++j)
            {
                addBox(ground, Vector3(blockMin(i), 0.0f, blockMin(j)), Vector3(blockMax(i), kCurbHeight, blockMax(j)),
                    Vector3(0.42f, 0.42f, 0.40f));
            }
        }

        if (!ground.empty())
        {
            const String groundSubName = "CityGround";
            appendCitySubMesh(groundSubName, ground);

            GameObjectPtr go = GameObject::create(groundSubName);
            Transform3DPtr xform = go->addComponent<Transform3D>();
            root->addChild(xform);

            GeometryPtr geom = go->addComponent<Geometry>();
            geom->setUseSharedMaterial(true);
            geom->setOcclusionCullable(false);
            pendingGeoms.push_back({ groundSubName, geom });
        }
    }

    // 2. 城市建筑、路灯、汽车、电线、路牌（每个作为标准 GameObject + Geometry + AabbBound）
    Random rng;
    uint32_t objectCount = 0;
    TArray<CityVertex> objVerts;

    auto spawnCityObject = [&](const char *prefix, const Vector3 &tintColor)
    {
        if (objVerts.empty())
        {
            return;
        }

        Vector3 minPos = objVerts[0].position;
        Vector3 maxPos = objVerts[0].position;
        for (CityVertex &v : objVerts)
        {
            const Vector3 &p = v.position;
            minPos = Vector3(std::min(minPos.x(), p.x()), std::min(minPos.y(), p.y()), std::min(minPos.z(), p.z()));
            maxPos = Vector3(std::max(maxPos.x(), p.x()), std::max(maxPos.y(), p.y()), std::max(maxPos.z(), p.z()));
            v.color = Vector3(v.color.x() * tintColor.x(), v.color.y() * tintColor.y(), v.color.z() * tintColor.z());
        }

        const Vector3 origin(0.5f * (minPos.x() + maxPos.x()), 0.0f, 0.5f * (minPos.z() + maxPos.z()));
        for (CityVertex &v : objVerts)
        {
            v.position = v.position - origin;
        }

        std::stringstream ss;
        ss << prefix << "_" << objectCount++;
        const String objName = ss.str();

        appendCitySubMesh(objName, objVerts);
        objVerts.clear();

        GameObjectPtr go = GameObject::create(objName);
        Transform3DPtr xform = go->addComponent<Transform3D>();
        root->addChild(xform);
        xform->setPosition(origin);

        GeometryPtr geom = go->addComponent<Geometry>();
        geom->setUseSharedMaterial(true);
        geom->setOcclusionCullable(true);
        pendingGeoms.push_back({ objName, geom });

        AabbBoundPtr bound = go->addComponent<AabbBound>();
        const Vector3 localMin = minPos - origin;
        const Vector3 localMax = maxPos - origin;
        bound->setParams(localMin.x(), localMax.x(), localMin.y(), localMax.y(), localMin.z(), localMax.z());
        geom->setRenderBound(bound.get());
    };

    struct Part { Vector3 minPos; Vector3 maxPos; Vector3 color; };
    auto addObject = [&](const char *prefix, std::initializer_list<Part> parts, const Vector3 &tintColor = Vector3(1.0f, 1.0f, 1.0f))
    {
        objVerts.clear();
        for (const Part &p : parts)
        {
            addBox(objVerts, p.minPos, p.maxPos, p.color);
        }
        spawnCityObject(prefix, tintColor);
    };

    // 建筑
    for (uint32_t i = 0; i < kBlocks; ++i)
    {
        for (uint32_t j = 0; j < kBlocks; ++j)
        {
            const Real bx = blockMin(i);
            const Real bz = blockMin(j);
            if ((i * 3 + j * 5) % 7 == 0)
            {
                const Real h = rng.range(3.0f, 6.0f);
                addObject("Plaza", {
                    { Vector3(bx + 9.0f, kCurbHeight, bz + 9.0f), Vector3(bx + 31.0f, h, bz + 31.0f),
                      Vector3(1.0f, 1.0f, 1.0f) } }, Vector3(0.62f, 0.58f, 0.50f));
                continue;
            }

            for (uint32_t a = 0; a < 2; ++a)
            {
                for (uint32_t b = 0; b < 2; ++b)
                {
                    const Real inset = rng.range(0.0f, 2.0f);
                    const Real x0 = bx + 3.0f + 18.0f * static_cast<Real>(a) + inset;
                    const Real z0 = bz + 3.0f + 18.0f * static_cast<Real>(b) + inset;
                    const Real x1 = x0 + 16.0f - 2.0f * inset;
                    const Real z1 = z0 + 16.0f - 2.0f * inset;
                    const Real h = rng.range(14.0f, 85.0f);
                    const Real tone = rng.range(0.45f, 0.75f);
                    const Vector3 color(tone + rng.range(0.0f, 0.12f), tone + rng.range(0.0f, 0.08f), tone + rng.range(0.0f, 0.15f));
                    addObject("Building", {
                        { Vector3(x0, kCurbHeight, z0), Vector3(x1, h, z1), Vector3(1.0f, 1.0f, 1.0f) },
                        { Vector3(x0 + 4.0f, h, z0 + 4.0f), Vector3(x1 - 5.0f, h + 3.0f, z1 - 6.0f), Vector3(0.8f, 0.8f, 0.8f) } },
                        color);
                }
            }
        }
    }

    // 路灯
    const Vector3 poleColor(0.24f, 0.25f, 0.27f);
    const Vector3 headColor(1.0f, 0.88f, 0.55f);
    const Real lampOffsets[3] = { 6.0f, 20.0f, 34.0f };
    for (uint32_t s = 0; s <= kBlocks; ++s)
    {
        for (uint32_t seg = 0; seg < kBlocks; ++seg)
        {
            for (Real offset : lampOffsets)
            {
                const Real along = blockMin(seg) + offset;
                for (int side = 0; side < 2; ++side)
                {
                    if ((side == 0 && s == 0) || (side == 1 && s == kBlocks))
                    {
                        continue;
                    }
                    const Real across = (side == 0) ? streetMin(s) - 1.2f : streetMin(s) + kStreetWidth + 1.2f;
                    const Real armLo = (side == 0) ? across : across - 1.6f;
                    const Real armHi = (side == 0) ? across + 1.6f : across;
                    for (int axis = 0; axis < 2; ++axis)
                    {
                        auto pt = [axis](Real a, Real y, Real c)
                        {
                            return (axis == 0) ? Vector3(a, y, c) : Vector3(c, y, a);
                        };
                        auto box = [&](Real a0, Real a1, Real y0, Real y1, Real c0, Real c1, const Vector3 &color)
                        {
                            const Vector3 p0 = pt(a0, y0, c0);
                            const Vector3 p1 = pt(a1, y1, c1);
                            return Part { Vector3(std::min(p0.x(), p1.x()), y0, std::min(p0.z(), p1.z())),
                                Vector3(std::max(p0.x(), p1.x()), y1, std::max(p0.z(), p1.z())), color };
                        };
                        addObject("Lamp", {
                            box(along - 0.12f, along + 0.12f, kCurbHeight, 6.0f, across - 0.12f, across + 0.12f, poleColor),
                            box(along - 0.25f, along + 0.25f, 5.8f, 6.1f, armLo, armHi, headColor) });
                    }
                }
            }
        }
    }

    // 车辆
    for (uint32_t s = 0; s <= kBlocks; ++s)
    {
        for (uint32_t seg = 0; seg < kBlocks; ++seg)
        {
            for (int lane = 0; lane < 2; ++lane)
            {
                for (int slot = 0; slot < 6; ++slot)
                {
                    for (int axis = 0; axis < 2; ++axis)
                    {
                        if (rng.next() > 0.12f)
                        {
                            continue;
                        }
                        const Real along = blockMin(seg) + 4.0f + 6.4f * static_cast<Real>(slot);
                        const Real across = streetCenter(s) + ((lane == 0) ? -3.5f : 3.5f);
                        const Vector3 color(rng.range(0.1f, 0.9f), rng.range(0.1f, 0.9f), rng.range(0.1f, 0.9f));
                        auto part = [axis](Real a0, Real a1, Real y0, Real y1, Real c0, Real c1, const Vector3 &col)
                        {
                            return (axis == 0)
                                ? Part { Vector3(a0, y0, c0), Vector3(a1, y1, c1), col }
                                : Part { Vector3(c0, y0, a0), Vector3(c1, y1, a1), col };
                        };
                        addObject("Car", {
                            part(along - 2.1f, along + 2.1f, 0.25f, 1.15f, across - 0.95f, across + 0.95f, Vector3(1.0f, 1.0f, 1.0f)),
                            part(along - 1.1f, along + 0.9f, 1.15f, 1.75f, across - 0.8f, across + 0.8f, Vector3(0.55f, 0.55f, 0.55f)) },
                            color);
                    }
                }
            }
        }
    }

    // 电线杆与电线跨度
    auto streetBox = [&](int axis, Real a0, Real a1, Real y0, Real y1, Real c0, Real c1, const Vector3 &color)
    {
        if (axis == 0)
        {
            addBox(objVerts, Vector3(a0, y0, c0), Vector3(a1, y1, c1), color);
        }
        else
        {
            addBox(objVerts, Vector3(c0, y0, a0), Vector3(c1, y1, a1), color);
        }
    };

    const Vector3 utilityPoleColor(0.36f, 0.28f, 0.20f);
    const Vector3 wireColor(0.04f, 0.04f, 0.05f);
    const uint32_t kWireSegments = 10;
    const Real kWireRadius = 0.02f;
    const Real wireAcross[3] = { -0.55f, 0.0f, 0.55f };
    const Real wireLift[3] = { 0.0f, 0.35f, 0.0f };
    for (uint32_t s = 0; s < kBlocks; ++s)
    {
        for (int axis = 0; axis < 2; ++axis)
        {
            auto pt = [axis](Real a, Real y, Real c) { return (axis == 0) ? Vector3(a, y, c) : Vector3(c, y, a); };
            const Real across = blockMin(s) + 0.6f;
            const Real armY = (axis == 0) ? 8.5f : 9.5f;
            const Real inset = (axis == 0) ? 1.0f : 2.5f;

            auto addPole = [&](Real a)
            {
                streetBox(axis, a - 0.11f, a + 0.11f, kCurbHeight, armY + 0.4f, across - 0.11f, across + 0.11f, utilityPoleColor);
                streetBox(axis, a - 0.06f, a + 0.06f, armY - 0.12f, armY, across - 0.7f, across + 0.7f, utilityPoleColor);
            };
            auto addWires = [&](Real a0, Real a1, Real sag)
            {
                for (int w = 0; w < 3; ++w)
                {
                    const Real c = across + wireAcross[w];
                    const Real y = armY + wireLift[w];
                    Vector3 prev = pt(a0, y, c);
                    for (uint32_t k = 1; k <= kWireSegments; ++k)
                    {
                        const Real t = static_cast<Real>(k) / static_cast<Real>(kWireSegments);
                        const Vector3 cur = pt(a0 + (a1 - a0) * t, y - 4.0f * sag * t * (1.0f - t), c);
                        addBeam(objVerts, prev, cur, kWireRadius, wireColor);
                        prev = cur;
                    }
                }
            };

            for (uint32_t seg = 0; seg < kBlocks; ++seg)
            {
                const Real a0 = blockMin(seg) + inset;
                const Real a1 = blockMax(seg) - inset;
                objVerts.clear();
                addPole(a0);
                addPole(a1);
                addWires(a0, a1, 1.1f);
                spawnCityObject("WireSpan", Vector3(1.0f, 1.0f, 1.0f));

                if (seg + 1 < kBlocks)
                {
                    objVerts.clear();
                    addWires(a1, blockMin(seg + 1) + inset, 0.35f);
                    spawnCityObject("WireCross", Vector3(1.0f, 1.0f, 1.0f));
                }
            }
        }
    }

    // 路牌与门架
    const Vector3 signPoleColor(0.55f, 0.56f, 0.58f);
    const Vector3 nameColor(0.05f, 0.42f, 0.18f);
    const Vector3 stopColor(0.78f, 0.06f, 0.05f);
    const Vector3 white(0.95f, 0.95f, 0.95f);
    for (uint32_t i = 0; i < kBlocks; ++i)
    {
        for (uint32_t j = 0; j < kBlocks; ++j)
        {
            const Real px = blockMin(i) + 2.2f;
            const Real pz = blockMin(j) + 2.2f;
            objVerts.clear();
            addBox(objVerts, Vector3(px - 0.04f, kCurbHeight, pz - 0.04f), Vector3(px + 0.04f, 3.7f, pz + 0.04f), signPoleColor);
            addBox(objVerts, Vector3(px - 0.6f, 3.15f, pz - 0.015f), Vector3(px + 0.6f, 3.4f, pz + 0.015f), nameColor);
            addBox(objVerts, Vector3(px - 0.015f, 3.45f, pz - 0.6f), Vector3(px + 0.015f, 3.7f, pz + 0.6f), nameColor);
            addBox(objVerts, Vector3(px - 0.3f, 2.0f, pz - 0.07f), Vector3(px + 0.3f, 2.6f, pz - 0.04f), stopColor);
            addBox(objVerts, Vector3(px - 0.22f, 2.25f, pz - 0.08f), Vector3(px + 0.22f, 2.35f, pz - 0.07f), white);
            spawnCityObject("Sign", Vector3(1.0f, 1.0f, 1.0f));
        }
    }

    const Vector3 gantryColor(0.50f, 0.51f, 0.53f);
    const Vector3 boardColor(0.06f, 0.30f, 0.62f);
    for (uint32_t s = 1; s < kBlocks; ++s)
    {
        for (uint32_t seg = 0; seg < kBlocks; ++seg)
        {
            for (int axis = 0; axis < 2; ++axis)
            {
                if ((s + seg * 2 + static_cast<uint32_t>(axis)) % 3 != 0)
                {
                    continue;
                }
                const Real along = blockMin(seg) + 27.0f;
                const Real c0 = streetMin(s) - 0.6f;
                const Real c1 = blockMin(s) + 0.6f;
                objVerts.clear();
                streetBox(axis, along - 0.12f, along + 0.12f, kCurbHeight, 6.5f, c0 - 0.12f, c0 + 0.12f, gantryColor);
                streetBox(axis, along - 0.12f, along + 0.12f, kCurbHeight, 6.5f, c1 - 0.12f, c1 + 0.12f, gantryColor);
                streetBox(axis, along - 0.1f, along + 0.1f, 6.2f, 6.45f, c0, c1, gantryColor);
                for (int lane = 0; lane < 2; ++lane)
                {
                    const Real center = streetCenter(s) + ((lane == 0) ? -3.5f : 3.5f);
                    streetBox(axis, along - 0.04f, along + 0.04f, 4.9f, 6.2f, center - 1.6f, center + 1.6f, boardColor);
                    for (int face = 0; face < 2; ++face)
                    {
                        const Real f0 = (face == 0) ? along - 0.05f : along + 0.04f;
                        const Real f1 = f0 + 0.01f;
                        streetBox(axis, f0, f1, 5.75f, 5.85f, center - 1.3f, center + 1.0f, white);
                        streetBox(axis, f0, f1, 5.35f, 5.45f, center - 1.3f, center + 0.6f, white);
                        streetBox(axis, f0, f1, 5.0f, 5.04f, center - 1.5f, center + 1.5f, white);
                    }
                }
                spawnCityObject("Gantry", Vector3(1.0f, 1.0f, 1.0f));
            }
        }
    }

    MeshPtr cityAtlas = createCityAtlasMesh("CityAtlas", allCityVerts, std::move(citySubMeshes));
    if (cityAtlas == nullptr)
    {
        return T3D_ERR_RES_LOAD_FAILED;
    }
    mCityMeshes.push_back(cityAtlas);
    for (const PendingCityGeom &item : pendingGeoms)
    {
        item.geom->setMeshObject(cityAtlas.get(), cityAtlas->getSubMesh(item.subName));
    }

    // 3. 相机与标准 FrustumBound + OC 开关
    GameObjectPtr camGO = GameObject::create("Camera");
    Transform3DPtr camXform = camGO->addComponent<Transform3D>();
    root->addChild(camXform);

    CameraPtr camera = camGO->addComponent<Camera>();
    camera->setOrder(0);
    Viewport vp {0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f};
    camera->setViewport(vp);
    camera->setClearFlags(Camera::ClearFlags::kSolidColor);
    camera->setClearColor(skyColor);
    camera->setRenderTarget(rt);
    camera->setProjectionType(Camera::Projection::kPerspective);
    camera->setFovY(Radian(Math::PI / 3.0f));
    Real as = Real(rw->getDescriptor().Width) / Real(rw->getDescriptor().Height);
    camera->setAspectRatio(as);
    camera->setNearPlaneDistance(0.3f);
    camera->setFarPlaneDistance(700.0f);
    camera->setOcclusionCullingEnabled(true);

    camGO->addComponent<FrustumBound>();

    OcclusionCullingBehaviourPtr behaviour = camGO->addComponent<OcclusionCullingBehaviour>();
    behaviour->setObjectCount(objectCount);

    bool checkCulling = false;
    bool gpuProfiling = true;
    for (int32_t i = 1; i < argc; ++i)
    {
        if (argv[i] == nullptr)
        {
            continue;
        }
        if (strcmp(argv[i], "--check-culling") == 0)
        {
            checkCulling = true;
        }
        else if (strcmp(argv[i], "--no-gpu-profiling") == 0)
        {
            gpuProfiling = false;
        }
    }

    RenderPipeline *pipeline = T3D_AGENT.getRenderPipeline();
    if (pipeline != nullptr)
    {
        pipeline->enableGPUProfiling(gpuProfiling);
        pipeline->enableOcclusionCullingValidation(checkCulling);
    }

    T3D_LOG_INFO(LOG_TAG_APP,
        "OcclusionCulling : built standard scene with %u cullable city objects + ground, OC enabled, validation %s, GPU profiling %s.",
        objectCount,
        checkCulling ? "ON (--check-culling)" : "OFF",
        gpuProfiling ? "ON" : "OFF (disabled via --no-gpu-profiling)");
    return T3D_OK;
}

void OcclusionCullingApp::applicationWillTerminate()
{
    mCityMeshes.clear();
    mCityMaterial = nullptr;
}
