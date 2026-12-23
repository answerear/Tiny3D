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

#ifndef __POINT_LIGHT_SHADOW_APP_H__
#define __POINT_LIGHT_SHADOW_APP_H__


#include "../Common/SampleApp.h"
#include "PointLightShadowBehaviour.h"


/**
 * \brief 环绕点光源全向 VSM 软阴影可视化验证 Sample（G-03 Cubemap 按面渲染 + G-04 generateMips）
 * \remarks
 *   1. 使用标准引擎 Scene + Mesh(双 SubMesh) + Geometry + Material + 多 Camera + ForwardRenderPipeline；
 *   2. 6 台阴影面相机（order = -10..-5）挂在 PointLightRig 节点下，渲染 kShadowLayerMask 层房间几何到
 *      512² 浮点距离矩 Cube RenderTexture（G-03）；
 *   3. 主相机（order = 0）通过 PointLightShadowSyncBehaviour::onPreRender 触发 mDistanceCube->generateMips()（G-04），
 *      再以 VSM 材质渲染 kSceneLayerMask 层房间与发光点光源小球；
 *   4. 第 2 帧对 mDistanceCube mip 0 与 mip 2 做一次只读 map/unmap 校验，核验距离矩与 mip 生成结果。
 */
class PointLightShadowApp : public SampleWindowApp
{
public:
    PointLightShadowApp();
    ~PointLightShadowApp() override;

protected:  /// from Tiny3D::Application
    TResult applicationDidFinishLaunching(int32_t argc, char *argv[]) override;
    void applicationWillTerminate() override;
    void onRender() override;
    void onPostRender() override;

private:
    struct Vertex
    {
        Tiny3D::Vector3 position {};
        Tiny3D::Vector3 normal {};
        Tiny3D::Vector3 color {};
    };

    static constexpr uint32_t kShadowLayerMask = (1u << 0);
    static constexpr uint32_t kSceneLayerMask  = (1u << 1);
    static constexpr uint32_t kShadowSize      = 512u;
    static constexpr Tiny3D::Real kLightRange  = 16.0f;
    static constexpr Tiny3D::Real kShadowNear  = 0.05f;
    static constexpr Tiny3D::Real kShadowMip   = 1.5f;

    void setupShadowCubeTextures();
    void setupShadersAndMaterials();
    Tiny3D::MeshPtr buildRoomMesh() const;
    Tiny3D::MeshPtr buildMarkerMesh() const;
    void buildSceneObjects(Tiny3D::Transform3D *root);
    void buildCameras(Tiny3D::Transform3D *root);

    void enqueueDistanceCubeReadback();
    void verifyDistanceCubeReadback();

    Tiny3D::ShaderPtr                           mShadowShader {nullptr};
    Tiny3D::ShaderPtr                           mLitRoomShader {nullptr};
    Tiny3D::ShaderPtr                           mLightMarkerShader {nullptr};
    Tiny3D::ShaderPtr                           mFallbackShader {nullptr};

    Tiny3D::MaterialPtr                         mRoomShadowMat {nullptr};
    Tiny3D::MaterialPtr                         mRoomSceneMat {nullptr};
    Tiny3D::MaterialPtr                         mLightMarkerMat {nullptr};
    std::vector<Tiny3D::MaterialPtr>            mMaterials;

    Tiny3D::RenderTexturePtr                    mDistanceCube {nullptr};
    Tiny3D::RenderTexturePtr                    mDepthCube {nullptr};
    std::array<Tiny3D::RenderTargetPtr, 6>      mFaceTargets {};
    Tiny3D::PixelFormat                         mDistanceFormat {Tiny3D::PixelFormat::E_PF_UNKNOWN};
    uint32_t                                    mDistanceMipCount {1};
    bool                                        mShadowEnabled {false};

    Tiny3D::Transform3DPtr                      mLightRig {nullptr};
    Tiny3D::PointLightShadowSyncBehaviour      *mSyncBehaviour {nullptr};
    Tiny3D::PointLightOrbitBehaviour           *mOrbitBehaviour {nullptr};

    // 第 2 帧补充只读校验句柄（mip 0 与 mip 2）
    uint32_t                                    mFrameCount {0};
    bool                                        mReadbackEnqueued {false};
    bool                                        mReadbackCompleted {false};
    Tiny3D::ReadbackHandle                      mMip0Handle {};
    Tiny3D::ReadbackHandle                      mMip2Handle {};
};


#endif  /*__POINT_LIGHT_SHADOW_APP_H__*/
