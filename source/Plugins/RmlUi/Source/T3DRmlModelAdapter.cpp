// Copyright (c) 2024 Answer Wong. MIT License.
#include "T3DRmlModelAdapter.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/DataVariable.h>
#include <RmlUi/Core/StringUtilities.h>
#include <climits>
#include <cmath>
#include <type_traits>
#include <utility>
#include <variant>

namespace Tiny3D
{
    namespace
    {
        // Core 检查标识符语法；RmlUi 6.3 的 LegalVariableName 另按小写匹配保留名。
        bool reservedName(const String &name)
        {
            const String lower = Rml::StringUtilities::ToLower(name);
            return lower == "it" || lower == "it_index" || lower == "ev"
                || lower == "true" || lower == "false" || lower == "size" || lower == "literal";
        }

        template <typename T>
        bool validScalar(const T &value)
        {
            const float *number = std::get_if<float>(&value);
            return !value.valueless_by_exception() && (!number || std::isfinite(*number));
        }

        // 字段结构与行类型由 Core 校验。这里仅处理后端的保留字、数值和索引限制。
        bool validValue(const UIValue &value, const UIValue *current = nullptr)
        {
            if (current && current->index() != value.index())
            {
                return false;
            }
            const UIList *list = std::get_if<UIList>(&value);
            if (!list)
            {
                return validScalar(value);
            }

            // RmlUi 的 Size 和下标均为 int。空表也必须有有效的列声明。
            if (list->columns.empty() || list->rows.size() > INT_MAX)
            {
                return false;
            }
            if (!current)
            {
                for (const auto &column : list->columns)
                {
                    if (reservedName(column.first))
                    {
                        return false;
                    }
                }
            }
            for (const UIRow &row : list->rows)
            {
                for (const auto &cell : row)
                {
                    if (!validScalar(cell.second))
                    {
                        return false;
                    }
                }
            }
            return true;
        }

        // 调用前已校验类型相同。列表只在业务确认有变更时提交，不做整表比较。
        bool sameScalar(const UIValue &current, const UIValue &value)
        {
            return std::visit([&current](const auto &scalar) {
                using T = std::decay_t<decltype(scalar)>;
                if constexpr (std::is_same_v<T, UIList>)
                {
                    return false;
                }
                else
                {
                    return scalar == std::get<T>(current);
                }
            }, value);
        }

        // 访问器只记住列表根和索引。整表替换后即使旧行已消失，也不会解引用旧地址。
        struct RowRef
        {
            const UIList &list;
            size_t index;
        };

        class ColumnDefinition final : public Rml::VariableDefinition
        {
        public:
            explicit ColumnDefinition(const String &name)
                : VariableDefinition(Rml::DataVariableType::Scalar), mName(name)
            {
            }

            bool Get(void *ptr, Rml::Variant &out) override
            {
                const RowRef &ref = *static_cast<const RowRef *>(ptr);
                if (ref.index >= ref.list.rows.size())
                {
                    return false;
                }
                const UIRow &row = ref.list.rows[ref.index];
                auto cell = row.find(mName);
                if (cell == row.end())
                {
                    return false;
                }
                std::visit([&out](const auto &value) { out = value; }, cell->second);
                return true;
            }

        private:
            String mName;
        };

        class RowDefinition final : public Rml::VariableDefinition
        {
        public:
            explicit RowDefinition(const UIList &list)
                : VariableDefinition(Rml::DataVariableType::Struct)
            {
                for (const auto &column : list.columns)
                {
                    mColumns.try_emplace(column.first, column.first);
                }
            }

            Rml::DataVariable Child(void *ptr, const Rml::DataAddressEntry &address) override
            {
                const RowRef &ref = *static_cast<const RowRef *>(ptr);
                auto column = mColumns.find(address.name);
                if (ref.index >= ref.list.rows.size() || column == mColumns.end())
                {
                    return {};
                }
                return {&column->second, ptr};
            }

            Rml::StringList ReflectMemberNames() override
            {
                Rml::StringList names;
                for (const auto &column : mColumns)
                {
                    names.push_back(column.first);
                }
                return names;
            }

        private:
            TMap<String, ColumnDefinition> mColumns;
        };

        class ListDefinition final : public Rml::VariableDefinition
        {
        public:
            explicit ListDefinition(const UIList &list)
                : VariableDefinition(Rml::DataVariableType::Array), mRow(list)
            {
            }

            int Size(void *ptr) override
            {
                return static_cast<int>(static_cast<const UIList *>(ptr)->rows.size());
            }

