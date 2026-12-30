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


#include "SoftParticleBehaviour.h"

#include <algorithm>
#include <cmath>
#include <utility>

#define LOG_TAG_APP     "APP"


namespace Tiny3D
{
    const ColorRGBA SoftParticleBehaviour::kSkyColor(0.03f, 0.04f, 0.08f, 1.0f);
    const Vector3 SoftParticleBehaviour::kFireLightPos(0.0f, 0.7f, 0.0f);
    const Vector3 SoftParticleBehaviour::kMoonDir = []()
    {
        Vector3 dir(-0.35f, 0.8f, -0.5f);
        dir.normalize();
        return dir;
    }();
    const Vector3 SoftParticleBehaviour::kMoonColor(0.18f, 0.22f, 0.36f);
    const Vector3 SoftParticleBehaviour::kAmbientColor(0.06f, 0.065f, 0.09f);

    namespace
    {
        Real saturate(Real v)
        {
            return std::min(std::max(v, 0.0f), 1.0f);
        }

        Vector3 lerp(const Vector3 &a, const Vector3 &b, Real t)
        {
            return a + (b - a) * t;
        }

        Real hash2(int32_t x, int32_t y)
        {
            uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u;
            h = (h ^ (h >> 13)) * 1274126177u;
            return static_cast<Real>((h ^ (h >> 16)) & 0xFFFFu) / 65535.0f;
        }

        const Vector3 kFirePos(0.0f, 0.0f, 0.0f);
        const Vector3 kFireBaseColor(1.0f, 0.5f, 0.18f);
        const Real kFireIntensity = 3.2f;

        const Vector3 kTentCenter(2.8f, 0.0f, 1.1f);
        const Real kTentYaw = 0.375f + Math::PI * 0.5f;

        const Real kSmokeSoftRange = 0.9f;
        const Real kFireSoftRange = 0.3f;
        const Real kNearFadeDistance = 0.4f;
    }

    //--------------------------------------------------------------------------

    SoftParticleBehaviour::SoftParticleBehaviour(const UUID &uuid)
        : Behaviour(uuid)
    {
    }

    //--------------------------------------------------------------------------

    void SoftParticleBehaviour::setCameras(CameraPtr opaqueCamera, CameraPtr particleCamera)
    {
        mOpaqueCamera = opaqueCamera;
        mParticleCamera = particleCamera;
    }

    //--------------------------------------------------------------------------

    void SoftParticleBehaviour::setCampMaterial(MaterialPtr campMaterial)
    {
        mCampMaterial = campMaterial;
    }

    //--------------------------------------------------------------------------

    void SoftParticleBehaviour::setSmokeObjects(MeshPtr smokeMesh, SubMesh *smokeSubMesh, MaterialPtr smokeMaterial)
    {
        mSmokeMesh = smokeMesh;
        mSmokeSubMesh = smokeSubMesh;
        mSmokeMaterial = smokeMaterial;
    }

    //--------------------------------------------------------------------------

    void SoftParticleBehaviour::setFireObjects(MeshPtr fireMesh, SubMesh *fireSubMesh, MaterialPtr fireMaterial)
    {
        mFireMesh = fireMesh;
        mFireSubMesh = fireSubMesh;
        mFireMaterial = fireMaterial;
    }

    //--------------------------------------------------------------------------

    void SoftParticleBehaviour::setSoftParticlesSupported(bool supported)
    {
        mSoftParticlesSupported = supported;
        if (!mSoftParticlesSupported)
        {
            mSoftParticlesEnabled = false;
        }
    }

    //--------------------------------------------------------------------------

    void SoftParticleBehaviour::setSoftParticlesEnabled(bool enabled)
    {
        mSoftParticlesEnabled = mSoftParticlesSupported && enabled;
    }

    //--------------------------------------------------------------------------

    void SoftParticleBehaviour::onAwake()
    {
        // 启动前预热 300 步，使首帧即呈现完整升腾的篝火烟柱
        mSmoke.resize(kSmokeCount);
        mFire.resize(kFireCount);
        mSmokeVertices.reserve(kSmokeVertexCount);
        mFireVertices.reserve(kFireVertexCount);

        for (Particle &p : mSmoke)
        {
            respawnSmoke(p);
            p.age = -p.life * random();
        }
        for (Particle &p : mFire)
        {
            respawnFire(p);
            p.age = -p.life * random();
        }
        for (uint32_t step = 0; step < 300; ++step)
        {
            simulate(1.0f / 30.0f);
        }
    }

