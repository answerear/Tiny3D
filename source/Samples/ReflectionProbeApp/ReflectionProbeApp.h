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

#ifndef __REFLECTION_PROBE_APP_H__
#define __REFLECTION_PROBE_APP_H__


#include "../Common/SampleApp.h"
#include "ReflectionProbeBehaviour.h"

#include <array>
#include <vector>


/**
 * \brief G-14 Cubemap 带缩放 blit（联动 G-02 / G-03 / G-04）可视化验证 Sample —— 汽车展厅
 * \remarks
 *   1. 展厅中央为缓慢旋转的转台与程序化跑车，四周陈列镀铬、拉丝铝、磨砂金属展品，四面色墙与移动灯箱构成清晰可辨的环境；
 *   2. 展台中心布设实时反射探针：6 台面相机将展厅（仅墙面/地板/灯箱层）渲染到 256² Cube RenderTexture（G-03），
 *      generateMips 生成粗糙度模糊链（G-04），再通过 Texture::blitTo 整张 6 面缩放拷贝到 16² 漫反射环境 Cube（G-14）；
 *   3. 车漆与金属展品使用 sRGB 基础色贴图（G-02）、按粗糙度采样环境 Cube mip，并用低分辨率环境 Cube 提供车身暗部环境光；
 *   4. 启动第 3 帧在 onRender / onPostRender 发起一次补充读回与负向自检，核验 6 面缩放 blit、单面缩放、跨格式与越界拒绝。
 */
class ReflectionProbeApp : public SampleWindowApp
{
public:
    ReflectionProbeApp();
    ~ReflectionProbeApp() override;

protected:
    TResult applicationDidFinishLaunching(int32_t argc, char *argv[]) override;
    void applicationWillTerminate() override;
    void onRender() override;
    void onPostRender() override;

private:
    struct Vertex
    {
        Tiny3D::Vector3 position {};
        Tiny3D::Vector3 normal {};
        Tiny3D::Vector2 uv {};
    };

    static constexpr uint32_t kShowroomLayerMask = (1u << 0);
    static constexpr uint32_t kExhibitLayerMask  = (1u << 1);
    static constexpr uint32_t kProbeSize         = 256u;
    static constexpr uint32_t kIrradSize         = 16u;

    void setupProbeTextures();
    void buildCameras(Tiny3D::Transform3D *root);
    void buildShowroom(Tiny3D::Transform3D *root);
    void buildTurntableAndCar(Tiny3D::Transform3D *root);
    void buildMetalExhibits(Tiny3D::Transform3D *root);
    void buildSelfCheckResources();

    Tiny3D::Texture2DPtr createSolidSRGBTexture(const String &name, uint8_t r, uint8_t g, uint8_t b, bool striped = false);
    Tiny3D::MaterialPtr createShowroomMaterial(const String &name, const Tiny3D::Vector4 &params,
        const Tiny3D::Vector3 &baseColor, const Tiny3D::Vector3 &accentColor);
    Tiny3D::MaterialPtr createReflectiveMaterial(const String &name, Tiny3D::Texture2D *albedoTex,
        Tiny3D::Real roughness, Tiny3D::Real metallic, Tiny3D::Real diffuseEnvWeight,
        const Tiny3D::Vector3 &baseTint = Tiny3D::Vector3(1.0f, 1.0f, 1.0f));

    Tiny3D::MeshPtr createMeshFromData(const String &name, const Tiny3D::UUID &matUUID,
        const std::vector<Vertex> &verts, const std::vector<uint16_t> &indices);
    Tiny3D::MeshPtr buildBoxMesh(const String &name, const Tiny3D::UUID &matUUID, const Tiny3D::Vector3 &halfExtents, bool inward = false);
    Tiny3D::MeshPtr buildCylinderMesh(const String &name, const Tiny3D::UUID &matUUID, Tiny3D::Real radius, Tiny3D::Real height, uint32_t slices = 36);
    Tiny3D::MeshPtr buildSphereMesh(const String &name, const Tiny3D::UUID &matUUID, Tiny3D::Real radius, uint32_t stacks = 24, uint32_t slices = 36);
    Tiny3D::MeshPtr buildTorusMesh(const String &name, const Tiny3D::UUID &matUUID, Tiny3D::Real majorR, Tiny3D::Real minorR, uint32_t segU = 36, uint32_t segV = 20);
    Tiny3D::MeshPtr buildRoundedCarBodyMesh(const String &name, const Tiny3D::UUID &matUUID);

    Tiny3D::Transform3DPtr attachMesh(Tiny3D::Transform3D *parent, const String &name, const Tiny3D::Vector3 &localPos,
        Tiny3D::Mesh *mesh, const std::vector<Vertex> &verts, uint32_t cameraMask,
        const Tiny3D::Quaternion &rot = Tiny3D::Quaternion::IDENTITY);

    void runSelfCheckBlitsAndReadbacks();
    void verifySelfCheckReadbacks();

    Tiny3D::ShaderPtr                           mShowroomShader {nullptr};
    Tiny3D::ShaderPtr                           mReflectiveShader {nullptr};
    Tiny3D::ShaderPtr                           mFallbackShader {nullptr};

    Tiny3D::RenderTexturePtr                    mProbeEnvCube {nullptr};
    Tiny3D::RenderTexturePtr                    mProbeDepthCube {nullptr};
    Tiny3D::RenderTexturePtr                    mProbeIrradCube {nullptr};
    std::array<Tiny3D::RenderTargetPtr, 6>      mProbeFaceRTs {};
    uint32_t                                    mProbeMipCount {1};
    bool                                        mProbeEnabled {false};

    Tiny3D::ReflectionProbeSyncBehaviour       *mSyncBehaviour {nullptr};
    Tiny3D::ReflectionProbeShowroomBehaviour   *mShowroomBehaviour {nullptr};

    std::vector<Tiny3D::MaterialPtr>            mMaterials;
    std::vector<Tiny3D::Texture2DPtr>           mSRGBTextures;

    // 补充读回与负向自检专用 Cubemap 资源（仅第 3 帧触发一次）
    Tiny3D::CubemapPtr                          mCheckSrcCube {nullptr};      ///< 64² 6 色源 Cubemap（每面唯一颜色）
    Tiny3D::RenderTexturePtr                    mCheckScaledCube {nullptr};   ///< 16² 整张 6 面缩放目标（RGBA8）
    Tiny3D::RenderTexturePtr                    mCheckSingleFaceCube {nullptr}; ///< 8² 单面指定 blit 目标（RGBA8）
    Tiny3D::RenderTexturePtr                    mCheckCrossFmtCube {nullptr}; ///< 16² 跨格式缩放目标（RGBA16F）
    Tiny3D::CubemapPtr                          mCheckImmutableCube {nullptr}; ///< 负向：kImmutable 目标拒绝

    uint32_t                                    mFrameCount {0};
    bool                                        mSelfCheckEnqueued {false};
    bool                                        mSelfCheckCompleted {false};
    uint32_t                                    mPassCount {0};
    uint32_t                                    mFailCount {0};
    uint32_t                                    mSkipCount {0};

    std::array<Tiny3D::ReadbackHandle, 6>       mIrradFaceHandles {};
    std::array<Tiny3D::ReadbackHandle, 6>       mScaledFaceHandles {};
    Tiny3D::ReadbackHandle                      mSingleFaceHandle {};
    Tiny3D::ReadbackHandle                      mSingleFaceUntouchedHandle {};
    std::array<Tiny3D::ReadbackHandle, 6>       mCrossFmtFaceHandles {};
};


#endif  /*__REFLECTION_PROBE_APP_H__*/