            Rml::DataVariable Child(void *ptr, const Rml::DataAddressEntry &address) override
            {
                if (address.name == "size")
                {
                    return Rml::MakeLiteralIntVariable(Size(ptr));
                }
                if (address.index < 0 || address.index >= Size(ptr))
                {
                    return {};
                }

                // deque 仅在尾部追加，已有 RowRef 的地址在缩表、清空及再填充时保持稳定。
                const size_t index = static_cast<size_t>(address.index);
                while (mRows.size() <= index)
                {
                    mRows.push_back({*static_cast<const UIList *>(ptr), mRows.size()});
                }
                return {&mRow, &mRows[index]};
            }

        private:
            RowDefinition mRow;
            TDeque<RowRef> mRows;
        };

        bool bindScalar(Rml::DataModelConstructor &model, const String &key, const UIValue &value)
        {
            return model.BindFunc(key, [snapshot = &value](Rml::Variant &out) {
                std::visit([&out](const auto &scalar) {
                    if constexpr (!std::is_same_v<std::decay_t<decltype(scalar)>, UIList>)
                    {
                        out = scalar;
                    }
                }, *snapshot);
            });
        }
    }

    //--------------------------------------------------------------------------

    struct RmlModelAdapter::Model
    {
        Rml::DataModelConstructor constructor;
        UIState current;
        UIState pending;
        TMap<String, ListDefinition> lists;
    };

    RmlModelAdapter::RmlModelAdapter() = default;
    RmlModelAdapter::~RmlModelAdapter() = default;

    //--------------------------------------------------------------------------

    TResult RmlModelAdapter::bind(Rml::Context *context, const String &name, const UIState &initial)
    {
        if (!context)
        {
            return T3D_ERR_INVALID_POINTER;
        }
        if (mModel)
        {
            return T3D_ERR_DUPLICATED_ITEM;
        }
        if (reservedName(name))
        {
            return T3D_ERR_INVALID_PARAM;
        }
        for (const auto &field : initial)
        {
            if (reservedName(field.first) || !validValue(field.second))
            {
                return T3D_ERR_INVALID_PARAM;
            }
        }

        auto model = std::make_unique<Model>();
        model->current = initial;
        model->constructor = context->CreateDataModel(name);
        if (!model->constructor)
        {
            return T3D_ERR_FAIL;
        }

        // 仅在本次创建成功后负责回滚，且必须先于局部 model 的存储释放。
        struct Rollback
        {
            Rml::Context *context;
            const String &name;
            ~Rollback()
            {
                if (context)
                {
                    context->RemoveDataModel(name);
                }
            }
        } rollback {context, name};

        // 只绑定插件自有的 map 节点；成功后移动所有权，不移动节点和定义对象。
        for (auto &field : model->current)
        {
            bool bound;
            if (UIList *list = std::get_if<UIList>(&field.second))
            {
                auto it = model->lists.try_emplace(field.first, *list).first;
                bound = model->constructor.BindCustomDataVariable(field.first, {&it->second, list});
            }
            else
            {
                bound = bindScalar(model->constructor, field.first, field.second);
            }
            if (!bound)
            {
                return T3D_ERR_FAIL;
            }
        }
        mModel = std::move(model);
        rollback.context = nullptr;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult RmlModelAdapter::declareAction(const String &name, TFunction<void()> notify)
    {
        if (!mModel || !notify || reservedName(name))
        {
            return T3D_ERR_INVALID_PARAM;
        }
        const bool bound = mModel->constructor.BindEventCallback(name,
            [notify = std::move(notify)](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &) {
                notify();
            });
        return bound ? T3D_OK : T3D_ERR_FAIL;
    }

    //--------------------------------------------------------------------------

    TResult RmlModelAdapter::setValue(const String &key, const UIValue &value)
    {
        if (!mModel)
        {
            return T3D_ERR_INVALID_PARAM;
        }
        auto field = mModel->current.find(key);
        if (field == mModel->current.end())
        {
            return T3D_ERR_NOT_FOUND;
        }
        const UIValue &current = field->second;
        if (!validValue(value, &current))
        {
            return T3D_ERR_INVALID_PARAM;
        }
        if (sameScalar(current, value))
        {
            // 同一批内改回已提交值，取消之前的写入。
            mModel->pending.erase(key);
            return T3D_OK;
        }
        mModel->pending.insert_or_assign(key, value);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void RmlModelAdapter::flush()
    {
        if (!mModel || mModel->pending.empty())
        {
            return;
        }
        auto handle = mModel->constructor.GetModelHandle();
        for (auto &field : mModel->pending)
        {
            UIValue &current = mModel->current.at(field.first);
            if (UIList *list = std::get_if<UIList>(&field.second))
            {
                std::get<UIList>(current).rows = std::move(list->rows);
            }
            else
            {
                current = std::move(field.second);
            }
            handle.DirtyVariable(field.first);
        }
        mModel->pending.clear();
    }
}
