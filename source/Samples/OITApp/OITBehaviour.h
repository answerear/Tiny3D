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

#ifndef __OIT_BEHAVIOUR_H__
#define __OIT_BEHAVIOUR_H__


#include "Behaviour/T3DCameraBehaviour.h"
#include "Component/T3DCamera.h"


namespace Tiny3D
{
    /**
     * \brief Bar counter with a stained glass window and a glass display case, drawn with raw RHI calls
     * \remarks
     *   The stained glass window uses dual source blending: the pixel shader writes the
     *   light the glass scatters to SV_Target0 and the per channel transmittance to
     *   SV_Target1, blended as dst = src0 + dst * src1, so the sunlit yard behind a red pane
     *   turns red and behind a blue pane turns blue. Without dual source support the panes
     *   only multiply the transmittance into the target and lose the scattered light.
     *
     *   The display case glass is blended with the blend constant (src * c + dst * (1 - c)).
     *   The constant follows the distance from the camera to the case, so the glass fades out
     *   as the camera walks up to it and fades back in as it leaves; the BlendState never changes.
     *
     *   The glasses on the rotating tray use per pixel linked lists built through pixel shader
     *   UAVs: a clear pass resets the head pointers (u1), the build pass pushes every glass
     *   fragment that passes the depth test onto its pixel's list (nodes and their counter in u2),
     *   and a fullscreen pass sorts each list back to front. As the tray turns the glasses keep
     *   passing in front of each other and stay correctly ordered. u0 is the color target, so the
     *   lists start at u1; binding them at u0 is rejected. Without pixel shader UAVs the glasses
     *   fall back to alpha blending in draw order.
     */
    TCLASS()
    class OITBehaviour : public CameraBehaviour
    {
        TRTTI_ENABLE(CameraBehaviour)
        TRTTI_FRIEND

    public:
        /// G-16 clearColor visual verification modes for the MRT WBOIT bottles (hotkeys 1-4 / G)
        enum class BottleClearMode : uint32_t
        {
            /// Correct per-attachment RGBA clear: RT0=(0,0,0,0) (alpha==0), RT1=(1,1,1,1)
            kNormalMRT = 0,
            /// Broken alpha comparison: RT0=(0,0,0,1) simulates legacy alpha hardcoded to 1.0 -> bottles turn dark
            kBugAlphaOne,
            /// Broken per-attachment comparison: clearColor(0,0,0,0) clears RT1 revealage to 0 -> whole room turns black
            kBugUniformZero,
            /// Live clearColorRect window: pre-fills MRT with purple tint, then clears only the projected bottle rect
            kClearRectWindow,
            kCount
        };

        ~OITBehaviour() override;

        void setBottleClearMode(BottleClearMode mode);
        BottleClearMode getBottleClearMode() const { return mBottleClearMode; }
        void setPaused(bool paused) { mPaused = paused; }
        bool isPaused() const { return mPaused; }

    protected:
        OITBehaviour() = default;
        explicit OITBehaviour(const UUID &uuid);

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

        /// Tray and its contents; alpha is the opacity of the glass or liquid, 1 for the tray
        struct GlassVertex
        {
            Vector3 position;
            Vector3 normal;
            float color[4];
        };

        struct BottleBounds
        {
            Vector3 minPt;
            Vector3 maxPt;
        };

        bool setup(RHIContext *ctx);
        bool setupWboit(RHIContext *ctx, uint32_t width, uint32_t height);
        bool setupTray(RHIContext *ctx, uint32_t width, uint32_t height);
        void teardown();
        void buildBar(TArray<SceneVertex> &opaque, TArray<SceneVertex> &bottles,
            TArray<SceneVertex> &window, TArray<SceneVertex> &caseGlass,
            TArray<BottleBounds> &bottleBounds) const;
        void buildTray(TArray<GlassVertex> &tray, TArray<GlassVertex> &glass) const;
        template <typename V>
        VertexBufferPtr createVB(const TArray<V> &vertices) const;
        Real caseGlassOpacity() const;
        ClearRect computeBottlesScreenRect(const Matrix4 &viewProj) const;
        TResult uploadCb(ConstantBuffer *cb, const void *data, size_t bytes);
        void packMatrix(float *dst, const Matrix4 &m) const;
        void drawVB(RHIContext *ctx, const VertexBufferPtr &vb, uint32_t stride, uint32_t vertexCount);
        void render(RHIContext *ctx);
        void renderBottlesWboit(RHIContext *ctx, const Matrix4 &viewProj, const ConstantBuffers &cbs);
        void renderTrayGlass(RHIContext *ctx);