    //--------------------------------------------------------------------------

    void SoftParticleBehaviour::onUpdate()
    {
        // 支持便捷运行时快捷键切换：Z 切换 Standard-Z/Reversed-Z，S 切换软/硬粒子，P 暂停/恢复
        if (Input::getInstancePtr() != nullptr)
        {
            if (T3D_INPUT.getKeyDown(APP_SCANCODE_P))
            {
                mPaused = !mPaused;
                T3D_LOG_INFO(LOG_TAG_APP, "SoftParticle : simulation %s.", mPaused ? "paused" : "resumed");
            }
            if (T3D_INPUT.getKeyDown(APP_SCANCODE_Z) && mOpaqueCamera != nullptr && mParticleCamera != nullptr)
            {
                const bool nextReversedZ = !mOpaqueCamera->getUseReversedZ();
                mOpaqueCamera->setUseReversedZ(nextReversedZ);
                mParticleCamera->setUseReversedZ(nextReversedZ);
                T3D_LOG_INFO(LOG_TAG_APP, "SoftParticle : depth mode switched to %s (active=%d).",
                    nextReversedZ ? "Reversed-Z" : "Standard-Z",
                    mOpaqueCamera->isReversedZActive() ? 1 : 0);
            }
            if (T3D_INPUT.getKeyDown(APP_SCANCODE_S))
            {
                if (mSoftParticlesSupported)
                {
                    mSoftParticlesEnabled = !mSoftParticlesEnabled;
                    T3D_LOG_INFO(LOG_TAG_APP, "SoftParticle : particle edges switched to %s.",
                        mSoftParticlesEnabled ? "soft (read-only depth fade)" : "hard (depth fade off)");
                }
                else
                {
                    T3D_LOG_WARNING(LOG_TAG_APP, "SoftParticle : read-only depth stencil unavailable, cannot enable soft particles.");
                }
            }
        }

        if (!mPaused)
        {
            // Time::deltaTime() 单位为毫秒；钳位上限避免帧卡顿把粒子吹飞
            const Real dt = std::min(static_cast<Real>(Time::deltaTime()) / 1000.0f, 0.1f);
            mElapsed += dt;
            const Real t = mElapsed;

            // 风向在帐篷与两侧松树之间缓慢摆动
            const Real windAngle = 0.45f + 1.2f * std::sin(t * 0.08f) + 0.25f * std::sin(t * 0.21f + 1.0f);
            const Real windSpeed = 0.8f + 0.25f * std::sin(t * 0.15f);
            mWind = Vector3(std::cos(windAngle), 0.0f, std::sin(windAngle)) * windSpeed;

            mFlicker = 1.0f + 0.12f * std::sin(t * 11.0f) + 0.08f * std::sin(t * 23.0f + 1.7f) + 0.05f * std::sin(t * 37.0f + 0.3f);

            simulate(dt);
        }

        syncFrameState();
    }

    //--------------------------------------------------------------------------

    void SoftParticleBehaviour::onDestroy()
    {
        mOpaqueCamera = nullptr;
        mParticleCamera = nullptr;
        mCampMaterial = nullptr;
        mSmokeMesh = nullptr;
        mSmokeSubMesh = nullptr;
        mSmokeMaterial = nullptr;
        mFireMesh = nullptr;
        mFireSubMesh = nullptr;
        mFireMaterial = nullptr;
    }

    //--------------------------------------------------------------------------

    void SoftParticleBehaviour::syncFrameState()
    {
        updateCameraOrbit();
        uploadDynamicParticles();
        updateMaterialParams();
    }

    //--------------------------------------------------------------------------

