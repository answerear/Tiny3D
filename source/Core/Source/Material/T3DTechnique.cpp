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


#include "Material/T3DTechnique.h"
#include "Material/T3DPass.h"
#include "Render/T3DRenderState.h"

#include <cstdlib>


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    TechniquePtr Technique::create(const String &name)
    {
        return T3D_NEW Technique(name);
    }

    //--------------------------------------------------------------------------

    Technique::Technique(const String &name)
        : mName(name)
    {
        
    }

    //--------------------------------------------------------------------------

    TechniquePtr Technique::clone() const
    {
        TechniquePtr tech = create(getName());
        tech->mLOD = mLOD;
        tech->mRenderQueue = mRenderQueue;
        tech->mTags = mTags;
        tech->mRenderState = mRenderState;
        for (auto pass : mPasses)
        {
            PassPtr clonedPass = pass->clone();
            clonedPass->setTechnique(tech.get());
            tech->mPasses.emplace_back(clonedPass);
        }
        return tech;
    }

    //--------------------------------------------------------------------------

    TResult Technique::compile()
    {
        TResult ret = T3D_OK;

        do
        {
            T3D_LOG_DEBUG(LOG_TAG_RESOURCE, "Start compiling technique [%s] ...", getName().c_str());
            for (auto pass : mPasses)
            {
                ret = pass->compile();
                if (T3D_FAILED(ret))
                {
                    T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Failed to compile pass [%s] ! ERROR [%d]", pass->getName().c_str(), ret);
                    break;
                }
            }
            T3D_LOG_DEBUG(LOG_TAG_RESOURCE, "Completed compiling technique !");
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult Technique::reflect()
    {
        TResult ret = T3D_OK;

        do
        {
            for (auto pass : mPasses)
            {
                ret = pass->reflect();
                if (T3D_FAILED(ret))
                {
                    T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Failed to reflect pass [%s] ! ERROR [%d]", pass->getName().c_str(), ret);
                    break;
                }
            }
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    bool Technique::addTag(const String &key, const String &value)
    {
        auto rval = mTags.emplace(key, value);
        if (rval.second)
        {
            toTagValue(key, rval.first->second);
        }
        return rval.second;
    }
    
    //--------------------------------------------------------------------------

    void Technique::removeTag(const String &key)
    {
        mTags.erase(key);
        resetTagValue(key);
    }
    
    //--------------------------------------------------------------------------

    bool Technique::getTag(const String &key, String &value) const
    {
        bool ret = false;
        const auto itr = mTags.find(key);
        if (itr != mTags.end())
        {
            value = itr->second;
            ret = true;
        }
        return ret;
    }
    
    //--------------------------------------------------------------------------

    bool Technique::setTag(const String &key, const String &value)
    {
        bool ret = false;
        const auto itr = mTags.find(key);
        if (itr != mTags.end())
        {
            itr->second = value;
            toTagValue(key, value);
            ret = true;
        }
        return ret;
    }

    //--------------------------------------------------------------------------

    bool Technique::addPass(PassPtr pass)
    {
        bool found = false;
        for (const auto p : mPasses)
        {
            if (p->getName() == pass->getName())
            {
                found = true;
                break;
            }
        }

        if (!found)
        {
            mPasses.emplace_back(pass);
            pass->setTechnique(this);
        }

        return !found;
    }
    
    //--------------------------------------------------------------------------

    void Technique::removePass(const String &name)
    {
        for (auto itr = mPasses.begin(); itr != mPasses.end(); ++itr)
        {
            if ((*itr)->getName() == name)
            {
                (*itr)->setTechnique(nullptr);
                mPasses.erase(itr);
                break;
            }
        }
    }
    
    //--------------------------------------------------------------------------

    bool Technique::getPass(const String &name, PassPtr &pass) const
    {
        bool ret = false;
        for (const auto p : mPasses)
        {
            if (p->getName() == name)
            {
                pass = p;
                ret = true;
                break;
            }
        }
        return ret;
    }
    
    //--------------------------------------------------------------------------

    void Technique::toTagValues()
    {
        for (auto &kv : mTags)
        {
            toTagValue(kv.first, kv.second);
        }
    }
    
    //--------------------------------------------------------------------------

    void Technique::toTagValue(const String &key, const String &value)
    {
        if (key == ShaderLab::kBuiltinTagQueue)
        {
            // 支持内置队列名及可选 +/- 整数偏移（如 "Transparent+1"、"Geometry-10"）
            const size_t signPos = value.find_first_of("+-");
            const String baseName = (signPos == String::npos) ? value : value.substr(0, signPos);

            int32_t baseQueue = -1;
            if (ShaderLab::kBuiltinQueueBkgndStr == baseName)
            {
                baseQueue = static_cast<int32_t>(ShaderLab::kBuiltinQueueBkgnd);
            }
            else if (ShaderLab::kBuiltinQueueGeometryStr == baseName)
            {
                baseQueue = static_cast<int32_t>(ShaderLab::kBuiltinQueueGeometry);
            }
            else if (ShaderLab::kBuiltinQueueAlphaTestStr == baseName)
            {
                baseQueue = static_cast<int32_t>(ShaderLab::kBuiltinQueueAlphaTest);
            }
            else if (ShaderLab::kBuiltinQueueTransparentStr == baseName)
            {
                baseQueue = static_cast<int32_t>(ShaderLab::kBuiltinQueueTransparent);
            }
            else if (ShaderLab::kBuiltinQueueOverlayStr == baseName)
            {
                baseQueue = static_cast<int32_t>(ShaderLab::kBuiltinQueueOverlay);
            }

            if (baseQueue >= 0)
            {
                int32_t offset = 0;
                if (signPos != String::npos && signPos + 1 < value.size())
                {
                    char *endPtr = nullptr;
                    const long parsed = std::strtol(value.c_str() + signPos, &endPtr, 10);
                    if (endPtr != nullptr && *endPtr == '\0')
                    {
                        offset = static_cast<int32_t>(parsed);
                    }
                    else
                    {
                        return;
                    }
                }
                const int32_t resolved = baseQueue + offset;
                if (resolved >= 0)
                {
                    mRenderQueue = static_cast<uint32_t>(resolved);
                }
            }
        }
    }

    //--------------------------------------------------------------------------

    void Technique::resetTagValue(const String& key)
    {
        if (key == ShaderLab::kBuiltinTagQueue)
        {
            mRenderQueue = ShaderLab::kBuiltinQueueGeometry;
        }
    }
    
    //--------------------------------------------------------------------------

    void Technique::onPostLoad()
    {
        for (auto pass : mPasses)
        {
            pass->setTechnique(this);
        }
    }

    //--------------------------------------------------------------------------
}


