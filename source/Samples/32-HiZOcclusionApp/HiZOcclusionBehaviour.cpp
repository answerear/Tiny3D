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

#include "HiZOcclusionBehaviour.h"
#include "Kernel/T3DAgent.h"
#include "Kernel/T3DTime.h"

#include <algorithm>
#include <cmath>


namespace Tiny3D
{
    //--------------------------------------------------------------------------
    // HiZStageCallbackBehaviour
    //--------------------------------------------------------------------------

    HiZStageCallbackBehaviour::HiZStageCallbackBehaviour(const UUID &uuid)
        : CameraBehaviour(uuid)
    {
    }

    void HiZStageCallbackBehaviour::onPreRender(RHIContext * /*ctx*/)
    {
        if (mPreRender)
        {
            mPreRender();
        }
    }

    void HiZStageCallbackBehaviour::onPostRender(RHIContext * /*ctx*/)
    {
        if (mPostRender)
        {
            mPostRender();
        }
    }

    //--------------------------------------------------------------------------
    // HiZHarborBehaviour
    //--------------------------------------------------------------------------

    HiZHarborBehaviour::HiZHarborBehaviour(const UUID &uuid)
        : Behaviour(uuid)
    {
        mLightDir.normalize();
    }

    void HiZHarborBehaviour::addWaypoint(const Vector3 &eye, const Vector3 &target)
    {
        mWaypoints.push_back({ eye, target });
    }

    void HiZHarborBehaviour::addDroneTrack(const DroneTrack &track)
    {
        mDrones.push_back(track);
    }

    void HiZHarborBehaviour::addSurfaceMaterial(Material *mat)
    {
        if (mat != nullptr)
        {
            mSurfaceMaterials.push_back(mat);
        }
    }

    void HiZHarborBehaviour::addBeaconMaterial(Material *mat)
    {
        if (mat != nullptr)
        {
            mBeaconMaterials.push_back(mat);
        }
    }

    void HiZHarborBehaviour::setHarborHiZEdgeGain(Real gain)
    {
        const Vector4 lightVec(mLightDir.x(), mLightDir.y(), mLightDir.z(), gain);
        for (Material *mat : mSurfaceMaterials)
        {
            if (mat != nullptr)
            {
                mat->setVector("gLightDir", lightVec);
            }
        }
    }

    void HiZHarborBehaviour::onAwake()
    {
        updateCameraPath();
    }

    void HiZHarborBehaviour::onUpdate()
    {
        const Real dt = std::min<Real>(static_cast<Real>(Time::deltaTime()) * 0.001f, 0.1f);
        mElapsed += dt;
        ++mFrameCount;

        // 1. 巡检无人机在集装箱与立柱间往复穿行、遮挡与重现
        for (const auto &d : mDrones)
        {
            if (d.transform == nullptr)
            {
                continue;
            }
            const Real a = mElapsed * d.speed + d.phase;
            const Real x = d.center.x() + std::cos(a) * d.radiusX;
            const Real z = d.figureEight
                ? (d.center.z() + std::sin(a * 2.0f) * d.radiusZ)
                : (d.center.z() + std::sin(a) * d.radiusZ);
            const Real y = d.baseY + std::sin(a * 1.7f) * d.bobAmp;
            d.transform->setPosition(Vector3(x, y, z));

            Quaternion rot;
            rot.fromAngleAxis(Radian(a * 2.0f), Vector3::UP);
            d.transform->setOrientation(rot);
        }

        // 2. 两座港口雷达持续旋转
        if (mRadarA != nullptr)
        {
            Quaternion rot;
            rot.fromAngleAxis(Radian(mElapsed * 1.35f), Vector3::UP);
            mRadarA->setOrientation(rot);
        }
        if (mRadarB != nullptr)
        {
            Quaternion rot;
            rot.fromAngleAxis(Radian(-mElapsed * 0.95f), Vector3::UP);
            mRadarB->setOrientation(rot);
        }

        // 3. 远景灯塔航标缓慢扫射
        if (mLighthouseBeam != nullptr)
        {
            Quaternion rot;
            rot.fromAngleAxis(Radian(mElapsed * 0.72f), Vector3::UP);
            mLighthouseBeam->setOrientation(rot);
        }

        // 4. 更新主相机与同步前置线性深度相机位姿
        updateCameraPath();

        // 5. 同步各材质的时间与相机坐标
        const Vector4 camVec(mCurrentEye.x(), mCurrentEye.y(), mCurrentEye.z(), mElapsed);
        for (Material *mat : mSurfaceMaterials)
        {
            if (mat != nullptr)
            {
                mat->setVector("gCameraPos", camVec);
            }
        }
        for (Material *mat : mBeaconMaterials)
        {
            if (mat != nullptr)
            {
                mat->setVector("gBeaconMisc", Vector4(mElapsed, 0.5f, 65.0f, 2.0f));
            }
        }
        if (mMonitorMat != nullptr)
        {
            const Real hwFlag = T3D_AGENT.getRenderCapabilities().supportsSamplerMinMax ? 1.0f : 0.0f;
            mMonitorMat->setVector("gMonitorInfo", Vector4(mElapsed, 2.0f, hwFlag, 0.0f));
        }

        if (mFrameTickCb)
        {
            mFrameTickCb(mFrameCount);
        }
    }

    void HiZHarborBehaviour::updateCameraPath()
    {
        if (mMainCamera == nullptr || mWaypoints.size() < 2u)
        {
            return;
        }

        const size_t n = mWaypoints.size();
        const Real u = std::fmod(mElapsed / mPathDuration, 1.0f) * static_cast<Real>(n);
        const size_t i1 = static_cast<size_t>(std::floor(u)) % n;
        const size_t i0 = (i1 + n - 1u) % n;
        const size_t i2 = (i1 + 1u) % n;
        const size_t i3 = (i1 + 2u) % n;
        const Real frac = u - std::floor(u);

        const Vector3 eye = catmullRom(mWaypoints[i0].eye, mWaypoints[i1].eye,
            mWaypoints[i2].eye, mWaypoints[i3].eye, frac);
        const Vector3 target = catmullRom(mWaypoints[i0].target, mWaypoints[i1].target,
            mWaypoints[i2].target, mWaypoints[i3].target, frac);

        mCurrentEye = eye;
        mMainCamera->lookAt(eye, target, Vector3::UP);
        if (mDepthCamera != nullptr)
        {
            mDepthCamera->lookAt(eye, target, Vector3::UP);
        }
    }

    Vector3 HiZHarborBehaviour::catmullRom(const Vector3 &p0, const Vector3 &p1,
        const Vector3 &p2, const Vector3 &p3, Real t)
    {
        const Real t2 = t * t;
        const Real t3 = t2 * t;
        return ((p1 * 2.0f)
            + (p2 - p0) * t
            + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2
            + (-p0 + p1 * 3.0f - p2 * 3.0f + p3) * t3) * 0.5f;
    }
}