    void SoftParticleBehaviour::updateCameraOrbit()
    {
        const Real t = mElapsed;
        // 环绕营地轨道巡游；约 t = 6s 及此后每圈帐篷都会位于相机与篝火之间，检验只读深度遮挡
        const Real angle = -0.6f + t * 0.17f;
        const Real radius = 8.5f + 1.2f * std::sin(t * 0.29f);
        const Real height = 2.0f + 0.6f * std::sin(t * 0.21f + 0.8f);
        mEye = Vector3(radius * std::cos(angle), height, radius * std::sin(angle));
        mTarget = Vector3(0.6f + 0.5f * std::sin(t * 0.13f), 1.3f + 0.3f * std::sin(t * 0.19f), 0.5f + 0.5f * std::cos(t * 0.11f));

        if (mOpaqueCamera != nullptr)
        {
            mOpaqueCamera->lookAt(mEye, mTarget, Vector3::UP);
        }
        if (mParticleCamera != nullptr)
        {
            mParticleCamera->lookAt(mEye, mTarget, Vector3::UP);
        }
    }

    //--------------------------------------------------------------------------

    void SoftParticleBehaviour::buildCamp(TArray<SceneVertex> &vertices)
    {
        // Normals face away from 'inside', which is enough for the convex pieces built here
        auto addTri = [&vertices](const Vector3 &a, const Vector3 &b, const Vector3 &c, const Vector3 &color, const Vector3 &inside)
        {
            Vector3 n = (b - a).cross(c - a);
            n.normalize();
            if (n.dot((a + b + c) / 3.0f - inside) < 0.0f)
            {
                n = -n;
            }
            vertices.push_back({ a, n, color });
            vertices.push_back({ b, n, color });
            vertices.push_back({ c, n, color });
        };
        auto addQuad = [&addTri](const Vector3 &a, const Vector3 &b, const Vector3 &c, const Vector3 &d, const Vector3 &color, const Vector3 &inside)
        {
            addTri(a, b, c, color, inside);
            addTri(a, c, d, color, inside);
        };
        // Square beam from p0 to p1, for logs and stones
        auto addBeam = [&addQuad](const Vector3 &p0, const Vector3 &p1, Real thickness, const Vector3 &color)
        {
            Vector3 d = p1 - p0;
            d.normalize();
            const Vector3 ref = (std::abs(d.y()) < 0.9f) ? Vector3::UP : Vector3(1.0f, 0.0f, 0.0f);
            Vector3 s = ref.cross(d);
            s.normalize();
            Vector3 u = d.cross(s);
            u.normalize();
            s = s * (thickness * 0.5f);
            u = u * (thickness * 0.5f);
            const Vector3 c[8] =
            {
                p0 - s - u, p0 + s - u, p0 + s + u, p0 - s + u,
                p1 - s - u, p1 + s - u, p1 + s + u, p1 - s + u,
            };
            const Vector3 mid = (p0 + p1) * 0.5f;
            addQuad(c[0], c[1], c[2], c[3], color, mid);
            addQuad(c[4], c[5], c[6], c[7], color, mid);
            addQuad(c[0], c[1], c[5], c[4], color, mid);
            addQuad(c[1], c[2], c[6], c[5], color, mid);
            addQuad(c[2], c[3], c[7], c[6], color, mid);
            addQuad(c[3], c[0], c[4], c[7], color, mid);
        };
        auto addTree = [&addQuad, &addTri](const Vector3 &base, Real trunkRadius, Real scale)
        {
            const uint32_t segments = 10;
            const Vector3 bark(0.24f, 0.16f, 0.1f);
            const Vector3 needles(0.07f, 0.15f, 0.08f);
            const Real trunkHeight = 3.6f * scale;
            auto ring = [&base](Real radius, Real y, uint32_t i) -> Vector3
            {
                const Real a = Math::TWO_PI * static_cast<Real>(i) / 10.0f;
                return base + Vector3(radius * std::cos(a), y, radius * std::sin(a));
            };
            for (uint32_t i = 0; i < segments; ++i)
            {
                const Vector3 axis = base + Vector3(0.0f, trunkHeight * 0.5f, 0.0f);
                addQuad(ring(trunkRadius, 0.0f, i), ring(trunkRadius, 0.0f, i + 1),
                    ring(trunkRadius * 0.7f, trunkHeight, i + 1), ring(trunkRadius * 0.7f, trunkHeight, i), bark, axis);
            }
            const Real cones[2][3] = { { 2.8f, 1.5f, 5.4f }, { 4.1f, 1.1f, 6.4f } };
            for (const auto &cone : cones)
            {
                const Real y0 = cone[0] * scale;
                const Real r = cone[1] * scale;
                const Vector3 tip = base + Vector3(0.0f, cone[2] * scale, 0.0f);
                const Vector3 inside = base + Vector3(0.0f, y0 + (cone[2] * scale - y0) * 0.25f, 0.0f);
                const Vector3 center = base + Vector3(0.0f, y0, 0.0f);
                for (uint32_t i = 0; i < segments; ++i)
                {
                    addTri(ring(r, y0, i), ring(r, y0, i + 1), tip, needles, inside);
                    addTri(ring(r, y0, i), ring(r, y0, i + 1), center, needles * 0.7f, center + Vector3::UP);
                }
            }
        };

        // Ground: grass and dirt patches, ash around the fire pit
        const int32_t half = 30;
        auto groundColor = [](int32_t x, int32_t z) -> Vector3
        {
            const Vector3 grass(0.16f, 0.2f, 0.1f);
            const Vector3 dirt(0.24f, 0.19f, 0.13f);
            const Vector3 ash(0.12f, 0.11f, 0.1f);
            Vector3 c = lerp(grass, dirt, hash2(x, z) * 0.6f + hash2(x / 3, z / 3) * 0.4f);
            const Real r = std::sqrt(static_cast<Real>(x * x + z * z)) * 0.5f;
            return lerp(ash, c, saturate(r - 0.6f));
        };
        for (int32_t z = -half * 2; z < half * 2; ++z)
        {
            for (int32_t x = -half * 2; x < half * 2; ++x)
            {
                const Vector3 p00(x * 0.5f, 0.0f, z * 0.5f);
                const Vector3 p10((x + 1) * 0.5f, 0.0f, z * 0.5f);
                const Vector3 p11((x + 1) * 0.5f, 0.0f, (z + 1) * 0.5f);
                const Vector3 p01(x * 0.5f, 0.0f, (z + 1) * 0.5f);
                const Vector3 c00 = groundColor(x, z), c10 = groundColor(x + 1, z);
                const Vector3 c11 = groundColor(x + 1, z + 1), c01 = groundColor(x, z + 1);
                for (const auto &v : { std::make_pair(p00, c00), std::make_pair(p10, c10), std::make_pair(p11, c11),
                    std::make_pair(p00, c00), std::make_pair(p11, c11), std::make_pair(p01, c01) })
                {
                    vertices.push_back({ v.first, Vector3::UP, v.second });
                }
            }
        }

        // Tent: a triangular prism with its ridge across the line to the fire
        {
            const Real w = 1.05f;
            const Real h = 1.7f;
            const Real l = 1.3f;
            const Real cs = std::cos(kTentYaw);
            const Real sn = std::sin(kTentYaw);
            auto local = [&](Real x, Real y, Real z) -> Vector3
            {
                return kTentCenter + Vector3(x * cs - z * sn, y, x * sn + z * cs);
            };
            const Vector3 a0 = local(-w, 0.0f, -l), b0 = local(w, 0.0f, -l), c0 = local(0.0f, h, -l);
            const Vector3 a1 = local(-w, 0.0f, l), b1 = local(w, 0.0f, l), c1 = local(0.0f, h, l);
            const Vector3 inside = kTentCenter + Vector3(0.0f, h / 3.0f, 0.0f);
            const Vector3 canvas(0.5f, 0.4f, 0.24f);
            addQuad(a0, c0, c1, a1, canvas, inside);
            addQuad(b0, c0, c1, b1, canvas, inside);
            addTri(a0, b0, c0, canvas * 0.9f, inside);
            addTri(a1, b1, c1, canvas * 0.9f, inside);
            // Ridge pole sticking out at both ends
            addBeam(local(0.0f, h, -l - 0.15f), local(0.0f, h, l + 0.15f), 0.06f, Vector3(0.3f, 0.22f, 0.14f));
        }

        // Pines close enough for the smoke to drift through their trunks, and a far ring
        const Real nearTrees[][3] = { { 1.3f, 3.4f, 1.0f }, { -0.3f, 4.0f, 1.1f }, { 2.5f, 4.6f, 0.9f },
            { 3.7f, 5.0f, 1.2f }, { 5.0f, 4.4f, 1.0f } };
        for (const auto &tree : nearTrees)
        {
            addTree(Vector3(tree[1] * std::cos(tree[0]), 0.0f, tree[1] * std::sin(tree[0])), 0.22f * tree[2], tree[2]);
        }
        for (uint32_t i = 0; i < 14; ++i)
        {
            const Real a = Math::TWO_PI * (static_cast<Real>(i) + 0.3f * hash2(i, 7)) / 14.0f;
            const Real r = 11.0f + 4.0f * hash2(i, 3);
            const Real s = 1.0f + 0.5f * hash2(i, 11);
            addTree(Vector3(r * std::cos(a), 0.0f, r * std::sin(a)), 0.25f * s, s);
        }

        // Fire pit: stone ring, a teepee of logs and glowing embers
        for (uint32_t i = 0; i < 10; ++i)
        {
            const Real a = Math::TWO_PI * static_cast<Real>(i) / 10.0f;
            const Vector3 dir(std::cos(a), 0.0f, std::sin(a));
            const Vector3 p = kFirePos + dir * 0.8f;
            const Vector3 side(-dir.z(), 0.0f, dir.x());
            addBeam(p - side * 0.12f + Vector3(0.0f, 0.07f, 0.0f), p + side * 0.12f + Vector3(0.0f, 0.07f, 0.0f),
                0.16f + 0.04f * hash2(i, 5), Vector3(0.34f, 0.33f, 0.31f));
        }
        for (uint32_t i = 0; i < 5; ++i)
        {
            const Real a = Math::TWO_PI * static_cast<Real>(i) / 5.0f + 0.3f;
            const Vector3 foot = kFirePos + Vector3(0.45f * std::cos(a), 0.05f, 0.45f * std::sin(a));
            addBeam(foot, kFirePos + Vector3(0.0f, 0.75f, 0.0f), 0.09f, Vector3(0.3f, 0.2f, 0.12f));
        }
        {
            const Vector3 ember(0.85f, 0.28f, 0.05f);
            const Vector3 center = kFirePos + Vector3(0.0f, 0.02f, 0.0f);
            for (uint32_t i = 0; i < 12; ++i)
            {
                const Real a0 = Math::TWO_PI * static_cast<Real>(i) / 12.0f;
                const Real a1 = Math::TWO_PI * static_cast<Real>(i + 1) / 12.0f;
                vertices.push_back({ center, Vector3::ZERO, ember * 1.3f });
                vertices.push_back({ center + Vector3(0.42f * std::cos(a0), 0.0f, 0.42f * std::sin(a0)), Vector3::ZERO, ember * 0.5f });
                vertices.push_back({ center + Vector3(0.42f * std::cos(a1), 0.0f, 0.42f * std::sin(a1)), Vector3::ZERO, ember * 0.5f });
            }
        }

        // Log seats near the fire
        addBeam(Vector3(-1.9f, 0.18f, -0.9f), Vector3(-1.2f, 0.18f, -2.0f), 0.34f, Vector3(0.28f, 0.19f, 0.12f));
        addBeam(Vector3(-1.6f, 0.18f, 1.4f), Vector3(-0.5f, 0.18f, 2.0f), 0.34f, Vector3(0.28f, 0.19f, 0.12f));
    }

