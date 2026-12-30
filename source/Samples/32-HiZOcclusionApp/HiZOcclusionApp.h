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

#ifndef __HIZ_OCCLUSION_APP_H__
#define __HIZ_OCCLUSION_APP_H__


#include "../Common/SampleApp.h"
#include "HiZOcclusionBehaviour.h"

#include <array>
#include <vector>


using namespace Tiny3D;


class HiZOcclusionApp : public SampleWindowApp
{
public:
    HiZOcclusionApp();
    virtual ~HiZOcclusionApp();

protected:
    TResult applicationDidFinishLaunching(int32_t argc, char *argv[]) override;
    void applicationWillTerminate() override;

private:
    struct Vertex
    {
        Vector3 position;
        Vector3 normal;
        Vector2 uv;
    };

    static constexpr uint32_t kSceneLayerMask   = 1u << 0;  ///< 码头与建筑/无人机主场景层
    static constexpr uint32_t kDepthLayerMask   = 1u << 1;  ///< 前置线性深度代理层
    static constexpr uint32_t kMonitorLayerMask = 1u << 2;  ///< 指挥中心双路大屏（仅主相机可见）
    static constexpr uint32_t kReduceBaseBit    = 4u;       ///< bit 4..15 专供各级全屏归约 Quad 相机
    static constexpr uint32_t kAllLayerMasks    = 0xFFFFFFFFu;

    static constexpr uint32_t kHiZSize          = 256u;
    static constexpr uint32_t kHiZMipCount      = 6u;       ///< 256 -> 128 -> 64 -> 32 -> 16 -> 8
    static constexpr uint32_t kSecCamSize       = 256u;
    static constexpr uint32_t kMonitorW         = 512u;
    static constexpr uint32_t kMonitorH         = 256u;
    static constexpr Real     kDepthNear        = 0.5f;
    static constexpr Real     kDepthFar         = 65.0f;

    void setupHiZAndMonitorTextures();
    void buildCamerasAndHiZPasses(Transform3D *root);
    void buildHarborScene(Transform3D *root);
    void buildSelfCheckResources(Transform3D *root);

    MaterialPtr createHarborMaterial(const String &name, const Vector4 &baseColor,
        Real surfaceType, Real tile);
    MaterialPtr createBeaconMaterial(const String &name, const Vector4 &color);
    MaterialPtr createReduceMaterial(const String &name, Texture *srcTex,
        uint32_t srcMip, uint32_t srcSize, bool isMax);

    MeshPtr createMeshFromData(const String &name, const Tiny3D::UUID &matUUID,
        const Tiny3D::UUID &depthMatUUID,
        const std::vector<Vertex> &verts, const std::vector<uint16_t> &indices);
    MeshPtr buildBoxMesh(const String &name, const Tiny3D::UUID &matUUID,
        const Tiny3D::UUID &depthMatUUID, const Vector3 &halfExtents,
        std::vector<Vertex> &outVerts);
    MeshPtr buildSphereMesh(const String &name, const Tiny3D::UUID &matUUID,
        const Tiny3D::UUID &depthMatUUID, Real radius, uint32_t stacks, uint32_t slices,
        std::vector<Vertex> &outVerts);
    MeshPtr buildCylinderMesh(const String &name, const Tiny3D::UUID &matUUID,
        const Tiny3D::UUID &depthMatUUID, Real radius, Real height, uint32_t slices,
        std::vector<Vertex> &outVerts);
    MeshPtr buildFullscreenQuadMesh(const String &name, const Tiny3D::UUID &matUUID,
        std::vector<Vertex> &outVerts);
    MeshPtr buildMonitorQuadMesh(const String &name, const Tiny3D::UUID &matUUID,
        const Tiny3D::UUID &depthMatUUID, Real halfW, Real halfH,
        std::vector<Vertex> &outVerts);

    Transform3DPtr attachMesh(Transform3D *parent, const String &name, const Vector3 &pos,
        Mesh *mesh, const std::vector<Vertex> &verts, uint32_t cameraMask,
        bool addDepthProxy = false, const Quaternion &rot = Quaternion::IDENTITY);

    void addFullscreenReducePass(Transform3D *root, const String &passName,
        uint32_t order, uint32_t layerMask, RenderTarget *rt, Material *mat,
        std::function<void()> preRenderCb);

    void onFrameTick(uint32_t frameCount);
    void runNegativeAndCopyChecks();
    void scheduleReadbacks();
    void verifyReadbacks();
    void recordCheck(const char *label, bool passed);

