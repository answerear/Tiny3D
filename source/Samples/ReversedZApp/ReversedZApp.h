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

#ifndef __REVERSED_Z_APP_H__
#define __REVERSED_Z_APP_H__

#include "../Common/SampleApp.h"
#include "ReversedZBehaviour.h"

#include <map>
#include <vector>

using namespace Tiny3D;

/**
 * \brief G-18 独立可视化验证 Sample：高空海峡大桥与远山航空观测站（Reversed-Z）
 * \remarks 全程由 Core 门面驱动（Camera::setUseReversedZ + ForwardRenderPipeline +
 *          RenderTexture + RenderTarget + Skybox + DirectionalLight + FrustumBound）。
 *          - 主相机开启 Reversed-Z（near = 0.05m, far = 50000m，1,000,000:1 超大近远比，自动选用浮点深度）；
 *          - 观测站高架双联实时望远巨幕同帧对比左屏 Standard-Z (D24) vs 右屏 Reversed-Z (D32F) 瞄准 3.5km 空港跑道标线与摩天大楼幕墙；
 *          - 并在第 3~6 帧按需渲染与异步读回执行 9 项 Reversed-Z 数学、视锥剔除、清屏与 3500m 远距双板 GPU 读回对比自检。
 */
class ReversedZApp : public SampleWindowApp
{
public:
    ReversedZApp();
    ~ReversedZApp() override;

protected:
    TResult applicationDidFinishLaunching(int32_t argc, char *argv[]) override;
    void applicationWillTerminate() override;

private:
    enum class ShapeKind : uint32_t
    {
        kUnitBox = 0,
        kUnitQuad,
        kMountainPeak,
    };

    struct SimpleVertex
    {
        Vector3 position;
        Vector3 normal;
        Vector2 uv;
    };

    struct VerifyStats
    {
        uint32_t pass {0};
        uint32_t fail {0};
        uint32_t skip {0};
    };

    bool buildShaders();
    void buildRenderTargets();
    void buildStraitScene(Transform3D *root);
    void buildVerifyLayerScene(Transform3D *root);
    void buildCamerasAndLight(Transform3D *root);
    void scheduleVerifyReadbacks();
    void runSelfChecks();

    MeshPtr getOrCreateMesh(ShapeKind shape, const Tiny3D::UUID &matUUID, const String &tag);
    MaterialPtr createSurfaceMaterial(const String &name, const ColorRGBA &albedo,
        Real roughness, Real metallic, Real style, bool doubleSided = false);
    MaterialPtr createBeaconMaterial(const String &name, const ColorRGBA &color, Real intensity);
    MaterialPtr createFlatVerifyMaterial(const String &name, const ColorRGBA &color, bool isBackLayer);
    Transform3DPtr spawnMeshObject(Transform3D *parent, const String &name, ShapeKind shape,
        const MaterialPtr &mat, const Vector3 &pos, const Vector3 &scale,
        const Vector3 &eulerDeg = Vector3::ZERO, uint32_t layerMask = kMainSceneLayerMask);

    static constexpr uint32_t kMainSceneLayerMask   = (1u << 0);
    static constexpr uint32_t kMonitorBoardMask     = (1u << 1);
    static constexpr uint32_t kVerifyLayerMask      = (1u << 2);
    static constexpr uint32_t kAllLayerMasks        = 0xFFFFFFFFu;

    static constexpr uint32_t kTelescopeWidth       = 512u;
    static constexpr uint32_t kTelescopeHeight      = 320u;
    static constexpr uint32_t kVerifyRTSize         = 64u;

    // 着色器
    ShaderPtr                   mSurfaceShader;
    ShaderPtr                   mSurface2SShader;
    ShaderPtr                   mBeaconShader;
    ShaderPtr                   mMonitorShader;
    ShaderPtr                   mSkyboxShader;
    ShaderPtr                   mFlatVerifyFrontShader;
    ShaderPtr                   mFlatVerifyBackShader;
    bool                        mShaderDegraded {false};
    bool                        mSupportsReversedZ {false};
    bool                        mIsGLBackend {false};

    // 相机与控制器
    Camera                     *mMainCamera {nullptr};
    Camera                     *mStdTelescopeCam {nullptr};
    Camera                     *mRevTelescopeCam {nullptr};
    Camera                     *mVerifyRevCam {nullptr};
    Camera                     *mVerifyStdCam {nullptr};
    ReversedZStraitBehaviour   *mStraitBehaviour {nullptr};

    // 双联望远对比巨幕 RT（左 Standard-Z D24，右 Reversed-Z D32F）
    RenderTexturePtr            mStdTeleColorRT;
    RenderTexturePtr            mStdTeleDepthRT;
    RenderTargetPtr             mStdTeleTarget;

    RenderTexturePtr            mRevTeleColorRT;
    RenderTexturePtr            mRevTeleDepthRT;
    RenderTargetPtr             mRevTeleTarget;

    // 读回验证用 64x64 双 RT（Reversed-Z D32F vs Standard-Z D24）
    RenderTexturePtr            mVerifyRevColorRT;
    RenderTexturePtr            mVerifyRevDepthRT;
    RenderTargetPtr             mVerifyRevTarget;

    RenderTexturePtr            mVerifyStdColorRT;
    RenderTexturePtr            mVerifyStdDepthRT;
    RenderTargetPtr             mVerifyStdTarget;

    ReadbackHandle              mHVerifyRev;
    ReadbackHandle              mHVerifyStd;

    MaterialPtr                 mSkyboxMat;
    MaterialPtr                 mLeftMonitorMat;
    MaterialPtr                 mRightMonitorMat;

    std::vector<MaterialPtr>    mCreatedMaterials;
    std::vector<MeshPtr>        mCreatedMeshes;
    std::map<String, MeshPtr>   mMeshCache;

    uint32_t                    mVerifyStage {0};   // 0=待启动, 1=已开验证相机, 2=已调度读回, 3=已完成自检
    uint32_t                    mFrameIndex {0};
};

#endif  /*__REVERSED_Z_APP_H__*/