    //--------------------------------------------------------------------------

    Real SoftParticleBehaviour::random()
    {
        mRandomState ^= mRandomState << 13;
        mRandomState ^= mRandomState >> 17;
        mRandomState ^= mRandomState << 5;
        return static_cast<Real>(mRandomState & 0xFFFFFFu) / static_cast<Real>(0xFFFFFFu);
    }

    //--------------------------------------------------------------------------

    void SoftParticleBehaviour::respawnSmoke(Particle &p)
    {
        const Real a = Math::TWO_PI * random();
        const Real r = 0.25f * std::sqrt(random());
        p.position = kFirePos + Vector3(r * std::cos(a), 0.45f + 0.1f * random(), r * std::sin(a));
        p.velocity = Vector3(0.0f, 0.5f + 0.2f * random(), 0.0f);
        p.age = 0.0f;
        p.life = 6.0f + 2.5f * random();
        p.seed = 100.0f * random();
    }

    //--------------------------------------------------------------------------

    void SoftParticleBehaviour::respawnFire(Particle &p)
    {
        const Real a = Math::TWO_PI * random();
        const Real r = 0.32f * std::sqrt(random());
        p.position = kFirePos + Vector3(r * std::cos(a), 0.08f, r * std::sin(a));
        p.velocity = Vector3(0.0f, 1.0f + 0.8f * random(), 0.0f);
        p.age = 0.0f;
        p.life = 0.45f + 0.45f * random();
        p.seed = 100.0f * random();
    }

