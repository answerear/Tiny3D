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

#include "ReflectionProbeBehaviour.h"
#include "Kernel/T3DTime.h"

#include <cmath>

#define LOG_TAG_APP     "APP"


namespace Tiny3D
{
    //--------------------------------------------------------------------------
    // ReflectionProbeSyncBehaviour
    //--------------------------------------------------------------------------

    ReflectionProbeSyncBehaviour::ReflectionProbeSyncBehaviour(const UUID &uuid)
        : CameraBehaviour(uuid)
    {
    }

    //--------------------------------------------------------------------------

    void ReflectionProbeSyncBehaviour::onPreRender(RHIContext * /*ctx*/)
    {
        if (mEnvCube == nullptr || mIrradCube == nullptr)
        {
            return;
        }

        // 1. 6 个探针面相机均已在 order < 0 阶段把展厅渲染到 mEnvCube mip 0，
        //    这里为其生成完整 mip 链供不同粗糙度反射采样（G-04）
        if (mEnvMipCount > 1u)
        {
            mEnvCube->generateMips();
        }

        // 2. 使用 Cube 带缩放 blit 将高分辨率探针的较高模糊 mip 拷贝降采样到低分辨率漫反射环境 Cube（G-14）
        //    从 mip 2 (64x64) 整张 6 面缩放到 16x16：既包含较宽角度的环境平均颜色，又真实执行 4:1 Cube 缩放 blit
        const uint32_t srcMip = (mEnvMipCount >= 3u) ? 2u : 0u;
        const TextureSubresource srcSub = TextureSubresource::mip(srcMip);
        const TextureSubresource dstSub = TextureSubresource::mip(0u);

        const TResult ret = mEnvCube->blitTo(mIrradCube, Vector3::ZERO, Vector3::ZERO, Vector3::ZERO, srcSub, dstSub);
        if (T3D_FAILED(ret) && !mLoggedBlitError)
        {
            mLoggedBlitError = true;
            T3D_LOG_ERROR(LOG_TAG_APP,
                "ReflectionProbeApp : Cube scaled blit (env mip %u -> irrad mip 0) failed with error %d !",
                srcMip, ret);
        }

        ++mSyncCount;
    }

    //--------------------------------------------------------------------------
    // ReflectionProbeShowroomBehaviour
    //--------------------------------------------------------------------------

    ReflectionProbeShowroomBehaviour::ReflectionProbeShowroomBehaviour(const UUID &uuid)
        : Behaviour(uuid)
    {
    }

    //--------------------------------------------------------------------------

    void ReflectionProbeShowroomBehaviour::addWaypoint(const Vector3 &eye, const Vector3 &target)
    {
        mWaypoints.push_back({ eye, target });
    }

    //--------------------------------------------------------------------------

    void ReflectionProbeShowroomBehaviour::addReflectiveMaterial(Material *mat)
    {
        if (mat != nullptr)
        {
            mReflectiveMaterials.push_back(mat);
        }
    }

    //--------------------------------------------------------------------------

    void ReflectionProbeShowroomBehaviour::addLightboxTrack(const LightboxTrack &track)
    {
        mLightboxTracks.push_back(track);
    }

    //--------------------------------------------------------------------------

    void ReflectionProbeShowroomBehaviour::onAwake()
    {
        updateCameraPath();
    }

    //--------------------------------------------------------------------------

    void ReflectionProbeShowroomBehaviour::onUpdate()
    {
        const Real dt = std::min<Real>(static_cast<Real>(Time::deltaTime()) * 0.001f, 0.1f);
        mElapsed += dt;
        ++mStepCount;

        // 1. 转台缓慢旋转，汽车与车漆倒影同步旋转
        if (mTurntable != nullptr)
        {
            Quaternion rot;
            rot.fromAngleAxis(Radian(mElapsed * 0.35f), Vector3::UP);
            mTurntable->setOrientation(rot);
        }

        // 2. 展厅四周彩色灯箱持续来回移动 + 内部光条流动
        for (const auto &track : mLightboxTracks)
        {
            const Real wave = std::sin(mElapsed * track.speed + track.phase);
            if (track.transform != nullptr)
            {
                track.transform->setPosition(track.basePos + track.travelAxis * (wave * track.amplitude));
            }
            if (track.material != nullptr)
            {
                track.material->setVector("gMatParams", Vector4(2.0f, 1.35f, mElapsed * 2.4f + track.phase, 0.0f));
            }
        }

        // 3. 相机自动沿预设路线环绕展台
        updateCameraPath();
    }

    //--------------------------------------------------------------------------

    Vector3 ReflectionProbeShowroomBehaviour::catmullRom(
        const Vector3 &p0, const Vector3 &p1, const Vector3 &p2, const Vector3 &p3, Real t)
    {
        const Real t2 = t * t;
        const Real t3 = t2 * t;
        return (p1 * 2.0f
            + (p2 - p0) * t
            + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2
            + (-p0 + p1 * 3.0f - p2 * 3.0f + p3) * t3) * 0.5f;
    }

    //--------------------------------------------------------------------------

    void ReflectionProbeShowroomBehaviour::updateCameraPath()
    {
        if (mMainCamera == nullptr || mWaypoints.size() < 4u)
        {
            return;
        }

        const size_t n = mWaypoints.size();
        const Real segmentDuration = 4.2f;
        const Real totalPeriod = segmentDuration * static_cast<Real>(n);
        const Real wrapped = std::fmod(mElapsed, totalPeriod);
        const size_t seg = static_cast<size_t>(wrapped / segmentDuration) % n;
        const Real localT = (wrapped - static_cast<Real>(seg) * segmentDuration) / segmentDuration;

        const Waypoint &w0 = mWaypoints[(seg + n - 1u) % n];
        const Waypoint &w1 = mWaypoints[seg];
        const Waypoint &w2 = mWaypoints[(seg + 1u) % n];
        const Waypoint &w3 = mWaypoints[(seg + 2u) % n];

        const Vector3 eye = catmullRom(w0.eye, w1.eye, w2.eye, w3.eye, localT);
        const Vector3 target = catmullRom(w0.target, w1.target, w2.target, w3.target, localT);
        mMainCamera->lookAt(eye, target, Vector3::UP);

        const Vector4 camPos(eye.x(), eye.y(), eye.z(), 1.0f);
        for (Material *mat : mReflectiveMaterials)
        {
            if (mat != nullptr)
            {
                mat->setVector("gCameraPos", camPos);
            }
        }
    }
}
