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

#ifndef __REVERSED_Z_BEHAVIOUR_H__
#define __REVERSED_Z_BEHAVIOUR_H__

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
    class ReversedZStageCallbackBehaviour : public CameraBehaviour
    {
        TRTTI_ENABLE(CameraBehaviour)
        TRTTI_FRIEND

    public:
        ~ReversedZStageCallbackBehaviour() override = default;

        void setPreRenderCallback(std::function<void()> cb) { mPreRender = std::move(cb); }
        void setPostRenderCallback(std::function<void()> cb) { mPostRender = std::move(cb); }

    protected:
        ReversedZStageCallbackBehaviour() = default;
        explicit ReversedZStageCallbackBehaviour(const UUID &uuid);

        void onPreRender(RHIContext *ctx) override;
        void onPostRender(RHIContext *ctx) override;

    private:
        std::function<void()>   mPreRender;
        std::function<void()>   mPostRender;
    };

    /**
     * \brief 高空海峡大桥与远山航空观测站动态巡航 Behaviour：
     *        1) 驱动主相机沿预设闭环 Catmull-Rom 路径巡航（近景观测站双联对比巨幕 -> 跨海大桥低飞 -> 远眺 4km 空港与群山 -> 回转俯瞰）；
     *        2) 驱动双联望远对比相机（左 Standard-Z / 右 Reversed-Z）同步缓慢扫视 3.5km 空港跑道标线与摩天大楼幕墙；
     *        3) 驱动跨海大桥车队灯光、海面巡逻船、远岸高空盘旋飞行器、观测站雷达旋转及波纹海面时间参数。
     */
    TCLASS()
    class ReversedZStraitBehaviour : public Behaviour
    {
        TRTTI_ENABLE(Behaviour)
        TRTTI_FRIEND

    public:
        struct Waypoint
        {
            Vector3 eye;
            Vector3 target;
        };

        struct BridgeVehicle
        {
            Transform3D    *transform {nullptr};
            Real            laneX {0.0f};
            Real            deckY {42.8f};
            Real            startZ {-120.0f};
            Real            endZ {-1350.0f};
            Real            speed {42.0f};
            Real            phase {0.0f};
        };

        struct OrbitAircraft
        {
            Transform3D    *transform {nullptr};
            Vector3         center;
            Real            radiusX {420.0f};
            Real            radiusZ {300.0f};
            Real            altitude {260.0f};
            Real            speed {0.28f};
            Real            phase {0.0f};
        };

        ~ReversedZStraitBehaviour() override = default;

        void setMainCamera(Camera *cam) { mMainCamera = cam; }
        void setTelescopeCameras(Camera *stdCam, Camera *revCam)
        {
            mStdTelescopeCam = stdCam;
            mRevTelescopeCam = revCam;
        }
        void setRadarTransforms(Transform3D *nearRadar, Transform3D *farRadar)
        {
            mNearRadar = nearRadar;
            mFarRadar = farRadar;
        }
        void setPatrolShip(Transform3D *ship) { mPatrolShip = ship; }
        void setPathDuration(Real seconds) { mPathDuration = (seconds > 1.0f) ? seconds : 1.0f; }

        void addWaypoint(const Vector3 &eye, const Vector3 &target);
        void addBridgeVehicle(const BridgeVehicle &v);
        void addOrbitAircraft(const OrbitAircraft &a);
        void addSurfaceMaterial(Material *mat);
        void addBeaconMaterial(Material *mat);
        void setFrameTickCallback(std::function<void(uint32_t)> cb) { mFrameTickCb = std::move(cb); }

        uint32_t getFrameCount() const { return mFrameCount; }
        Real getElapsed() const { return mElapsed; }

    protected:
        ReversedZStraitBehaviour() = default;
        explicit ReversedZStraitBehaviour(const UUID &uuid);

        void onAwake() override;
        void onUpdate() override;

    private:
        void updateCameraPath();
        static Vector3 catmullRom(const Vector3 &p0, const Vector3 &p1,
            const Vector3 &p2, const Vector3 &p3, Real t);

        Camera                         *mMainCamera {nullptr};
        Camera                         *mStdTelescopeCam {nullptr};
        Camera                         *mRevTelescopeCam {nullptr};
        Transform3D                    *mNearRadar {nullptr};
        Transform3D                    *mFarRadar {nullptr};
        Transform3D                    *mPatrolShip {nullptr};
        std::vector<Waypoint>           mWaypoints;
        std::vector<BridgeVehicle>      mVehicles;
        std::vector<OrbitAircraft>      mAircrafts;
        std::vector<Material *>         mSurfaceMaterials;
        std::vector<Material *>         mBeaconMaterials;
        std::function<void(uint32_t)>   mFrameTickCb;
        Vector3                         mCurrentEye {0.0f, 52.0f, 18.0f};
        Vector3                         mLightDir {0.48f, 0.56f, 0.67f};
        Real                            mPathDuration {30.0f};
        Real                            mElapsed {0.0f};
        uint32_t                        mFrameCount {0};
    };
}

#endif  /*__REVERSED_Z_BEHAVIOUR_H__*/