        CameraPtr mCamera {nullptr};

        ShaderVariantPtr mSceneVS {nullptr};
        ShaderVariantPtr mScenePS {nullptr};
        ShaderVariantPtr mWindowPS {nullptr};
        ShaderVariantPtr mCaseGlassPS {nullptr};
        ShaderVariantPtr mWboitAccumPS {nullptr};
        ShaderVariantPtr mWboitResolvePS {nullptr};
        TArray<ShaderPtr> mDummyShaders;

        VertexDeclarationPtr mSceneDecl {nullptr};
        VertexBufferPtr mOpaqueVB {nullptr};
        VertexBufferPtr mBottleVB {nullptr};
        VertexBufferPtr mWindowVB {nullptr};
        VertexBufferPtr mCaseGlassVB {nullptr};
        uint32_t mOpaqueVertexCount {0};
        uint32_t mBottleVertexCount {0};
        uint32_t mWindowVertexCount {0};
        uint32_t mCaseGlassVertexCount {0};
        TArray<BottleBounds> mBottleBounds;

        ConstantBufferPtr mSceneCB {nullptr};

        RasterizerStatePtr mRasterizer {nullptr};
        DepthStencilStatePtr mOpaqueDepth {nullptr};
        DepthStencilStatePtr mGlassDepth {nullptr};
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

        ShaderVariantPtr mGlassVS {nullptr};
        ShaderVariantPtr mFullscreenVS {nullptr};
        ShaderVariantPtr mOITClearPS {nullptr};
        ShaderVariantPtr mOITBuildPS {nullptr};
        ShaderVariantPtr mOITResolvePS {nullptr};
        ShaderVariantPtr mGlassFallbackPS {nullptr};
        VertexDeclarationPtr mGlassDecl {nullptr};
        VertexDeclarationPtr mFullscreenDecl {nullptr};
        VertexBufferPtr mTrayVB {nullptr};
        VertexBufferPtr mGlassVB {nullptr};
        VertexBufferPtr mFullscreenVB {nullptr};
        uint32_t mTrayVertexCount {0};
        uint32_t mGlassVertexCount {0};
        ConstantBufferPtr mGlassCB {nullptr};
        /// Head pointer per pixel (R32_UINT, u1) and the node pool with its counter (u2)
        RenderTexturePtr mOITHeads {nullptr};
        StructuredBufferPtr mOITNodes {nullptr};
        uint32_t mOITCapacity {0};
        DepthStencilStatePtr mNoDepth {nullptr};
        BlendStatePtr mNoColorBlend {nullptr};
        BlendStatePtr mResolveBlend {nullptr};
        BlendStatePtr mAlphaBlend {nullptr};

        bool mInitialized {false};
        bool mReady {false};
        bool mGLFamily {false};
        bool mDualSource {false};
        /// Two-attachment MRT WBOIT for colored bar bottles (G-16 visual verification)
        bool mWboit {false};
        bool mSupportsClearRect {false};
        BottleClearMode mBottleClearMode {BottleClearMode::kNormalMRT};
        bool mPaused {false};
        /// Pixel shader UAVs available and the list resources built
        bool mOIT {false};
        /// Head pointers are cleared with clearUnorderedAccess. Otherwise a fullscreen pixel shader writes the terminator
        bool mUseUAVClear {false};
        bool mSlotCheckDone {false};

        Real mElapsed {0.0f};
        Real mNextLog {0.0f};
        Vector3 mEye {-6.5f, 1.7f, -4.5f};
        Vector3 mLookAt {-1.0f, 1.6f, 3.0f};
    };

    T3D_DECLARE_SMART_PTR(OITBehaviour);
}


#endif  /*__OIT_BEHAVIOUR_H__*/
