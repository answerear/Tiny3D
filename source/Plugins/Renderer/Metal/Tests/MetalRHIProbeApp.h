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

#ifndef __METAL_RHI_PROBE_APP_H__
#define __METAL_RHI_PROBE_APP_H__


#include "SampleApp.h"
#include <memory>
#include <string>


namespace Tiny3D
{
    class IMetalProbeCase
    {
    public:
        virtual ~IMetalProbeCase() = default;
        virtual const char *getName() const = 0;
        virtual TResult setup(RHIContext *ctx) = 0;
        virtual TResult record(RHIContext *ctx) = 0;
        virtual TResult verify(RHIContext *ctx) = 0;
        virtual bool isComplete() const { return true; }
        virtual double getTimeoutSeconds() const { return 30.0; }
        virtual void cleanup() = 0;
    };

    std::unique_ptr<IMetalProbeCase> createFirstFrameProbeCase();
    std::unique_ptr<IMetalProbeCase> createClearSwitchProbeCase();
    std::unique_ptr<IMetalProbeCase> createDynamicWriteProbeCase();
    std::unique_ptr<IMetalProbeCase> createReflectionProbeCase();
    std::unique_ptr<IMetalProbeCase> createDepthMsaaProbeCase();
    std::unique_ptr<IMetalProbeCase> createBlitCopyProbeCase();
    std::unique_ptr<IMetalProbeCase> createTextureUploadProbeCase();
    std::unique_ptr<IMetalProbeCase> createSubresourcesProbeCase();
    std::unique_ptr<IMetalProbeCase> createReadOnlyDepthProbeCase();
    std::unique_ptr<IMetalProbeCase> createResizeProbeCase();
    std::unique_ptr<IMetalProbeCase> createReadbackProbeCase();
    std::unique_ptr<IMetalProbeCase> createQueriesProbeCase();
    std::unique_ptr<IMetalProbeCase> createComputeUAVProbeCase();
}


class MetalRHIProbeApp : public SampleWindowApp
{
public:
    MetalRHIProbeApp();
    ~MetalRHIProbeApp() override;

    TResult go(int32_t argc, char *argv[]) override;

protected:
    TResult applicationDidFinishLaunching(int32_t argc, char *argv[]) override;
    void applicationWillTerminate() override;
    bool pollEvents() override;
    void onRender() override;
    void onPostRender() override;

private:
    bool parseCaseName(int32_t argc, char *argv[]);
    void failCase(const std::string &reason);

    std::string                               mCaseName;
    std::unique_ptr<Tiny3D::IMetalProbeCase>  mCase;
    bool                                      mCaseRecorded {false};
    bool                                      mWaitingForVerify {false};
    bool                                      mCaseFinished {false};
    bool                                      mCasePassed {false};
    std::string                               mFailReason;
    uint32_t                                  mFrameCount {0};
    double                                    mStartTimeSec {0.0};
};


#endif  /*__METAL_RHI_PROBE_APP_H__*/
