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

#include "T3DRmlUiSystem.h"

#include "T3DRmlCanvas.h"
#include "T3DRmlFileInterface.h"
#include "T3DRmlInputBridge.h"
#include "T3DRmlRenderInterface.h"
#include "T3DRmlSystemInterface.h"
#include "T3DRmlTextInputHandler.h"

#include "Application/T3DApplication.h"
#include "Device/T3DDeviceInfo.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/ElementDocument.h>
#if defined(T3D_RMLUI_DEBUGGER)
#include <RmlUi/Debugger/Debugger.h>
#endif

#include <algorithm>
#include <chrono>


namespace Tiny3D
{
    namespace
    {
        const char *kBuiltinFontPath = "NotoSansSC-Regular.otf";
        const char *kSampleFontPath = "assets/samples/ui/NotoSansSC-Regular.otf";
        const char *kFontFamily = "Noto Sans SC";

        bool targetHasStencil(RenderTarget *target)
        {
            if (target == nullptr)
            {
                return false;
            }

            const RenderTexturePtr depth = target->getDepthStencil();
            if (depth != nullptr && depth->getPixelBuffer() != nullptr)
            {
                const PixelFormat format = static_cast<PixelBuffer2D *>(depth->getPixelBuffer())->getDescriptor().format;
                return PixelFormatUtil::hasStencil(format);
            }

            // 窗口自带的深度不挂在 RenderTarget 上。D3D11 / GL4 / GLES3 窗口是 D24S8。
            // Vulkan 窗口是 D32，没有模板。
            if (target->getType() != RenderTarget::Type::E_RT_WINDOW)
            {
                return false;
            }

            const RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
            if (renderer == nullptr)
            {
                return false;
            }

            const String &name = renderer->getName();
            return name == RHIRenderer::DIRECT3D11
                || name == RHIRenderer::OPENGL4
                || name == RHIRenderer::OPENGLES3;
        }
    }

    RmlUiSystem *RmlUiSystem::sInstance = nullptr;

    //--------------------------------------------------------------------------

    RmlUiSystemPtr RmlUiSystem::create()
    {
        return T3D_NEW RmlUiSystem();
    }

    //--------------------------------------------------------------------------

    const String &RmlUiSystem::getName() const
    {
        return mName;
    }

    //--------------------------------------------------------------------------

