/*******************************************************************************
 * MIT License
 *
 * Copyright (c) 2024 Answer Wong
 ******************************************************************************/


#ifndef __T3D_GLES3_CONTEXT_H__
#define __T3D_GLES3_CONTEXT_H__


#include "T3DGLES3Prerequisites.h"
#include "T3DGLES3ContextBase.h"


namespace Tiny3D
{
    class GLES3Context : public GLES3ContextBase
    {
    public:
        static GLES3ContextPtr create();

        TResult init();

        TResult swapBackBuffer(GLES3RenderWindow *renderWindow);

        TResult resizeRenderWindow(GLES3RenderWindow *rw, uint32_t w, uint32_t h);

        /// eglMakeCurrent 之后二次确认 GLES 版本并刷新能力位
        void confirmDeviceVersion();

        //-------------------------------------------------------------------
        // RHIContext overrides
        //-------------------------------------------------------------------

        TResult setViewProjectionTransform(const Matrix4 &viewMat, const Matrix4 &projMat, bool projDepthZeroToOne = false) override;

        const Matrix4& getDepthRemapMatrix() const override;

        RHIRenderTargetPtr createRenderWindow(RenderWindow *renderWindow) override;

        RHIPixelBuffer2DPtr createRenderTexture(PixelBuffer2D *buffer) override;

        TResult setRenderTarget(RenderTarget *renderTarget) override;

        TResult resetRenderTarget() override;

        TResult resizeRenderTexture(RenderTexture *rt, uint32_t width, uint32_t height) override;
        TResult resizeRenderTarget(RenderTarget *rt, uint32_t width, uint32_t height) override;

        TResult setViewport(const Viewport &viewport) override;

        TResult setScissorRect(int32_t x, int32_t y, uint32_t width, uint32_t height) override;

        TResult clearColor(const ColorRGBA &color) override;
        TResult clearColor(uint32_t attachmentIndex, const ColorRGBA &color) override;
        TResult clearColor(const ColorArray &colors) override;
        TResult clearColorRect(uint32_t attachmentIndex, const ColorRGBA &color, const ClearRect &rect) override;

        TResult clearDepth(Real depth) override;

        TResult clearDepthStencil(Real depth, uint32_t stencil) override;
        TResult clearStencil(uint32_t stencil) override;

        RHIBlendStatePtr createBlendState(BlendState *state) override;
        RHIDepthStencilStatePtr createDepthStencilState(DepthStencilState *state) override;
        RHIRasterizerStatePtr createRasterizerState(RasterizerState *state) override;
        RHISamplerStatePtr createSamplerState(SamplerState *state) override;

        TResult setBlendState(BlendState *state) override;

        TResult setBlendConstant(const ColorRGBA &color) override;
        TResult setDepthStencilState(DepthStencilState *state) override;
        TResult setRasterizerState(RasterizerState *state) override;

        RHIVertexDeclarationPtr createVertexDeclaration(VertexDeclaration *decl) override;
        TResult setVertexDeclaration(VertexDeclaration *decl) override;

        RHIVertexBufferPtr createVertexBuffer(VertexBuffer *buffer) override;
        TResult setVertexBuffers(uint32_t startSlot, const VertexBuffers &buffers, const VertexStrides &strides, const VertexOffsets &offsets) override;

        RHIIndexBufferPtr createIndexBuffer(IndexBuffer *buffer) override;
        TResult setIndexBuffer(IndexBuffer *buffer) override;

        RHIConstantBufferPtr createConstantBuffer(ConstantBuffer *buffer) override;

        RHIPixelBuffer1DPtr createPixelBuffer1D(PixelBuffer1D *buffer) override;
        RHIPixelBuffer2DPtr createPixelBuffer2D(PixelBuffer2D *buffer) override;
        RHIPixelBuffer3DPtr createPixelBuffer3D(PixelBuffer3D *buffer) override;
        RHIPixelBufferCubemapPtr createPixelBufferCubemap(PixelBufferCubemap *buffer) override;

