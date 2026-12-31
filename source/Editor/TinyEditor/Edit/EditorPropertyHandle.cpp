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

#include "Edit/EditorPropertyHandle.h"
#include "Edit/EditorObjectAccess.h"
#include "Edit/EditorEditService.h"
#include "Documents/EditorDocumentManager.h"

namespace Tiny3D
{
    namespace Editor
    {
        //----------------------------------------------------------------------

        EditorPropertyHandle EditorPropertyHandle::forGameObject(
            const DocumentKey &docKey, const UUID &ownerId, const String &propPath)
        {
            EditorPropertyHandle h;
            h.mDocKey = docKey;
            if (ownerId != UUID::INVALID)
            {
                h.mTargets.push_back(PropertyTargetKey{ownerId, UUID::INVALID});
            }
            h.mTargetTypeName = RTTRType::get<GameObject>().get_name().to_string();
            h.mPropPath = propPath;

            const RTTRType t = RTTRType::get<GameObject>();
            const rttr::property p = t.get_property(propPath);
            h.mRefSemantics = EditorObjectSnapshot::classifyPropertyRefSemantics(t, propPath, p);
            return h;
        }

        //----------------------------------------------------------------------

        EditorPropertyHandle EditorPropertyHandle::forComponent(
            const DocumentKey &docKey, const UUID &ownerId, const UUID &componentId,
            const String &componentTypeName, const String &propPath)
        {
            EditorPropertyHandle h;
            h.mDocKey = docKey;
            if (ownerId != UUID::INVALID && componentId != UUID::INVALID)
            {
                h.mTargets.push_back(PropertyTargetKey{ownerId, componentId});
            }
            h.mTargetTypeName = componentTypeName;
            h.mPropPath = propPath;

            const RTTRType t = RTTRType::get_by_name(componentTypeName);
            const rttr::property p = t.is_valid() ? t.get_property(propPath) : t.get_property("");
            h.mRefSemantics = EditorObjectSnapshot::classifyPropertyRefSemantics(t, propPath, p);
            return h;
        }

        //----------------------------------------------------------------------

        EditorPropertyHandle EditorPropertyHandle::forMultiple(
            const DocumentKey &docKey, const TArray<PropertyTargetKey> &targets,
            const String &targetTypeName, const String &propPath)
        {
            EditorPropertyHandle h;
            h.mDocKey = docKey;
            h.mTargets = targets;
            h.mTargetTypeName = targetTypeName;
            h.mPropPath = propPath;

            const RTTRType t = RTTRType::get_by_name(targetTypeName);
            const rttr::property p = t.is_valid() ? t.get_property(propPath) : t.get_property("");
            h.mRefSemantics = EditorObjectSnapshot::classifyPropertyRefSemantics(t, propPath, p);
            return h;
        }

        //----------------------------------------------------------------------

        bool EditorPropertyHandle::isValid() const
        {
            return mDocKey.isValid() && !mTargets.empty()
                && !mTargetTypeName.empty() && !mPropPath.empty();
        }

        //----------------------------------------------------------------------

        RTTRType EditorPropertyHandle::resolveTargetType() const
        {
            return RTTRType::get_by_name(mTargetTypeName);
        }

        //----------------------------------------------------------------------

        rttr::property EditorPropertyHandle::resolveProperty() const
        {
            const RTTRType t = resolveTargetType();
            return t.is_valid() ? t.get_property(mPropPath) : RTTRType::get<GameObject>().get_property("");
        }

        //----------------------------------------------------------------------

