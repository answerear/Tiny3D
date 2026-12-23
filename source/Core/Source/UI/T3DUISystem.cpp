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


#include "UI/T3DUISystem.h"
#include "Component/T3DCamera.h"
#include "Kernel/T3DAgent.h"
#include <algorithm>
#include <cmath>
#include <utility>


namespace Tiny3D
{
    namespace
    {
        bool validName(const String &name)
        {
            auto letter = [](char c) {
                return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
            };
            return !name.empty() && letter(name.front())
                && std::all_of(name.begin(), name.end(), [letter](char c) {
                    return letter(c) || (c >= '0' && c <= '9') || c == '_';
                });
        }

        struct Field
        {
            size_t type;
            TMap<String, UIScalarKind> columns;

            bool accepts(const UIValue &value) const
            {
                if (value.valueless_by_exception() || type != value.index())
                    return false;
                const UIList *list = std::get_if<UIList>(&value);
                if (!list)
                    return true;
                if (columns.empty() || columns != list->columns)
                    return false;
                for (const auto &row : list->rows)
                {
                    if (row.size() != columns.size())
                        return false;
                    for (const auto &cell : row)
                    {
                        auto col = columns.find(cell.first);
                        if (col == columns.end() || cell.second.index() != static_cast<size_t>(col->second))
                            return false;
                    }
                }
                return true;
            }
        };

        struct Action
        {
            uint64_t serial {0};
            // 派发期间保持同一可调用对象存活，允许回调取消自身或关闭画布。
            std::shared_ptr<TFunction<void()>> callback;
        };

        struct CanvasRecord
        {
            String camera;
            String model;
            TMap<String, Field> fields;
            TMap<String, Action> actions;
            UIDocumentStatus document;
            uint64_t generation {0};
            String lastError;

            // 只记录身份与类型，不打印界面值（可能含用户输入）。重复失败不逐帧刷屏。
            TResult fail(uint64_t id, TResult result, const char *operation, const String &key,
                size_t expected = std::variant_npos, size_t actual = std::variant_npos)
            {
                auto type = [](size_t index) {
                    constexpr const char *names[] = {"bool", "int32", "float", "String", "UIList"};
                    return index < std::variant_size_v<UIValue> ? names[index] : "-";
                };
                String error = String(operation) + ":" + key + ":" + std::to_string(result);
                if (lastError != error)
                {
                    lastError = std::move(error);
                    T3D_LOG_WARNING("UI", "%s failed (%d): camera=%s canvas=%llu document=%s model=%s key=%s expected=%s actual=%s",
                        operation, result, camera.c_str(), static_cast<unsigned long long>(id), document.path.c_str(),
                        model.c_str(), key.c_str(), type(expected), type(actual));
                }
                return result;
            }

            Action *subscription(uint64_t serial)
            {
                for (auto &entry : actions)
                {
                    if (serial && entry.second.serial == serial)
                        return &entry.second;
                }
                return nullptr;
            }
        };

        struct PendingAction
        {
            uint64_t canvas;
            uint64_t generation;
            uint64_t serial;
        };
    }

    struct UISystem::State
    {
        uint64_t systemId {0};
        uint64_t nextCanvas {0};
        uint64_t nextSubscription {0};
        TMap<uint64_t, CanvasRecord> canvases;
        TArray<PendingAction> pending;
        TArray<uint64_t> closing;
        bool dispatching {false};
        bool releasing {false};
    };

    UISystem::UISystem() : mState(std::make_unique<State>())
    {
        static uint64_t nextSystem = 0;
        mState->systemId = ++nextSystem;
    }

    UISystem::~UISystem() = default;

    TResult UISystem::createCanvas(Camera *camera, const UICanvasDesc &desc, UICanvas &out)
    {
        if (!camera)
            return T3D_ERR_INVALID_POINTER;
        if (out.valid())
            return T3D_ERR_DUPLICATED_ITEM;
        if ((desc.phase != UIRenderPhase::kOverlay && desc.phase != UIRenderPhase::kBeforePostProcess)
            || !std::isfinite(desc.dpRatio) || mState->releasing
            || !Agent::getInstancePtr() || T3D_AGENT.getUISystem() != this)
            return T3D_ERR_INVALID_PARAM;

        const uint64_t id = ++mState->nextCanvas;
        const TResult result = createCanvasImpl(id, camera, desc);
        if (T3D_FAILED(result))
            return result;
        mState->canvases.try_emplace(id).first->second.camera = camera->getUUID().toString();
        out.mSystemId = mState->systemId;
        out.mCanvasId = id;
        return T3D_OK;
    }

    UISystem *UICanvas::resolve() const
    {
        Agent *agent = Agent::getInstancePtr();
        UISystem *ui = (agent && mCanvasId) ? agent->getUISystem() : nullptr;
        if (!ui || ui->mState->systemId != mSystemId || !ui->mState->canvases.count(mCanvasId))
            return nullptr;
        return ui;
    }