        RHIShaderPtr createVertexShader(ShaderVariant *shader) override;
        TResult setVertexShader(ShaderVariant *shader) override;
        TResult setVSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges = ConstantBufferRanges()) override;
        TResult setVSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources = TextureSubresources()) override;
        TResult setVSSamplers(uint32_t startSlot, const Samplers &samplers) override;

        RHIShaderPtr createPixelShader(ShaderVariant *shader) override;
        TResult setPixelShader(ShaderVariant *shader) override;
        TResult setPSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges = ConstantBufferRanges()) override;
        TResult setPSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources = TextureSubresources()) override;
        TResult setPSSamplers(uint32_t startSlot, const Samplers &samplers) override;

        RHIShaderPtr createHullShader(ShaderVariant *shader) override;
        TResult setHullShader(ShaderVariant *shader) override;
        TResult setHSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges = ConstantBufferRanges()) override;
        TResult setHSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources = TextureSubresources()) override;
        TResult setHSSamplers(uint32_t startSlot, const Samplers &samplers) override;

        RHIShaderPtr createDomainShader(ShaderVariant *shader) override;
        TResult setDomainShader(ShaderVariant *shader) override;
        TResult setDSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges = ConstantBufferRanges()) override;
        TResult setDSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources = TextureSubresources()) override;
        TResult setDSSamplers(uint32_t startSlot, const Samplers &samplers) override;

        RHIShaderPtr createGeometryShader(ShaderVariant *shader) override;
        TResult setGeometryShader(ShaderVariant *shader) override;
        TResult setGSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges = ConstantBufferRanges()) override;
        TResult setGSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources = TextureSubresources()) override;
        TResult setGSSamplers(uint32_t startSlot, const Samplers &samplers) override;

        RHIShaderPtr createComputeShader(ShaderVariant *shader) override;
        TResult setComputeShader(ShaderVariant *shader) override;
        TResult setCSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges = ConstantBufferRanges()) override;
        TResult setCSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources = TextureSubresources()) override;
        TResult setCSSamplers(uint32_t startSlot, const Samplers &samplers) override;

        TResult compileShader(ShaderVariant *shader) override;
        TResult reflectShaderAllBindings(ShaderVariant *shader, ShaderConstantParams &constantParams, ShaderSamplerParams &samplerParams) override;
        TResult reflectSamplerBindings(ShaderVariant *shader, ShaderSamplerParams &samplerParams) override;

        RHIStructuredBufferPtr createStructuredBuffer(StructuredBuffer *buffer) override;
        TResult setVSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers) override;
        TResult setPSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers) override;
        TResult setCSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers) override;
        TResult setCSUnorderedAccessBuffers(uint32_t startSlot, const UnorderedAccessBuffers &buffers, const UAVInitialCounts &initialCounts = UAVInitialCounts(), const TextureSubresources &subresources = TextureSubresources()) override;
        TResult setPSUnorderedAccessBuffers(uint32_t startSlot, const UnorderedAccessBuffers &buffers, const UAVInitialCounts &initialCounts = UAVInitialCounts(), const TextureSubresources &subresources = TextureSubresources()) override;
        TResult dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ) override;
        TResult dispatchIndirect(RenderBuffer *argsBuffer, size_t argsOffset = 0) override;
        TResult uavBarrier(const UnorderedAccessBuffers &buffers) override;
        TResult clearUnorderedAccess(RenderBuffer *buffer, const uint32_t value[4]) override;
        TResult clearUnorderedAccess(RenderBuffer *buffer, const float value[4]) override;
        TResult copyStructureCount(RenderBuffer *dstBuffer, size_t dstOffset, RenderBuffer *srcBuffer) override;

        TResult setPrimitiveType(PrimitiveType primitive) override;
        TResult render(uint32_t indexCount, uint32_t startIndex, uint32_t baseVertex) override;
        TResult render(uint32_t vertexCount, uint32_t startVertex) override;
        TResult renderIndexedInstanced(uint32_t indexCount, uint32_t instanceCount, uint32_t startIndex, int32_t baseVertex, uint32_t startInstance) override;
        TResult renderInstanced(uint32_t vertexCount, uint32_t instanceCount, uint32_t startVertex, uint32_t startInstance) override;
        TResult renderIndexedIndirect(RenderBuffer *argsBuffer, size_t argsOffset = 0) override;
        TResult renderIndirect(RenderBuffer *argsBuffer, size_t argsOffset = 0) override;
        TResult reset() override;

        TResult blit(RenderTarget *src, RenderTarget *dst, const Vector3 &srcOffset = Vector3::ZERO, const Vector3 &size = Vector3::ZERO, const Vector3 dstOffset = Vector3::ZERO, const TextureSubresource &srcSubresource = TextureSubresource(), const TextureSubresource &dstSubresource = TextureSubresource()) override;
        TResult blit(Texture *src, RenderTarget *dst, const Vector3 &srcOffset = Vector3::ZERO, const Vector3 &size = Vector3::ZERO, const Vector3 dstOffset = Vector3::ZERO, const TextureSubresource &srcSubresource = TextureSubresource(), const TextureSubresource &dstSubresource = TextureSubresource()) override;
        TResult blit(RenderTarget *src, Texture *dst, const Vector3 &srcOffset = Vector3::ZERO, const Vector3 &size = Vector3::ZERO, const Vector3 dstOffset = Vector3::ZERO, const TextureSubresource &srcSubresource = TextureSubresource(), const TextureSubresource &dstSubresource = TextureSubresource()) override;
        TResult blit(Texture *src, Texture *dst, const Vector3 &srcOffset = Vector3::ZERO, const Vector3 &size = Vector3::ZERO, const Vector3 dstOffset = Vector3::ZERO, const TextureSubresource &srcSubresource = TextureSubresource(), const TextureSubresource &dstSubresource = TextureSubresource()) override;

        TResult copyTexture(PixelBuffer *src, PixelBuffer *dst,
            const TextureSubresource &srcSubresource = TextureSubresource(),
            const TextureSubresource &dstSubresource = TextureSubresource(),
            const TextureBox &srcBox = TextureBox(),
            uint32_t dstX = 0, uint32_t dstY = 0, uint32_t dstZ = 0) override;

        TResult copyBuffer(RenderBuffer *src, RenderBuffer *dst, size_t srcOffset = 0, size_t size = 0, size_t dstOffset = 0) override;

        TResult generateMips(PixelBuffer *buffer) override;
        TResult writeBuffer(RenderBuffer *renderBuffer, const Buffer &buffer, bool discardWholeBuffer = false, size_t dstOffset = 0) override;
        TResult updateTexture(PixelBuffer *buffer, uint32_t mipLevel, uint32_t arraySlice,
            const TextureBox &box, const void *data, uint32_t rowPitch = 0, uint32_t depthPitch = 0) override;

        ReadbackHandle map(RenderBuffer *src, size_t offset, size_t size) override;
        ReadbackHandle map(RenderBuffer *src, const ReadbackRegion &region) override;
        TResult unmap(ReadbackHandle handle, Buffer &dst) override;

        void* getNativeContext() const override;
        void restoreNativeContext() override;

        TResult beginRender() override;
        /// 非阻塞轮询已 end 的查询
        TResult endRender() override;

        TResult beginPass() override { return T3D_OK; }
        TResult endPass() override { return T3D_OK; }

        /// KHR_debug（ES 3.2 核心或 GL_KHR_debug 扩展）
        TResult beginDebugGroup(const String &name) override;
        TResult endDebugGroup() override;
        TResult setDebugMarker(const String &name) override;
        TResult setDebugName(RenderResource *resource) override;

        /**
         * \brief ES 只有 ANY_SAMPLES_PASSED，所以只支持 kBinaryOcclusion，不支持计数型 kOcclusion；
         *        时间戳要 GL_EXT_disjoint_timer_query；没有管线统计与条件渲染
         */
        RHIQueryPtr createQuery(QueryType type) override;
        TResult beginQuery(RHIQuery *query) override;
        TResult endQuery(RHIQuery *query) override;

    protected:
        GLES3Context();
        ~GLES3Context() override;

        TResult stageConstantBuffers(const ConstantBuffers &buffers, const ConstantBufferRanges &ranges, const char *func);
        TResult bindPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers);
        TResult bindSamplers(uint32_t startSlot, const Samplers &samplers);

        /**
         * \brief 入队绑定 UAV。SSBO、atomic counter 与 image 绑定点全局共用，PS 与 CS 只在 image 跟踪表上区分
         * \param [in] isPS : true 记入 mBoundPSImages，false 记入 mBoundCSImages
         * \param [in] startSlot : 起始槽位
         * \param [in] buffers : 待绑定资源，nullptr 表示解绑
         * \param [in] initialCounts : 计数器初始值，空表示全部保留
         * \return 入队结果；RHI 线程上纹理不能做 image load/store 时返回 T3D_ERR_INVALID_PARAM
         */
        TResult bindUnorderedAccessBuffers(bool isPS, uint32_t startSlot, const UnorderedAccessBuffers &buffers,
            const UAVInitialCounts &initialCounts);
        TResult bindStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers);

        void bindPendingUniformBlocks(GLuint program);
        void setupSamplerBindings(GLuint program);

        void unbindTextureUnits();

        /// glClear 被写掩码和 scissor 约束，而 D3D11 的 ClearXXXView 无视管线
        /// 状态。RHI 层要对齐 D3D11 语义，clear 前后必须自己开关掩码。
        struct ClearMaskGuard
        {
            explicit ClearMaskGuard(GLbitfield mask, bool indexedBlend = false);
            ClearMaskGuard(GLbitfield mask, bool indexedBlend, GLint scissorX, GLint scissorY, GLsizei scissorW, GLsizei scissorH);
            ~ClearMaskGuard();

            void saveMasks();

            GLbitfield  mMask {0};
            bool        mIndexedBlend {false};
            GLboolean   mColorMask[4] {GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE};
            GLboolean   mColorMasks[T3D_MAX_RENDER_TARGET][4] {};
            GLboolean   mDepthMask {GL_TRUE};
            GLint       mStencilMaskFront {~0};
            GLint       mStencilMaskBack {~0};
            GLboolean   mScissorEnabled {GL_FALSE};
            GLboolean   mRestoreScissorBox {GL_FALSE};
            GLint       mScissorBox[4] {0, 0, 0, 0};
        };

        /// 按 GLES 版本填充 mCapabilities，必须在 GL 上下文就绪后调用
        void fillCapabilities();

        /// 检测 KHR_debug / EXT_disjoint_timer_query 并取函数指针，填查询与调试能力位
        void fillQueryCapabilities();

        /// RHI 线程：给资源对应的 GL 对象打 label
        void applyDebugName(RHIResource *resource, const String &name);

        /// RHI 线程：非阻塞取回已完成的查询并发布
        void pollQueries();

        /// 一次已 end、等待 GPU 的查询
        struct PendingQuery
        {
            GLES3QueryPtr   Query {nullptr};
            uint32_t        Serial {0};
            /// 等待期间检测到过 GPU_DISJOINT，时间戳结果作废
            bool            Disjoint {false};
        };

        /**
         * \brief draw call 之前确保当前 graphics program 已链接并激活
         * \return 链接失败返回 T3D_ERR_GLES3_LINK_PROGRAM
         */
        TResult ensureProgramLinked();

        /**
         * \brief dispatch 之前确保当前 compute program 已链接并激活
         */
        TResult ensureComputeProgramLinked();

        TResult compileGLSLShader(GLenum shaderType, const String &source, GLuint &outHandle, const char *stageName);
        /// 挂新 shader 之前，把程序上同一阶段的旧 shader 摘下来
        void detachShaderStage(GLuint program, GLuint shader);
        TResult attachGraphicsShader(ShaderVariant *shader, ShaderVariantPtr &currentVariant);

        void releaseRenderTextureResources(GLES3PixelBuffer2D *pb);
        TResult buildRenderTextureResources(const PixelBuffer2DDesc &desc, GLES3PixelBuffer2D *glPixelBuffer);

        GLuint getGLBufferHandle(RenderBuffer *buffer) const;
        bool getGLImageInfo(RenderBuffer *buffer, GLuint &outTex, GLenum &outFormat, GLboolean &outLayered) const;
        TResult validateIndirectArgs(RenderBuffer *argsBuffer, size_t argsOffset, size_t argsSize);

        bool supportsTessellation() const;
        bool supportsIndexedBlend() const;

        struct BlitEndpoint
        {
            GLuint      fbo {0};
            GLuint      texture {0};
            GLenum      target {GL_TEXTURE_2D};
            GLuint      resolveFbo {0};
            GLuint      resolveTex {0};
            uint32_t    width {0};
            uint32_t    height {0};
            uint32_t    mipLevels {1};
            uint32_t    arraySize {1};
            uint32_t    sampleCount {1};
            bool        isWindow {false};
            bool        isDepth {false};
            bool        needsScratchFbo {false};
            /// 指向底层 2D 渲染纹理 RHI 对象（仅 RHI 线程使用，供按需 MSAA Resolve 与脏标记）
            GLES3PixelBuffer2D *pixelBuffer {nullptr};
        };

        TResult resolveBlitEndpoint(Texture *tex, bool asSource, BlitEndpoint &out);
        TResult resolveBlitEndpoint(RenderTarget *rt, bool asSource, BlitEndpoint &out);
        TResult doBlit(const BlitEndpoint &src, const BlitEndpoint &dst,
            const Vector3 &srcOffset, const Vector3 &size, const Vector3 &dstOffset,
            const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource);

        struct ReadbackRequest
        {
            ReadbackHandle      Handle {};
            RenderBufferPtr     Src {nullptr};
            bool                IsTexture {false};
            bool                CopyRecorded {false};
            TResult             CopyResult {T3D_OK};
            GLuint              Staging {0};
            size_t              TotalBytes {0};
            uint32_t            TightRowPitch {0};
            uint32_t            TightSlicePitch {0};
            uint32_t            CopyWidth {1};
            uint32_t            CopyHeight {1};
            uint32_t            CopyDepth {1};
            size_t              BufferOffset {0};
            size_t              BufferSize {0};
            ReadbackRegion      Region {};
        };

        ReadbackHandle allocReadbackRequest(RenderBuffer *src, bool isTexture, ReadbackRequest *&outRequest);
        TResult finishReadback(ReadbackHandle handle, Buffer &dst);

    protected:
        GLuint  mCurrentProgram {0};
        GLuint  mCurrentComputeProgram {0};
        bool    mComputeProgramDirty {false};
        GLenum  mPrimitiveType {GL_TRIANGLES};
        GLenum  mIndexType {GL_UNSIGNED_SHORT};
        uint32_t mIndexSize {2};
        RenderTargetPtr mCurrentRenderTarget {nullptr};
        GLuint  mCurrentVAO {0};
        VertexDeclarationPtr mPendingVertexDecl {nullptr};
        struct PendingUBO
        {
            GLuint   ubo {0};
            uint32_t offset {0};
            uint32_t size {0};
            size_t   bufferSize {0};
        };
        TMap<String, PendingUBO> mPendingUBOs;
        bool    mProgramDirty {false};
        bool    mRenderingToFBO {false};

        /// 当前渲染目标深度/模板的只读位，RHI 线程访问。GLES 没有只读视图，靠写掩码保证不写入
        uint32_t mDepthStencilReadOnly {kDepthStencilWritable};
        /// 最近一次 setDepthStencilState 要求的深度写入与模板写掩码，RHI 线程访问
        GLboolean mStateDepthWrite {GL_TRUE};
        GLuint  mStateStencilWriteMask {~0u};

        /// 按深度模板状态与渲染目标的只读位下发深度 / 模板写掩码，RHI 线程调用
        void applyDepthStencilWriteMasks();

        struct BoundMSAATexUnit
        {
            uint32_t               unit {0};
            GLES3PixelBuffer2DPtr  buffer {nullptr};
            bool                   temporarilyUnbound {false};
        };

        /// 标记指定 MSAA 颜色渲染纹理的 Resolve 副本已过期（仅 RHI 线程）
        void markResolveDirty(GLES3PixelBuffer2D *buffer);
        /// 标记当前 FBO 上全部绑定颜色附件的 MSAA Resolve 副本已过期（仅 RHI 线程）
        void markBoundColorBuffersResolveDirty();
        /// 判断指定颜色渲染纹理是否正绑定在当前活跃 FBO 颜色附件上（仅 RHI 线程）
        bool isBoundAsActiveColorTarget(const GLES3PixelBuffer2D *buffer) const;
        /// 若 MSAA 颜色渲染纹理的 Resolve 副本过期，隔离 GL 状态按需 Resolve 一次（仅 RHI 线程）
        void ensureResolveUpToDate(GLES3PixelBuffer2D *buffer);
        /// 从绑定跟踪表移除即将释放或重建的 MSAA 渲染纹理（仅 RHI 线程）
        void untrackMSAABuffer(const GLES3PixelBuffer2D *buffer);
        /// 在 Draw / Dispatch 消费前按需同步已绑定 MSAA 颜色纹理，并防护活跃 FBO/纹理自采样 Hazard（仅 RHI 线程）
        void resolveBoundMSAATextures(const char *caller);

        /// RHI 线程：当前 FBO 绑定的可写颜色附件列表
        GLES3PixelBuffer2D      *mBoundColorBuffers[T3D_MAX_RENDER_TARGET] {nullptr};
        uint32_t                 mBoundColorBufferCount {0};
        /// RHI 线程：已绑定在纹理单元上的可 Resolve MSAA 颜色纹理列表
        TArray<BoundMSAATexUnit> mBoundMSAATexUnits;

        ShaderVariantPtr mCurrentVSVariant {nullptr};
        ShaderVariantPtr mCurrentPSVariant {nullptr};
        ShaderVariantPtr mCurrentHSVariant {nullptr};
        ShaderVariantPtr mCurrentDSVariant {nullptr};
        ShaderVariantPtr mCurrentGSVariant {nullptr};
        ShaderVariantPtr mCurrentCSVariant {nullptr};

        /// 当前绑定的 CS Image Unit 槽位 -> GL 纹理对象（供 uavBarrier 解绑）
        TMap<uint32_t, GLuint> mBoundCSImages;
        /// 当前绑定的 PS Image Unit 槽位 -> GL 纹理对象。与 mBoundCSImages 的槽位互斥，uavBarrier 不解绑它们
        TMap<uint32_t, GLuint> mBoundPSImages;

        /// 被 doBlit 与 map(texture) 共用：每次使用前必须重新 attach，不能按附件缓存跳过
        GLuint  mScratchReadFBO {0};
        GLuint  mScratchDrawFBO {0};

        uint32_t mNextReadbackIndex {0};
        uint32_t mReadbackGeneration {1};
        TMap<uint32_t, ReadbackRequest> mPendingReadbacks;

        uint32_t mMaxTextureImageUnits {32};
        uint32_t mMaxVertexShaderStorageBlocks {0};
        bool    mSupportsIndexedBlend {false};

        /// KHR_debug 入口，ES 3.2 取核心名，否则取 KHR 后缀名；任一为空则不启用
        PFNGLPUSHDEBUGGROUPKHRPROC      mGLPushDebugGroup {nullptr};
        PFNGLPOPDEBUGGROUPKHRPROC       mGLPopDebugGroup {nullptr};
        PFNGLDEBUGMESSAGEINSERTKHRPROC  mGLDebugMessageInsert {nullptr};
        PFNGLOBJECTLABELKHRPROC         mGLObjectLabel {nullptr};
        bool    mHasDebugAnnotation {false};

        /// EXT_disjoint_timer_query 入口
        PFNGLQUERYCOUNTEREXTPROC        mGLQueryCounter {nullptr};
        PFNGLGETQUERYOBJECTUI64VEXTPROC mGLGetQueryObjectui64v {nullptr};

        /// EXT_clear_texture。核心名和 EXT 后缀都试，取到才能清纹理 UAV。ES 没有 glClearBufferData
        using ClearTexImageProc = void (GL_APIENTRY *)(GLuint texture, GLint level, GLenum format, GLenum type, const void *data);
        ClearTexImageProc       mGLClearTexImage {nullptr};

        /// EXT_clip_control（GL_LOWER_LEFT_EXT = 0x8CA1, GL_ZERO_TO_ONE_EXT = 0x935F）
        using ClipControlProc = void (GL_APIENTRY *)(GLenum origin, GLenum depth);
        ClipControlProc         mGLClipControl {nullptr};

        /// RHI 线程：每个查询只保留最近一次发起
        TMap<GLES3Query*, PendingQuery> mPendingQueries;
        /// 主线程：当前是否处于 beginRender() / endRender() 渲染帧内
        bool    mInRender {false};
        /// 主线程：当前帧内已 begin 尚未 end 的遮挡查询（禁止嵌套）
        GLES3QueryPtr mActiveOcclusionQuery {nullptr};
        /// 主线程缓存：最近一次经 setBlendState 成功绑定的混合状态是否使用双源因子
        bool    mCurrentBlendUsesDualSource {false};
    };
}


#endif  /*__T3D_GLES3_CONTEXT_H__*/
