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

#ifndef __SOFT_PARTICLE_BEHAVIOUR_H__
#define __SOFT_PARTICLE_BEHAVIOUR_H__


#include <Tiny3D.h>


namespace Tiny3D
{
    /**
     * \brief 篝火夜间营地轨道相机与软粒子模拟控制器（纯引擎 Behaviour，无任何 RHI 直调）
     * \remarks
     *   在 onUpdate() 中完成烟雾/火焰物理模拟、烟雾按相机距离从远到近排序、通过 Mesh::updateVertexData
     *   与 SubMesh::setActiveVertexCount 更新两份动态粒子网格，并同步 OpaqueCamera / ParticleCamera
     *   位姿与材质动态参数（火光闪烁、雾效相机位置、Standard-Z / Reversed-Z 软粒子深度线性化参数）。
     */
    TCLASS()
    class SoftParticleBehaviour : public Behaviour
    {
        TRTTI_ENABLE(Behaviour)
        TRTTI_FRIEND

    public:
        struct SceneVertex
        {
            Vector3 position;
            Vector3 normal;
            Vector3 color;
        };

        struct ParticleVertex
        {
            Vector3 position;
            float color[4];
            /// xy - corner uv, z - soft fade distance
            Vector3 params;
        };

        static constexpr uint32_t kSmokeCount = 150;
        static constexpr uint32_t kFireCount = 80;
        static constexpr uint32_t kSmokeVertexCount = kSmokeCount * 6;
        static constexpr uint32_t kFireVertexCount = kFireCount * 6;

        static const ColorRGBA kSkyColor;
        static const Vector3 kFireLightPos;
        static constexpr Real kFireLightRange = 12.0f;
        static const Vector3 kMoonDir;
        static const Vector3 kMoonColor;
        static const Vector3 kAmbientColor;
        static constexpr Real kFogDensity = 0.035f;

        /// 生成静态夜间营地（地面、帐篷、近远松树、石圈木柴、余烬、木凳）的三角形顶点数组
        static void buildCamp(TArray<SceneVertex> &vertices);

        ~SoftParticleBehaviour() override = default;

        void setCameras(CameraPtr opaqueCamera, CameraPtr particleCamera);
        void setCampMaterial(MaterialPtr campMaterial);
        void setSmokeObjects(MeshPtr smokeMesh, SubMesh *smokeSubMesh, MaterialPtr smokeMaterial);
        void setFireObjects(MeshPtr fireMesh, SubMesh *fireSubMesh, MaterialPtr fireMaterial);
        void setSoftParticlesSupported(bool supported);
        void setSoftParticlesEnabled(bool enabled);
        bool isSoftParticlesEnabled() const { return mSoftParticlesEnabled; }

        /// 立即同步当前相机位姿、动态粒子顶点与材质参数（用于初始化完成后立刻填充首帧数据）
        void syncFrameState();

    protected:
        SoftParticleBehaviour() = default;
        explicit SoftParticleBehaviour(const UUID &uuid);

        void onAwake() override;
        void onUpdate() override;
        void onDestroy() override;

    private:
        struct Particle
        {
            Vector3 position;
            Vector3 velocity;
            Real age {0.0f};
            Real life {1.0f};
            Real seed {0.0f};
        };

        Real random();
        void respawnSmoke(Particle &p);
        void respawnFire(Particle &p);
        void simulate(Real dt);
        Vector3 fireLightColor() const;
        void updateCameraOrbit();
        void uploadDynamicParticles();
        void updateMaterialParams();

        CameraPtr mOpaqueCamera {nullptr};
        CameraPtr mParticleCamera {nullptr};

        MaterialPtr mCampMaterial {nullptr};
        MeshPtr mSmokeMesh {nullptr};
        SubMesh *mSmokeSubMesh {nullptr};
        MaterialPtr mSmokeMaterial {nullptr};
        MeshPtr mFireMesh {nullptr};
        SubMesh *mFireSubMesh {nullptr};
        MaterialPtr mFireMaterial {nullptr};

        TArray<Particle> mSmoke;
        TArray<Particle> mFire;
        TArray<ParticleVertex> mSmokeVertices;
        TArray<ParticleVertex> mFireVertices;

        bool mSoftParticlesSupported {false};
        bool mSoftParticlesEnabled {false};
        bool mPaused {false};

        Real mElapsed {0.0f};
        Real mSimTime {0.0f};
        uint32_t mRandomState {0x2545F491u};
        Vector3 mEye {6.0f, 2.0f, -4.0f};
        Vector3 mTarget {0.5f, 1.2f, 0.5f};
        Vector3 mWind {0.7f, 0.0f, 0.3f};
        Real mFlicker {1.0f};
    };

    T3D_DECLARE_SMART_PTR(SoftParticleBehaviour);
}


#endif  /*__SOFT_PARTICLE_BEHAVIOUR_H__*/
