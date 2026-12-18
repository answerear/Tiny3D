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

#ifndef __SAMPLE_BAR_SCENE_GEOMETRY_H__
#define __SAMPLE_BAR_SCENE_GEOMETRY_H__


#include <Tiny3D.h>


namespace Tiny3D
{
    /**
     * \brief 酒吧演示场景公共几何与巡游工具（Header-Only，供 OITApp 与 ClearColorMRTApp 共用）
     */
    namespace SampleBarScene
    {
        struct BarVertexRGB
        {
            Vector3 position;
            Vector3 normal;
            Vector3 color;
        };

        struct BarVertexRGBA
        {
            Vector3 position;
            Vector3 normal;
            float   color[4];
        };

        struct BottleBounds
        {
            Vector3 minPt;
            Vector3 maxPt;
        };

        struct TourWaypoint
        {
            Vector3 eye;
            Vector3 lookAt;
        };

        // 公共空间与材质色板常量
        static const Vector3 kLampPos[3] =
        {
            { -3.4f, 2.55f, 1.6f },
            { -0.75f, 2.55f, 1.6f },
            { 1.9f, 2.55f, 1.6f }
        };
        static const Vector3 kCaseLightPos(6.3f, 3.0f, -0.3f);

        static const Real kBackWallZ = 4.5f;
        static const Real kWindowX0 = -3.2f;
        static const Real kWindowX1 = 3.2f;
        static const Real kWindowY0 = 1.3f;
        static const Real kWindowY1 = 3.3f;

        static const Real kCaseX0 = 5.6f;
        static const Real kCaseX1 = 7.0f;
        static const Real kCaseZ0 = -0.65f;
        static const Real kCaseZ1 = 0.65f;
        static const Real kCaseGlassY0 = 0.85f;
        static const Real kCaseGlassY1 = 2.25f;
        static const Vector3 kCaseCenter(6.3f, 1.55f, 0.0f);
        static const Real kCaseGlassAlpha = 0.5f;
        static const Real kCaseFadeNear = 1.7f;
        static const Real kCaseFadeFar = 3.0f;

        static const Vector3 kWood(0.32f, 0.17f, 0.08f);
        static const Vector3 kWoodTop(0.42f, 0.23f, 0.11f);
        static const Vector3 kDarkWood(0.2f, 0.11f, 0.06f);
        static const Vector3 kBrass(0.7f, 0.55f, 0.22f);
        static const Vector3 kPlaster(0.4f, 0.2f, 0.16f);

        inline Real saturate(Real v)
        {
            return std::min(std::max(v, 0.0f), 1.0f);
        }

        inline Real smoothstep(Real e0, Real e1, Real x)
        {
            const Real t = saturate((x - e0) / (e1 - e0));
            return t * t * (3.0f - 2.0f * t);
        }

        inline Real hash1(int32_t x)
        {
            uint32_t h = static_cast<uint32_t>(x) * 374761393u + 668265263u;
            h = (h ^ (h >> 13)) * 1274126177u;
            return static_cast<Real>((h ^ (h >> 16)) & 0xFFFFu) / 65535.0f;
        }