    TResult RmlUiSystem::startup()
    {
        if (mInitialised)
        {
            return T3D_OK;
        }

        mFile = T3D_NEW RmlFileInterface();
        mSystem = T3D_NEW RmlSystemInterface();
        mRender = T3D_NEW RmlRenderInterface();
        mInput = T3D_NEW RmlInputBridge();
        mText = T3D_NEW RmlTextInputHandler();
        Rml::SetFileInterface(mFile);
        Rml::SetSystemInterface(mSystem);
        Rml::SetRenderInterface(mRender);
        Rml::SetTextInputHandler(mText);

        if (!Rml::Initialise())
        {
            T3D_LOG_ERROR(LOG_TAG_RMLUI, "Rml::Initialise() failed.");
            Rml::SetTextInputHandler(nullptr);
            T3D_DELETE mText;
            T3D_DELETE mInput;
            T3D_DELETE mRender;
            T3D_DELETE mSystem;
            T3D_DELETE mFile;
            mText = nullptr;
            mInput = nullptr;
            mRender = nullptr;
            mSystem = nullptr;
            mFile = nullptr;
            return T3D_ERR_FAIL;
        }

        if (Application::getInstancePtr() != nullptr)
        {
            T3D_APPLICATION.addEventListener(mInput);
        }

        mInitialised = true;
        sInstance = this;
        const Rml::String version = Rml::GetVersion();
        T3D_LOG_INFO(LOG_TAG_RMLUI, "RmlUi %s initialised.", version.c_str());
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void RmlUiSystem::shutdown()
    {
        if (!mInitialised)
        {
            return;
        }

        // context 还在时渲染接口必须活着。RHI 在这之后才销毁。
        T3D_LOG_INFO(LOG_TAG_RMLUI, "Rml::Shutdown() before RHI destroy.");
        releaseAll();
        Rml::SetTextInputHandler(nullptr);
        if (mInput != nullptr && Application::getInstancePtr() != nullptr)
        {
            T3D_APPLICATION.removeEventListener(mInput);
        }
        Rml::Shutdown();
        T3D_DELETE mText;
        T3D_DELETE mInput;
        T3D_DELETE mRender;
        T3D_DELETE mSystem;
        T3D_DELETE mFile;
        mText = nullptr;
        mInput = nullptr;
        mRender = nullptr;
        mSystem = nullptr;
        mFile = nullptr;
        mInitialised = false;
        mFontLoaded = false;
        if (sInstance == this)
        {
            sInstance = nullptr;
        }
    }

    //--------------------------------------------------------------------------

    void RmlUiSystem::ensureFont()
    {
        if (mFontLoaded)
        {
            return;
        }

        // 样例档案在 applicationDidFinishLaunching 才挂上，编辑器档案在打开工程时才挂上，
        // startup 时还读不到字体。先检查档案是否存在，避免每帧触发底层 Open 失败日志。
        Archive *archive = T3D_ASSET_MGR.getArchive();
        if (archive == nullptr)
        {
            return;
        }

        const char *fontPath = nullptr;
        if (archive->exists(kBuiltinFontPath))
        {
            fontPath = kBuiltinFontPath;
        }
        else if (archive->exists(kSampleFontPath))
        {
            fontPath = kSampleFontPath;
        }

        if (fontPath != nullptr)
        {
            mFontLoaded = Rml::LoadFontFace(fontPath, kFontFamily, Rml::Style::FontStyle::Normal,
                Rml::Style::FontWeight::Normal, true);
        }

        if (!mFontLoaded && !mFontWarned)
        {
            mFontWarned = true;
            T3D_LOG_WARNING(LOG_TAG_RMLUI, "LoadFontFace failed: %s",
                fontPath != nullptr ? fontPath : kBuiltinFontPath);
        }
    }

    //--------------------------------------------------------------------------

    bool RmlUiSystem::targetPixelSize(RenderTarget *target, int32_t &width, int32_t &height)
    {
        width = 0;
        height = 0;
        if (target == nullptr)
        {
            return false;
        }

        if (target->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            const RenderWindowPtr window = target->getRenderWindow();
            if (window == nullptr)
            {
                return false;
            }
            width = window->getDescriptor().Width;
            height = window->getDescriptor().Height;
        }
        else
        {
            const RenderTexturePtr texture = target->getRenderTexture();
            if (texture == nullptr)
            {
                return false;
            }
            width = static_cast<int32_t>(texture->getWidth());
            height = static_cast<int32_t>(texture->getHeight());
        }

        return width > 0 && height > 0;
    }

    //--------------------------------------------------------------------------

    void RmlUiSystem::syncCanvas(RmlCanvas *canvas)
    {
        Rml::Context *context = canvas->getContext();
        GameObject *owner = canvas->getGameObject();
        if (context == nullptr || owner == nullptr)
        {
            return;
        }

        CameraPtr camera = owner->getComponent<Camera>();
        if (camera == nullptr || camera->getRenderTarget() == nullptr)
        {
            return;
        }

        int32_t targetWidth = 0;
        int32_t targetHeight = 0;
        if (!targetPixelSize(camera->getRenderTarget(), targetWidth, targetHeight))
        {
            return;
        }

        const Viewport &viewport = camera->getViewport();
        const int32_t width = static_cast<int32_t>(static_cast<Real>(targetWidth) * viewport.Width);
        const int32_t height = static_cast<int32_t>(static_cast<Real>(targetHeight) * viewport.Height);
        if (width <= 0 || height <= 0)
        {
            return;
        }

        Real dpRatio = canvas->getDpRatio();
        if (dpRatio <= Real(0))
        {
#if defined(T3D_OS_ANDROID)
            dpRatio = DeviceInfo::getInstance().getScreenDPI() / Real(160);
#else
            dpRatio = DeviceInfo::getInstance().getScreenDPI() / Real(96);
#endif
            if (dpRatio <= Real(0))
            {
                dpRatio = Real(1);
            }
        }

        const Rml::Vector2i dimensions = context->GetDimensions();
        if (dimensions.x != width || dimensions.y != height)
        {
            context->SetDimensions(Rml::Vector2i(width, height));
        }
        if (context->GetDensityIndependentPixelRatio() != dpRatio)
        {
            context->SetDensityIndependentPixelRatio(dpRatio);
        }

        if (!mDpLogged)
        {
            mDpLogged = true;
            const float dpi = DeviceInfo::getInstance().getScreenDPI();
            T3D_LOG_INFO(LOG_TAG_RMLUI, "dp-ratio %.3f pixels %dx%d dpi %.1f",
                static_cast<double>(dpRatio), width, height, static_cast<double>(dpi));
        }
    }

    //--------------------------------------------------------------------------

    TResult RmlUiSystem::createCanvasImpl(uint64_t id, Camera *camera, const UICanvasDesc &desc)
    {
        GameObject *owner = camera->getGameObject();
        if (!mInitialised || !owner || !owner->isActiveInHierarchy()
            || owner->getComponent<Camera>().get() != camera)
            return T3D_ERR_INVALID_PARAM;
        if (owner->getComponent<RmlCanvas>() != nullptr)
            return T3D_ERR_DUPLICATED_ITEM;

        auto canvas = owner->addComponent<RmlCanvas>();
        if (!canvas || !canvas->getContext())
        {
            if (canvas)
                owner->removeComponent<RmlCanvas>();
            return T3D_ERR_FAIL;
        }
        canvas->mCanvasId = id;
        canvas->setDpRatio(desc.dpRatio);
        canvas->setSortOrder(desc.sortOrder);
        // Inspector 的历史序列化值与 UIRenderPhase 的顺序相反。
        canvas->setRenderMode(desc.phase == UIRenderPhase::kOverlay
            ? RmlCanvas::RenderMode::kOverlay : RmlCanvas::RenderMode::kBeforePostProcess);
        mManaged.try_emplace(id).first->second.canvas = canvas.get();
        return T3D_OK;
    }

    TResult RmlUiSystem::bindModelImpl(uint64_t id, const String &name, const UIState &initial)
    {
        auto &entry = mManaged.at(id);
        return entry.model.bind(entry.canvas->getContext(), name, initial);
    }

    TResult RmlUiSystem::setValueImpl(uint64_t id, const String &key, const UIValue &value)
    {
        return mManaged.at(id).model.setValue(key, value);
    }

    TResult RmlUiSystem::declareActionImpl(uint64_t id, const String &name)
    {
        return mManaged.at(id).model.declareAction(name, [this, id, name]() {
            auto entry = mManaged.find(id);
            if (entry != mManaged.end() && entry->second.canvas->mAcceptActions)
                queueAction(id, name);
        });
    }

    void RmlUiSystem::loadDocumentImpl(uint64_t id, const String &path)
    {
        auto &entry = mManaged.at(id);
        entry.reload = !entry.canvas->getDocuments().empty();
        entry.canvas->setDocuments({path});
    }

    void RmlUiSystem::closeCanvasImpl(uint64_t id)
    {
        auto it = mManaged.find(id);
        if (it == mManaged.end())
            return;
        RmlCanvas *canvas = it->second.canvas;
        GameObject *owner = canvas->getGameObject();
        unregisterCanvas(canvas);
        // 组件可能已被场景移到帧末销毁队列。不要删除随后新建的同类组件。
        if (owner && owner->getComponent<RmlCanvas>().get() == canvas)
            owner->removeComponent<RmlCanvas>();
    }

    void RmlUiSystem::loadDocuments(RmlCanvas *canvas)
    {
        if (canvas->documentsLoaded())
        {
            return;
        }

        Rml::Context *context = canvas->getContext();
        if (context == nullptr)
        {
            return;
        }

        const uint64_t id = canvas->mCanvasId;
        for (const String &path : canvas->getDocuments())
        {
            // 明确缺失的受管文档直接反馈给 Core，避免文件桥和解析器重复报告。
            if (id)
            {
                Archive *archive = T3D_ASSET_MGR.getArchive();
                if (!archive || !archive->exists(path))
                {
                    reportDocumentStatus(id, archive ? T3D_ERR_NOT_FOUND : T3D_ERR_FAIL,
                        archive ? "Document not found: " + path : "No asset archive");
                    continue;
                }
            }
            Rml::ElementDocument *document = context->LoadDocument(path);
            if (document == nullptr)
            {
                if (id)
                    reportDocumentStatus(id, T3D_ERR_FAIL, "LoadDocument failed: " + path);
                else
                {
                    T3D_LOG_WARNING(LOG_TAG_RMLUI, "Canvas %s: LoadDocument failed: %s",
                        canvas->getUUID().toString().c_str(), path.c_str());
                }
                continue;
            }
            document->Show();
            if (id)
                reportDocumentStatus(id, T3D_OK);
        }

        // 一批路径只尝试一次。失败时等待显式重试或文件变更，不能逐帧重复加载成功项。
        canvas->setDocumentsLoaded(true);
    }

    //--------------------------------------------------------------------------

    void RmlUiSystem::reloadStyleSheets()
    {
        for (RmlCanvas *canvas : mCanvases)
        {
            Rml::Context *context = (canvas != nullptr) ? canvas->getContext() : nullptr;
            if (context == nullptr)
            {
                continue;
            }

            const int count = context->GetNumDocuments();
            for (int i = 0; i < count; ++i)
            {
                Rml::ElementDocument *document = context->GetDocument(i);
                if (document != nullptr)
                {
                    document->ReloadStyleSheet();
                }
            }
        }
        T3D_LOG_INFO(LOG_TAG_RMLUI, "Reloaded stylesheets.");
    }

    //--------------------------------------------------------------------------

    Rml::Context *RmlUiSystem::debuggerHost() const
    {
        Rml::Context *host = nullptr;
        int32_t best = 0;
        bool found = false;
        for (RmlCanvas *canvas : mCanvases)
        {
            if (canvas == nullptr || canvas->getContext() == nullptr || !canvas->isActiveAndEnabled())
            {
                continue;
            }
            if (!found || canvas->getSortOrder() >= best)
            {
                found = true;
                best = canvas->getSortOrder();
                host = canvas->getContext();
            }
        }
        return host;
    }

    //--------------------------------------------------------------------------

    void RmlUiSystem::shutdownDebugger()
    {
#if defined(T3D_RMLUI_DEBUGGER)
        if (mDebuggerReady)
        {
            Rml::Debugger::Shutdown();
            mDebuggerReady = false;
        }
#else
        mDebuggerReady = false;
#endif
    }

    //--------------------------------------------------------------------------

    void RmlUiSystem::toggleDebugger()
    {
#if defined(T3D_RMLUI_DEBUGGER)
        Rml::Context *host = debuggerHost();
        if (host == nullptr)
        {
            return;
        }

        if (!mDebuggerReady)
        {
            if (!Rml::Debugger::Initialise(host))
            {
                T3D_LOG_WARNING(LOG_TAG_RMLUI, "Debugger::Initialise failed.");
                return;
            }
            mDebuggerReady = true;
            Rml::Debugger::SetVisible(false);
        }
        else
        {
            Rml::Debugger::SetContext(host);
        }

        const bool show = !Rml::Debugger::IsVisible();
        Rml::Debugger::SetVisible(show);
        T3D_LOG_INFO(LOG_TAG_RMLUI, "debugger %s", show ? "shown" : "hidden");
#endif
    }

    //--------------------------------------------------------------------------

    void RmlUiSystem::reloadDocuments(RmlCanvas *only)
    {
#if defined(T3D_RMLUI_DEBUGGER)
        const bool restore = mDebuggerReady;
        const bool visible = restore && Rml::Debugger::IsVisible();
#else
        const bool restore = false;
        const bool visible = false;
#endif
        shutdownDebugger();

        for (RmlCanvas *canvas : mCanvases)
        {
            if (canvas == nullptr || canvas->getContext() == nullptr || (only && only != canvas))
            {
                continue;
            }
            if (canvas->mCanvasId)
            {
                markDocumentPending(canvas->mCanvasId);
                mManaged.at(canvas->mCanvasId).reload = false;
            }
            canvas->getContext()->UnloadAllDocuments();
            canvas->setDocumentsLoaded(false);
            if (canvas->isActiveAndEnabled())
                loadDocuments(canvas);
        }

#if defined(T3D_RMLUI_DEBUGGER)
        if (restore)
        {
            Rml::Context *host = debuggerHost();
            if (host != nullptr && Rml::Debugger::Initialise(host))
            {
                mDebuggerReady = true;
                Rml::Debugger::SetVisible(visible);
            }
        }
#else
        (void)restore;
        (void)visible;
#endif
        T3D_LOG_INFO(LOG_TAG_RMLUI, "Reloaded documents.");
    }

    //--------------------------------------------------------------------------

    void RmlUiSystem::applyFileChanges()
    {
        if (mFile == nullptr || !T3D_AGENT.isPlaying())
        {
            return;
        }

        const RmlFileInterface::Change change = mFile->pollChanges();
        if (change == RmlFileInterface::Change::Style)
        {
            reloadStyleSheets();
        }
        else if (change == RmlFileInterface::Change::Document)
        {
            reloadDocuments();
        }
    }

    //--------------------------------------------------------------------------

    void RmlUiSystem::notePerformance()
    {
        const auto now = std::chrono::steady_clock::now().time_since_epoch();
        const int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
        if (mPerfOriginMs == 0)
        {
            mPerfOriginMs = ms;
        }

        if (mPerfReady && mRender != nullptr && ms - mPerfOriginMs >= 1000)
        {
            T3D_LOG_INFO(LOG_TAG_RMLUI, "perf frame geometries=%d draws=%d update=%.3fms render=%.3fms",
                mRender->geometryCount(), mRender->frameDraws(), mUpdateMs, mRenderMs);
            mPerfOriginMs = ms;
        }

        if (mRender != nullptr)
        {
            mRender->resetFrameDraws();
        }
        mUpdateMs = 0;
        mRenderMs = 0;
        mPerfReady = true;
    }

    //--------------------------------------------------------------------------

    void RmlUiSystem::update()
    {
        if (!mInitialised)
        {
            return;
        }

        if (mCanvases.empty())
        {
            if (mInput != nullptr)
            {
                mInput->clear();
            }
            if (mRender != nullptr)
            {
                mRender->resetFrameDraws();
            }
            mUpdateMs = 0;
            mRenderMs = 0;
            mPerfReady = false;
            mPerfOriginMs = 0;
            return;
        }

        notePerformance();

        if (Input::getInstancePtr() != nullptr && T3D_INPUT.isEnabled() && T3D_INPUT.getKeyDown(TKEY_F8))
        {
            toggleDebugger();
        }

        if (mInput != nullptr)
        {
            const bool enabled = (Input::getInstancePtr() == nullptr) || T3D_INPUT.isEnabled();
            if (!enabled)
            {
                mInput->clear();
                // 上一帧布局过程中产生、尚未派发的动作同样不能穿过禁用边界。
                for (const auto &entry : mManaged)
                    discardActions(entry.first);
            }
            else
            {
                mInput->dispatch(mCanvases, mText);
            }
        }

        dispatchActions();
        ensureFont();
        applyFileChanges();
        for (RmlCanvas *canvas : mCanvases)
        {
            if (canvas == nullptr || !canvas->isActiveAndEnabled() || canvas->getContext() == nullptr)
            {
                continue;
            }

            syncCanvas(canvas);
            if (canvas->mCanvasId)
            {
                auto &entry = mManaged.at(canvas->mCanvasId);
                entry.model.flush();
                if (entry.reload)
                    reloadDocuments(canvas);
            }
            loadDocuments(canvas);
            const auto started = std::chrono::steady_clock::now();
            canvas->getContext()->Update();
            mUpdateMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        }
    }

    //--------------------------------------------------------------------------

    void RmlUiSystem::render(RHIContext *ctx, Camera *camera, RenderTarget *target, UIRenderPhase phase)
    {
        if (!mInitialised || ctx == nullptr || camera == nullptr || target == nullptr)
        {
            return;
        }

        GameObject *owner = camera->getGameObject();
        TArray<RmlCanvas *> canvases;
        for (RmlCanvas *canvas : mCanvases)
        {
            if (canvas == nullptr || canvas->getContext() == nullptr || canvas->getGameObject() != owner)
            {
                continue;
            }
            if (!canvas->isActiveAndEnabled() || canvas->getRenderPhase() != phase)
            {
                continue;
            }
            canvases.push_back(canvas);
        }
        if (canvases.empty())
        {
            return;
        }

        std::stable_sort(canvases.begin(), canvases.end(), [](RmlCanvas *lhs, RmlCanvas *rhs)
        {
            return lhs->getSortOrder() < rhs->getSortOrder();
        });

        int32_t targetWidth = 0;
        int32_t targetHeight = 0;
        if (!targetPixelSize(target, targetWidth, targetHeight))
        {
            return;
        }

        const Viewport &viewport = camera->getViewport();
        const int32_t originX = static_cast<int32_t>(static_cast<Real>(targetWidth) * viewport.Left);
        const int32_t originY = static_cast<int32_t>(static_cast<Real>(targetHeight) * viewport.Top);
        const int32_t width = static_cast<int32_t>(static_cast<Real>(targetWidth) * viewport.Width);
        const int32_t height = static_cast<int32_t>(static_cast<Real>(targetHeight) * viewport.Height);
        if (width <= 0 || height <= 0)
        {
            return;
        }

        ctx->setRenderTarget(target);
        ctx->setViewport(viewport);
        ctx->beginPass();
        const auto started = std::chrono::steady_clock::now();
        if (mRender->beginFrame(ctx, width, height, originX, originY, targetHasStencil(target)))
        {
            for (RmlCanvas *canvas : canvases)
            {
                canvas->getContext()->Render();
            }
            mRender->endFrame();
        }
        mRenderMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        ctx->endPass();
    }

    //--------------------------------------------------------------------------

    bool RmlUiSystem::isPointerOverUI() const
    {
        for (RmlCanvas *canvas : mCanvases)
        {
            if (canvas && canvas->mAcceptActions && canvas->getContext() && canvas->getContext()->IsMouseInteracting())
            {
                return true;
            }
        }
        return false;
    }

    //--------------------------------------------------------------------------

    bool RmlUiSystem::wantsKeyboard() const
    {
        return mText != nullptr && mText->isActive();
    }

    //--------------------------------------------------------------------------

    void RmlUiSystem::releaseAllImpl()
    {
        shutdownDebugger();
        if (mInput)
            mInput->clear();
        while (!mManaged.empty())
            closeCanvasImpl(mManaged.begin()->first);
        TArray<RmlCanvas *> canvases = mCanvases;
        mCanvases.clear();
        for (RmlCanvas *canvas : canvases)
        {
            if (canvas != nullptr)
            {
                canvas->releaseContext();
            }
        }
    }

    //--------------------------------------------------------------------------

    void RmlUiSystem::registerCanvas(RmlCanvas *canvas)
    {
        if (canvas == nullptr)
        {
            return;
        }
        if (std::find(mCanvases.begin(), mCanvases.end(), canvas) == mCanvases.end())
        {
            mCanvases.push_back(canvas);
        }
    }

    //--------------------------------------------------------------------------

    void RmlUiSystem::unregisterCanvas(RmlCanvas *canvas)
    {
        auto found = std::find(mCanvases.begin(), mCanvases.end(), canvas);
        if (found != mCanvases.end())
        {
            mCanvases.erase(found);
            shutdownDebugger();
            const uint64_t id = canvas->mCanvasId;
            if (id)
                invalidateCanvas(id);
            canvas->releaseContext();
            // 模型 getter 和集合定义必须活得比它们所属的 Context 久。
            if (id)
            {
                mManaged.erase(id);
                canvas->mCanvasId = 0;
            }
        }
    }

    //--------------------------------------------------------------------------
}
