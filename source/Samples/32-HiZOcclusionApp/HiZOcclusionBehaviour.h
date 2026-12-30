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

#ifndef __HIZ_OCCLUSION_BEHAVIOUR_H__
#define __HIZ_OCCLUSION_BEHAVIOUR_H__


#include "Behaviour/T3DCameraBehaviour.h"
#include "Component/T3DBehaviour.h"
#include "Component/T3DCamera.h"
#include "Component/T3DTransform3D.h"
#include "Resource/T3DMaterial.h"

#include <functional>
#include <vector>


namespace Tiny3D
{
    /**
     * \brief 相机级渲染前后回调 Behaviour（零直调 RHIContext，全 Core 门面驱动）
     */
    TCLASS()
    class HiZStageCallbackBehaviour : public CameraBehaviour
    {
        TRTTI_ENABLE(CameraBehaviour)
        TRTTI_FRIEND

    public:
        ~HiZStageCallbackBehaviour() override = default;

        void setPreRenderCallback(std::function<void()> cb) { mPreRender = std::move(cb); }
        void setPostRenderCallback(std::function<void()> cb) { mPostRender = std::move(cb); }

    protected:
        HiZStageCallbackBehaviour() = default;
        explicit HiZStageCallbackBehaviour(const UUID &uuid);

        void onPreRender(RHIContext *ctx) override;
        void onPostRender(RHIContext *ctx) override;

    private:
        std::function<void()>   mPreRender;
        std::function<void()>   mPostRender;
    };

    /**
     * \brief 港口场景动态巡航与动画 Behaviour：
     *        驱动主相机（与同步前置深度相机）沿闭合 Catmull-Rom 路径穿行，
     *        同时驱动 4 架巡检无人机绕集装箱群穿行遮挡、2 座港口雷达旋转、
     *        并实时同步着色器相机坐标与时间参数。
     */
    TCLASS()
    class HiZHarborBehaviour : public Behaviour
    {
        TRTTI_ENABLE(Behaviour)
        TRTTI_FRIEND

    public:
        struct Waypoint
        {
            Vector3 eye;
            Vector3 target;
        };

        struct DroneTrack
        {
            Transform3D    *transform {nullptr};
            Vector3         center;
            Real            radiusX {6.0f};
            Real            radiusZ {4.0f};
            Real            baseY {3.0f};
            Real            bobAmp {0.8f};
            Real            speed {0.8f};
            Real            phase {0.0f};
            bool            figureEight {false};
        };

        ~HiZHarborBehaviour() override = default;

        void setMainCamera(Camera *cam) { mMainCamera = cam; }
        void setDepthCamera(Camera *cam) { mDepthCamera = cam; }
        void setRadarTransforms(Transform3D *radarA, Transform3D *radarB)
        {
            mRadarA = radarA;
            mRadarB = radarB;
        }
        void setLighthouseBeam(Transform3D *beam) { mLighthouseBeam = beam; }
        void setPathDuration(Real seconds) { mPathDuration = (seconds > 1.0f) ? seconds : 1.0f; }

        void addWaypoint(const Vector3 &eye, const Vector3 &target);
        void addDroneTrack(const DroneTrack &track);
        void addSurfaceMaterial(Material *mat);
        void addBeaconMaterial(Material *mat);
        void setMonitorMaterial(Material *mat) { mMonitorMat = mat; }

        void setFrameTickCallback(std::function<void(uint32_t)> cb) { mFrameTickCb = std::move(cb); }

        /// 供安防相机与主相机在 onPreRender 切换 Hi-Z 边缘散射开关（安防相机=0，主相机=1）
        void setHarborHiZEdgeGain(Real gain);

        Real getElapsed() const { return mElapsed; }
        uint32_t getFrameCount() const { return mFrameCount; }

    protected:
        HiZHarborBehaviour() = default;
        explicit HiZHarborBehaviour(const UUID &uuid);

        void onAwake() override;
        void onUpdate() override;

    private:
        void updateCameraPath();
        static Vector3 catmullRom(const Vector3 &p0, const Vector3 &p1,
            const Vector3 &p2, const Vector3 &p3, Real t);

        Camera                         *mMainCamera {nullptr};
        Camera                         *mDepthCamera {nullptr};
        Transform3D                    *mRadarA {nullptr};
        Transform3D                    *mRadarB {nullptr};
        Transform3D                    *mLighthouseBeam {nullptr};
        std::vector<Waypoint>           mWaypoints;
        std::vector<DroneTrack>         mDrones;
        std::vector<Material *>         mSurfaceMaterials;
        std::vector<Material *>         mBeaconMaterials;
        Material                       *mMonitorMat {nullptr};
        std::function<void(uint32_t)>   mFrameTickCb;
        Vector3                         mCurrentEye {0.0f, 6.0f, 18.0f};
        Vector3                         mLightDir {-0.55f, 0.42f, -0.72f};
        Real                            mPathDuration {24.0f};
        Real                            mElapsed {0.0f};
        uint32_t                        mFrameCount {0};
    };
}


#endif /* __HIZ_OCCLUSION_BEHAVIOUR_H__ */
