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

#ifndef __REFLECTION_PROBE_BEHAVIOUR_H__
#define __REFLECTION_PROBE_BEHAVIOUR_H__


#include "Behaviour/T3DCameraBehaviour.h"
#include "Component/T3DBehaviour.h"
#include "Component/T3DCamera.h"
#include "Component/T3DTransform3D.h"
#include "Render/T3DRenderTexture.h"
#include "Resource/T3DMaterial.h"

#include <vector>


namespace Tiny3D
{
    /**
     * \brief 挂在主相机上，在 6 个探针面相机绘制完成之后、主相机绘制之前触发：
     *        1) 对实时反射探针高分辨率 Cube 调用 generateMips() 生成粗糙度模糊链（G-04）
     *        2) 通过 Texture::blitTo() 将高分辨率环境 Cube 带缩放拷贝到低分辨率漫反射环境 Cube（G-14）
     */
    TCLASS()
    class ReflectionProbeSyncBehaviour : public CameraBehaviour
    {
        TRTTI_ENABLE(CameraBehaviour)
        TRTTI_FRIEND

    public:
        ~ReflectionProbeSyncBehaviour() override = default;

        void setProbeTextures(RenderTexture *envCube, RenderTexture *irradCube, uint32_t envMipCount)
        {
            mEnvCube = envCube;
            mIrradCube = irradCube;
            mEnvMipCount = envMipCount;
        }

        uint32_t getSyncCount() const { return mSyncCount; }

    protected:
        ReflectionProbeSyncBehaviour() = default;
        explicit ReflectionProbeSyncBehaviour(const UUID &uuid);

        void onPreRender(RHIContext *ctx) override;

    private:
        RenderTexture  *mEnvCube {nullptr};
        RenderTexture  *mIrradCube {nullptr};
        uint32_t        mEnvMipCount {1};
        uint32_t        mSyncCount {0};
        bool            mLoggedBlitError {false};
    };

    /**
     * \brief 控制汽车展厅动态元素：
     *        - 中央转台（及汽车）缓慢旋转
     *        - 展厅两侧与上方移动的彩色灯箱广告
     *        - 相机沿预设 Catmull-Rom 路径环绕展台自动巡航
     *        - 更新所有反射展品材质的 gCameraPos 参数
     */
    TCLASS()
    class ReflectionProbeShowroomBehaviour : public Behaviour
    {
        TRTTI_ENABLE(Behaviour)
        TRTTI_FRIEND

    public:
        struct LightboxTrack
        {
            Transform3D *transform {nullptr};
            Material    *material {nullptr};
            Vector3      basePos {};
            Vector3      travelAxis {};
            Real         amplitude {0.0f};
            Real         speed {1.0f};
            Real         phase {0.0f};
        };

        ~ReflectionProbeShowroomBehaviour() override = default;

        void setMainCamera(Camera *camera) { mMainCamera = camera; }
        void setTurntable(Transform3D *turntable) { mTurntable = turntable; }
        void addWaypoint(const Vector3 &eye, const Vector3 &target);
        void addReflectiveMaterial(Material *mat);
        void addLightboxTrack(const LightboxTrack &track);

        uint32_t getStepCount() const { return mStepCount; }

    protected:
        ReflectionProbeShowroomBehaviour() = default;
        explicit ReflectionProbeShowroomBehaviour(const UUID &uuid);

        void onAwake() override;
        void onUpdate() override;

    private:
        struct Waypoint
        {
            Vector3 eye;
            Vector3 target;
        };

        static Vector3 catmullRom(const Vector3 &p0, const Vector3 &p1, const Vector3 &p2, const Vector3 &p3, Real t);
        void updateCameraPath();

        Camera                     *mMainCamera {nullptr};
        Transform3D                *mTurntable {nullptr};
        std::vector<Waypoint>       mWaypoints;
        std::vector<Material *>     mReflectiveMaterials;
        std::vector<LightboxTrack>  mLightboxTracks;
        Real                        mElapsed {0.0f};
        uint32_t                    mStepCount {0};
    };
}


#endif  /*__REFLECTION_PROBE_BEHAVIOUR_H__*/
