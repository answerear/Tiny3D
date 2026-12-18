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

#ifndef __CLEAR_COLOR_MRT_BEHAVIOUR_H__
#define __CLEAR_COLOR_MRT_BEHAVIOUR_H__


#include "Behaviour/T3DCameraBehaviour.h"
#include "Component/T3DCamera.h"


namespace Tiny3D
{
    /**
     * \brief Bar scene with 2-RT WBOIT colored glass bottles demonstrating G-16 per-attachment clearColor & clearColorRect
     */
    TCLASS()
    class ClearColorMRTBehaviour : public CameraBehaviour
    {
        TRTTI_ENABLE(CameraBehaviour)
        TRTTI_FRIEND

    public:
        enum class BottleClearMode : uint32_t
        {
            kNormalMRT = 0,
            kBugAlphaOne,
            kBugUniformZero,
            kClearRectWindow,
            kCount
        };

        ~ClearColorMRTBehaviour() override;

        void setBottleClearMode(BottleClearMode mode);
        BottleClearMode getBottleClearMode() const { return mBottleClearMode; }
        void setPaused(bool paused) { mPaused = paused; }
        bool isPaused() const { return mPaused; }

    protected:
        ClearColorMRTBehaviour() = default;
        explicit ClearColorMRTBehaviour(const UUID &uuid);

        void onAwake() override;
        void onUpdate() override;
        void onDestroy() override;
        void onPostRender(RHIContext *ctx) override;

    private:
        struct SceneVertex
        {
            Vector3 position;
            Vector3 normal;
            Vector3 color;
        };

        struct BottleBounds
        {
            Vector3 minPt;
            Vector3 maxPt;
        };

        bool setup(RHIContext *ctx);
        bool setupWboit(RHIContext *ctx, uint32_t width, uint32_t height);
        void teardown();
        void buildBar(TArray<SceneVertex> &opaque, TArray<SceneVertex> &bottles,
            TArray<SceneVertex> &window, TArray<SceneVertex> &caseGlass,
            TArray<BottleBounds> &bottleBounds) const;
        template <typename V>
        VertexBufferPtr createVB(const TArray<V> &vertices) const;
        Real caseGlassOpacity() const;
        ClearRect computeBottlesScreenRect(const Matrix4 &viewProj) const;
        TResult uploadCb(ConstantBuffer *cb, const void *data, size_t bytes);
        void packMatrix(float *dst, const Matrix4 &m) const;
        void drawVB(RHIContext *ctx, const VertexBufferPtr &vb, uint32_t stride, uint32_t vertexCount);
        void render(RHIContext *ctx);
        void renderBottlesWboit(RHIContext *ctx, const Matrix4 &viewProj, const ConstantBuffers &cbs);

        CameraPtr mCamera {nullptr};

        ShaderVariantPtr mSceneVS {nullptr};
        ShaderVariantPtr mScenePS {nullptr};
        ShaderVariantPtr mWindowPS {nullptr};
        ShaderVariantPtr mCaseGlassPS {nullptr};
        ShaderVariantPtr mFullscreenVS {nullptr};
        ShaderVariantPtr mWboitAccumPS {nullptr};
        ShaderVariantPtr mWboitResolvePS {nullptr};
        TArray<ShaderPtr> mDummyShaders;

        VertexDeclarationPtr mSceneDecl {nullptr};
        VertexDeclarationPtr mFullscreenDecl {nullptr};
        VertexBufferPtr mOpaqueVB {nullptr};
        VertexBufferPtr mBottleVB {nullptr};
        VertexBufferPtr mWindowVB {nullptr};
        VertexBufferPtr mCaseGlassVB {nullptr};
        VertexBufferPtr mFullscreenVB {nullptr};
        uint32_t mOpaqueVertexCount {0};
        uint32_t mBottleVertexCount {0};
        uint32_t mWindowVertexCount {0};
        uint32_t mCaseGlassVertexCount {0};
        TArray<BottleBounds> mBottleBounds;

        ConstantBufferPtr mSceneCB {nullptr};

        RasterizerStatePtr mRasterizer {nullptr};
        DepthStencilStatePtr mOpaqueDepth {nullptr};
        DepthStencilStatePtr mGlassDepth {nullptr};
        DepthStencilStatePtr mNoDepth {nullptr};
        BlendStatePtr mOpaqueBlend {nullptr};
        BlendStatePtr mWindowBlend {nullptr};
        BlendStatePtr mCaseGlassBlend {nullptr};
        BlendStatePtr mWboitAccumBlend {nullptr};
        BlendStatePtr mWboitResolveBlend {nullptr};

        RenderTexturePtr mColorTex {nullptr};
        RenderTexturePtr mDepthTex {nullptr};
        RenderTargetPtr mTarget {nullptr};
        RenderTexturePtr mWboitAccum {nullptr};
        RenderTexturePtr mWboitReveal {nullptr};
        RenderTargetPtr mWboitTarget {nullptr};
        uint32_t mTargetWidth {0};
        uint32_t mTargetHeight {0};

        bool mInitialized {false};
        bool mReady {false};
        bool mGLFamily {false};
        bool mDualSource {false};
        bool mWboit {false};
        bool mSupportsClearRect {false};
        BottleClearMode mBottleClearMode {BottleClearMode::kNormalMRT};
        bool mPaused {false};

        Real mElapsed {0.0f};
        Real mNextLog {0.0f};
        Vector3 mEye {-6.5f, 1.7f, -4.5f};
        Vector3 mLookAt {-1.0f, 1.6f, 3.0f};
    };

    T3D_DECLARE_SMART_PTR(ClearColorMRTBehaviour);
}


#endif  /*__CLEAR_COLOR_MRT_BEHAVIOUR_H__*/
