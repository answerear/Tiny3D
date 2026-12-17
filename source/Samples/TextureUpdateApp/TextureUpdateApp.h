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

#ifndef __TEXTURE_UPDATE_APP_H__
#define __TEXTURE_UPDATE_APP_H__


#include "../Common/SampleApp.h"
#include "TextureUpdateBehaviour.h"

#include <vector>


/**
 * \brief G-15 纹理动态更新引擎层可视化验证 Sample
 * \remarks
 *   1. 构建 6 个动态展台的室内展厅，全部由 ForwardRenderPipeline + Material + Geometry 驱动；
 *   2. 禁止主动调用任何 RHIContext API，能力查询走 T3D_AGENT.getRenderCapabilities()；
 *   3. 启动第 2 帧在 onRender/onPostRender 执行一次非阻塞引擎层读回与负向自检（承接原 TextureApp 读回冒烟）。
 */
class TextureUpdateApp : public SampleWindowApp
{
public:
    TextureUpdateApp();
    ~TextureUpdateApp() override;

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

    void buildCamera(Tiny3D::Transform3D *root);
    void buildGalleryFloor(Tiny3D::Transform3D *root);
    void buildBooths(Tiny3D::Transform3D *root);
    void buildReadbackSmokeTextures();

    Tiny3D::Transform3DPtr createBoothPedestal(Tiny3D::Transform3D *root, const String &name,
        const Tiny3D::Vector3 &pos, Tiny3D::Real yawRad, const Tiny3D::Vector3 &accentColor);

    Tiny3D::MaterialPtr createSolidMaterial(const String &name, const Tiny3D::Vector3 &tint, bool gridFloor = false);
    Tiny3D::MaterialPtr createTexturedMaterial(const String &name, Tiny3D::Shader *shader,
        Tiny3D::Texture *tex, const Tiny3D::Vector4 &params, const Tiny3D::Vector4 &tint = Tiny3D::Vector4(1, 1, 1, 1));

    Tiny3D::MeshPtr buildBoxMesh(const String &name, const Tiny3D::UUID &matUUID, const Tiny3D::Vector3 &halfExtents);
    Tiny3D::MeshPtr buildQuadMesh(const String &name, const Tiny3D::UUID &matUUID, Tiny3D::Real width, Tiny3D::Real height, bool horizontal = false);
    Tiny3D::MeshPtr buildSphereMesh(const String &name, const Tiny3D::UUID &matUUID, Tiny3D::Real radius, uint32_t stacks = 20, uint32_t slices = 32);
    Tiny3D::MeshPtr createMeshFromData(const String &name, const Tiny3D::UUID &matUUID,
        const std::vector<Vertex> &verts, const std::vector<uint16_t> &indices);
    void attachMesh(Tiny3D::Transform3D *parent, const String &name, const Tiny3D::Vector3 &localPos,
        Tiny3D::Mesh *mesh, const std::vector<Vertex> &verts);

    void runNegativeEngineChecks();
    void enqueueReadbacks();
    void verifyReadbacks();

    Tiny3D::ShaderPtr               mSolidShader {nullptr};
    Tiny3D::ShaderPtr               mTex2DShader {nullptr};
    Tiny3D::ShaderPtr               mTex2DArrayShader {nullptr};
    Tiny3D::ShaderPtr               mTex3DShader {nullptr};
    Tiny3D::ShaderPtr               mTexCubeShader {nullptr};

    Tiny3D::TextureUpdateBehaviour *mBehaviour {nullptr};

    // 6 个展台纹理
    Tiny3D::Texture2DPtr            mBooth1Tex {nullptr};
    Tiny3D::Texture2DPtr            mBooth1ReadbackDst {nullptr}; ///< 用于 Booth1 kDynamic -> blitTo -> map 校验
    Tiny3D::Texture2DPtr            mBooth2Tex {nullptr};
    Tiny3D::Texture2DPtr            mBooth3Tex {nullptr};
    Tiny3D::Texture2DArrayPtr       mBooth4Tex {nullptr};
    Tiny3D::Texture3DPtr            mBooth5Tex {nullptr};
    Tiny3D::CubemapPtr              mBooth6Tex {nullptr};

    // 承接原 TextureApp 读回冒烟与引擎层负向对照纹理
    Tiny3D::Texture2DPtr            mSmokeReadbackTex {nullptr};
    Tiny3D::Texture2DPtr            mSmokeDeniedTex {nullptr};
    Tiny3D::Texture2DPtr            mImmutableTex {nullptr};
    std::vector<uint8_t>            mSmokeExpected;

    // 读回票据（仅在第 2 帧执行一次）
    uint32_t                        mFrameCount {0};
    bool                            mChecksEnqueued {false};
    bool                            mChecksCompleted {false};
    uint32_t                        mPassCount {0};
    uint32_t                        mFailCount {0};
    uint32_t                        mSkipCount {0};

    Tiny3D::ReadbackHandle          mSmokeHandle {};
    Tiny3D::ReadbackHandle          mBooth1Handle {};
    Tiny3D::ReadbackHandle          mBooth2Mip0Handle {};
    Tiny3D::ReadbackHandle          mBooth2Mip1Handle {};
    Tiny3D::ReadbackHandle          mBooth3Mip0Handle {};
    Tiny3D::ReadbackHandle          mBooth3Mip1Handle {};
    Tiny3D::ReadbackHandle          mBooth4Slice0Handle {};
    Tiny3D::ReadbackHandle          mBooth4Slice1Handle {};
    Tiny3D::ReadbackHandle          mBooth4Slice2Mip1Handle {};
    Tiny3D::ReadbackHandle          mBooth5Handle {};
    Tiny3D::ReadbackHandle          mBooth6Face4Handle {};
    Tiny3D::ReadbackHandle          mBooth6Face2Mip1Handle {};

    // 防止在运行期间被提前回收的材质集合
    TArray<Tiny3D::MaterialPtr> mMaterials;
};


#endif  /*__TEXTURE_UPDATE_APP_H__*/
