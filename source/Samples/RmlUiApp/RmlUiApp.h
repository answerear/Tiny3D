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

#ifndef __RMLUI_APP_H__
#define __RMLUI_APP_H__


#include "../Common/SampleApp.h"


class RmlUiApp : public SampleWindowApp
{
public:
    RmlUiApp() = default;
    ~RmlUiApp() override;

    bool pollEvents() override;

protected:
    TResult applicationDidFinishLaunching(int32_t argc, char *argv[]) override;
    void applicationWillTerminate() override;

private:
    struct HudState
    {
        int32_t clicks {0};
        int32_t hp {86};
        int32_t score {120};
        Tiny3D::UIList items;
    };

    TResult bindHud();
    void publish(const String &key, const Tiny3D::UIValue &value);
    void stopUI();

    HudState mHud;
    Tiny3D::UICanvas mCanvas;
    Tiny3D::UIConnection mPing, mHit, mAddScore, mAddItem, mRemoveItem;
};


#endif  /*__RMLUI_APP_H__*/
