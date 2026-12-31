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

#pragma once

#include "Documents/EditorDocumentTypes.h"
#include "Edit/EditorObjectSnapshot.h"

namespace Tiny3D
{
    namespace Editor
    {
        /// 属性句柄中的单个稳定目标身份（不含任何活对象指针）
        struct PropertyTargetKey
        {
            UUID ownerId {UUID::INVALID};
            UUID componentId {UUID::INVALID}; ///< UUID::INVALID 表示 GameObject 自身属性

            bool isValid() const { return ownerId != UUID::INVALID; }

            bool operator==(const PropertyTargetKey &rhs) const
            {
                return ownerId == rhs.ownerId && componentId == rhs.componentId;
            }
        };

        /// 编辑器属性句柄（纯值身份；每次读写实时经 EditorDocumentManager + EditorObjectAccess 解析）
        class EditorPropertyHandle
        {
        public:
            EditorPropertyHandle() = default;

            /// 构造单目标 GameObject 属性句柄
            static EditorPropertyHandle forGameObject(const DocumentKey &docKey,
                const UUID &ownerId, const String &propPath);

            /// 构造单目标 Component 属性句柄
            static EditorPropertyHandle forComponent(const DocumentKey &docKey,
                const UUID &ownerId, const UUID &componentId,
                const String &componentTypeName, const String &propPath);

            /// 构造多选同类型目标属性句柄
            static EditorPropertyHandle forMultiple(const DocumentKey &docKey,
                const TArray<PropertyTargetKey> &targets,
                const String &targetTypeName, const String &propPath);

            bool isValid() const;

            const DocumentKey &getDocumentKey() const { return mDocKey; }
            const TArray<PropertyTargetKey> &getTargets() const { return mTargets; }
            const String &getTargetTypeName() const { return mTargetTypeName; }
            const String &getPropertyPath() const { return mPropPath; }
            RefSemantics getRefSemantics() const { return mRefSemantics; }

            /// 获取当前属性的反射元数据与声明类型
            rttr::property resolveProperty() const;
            RTTRType resolveTargetType() const;

            /// 只读读取属性值；多目标值不同时 outHasMixedValues = true（返回首个目标的值）
            TResult getValue(RTTRVariant &outValue, bool *outHasMixedValues = nullptr) const;

            /// 通过 EditorEditService 执行可撤销单次修改（自动支持 800ms 合并键）
            TResult setValue(const RTTRVariant &newValue,
                const String &label = "", const String &mergeKey = "") const;

            /// 通过 EditorEditService 执行连续编辑会话
            TResult beginContinuousEdit(const String &label = "") const;
            TResult updateContinuousEdit(const RTTRVariant &previewValue) const;
            TResult endContinuousEdit(bool commit) const;

            /// 生成稳定会话/合并标识键（按文档 + 目标列表 + 属性路径）
            String makeSessionKey() const;

        private:
            DocumentKey             mDocKey {};
            TArray<PropertyTargetKey> mTargets {};
            String                  mTargetTypeName {};
            String                  mPropPath {};
            RefSemantics            mRefSemantics {RefSemantics::kPlainValue};
        };
    }
}