    bool UICanvas::valid() const
    {
        return resolve() != nullptr;
    }

    TResult UICanvas::bindModel(const String &name, const UIState &initial)
    {
        UISystem *ui = resolve();
        if (!ui)
            return T3D_ERR_INVALID_ID;
        auto &record = ui->mState->canvases.at(mCanvasId);
        if (!record.model.empty())
            return record.fail(mCanvasId, T3D_ERR_DUPLICATED_ITEM, "bindModel", name);
        if (!validName(name) || record.document.state != UIDocumentState::kEmpty)
            return record.fail(mCanvasId, T3D_ERR_INVALID_PARAM, "bindModel", name);

        TMap<String, Field> fields;
        for (const auto &item : initial)
        {
            Field field {item.second.index(), {}};
            if (const auto *list = std::get_if<UIList>(&item.second))
            {
                for (const auto &column : list->columns)
                {
                    if (!validName(column.first) || static_cast<size_t>(column.second) >= std::variant_size_v<UIScalar>)
                        return record.fail(mCanvasId, T3D_ERR_INVALID_PARAM, "bindModel", name + "." + item.first + "." + column.first);
                }
                field.columns = list->columns;
            }
            if (!validName(item.first) || !field.accepts(item.second))
                return record.fail(mCanvasId, T3D_ERR_INVALID_PARAM, "bindModel", name + "." + item.first);
            fields.emplace(item.first, std::move(field));
        }
        const TResult result = ui->bindModelImpl(mCanvasId, name, initial);
        if (T3D_FAILED(result))
            return record.fail(mCanvasId, result, "bindModel", name);
        record.model = name;
        record.fields = std::move(fields);
        return result;
    }

    TResult UICanvas::setValue(const String &key, const UIValue &value)
    {
        UISystem *ui = resolve();
        if (!ui)
            return T3D_ERR_INVALID_ID;
        auto &record = ui->mState->canvases.at(mCanvasId);
        const auto field = record.fields.find(key);
        if (field == record.fields.end())
            return record.fail(mCanvasId, T3D_ERR_NOT_FOUND, "setValue", key);
        if (!field->second.accepts(value))
            return record.fail(mCanvasId, T3D_ERR_INVALID_PARAM, "setValue", key, field->second.type, value.index());
        const TResult result = ui->setValueImpl(mCanvasId, key, value);
        return T3D_FAILED(result) ? record.fail(mCanvasId, result, "setValue", key) : result;
    }

    TResult UICanvas::onAction(const String &name, TFunction<void()> fn, UIConnection &out)
    {
        UISystem *ui = resolve();
        if (!ui)
            return T3D_ERR_INVALID_ID;
        auto &record = ui->mState->canvases.at(mCanvasId);
        if (!fn || !validName(name) || record.model.empty())
            return record.fail(mCanvasId, T3D_ERR_INVALID_PARAM, "onAction", name);
        auto it = record.actions.find(name);
        if (out.connected() || record.fields.count(name) || (it != record.actions.end() && it->second.callback))
            return record.fail(mCanvasId, T3D_ERR_DUPLICATED_ITEM, "onAction", name);
        if (it == record.actions.end())
        {
            if (record.document.state != UIDocumentState::kEmpty)
                return record.fail(mCanvasId, T3D_ERR_INVALID_PARAM, "onAction", name);
            const TResult result = ui->declareActionImpl(mCanvasId, name);
            if (T3D_FAILED(result))
                return record.fail(mCanvasId, result, "onAction", name);
            it = record.actions.try_emplace(name).first;
        }
        it->second.callback = std::make_shared<TFunction<void()>>(std::move(fn));
        it->second.serial = ++ui->mState->nextSubscription;
        out.mCanvas = *this;
        out.mConnectionId = it->second.serial;
        return T3D_OK;
    }

    UIConnection::UIConnection(UIConnection &&other) noexcept
    {
        *this = std::move(other);
    }

    UIConnection &UIConnection::operator=(UIConnection &&other) noexcept
    {
        if (this != &other)
        {
            disconnect();
            mCanvas = other.mCanvas;
            mConnectionId = std::exchange(other.mConnectionId, 0);
        }
        return *this;
    }

    UIConnection::~UIConnection()
    {
        disconnect();
    }

    bool UIConnection::connected() const
    {
        UISystem *ui = mConnectionId ? mCanvas.resolve() : nullptr;
        return ui && ui->mState->canvases.at(mCanvas.mCanvasId).subscription(mConnectionId);
    }