    //--------------------------------------------------------------------------

    void SoftParticleBehaviour::simulate(Real dt)
    {
        mSimTime += dt;
        const Real t = mSimTime;

        for (Particle &p : mSmoke)
        {
            p.age += dt;
            if (p.age < 0.0f)
            {
                continue;
            }
            if (p.age >= p.life)
            {
                respawnSmoke(p);
            }
            // Wind takes hold once the smoke leaves the shelter of the fire pit; buoyancy fades with age
            const Real x = p.age / p.life;
            const Vector3 turbulence(std::sin(p.seed + t * 1.3f), 0.4f * std::sin(p.seed * 1.7f + t * 0.9f), std::cos(p.seed * 2.3f + t * 1.1f));
            const Vector3 target = mWind * std::min(1.0f, 0.35f + p.position.y() * 0.5f)
                + Vector3(0.0f, 0.42f * (1.0f - 0.5f * x), 0.0f) + turbulence * 0.18f;
            p.velocity = p.velocity + (target - p.velocity) * std::min(1.0f, dt * 1.2f);
            p.position = p.position + p.velocity * dt;
        }

        for (Particle &p : mFire)
        {
            p.age += dt;
            if (p.age < 0.0f)
            {
                continue;
            }
            if (p.age >= p.life)
            {
                respawnFire(p);
            }
            // Flames lean with the wind, speed up as they rise and gather towards the tip
            const Vector3 sway(std::sin(p.seed + t * 7.0f), 0.0f, std::cos(p.seed * 1.3f + t * 6.0f));
            const Vector3 horizontal(p.velocity.x(), 0.0f, p.velocity.z());
            p.velocity = p.velocity + (mWind * 0.35f + sway * 0.2f - horizontal) * std::min(1.0f, dt * 4.0f)
                + Vector3(0.0f, 0.6f * dt, 0.0f);
            Vector3 pos = p.position + p.velocity * dt;
            const Real pull = std::max(0.0f, 1.0f - dt * 0.8f);
            pos = Vector3(kFirePos.x() + (pos.x() - kFirePos.x()) * pull, pos.y(), kFirePos.z() + (pos.z() - kFirePos.z()) * pull);
            p.position = pos;
        }
    }

