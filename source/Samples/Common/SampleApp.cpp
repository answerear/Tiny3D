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

#include "SampleApp.h"
#include <cstdio>


using namespace Tiny3D;

SampleApp *app = nullptr;


SampleWindowApp::SampleWindowApp()
{
    app = this;
}

SampleWindowApp::~SampleWindowApp()
{
    app = nullptr;
}

TResult SampleWindowApp::go(int32_t argc, char *argv[])
{
    TResult ret;

    Tiny3D::Agent *theEngine = T3D_NEW Tiny3D::Agent();

    ret = theEngine->init(argc, argv, true, true);
    if (ret == T3D_OK)
        theEngine->run();

    T3D_SAFE_DELETE(theEngine);

    return ret;
}

TResult SampleWindowApp::applicationDidFinishLaunching(int32_t argc, char *argv[])
{
    return T3D_OK;
}

void SampleWindowApp::applicationDidEnterBackground()
{
    T3D_AGENT.appDidEnterBackground();
}

void SampleWindowApp::applicationWillEnterForeground()
{
    T3D_AGENT.appWillEnterForeground();
}

void SampleWindowApp::applicationWillTerminate()
{

}

void SampleWindowApp::applicationLowMemory()
{

}

bool SampleWindowApp::pollEvents()
{
    bool running = Tiny3D::WindowApplication::pollEvents();
    if (running)
    {
        updateTitleBarFPS();
    }
    return running;
}

bool SampleWindowApp::processEvents(const Tiny3D::AppEvent &event)
{
    bool running = Tiny3D::WindowApplication::processEvents(event);
    if (running)
    {
        T3D_AGENT.processEvents(event);
    }
    return running;
}

String SampleWindowApp::formatBaseWindowTitle(const String &rawTitle)
{
    static const String kDefaultTitle = "Tiny3D Sample";
    const String sampleName(TINY3D_SAMPLE_NAME);
    if (sampleName.empty() || sampleName == kDefaultTitle)
    {
        return rawTitle;
    }

    String result = rawTitle;
    const size_t pos = result.find(kDefaultTitle);
    if (pos != String::npos)
    {
        result.replace(pos, kDefaultTitle.size(), sampleName);
    }
    return result;
}

void SampleWindowApp::updateTitleBarFPS()
{
    RenderWindowPtr window = T3D_AGENT.getDefaultRenderWindow();
    if (window == nullptr)
    {
        return;
    }

    if (!mTitleInitialized)
    {
        const String rawTitle = window->getTitle();
        mBaseWindowTitle = formatBaseWindowTitle(rawTitle);
        if (mBaseWindowTitle != rawTitle)
        {
            window->setTitle(mBaseWindowTitle);
        }
        mTitleInitialized = true;
    }

    const FPSStats &stats = T3D_AGENT.getFPSStats();
    if (stats.sampleCount == 0 || stats.sampleCount == mLastFPSSampleCount)
    {
        return;
    }
    mLastFPSSampleCount = stats.sampleCount;

    const double currentFPS = T3D_AGENT.getCurrentFPS();
    const double avgFPS = T3D_AGENT.getAverageFPS();
    const double maxFPS = T3D_AGENT.getMaxFPS();
    const double minFPS = T3D_AGENT.getMinFPS();

    char titleBuf[512];
    snprintf(titleBuf, sizeof(titleBuf),
        "%s | FPS: %.1f (Avg: %.1f, Max: %.1f, Min: %.1f)",
        mBaseWindowTitle.c_str(), currentFPS, avgFPS, maxFPS, minFPS);
    window->setTitle(titleBuf);
}

//------------------------------------------------------------------------------

SampleConsoleApp::SampleConsoleApp()
{
    app = this;
}

SampleConsoleApp::~SampleConsoleApp()
{
    app = nullptr;
}

TResult SampleConsoleApp::go(int32_t argc, char *argv[])
{
    TResult ret;

    Tiny3D::Agent *theEngine = T3D_NEW Tiny3D::Agent();

    Settings settings;
    settings.pluginSettings.pluginPath = ".";
    settings.pluginSettings.plugins.emplace_back("FileSystemArchive");
    settings.pluginSettings.plugins.emplace_back("NullRenderer");
    settings.renderSettings.renderer = RHIRenderer::NULLRENDERER;
    ret = theEngine->init(argc, argv, true, false, settings);
    if (ret == T3D_OK)
        theEngine->run();

    T3D_SAFE_DELETE(theEngine);

    return ret;
}

TResult SampleConsoleApp::applicationDidFinishLaunching(int32_t argc, char *argv[])
{
    return T3D_OK;
}

void SampleConsoleApp::applicationDidEnterBackground()
{
    T3D_AGENT.appDidEnterBackground();
}

void SampleConsoleApp::applicationWillEnterForeground()
{
    T3D_AGENT.appWillEnterForeground();
}

void SampleConsoleApp::applicationWillTerminate()
{

}

void SampleConsoleApp::applicationLowMemory()
{

}
