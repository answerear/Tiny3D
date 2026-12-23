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


#ifndef __T3D_RMLUI_SYSTEM_H__
#define __T3D_RMLUI_SYSTEM_H__


#include "T3DRmlUiPrerequisites.h"
#include "T3DRmlModelAdapter.h"


namespace Tiny3D
{
    class RmlFileInterface;
    class RmlSystemInterface;
    class RmlRenderInterface;
    class RmlInputBridge;
    class RmlTextInputHandler;

    /**
     * \brief RmlUi 对 UISystem 的实现
     */
    class T3D_RMLUI_API RmlUiSystem : public UISystem
    {
    public:
        static RmlUiSystemPtr create();
        static RmlUiSystem *getInstance() { return sInstance; }

        const String &getName() const override;

        TResult startup() override;
        void shutdown() override;
        void update() override;
        void render(RHIContext *ctx, Camera *camera, RenderTarget *target, UIRenderPhase phase) override;
        bool isPointerOverUI() const override;
        bool wantsKeyboard() const override;
        void registerCanvas(RmlCanvas *canvas);
        void unregisterCanvas(RmlCanvas *canvas);

    private:
        friend class RmlCanvas;
        RmlUiSystem() = default;

        TResult createCanvasImpl(uint64_t id, Camera *camera, const UICanvasDesc &desc) override;
        TResult bindModelImpl(uint64_t id, const String &name, const UIState &initial) override;
        TResult setValueImpl(uint64_t id, const String &key, const UIValue &value) override;
        TResult declareActionImpl(uint64_t id, const String &name) override;
        void loadDocumentImpl(uint64_t id, const String &path) override;
        void closeCanvasImpl(uint64_t id) override;
        void releaseAllImpl() override;

        void ensureFont();
        void syncCanvas(RmlCanvas *canvas);
        void loadDocuments(RmlCanvas *canvas);
        void applyFileChanges();
        void reloadStyleSheets();
        void reloadDocuments(RmlCanvas *only = nullptr);
        void notePerformance();
        void toggleDebugger();
        void shutdownDebugger();
        Rml::Context *debuggerHost() const;
        static bool targetPixelSize(RenderTarget *target, int32_t &width, int32_t &height);

        static RmlUiSystem *sInstance;

        String  mName {"RmlUi"};
        bool    mInitialised {false};
        bool    mFontLoaded {false};
        bool    mFontWarned {false};

        RmlFileInterface *mFile {nullptr};
        RmlSystemInterface *mSystem {nullptr};
        RmlRenderInterface *mRender {nullptr};
        RmlInputBridge *mInput {nullptr};
        RmlTextInputHandler *mText {nullptr};

        TArray<RmlCanvas *> mCanvases {};
        struct ManagedCanvas
        {
            RmlCanvas *canvas {nullptr};
            RmlModelAdapter model;
            bool reload {false};
        };
        TMap<uint64_t, ManagedCanvas> mManaged;
        bool mDebuggerReady {false};
        bool mDpLogged {false};
        bool mPerfReady {false};
        double mUpdateMs {0};
        double mRenderMs {0};
        int64_t mPerfOriginMs {0};
    };
}


#endif  /*__T3D_RMLUI_SYSTEM_H__*/
