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

#include "MSAAResolveBehaviour.h"

#include <cmath>

namespace Tiny3D
{
    //--------------------------------------------------------------------------
    // MSAAResolveStageCallbackBehaviour
    //--------------------------------------------------------------------------

    MSAAResolveStageCallbackBehaviour::MSAAResolveStageCallbackBehaviour(const UUID &uuid)
        : CameraBehaviour(uuid)
    {
    }

    void MSAAResolveStageCallbackBehaviour::onPreRender(RHIContext *ctx)
    {
        (void)ctx;
        if (mPreRender)
        {
            mPreRender();
        }
    }

    void MSAAResolveStageCallbackBehaviour::onPostRender(RHIContext *ctx)
    {
        (void)ctx;
        if (mPostRender)
        {
            mPostRender();
        }
    }

    //--------------------------------------------------------------------------
    // MSAAResolveStudioBehaviour
    //--------------------------------------------------------------------------

    MSAAResolveStudioBehaviour::MSAAResolveStudioBehaviour(const UUID &uuid)
        : Behaviour(uuid)
    {
    }

    void MSAAResolveStudioBehaviour::addWaypoint(const Vector3 &eye, const Vector3 &target)
    {
        mWaypoints.push_back(Waypoint { eye, target });
    }

    Vector3 MSAAResolveStudioBehaviour::catmullRom(const Vector3 &p0, const Vector3 &p1,
        const Vector3 &p2, const Vector3 &p3, Real t)
    {
        const Real t2 = t * t;
        const Real t3 = t2 * t;
        return (p1 * Real(2.0f)
            + (p2 - p0) * t
            + (p0 * Real(2.0f) - p1 * Real(5.0f) + p2 * Real(4.0f) - p3) * t2
            + (-p0 + p1 * Real(3.0f) - p2 * Real(3.0f) + p3) * t3) * Real(0.5f);
    }

    void MSAAResolveStudioBehaviour::onAwake()
    {
        updateCameraPath();
    }

    void MSAAResolveStudioBehaviour::updateCameraPath()
    {
        if (mMainCamera == nullptr || mWaypoints.empty())
        {
            return;
        }

        const size_t n = mWaypoints.size();
        if (n == 1)
        {
            mMainCamera->lookAt(mWaypoints[0].eye, mWaypoints[0].target, Vector3::UP);
            return;
        }

        // 前 4 秒停留在正中全景机位（一览上排三联大屏 + 下排双联小屏），随后平滑巡航
        const Real cruiseTime = std::max(Real(0.0f), mElapsed - Real(4.0f));
        const Real u = std::fmod(cruiseTime / mPathDuration, Real(1.0f));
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

        mMainCamera->lookAt(eye, target, Vector3::UP);
    }

    void MSAAResolveStudioBehaviour::onUpdate()
    {
        const Real rawDt = static_cast<Real>(Time::deltaTime()) * Real(0.001f);
        const Real dt = (rawDt > Real(0.0f) && rawDt < Real(0.1f)) ? rawDt : Real(1.0f / 60.0f);
        mElapsed += dt;
        ++mFrameCount;

        if (mStudioRotorA != nullptr)
        {
            Quaternion qy, qz;
            qy.fromAngleAxis(Radian(Real(0.45f) + mElapsed * Real(0.65f)), Vector3::UNIT_Y);
            qz.fromAngleAxis(Radian(Real(0.32f) + std::sin(mElapsed * Real(0.8f)) * Real(0.22f)), Vector3::UNIT_Z);
            mStudioRotorA->setOrientation(qy * qz);
        }

        if (mStudioRotorB != nullptr)
        {
            Quaternion qx, qy;
            qx.fromAngleAxis(Radian(Real(0.55f) - mElapsed * Real(0.50f)), Vector3::UNIT_X);
            qy.fromAngleAxis(Radian(Real(-0.40f) + mElapsed * Real(0.85f)), Vector3::UNIT_Y);
            mStudioRotorB->setOrientation(qy * qx);
        }

        if (mPass2Rotor != nullptr)
        {
            Quaternion qy, qx;
            qy.fromAngleAxis(Radian(Real(0.62f) + mElapsed * Real(1.10f)), Vector3::UNIT_Y);
            qx.fromAngleAxis(Radian(Real(0.48f) + mElapsed * Real(0.70f)), Vector3::UNIT_X);
            mPass2Rotor->setOrientation(qy * qx);
        }

        updateCameraPath();

        if (mFrameTickCb)
        {
            mFrameTickCb(mFrameCount);
        }
    }
}
