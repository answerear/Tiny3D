// Copyright (c) 2024 Answer Wong. MIT License.
#pragma once

#include "T3DPrerequisites.h"

namespace Tiny3D
{
    /// UI 模型只接收可复制的数据，不保存业务对象地址。文本使用 UTF-8。
    enum class UIScalarKind { kBool, kInt32, kFloat, kString };
    using UIScalar = TVariant<bool, int32_t, float, String>;
    using UIRow = TMap<String, UIScalar>;

    /// 列声明独立于行数据，空列表也有确定的结构。
    struct UIList
    {
        TMap<String, UIScalarKind> columns;
        TArray<UIRow> rows;
    };

    using UIValue = TVariant<bool, int32_t, float, String, UIList>;
    using UIState = TMap<String, UIValue>;
}
