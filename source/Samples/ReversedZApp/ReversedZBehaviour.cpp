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

#include "ReversedZBehaviour.h"
#include "Kernel/T3DTime.h"

#include <cmath>

namespace Tiny3D
{
    //--------------------------------------------------------------------------
    // ReversedZStageCallbackBehaviour
    //--------------------------------------------------------------------------

    ReversedZStageCallbackBehaviour::ReversedZStageCallbackBehaviour(const UUID &uuid)
        : CameraBehaviour(uuid)
    {
    }

    void ReversedZStageCallbackBehaviour::onPreRender(RHIContext *ctx)
    {
        (void)ctx;
        if (mPreRender)
        {
            mPreRender();
        }
    }

    void ReversedZStageCallbackBehaviour::onPostRender(RHIContext *ctx)
    {
        (void)ctx;
        if (mPostRender)
        {
            mPostRender();
        }
    }

    //--------------------------------------------------------------------------
    // ReversedZStraitBehaviour
    //--------------------------------------------------------------------------

    ReversedZStraitBehaviour::ReversedZStraitBehaviour(const UUID &uuid)
        : Behaviour(uuid)
    {
    }

    void ReversedZStraitBehaviour::addWaypoint(const Vector3 &eye, const Vector3 &target)
    {
        mWaypoints.push_back(Waypoint { eye, target });
    }

    void ReversedZStraitBehaviour::addBridgeVehicle(const BridgeVehicle &v)
    {
        mVehicles.push_back(v);
    }

    void ReversedZStraitBehaviour::addOrbitAircraft(const OrbitAircraft &a)
    {
        mAircrafts.push_back(a);
    }

    void ReversedZStraitBehaviour::addSurfaceMaterial(Material *mat)
    {
        if (mat != nullptr)
        {
            mSurfaceMaterials.push_back(mat);
        }
    }

    void ReversedZStraitBehaviour::addBeaconMaterial(Material *mat)
    {
        if (mat != nullptr)
        {
            mBeaconMaterials.push_back(mat);
        }
    }

    Vector3 ReversedZStraitBehaviour::catmullRom(const Vector3 &p0, const Vector3 &p1,
        const Vector3 &p2, const Vector3 &p3, Real t)
    {
        const Real t2 = t * t;
        const Real t3 = t2 * t;
        return (p1 * Real(2.0f)
            + (p2 - p0) * t
            + (p0 * Real(2.0f) - p1 * Real(5.0f) + p2 * Real(4.0f) - p3) * t2
            + (-p0 + p1 * Real(3.0f) - p2 * Real(3.0f) + p3) * t3) * Real(0.5f);
    }

    void ReversedZStraitBehaviour::onAwake()
    {
        mLightDir.normalize();
        updateCameraPath();
    }

    void ReversedZStraitBehaviour::updateCameraPath()
    {
        if (mMainCamera == nullptr || mWaypoints.empty())
        {
            return;
        }

        const size_t n = mWaypoints.size();
        if (n == 1)
        {
            mCurrentEye = mWaypoints[0].eye;
            mMainCamera->lookAt(mWaypoints[0].eye, mWaypoints[0].target, Vector3::UP);
            return;
        }

        const Real u = std::fmod(mElapsed / mPathDuration, Real(1.0f));
        const Real scaled = u * static_cast<Real>(n);
        const size_t seg = static_cast<size_t>(scaled) % n;
        const Real localT = scaled - std::floor(scaled);

        const size_t i0 = (seg + n - 1) % n;
        const size_t i1 = seg;
        const size_t i2 = (seg + 1) % n;
        const size_t i3 = (seg + 2) % n;

        const Vector3 eye = catmullRom(
            mWaypoints[i0].eye, mWaypoints[i1].eye,
            mWaypoints[i2].eye, mWaypoints[i3].eye, localT);
        const Vector3 target = catmullRom(
            mWaypoints[i0].target, mWaypoints[i1].target,
            mWaypoints[i2].target, mWaypoints[i3].target, localT);

        mCurrentEye = eye;
        mMainCamera->lookAt(eye, target, Vector3::UP);
    }

