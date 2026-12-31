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


#ifndef __T3D_METAL_PREREQUISITES_H__
#define __T3D_METAL_PREREQUISITES_H__


#include "T3DMetalBasePrerequisites.h"


#if defined METALRENDERER_EXPORT
    #define T3D_METALRENDERER_API        T3D_EXPORT_API
#else
    #define T3D_METALRENDERER_API        T3D_IMPORT_API
#endif


namespace Tiny3D
{
    /// Metal 渲染后端诊断计数（供 Metal 探针验证缓存命中、绘制、清屏、同步与拒绝路径，不改 Core）
    struct MetalDiagnostics
    {
        uint64_t psoCacheHits                  {0};
        uint64_t psoCacheMisses                {0};
        uint64_t psoCacheSize                  {0};
        uint64_t psoReflectionChecks           {0};
        uint64_t psoReflectionMatchedResources {0};
        uint64_t psoReflectionMatchedMembers   {0};
        uint64_t psoReflectionMismatches       {0};
        uint64_t libraryCacheHits              {0};
        uint64_t libraryCacheMisses            {0};
        uint64_t drawCalls                     {0};
        uint64_t rejectedDraws                 {0};
        uint64_t encoderCreations              {0};
        uint64_t beginPassCalls                {0};
        uint64_t clearPasses                   {0};
        uint64_t clearOnlyPasses               {0};
        uint64_t skippedScissorDraws           {0};
        uint64_t frameTicketAcquires           {0};
        uint64_t frameTicketReleases           {0};
        uint64_t completedCallbacks            {0};
        uint64_t completedErrorCallbacks       {0};
        uint32_t availableFrameSlots           {kMetalMaxFramesInFlight};
        uint64_t bufferVersionAllocations      {0};
        uint64_t bufferPartialCopies           {0};
        uint64_t depthOnlyPsoCreations         {0};
        uint64_t colorNoPsPsoCreations         {0};
        uint64_t msaaPsoCreations              {0};
        uint64_t storeAndResolvePasses         {0};
        uint64_t fallbackResolves              {0};
        uint64_t rejectedAttachments           {0};
        uint64_t rejectedSrvBindings           {0};
        uint32_t lastPassSampleCount           {0};
        uint32_t lastPsoSampleCount            {0};
        uint64_t blitCalls                     {0};
        uint64_t blitNativeCopyCalls           {0};
        uint64_t blitRenderPassCalls           {0};
        uint64_t blitPsoCreations              {0};
        uint64_t blitOutOfFrameCommits         {0};
        uint64_t blitRejectedCalls             {0};
        uint64_t copyTextureCalls              {0};
        uint64_t copyTextureOutOfFrameCommits  {0};
        uint64_t copyTextureRejectedCalls      {0};
        uint64_t copyBufferCalls               {0};
        uint64_t copyBufferZeroSizeNoOps       {0};
        uint64_t copyBufferOutOfFrameCommits   {0};
        uint64_t copyBufferRejectedCalls       {0};
        uint64_t textureUploadCalls            {0};
        uint64_t textureUploadDirectCalls      {0};
        uint64_t textureUploadStagingCalls     {0};
        uint64_t textureCreateRejectedCalls    {0};
        uint64_t updateTextureCalls            {0};
        uint64_t updateTextureDirectCalls      {0};
        uint64_t updateTextureInFrameCalls     {0};
        uint64_t updateTextureOutOfFrameCalls  {0};
        uint64_t updateTextureRejectedCalls    {0};
        uint64_t depthClipModeClipSets         {0};
        uint64_t depthClipModeClampSets        {0};
        uint64_t rejectedRasterStates          {0};
        uint64_t samplerCreations              {0};
        uint64_t rejectedSamplers              {0};
        uint64_t srvViewCacheHits              {0};
        uint64_t srvViewCacheMisses            {0};
        uint64_t srvViewCreations              {0};
        uint64_t srvViewReusesOriginal         {0};
        uint64_t blitSlicePasses               {0};
        uint64_t generateMipsCalls             {0};
        uint64_t generateMipsOutOfFrameCommits {0};
        uint64_t generateMipsRejectedCalls     {0};
        uint64_t readOnlyDepthPasses           {0};
        uint64_t readOnlyStencilPasses         {0};
        uint64_t readOnlyDepthSimultaneousDraws{0};
        uint64_t dssVariantCacheHits           {0};
        uint64_t dssVariantCacheMisses         {0};
        uint64_t dssVariantCreations           {0};
        uint64_t dssVariantCreationFailures    {0};
        uint64_t skippedReadOnlyDepthClears    {0};
        uint64_t skippedReadOnlyStencilClears  {0};
        uint64_t resizeRenderTextureCalls      {0};
        uint64_t resizeRenderTargetCalls       {0};
        uint64_t resizeRejectedCalls           {0};
        uint64_t resizeAllocationFailures      {0};
        uint64_t resizeViewInvalidations       {0};
        uint64_t windowResizeRefreshes         {0};
        uint64_t windowBackingScaleChanges     {0};
        uint64_t windowMsaaColorRebuilds       {0};
        uint64_t windowDepthRebuilds           {0};
        uint64_t windowMsaaLoadPasses          {0};
        uint64_t windowMsaaResolves            {0};
        uint64_t windowDrawableToMsaaSyncs     {0};
        uint64_t windowPausedSkips             {0};
        uint64_t presentCalls                  {0};
        uint64_t readbackBufferCalls           {0};
        uint64_t readbackTextureCalls          {0};
        uint64_t readbackUnmapCalls            {0};
        uint64_t readbackRejectedCalls         {0};
        uint64_t readbackStagingPoolHits       {0};
        uint64_t readbackStagingPoolMisses     {0};
        uint64_t readbackStagingPoolBytes      {0};
        uint64_t readbackSlotReuses            {0};
        uint64_t readbackDiscardedRequests     {0};
        uint64_t readbackMsaaResolves          {0};
        uint64_t queryCreateCalls              {0};
        uint64_t queryCreateRejectedCalls      {0};
        uint64_t queryOcclusionIssues          {0};
        uint64_t queryBinaryOcclusionIssues    {0};
        uint64_t queryTimestampIssues          {0};
        uint64_t queryRejectedCalls            {0};
        uint64_t queryOcclusionEncoderContinuations {0};
        uint64_t queryUnclosedInvalidations    {0};
        uint64_t queryPublishedReady           {0};
        uint64_t queryPublishedInvalid         {0};
        uint64_t queryPublishedDisjoint        {0};
        uint64_t queryStaleFiltered            {0};
        uint64_t queryResolveCalls             {0};
        uint64_t computeShaderCreations        {0};
        uint64_t computePsoCreations           {0};
        uint64_t computeDispatches             {0};
        uint64_t computeIndirectDispatches     {0};
        uint64_t computeRejectedCalls          {0};
        uint64_t structuredBufferCreations     {0};
        uint64_t structuredBufferRejectedCalls {0};
        uint64_t uavBinds                      {0};
        uint64_t uavRejectedCalls              {0};
        uint64_t uavBarriers                   {0};
        uint64_t uavClears                     {0};
        uint64_t uavClearRejectedCalls         {0};
        uint64_t structureCountCopies          {0};
        uint64_t structureCountRejectedCalls   {0};
        uint64_t computeEncoderCreations       {0};
        bool     timestampSupportsStageBoundary    {false};
        bool     timestampSupportsDrawBoundary     {false};
        bool     timestampSupportsBlitBoundary     {false};
        bool     timestampSupportsDispatchBoundary {false};
        uint32_t timestampActivePath           {0};
        double   timestampGpuFreqMHz           {0.0};
    };

