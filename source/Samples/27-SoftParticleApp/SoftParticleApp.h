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

#ifndef __SOFT_PARTICLE_APP_H__
#define __SOFT_PARTICLE_APP_H__


#include "../Common/SampleApp.h"


namespace Tiny3D
{
    class SoftParticleBehaviour;
}


/**
 * \brief 夜间篝火营地软粒子示例（完全基于引擎 Scene / Camera / Mesh / Material / ForwardRenderPipeline）
 * \remarks
 *   通过三台标准相机 + 共享 1x 颜色/D24S8 深度纹理验证只读深度模板视图（RenderTarget::setDepthStencilReadOnly）：
 *   1) OpaqueCamera (order 10) 渲染静态夜间营地并写入深度纹理；
 *   2) ParticleCamera (order 20) 绑定只读深度 RenderTarget，同时进行深度测试与 PS 深度采样，
 *      渲染由 Mesh::updateVertexData 驱动的动态烟雾（Alpha）与火焰（Additive）公告板网格；
 *   3) PresentCamera (order 30) 将离屏颜色纹理全屏显示到主窗口。
 *   若活动后端不支持只读深度视图，自动记录 WARNING 并安全退回硬粒子渲染。
 */
class SoftParticleApp : public SampleWindowApp
{
public:
    SoftParticleApp();
    ~SoftParticleApp() override;

protected:  /// from Tiny3D::Application
    TResult applicationDidFinishLaunching(int32_t argc, char *argv[]) override;
    void applicationWillTerminate() override;
    void onPreRender() override;

private:
    bool recreateOffscreenTargets(uint32_t width, uint32_t height);
    void releaseOffscreenTargets();

    Tiny3D::CameraPtr mOpaqueCamera {nullptr};
    Tiny3D::CameraPtr mParticleCamera {nullptr};
    Tiny3D::CameraPtr mPresentCamera {nullptr};

    Tiny3D::RenderTexturePtr mColorTex {nullptr};
    Tiny3D::RenderTexturePtr mDepthTex {nullptr};
    Tiny3D::Texture2DPtr mFallbackDepthTex {nullptr};
    Tiny3D::RenderTargetPtr mOpaqueTarget {nullptr};
    Tiny3D::RenderTargetPtr mParticleTarget {nullptr};

    Tiny3D::MaterialPtr mCampMaterial {nullptr};
    Tiny3D::MaterialPtr mSmokeMaterial {nullptr};
    Tiny3D::MaterialPtr mFireMaterial {nullptr};
    Tiny3D::MaterialPtr mPresentMaterial {nullptr};

    Tiny3D::MeshPtr mCampMesh {nullptr};
    Tiny3D::MeshPtr mSmokeMesh {nullptr};
    Tiny3D::MeshPtr mFireMesh {nullptr};
    Tiny3D::MeshPtr mPresentQuadMesh {nullptr};

    Tiny3D::SoftParticleBehaviour *mBehaviour {nullptr};

    uint32_t mOffscreenWidth {0};
    uint32_t mOffscreenHeight {0};
    uint32_t mOffscreenGen {0};
    bool mSoftParticles {false};
    bool mSceneReady {false};
};


#endif  /*__SOFT_PARTICLE_APP_H__*/
