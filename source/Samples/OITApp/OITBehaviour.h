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

#ifndef __OIT_BEHAVIOUR_H__
#define __OIT_BEHAVIOUR_H__


#include "Component/T3DBehaviour.h"
#include "Component/T3DCamera.h"
#include "Component/T3DTransform3D.h"
#include "Resource/T3DMaterial.h"


namespace Tiny3D
{
    /**
     * \brief 引擎原生 PPLL OIT 示范脚本（零 RHIContext 直调）
     * \remarks
     *   驱动相机 Catmull-Rom 巡游、旋转托盘 Transform3D，以及展柜玻璃与前景护栏玻璃的
     *   Material::setBlendConstant() 随距离动态淡出；支持快捷键：
     *   - [O] 切换 Camera::TransparentMode（kOITLinkedList / kSortedAlpha）
     *   - [P] 暂停/恢复相机巡游与托盘旋转
     *   - [B] 切换全局动态合批（验证开启 enableDynamicBatch 时 BlendConstant 仍有效）
     */
    TCLASS()
    class OITBehaviour : public Behaviour
    {
        TRTTI_ENABLE(Behaviour)
        TRTTI_FRIEND

    public:
        ~OITBehaviour() override = default;

        void setTrayTransform(Transform3D *trayTransform) { mTrayTransform = trayTransform; }
        void setCaseGlassMaterial(Material *material) { mCaseGlassMaterial = material; }
        void setFrontPaneMaterial(Material *material) { mFrontPaneMaterial = material; }
        void setPaused(bool paused) { mPaused = paused; }
        bool isPaused() const { return mPaused; }

    protected:
        OITBehaviour() = default;
        explicit OITBehaviour(const UUID &uuid);

        void onAwake() override;
        void onUpdate() override;

    private:
        CameraPtr   mCamera {nullptr};
        Transform3D *mTrayTransform {nullptr};
        Material    *mCaseGlassMaterial {nullptr};
        Material    *mFrontPaneMaterial {nullptr};

        bool    mPaused {false};
        Real    mElapsed {0.0f};
        Real    mNextLog {0.0f};
        Vector3 mEye {-6.5f, 1.7f, -4.5f};
        Vector3 mLookAt {-1.0f, 1.6f, 3.0f};
    };

    T3D_DECLARE_SMART_PTR(OITBehaviour);
}


#endif  /*__OIT_BEHAVIOUR_H__*/