    /// Metal 测试用一次性故障注入配置（仅限 Metal 插件与 Metal 探针使用）
    struct MetalFaultInjectionConfig
    {
        bool failAcquireDrawable            {false};
        bool failCommandBuffer              {false};
        bool failRenderEncoder              {false};
        bool simulateCompletedHandlerError  {false};
        bool forceNullPsoReflection         {false};
        bool forceDisableStoreAndResolve    {false};
        bool failTextureStagingBuffer       {false};
        bool failTextureBlitCommandBuffer   {false};
        bool failTextureBlitEncoder         {false};
        bool forceUnsupportedDepthClamp     {false};
        bool forceUnsupportedBorderColor    {false};
        bool failSamplerCreation            {false};
        bool failTextureViewCreation        {false};
        bool failDepthStencilStateCreation  {false};
        bool forceDisableReadOnlyDepthStencil {false};
        bool failResizeTextureAllocation    {false};
        bool failResizeResolveAllocation    {false};
        bool failWindowMsaaColorAllocation  {false};
        bool failWindowDepthAllocation      {false};
        bool failReadbackStagingAllocation  {false};
        bool failReadbackBlitEncoder        {false};
        bool failReadbackOutputAllocation   {false};
        bool simulateReadbackGpuError       {false};
        bool failQueryCreation              {false};
        bool forceDisableOcclusionQuery     {false};
        bool forceDisableBinaryOcclusionQuery {false};
        bool forceDisableTimestampQuery     {false};
        uint32_t overrideVisibilitySlotsPerFrame {0};
        uint32_t overrideTimestampSlotsPerFrame  {0};
        bool failTimestampSampleEncoder     {false};
        bool simulateTimestampErrorValue    {false};
        bool simulateTimestampDisjoint      {false};
        bool simulateQueryGpuError          {false};
    };