    void ReversedZStraitBehaviour::onUpdate()
    {
        ++mFrameCount;
        const Real dt = static_cast<Real>(Time::deltaTime()) * Real(0.001f);
        const Real clampedDt = (dt > Real(0.0f) && dt < Real(0.1f)) ? dt : Real(1.0f / 60.0f);
        mElapsed += clampedDt;

        // 1. 驱动主相机闭环巡航
        updateCameraPath();

        // 2. 驱动双联望远对比相机同步微摆，扫视 3.5 km 外国际空港跑道标线与摩天大楼幕墙
        //    （轻微平移/偏航可令 Standard-Z D24 下的远距 Z-fighting 清晰动态闪动，而 Reversed-Z 纹丝不动）
        const Vector3 teleEye(
            Real(std::sin(mElapsed * 0.55f) * 35.0f),
            Real(240.0f + std::cos(mElapsed * 0.40f) * 12.0f),
            Real(-180.0f));
        const Vector3 teleTarget(
            Real(std::sin(mElapsed * 0.35f) * 90.0f),
            Real(68.0f),
            Real(-3500.0f));
        if (mStdTelescopeCam != nullptr)
        {
            mStdTelescopeCam->lookAt(teleEye, teleTarget, Vector3::UP);
        }
        if (mRevTelescopeCam != nullptr)
        {
            mRevTelescopeCam->lookAt(teleEye, teleTarget, Vector3::UP);
        }

        // 3. 旋转近景与远岸机场雷达天线
        if (mNearRadar != nullptr)
        {
            Quaternion q;
            q.fromAngleAxis(Radian(mElapsed * Real(1.35f)), Vector3::UP);
            mNearRadar->setOrientation(q);
        }
        if (mFarRadar != nullptr)
        {
            Quaternion q;
            q.fromAngleAxis(Radian(-mElapsed * Real(0.90f)), Vector3::UP);
            mFarRadar->setOrientation(q);
        }

        // 4. 驱动跨海大桥双向车队
        for (const auto &v : mVehicles)
        {
            if (v.transform == nullptr)
            {
                continue;
            }
            const Real span = std::fabs(v.endZ - v.startZ);
            const Real travel = std::fmod(mElapsed * std::fabs(v.speed) + v.phase * span, span);
            const Real z = (v.speed >= Real(0.0f)) ? (v.startZ - travel) : (v.endZ + travel);
            v.transform->setPosition(Vector3(v.laneX, v.deckY, z));
        }

        // 5. 海峡巡逻船巡航
        if (mPatrolShip != nullptr)
        {
            const Real sx = Real(std::sin(mElapsed * 0.14f) * 260.0f + 180.0f);
            const Real sz = Real(-720.0f + std::cos(mElapsed * 0.14f) * 140.0f);
            mPatrolShip->setPosition(Vector3(sx, Real(1.6f), sz));
        }

        // 6. 远岸上空盘旋巡航飞行器
        for (const auto &a : mAircrafts)
        {
            if (a.transform == nullptr)
            {
                continue;
            }
            const Real ang = mElapsed * a.speed + a.phase;
            const Real x = a.center.x() + a.radiusX * std::cos(ang);
            const Real z = a.center.z() + a.radiusZ * std::sin(ang);
            const Real y = a.altitude + Real(16.0f) * std::sin(ang * Real(2.0f));
            a.transform->setPosition(Vector3(x, y, z));
        }

        // 7. 同步主地表材质相机位置与波浪时间
        const Vector4 camPos4(mCurrentEye.x(), mCurrentEye.y(), mCurrentEye.z(), Real(1.0f));
        const Vector4 lightDir4(mLightDir.x(), mLightDir.y(), mLightDir.z(), Real(0.0f));
        for (Material *mat : mSurfaceMaterials)
        {
            mat->setVector("gCameraPos", camPos4);
            mat->setVector("gLightDir", lightDir4);
            Vector4 surf = mat->getVector("gSurfaceParams");
            surf.w() = mElapsed;
            mat->setVector("gSurfaceParams", surf);
        }

        // 8. 航标闪烁脉冲
        const Real pulse = Real(2.2f + 1.2f * std::sin(mElapsed * 4.5f));
        for (size_t i = 0; i < mBeaconMaterials.size(); ++i)
        {
            Vector4 c = mBeaconMaterials[i]->getVector("gEmissiveColor");
            c.w() = (i % 2 == 0) ? pulse : Real(3.2f - 1.0f * std::sin(mElapsed * 4.5f));
            mBeaconMaterials[i]->setVector("gEmissiveColor", c);
        }

        if (mFrameTickCb)
        {
            mFrameTickCb(mFrameCount);
        }
    }
}
