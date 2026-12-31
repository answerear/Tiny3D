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

#include "MetalRHIProbeApp.h"
#include "T3DMetalContext.h"

#if !__has_feature(objc_arc)
#error "MetalRHIProbeApp.mm must be compiled with ARC (-fobjc-arc)"
#endif

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>


using namespace Tiny3D;

MetalRHIProbeApp theApp;

namespace
{
    double NowMonotonicSeconds()
    {
        using Clock = std::chrono::steady_clock;
        const auto now = Clock::now().time_since_epoch();
        return std::chrono::duration<double>(now).count();
    }
}


MetalRHIProbeApp::MetalRHIProbeApp()
{
}

MetalRHIProbeApp::~MetalRHIProbeApp()
{
}

bool MetalRHIProbeApp::parseCaseName(int32_t argc, char *argv[])
{
    mCaseName.clear();
    for (int32_t i = 1; i < argc; ++i)
    {
        if (argv[i] == nullptr)
        {
            continue;
        }
        const std::string arg(argv[i]);
        // 跳过 macOS 启动附加参数，如 -NSDocumentRevisionsDebugMode
        if (arg == "-NSDocumentRevisionsDebugMode" && i + 1 < argc)
        {
            ++i;
            continue;
        }
        if (arg.rfind("--case=", 0) == 0)
        {
            mCaseName = arg.substr(7);
            continue;
        }
        if (arg == "--case" && i + 1 < argc && argv[i + 1] != nullptr)
        {
            mCaseName = argv[++i];
            continue;
        }
        if (!arg.empty() && arg[0] != '-' && mCaseName.empty())
        {
            mCaseName = arg;
            continue;
        }
    }
    return !mCaseName.empty();
}

void MetalRHIProbeApp::failCase(const std::string &reason)
{
    if (!mCaseFinished)
    {
        mCasePassed = false;
        mFailReason = reason;
        mCaseFinished = true;
    }
}

TResult MetalRHIProbeApp::go(int32_t argc, char *argv[])
{
    if (!parseCaseName(argc, argv))
    {
        fprintf(stderr, "MetalRHIProbe: missing case name (usage: MetalRHIProbe <case-name>)\n");
        printf("CASE <missing> FAIL\n");
        fflush(stdout);
        return T3D_ERR_INVALID_PARAM;
    }

    if (mCaseName == "first-frame")
    {
        mCase = createFirstFrameProbeCase();
    }
    else if (mCaseName == "clear-switch")
    {
        mCase = createClearSwitchProbeCase();
    }
    else if (mCaseName == "dynamic-write")
    {
        mCase = createDynamicWriteProbeCase();
    }
    else if (mCaseName == "reflection")
    {
        mCase = createReflectionProbeCase();
    }
    else if (mCaseName == "depth-msaa")
    {
        mCase = createDepthMsaaProbeCase();
    }
    else if (mCaseName == "blit-copy")
    {
        mCase = createBlitCopyProbeCase();
    }
    else if (mCaseName == "texture-upload")
    {
        mCase = createTextureUploadProbeCase();
    }
    else if (mCaseName == "subresources")
    {
        mCase = createSubresourcesProbeCase();
    }
    else if (mCaseName == "readonly-depth")
    {
        mCase = createReadOnlyDepthProbeCase();
    }
    else if (mCaseName == "resize")
    {
        mCase = createResizeProbeCase();
    }
    else if (mCaseName == "readback")
    {
        mCase = createReadbackProbeCase();
    }
    else if (mCaseName == "queries")
    {
        mCase = createQueriesProbeCase();
    }
    else if (mCaseName == "compute-uav")
    {
        mCase = createComputeUAVProbeCase();
    }
    else
    {
        fprintf(stderr, "MetalRHIProbe: unknown case '%s'\n", mCaseName.c_str());
        printf("CASE %s FAIL\n", mCaseName.c_str());
        fflush(stdout);
        return T3D_ERR_INVALID_PARAM;
    }

    const TResult initRet = SampleWindowApp::go(argc, argv);

    if (T3D_FAILED(initRet))
    {
        fprintf(stderr, "MetalRHIProbe: engine init failed (ret=%d)\n", static_cast<int>(initRet));
        printf("CASE %s FAIL\n", mCaseName.c_str());
        fflush(stdout);
        return initRet;
    }

    if (!mCaseFinished || !mCaseRecorded || !mCasePassed)
    {
        if (!mFailReason.empty())
        {
            fprintf(stderr, "MetalRHIProbe: case '%s' failed: %s\n",
                mCaseName.c_str(), mFailReason.c_str());
        }
        else
        {
            fprintf(stderr, "MetalRHIProbe: case '%s' did not complete verification\n",
                mCaseName.c_str());
        }
        printf("CASE %s FAIL\n", mCaseName.c_str());
        fflush(stdout);
        return T3D_ERR_FAIL;
    }

    printf("CASE %s PASS\n", mCaseName.c_str());
    fflush(stdout);
    return T3D_OK;
}

