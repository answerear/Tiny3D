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

#ifndef __OCCLUSION_CULLING_BEHAVIOUR_H__
#define __OCCLUSION_CULLING_BEHAVIOUR_H__


#include "Behaviour/T3DCameraBehaviour.h"
#include "Component/T3DCamera.h"


namespace Tiny3D
{
    class OcclusionCullingBehaviour;
    T3D_DECLARE_SMART_PTR(OcclusionCullingBehaviour);

    /**
     * \brief 沿城市街道巡航驾驶相机，并周期输出前向管线遮挡剔除统计与校验日志
     */
    TCLASS()
    class OcclusionCullingBehaviour : public CameraBehaviour
    {
        TRTTI_ENABLE(CameraBehaviour)
        TRTTI_FRIEND

    public:
        ~OcclusionCullingBehaviour() override = default;

        TPROPERTY(RTTRFuncName="Speed", RTTRFuncType="getter")
        Real getSpeed() const { return mSpeed; }

        TPROPERTY(RTTRFuncName="Speed", RTTRFuncType="setter")
        void setSpeed(Real speed) { mSpeed = speed; }

        void setObjectCount(uint32_t count) { mObjectCount = count; }

    protected:
        OcclusionCullingBehaviour() = default;
        explicit OcclusionCullingBehaviour(const UUID &uuid);

        void onAwake() override;
        void onUpdate() override;
        void onDestroy() override;

    private:
        void buildRoute();
        Vector3 routePoint(Real distance) const;
        Real routeSpeed(Real distance) const;
        void logStats();

        CameraPtr mCamera {nullptr};
        TArray<Vector3> mRoute;
        TArray<Real> mRouteDistances;
        Real mRouteLength {0.0f};

        Real mDistance {0.0f};
        Real mSpeed {9.0f};
        Vector3 mEye {};

        uint32_t mObjectCount {0};
        Real mLogTimer {0.0f};
        uint32_t mLogFrames {0};
        double mCpuFrameMs {0.0};
        uint32_t mTimingFrames {0};
        double mExactCpuFrameMs {0.0};
        double mBeginFrameClearMs {0.0};
        double mMainUpdateMs {0.0};
        double mMainRecordMs {0.0};
        double mWaitRHIMs {0.0};
        double mRHIExecuteMs {0.0};
        uint64_t mRHICommandCount {0};
    };
}


#endif  /*__OCCLUSION_CULLING_BEHAVIOUR_H__*/
