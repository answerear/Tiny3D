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
    struct BarVertex
    {
        Vector3 position;
        Vector3 normal;
        float   color[4];
    };

    Real hash1(int32_t x)
    {
        uint32_t h = static_cast<uint32_t>(x) * 374761393u + 668265263u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return static_cast<Real>((h ^ (h >> 16)) & 0xFFFFu) / 65535.0f;
    }

    const Vector3 kLampPos[3] = { { -3.4f, 2.55f, 1.6f }, { -0.75f, 2.55f, 1.6f }, { 1.9f, 2.55f, 1.6f } };
    const Vector3 kCaseLightPos(6.3f, 3.0f, -0.3f);

    const Real kBackWallZ = 4.5f;
    const Real kWindowX0 = -3.2f, kWindowX1 = 3.2f, kWindowY0 = 1.3f, kWindowY1 = 3.3f;

    const Real kCaseX0 = 5.6f, kCaseX1 = 7.0f, kCaseZ0 = -0.65f, kCaseZ1 = 0.65f;
    const Real kCaseGlassY0 = 0.85f, kCaseGlassY1 = 2.25f;

    const Vector3 kTrayCenter(-0.9f, 1.14f, 1.6f);
    const Real kTrayRadius = 0.39f;

    const Vector3 kWood(0.32f, 0.17f, 0.08f);
    const Vector3 kWoodTop(0.42f, 0.23f, 0.11f);
    const Vector3 kDarkWood(0.2f, 0.11f, 0.06f);
    const Vector3 kBrass(0.7f, 0.55f, 0.22f);
    const Vector3 kPlaster(0.4f, 0.2f, 0.16f);

    void addQuad(TArray<BarVertex> &out, const Vector3 &a, const Vector3 &b, const Vector3 &c, const Vector3 &d,
        const Vector3 &n, const Vector3 &color, float alpha = 1.0f)
    {
        for (const Vector3 *p : { &a, &b, &c, &a, &c, &d })
        {
            out.push_back({ *p, n, { color.x(), color.y(), color.z(), alpha } });
        }
    }

    void addBox(TArray<BarVertex> &out, const Vector3 &lo, const Vector3 &hi, const Vector3 &color, bool unlit)
    {
        const Real x0 = lo.x(), y0 = lo.y(), z0 = lo.z(), x1 = hi.x(), y1 = hi.y(), z1 = hi.z();
        auto n = [unlit](Real x, Real y, Real z) { return unlit ? Vector3::ZERO : Vector3(x, y, z); };
        auto c = [unlit, &color](Real shade) { return unlit ? color * shade : color; };
        addQuad(out, { x0, y0, z0 }, { x1, y0, z0 }, { x1, y1, z0 }, { x0, y1, z0 }, n(0, 0, -1), c(0.85f));
        addQuad(out, { x1, y0, z1 }, { x0, y0, z1 }, { x0, y1, z1 }, { x1, y1, z1 }, n(0, 0, 1), c(0.85f));
        addQuad(out, { x0, y0, z1 }, { x0, y0, z0 }, { x0, y1, z0 }, { x0, y1, z1 }, n(-1, 0, 0), c(0.7f));
        addQuad(out, { x1, y0, z0 }, { x1, y0, z1 }, { x1, y1, z1 }, { x1, y1, z0 }, n(1, 0, 0), c(0.7f));
        addQuad(out, { x0, y1, z0 }, { x1, y1, z0 }, { x1, y1, z1 }, { x0, y1, z1 }, n(0, 1, 0), c(1.0f));
        addQuad(out, { x0, y0, z1 }, { x1, y0, z1 }, { x1, y0, z0 }, { x0, y0, z0 }, n(0, -1, 0), c(0.6f));
    }

    void addBeam(TArray<BarVertex> &out, const Vector3 &p0, const Vector3 &p1, Real thickness, const Vector3 &color)
    {
        Vector3 d = p1 - p0;
        d.normalize();
        const Vector3 ref = (std::abs(d.y()) < 0.9f) ? Vector3::UP : Vector3(1.0f, 0.0f, 0.0f);
        Vector3 s = ref.cross(d);
        s.normalize();
        Vector3 u = d.cross(s);
        u.normalize();
        const Vector3 hs = s * (thickness * 0.5f);
        const Vector3 hu = u * (thickness * 0.5f);
        addQuad(out, p0 - hs - hu, p1 - hs - hu, p1 + hs - hu, p0 + hs - hu, -u, color);
        addQuad(out, p0 + hs + hu, p1 + hs + hu, p1 - hs + hu, p0 - hs + hu, u, color);
        addQuad(out, p0 - hs + hu, p1 - hs + hu, p1 - hs - hu, p0 - hs - hu, -s, color);
        addQuad(out, p0 + hs - hu, p1 + hs - hu, p1 + hs + hu, p0 + hs + hu, s, color);
    }

    void addLathe(TArray<BarVertex> &out, const Vector3 &base,
        std::initializer_list<std::pair<Real, Real>> profile,
        const Vector3 &color, float alpha, uint32_t segments, bool unlit = false)
    {
        const TArray<std::pair<Real, Real>> pts(profile);
        for (size_t k = 0; k + 1 < pts.size(); ++k)
        {
            const Real r0 = pts[k].first, y0 = pts[k].second, r1 = pts[k + 1].first, y1 = pts[k + 1].second;
            Real nr = y1 - y0, ny = r0 - r1;
            const Real len = std::sqrt(nr * nr + ny * ny);
            if (len < 1e-6f)
            {
                continue;
            }
            nr /= len;
            ny /= len;
            for (uint32_t i = 0; i < segments; ++i)
            {
                const Real a0 = Math::TWO_PI * static_cast<Real>(i) / segments;
                const Real a1 = Math::TWO_PI * static_cast<Real>(i + 1) / segments;
                const Real c0 = std::cos(a0), s0 = std::sin(a0), c1 = std::cos(a1), s1 = std::sin(a1);
                const Vector3 p00 = base + Vector3(r0 * c0, y0, r0 * s0);
                const Vector3 p01 = base + Vector3(r0 * c1, y0, r0 * s1);
                const Vector3 p10 = base + Vector3(r1 * c0, y1, r1 * s0);
                const Vector3 p11 = base + Vector3(r1 * c1, y1, r1 * s1);
                const Vector3 n0 = unlit ? Vector3::ZERO : Vector3(nr * c0, ny, nr * s0);
                const Vector3 n1 = unlit ? Vector3::ZERO : Vector3(nr * c1, ny, nr * s1);
                for (const auto &v : { std::make_pair(p00, n0), std::make_pair(p01, n1), std::make_pair(p11, n1),
                    std::make_pair(p00, n0), std::make_pair(p11, n1), std::make_pair(p10, n0) })
                {
                    out.push_back({ v.first, v.second, { color.x(), color.y(), color.z(), alpha } });
                }
            }
        }
    }

    void addBottle(TArray<BarVertex> &out, const Vector3 &base, Real height, Real radius, const Vector3 &color)
    {
        const Real h = height;
        const Real r = radius;
        addLathe(out, base, { { 0.0f, 0.0f }, { r, 0.0f }, { r, h * 0.62f }, { r * 0.8f, h * 0.7f },
            { r * 0.32f, h * 0.78f }, { r * 0.3f, h * 0.97f }, { r * 0.36f, h * 0.98f }, { r * 0.36f, h }, { 0.0f, h } },
            color, 0.45f, 20);
    }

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
        const Real roomX0 = -9.0f, roomX1 = 9.0f, roomZ0 = -7.0f, roomY1 = 3.6f;

        // 房间地板、天花板与四周墙体
        {
            int32_t k = 0;
            for (Real z = roomZ0; z < kBackWallZ - 1e-3f; z += 0.25f, ++k)
            {
                const Real z1 = std::min(z + 0.25f, kBackWallZ);
                const Vector3 c = kDarkWood * (0.8f + 0.4f * hash1(k));
                addQuad(opaque, { roomX0, 0.0f, z }, { roomX0, 0.0f, z1 }, { roomX1, 0.0f, z1 }, { roomX1, 0.0f, z }, Vector3::UP, c);
            }
            addQuad(opaque, { roomX0, roomY1, roomZ0 }, { roomX1, roomY1, roomZ0 }, { roomX1, roomY1, kBackWallZ }, { roomX0, roomY1, kBackWallZ },
                -Vector3::UP, Vector3(0.12f, 0.1f, 0.09f));

            auto wall = [&](const Vector3 &a, const Vector3 &b, const Vector3 &n)
            {
                const Vector3 up1(0.0f, 1.0f, 0.0f);
                const Vector3 up2(0.0f, roomY1, 0.0f);
                addQuad(opaque, a, b, b + up1, a + up1, n, kWood * 0.8f);
                addQuad(opaque, a + up1, b + up1, b + up2, a + up2, n, kPlaster);
            };
            wall({ roomX0, 0.0f, kBackWallZ }, { roomX0, 0.0f, roomZ0 }, Vector3(1.0f, 0.0f, 0.0f));
            wall({ roomX1, 0.0f, roomZ0 }, { roomX1, 0.0f, kBackWallZ }, Vector3(-1.0f, 0.0f, 0.0f));
            wall({ roomX0, 0.0f, roomZ0 }, { roomX1, 0.0f, roomZ0 }, Vector3(0.0f, 0.0f, 1.0f));
        }

        // 后墙与窗洞
        {
            const Vector3 n(0.0f, 0.0f, -1.0f);
            const Real z = kBackWallZ;
            const Real depth = 0.3f;
            auto rect = [&](Real x0, Real y0, Real x1, Real y1, const Vector3 &color)
            {
                addQuad(opaque, { x0, y0, z }, { x1, y0, z }, { x1, y1, z }, { x0, y1, z }, n, color);
            };
            rect(roomX0, 1.0f, kWindowX0, roomY1, kPlaster);
            rect(kWindowX1, 1.0f, roomX1, roomY1, kPlaster);
            rect(kWindowX0, kWindowY1, kWindowX1, roomY1, kPlaster);
            rect(kWindowX0, 1.0f, kWindowX1, kWindowY0, kPlaster);
            rect(roomX0, 0.0f, roomX1, 1.0f, kWood * 0.8f);
            const Vector3 reveal = kPlaster * 0.9f;
            addQuad(opaque, { kWindowX0, kWindowY0, z }, { kWindowX1, kWindowY0, z }, { kWindowX1, kWindowY0, z + depth },
                { kWindowX0, kWindowY0, z + depth }, Vector3::UP, reveal);
            addQuad(opaque, { kWindowX0, kWindowY1, z }, { kWindowX1, kWindowY1, z }, { kWindowX1, kWindowY1, z + depth },
                { kWindowX0, kWindowY1, z + depth }, -Vector3::UP, reveal);
            addQuad(opaque, { kWindowX0, kWindowY0, z }, { kWindowX0, kWindowY1, z }, { kWindowX0, kWindowY1, z + depth },
                { kWindowX0, kWindowY0, z + depth }, Vector3(1.0f, 0.0f, 0.0f), reveal);
            addQuad(opaque, { kWindowX1, kWindowY0, z }, { kWindowX1, kWindowY1, z }, { kWindowX1, kWindowY1, z + depth },
                { kWindowX1, kWindowY0, z + depth }, Vector3(-1.0f, 0.0f, 0.0f), reveal);
        }

        // 窗外阳光庭院（无光照背景）
        {
            const Real zFar = 10.0f;
            addQuad(opaque, { -12.0f, 2.6f, zFar }, { 12.0f, 2.6f, zFar }, { 12.0f, 8.0f, zFar }, { -12.0f, 8.0f, zFar },
                Vector3::ZERO, Vector3(0.45f, 0.68f, 0.95f));
            addQuad(opaque, { -12.0f, -0.5f, zFar }, { 12.0f, -0.5f, zFar }, { 12.0f, 2.6f, zFar }, { -12.0f, 2.6f, zFar },
                Vector3::ZERO, Vector3(0.96f, 0.94f, 0.88f));
            addQuad(opaque, { -12.0f, 0.0f, kBackWallZ }, { 12.0f, 0.0f, kBackWallZ }, { 12.0f, 0.0f, zFar }, { -12.0f, 0.0f, zFar },
                Vector3::ZERO, Vector3(0.72f, 0.7f, 0.64f));
            addBox(opaque, { -12.0f, 0.0f, 8.6f }, { 12.0f, 2.0f, 9.4f }, Vector3(0.22f, 0.6f, 0.2f), true);
            for (Real x : { -4.2f, -1.6f, 1.0f, 3.6f })
            {
                addBox(opaque, { x - 0.3f, 0.0f, 6.8f }, { x + 0.3f, 6.0f, 7.4f }, Vector3(0.62f, 0.6f, 0.57f), true);
            }
        }

        // 彩色玻璃窗（4x2，A-后，双源混合）
        {
            const Vector3 tints[2][4] =
            {
                { { 0.92f, 0.16f, 0.12f }, { 0.95f, 0.62f, 0.12f }, { 0.9f, 0.9f, 0.88f }, { 0.15f, 0.35f, 0.95f } },
                { { 0.15f, 0.35f, 0.95f }, { 0.2f, 0.8f, 0.3f }, { 0.92f, 0.16f, 0.12f }, { 0.62f, 0.2f, 0.88f } },
            };
            const Real z = kBackWallZ + 0.12f;
            const Real w = (kWindowX1 - kWindowX0) / 4.0f;
            const Real h = (kWindowY1 - kWindowY0) / 2.0f;
            for (uint32_t row = 0; row < 2; ++row)
            {
                for (uint32_t col = 0; col < 4; ++col)
                {
                    const Real x0 = kWindowX0 + w * col, x1 = x0 + w;
                    const Real y1 = kWindowY1 - h * row, y0 = y1 - h;
                    addQuad(window, { x0, y0, z }, { x1, y0, z }, { x1, y1, z }, { x0, y1, z }, Vector3(0.0f, 0.0f, -1.0f), tints[row][col]);
                }
            }
            const Vector3 lead(0.06f, 0.06f, 0.07f);
            for (uint32_t col = 0; col <= 4; ++col)
            {
                const Real x = kWindowX0 + w * col;
                addBox(opaque, { x - 0.035f, kWindowY0, z - 0.03f }, { x + 0.035f, kWindowY1, z + 0.03f }, lead, false);
            }
            for (uint32_t row = 0; row <= 2; ++row)
            {
                const Real y = kWindowY0 + h * row;
                addBox(opaque, { kWindowX0, y - 0.035f, z - 0.03f }, { kWindowX1, y + 0.035f, z + 0.03f }, lead, false);
            }
        }

        // 后吧台与两排彩色玻璃酒瓶（走 PPLL OIT）
        {
            addBox(opaque, { -6.0f, 0.0f, 3.9f }, { 6.0f, 1.0f, kBackWallZ }, kDarkWood, false);
            addBox(opaque, { -6.05f, 1.0f, 3.85f }, { 6.05f, 1.04f, kBackWallZ }, kWoodTop * 0.8f, false);
            const Vector3 colors[] =
            {
                { 0.12f, 0.72f, 0.24f }, { 0.92f, 0.52f, 0.08f }, { 0.85f, 0.12f, 0.16f }, { 0.72f, 0.88f, 0.84f }, { 0.18f, 0.55f, 0.95f },
            };
            int32_t k = 0;
            for (Real x = -5.6f; x < 5.7f; x += 0.42f, ++k)
            {
                const Real height = 0.34f + 0.12f * hash1(k * 3 + 1);
                const Real radius = 0.048f + 0.014f * hash1(k * 5 + 2);
                addBottle(bottles, { x, 1.04f, 4.24f + 0.08f * hash1(k * 7) }, height, radius, colors[k % 5]);
            }
            k = 0;
            for (Real x = -5.38f; x < 5.45f; x += 0.62f, ++k)
            {
                const Real height = 0.28f + 0.09f * hash1(k * 11 + 3);
                const Real radius = 0.044f + 0.012f * hash1(k * 13 + 5);
                addBottle(bottles, { x, 1.04f, 3.98f + 0.06f * hash1(k * 17) }, height, radius, colors[(k + 2) % 5]);
            }
        }

        // 主吧台、脚踏杆、吧凳、台面酒瓶与前景 BlendConstant 护栏玻璃（A-前）
        {
            addBox(opaque, { -5.0f, 0.0f, 1.2f }, { 3.5f, 1.08f, 2.0f }, kWood, false);
            addBox(opaque, { -5.1f, 1.08f, 1.05f }, { 3.6f, 1.14f, 2.1f }, kWoodTop, false);
            addBeam(opaque, { -5.0f, 0.22f, 1.05f }, { 3.5f, 0.22f, 1.05f }, 0.05f, kBrass);
            for (Real x : { -4.0f, -2.5f, -1.0f, 0.5f, 2.0f })
            {
                const Vector3 base(x, 0.0f, 0.5f);
                addLathe(opaque, base, { { 0.0f, 0.0f }, { 0.22f, 0.0f }, { 0.22f, 0.03f }, { 0.04f, 0.04f }, { 0.04f, 0.74f }, { 0.0f, 0.74f } },
                    kBrass * 0.8f, 1.0f, 20);
                addLathe(opaque, base, { { 0.0f, 0.74f }, { 0.2f, 0.74f }, { 0.21f, 0.79f }, { 0.18f, 0.83f }, { 0.0f, 0.83f } },
                    Vector3(0.45f, 0.06f, 0.05f), 1.0f, 20);
            }
            addBottle(bottles, { -3.9f, 1.14f, 1.6f }, 0.36f, 0.052f, Vector3(0.12f, 0.72f, 0.24f));
            addBottle(bottles, { -3.72f, 1.14f, 1.78f }, 0.32f, 0.048f, Vector3(0.85f, 0.12f, 0.16f));
            addBottle(bottles, { -1.6f, 1.14f, 1.75f }, 0.32f, 0.055f, Vector3(0.92f, 0.52f, 0.08f));
            addBottle(bottles, { 1.2f, 1.14f, 1.5f }, 0.38f, 0.048f, Vector3(0.85f, 0.12f, 0.16f));
            addBottle(bottles, { 1.38f, 1.14f, 1.68f }, 0.33f, 0.046f, Vector3(0.18f, 0.55f, 0.95f));
            for (Real x : { -2.9f, -0.2f, 2.6f })
            {
                addLathe(opaque, { x, 1.14f, 1.45f }, { { 0.0f, 0.0f }, { 0.04f, 0.0f }, { 0.045f, 0.1f }, { 0.0f, 0.1f } },
                    Vector3(0.55f, 0.58f, 0.56f), 1.0f, 20);
            }

            // 前景黄铜立柱 + BlendConstant 护栏玻璃（位于旋转托盘前方 z=1.08，验证 A-前 在 OIT Resolve 之后绘制）
            const Real fpX0 = -1.52f, fpX1 = -0.28f, fpY0 = 1.14f, fpY1 = 1.56f, fpZ = 1.08f;
            addBeam(opaque, { fpX0, fpY0, fpZ }, { fpX0, fpY1, fpZ }, 0.025f, kBrass);
            addBeam(opaque, { fpX1, fpY0, fpZ }, { fpX1, fpY1, fpZ }, 0.025f, kBrass);
            addBeam(opaque, { fpX0, fpY1, fpZ }, { fpX1, fpY1, fpZ }, 0.022f, kBrass);
            addQuad(frontPane, { fpX0, fpY0, fpZ }, { fpX1, fpY0, fpZ }, { fpX1, fpY1, fpZ }, { fpX0, fpY1, fpZ },
                Vector3(0.0f, 0.0f, -1.0f), Vector3(0.58f, 0.78f, 0.82f));
        }

        // 三盏吊灯
        for (const Vector3 &p : kLampPos)
        {
            addBeam(opaque, p + Vector3(0.0f, 0.3f, 0.0f), Vector3(p.x(), roomY1, p.z()), 0.015f, Vector3(0.05f, 0.05f, 0.05f));
            addLathe(opaque, p + Vector3(0.0f, -0.02f, 0.0f), { { 0.24f, 0.0f }, { 0.12f, 0.2f }, { 0.04f, 0.32f }, { 0.0f, 0.32f } },
                Vector3(0.18f, 0.32f, 0.22f), 1.0f, 20);
            addLathe(opaque, p + Vector3(0.0f, -0.07f, 0.0f), { { 0.0f, 0.0f }, { 0.06f, 0.03f }, { 0.07f, 0.08f }, { 0.04f, 0.13f }, { 0.0f, 0.14f } },
                Vector3(1.0f, 0.86f, 0.6f), 1.0f, 20, true);
        }

        // 右侧展柜（底座、框架、展品与 5 面固定远到近面序的 BlendConstant 展柜玻璃）
        {
            addBox(opaque, { kCaseX0, 0.0f, kCaseZ0 }, { kCaseX1, kCaseGlassY0, kCaseZ1 }, kDarkWood, false);
            addBox(opaque, { kCaseLightPos.x() - 0.2f, roomY1 - 0.05f, kCaseLightPos.z() - 0.2f },
                { kCaseLightPos.x() + 0.2f, roomY1, kCaseLightPos.z() + 0.2f }, Vector3(0.95f, 0.97f, 1.0f), true);

            const Real t = 0.035f;
            const Vector3 corners[4] = { { kCaseX0, 0.0f, kCaseZ0 }, { kCaseX1, 0.0f, kCaseZ0 }, { kCaseX1, 0.0f, kCaseZ1 }, { kCaseX0, 0.0f, kCaseZ1 } };
            for (uint32_t i = 0; i < 4; ++i)
            {
                const Vector3 &a = corners[i];
                const Vector3 &b = corners[(i + 1) % 4];
                addBeam(opaque, a + Vector3(0.0f, kCaseGlassY0, 0.0f), a + Vector3(0.0f, kCaseGlassY1, 0.0f), t, kBrass);
                addBeam(opaque, a + Vector3(0.0f, kCaseGlassY0, 0.0f), b + Vector3(0.0f, kCaseGlassY0, 0.0f), t, kBrass);
                addBeam(opaque, a + Vector3(0.0f, kCaseGlassY1, 0.0f), b + Vector3(0.0f, kCaseGlassY1, 0.0f), t, kBrass);
            }

            addLathe(opaque, { 6.0f, kCaseGlassY0, -0.1f }, { { 0.0f, 0.0f }, { 0.14f, 0.0f }, { 0.14f, 0.06f }, { 0.04f, 0.1f },
                { 0.035f, 0.32f }, { 0.08f, 0.36f }, { 0.16f, 0.5f }, { 0.17f, 0.62f }, { 0.0f, 0.62f } },
                Vector3(0.85f, 0.62f, 0.18f), 1.0f, 20);
            addLathe(opaque, { 6.6f, kCaseGlassY0, 0.2f }, { { 0.0f, 0.0f }, { 0.12f, 0.0f }, { 0.14f, 0.12f }, { 0.1f, 0.26f },
                { 0.035f, 0.32f }, { 0.035f, 0.42f }, { 0.06f, 0.44f }, { 0.0f, 0.5f } },
                Vector3(0.5f, 0.04f, 0.06f), 1.0f, 20);
            addBottle(bottles, { 6.7f, kCaseGlassY0, -0.35f }, 0.42f, 0.06f, Vector3(0.92f, 0.52f, 0.08f));

            // 保留远面在前的 5 面顺序（相机始终从 -x / -z 侧观察展柜）
            const Vector3 tint(0.55f, 0.68f, 0.66f);
            const Real y0 = kCaseGlassY0, y1 = kCaseGlassY1;
            addQuad(caseGlass, { kCaseX0, y0, kCaseZ1 }, { kCaseX1, y0, kCaseZ1 }, { kCaseX1, y1, kCaseZ1 }, { kCaseX0, y1, kCaseZ1 },
                Vector3(0.0f, 0.0f, 1.0f), tint);
            addQuad(caseGlass, { kCaseX1, y0, kCaseZ0 }, { kCaseX1, y0, kCaseZ1 }, { kCaseX1, y1, kCaseZ1 }, { kCaseX1, y1, kCaseZ0 },
                Vector3(1.0f, 0.0f, 0.0f), tint);
            addQuad(caseGlass, { kCaseX0, y1, kCaseZ0 }, { kCaseX1, y1, kCaseZ0 }, { kCaseX1, y1, kCaseZ1 }, { kCaseX0, y1, kCaseZ1 },
                Vector3::UP, tint);
            addQuad(caseGlass, { kCaseX0, y0, kCaseZ0 }, { kCaseX0, y0, kCaseZ1 }, { kCaseX0, y1, kCaseZ1 }, { kCaseX0, y1, kCaseZ0 },
                Vector3(-1.0f, 0.0f, 0.0f), tint);
            addQuad(caseGlass, { kCaseX0, y0, kCaseZ0 }, { kCaseX1, y0, kCaseZ0 }, { kCaseX1, y1, kCaseZ0 }, { kCaseX0, y1, kCaseZ0 },
                Vector3(0.0f, 0.0f, -1.0f), tint);
        }
    }

    void buildTrayVertices(TArray<BarVertex> &tray, TArray<BarVertex> &glass)
    {
        const Real floor = 0.012f;
        addLathe(tray, Vector3::ZERO, { { 0.0f, 0.0f }, { kTrayRadius - 0.01f, 0.0f }, { kTrayRadius, 0.03f },
            { kTrayRadius - 0.02f, 0.03f }, { kTrayRadius - 0.03f, floor }, { 0.0f, floor } },
            Vector3(0.62f, 0.62f, 0.64f), 1.0f, 28);

        const Vector3 shell(0.85f, 0.93f, 0.95f);
        const float shellAlpha = 0.16f;
        auto wineGlass = [&](const Vector3 &p, const Vector3 &wine)
        {
            addLathe(glass, p, { { 0.0f, 0.0f }, { 0.04f, 0.0f }, { 0.04f, 0.006f }, { 0.008f, 0.014f }, { 0.006f, 0.09f },
                { 0.022f, 0.1f }, { 0.043f, 0.13f }, { 0.046f, 0.17f }, { 0.041f, 0.21f } }, shell, shellAlpha, 28);
            addLathe(glass, p, { { 0.0f, 0.103f }, { 0.02f, 0.104f }, { 0.039f, 0.13f }, { 0.042f, 0.155f }, { 0.0f, 0.155f } },
                wine, 0.72f, 28);
        };
        auto tumbler = [&](const Vector3 &p, const Vector3 &drink, Real level, float alpha)
        {
            addLathe(glass, p, { { 0.0f, 0.0f }, { 0.042f, 0.0f }, { 0.047f, 0.11f } }, shell, shellAlpha, 28);
            addLathe(glass, p, { { 0.0f, 0.006f }, { 0.04f, 0.006f }, { 0.04f + 0.005f * level / 0.11f, level }, { 0.0f, level } },
                drink, alpha, 28);
        };
        auto highball = [&](const Vector3 &p, const Vector3 &drink, float alpha)
        {
            addLathe(glass, p, { { 0.0f, 0.0f }, { 0.032f, 0.0f }, { 0.035f, 0.18f } }, shell, shellAlpha, 28);
            addLathe(glass, p, { { 0.0f, 0.008f }, { 0.03f, 0.008f }, { 0.033f, 0.13f }, { 0.0f, 0.13f } }, drink, alpha, 28);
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

        addLathe(glass, Vector3(0.0f, floor, 0.0f), { { 0.0f, 0.0f }, { 0.07f, 0.0f }, { 0.075f, 0.16f }, { 0.05f, 0.22f },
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
            lxform->setPosition(kLampPos[i]);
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
        cxform->setPosition(kCaseLightPos);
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
    const bool dualSource = caps.supportsDualSourceBlend;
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
