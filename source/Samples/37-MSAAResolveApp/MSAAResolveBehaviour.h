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

#ifndef __MSAA_RESOLVE_BEHAVIOUR_H__
#define __MSAA_RESOLVE_BEHAVIOUR_H__

#include <Tiny3D.h>

namespace Tiny3D
{
    /**
     * \brief 相机级渲染前后回调 Behaviour（零直调 RHIContext，全 Core 门面驱动）
     */
    TCLASS()
    class MSAAResolveStageCallbackBehaviour : public CameraBehaviour
    {
        TRTTI_ENABLE(CameraBehaviour)
        TRTTI_FRIEND

    public:
        ~MSAAResolveStageCallbackBehaviour() override = default;

        void setPreRenderCallback(std::function<void()> cb) { mPreRender = std::move(cb); }
        void setPostRenderCallback(std::function<void()> cb) { mPostRender = std::move(cb); }

    protected:
        MSAAResolveStageCallbackBehaviour() = default;
        explicit MSAAResolveStageCallbackBehaviour(const UUID &uuid);

        void onPreRender(RHIContext *ctx) override;
        void onPostRender(RHIContext *ctx) override;

    private:
        std::function<void()>   mPreRender;
        std::function<void()>   mPostRender;
    };

    /**
     * \brief 广播导播室与虚拟演播厅动态 Behaviour：
     *        1) 驱动主相机沿平滑闭环 Catmull-Rom 路径巡航（首帧正对五联屏，随后推近对比 4x vs 1x 锯齿与双联小屏）；
     *        2) 驱动虚拟演播厅内的高对比星轨雕塑持续旋转与霓虹环脉冲，确保离屏 4x MSAA RT 每帧内容实时更新。
     */
    TCLASS()
    class MSAAResolveStudioBehaviour : public Behaviour
    {
        TRTTI_ENABLE(Behaviour)
        TRTTI_FRIEND

    public:
        struct Waypoint
        {
            Vector3 eye;
            Vector3 target;
        };

        ~MSAAResolveStudioBehaviour() override = default;

        void setMainCamera(Camera *cam) { mMainCamera = cam; }
        void setStudioRotorA(Transform3D *xf) { mStudioRotorA = xf; }
        void setStudioRotorB(Transform3D *xf) { mStudioRotorB = xf; }
        void setPass2Rotor(Transform3D *xf) { mPass2Rotor = xf; }
        void setPathDuration(Real seconds) { mPathDuration = (seconds > Real(1.0f)) ? seconds : Real(1.0f); }
        void addWaypoint(const Vector3 &eye, const Vector3 &target);
        void setFrameTickCallback(std::function<void(uint32_t)> cb) { mFrameTickCb = std::move(cb); }

    protected:
        MSAAResolveStudioBehaviour() = default;
        explicit MSAAResolveStudioBehaviour(const UUID &uuid);

        void onAwake() override;
        void onUpdate() override;

    private:
        void updateCameraPath();
        static Vector3 catmullRom(const Vector3 &p0, const Vector3 &p1,
            const Vector3 &p2, const Vector3 &p3, Real t);

        Camera                         *mMainCamera {nullptr};
        Transform3D                    *mStudioRotorA {nullptr};
        Transform3D                    *mStudioRotorB {nullptr};
        Transform3D                    *mPass2Rotor {nullptr};
        std::vector<Waypoint>           mWaypoints;
        std::function<void(uint32_t)>   mFrameTickCb;
        Real                            mPathDuration {24.0f};
        Real                            mElapsed {0.0f};
        uint32_t                        mFrameCount {0};
    };
}

#endif  /*__MSAA_RESOLVE_BEHAVIOUR_H__*/
