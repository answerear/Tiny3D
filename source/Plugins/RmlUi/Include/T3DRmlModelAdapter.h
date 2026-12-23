// Copyright (c) 2024 Answer Wong. MIT License.
#ifndef __T3D_RML_MODEL_ADAPTER_H__
#define __T3D_RML_MODEL_ADAPTER_H__

#include "T3DRmlUiPrerequisites.h"
#include <memory>

namespace Tiny3D
{
    /// 每个受管画布持有一个实例。重载文档时保留，移除 Context 后才能销毁。
    class RmlModelAdapter
    {
    public:
        RmlModelAdapter();
        ~RmlModelAdapter();

        RmlModelAdapter(const RmlModelAdapter &) = delete;
        RmlModelAdapter &operator=(const RmlModelAdapter &) = delete;

        TResult bind(Rml::Context *context, const String &name, const UIState &initial);
        /// notify 仅向 Core 入队，不直接调用业务订阅。
        TResult declareAction(const String &name, TFunction<void()> notify);
        TResult setValue(const String &key, const UIValue &value);

        /// 仅在后端不遍历模型时调用，提交本批变化，不执行 Context::Update。
        void flush();

    private:
        struct Model;
        std::unique_ptr<Model> mModel;
    };
}

#endif  /*__T3D_RML_MODEL_ADAPTER_H__*/
