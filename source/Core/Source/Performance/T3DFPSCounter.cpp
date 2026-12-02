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

#include "Performance/T3DFPSCounter.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    FPSCounter::FPSCounter(int64_t sampleIntervalUs)
    {
        if (sampleIntervalUs > 0)
        {
            mSampleIntervalUs = sampleIntervalUs;
        }
    }

    //--------------------------------------------------------------------------

    void FPSCounter::setSampleIntervalUs(int64_t sampleIntervalUs)
    {
        if (sampleIntervalUs > 0)
        {
            mSampleIntervalUs = sampleIntervalUs;
        }
    }

    //--------------------------------------------------------------------------

    void FPSCounter::beginFrame()
    {
        const int64_t now = DateTime::currentMicroSeconds();

        if (!mStarted)
        {
            mStarted = true;
            mWindowStartUs = now;
            mLastTickUs = now;
            mResumed = false;
        }
        else if (mResumed)
        {
            mWindowStartUs = now;
            mLastTickUs = now;
            mWindowFrames = 0;
            mResumed = false;
        }
    }

    //--------------------------------------------------------------------------

    void FPSCounter::tick()
    {
        const int64_t now = DateTime::currentMicroSeconds();

        if (!mStarted)
        {
            mStarted = true;
            mWindowStartUs = now;
            mLastTickUs = now;
            mResumed = false;
            return;
        }

        int64_t frameUs = now - mLastTickUs;
        if (frameUs < 0)
        {
            frameUs = 0;
        }

        mLastTickUs = now;
        mTotalActiveUs += frameUs;
        ++mStats.frameCount;
        ++mWindowFrames;

        if (mTotalActiveUs > 0)
        {
            mStats.averageFPS = static_cast<double>(mStats.frameCount) * 1000000.0
                / static_cast<double>(mTotalActiveUs);
        }

        const int64_t windowElapsedUs = now - mWindowStartUs;
        if (windowElapsedUs >= mSampleIntervalUs && windowElapsedUs > 0)
        {
            const double windowFPS = static_cast<double>(mWindowFrames) * 1000000.0
                / static_cast<double>(windowElapsedUs);
            mStats.currentFPS = windowFPS;
            ++mStats.sampleCount;

            if (mStats.sampleCount == 1)
            {
                mStats.maxFPS = windowFPS;
                mStats.minFPS = windowFPS;
            }
            else
            {
                if (windowFPS > mStats.maxFPS)
                {
                    mStats.maxFPS = windowFPS;
                }
                if (windowFPS < mStats.minFPS)
                {
                    mStats.minFPS = windowFPS;
                }
            }

            mWindowStartUs = now;
            mWindowFrames = 0;
        }
        else if (mStats.sampleCount == 0 && mStats.averageFPS > 0.0)
        {
            // 首个采样窗口尚未满时提供临时估算值，待首个完整窗口完成后覆盖 max/min
            mStats.currentFPS = mStats.averageFPS;
            mStats.maxFPS = mStats.averageFPS;
            mStats.minFPS = mStats.averageFPS;
        }
    }

    //--------------------------------------------------------------------------

    void FPSCounter::notifyResume()
    {
        mResumed = true;
    }

    //--------------------------------------------------------------------------

    void FPSCounter::reset()
    {
        mStats = FPSStats {};
        mWindowStartUs = 0;
        mLastTickUs = 0;
        mTotalActiveUs = 0;
        mWindowFrames = 0;
        mStarted = false;
        mResumed = false;
    }
}
