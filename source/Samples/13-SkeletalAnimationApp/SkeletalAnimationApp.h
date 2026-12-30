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

#ifndef __SKELETAL_ANIMATION_APP_H__
#define __SKELETAL_ANIMATION_APP_H__


#include "../Common/SampleApp.h"
#include "../Common/SampleShaders.h"


class SkeletalAnimationApp : public SampleWindowApp
{
public:
    SkeletalAnimationApp();
    ~SkeletalAnimationApp() override;

protected:  /// from Tiny3D::Application
    TResult applicationDidFinishLaunching(int32_t argc, char *argv[]) override;

    void applicationWillTerminate() override;

protected:
    void buildCamera(Tiny3D::Transform3D *parent);
    void buildArm(Tiny3D::Transform3D *parent, const Tiny3D::Vector3 &pos, const Tiny3D::Radian &yAngles);
    void buildPlane(Tiny3D::Transform3D *parent);
    
    Tiny3D::ShaderPtr buildShader(
        const String &name,
        Tiny3D::CommonSampleShader forwardVS,
        Tiny3D::CommonSampleShader shadowVS,
        Tiny3D::CommonSampleShader forwardVS4GPU,
        Tiny3D::CommonSampleShader shadowVS4GPU);
    Tiny3D::PassPtr buildShadowPass(
        Tiny3D::CommonSampleShader vs,
        Tiny3D::CommonSampleShader vs4GPU);
    Tiny3D::PassPtr buildForwardPass(
        Tiny3D::CommonSampleShader vs,
        Tiny3D::CommonSampleShader vs4GPU);
    
    Tiny3D::Texture2DPtr buildArmTexture();
    Tiny3D::MaterialPtr buildArmMaterial(Tiny3D::Shader *shader);
    Tiny3D::MeshPtr buildArmMesh(const Tiny3D::UUID &materialUUID);
    Tiny3D::SkeletonPtr buildArmSkeleton(Tiny3D::Transform3D *parent);
    Tiny3D::SkeletalAnimationPtr buildArmSkeletalAnimation();
    void buildAnimationTracks(const String &name, const Tiny3D::Radian &targetAngle, uint32_t duration, Tiny3D::AnimationTracks &tracks);
    
    Tiny3D::Texture2DPtr buildPlaneTexture();
    Tiny3D::MaterialPtr buildPlaneMaterial(Tiny3D::Shader *shader);
    Tiny3D::MeshPtr buildPlaneMesh(const Tiny3D::UUID &materialUUID);

    void buildAabb(Tiny3D::Mesh *mesh, Tiny3D::SubMesh *submesh, Tiny3D::AabbBound *bound);

    void initMaterialData(Tiny3D::Material *material);

    Tiny3D::SkinnedMeshPtr mCubeMesh {nullptr};
    Tiny3D::MeshPtr mPlaneMesh {nullptr};
    
    Tiny3D::MaterialPtr mCubeMaterial {nullptr};
    Tiny3D::MaterialPtr mPlaneMaterial {nullptr};

    Tiny3D::SkinnedGeometryPtr mArmGeometry {nullptr};
    Tiny3D::ID mPauseResumeTimerID {T3D_INVALID_ID};
    uint32_t mTimerTickCount {0};
    Tiny3D::Quaternion mPausedPalmOrientation {};
};


#endif  /*__SKELETAL_ANIMATION_APP_H__*/
