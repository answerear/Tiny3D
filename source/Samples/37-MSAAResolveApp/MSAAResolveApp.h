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

#ifndef __MSAA_RESOLVE_APP_H__
#define __MSAA_RESOLVE_APP_H__

#include "../Common/SampleApp.h"
#include "MSAAResolveBehaviour.h"

#include <map>
#include <vector>

class MSAAResolveApp : public SampleWindowApp
{
public:
    MSAAResolveApp();
    ~MSAAResolveApp() override;

protected:
    TResult applicationDidFinishLaunching(int32_t argc, char *argv[]) override;
    void applicationWillTerminate() override;

private:
    enum class ShapeKind : uint32_t
    {
        kUnitBox = 0,
        kUnitQuad,
    };

    struct SimpleVertex
    {
        Tiny3D::Vector3 pos;
        Tiny3D::Vector3 normal;
        Tiny3D::Vector2 uv;
    };

    struct VerifyStats
    {
        uint32_t pass {0};
        uint32_t fail {0};
        uint32_t skip {0};
    };

    static constexpr uint32_t kAllLayerMasks        = 0xFFFFFFFFu;
    static constexpr uint32_t kControlRoomLayerMask = 1u << 0;  ///< 广播导播室与高架/台面监视器
    static constexpr uint32_t kStudioMainLayerMask  = 1u << 1;  ///< 虚拟演播厅主舞台（高对比旋转星轨雕塑）
    static constexpr uint32_t kStudioPass2LayerMask = 1u << 2;  ///< 同帧再写 2 暖橙特写舞台
    static constexpr uint32_t kDirectCopyPass1Mask  = 1u << 3;  ///< 全屏直采读 1 专用平面
    static constexpr uint32_t kDirectCopyPass2Mask  = 1u << 4;  ///< 全屏直采读 2 专用平面
    static constexpr uint32_t kVerifyDirectOutMask  = 1u << 5;  ///< 验证：纯材质直采 mStudioMSAA4xRT 输出
    static constexpr uint32_t kVerifyAltCopyMask    = 1u << 6;  ///< 验证：帧间交替色直采输出
    static constexpr uint32_t kVerifyResizeCopyMask = 1u << 7;  ///< 验证：Resize 后 4x MSAA 直采输出

    static constexpr uint32_t kMainFeedW = 512u;
    static constexpr uint32_t kMainFeedH = 320u;
    static constexpr uint32_t kDynFeedW  = 256u;
    static constexpr uint32_t kDynFeedH  = 160u;
    static constexpr uint32_t kVerifyW   = 64u;
    static constexpr uint32_t kVerifyH   = 64u;

    Tiny3D::MeshPtr getOrCreateMesh(ShapeKind shape, const Tiny3D::UUID &matUUID, const String &tag);
    Tiny3D::MaterialPtr createSurfaceMaterial(const String &name, const Tiny3D::ColorRGBA &albedo,
        Tiny3D::Real patternMode = 0.0f, Tiny3D::Real emissiveBoost = 0.0f, bool enableMS = true);
    Tiny3D::MaterialPtr createMonitorMaterial(const String &name,
        const Tiny3D::RenderTexturePtr &feedRT, const Tiny3D::ColorRGB &accentColor);
    Tiny3D::MaterialPtr createDirectCopyMaterial(const String &name,
        const Tiny3D::RenderTexturePtr &srcRT);

    Tiny3D::Transform3DPtr spawnMeshObject(Tiny3D::Transform3D *parent, const String &name,
        ShapeKind shape, const Tiny3D::MaterialPtr &mat,
        const Tiny3D::Vector3 &pos, const Tiny3D::Vector3 &scale,
        const Tiny3D::Vector3 &eulerDeg = Tiny3D::Vector3::ZERO,
        uint32_t layerMask = kControlRoomLayerMask);

    Tiny3D::RenderTexturePtr createColorRT(const String &name, uint32_t w, uint32_t h,
        uint32_t sampleCount, uint32_t cpuAccess);
    Tiny3D::RenderTexturePtr createDepthRT(const String &name, uint32_t w, uint32_t h,
        uint32_t sampleCount);

    void createOffscreenResources();
    void buildVirtualStudios(Tiny3D::Transform3D *root);
    void buildControlRoom(Tiny3D::Transform3D *root);
    void buildFullscreenProxyPlanes(Tiny3D::Transform3D *root);
    void setupCameras(Tiny3D::Transform3D *root);

    void scheduleVerifyReadbacksStage1();
    void scheduleVerifyReadbacksStage2();
    void runSelfChecks();

    Tiny3D::ScenePtr                            mScene;
    Tiny3D::ShaderPtr                           mSurfaceShaderMS;
    Tiny3D::ShaderPtr                           mSurfaceShader1x;
    Tiny3D::ShaderPtr                           mMonitorShader;
    Tiny3D::ShaderPtr                           mDirectCopyShader;

