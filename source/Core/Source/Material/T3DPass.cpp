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


#include "Material/T3DPass.h"
#include "Material/T3DShaderVariant.h"
#include "Render/T3DRenderState.h"
#include "T3DErrorDef.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    PassPtr Pass::create(const String &name)
    {
        return T3D_NEW Pass(name);
    }

    //--------------------------------------------------------------------------

    Pass::Pass(const String &name)
        : mName(name)
    {
        mCurrentKeyword.generate();
    }

    //--------------------------------------------------------------------------

    PassPtr Pass::clone() const
    {
        PassPtr pass = create(getName());
        pass->mShaderName = mShaderName;
        pass->mTags = mTags;
        pass->mLightMode = mLightMode;
        pass->mRenderState = mRenderState;
        pass->mCurrentKeyword = mCurrentKeyword;
        pass->mKeywords = mKeywords;
        pass->mVertexShaders = mVertexShaders;
        pass->mPixelShaders = mPixelShaders;
        pass->mGeometryShaders = mGeometryShaders;
        pass->mHullShaders = mHullShaders;
        pass->mDomainShaders = mDomainShaders;
        pass->mComputeShaders = mComputeShaders;
        pass->mIsKeywordDirty = mIsKeywordDirty;
        return pass;
    }
    
    //--------------------------------------------------------------------------

    TResult Pass::compile()
    {
        TResult ret = T3D_OK;

        auto compileShader = [this](const ShaderVariantSets &shaders)
        {
            TResult ret = T3D_OK;
            
            for (const auto &kv : shaders)
            {
                const ShaderKeyword &keyword = kv.first;
                ShaderVariantSetPtr set = kv.second;
                if (set == nullptr)
                {
                    continue;
                }

                // 只编译当前渲染后端语言对应的那一个变体
                ShaderVariantPtr shader = set->getActiveVariant();
                if (shader == nullptr)
                {
                    T3D_LOG_ERROR(LOG_TAG_RESOURCE, "No shader variant matched current shading language under keyword [%s] ! The bundle may not be baked for the active renderer.", keyword.getName().c_str());
                    ret = T3D_ERR_RES_INVALID_SHADER;
                    break;
                }

                T3D_LOG_INFO(LOG_TAG_RESOURCE, "Start compiling shader variant [%s] ...", keyword.getName().c_str());
                ret = shader->compile();
                if (T3D_FAILED(ret))
                {
                    T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Failed to compile shader [%s] ! ERROR [%d]", keyword.getName().c_str(), ret);
                    break;
                }
                T3D_LOG_INFO(LOG_TAG_RESOURCE, "Completed compiling shader variant !");
            }

            return ret;
        };

        do
        {
            T3D_LOG_DEBUG(LOG_TAG_RESOURCE, "Start compiling pass [%s] ...", getName().c_str());
            
            // 编译 vertex shader
            ret = compileShader(mVertexShaders);
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Failed to compile vertex shaders !");
                break;
            }

            T3D_LOG_DEBUG(LOG_TAG_RESOURCE, "Completed compiling vertex shaders !");

            // 编译 hull shader
            ret = compileShader(mHullShaders);
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Failed to compile hull shaders !");
                break;
            }

            T3D_LOG_DEBUG(LOG_TAG_RESOURCE, "Completed compiling hull shaders !");
            
            // 编译 domain shader
            ret = compileShader(mDomainShaders);
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Failed to compile domain shaders !");
                break;
            }

            T3D_LOG_DEBUG(LOG_TAG_RESOURCE, "Completed compiling domain shaders !");
            
            // 编译 gemometry shader
            ret = compileShader(mGeometryShaders);
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Failed to compile geometry shaders !");
                break;
            }

            T3D_LOG_DEBUG(LOG_TAG_RESOURCE, "Completed compling geometry shaders !");
            
            // 编译 pixel shader
            ret = compileShader(mPixelShaders);
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Failed to compile pixel shaders !");
                break;
            }

            T3D_LOG_DEBUG(LOG_TAG_RESOURCE, "Completed compiling pixel shaders !");

            // 编译 compute shader
            ret = compileShader(mComputeShaders);
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Failed to compile compute shaders !");
                break;
            }

            T3D_LOG_DEBUG(LOG_TAG_RESOURCE, "Completed compiling compute shaders !");
            
            T3D_LOG_DEBUG(LOG_TAG_RESOURCE, "Completed compiling technique !");
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult Pass::reflect()
    {
        auto reflectShader = [](const ShaderVariantSets &shaders)
        {
            TResult ret = T3D_OK;
            
            for (const auto &kv : shaders)
            {
                ShaderVariantSetPtr set = kv.second;
                if (set == nullptr)
                {
                    continue;
                }

                // 只反射当前渲染后端语言对应的那一个变体
                ShaderVariantPtr shader = set->getActiveVariant();
                if (shader == nullptr)
                {
                    T3D_LOG_ERROR(LOG_TAG_RESOURCE, "No shader variant matched current shading language under keyword [%s] !", kv.first.getName().c_str());
                    ret = T3D_ERR_RES_INVALID_SHADER;
                    break;
                }

                ret = shader->reflect();
                if (T3D_FAILED(ret))
                {
                    break;
                }
            }

            return ret;
        };
        
        TResult ret = T3D_OK;

        do
        {
            ret = reflectShader(mVertexShaders);
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Failed to reflect vertex shader !");
                break;
            }

            ret = reflectShader(mHullShaders);
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Failed to reflect hull shader !");
                break;
            }

            ret = reflectShader(mDomainShaders);
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Failed to reflect domain shader !");
                break;
            }

            ret = reflectShader(mGeometryShaders);
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Failed to reflect geometry shader !");
                break;
            }

            ret = reflectShader(mPixelShaders);
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Failed to reflect pixel shader !");
                break;
            }

            ret = reflectShader(mComputeShaders);
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Failed to reflect compute shader !");
                break;
            }
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------
    
    bool Pass::addTag(const String &key, const String &value)
    {
        auto rval = mTags.emplace(key, value);
        if (rval.second)
        {
            toTagValue(key, rval.first->second);
        }
        return rval.second;
    }
    
    //--------------------------------------------------------------------------

    void Pass::removeTag(const String &key)
    {
        mTags.erase(key);
        resetTagValue(key);
    }
    
    //--------------------------------------------------------------------------

    bool Pass::getTag(const String &key, String &value) const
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

    bool Pass::setTag(const String &key, const String &value)
    {
        const auto itr = mTags.find(key);
        if (itr == mTags.end())
        {
            T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Set tag failed ! Key (%s) did not exist ! Use addTag() to add tags !", key.c_str());
            return false;
        }

        itr->second = value;
        toTagValue(key, itr->second);
        
        return true;
    }
    
    //--------------------------------------------------------------------------

    void Pass::toTagValues()
    {
        for (auto &kv : mTags)
        {
            toTagValue(kv.first, kv.second);
        }
    }

    //--------------------------------------------------------------------------

    void Pass::toTagValue(const String &key, const String &value)
    {
        if (key == ShaderLab::kBuiltinTagLightMode)
        {
            if (ShaderLab::kBuiltinLightModeShadowCasterStr == value)
            {
                mLightMode = ShaderLab::kBuiltinLightModeShadowCaster;
            }
            else if (ShaderLab::kBuiltinLightModeForwardBaseStr == value)
            {
                mLightMode = ShaderLab::kBuiltinLightModeForwardBase;
            }
            else if (ShaderLab::kBuiltinLightModeForwardAddStr == value)
            {
                mLightMode = ShaderLab::kBuiltinLightModeForwardAdd;
            }
            else if (ShaderLab::kBuiltinLightModeOITBuildStr == value)
            {
                mLightMode = ShaderLab::kBuiltinLightModeOITBuild;
            }
        }
    }

    //--------------------------------------------------------------------------

    void Pass::resetTagValue(const String &key)
    {
        if (key == ShaderLab::kBuiltinTagLightMode)
        {
            mLightMode = ShaderLab::kBuiltinLightModeNone;
        }
    }

    //--------------------------------------------------------------------------

    TResult Pass::addShaderVariant(const ShaderKeyword &keyword, ShaderVariantPtr variant)
    {
        TResult ret = T3D_OK;

        // 同一 keyword 可能被多个语言变体重复添加，这里只在首次出现时登记 keyword，
        // 后续相同 keyword 的其它语言变体属于正常情况，不再告警。
        const auto itr = std::find(mKeywords.begin(), mKeywords.end(), keyword);
        if (itr == mKeywords.end())
        {
            mKeywords.push_back(keyword);
        }

        ShaderVariantSets *vars = nullptr;

        switch (variant->getShaderStage())
        {
        case SHADER_STAGE::kVertex:
            {
                vars = &mVertexShaders;
            }
            break;
        case SHADER_STAGE::kPixel:
            {
                vars = &mPixelShaders;
            }
            break;
        case SHADER_STAGE::kCompute:
            {
                vars = &mComputeShaders;
            }
            break;
        case SHADER_STAGE::kGeometry:
            {
                vars = &mGeometryShaders;
            }
            break;
        case SHADER_STAGE::kHull:
            {
                vars = &mHullShaders;
            }
            break;
        case SHADER_STAGE::kDomain:
            {
                vars = &mDomainShaders;
            }
            break;
        default:
            break;
        }

        if (vars == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Add shader variant failed ! Unknown shader stage !");
            return T3D_ERR_RES_INVALID_SHADER;
        }

        // 以 keyword 定位 / 新建多语言变体集合，再按变体语言放进去
        ShaderVariantSetPtr set;
        auto sitr = vars->find(keyword);
        if (sitr == vars->end())
        {
            set = ShaderVariantSet::create();
            vars->insert(ShaderVariantSetsValue(keyword, set));
        }
        else
        {
            set = sitr->second;
        }

        set->putVariant(variant->getLanguage(), variant);
        variant->setPass(this);
        
        return ret;
    }
    
    //--------------------------------------------------------------------------

    TResult Pass::removeShaderVariant(const ShaderKeyword &keyword)
    {
        TResult ret = T3D_OK;

        const auto itr = std::find(mKeywords.begin(), mKeywords.end(), keyword);
        if (itr == mKeywords.end())
        {
            T3D_LOG_WARNING(LOG_TAG_RESOURCE, "Remove shader variant failed ! Keyword did not exist !");
            return T3D_ERR_NOT_FOUND;
        }

        mKeywords.erase(itr);

        // 移除该 keyword 下所有语言变体集合；逐个清空所属 pass 引用
        auto eraseKeyword = [&keyword](ShaderVariantSets &shaders)
        {
            auto it = shaders.find(keyword);
            if (it != shaders.end())
            {
                if (it->second != nullptr)
                {
                    for (const auto &lv : it->second->getVariants())
                    {
                        if (lv.second != nullptr)
                        {
                            lv.second->setPass(nullptr);
                        }
                    }
                }
                shaders.erase(it);
            }
        };

        eraseKeyword(mVertexShaders);
        eraseKeyword(mPixelShaders);
        eraseKeyword(mGeometryShaders);
        eraseKeyword(mHullShaders);
        eraseKeyword(mDomainShaders);
        eraseKeyword(mComputeShaders);

        return ret;
    }

    //--------------------------------------------------------------------------

    void Pass::onPostLoad()
    {
        auto setPass = [this](ShaderVariantSets &shaders)
        {
            for (const auto &kv : shaders)
            {
                if (kv.second == nullptr)
                {
                    continue;
                }
                for (const auto &lv : kv.second->getVariants())
                {
                    if (lv.second != nullptr)
                    {
                        lv.second->setPass(this);
                    }
                }
            }
        };
        
        setPass(mVertexShaders);
        setPass(mPixelShaders);
        setPass(mGeometryShaders);
        setPass(mHullShaders);
        setPass(mDomainShaders);
        setPass(mComputeShaders);
    }

    //--------------------------------------------------------------------------
}