    void UIConnection::disconnect()
    {
        const uint64_t serial = std::exchange(mConnectionId, 0);
        if (UISystem *ui = serial ? mCanvas.resolve() : nullptr)
        {
            if (auto *action = ui->mState->canvases.at(mCanvas.mCanvasId).subscription(serial))
            {
                action->serial = 0;
                action->callback.reset();
            }
        }
    }

    TResult UICanvas::loadDocument(const String &path)
    {
        UISystem *ui = resolve();
        if (!ui)
            return T3D_ERR_INVALID_ID;
        if (path.empty())
            return T3D_ERR_INVALID_PARAM;
        const auto &doc = ui->mState->canvases.at(mCanvasId).document;
        if (!doc.path.empty())
            return doc.path == path ? T3D_OK : T3D_ERR_INVALID_PARAM;
        ui->requestDocument(mCanvasId, path);
        return T3D_OK;
    }

    TResult UICanvas::reloadDocument()
    {
        UISystem *ui = resolve();
        if (!ui)
            return T3D_ERR_INVALID_ID;
        const auto &doc = ui->mState->canvases.at(mCanvasId).document;
        if (doc.path.empty())
            return T3D_ERR_INVALID_PARAM;
        if (doc.state != UIDocumentState::kPending)
            ui->requestDocument(mCanvasId, doc.path);
        return T3D_OK;
    }

    TResult UICanvas::getDocumentStatus(UIDocumentStatus &out) const
    {
        UISystem *ui = resolve();
        if (!ui)
            return T3D_ERR_INVALID_ID;
        out = ui->mState->canvases.at(mCanvasId).document;
        return T3D_OK;
    }

    void UISystem::requestDocument(uint64_t id, const String &path)
    {
        auto &record = mState->canvases.at(id);
        record.document.path = path;
        markDocumentPending(id);
        loadDocumentImpl(id, record.document.path);
    }

    void UISystem::markDocumentPending(uint64_t id)
    {
        auto it = mState->canvases.find(id);
        if (it == mState->canvases.end() || it->second.document.path.empty())
            return;
        ++it->second.generation;
        auto &doc = it->second.document;
        doc.state = UIDocumentState::kPending;
        doc.result = T3D_OK;
        doc.message.clear();
    }

    void UISystem::reportDocumentStatus(uint64_t id, TResult result, const String &message)
    {
        auto it = mState->canvases.find(id);
        if (it == mState->canvases.end())
            return;
        auto &doc = it->second.document;
        doc.state = T3D_SUCCEEDED(result) ? UIDocumentState::kReady : UIDocumentState::kFailed;
        doc.result = result;
        doc.message = message;
        if (T3D_FAILED(result))
            it->second.fail(id, result, "loadDocument", doc.path);
        else
            it->second.lastError.clear();
    }

    void UISystem::queueAction(uint64_t id, const String &name)
    {
        auto it = mState->canvases.find(id);
        if (it == mState->canvases.end() || it->second.document.state != UIDocumentState::kReady)
            return;
        const auto &record = it->second;
        auto action = record.actions.find(name);
        if (action != record.actions.end() && action->second.callback)
            mState->pending.push_back({id, record.generation, action->second.serial});
    }

    void UISystem::discardActions(uint64_t id)
    {
        auto it = mState->canvases.find(id);
        if (it != mState->canvases.end())
            ++it->second.generation;
    }

    void UISystem::dispatchActions()
    {
        if (mState->dispatching)
            return;
        mState->dispatching = true;
        TArray<PendingAction> batch;
        batch.swap(mState->pending);
        for (const auto &event : batch)
        {
            auto it = mState->canvases.find(event.canvas);
            if (it == mState->canvases.end() || it->second.generation != event.generation)
                continue;
            if (auto *action = it->second.subscription(event.serial))
            {
                auto callback = action->callback;
                (*callback)();
            }
        }
        mState->dispatching = false;
        if (mState->releasing)
        {
            releaseAll();
            return;
        }
        for (uint64_t id : mState->closing)
            closeCanvasImpl(id);
        mState->closing.clear();
    }

    void UISystem::invalidateCanvas(uint64_t id)
    {
        // 先脱离表，再析构捕获对象，避免析构中访问同一条记录。
        auto removed = mState->canvases.extract(id);
    }

    TResult UICanvas::close()
    {
        if (UISystem *ui = resolve())
        {
            ui->invalidateCanvas(mCanvasId);
            if (ui->mState->dispatching)
                ui->mState->closing.push_back(mCanvasId);
            else
                ui->closeCanvasImpl(mCanvasId);
        }
        return T3D_OK;
    }

    void UISystem::releaseAll()
    {
        mState->releasing = true;
        mState->pending.clear();
        mState->closing.clear();
        TMap<uint64_t, CanvasRecord> removed;
        removed.swap(mState->canvases);
        removed.clear();
        if (mState->dispatching)
            return;
        releaseAllImpl();
        mState->releasing = false;
    }
}
