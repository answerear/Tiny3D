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

#ifndef __TEXTURE_UPDATE_BEHAVIOUR_H__
#define __TEXTURE_UPDATE_BEHAVIOUR_H__


#include "Component/T3DBehaviour.h"
#include "Component/T3DCamera.h"
#include "Component/T3DTransform3D.h"
#include "Resource/T3DMaterial.h"
#include "Resource/T3DTexture.h"

#include <vector>


namespace Tiny3D
{
    /**
     * \brief 编码纯色 4×4 BC3 压缩块（16 字节：8 字节 alpha + 8 字节 RGB565）
     */
    void encodeBC3SolidBlock(uint8_t dst[16], uint8_t r, uint8_t g, uint8_t b, uint8_t a);

    /**
     * \brief 控制 TextureUpdateApp 6 个展台的逐帧动态纹理更新与相机自动巡航
     * \remarks 全程仅通过 Core 层 Texture::update / Material::setVector / Camera::lookAt 驱动，
     *          不主动调用任何 RHIContext API。
     */
    TCLASS()
    class TextureUpdateBehaviour : public Behaviour
    {
        TRTTI_ENABLE(Behaviour)
        TRTTI_FRIEND

    public:
        /// 展台 1：非 32 对齐动态纹理参数
        static constexpr uint32_t kBooth1Width    = 61;
        static constexpr uint32_t kBooth1Height   = 37;
        static constexpr uint32_t kBooth1RowPitch = 300; ///< > 61 * 4 = 244

        /// 展台 2：多 Mip 局部更新 2D 纹理参数
        static constexpr uint32_t kBooth2Width    = 64;
        static constexpr uint32_t kBooth2Height   = 48;
        static constexpr uint32_t kBooth2Mips     = 3;
        static constexpr uint32_t kBooth2PatchW   = 18;
        static constexpr uint32_t kBooth2PatchH   = 12;

        /// 展台 3：BC3 压缩纹理参数
        static constexpr uint32_t kBooth3Size     = 64;
        static constexpr uint32_t kBooth3Mips     = 2;

        /// 展台 4：2D 纹理数组参数
        static constexpr uint32_t kBooth4Size     = 64;
        static constexpr uint32_t kBooth4Layers   = 3;
        static constexpr uint32_t kBooth4Mips     = 2;

        /// 展台 5：3D 体积纹理参数
        static constexpr uint32_t kBooth5Width    = 32;
        static constexpr uint32_t kBooth5Height   = 32;
        static constexpr uint32_t kBooth5Depth    = 16;

        /// 展台 6：Cubemap 参数
        static constexpr uint32_t kBooth6Size     = 64;
        static constexpr uint32_t kBooth6Mips     = 2;

        ~TextureUpdateBehaviour() override = default;

        void setCamera(Camera *camera) { mCamera = camera; }
        void addWaypoint(const Vector3 &eye, const Vector3 &target);

        void setBooth1(Texture2D *tex) { mBooth1Tex = tex; }
        void setBooth2(Texture2D *tex) { mBooth2Tex = tex; }
        void setBooth3(Texture2D *tex) { mBooth3Tex = tex; }
        void setBooth4(Texture2DArray *tex) { mBooth4Tex = tex; }
        void setBooth5(Texture3D *tex, Transform3D *movingSliceXform, Material *movingSliceMat, Real baseY, Real columnHeight)
        {
            mBooth5Tex = tex;
            mBooth5SliceXform = movingSliceXform;
            mBooth5SliceMat = movingSliceMat;
            mBooth5BaseY = baseY;
            mBooth5Height = columnHeight;
        }
        void setBooth6(Cubemap *tex, Material *mip0Mat, Material *mip1Mat)
        {
            mBooth6Tex = tex;
            mBooth6Mip0Mat = mip0Mat;
            mBooth6Mip1Mat = mip1Mat;
        }

        /// 返回最近一次更新完成的帧序号（用于主程序确认至少执行过一轮 update 后再做读回抽检）
        uint32_t getUpdateStepCount() const { return mUpdateSteps; }

        /// 展台读回自检用的最新期望像素/块数据快照（只在 update 执行后有效）
        const std::vector<uint8_t> &getExpectedBooth1Mip0() const { return mExpectedBooth1; }
        const std::vector<uint8_t> &getExpectedBooth2Mip0() const { return mExpectedBooth2Mip0; }
        const std::vector<uint8_t> &getExpectedBooth2Mip1() const { return mExpectedBooth2Mip1; }
        const std::vector<uint8_t> &getExpectedBooth3Mip0() const { return mExpectedBooth3Mip0; }
        const std::vector<uint8_t> &getExpectedBooth3Mip1() const { return mExpectedBooth3Mip1; }
        const std::vector<uint8_t> &getExpectedBooth4Slice0() const { return mExpectedBooth4Slice0; }
        const std::vector<uint8_t> &getExpectedBooth4Slice1() const { return mExpectedBooth4Slice1; }
        const std::vector<uint8_t> &getExpectedBooth4Slice2Mip1() const { return mExpectedBooth4Slice2Mip1; }
        const std::vector<uint8_t> &getExpectedBooth5Volume() const { return mExpectedBooth5; }
        const std::vector<uint8_t> &getExpectedBooth6Face4Mip0() const { return mExpectedBooth6Face4Mip0; }
        const std::vector<uint8_t> &getExpectedBooth6Face2Mip1() const { return mExpectedBooth6Face2Mip1; }