    //--------------------------------------------------------------------------

    Vector3 SoftParticleBehaviour::fireLightColor() const
    {
        return kFireBaseColor * (kFireIntensity * mFlicker);
    }

    //--------------------------------------------------------------------------

    void SoftParticleBehaviour::uploadDynamicParticles()
    {
        Vector3 forward = mTarget - mEye;
        forward.normalize();
        Vector3 right = Vector3::UP.cross(forward);
        right.normalize();
        Vector3 up = forward.cross(right);
        up.normalize();

        auto appendQuad = [&](TArray<ParticleVertex> &dst, const Vector3 &center, Real halfSize,
            const Vector3 &color, Real alpha, Real softRange)
        {
            const Vector3 r = right * halfSize;
            const Vector3 u = up * halfSize;
            const Vector3 corners[4] = { center - r - u, center + r - u, center + r + u, center - r + u };
            const Real uvs[4][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { 0.0f, 1.0f } };
            const int order[6] = { 0, 1, 2, 0, 2, 3 };
            for (int idx : order)
            {
                ParticleVertex v;
                v.position = corners[idx];
                v.color[0] = color.x();
                v.color[1] = color.y();
                v.color[2] = color.z();
                v.color[3] = alpha;
                v.params = Vector3(uvs[idx][0], uvs[idx][1], softRange);
                dst.push_back(v);
            }
        };

        // 1. Alpha 混合烟雾：按相机视线从远到近排序后写入 SmokeMesh
        mSmokeVertices.clear();
        TArray<const Particle *> smokeOrder;
        smokeOrder.reserve(mSmoke.size());
        for (const Particle &p : mSmoke)
        {
            if (p.age > 0.0f)
            {
                smokeOrder.push_back(&p);
            }
        }
        std::sort(smokeOrder.begin(), smokeOrder.end(), [&](const Particle *a, const Particle *b)
        {
            return (a->position - mEye).dot(forward) > (b->position - mEye).dot(forward);
        });

        const Vector3 fireColor = fireLightColor();
        const Vector3 smokeBase(0.6f, 0.6f, 0.62f);
        for (const Particle *p : smokeOrder)
        {
            const Real x = p->age / p->life;
            const Real dist = (p->position - kFireLightPos).length();
            Real atten = saturate(1.0f - dist / kFireLightRange);
            atten *= atten * atten;
            const Vector3 light = kAmbientColor + kMoonColor * 1.4f + fireColor * (atten * 0.35f);
            const Vector3 color(smokeBase.x() * light.x(), smokeBase.y() * light.y(), smokeBase.z() * light.z());
            const Real alpha = 0.38f * saturate(p->age / 0.8f) * std::pow(1.0f - x, 1.3f);
            appendQuad(mSmokeVertices, p->position, 0.3f + 1.2f * std::sqrt(x), color, alpha, kSmokeSoftRange);
        }

        if (mSmokeMesh != nullptr && !mSmokeVertices.empty())
        {
            mSmokeMesh->updateVertexData(0, mSmokeVertices.data(),
                sizeof(ParticleVertex) * mSmokeVertices.size(), 0, true);
        }
        if (mSmokeSubMesh != nullptr)
        {
            mSmokeSubMesh->setActiveVertexCount(static_cast<uint32_t>(mSmokeVertices.size()));
        }

        // 2. Additive 混合火焰：无序写入 FireMesh
        mFireVertices.clear();
        const Vector3 yellow(1.0f, 0.82f, 0.42f);
        const Vector3 orange(1.0f, 0.42f, 0.08f);
        const Vector3 red(0.55f, 0.08f, 0.02f);
        for (const Particle &p : mFire)
        {
            if (p.age <= 0.0f)
            {
                continue;
            }
            const Real x = p.age / p.life;
            const Vector3 color = (x < 0.5f ? lerp(yellow, orange, x * 2.0f) : lerp(orange, red, x * 2.0f - 1.0f)) * (1.6f * mFlicker);
            const Real alpha = saturate(p.age / 0.08f) * (1.0f - x) * 0.85f;
            appendQuad(mFireVertices, p.position, 0.32f * (1.0f - 0.65f * x), color, alpha, kFireSoftRange);
        }

        if (mFireMesh != nullptr && !mFireVertices.empty())
        {
            mFireMesh->updateVertexData(0, mFireVertices.data(),
                sizeof(ParticleVertex) * mFireVertices.size(), 0, true);
        }
        if (mFireSubMesh != nullptr)
        {
            mFireSubMesh->setActiveVertexCount(static_cast<uint32_t>(mFireVertices.size()));
        }
    }