    std::map<String, Tiny3D::MeshPtr>           mMeshCache;
    std::vector<Tiny3D::MeshPtr>                mCreatedMeshes;
    std::vector<Tiny3D::MaterialPtr>            mCreatedMaterials;
    Tiny3D::MSAAResolveStudioBehaviour         *mStudioBehaviour {nullptr};

    // 三联大屏离屏资源
    // 左屏：纯材质直采 mStudioMSAA4xRT（自始至终不传给任何 blit！）
    Tiny3D::RenderTexturePtr                    mStudioMSAA4xRT;
    Tiny3D::RenderTexturePtr                    mStudioMSAA4xDepthRT;
    Tiny3D::RenderTargetPtr                     mStudioMSAA4xTarget;

    // 中屏：同机位 4x MSAA 显式 T3D_GRAPHICS.blit 对照
    Tiny3D::RenderTexturePtr                    mStudioMSAA4xBlitSrcRT;
    Tiny3D::RenderTexturePtr                    mStudioMSAA4xBlitDepthRT;
    Tiny3D::RenderTargetPtr                     mStudioMSAA4xBlitTarget;
    Tiny3D::RenderTexturePtr                    mExplicitBlitRT;

    // 右屏：同机位 1x 单采样对照
    Tiny3D::RenderTexturePtr                    mStudioSingle1xRT;
    Tiny3D::RenderTexturePtr                    mStudioSingle1xDepthRT;
    Tiny3D::RenderTargetPtr                     mStudioSingle1xTarget;

    // 下排双联小屏：同帧共享同一张 4x MSAA RT 执行「写 1 -> 读 1 -> 再写 2 -> 再读 2」
    Tiny3D::RenderTexturePtr                    mSharedDynamic4xRT;
    Tiny3D::RenderTexturePtr                    mSharedDynamic4xDepthRT;
    Tiny3D::RenderTargetPtr                     mSharedDynamic4xTarget;
    Tiny3D::RenderTexturePtr                    mPreviewPass1RT;
    Tiny3D::RenderTargetPtr                     mPreviewPass1Target;
    Tiny3D::RenderTexturePtr                    mPreviewPass2RT;
    Tiny3D::RenderTargetPtr                     mPreviewPass2Target;

    // 纯 Core 门面验证用离屏 RT
    Tiny3D::RenderTexturePtr                    mVerifyDirectOutRT;
    Tiny3D::RenderTargetPtr                     mVerifyDirectOutTarget;

    // 帧间交替颜色直采验证（无 blit，验证无 1 帧滞后）
    Tiny3D::RenderTexturePtr                    mVerifyAlt4xRT;
    Tiny3D::RenderTargetPtr                     mVerifyAlt4xTarget;
    Tiny3D::RenderTexturePtr                    mVerifyAltOutART;
    Tiny3D::RenderTargetPtr                     mVerifyAltOutATarget;
    Tiny3D::RenderTexturePtr                    mVerifyAltOutBRT;
    Tiny3D::RenderTargetPtr                     mVerifyAltOutBTarget;

    // Resize 4x MSAA RT 后直采验证
    Tiny3D::RenderTexturePtr                    mVerifyResize4xRT;
    Tiny3D::RenderTargetPtr                     mVerifyResize4xTarget;
    Tiny3D::RenderTexturePtr                    mVerifyResizeOutRT;
    Tiny3D::RenderTargetPtr                     mVerifyResizeOutTarget;

    // 相机引用
    Tiny3D::Camera                             *mMainCamera {nullptr};
    Tiny3D::Camera                             *mVerifyDirectOutCam {nullptr};
    Tiny3D::Camera                             *mVerifyAltWriteCam {nullptr};
    Tiny3D::Camera                             *mVerifyAltReadCam {nullptr};
    Tiny3D::Camera                             *mVerifyResizeWriteCam {nullptr};
    Tiny3D::Camera                             *mVerifyResizeReadCam {nullptr};

    // 读回句柄
    Tiny3D::ReadbackHandle                      mHVerifyDirect;
    Tiny3D::ReadbackHandle                      mHVerifyExplicit;
    Tiny3D::ReadbackHandle                      mHVerifyPass1;
    Tiny3D::ReadbackHandle                      mHVerifyPass2;
    Tiny3D::ReadbackHandle                      mHVerifyStudio4x;
    Tiny3D::ReadbackHandle                      mHVerifyStudio1x;
    Tiny3D::ReadbackHandle                      mHVerifyAltA;
    Tiny3D::ReadbackHandle                      mHVerifyAltB;
    Tiny3D::ReadbackHandle                      mHVerifyResize;

    uint32_t                                    mActiveSampleCount {4};
    uint32_t                                    mFrameIndex {0};
    uint32_t                                    mVerifyStage {0};
    bool                                        mShaderDegraded {false};
    bool                                        mResizeSucceeded {false};
};

#endif  /*__MSAA_RESOLVE_APP_H__*/