    /// Metal 测试用 present 前采集回调（参数为 (__bridge void *)id<MTLCommandBuffer> 与 id<MTLTexture>）
    using MetalPrePresentCallback = void (*)(void *commandBuffer, void *drawableTexture, void *userData);

    class MetalRenderer;
    class MetalContext;
    class MetalWindow;
    class MetalVertexDeclaration;
    class MetalVertexBuffer;
    class MetalIndexBuffer;
    class MetalConstantBuffer;
    class MetalPixelBuffer1D;
    class MetalPixelBuffer2D;
    class MetalPixelBuffer3D;
    class MetalPixelBufferCubemap;
    class MetalBlendState;
    class MetalRasterizerState;
    class MetalDepthStencilState;
    class MetalSamplerState;
    class MetalVertexShader;
    class MetalHullShader;
    class MetalDomainShader;
    class MetalGeometryShader;
    class MetalPixelShader;
    class MetalComputeShader;
    class MetalStructuredBuffer;
    class MetalQuery;

    T3D_DECLARE_SMART_PTR(MetalRenderer);
    T3D_DECLARE_SMART_PTR(MetalContext);
    T3D_DECLARE_SMART_PTR(MetalWindow);
    T3D_DECLARE_SMART_PTR(MetalVertexDeclaration);
    T3D_DECLARE_SMART_PTR(MetalVertexBuffer);
    T3D_DECLARE_SMART_PTR(MetalIndexBuffer);
    T3D_DECLARE_SMART_PTR(MetalConstantBuffer);
    T3D_DECLARE_SMART_PTR(MetalPixelBuffer1D);
    T3D_DECLARE_SMART_PTR(MetalPixelBuffer2D);
    T3D_DECLARE_SMART_PTR(MetalPixelBuffer3D);
    T3D_DECLARE_SMART_PTR(MetalPixelBufferCubemap);
    T3D_DECLARE_SMART_PTR(MetalBlendState);
    T3D_DECLARE_SMART_PTR(MetalRasterizerState);
    T3D_DECLARE_SMART_PTR(MetalDepthStencilState);
    T3D_DECLARE_SMART_PTR(MetalSamplerState);
    T3D_DECLARE_SMART_PTR(MetalVertexShader);
    T3D_DECLARE_SMART_PTR(MetalHullShader);
    T3D_DECLARE_SMART_PTR(MetalDomainShader);
    T3D_DECLARE_SMART_PTR(MetalGeometryShader);
    T3D_DECLARE_SMART_PTR(MetalPixelShader);
    T3D_DECLARE_SMART_PTR(MetalComputeShader);
    T3D_DECLARE_SMART_PTR(MetalStructuredBuffer);
    T3D_DECLARE_SMART_PTR(MetalQuery);
}


#endif  /*__T3D_METAL_PREREQUISITES_H__*/
