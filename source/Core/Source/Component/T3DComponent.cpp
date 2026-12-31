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


#include "Component/T3DComponent.h"
#include "Kernel/T3DGameObject.h"
#include "T3DErrorDef.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    Component::Components Component::msComponents;

#if defined(T3D_EDITOR)
    namespace
    {
        thread_local const UUID *gDeferredComponentUUID = nullptr;
    }

    //--------------------------------------------------------------------------

    Component::DeferredRegistrationScope::DeferredRegistrationScope(const UUID &expectedUUID)
        : mExpectedUUID(expectedUUID)
        , mPrevExpected(gDeferredComponentUUID)
    {
        gDeferredComponentUUID = &mExpectedUUID;
    }

    //--------------------------------------------------------------------------

    Component::DeferredRegistrationScope::~DeferredRegistrationScope()
    {
        gDeferredComponentUUID = mPrevExpected;
    }

    //--------------------------------------------------------------------------

    ObjectRegistrationState Component::getRegistrationState(const UUID &uuid)
    {
        if (uuid == UUID::INVALID)
        {
            return ObjectRegistrationState::kAvailable;
        }

        if (GameObject::isComponentUUIDWaitingDestroy(uuid))
        {
            return ObjectRegistrationState::kWaitingDestroy;
        }

        if (msComponents.find(uuid) != msComponents.end())
        {
            return ObjectRegistrationState::kRegistered;
        }

        return ObjectRegistrationState::kAvailable;
    }

    //--------------------------------------------------------------------------

    size_t Component::getRegisteredCount()
    {
        return msComponents.size();
    }

    //--------------------------------------------------------------------------

    TResult Component::commitDeferredRegistration()
    {
        if (!mDeferredRegistration)
        {
            return isRegisteredInstance() ? T3D_OK : registerComponent();
        }

        if (mUUID == UUID::INVALID)
        {
            return T3D_ERR_INVALID_ID;
        }

        if (GameObject::isComponentUUIDWaitingDestroy(mUUID))
        {
            return T3D_ERR_OBJ_WAITING_DESTROY;
        }

        auto it = msComponents.find(mUUID);
        if (it != msComponents.end())
        {
            if (it->second.get() == this)
            {
                mDeferredRegistration = false;
                mRegistrationConflict = false;
                return T3D_OK;
            }
            mRegistrationConflict = true;
            return T3D_ERR_DUPLICATED_ITEM;
        }

        auto inserted = msComponents.emplace(mUUID, this);
        if (!inserted.second)
        {
            mRegistrationConflict = true;
            return T3D_ERR_DUPLICATED_ITEM;
        }

        mDeferredRegistration = false;
        mRegistrationConflict = false;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void Component::rollbackDeferredRegistration()
    {
        auto it = msComponents.find(mUUID);
        if (it != msComponents.end() && it->second.get() == this)
        {
            msComponents.erase(it);
        }
        mDeferredRegistration = true;
    }
#endif

    //--------------------------------------------------------------------------

    Component::Component(const UUID &uuid)
    {
        mUUID = uuid;
#if defined(T3D_EDITOR)
        if (gDeferredComponentUUID != nullptr && *gDeferredComponentUUID == mUUID)
        {
            mDeferredRegistration = true;
            mRegistrationConflict = false;
            return;
        }
#endif
        registerComponent();
    }

    //--------------------------------------------------------------------------

    bool Component::isRegisteredInstance() const
    {
        if (mUUID == UUID::INVALID)
        {
            return false;
        }

        auto it = msComponents.find(mUUID);
        return it != msComponents.end() && it->second.get() == this;
    }

    //--------------------------------------------------------------------------

    TResult Component::registerComponent()
    {
        if (mUUID == UUID::INVALID)
        {
            mRegistrationConflict = false;
            return T3D_ERR_INVALID_ID;
        }

        auto it = msComponents.find(mUUID);
        if (it != msComponents.end())
        {
            if (it->second.get() == this)
            {
                mRegistrationConflict = false;
                return T3D_OK;
            }

            mRegistrationConflict = true;
            T3D_LOG_ERROR(LOG_TAG_COMPONENT,
                "Component UUID conflict detected (%s) !",
                mUUID.toString().c_str());
            return T3D_ERR_DUPLICATED_ITEM;
        }

        auto rval = msComponents.emplace(mUUID, this);
        if (!rval.second)
        {
            mRegistrationConflict = true;
            return T3D_ERR_DUPLICATED_ITEM;
        }

        mRegistrationConflict = false;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    Component::~Component()
    {
    }

    //--------------------------------------------------------------------------

    void Component::onStart()
    {
        
    }

    //--------------------------------------------------------------------------

    void Component::onUpdate()
    {
        
    }

    //--------------------------------------------------------------------------

    TResult Component::cloneProperties(const Component * const src)
    {
        // mSceneNode = src->mSceneNode;
        if (src != nullptr)
        {
            mEnabled = src->mEnabled;
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void Component::unregister()
    {
        mGameObject = nullptr;
        auto it = msComponents.find(mUUID);
        if (it != msComponents.end() && it->second.get() == this)
        {
            msComponents.erase(it);
        }
    }

    //--------------------------------------------------------------------------

    void Component::onDestroy()
    {
        unregister();
    }

    //--------------------------------------------------------------------------

    void Component::onLoadResource(Archive *archive)
    {
        
    }

    //--------------------------------------------------------------------------

    void Component::onPostLoad()
    {
#if defined(T3D_EDITOR)
        if (mDeferredRegistration
            || (gDeferredComponentUUID != nullptr && *gDeferredComponentUUID == mUUID))
        {
            mDeferredRegistration = true;
            return;
        }
#endif
        registerComponent();
    }

    //--------------------------------------------------------------------------
}
