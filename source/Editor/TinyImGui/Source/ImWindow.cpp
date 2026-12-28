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


#include "ImWindow.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    ImWindow *ImWindow::msFocusedWindow = nullptr;
    ImWindow *ImWindow::msActiveFocusedWindow = nullptr;
    ImWindow *ImWindow::msHoveredWindow = nullptr;

    //--------------------------------------------------------------------------

    void ImWindow::resetFrameFocusState()
    {
        msActiveFocusedWindow = nullptr;
        msHoveredWindow = nullptr;
    }

    //--------------------------------------------------------------------------

    ImWindow *ImWindow::getActiveFocusedWindow()
    {
        return msActiveFocusedWindow;
    }

    //--------------------------------------------------------------------------

    ImWindow *ImWindow::getHoveredWindow()
    {
        return msHoveredWindow;
    }
    
    //--------------------------------------------------------------------------

    ImWindow *ImWindow::getFocusedWindow()
    {
        return msFocusedWindow;
    }

    //--------------------------------------------------------------------------

    ImWindow::~ImWindow()
    {
        if (msActiveFocusedWindow == this)
        {
            msActiveFocusedWindow = nullptr;
        }
        if (msHoveredWindow == this)
        {
            msHoveredWindow = nullptr;
        }
        if (msFocusedWindow == this)
        {
            msFocusedWindow = nullptr;
        }
    }

    //--------------------------------------------------------------------------

    bool ImWindow::onGUIBegin()
    {
        PushWidgetID();
        if (!ImGui::Begin(getName().c_str(), &mVisible))
        {
            ImGui::End();
            PopWidgetID();
            return false;
        }

        updateFocusAndHoverState();
        checkFocused();

        return true;
    }

    //--------------------------------------------------------------------------

    void ImWindow::onGUI()
    {
        
    }

    //--------------------------------------------------------------------------

    void ImWindow::onGUIEnd()
    {
        ImGui::End();
        PopWidgetID();
    }

    //--------------------------------------------------------------------------

    void ImWindow::onDestroy()
    {
        if (msActiveFocusedWindow == this)
        {
            msActiveFocusedWindow = nullptr;
        }
        if (msHoveredWindow == this)
        {
            msHoveredWindow = nullptr;
        }
        if (msFocusedWindow == this)
        {
            msFocusedWindow = nullptr;
        }
        ImWidget::onDestroy();
    }

    //--------------------------------------------------------------------------

    void ImWindow::updateFocusAndHoverState()
    {
        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))
        {
            msActiveFocusedWindow = this;
            msFocusedWindow = this;
        }

        if (ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows))
        {
            msHoveredWindow = this;
        }
    }

    //--------------------------------------------------------------------------

    void ImWindow::checkFocused()
    {
        if (msFocusedWindow == nullptr)
        {
            msFocusedWindow = this;
        }
    }

    //--------------------------------------------------------------------------
}