    //--------------------------------------------------------------------------

    void SoftParticleBehaviour::updateMaterialParams()
    {
        if (mCampMaterial != nullptr)
        {
            const Vector3 fc = fireLightColor();
            mCampMaterial->setVector("gFireColor", Vector4(fc.x(), fc.y(), fc.z(), 0.0f));
            mCampMaterial->setVector("gEyeFog", Vector4(mEye.x(), mEye.y(), mEye.z(), kFogDensity));
        }

        if (mOpaqueCamera != nullptr)
        {
            const Real nearDist = mOpaqueCamera->getNearPlaneDistance();
            const Real farDist = mOpaqueCamera->getFarPlaneDistance();
            // z: 0 = hard, +1 = soft Standard-Z, -1 = soft Reversed-Z
            const Real softMode = mSoftParticlesEnabled
                ? (mOpaqueCamera->isReversedZActive() ? -1.0f : 1.0f)
                : 0.0f;
            const Vector4 softParams(nearDist, farDist, softMode, kNearFadeDistance);

            if (mSmokeMaterial != nullptr)
            {
                mSmokeMaterial->setVector("gSoftParams", softParams);
            }
            if (mFireMaterial != nullptr)
            {
                mFireMaterial->setVector("gSoftParams", softParams);
            }
        }
    }
}
