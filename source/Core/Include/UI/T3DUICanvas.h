// Copyright (c) 2024 Answer Wong. MIT License.
#pragma once

#include "UI/T3DUIModel.h"

namespace Tiny3D
{
    enum class UIRenderPhase : uint32_t
    {
        kBeforePostProcess = 0,  ///< 相机源目标，参与后处理
        kOverlay,                ///< 最终目标，后处理之后绘制
    };

    struct UICanvasDesc
    {
        UIRenderPhase phase {UIRenderPhase::kOverlay};
        int32_t sortOrder {0};
        Real dpRatio {0};        ///< 非正值随平台 DPI 自动调整
    };

    enum class UIDocumentState { kEmpty, kPending, kReady, kFailed };

    struct UIDocumentStatus
    {
        UIDocumentState state {UIDocumentState::kEmpty};
        TResult result {T3D_OK};
        String path;
        String message;
    };

    class UIConnection;

    /// 主线程使用的非拥有句柄。复制不延长画布寿命；关闭任意副本会使全部副本失效。
    class T3D_ENGINE_API UICanvas
    {
        friend class UISystem;
        friend class UIConnection;
    public:
        UICanvas() = default;
        bool valid() const;
        /// 首次加载前绑定一个模型，随后只能更新已有字段。
        TResult bindModel(const String &name, const UIState &initial);
        TResult setValue(const String &key, const UIValue &value);
        /// 首次加载前声明动作。断开后可重新订阅已声明的动作。
        TResult onAction(const String &name, TFunction<void()> fn, UIConnection &out);
        /// 成功表示已接受请求；实际加载结果通过 getDocumentStatus 查询。
        TResult loadDocument(const String &path);
        TResult reloadDocument();
        TResult getDocumentStatus(UIDocumentStatus &out) const;
        TResult close();

    private:
        UISystem *resolve() const;
        uint64_t mSystemId {0};
        uint64_t mCanvasId {0};
    };

    /// 订阅令牌独占一次订阅。拥有者销毁前应主动断开；迟到析构安全。
    class T3D_ENGINE_API UIConnection
    {
        friend class UICanvas;
    public:
        UIConnection() = default;
        UIConnection(UIConnection &&other) noexcept;
        UIConnection &operator=(UIConnection &&other) noexcept;
        UIConnection(const UIConnection &) = delete;
        UIConnection &operator=(const UIConnection &) = delete;
        ~UIConnection();
        void disconnect();
        bool connected() const;

    private:
        UICanvas mCanvas;
        uint64_t mConnectionId {0};
    };
}