        bool isBooth3Available() const { return mBooth3Ok; }
        bool isBooth5Available() const { return mBooth5Ok; }

        /// 预先初始化基准快照（与初始纹理上传一致）
        void initExpectedSnapshots(
            const std::vector<uint8_t> &b2Mip0, const std::vector<uint8_t> &b2Mip1,
            const std::vector<uint8_t> &b3Mip0, const std::vector<uint8_t> &b3Mip1,
            const std::vector<uint8_t> &b4Slice0, const std::vector<uint8_t> &b4Slice1, const std::vector<uint8_t> &b4Slice2Mip1,
            const std::vector<uint8_t> &b5Volume,
            const std::vector<uint8_t> &b6Face4Mip0, const std::vector<uint8_t> &b6Face2Mip1);

    protected:
        TextureUpdateBehaviour() = default;
        explicit TextureUpdateBehaviour(const UUID &uuid);

        void onAwake() override;
        void onUpdate() override;

    private:
        struct Waypoint
        {
            Vector3 eye;
            Vector3 target;
        };

        void updateCamera(Real dt);
        void updateBooth1(Real t);
        void updateBooth2(Real t);
        void updateBooth3(Real t);
        void updateBooth4(Real t);
        void updateBooth5(Real t);
        void updateBooth6(Real t);

        CameraPtr           mCamera {nullptr};
        TArray<Waypoint>    mWaypoints;
        Real                mSegmentSeconds {4.5f};
        Real                mElapsed {0.0f};
        uint32_t            mUpdateSteps {0};
        Vector3             mCurrentEye {0.0f, 3.6f, -4.5f};

        Texture2DPtr        mBooth1Tex {nullptr};
        Texture2DPtr        mBooth2Tex {nullptr};
        Texture2DPtr        mBooth3Tex {nullptr};
        Texture2DArrayPtr   mBooth4Tex {nullptr};
        Texture3DPtr        mBooth5Tex {nullptr};
        CubemapPtr          mBooth6Tex {nullptr};

        Transform3DPtr      mBooth5SliceXform {nullptr};
        MaterialPtr         mBooth5SliceMat {nullptr};
        Real                mBooth5BaseY {0.9f};
        Real                mBooth5Height {1.8f};

        MaterialPtr         mBooth6Mip0Mat {nullptr};
        MaterialPtr         mBooth6Mip1Mat {nullptr};

        // 展台 2 底图（用于恢复旧矩形再写新矩形，保持棋盘底图不拖尾）
        std::vector<uint8_t> mBooth2BaseMip0;
        std::vector<uint8_t> mBooth2BaseMip1;
        bool                 mBooth2HasPrev {false};
        uint32_t             mBooth2PrevX {0};
        uint32_t             mBooth2PrevY {0};

        // 展台 3 0.5 秒周期状态
        int32_t              mBooth3Step {-1};
        bool                 mBooth3Ok {true};

        // 展台 5 周期状态
        int32_t              mBooth5Step {-1};
        bool                 mBooth5Ok {true};

        // 展台 6 face 4 旧亮斑与 face 2 周期
        std::vector<uint8_t> mBooth6BaseFace4;
        bool                 mBooth6HasPrev {false};
        uint32_t             mBooth6PrevX {0};
        uint32_t             mBooth6PrevY {0};
        int32_t              mBooth6Step {-1};

        // 最新一帧期望数据（供 §4.4 引擎层读回抽检逐字节核对）
        std::vector<uint8_t> mExpectedBooth1;
        std::vector<uint8_t> mExpectedBooth2Mip0;
        std::vector<uint8_t> mExpectedBooth2Mip1;
        std::vector<uint8_t> mExpectedBooth3Mip0;
        std::vector<uint8_t> mExpectedBooth3Mip1;
        std::vector<uint8_t> mExpectedBooth4Slice0;
        std::vector<uint8_t> mExpectedBooth4Slice1;
        std::vector<uint8_t> mExpectedBooth4Slice2Mip1;
        std::vector<uint8_t> mExpectedBooth5;
        std::vector<uint8_t> mExpectedBooth6Face4Mip0;
        std::vector<uint8_t> mExpectedBooth6Face2Mip1;
    };
}


#endif  /*__TEXTURE_UPDATE_BEHAVIOUR_H__*/
