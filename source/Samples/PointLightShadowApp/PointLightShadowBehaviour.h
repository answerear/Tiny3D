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

#ifndef __POINT_LIGHT_SHADOW_BEHAVIOUR_H__
#define __POINT_LIGHT_SHADOW_BEHAVIOUR_H__


#include <Tiny3D.h>


namespace Tiny3D
{
    /**
     * \brief 挂在主相机上，在 6 台阴影面相机（order = -10..-5）绘制完成之后、
     *        主相机（order = 0）绘制之前触发，对距离矩 Cubemap 调用 generateMips()（G-04）。
     */
    TCLASS()
    class PointLightShadowSyncBehaviour : public CameraBehaviour
    {
        TRTTI_ENABLE(CameraBehaviour)
        TRTTI_FRIEND

    public:
        ~PointLightShadowSyncBehaviour() override = default;

        void setDistanceCube(RenderTexture *distanceCube, uint32_t mipCount)
        {
            mDistanceCube = distanceCube;
            mMipCount = mipCount;
        }

        uint32_t getSyncCount() const { return mSyncCount; }

    protected:
        PointLightShadowSyncBehaviour() = default;
        explicit PointLightShadowSyncBehaviour(const UUID &uuid);

        void onPreRender(RHIContext *ctx) override;

    private:
        RenderTexture  *mDistanceCube {nullptr};
        uint32_t        mMipCount {1};
        uint32_t        mSyncCount {0};
    };

    /**
     * \brief 驱动点光源沿椭圆轨道运动，同步更新 PointLightRig（含光源标记小球与 6 台阴影面相机）
     *        以及阴影距离材质与主场景材质的 gLightPosRange / gShadowParams 参数。
     */
    TCLASS()
    class PointLightOrbitBehaviour : public Behaviour
    {
        TRTTI_ENABLE(Behaviour)
        TRTTI_FRIEND

    public:
        ~PointLightOrbitBehaviour() override = default;

        TPROPERTY(RTTRFuncName="ShadowMip", RTTRFuncType="getter")
        Real getShadowMip() const { return mShadowMip; }

        TPROPERTY(RTTRFuncName="ShadowMip", RTTRFuncType="setter")
        void setShadowMip(Real mip) { mShadowMip = mip; }

        void setLightRig(Transform3D *lightRig) { mLightRig = lightRig; }
        void setMaterials(Material *shadowMat, Material *sceneMat)
        {
            mShadowMat = shadowMat;
            mSceneMat = sceneMat;
        }
        void setLightRange(Real range) { mLightRange = range; }
        void setShadowEnabled(bool enabled) { mShadowEnabled = enabled; }

        const Vector3 &getLightPos() const { return mLightPos; }

    protected:
        PointLightOrbitBehaviour() = default;
        explicit PointLightOrbitBehaviour(const UUID &uuid);

        void onAwake() override;
        void onUpdate() override;

    private:
        void syncLightState();

        Transform3D    *mLightRig {nullptr};
        Material       *mShadowMat {nullptr};
        Material       *mSceneMat {nullptr};

        Real            mElapsed {0.0f};
        Vector3         mLightPos {2.6f, 2.4f, 0.0f};
        Real            mLightRange {16.0f};
        Real            mShadowMip {1.5f};
        bool            mShadowEnabled {true};
    };
}


#endif  /*__POINT_LIGHT_SHADOW_BEHAVIOUR_H__*/