        inline Vector3 catmullRom(const Vector3 &p0, const Vector3 &p1, const Vector3 &p2, const Vector3 &p3, Real t)
        {
            const Real t2 = t * t;
            const Real t3 = t2 * t;
            return (p1 * 2.0f + (p2 - p0) * t + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2
                + (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) * 0.5f;
        }

        inline void evaluateTour(const TourWaypoint *path, uint32_t count, Real segmentTime, Real elapsed,
            Vector3 &outEye, Vector3 &outLookAt)
        {
            if (path == nullptr || count == 0 || segmentTime <= 0.0f)
            {
                return;
            }
            const Real u = std::fmod(elapsed / segmentTime, static_cast<Real>(count));
            const uint32_t i = static_cast<uint32_t>(u);
            const Real f = u - static_cast<Real>(i);
            const TourWaypoint &w0 = path[(i + count - 1) % count];
            const TourWaypoint &w1 = path[i % count];
            const TourWaypoint &w2 = path[(i + 1) % count];
            const TourWaypoint &w3 = path[(i + 2) % count];
            outEye = catmullRom(w0.eye, w1.eye, w2.eye, w3.eye, f);
            outLookAt = catmullRom(w0.lookAt, w1.lookAt, w2.lookAt, w3.lookAt, f);
        }

        inline Real computeCaseGlassOpacity(const Vector3 &eye)
        {
            const Real dist = (eye - kCaseCenter).length();
            return kCaseGlassAlpha * smoothstep(kCaseFadeNear, kCaseFadeFar, dist);
        }

        namespace detail
        {
            template <typename VertexT>
            struct VertexBuilder;

            template <>
            struct VertexBuilder<BarVertexRGB>
            {
                static BarVertexRGB make(const Vector3 &pos, const Vector3 &normal, const Vector3 &color, float /*alpha*/)
                {
                    return BarVertexRGB { pos, normal, color };
                }
            };

            template <>
            struct VertexBuilder<BarVertexRGBA>
            {
                static BarVertexRGBA make(const Vector3 &pos, const Vector3 &normal, const Vector3 &color, float alpha)
                {
                    return BarVertexRGBA { pos, normal, { color.x(), color.y(), color.z(), alpha } };
                }
            };
        }

        template <typename VertexT>
        inline void addQuad(TArray<VertexT> &out, const Vector3 &a, const Vector3 &b, const Vector3 &c, const Vector3 &d,
            const Vector3 &n, const Vector3 &color, float alpha = 1.0f)
        {
            for (const Vector3 *p : { &a, &b, &c, &a, &c, &d })
            {
                out.push_back(detail::VertexBuilder<VertexT>::make(*p, n, color, alpha));
            }
        }

        template <typename VertexT>
        inline void addBox(TArray<VertexT> &out, const Vector3 &lo, const Vector3 &hi, const Vector3 &color, bool unlit)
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

        template <typename VertexT>
        inline void addBeam(TArray<VertexT> &out, const Vector3 &p0, const Vector3 &p1, Real thickness, const Vector3 &color)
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

        template <typename VertexT>
        inline void addLathe(TArray<VertexT> &out, const Vector3 &base,
            std::initializer_list<std::pair<Real, Real>> profile,
            const Vector3 &color, float alpha = 1.0f, uint32_t segments = 20, bool unlit = false)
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
                    out.push_back(detail::VertexBuilder<VertexT>::make(p00, n0, color, alpha));
                    out.push_back(detail::VertexBuilder<VertexT>::make(p01, n1, color, alpha));
                    out.push_back(detail::VertexBuilder<VertexT>::make(p11, n1, color, alpha));
                    out.push_back(detail::VertexBuilder<VertexT>::make(p00, n0, color, alpha));
                    out.push_back(detail::VertexBuilder<VertexT>::make(p11, n1, color, alpha));
                    out.push_back(detail::VertexBuilder<VertexT>::make(p10, n0, color, alpha));
                }
            }
        }

        template <typename VertexT>
        inline void addBottle(TArray<VertexT> &out, const Vector3 &base, Real height, Real radius,
            const Vector3 &color, float alpha = 0.45f, TArray<BottleBounds> *outBounds = nullptr)
        {
            const Real h = height;
            const Real r = radius;
            addLathe(out, base, { { 0.0f, 0.0f }, { r, 0.0f }, { r, h * 0.62f }, { r * 0.8f, h * 0.7f },
                { r * 0.32f, h * 0.78f }, { r * 0.3f, h * 0.97f }, { r * 0.36f, h * 0.98f }, { r * 0.36f, h }, { 0.0f, h } },
                color, alpha, 20, false);
            if (outBounds != nullptr)
            {
                outBounds->push_back({
                    Vector3(base.x() - r, base.y(), base.z() - r),
                    Vector3(base.x() + r, base.y() + h, base.z() + r)
                });
            }
        }

        /**
         * \brief 构建酒吧静态公共几何：房间/墙体/庭院/吊灯/吧台/展柜底座（opaque）、
         *        51 只彩色玻璃酒瓶（bottles）、4x2 彩色玻璃窗（window）、5 面固定远到近顺序展柜玻璃（caseGlass）。
         */
        template <typename VertexT>
        inline void buildBarScene(TArray<VertexT> &opaque, TArray<VertexT> &bottles,
            TArray<VertexT> &window, TArray<VertexT> &caseGlass,
            TArray<BottleBounds> *outBottleBounds = nullptr, float bottleAlpha = 0.45f)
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

            // 彩色玻璃窗（4x2，双源混合）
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

            // 后吧台与两排彩色玻璃酒瓶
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
                    addBottle(bottles, { x, 1.04f, 4.24f + 0.08f * hash1(k * 7) }, height, radius, colors[k % 5], bottleAlpha, outBottleBounds);
                }
                k = 0;
                for (Real x = -5.38f; x < 5.45f; x += 0.62f, ++k)
                {
                    const Real height = 0.28f + 0.09f * hash1(k * 11 + 3);
                    const Real radius = 0.044f + 0.012f * hash1(k * 13 + 5);
                    addBottle(bottles, { x, 1.04f, 3.98f + 0.06f * hash1(k * 17) }, height, radius, colors[(k + 2) % 5], bottleAlpha, outBottleBounds);
                }
            }

            // 主吧台、脚踏杆、吧凳与台面酒瓶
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
                addBottle(bottles, { -3.9f, 1.14f, 1.6f }, 0.36f, 0.052f, Vector3(0.12f, 0.72f, 0.24f), bottleAlpha, outBottleBounds);
                addBottle(bottles, { -3.72f, 1.14f, 1.78f }, 0.32f, 0.048f, Vector3(0.85f, 0.12f, 0.16f), bottleAlpha, outBottleBounds);
                addBottle(bottles, { -1.6f, 1.14f, 1.75f }, 0.32f, 0.055f, Vector3(0.92f, 0.52f, 0.08f), bottleAlpha, outBottleBounds);
                addBottle(bottles, { 1.2f, 1.14f, 1.5f }, 0.38f, 0.048f, Vector3(0.85f, 0.12f, 0.16f), bottleAlpha, outBottleBounds);
                addBottle(bottles, { 1.38f, 1.14f, 1.68f }, 0.33f, 0.046f, Vector3(0.18f, 0.55f, 0.95f), bottleAlpha, outBottleBounds);
                for (Real x : { -2.9f, -0.2f, 2.6f })
                {
                    addLathe(opaque, { x, 1.14f, 1.45f }, { { 0.0f, 0.0f }, { 0.04f, 0.0f }, { 0.045f, 0.1f }, { 0.0f, 0.1f } },
                        Vector3(0.55f, 0.58f, 0.56f), 1.0f, 20);
                }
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

            // 右侧展柜（底座、框架、展品、展柜酒瓶与 5 面固定远到近面序的展柜玻璃）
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
                addBottle(bottles, { 6.7f, kCaseGlassY0, -0.35f }, 0.42f, 0.06f, Vector3(0.92f, 0.52f, 0.08f), bottleAlpha, outBottleBounds);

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
    }
}


#endif  /*__SAMPLE_BAR_SCENE_GEOMETRY_H__*/
