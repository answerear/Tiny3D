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

#include "PointLightShadowBehaviour.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------
    // PointLightShadowSyncBehaviour
    //--------------------------------------------------------------------------

    PointLightShadowSyncBehaviour::PointLightShadowSyncBehaviour(const UUID &uuid)
        : CameraBehaviour(uuid)
    {
    }

    //--------------------------------------------------------------------------

    void PointLightShadowSyncBehaviour::onPreRender(RHIContext * /*ctx*/)
    {
        if (mDistanceCube == nullptr)
        {
            return;
        }

        // 6 台阴影面相机（order = 1..6）已将距离矩写入 mip 0，
        // 主相机（order = 10）采样前对整个 Cubemap 生成 mip 链以实现 VSM 软阴影过滤（G-04）
        if (mMipCount > 1u)
        {
            mDistanceCube->generateMips();
        }

        ++mSyncCount;
    }

    //--------------------------------------------------------------------------
    // PointLightOrbitBehaviour
    //--------------------------------------------------------------------------

    PointLightOrbitBehaviour::PointLightOrbitBehaviour(const UUID &uuid)
        : Behaviour(uuid)
    {
    }

    //--------------------------------------------------------------------------

    void PointLightOrbitBehaviour::onAwake()
    {
        syncLightState();
    }

    //--------------------------------------------------------------------------

    void PointLightOrbitBehaviour::onUpdate()
    {
        // Time::deltaTime() 单位为毫秒；在 onUpdate() 阶段更新 PointLightRig，
        // 确保随后的 ForwardRenderPipeline::cull() 拿到本帧最新光源与 6 面相机位姿
        const Real dt = std::min<Real>(static_cast<Real>(Time::deltaTime()) * 0.001f, 0.1f);
        mElapsed += dt;

        const Real a = mElapsed * 0.6f;
        mLightPos = Vector3(2.6f * std::cos(a), 2.4f + 0.9f * std::sin(a * 1.7f), 2.6f * std::sin(a));

        syncLightState();
    }

    //--------------------------------------------------------------------------

    void PointLightOrbitBehaviour::syncLightState()
    {
        if (mLightRig != nullptr)
        {
            mLightRig->setPosition(mLightPos);
        }

        const Vector4 lightPosRange(mLightPos.x(), mLightPos.y(), mLightPos.z(), mLightRange);
        if (mShadowMat != nullptr)
        {
            mShadowMat->setVector("gLightPosRange", lightPosRange);
        }
        if (mSceneMat != nullptr)
        {
            mSceneMat->setVector("gLightPosRange", lightPosRange);
            mSceneMat->setVector("gShadowParams",
                Vector4(mShadowMip, 0.00002f, 0.3f, mShadowEnabled ? 1.0f : 0.0f));
        }
    }
}