    // ---- 着色器 ----
    ShaderPtr                       mLinearDepthShader;
    ShaderPtr                       mHiZReduceHWShader;
    ShaderPtr                       mHiZReduceSWShader;
    ShaderPtr                       mHarborSurfaceShader;
    ShaderPtr                       mDroneBeaconShader;
    ShaderPtr                       mMonitorBoardShader;
    ShaderPtr                       mFallbackShader;

    // ---- 共享材质 ----
    MaterialPtr                     mLinearDepthMat;
    MaterialPtr                     mMonitorMat;
    std::vector<MaterialPtr>        mMaterials;

    // ---- Hi-Z 硬件 Min/Max 金字塔与双路监控纹理 ----
    bool                            mHiZEnabled {false};
    bool                            mUseHardwareMinMax {false};
    bool                            mForceSWReduction {false};
    bool                            mForceFallbackSurface {false};
    RenderTexturePtr                mDepthColorRT;
    RenderTexturePtr                mDepthStencilRT;
    RenderTargetPtr                 mDepthTarget;

    RenderTexturePtr                mHiZMaxSrc;
    RenderTexturePtr                mHiZMaxDst;
    RenderTexturePtr                mHiZMinSrc;
    RenderTexturePtr                mHiZMinDst;
    std::array<RenderTargetPtr, kHiZMipCount> mHiZMaxMipRTs;
    std::array<RenderTargetPtr, kHiZMipCount> mHiZMinMipRTs;

    RenderTexturePtr                mSecWestColor;
    RenderTexturePtr                mSecWestDepth;
    RenderTargetPtr                 mSecWestTarget;
    RenderTexturePtr                mSecEastColor;
    RenderTexturePtr                mSecEastDepth;
    RenderTargetPtr                 mSecEastTarget;
    RenderTexturePtr                mMonitorBoardTex;

    // ---- Behaviour ----
    HiZHarborBehaviour             *mHarborBehaviour {nullptr};

    // ---- 第 3 帧 GPU 读回与负向契约自检资源 ----
    Texture2DPtr                    mCheckPatternTex;
    RenderTexturePtr                mCheckMinSrc;
    RenderTexturePtr                mCheckMaxSrc;
    RenderTexturePtr                mCheckMinOut;
    RenderTexturePtr                mCheckMaxOut;
    RenderTargetPtr                 mCheckMinRT;
    RenderTargetPtr                 mCheckMaxRT;

    Texture2DPtr                    mCopy2DSrc;
    Texture2DPtr                    mCopy2DDst;
    Texture2DPtr                    mCopyMipSrc;
    Texture2DPtr                    mCopyMipDst;
    Texture2DPtr                    mCopySliceSrc;
    Texture2DArrayPtr               mCopyArrayDst;
    CubemapPtr                      mCopyCubeSrc;
    Texture2DPtr                    mCopyCubeFaceDst;
    Texture2DPtr                    mCopyBC3Src;
    Texture2DPtr                    mCopyBC3Dst;
    Texture2DPtr                    mCopyImmutableDst;
    Texture2DPtr                    mCopyFloatDst;

    std::vector<uint8_t>            mExp2DPartial;
    std::vector<uint8_t>            mExpMip0;
    std::vector<uint8_t>            mExpMip1;
    std::vector<uint8_t>            mExpMip2;
    std::vector<uint8_t>            mExpArraySlice0;
    std::vector<uint8_t>            mExpArraySlice1;
    std::vector<uint8_t>            mExpArraySlice2;
    std::vector<uint8_t>            mExpCubeFace4;
    std::vector<uint8_t>            mExpBC3Partial;

    ReadbackHandle                  mHCheckMin;
    ReadbackHandle                  mHCheckMax;
    ReadbackHandle                  mHSceneHiZMax;
    ReadbackHandle                  mHSceneHiZMin;
    ReadbackHandle                  mHCopy2D;
    ReadbackHandle                  mHCopyMip0;
    ReadbackHandle                  mHCopyMip1;
    ReadbackHandle                  mHCopyMip2;
    ReadbackHandle                  mHCopyArrS0;
    ReadbackHandle                  mHCopyArrS1;
    ReadbackHandle                  mHCopyArrS2;
    ReadbackHandle                  mHCopyCubeFace;
    ReadbackHandle                  mHCopyBC3;

    bool                            mChecksScheduled {false};
    bool                            mChecksVerified {false};
    uint32_t                        mPassCount {0};
    uint32_t                        mFailCount {0};
    uint32_t                        mSkipCount {0};
};


#endif /* __HIZ_OCCLUSION_APP_H__ */