TResult MetalRHIProbeApp::applicationDidFinishLaunching(int32_t argc, char *argv[])
{
    (void)argc;
    (void)argv;

    RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
    if (renderer == nullptr || renderer->getName() != RHIRenderer::METAL)
    {
        failCase("active renderer is not Metal");
        return T3D_ERR_FAIL;
    }

    RHIContextPtr ctx = renderer->getContext();
    if (ctx == nullptr)
    {
        failCase("Metal RHIContext is null");
        return T3D_ERR_FAIL;
    }

    // 创建一个空场景确保管线正常走帧
    ScenePtr scene = T3D_SCENE_MGR.createScene("MetalRHIProbeScene");
    scene->init();
    T3D_SCENE_MGR.setCurrentScene(scene);

    if (mCase == nullptr)
    {
        failCase("probe case not initialized");
        return T3D_ERR_FAIL;
    }

    const TResult setupRet = mCase->setup(ctx);
    if (T3D_FAILED(setupRet))
    {
        failCase("case setup failed");
        return setupRet;
    }

    mStartTimeSec = NowMonotonicSeconds();
    return T3D_OK;
}

bool MetalRHIProbeApp::pollEvents()
{
    if (mCaseFinished)
    {
        return false;
    }

    ++mFrameCount;
    const double timeoutSec = (mCase != nullptr) ? mCase->getTimeoutSeconds() : 30.0;
    if (mStartTimeSec > 0.0 && (NowMonotonicSeconds() - mStartTimeSec) > timeoutSec)
    {
        failCase("probe timed out waiting for case completion");
        return false;
    }

    return SampleWindowApp::pollEvents();
}

void MetalRHIProbeApp::onRender()
{
    if (mCaseFinished || mWaitingForVerify || mCase == nullptr)
    {
        return;
    }

    RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
    RHIContextPtr ctx = (renderer != nullptr) ? renderer->getContext() : nullptr;
    if (ctx == nullptr)
    {
        failCase("RHIContext null in onRender");
        return;
    }

    const TResult ret = mCase->record(ctx);
    mCaseRecorded = true;
    mWaitingForVerify = true;
    if (T3D_FAILED(ret))
    {
        failCase("case record failed");
    }
}

void MetalRHIProbeApp::onPostRender()
{
    if (mCaseFinished || !mWaitingForVerify || mCase == nullptr)
    {
        return;
    }
    mWaitingForVerify = false;

    RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
    RHIContextPtr ctx = (renderer != nullptr) ? renderer->getContext() : nullptr;
    if (ctx == nullptr)
    {
        failCase("RHIContext null in onPostRender");
        return;
    }

    const TResult ret = mCase->verify(ctx);
    if (T3D_FAILED(ret))
    {
        failCase("case verify failed");
        return;
    }

    if (mCase->isComplete())
    {
        mCasePassed = true;
        mCaseFinished = true;
    }
}

void MetalRHIProbeApp::applicationWillTerminate()
{
    if (mCase != nullptr)
    {
        mCase->cleanup();
    }
}