        TResult EditorPropertyHandle::getValue(RTTRVariant &outValue, bool *outHasMixedValues) const
        {
            outValue = RTTRVariant();
            if (outHasMixedValues != nullptr)
            {
                *outHasMixedValues = false;
            }

            if (!isValid() || EditorDocumentManager::getInstancePtr() == nullptr)
            {
                return T3D_ERR_INVALID_PARAM;
            }

            Scene *scene = DOCUMENT_MGR.getScene(mDocKey);
            if (scene == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            const rttr::property prop = resolveProperty();
            if (!prop.is_valid())
            {
                return T3D_ERR_NOT_FOUND;
            }

            EncodedValue firstEncoded;
            bool hasFirst = false;

            for (const PropertyTargetKey &target : mTargets)
            {
                RTTRVariant current;
                if (target.componentId == UUID::INVALID)
                {
                    GameObject *go = nullptr;
                    TResult ret = EditorObjectAccess::resolveGameObject(*scene, target.ownerId, go);
                    if (T3D_FAILED(ret))
                    {
                        return ret;
                    }
                    RTTRObject obj(go);
                    current = prop.get_value(obj);
                }
                else
                {
                    Component *comp = nullptr;
                    TResult ret = EditorObjectAccess::resolveComponent(*scene, target.ownerId, target.componentId, comp);
                    if (T3D_FAILED(ret))
                    {
                        return ret;
                    }
                    RTTRObject obj(comp);
                    current = prop.get_value(obj);
                }

                if (!current.is_valid())
                {
                    return T3D_ERR_FAIL;
                }

                if (!hasFirst)
                {
                    outValue = current;
                    EditorObjectSnapshot::encodeVariant(current, mRefSemantics, firstEncoded);
                    hasFirst = true;
                }
                else if (outHasMixedValues != nullptr && !(*outHasMixedValues))
                {
                    EncodedValue curEncoded;
                    if (T3D_SUCCEEDED(EditorObjectSnapshot::encodeVariant(current, mRefSemantics, curEncoded)))
                    {
                        if (curEncoded != firstEncoded)
                        {
                            *outHasMixedValues = true;
                        }
                    }
                }
            }

            return hasFirst ? T3D_OK : T3D_ERR_NOT_FOUND;
        }

        //----------------------------------------------------------------------

        TResult EditorPropertyHandle::setValue(const RTTRVariant &newValue,
            const String &label, const String &mergeKey) const
        {
            if (EditorEditService::getInstancePtr() == nullptr)
            {
                return T3D_ERR_FAIL;
            }
            return EDIT_SERVICE.setProperty(*this, newValue, label, mergeKey);
        }

        //----------------------------------------------------------------------

        TResult EditorPropertyHandle::beginContinuousEdit(const String &label) const
        {
            if (EditorEditService::getInstancePtr() == nullptr)
            {
                return T3D_ERR_FAIL;
            }
            return EDIT_SERVICE.beginContinuousPropertyEdit(*this, label);
        }

        //----------------------------------------------------------------------

        TResult EditorPropertyHandle::updateContinuousEdit(const RTTRVariant &previewValue) const
        {
            if (EditorEditService::getInstancePtr() == nullptr)
            {
                return T3D_ERR_FAIL;
            }
            return EDIT_SERVICE.updateContinuousPropertyEdit(*this, previewValue);
        }

        //----------------------------------------------------------------------

        TResult EditorPropertyHandle::endContinuousEdit(bool commit) const
        {
            if (EditorEditService::getInstancePtr() == nullptr)
            {
                return T3D_ERR_FAIL;
            }
            return EDIT_SERVICE.endContinuousPropertyEdit(*this, commit);
        }

        //----------------------------------------------------------------------

        String EditorPropertyHandle::makeSessionKey() const
        {
            char buf[64];
            snprintf(buf, sizeof(buf), "%llu:%llu|",
                static_cast<unsigned long long>(mDocKey.projectEpoch),
                static_cast<unsigned long long>(mDocKey.documentID));
            String key(buf);
            key += mTargetTypeName;
            key += "::";
            key += mPropPath;
            for (const auto &t : mTargets)
            {
                key += "|";
                key += t.ownerId.toString();
                if (t.componentId != UUID::INVALID)
                {
                    key += "/";
                    key += t.componentId.toString();
                }
            }
            return key;
        }
    }
}
