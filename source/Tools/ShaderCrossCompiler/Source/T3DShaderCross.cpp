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


#include "T3DShaderCross.h"

#include <complex>

#include "SLParser.h"
#include "T3DShaderCompiler.h"
#include "Material/T3DShaderVariantSet.h"


namespace Tiny3D
{
    using namespace shaderlab;

    #define SCC_VERSION_00000100            0x00000100
    #define SCC_CURRENT_VERSION             SCC_VERSION_00000100

    //--------------------------------------------------------------------------

    ShaderCrossPtr ShaderCross::create()
    {
        ShaderCrossPtr ptr = T3D_NEW ShaderCross();
        // ptr->release();
        return ptr;
    }

    //--------------------------------------------------------------------------
    
    bool ShaderCross::compile(int32_t argc, const char *argv[])
    {
        bool ret = false;

        do 
        {
            Args args;

            printCommand(argc, argv);

            // parse arguments
            ret = parse(argc, argv, args);
            if (!ret)
            {
                if (args.hasOptions(Args::OPT_PRINT_HELP))
                {
                    printUsage();
                }
                break;
            }

            if (args.hasOptions(Args::OPT_PRINT_HELP))
            {
                printUsage();
                ret = true;
                break;
            }

            if (args.hasOptions(Args::OPT_PRINT_VERSION))
            {
                printVersion();
                ret = true;
                break;
            }

            // 放在参数解析之后：--help 之类不编译的调用不该因缺 dxcompiler 而失败
            String reason;
            if (!HLSLCrossCompiler::isAvailable(reason))
            {
                SCC_LOG_ERROR("Shader compiler backend unavailable: %s", reason.c_str());
                ret = false;
                break;
            }

            // 编译生成对应平台的shader以及 render state 文件
            ret = compile(mInputFile, mOutputDir, args);
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    bool ShaderCross::compile(const String& input, const Args& args)
    {
        return compile(input, "", args);
    }

    //--------------------------------------------------------------------------

    bool ShaderCross::compile(const String& input, const String& output, const Args& args)
    {
        bool ret = false;

        do 
        {
            if (input.empty())
            {
                // 没有输入文件
                SCC_LOG_ERROR("Empty input file ! Use -h for help.");
                break;
            }

            // 读取源文件内容
            String content;
            ret = readSourceFile(content, input);
            if (!ret)
            {
                break;
            }

            // 记录参数
            mArgs = args;

            // 生成输出文件目录和文件名
            String dir, title, ext;
            Dir::parsePath(input, dir, title, ext);

            if (output.empty())
            {
                // 输出文件夹为空
                mOutputDir = dir;
            }

            if (mArgs.baseName.empty())
            {
                mArgs.baseName = title;
            }

            if (args.hasOptions(Args::Options::OPT_NATIVE_SHADER))
            {
                // 交叉编译原生着色器
                ret = compileNativeShader(content);
            }
            else
            {
                // 交叉编译 shader lab
                ret = compileShaderLab(content);
            }
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    bool ShaderCross::compileShaderLab(const String &content)
    {
        bool ret = false;

        do
        {
            // 解析 Shader Lab 语法，解析出 native shader
            auto source = ParseShaderLab(content.c_str(), content.size());

            // 处理源数据
            ret = compile(source);
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    bool ShaderCross::compileNativeShader(const String &content)
    {
        bool ret = false;

        do
        {
            ShaderCompilerPtr compiler = ShaderCompiler::create();
            ret = compiler->compile(content, mInputFile, mOutputDir, mArgs);
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    bool ShaderCross::readSourceFile(String& content, const String& input)
    {
        bool ret = false;

        FileDataStream fs;
        uint8_t* data = nullptr;

        do
        {
            if (!Dir::exists(input))
            {
                SCC_LOG_ERROR("%s does not exist !", input.c_str());
                ret = false;
                break;
            }

            // 打开文件
            if (!fs.open(input.c_str(), FileDataStream::E_MODE_READ_ONLY))
            {
                SCC_LOG_ERROR("Open %s failed !", input.c_str());
                ret = false;
                break;
            }

            // 读取文件
            size_t size = (size_t)fs.size();
            data = T3D_POD_NEW_ARRAY(uint8_t, size);
            size_t bytesOfRead = fs.read(data, size);
            if (size != bytesOfRead)
            {
                SCC_LOG_ERROR("Read %s data failed !", input.c_str());
                ret = false;
                break;
            }

            fs.close();

            content.assign((const char*)data, size);

            T3D_POD_SAFE_DELETE_ARRAY(data);

            ret = true;
        } while (false);


        if (fs.isOpened())
        {
            fs.close();
        }

        T3D_POD_SAFE_DELETE_ARRAY(data);

        return ret;
    }

    //--------------------------------------------------------------------------

    bool ShaderCross::compile(shaderlab::SLShader* source)
    {
        bool ret = true;

        mCurrentSource = source;

        do 
        {
            String shaderName = mArgs.baseName + "." + Resource::EXT_SHADER;
            ShaderPtr shader;
            if (mArgs.uuid == UUID::INVALID)
            {
                shader = T3D_SHADER_MGR.createShader(mArgs.baseName);
            }
            else
            {
                shader = T3D_SHADER_MGR.createShader(mArgs.baseName, mArgs.uuid);
            }

            ret = translate(*source, shader);
            if (!ret)
            {
                break;
            }

            Archive *archive = T3D_ARCHIVE_MGR.loadArchive(mOutputDir, ARCHIVE_TYPE_FS, Archive::AccessMode::kReadTruncate);
            T3D_SHADER_MGR.saveShader(archive, shaderName, shader);

            // ArchivePtr arch = T3D_ARCHIVE_MGR.loadArchive(mOutputDir, ARCHIVE_TYPE_FS, Archive::AccessMode::kReadOnly);
            // ShaderPtr shader1 = T3D_SHADER_MGR.loadShader(arch, shaderName);
            //
            // T3D_SHADER_MGR.saveShader(shader1, archive);
            // int a = 0;
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    bool ShaderCross::translate(const shaderlab::SLShader& src, ShaderPtr dst)
    {
        bool ret = true;

        do 
        {
            // properties
            for (auto itr = src.properties.props.begin(); itr != src.properties.props.end(); ++itr)
            {
                auto srcProp = *itr;
                ret = ret && translate(srcProp, dst);
            }

            // Sub Shader
            for (auto itr = src.subShaders.begin(); itr != src.subShaders.end(); ++itr)
            {
                auto srcSubShader = *itr;
                ret = ret && translate(*srcSubShader, dst);
            }

            if (!ret)
            {
                break;
            }

            // Fallback
            // if (src.fallbackName.empty())
            // {
            //     auto fallback = dst->mutable_fallback();
            //     fallback->mutable_enable()->set_value(false);
            // }
            // else
            // {
            //     auto fallback = dst->mutable_fallback();
            //     fallback->mutable_name()->set_value(src.fallbackName);
            // }

        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    bool ShaderCross::translate(const SLPropValue& src, ShaderPtr dst)
    {        
        // property name

        // property display name

        // property value
        switch (src.type)
        {
        case SLPropValue::kColor:
            {
                // dst->addConstantInitData(src.name, src.value, sizeof(ColorRGBA));
                // ShaderConstantParam::DATA_TYPE dataType = ShaderConstantParam::DATA_TYPE::DT_COLOR;
                // Buffer buffer;
                // buffer.setData(src.value, sizeof(ColorRGBA));
                // ShaderConstantParamPtr param = ShaderConstantParam::create(src.name, buffer.Data, buffer.DataSize, dataType);
                // dst->addConstantParam(param);
                ShaderConstantValuePtr constValue = ShaderConstantValue::create(src.name, ShaderConstantParam::DATA_TYPE::DT_COLOR, sizeof(ColorRGBA));
                ColorRGBA color(src.value[0], src.value[1], src.value[2], src.value[3]);
                constValue->setColor(color);
                dst->addConstantValue(constValue);
            }
            break;
        case SLPropValue::kVector:
            {
                // dst->addConstantInitData(src.name, src.value, sizeof(Vector4));
                // ShaderConstantParam::DATA_TYPE dataType = ShaderConstantParam::DATA_TYPE::DT_VECTOR4;
                // Buffer buffer;
                // buffer.setData(src.value, sizeof(Vector4));
                // ShaderConstantParamPtr param = ShaderConstantParam::create(src.name, buffer.Data, buffer.DataSize, dataType);
                // dst->addConstantParam(param);
                ShaderConstantValuePtr constValue = ShaderConstantValue::create(src.name, ShaderConstantParam::DATA_TYPE::DT_VECTOR4, sizeof(Vector4));
                Vector4 vector(src.value[0], src.value[1], src.value[2], src.value[3]);
                constValue->setVector(vector);
                dst->addConstantValue(constValue);
            }
            break;
        case SLPropValue::kFloat:
            {
                // dst->addConstantInitData(src.name, src.value, sizeof(float32_t));
                // ShaderConstantParam::DATA_TYPE dataType = ShaderConstantParam::DATA_TYPE::DT_FLOAT;
                // Buffer buffer;
                // buffer.setData(&src.value[0], sizeof(float32_t));
                // ShaderConstantParamPtr param = ShaderConstantParam::create(src.name, buffer.Data, buffer.DataSize, dataType);
                // dst->addConstantParam(param);
                ShaderConstantValuePtr constValue = ShaderConstantValue::create(src.name, ShaderConstantParam::DATA_TYPE::DT_FLOAT, sizeof(float));
                constValue->setFloat(src.value[0]);
                dst->addConstantValue(constValue);
            }
            break;
        case SLPropValue::kRange:
            {
                // dst->addConstantInitData(src.name, src.value, sizeof(float32_t));
                // val->set_value(src.value[0]);
                // val->set_lower(src.value[1]);
                // val->set_upper(src.value[2]);
                // ShaderConstantParam::DATA_TYPE dataType = ShaderConstantParam::DATA_TYPE::DT_FLOAT;
                // Buffer buffer;
                // buffer.setData(&src.value[0], sizeof(float32_t));
                // ShaderConstantParamPtr param = ShaderConstantParam::create(src.name, buffer.Data, buffer.DataSize, dataType);
                // dst->addConstantParam(param);
                ShaderConstantValuePtr constValue = ShaderConstantValue::create(src.name, ShaderConstantParam::DATA_TYPE::DT_FLOAT, sizeof(float));
                constValue->setFloat(src.value[0]);
                dst->addConstantValue(constValue);
            }
            break;
        case SLPropValue::kTexture:
            {
                TEXTURE_TYPE texType = TEXTURE_TYPE::TT_2D;
                
                switch (src.texture.dimension)
                {
                case TextureDimension::kTexDim2D:
                    {
                        // auto val = value->mutable_tex2d();
                        // val->set_value(src.texture.name);
                        texType = TEXTURE_TYPE::TT_2D;
                    }
                    break;
                case TextureDimension::kTexDim2DArray:
                    {
                        // auto val = value->mutable_tex2d_array();
                        // val->set_value(src.texture.name);
                        texType = TEXTURE_TYPE::TT_2D_ARRAY;
                    }
                    break;
                case TextureDimension::kTexDim3D:
                    {
                        // auto val = value->mutable_tex3d();
                        // val->set_value(src.texture.name);
                        texType = TEXTURE_TYPE::TT_3D;
                    }
                    break;
                case TextureDimension::kTexDimCUBE:
                    {
                        // auto val = value->mutable_cubemap();
                        // val->set_value(src.texture.name);
                        texType = TEXTURE_TYPE::TT_CUBE;
                    }
                    break;
                case TextureDimension::kTexDimCUBEArray:
                    {
                        // auto val = value->mutable_cubemap_array();
                        // val->set_value(src.texture.name);
                        texType = TEXTURE_TYPE::TT_CUBE_ARRAY;
                    }
                    break;
                }

                ShaderSamplerParamPtr param = ShaderSamplerParam::create(src.name);
                param->setTextureType(texType);
                dst->addSamplerParam(param);
            }
            break;
        }

        return true;
    }

    //--------------------------------------------------------------------------

    bool ShaderCross::translate(const shaderlab::SLSubShader& src, ShaderPtr dst)
    {
        bool ret = true;

        std::stringstream ss;
        ss << dst->getTechniques().size();
        TechniquePtr tech = Technique::create(ss.str());
        dst->addTechnique(tech);

        // LOD
        // dst->set_lod(src.lod);
        tech->setLOD(src.lod);

        // tags
        for (auto val : src.tags)
        {
            const auto &key = val.first;
            const auto &value = val.second;
            // dst->mutable_tags()->insert({ key, value });
            tech->addTag(key, value);
        }

        // render states

        // passes
        for (auto val : src.passes)
        {
            // auto dstPass = dst->add_passes();
            ret = ret && translate(*val, tech);
        }

        return ret;
    }

    //--------------------------------------------------------------------------

    bool ShaderCross::translate(const shaderlab::SLPassBase& src, TechniquePtr tech)
    {
        bool ret = true;

        switch (src.type)
        {
        case SLPassBase::kPassNormal:
            {
                const SLNormalPass& normalPass = dynamic_cast<const SLNormalPass&>(src);
                ret = translate(normalPass, tech);
            }
            break;
        case SLPassBase::kPassUse:
            {
                // const SLUsePass& usePass = dynamic_cast<const SLUsePass&>(src);
                // ret = translate(usePass, tech);
            }
            break;
        case SLPassBase::kPassCompiled:
            break;
        case SLPassBase::kPassGrab:
            {
                // GrabPass is a special pass type for frame buffer capture
                // Currently we just skip it as the engine handles it differently
            }
            break;
        }

        return ret;
    }

    //--------------------------------------------------------------------------

    // bool ShaderCross::translate(const shaderlab::SLUsePass& src, Script::ShaderSystem::Pass* dst)
    // {
    //     auto pass = dst->mutable_use_pass();
    //     pass->set_value(src.useName);
    //
    //     return true;
    // }

    //--------------------------------------------------------------------------

    bool ShaderCross::translate(const shaderlab::SLNormalPass& src, TechniquePtr tech)
    {
        bool ret = true;

        // name
        // dst->set_name(src.state.name);
        PassPtr pass = Pass::create(src.state.name);

        // tags
        for (auto itr = src.state.tags.begin(); itr != src.state.tags.end(); ++itr)
        {
            auto key = itr->first;
            auto value = itr->second;
            // dst->mutable_tags()->insert({ key, value });
            pass->addTag(key, value);
        }

        // render states
        RenderStatePtr state = RenderState::create();
        ret = ret && translate(src.state, state);
        pass->setRenderState(state);
        
        // program(s) - support multiple program blocks per pass
        for (const auto& prog : src.programs)
        {
            ret = ret && translate(prog, pass);
        }
        if (ret)
        {
            ShaderKeyword kw;
            kw.addKeyword("");
            kw.generate();
            pass->setCurrentKeyword(kw);
            tech->addPass(pass);
        
            auto reflectShader = [](const ShaderVariantSets &shaders)
            {
                bool ret = true;
                for (const auto &kv : shaders)
                {
                    ShaderVariantSetPtr set = kv.second;
                    if (set == nullptr)
                    {
                        continue;
                    }

                    // scc 的反射上下文（D3D11/HLSL）只能编译/反射与之匹配语言的变体，
                    // 故仅反射 active 语言（HLSL）基准变体；其余语言变体共用同一
                    // 逻辑常量布局，直接复制其反射参数，避免用 D3D11 去编译 GLSL/ESSL/SPIR-V。
                    ShaderVariantPtr base = set->getActiveVariant();
                    if (base == nullptr)
                    {
                        continue;
                    }

                    if (T3D_FAILED(base->reflect()))
                    {
                        ret = false;
                        break;
                    }

                    for (const auto &lv : set->getVariants())
                    {
                        if (lv.second != nullptr && lv.second != base)
                        {
                            lv.second->copyReflectionParamsFrom(*base);
                        }
                    }
                }
                return ret;
            };
        
            ret = reflectShader(pass->getVertexShaders());
            ret = ret && reflectShader(pass->getPixelShaders());
            ret = ret && reflectShader(pass->getGeometryShaders());
            ret = ret && reflectShader(pass->getHullShaders());
            ret = ret && reflectShader(pass->getDomainShaders());
            ret = ret && reflectShader(pass->getComputeShaders());
        }

        return ret;
    }

    //--------------------------------------------------------------------------

    bool ShaderCross::translate(const shaderlab::SLShaderState& src, RenderStatePtr state)
    {
        bool ret = true;

        BlendDesc blend;
        // alpha to mask
        // dst->set_alpha2mask((bool)src.alphaToMask.val);
        blend.AlphaToCoverageEnable = src.alphaToMask.val;

        // blend
        // auto blend = dst->mutable_blend();
        // auto blend_state = blend->mutable_state();
        // blend_state->set_src_rgb(getBlendFactor(src.srcBlend));
        // blend_state->set_dst_rgb(getBlendFactor(src.destBlend));
        // blend_state->set_src_alpha(getBlendFactor(src.srcBlendAlpha));
        // blend_state->set_dst_alpha(getBlendFactor(src.destBlendAlpha));
        blend.RenderTargetStates[0].SrcBlend = getBlendFactor(src.srcBlend);
        blend.RenderTargetStates[0].DestBlend = getBlendFactor(src.destBlend);
        blend.RenderTargetStates[0].SrcBlendAlpha = getBlendFactor(src.srcBlendAlpha);
        blend.RenderTargetStates[0].DstBlendAlpha = getBlendFactor(src.destBlendAlpha);

        // blend op
        // dst->set_blend_op(getBlendOp(src.blendOp));
        blend.RenderTargetStates[0].BlendOp = getBlendOp(src.blendOp);
        blend.RenderTargetStates[0].BlendOpAlpha = getBlendOp(src.blendOpAlpha);

        // shaderlab 没有单独的开关：Blend Off 与缺省都是 One Zero + Add，其余组合都要打开混合
        const auto isValue = [](const shaderlab::SLFloat &v, int32_t value)
        {
            return (int32_t)v.val == value;
        };
        blend.RenderTargetStates[0].BlendEnable =
            !isValue(src.srcBlend, shaderlab::kBlendOne) || !isValue(src.destBlend, shaderlab::kBlendZero)
            || !isValue(src.srcBlendAlpha, shaderlab::kBlendOne) || !isValue(src.destBlendAlpha, shaderlab::kBlendZero)
            || !isValue(src.blendOp, shaderlab::kBlendOpAdd) || !isValue(src.blendOpAlpha, shaderlab::kBlendOpAdd);

        // color mask
        // auto colorMask = dst->mutable_color_mask();
        // auto color_mask_state = colorMask->mutable_state1();
        // color_mask_state->set_channels(src.colMask.val);
        blend.RenderTargetStates[0].ColorMask = src.colMask.val;

        state->setBlendDesc(blend);

        RasterizerDesc rasterizer;
        // conservative
        rasterizer.Conservative = (bool)src.conservative.val;
        
        // culling
        // dst->set_cull(getCulling(src.culling));
        rasterizer.CullMode = getCulling(src.culling);

        // depth bias
        // auto depth_bias = dst->mutable_depth_bias();
        // depth_bias->set_factor(src.offsetFactor.val);
        // depth_bias->set_units(src.offsetUnits.val);
        rasterizer.DepthBias = src.offsetUnits.val;
        rasterizer.SlopeScaledDepthBias = src.offsetFactor.val;
        
        state->setRasterizerDesc(rasterizer);

        DepthStencilDesc depthStencil;

        // stencil
        // auto stencil = dst->mutable_stencil();
        // stencil->set_ref(src.stencilRef.val);
        // stencil->set_read_mask(src.stencilReadMask.val);
        // stencil->set_write_mask(src.stencilWriteMask.val);
        // auto stencil_op = stencil->mutable_op();
        // ret = ret && translate(src.stencilOp, stencil_op);
        // auto stencil_op_back = stencil->mutable_op_back();
        // ret = ret && translate(src.stencilOpBack, stencil_op_back);
        // auto stencil_op_front = stencil->mutable_op_front();
        // ret = ret && translate(src.stencilOpFront, stencil_op_front);
        depthStencil.StencilRef = src.stencilRef.val;
        depthStencil.StencilReadMask = src.stencilReadMask.val;
        depthStencil.StencilWriteMask = src.stencilWriteMask.val;
        translate(src.stencilOpFront, depthStencil.FrontFace);

        // z clip
        rasterizer.DepthClipEnable = (bool)src.zClip.val;

        shaderlab::CompareFunction c = (shaderlab::CompareFunction)src.zTest.val;
        if (c != shaderlab::CompareFunction::kFuncDisabled)
        {
            depthStencil.DepthTestEnable = true;
        }
        
        // z test
        // dst->set_z_test(getCompare(src.zTest));
        depthStencil.DepthFunc = getCompare(src.zTest);

        // z write
        // dst->set_z_write((bool)src.zWrite.val);
        depthStencil.DepthWriteEnable = src.zWrite.val;

        state->setDepthStencilDesc(depthStencil);

        return ret;
    }

    //--------------------------------------------------------------------------

    bool ShaderCross::translate(const shaderlab::SLStencilOperation& src, StencilOpDesc &dst)
    {
        // dst->set_comp(getCompare(src.comp));
        // dst->set_pass(getStencilOp(src.pass));
        // dst->set_fail(getStencilOp(src.fail));
        // dst->set_z_fail(getStencilOp(src.zFail));
        dst.StencilFunc = getCompare(src.comp);
        dst.StencilPassOp = getStencilOp(src.pass);
        dst.StencilFailOp = getStencilOp(src.fail);
        dst.StencilDepthFailOp = getStencilOp(src.zFail);
        return true;
    }

    //--------------------------------------------------------------------------

    BlendFactor ShaderCross::getBlendFactor(shaderlab::SLFloat src) const
    {
        BlendFactor factor = BlendFactor::kZero;

        shaderlab::BlendMode m = (shaderlab::BlendMode)src.val;

        switch (m)
        {
        case shaderlab::BlendMode::kBlendZero:
            factor = BlendFactor::kZero;
            break;
        case shaderlab::BlendMode::kBlendOne:
            factor = BlendFactor::kOne;
            break;
        case shaderlab::BlendMode::kBlendDstColor:
            factor = BlendFactor::kDstColor;
            break;
        case shaderlab::BlendMode::kBlendSrcColor:
            factor = BlendFactor::kSrcColor;
            break;
        case shaderlab::BlendMode::kBlendOneMinusDstColor:
            factor = BlendFactor::kOneMinusDstColor;
            break;
        case shaderlab::BlendMode::kBlendSrcAlpha:
            factor = BlendFactor::kSrcAlpha;
            break;
        case shaderlab::BlendMode::kBlendOneMinusSrcColor:
            factor = BlendFactor::kOneMinusSrcColor;
            break;
        case shaderlab::BlendMode::kBlendDstAlpha:
            factor = BlendFactor::kDstAlpha;
            break;
        case shaderlab::BlendMode::kBlendOneMinusDstAlpha:
            factor = BlendFactor::kOneMinusDstAlpha;
            break;
        case shaderlab::BlendMode::kBlendSrcAlphaSaturate:
            factor = BlendFactor::kSrcAlphaSaturate;
            break;
        case shaderlab::BlendMode::kBlendOneMinusSrcAlpha:
            factor = BlendFactor::kOneMinusSrcAlpha;
            break;
        case shaderlab::BlendMode::kBlendConstant:
            factor = BlendFactor::kBlendConstant;
            break;
        case shaderlab::BlendMode::kBlendOneMinusConstant:
            factor = BlendFactor::kOneMinusBlendConstant;
            break;
        case shaderlab::BlendMode::kBlendSrc1Color:
            factor = BlendFactor::kSrc1Color;
            break;
        case shaderlab::BlendMode::kBlendOneMinusSrc1Color:
            factor = BlendFactor::kOneMinusSrc1Color;
            break;
        case shaderlab::BlendMode::kBlendSrc1Alpha:
            factor = BlendFactor::kSrc1Alpha;
            break;
        case shaderlab::BlendMode::kBlendOneMinusSrc1Alpha:
            factor = BlendFactor::kOneMinusSrc1Alpha;
            break;
        default:
            break;
        }

        return factor;
    }

    //--------------------------------------------------------------------------

    BlendOperation ShaderCross::getBlendOp(shaderlab::SLFloat src) const
    {
        BlendOperation op = BlendOperation::kAdd;

        shaderlab::BlendOp o = (shaderlab::BlendOp)src.val;

        switch (o)
        {
        case shaderlab::BlendOp::kBlendOpAdd:
            op = BlendOperation::kAdd;
            break;
        case shaderlab::BlendOp::kBlendOpSub:
            op = BlendOperation::kSubtract;
            break;
        case shaderlab::BlendOp::kBlendOpRevSub:
            op = BlendOperation::kReverseSubtract;
            break;
        case shaderlab::BlendOp::kBlendOpMin:
            op = BlendOperation::kMin;
            break;
        case shaderlab::BlendOp::kBlendOpMax:
            op = BlendOperation::kMax;
            break;
        case shaderlab::BlendOp::kBlendOpLogicalClear:
            // op = BlendOperation::kClear;
            break;
        case shaderlab::BlendOp::kBlendOpLogicalSet:
            // op = BlendOperation::SET;
            break;
        case shaderlab::BlendOp::kBlendOpLogicalCopy:
            // op = BlendOperation::COPY;
            break;
        case shaderlab::BlendOp::kBlendOpLogicalCopyInverted:
            // op = BlendOperation::COPY_INVERTED;
            break;
        case shaderlab::BlendOp::kBlendOpLogicalNoop:
            // op = BlendOperation::NOOP;
            break;
        case shaderlab::BlendOp::kBlendOpLogicalInvert:
            // op = BlendOperation::INVERT;
            break;
        case shaderlab::BlendOp::kBlendOpLogicalAnd:
            // op = BlendOperation::AND;
            break;
        case shaderlab::BlendOp::kBlendOpLogicalNand:
            // op = BlendOperation::NAND;
            break;
        case shaderlab::BlendOp::kBlendOpLogicalOr:
            // op = BlendOperation::OR;
            break;
        case shaderlab::BlendOp::kBlendOpLogicalNor:
            // op = BlendOperation::NOR;
            break;
        case shaderlab::BlendOp::kBlendOpLogicalXor:
            // op = BlendOperation::XOR;
            break;
        case shaderlab::BlendOp::kBlendOpLogicalEquiv:
            // op = BlendOperation::EQUIV;
            break;
        case shaderlab::BlendOp::kBlendOpLogicalAndReverse:
            // op = BlendOperation::AND_REVERSE;
            break;
        case shaderlab::BlendOp::kBlendOpLogicalAndInverted:
            // op = BlendOperation::AND_INVERTED;
            break;
        case shaderlab::BlendOp::kBlendOpLogicalOrReverse:
            // op = BlendOperation::OR_REVERSE;
            break;
        case shaderlab::BlendOp::kBlendOpLogicalOrInverted:
            // op = BlendOperation::OR_INVERTED;
            break;
        default:
            break;
        }

        return op;
    }

    //--------------------------------------------------------------------------

    CullingMode ShaderCross::getCulling(shaderlab::SLFloat src) const
    {
        CullingMode culling = CullingMode::kBack;

        shaderlab::CullMode mode = (shaderlab::CullMode)src.val;

        switch (mode)
        {
        case shaderlab::CullMode::kCullOff:
            culling = CullingMode::kNone;
            break;
        case shaderlab::CullMode::kCullFront:
            culling = CullingMode::kFront;
            break;
        case shaderlab::CullMode::kCullBack:
            culling = CullingMode::kBack;
            break;
        case shaderlab::CullMode::kCullFrontAndBack:
            break;
        }

        return culling;
    }

    //--------------------------------------------------------------------------

    CompareFunction ShaderCross::getCompare(shaderlab::SLFloat src) const
    {
        CompareFunction comp = CompareFunction::kAlwaysPass;

        shaderlab::CompareFunction c = (shaderlab::CompareFunction)src.val;

        switch (c)
        {
        case shaderlab::CompareFunction::kFuncDisabled:
            break;
        case shaderlab::CompareFunction::kFuncNever:
            comp = CompareFunction::kAlwaysFail;
            break;
        case shaderlab::CompareFunction::kFuncLess:
            comp = CompareFunction::kLess;
            break;
        case shaderlab::CompareFunction::kFuncEqual:
            comp = CompareFunction::kEqual;
            break;
        case shaderlab::CompareFunction::kFuncLEqual:
            comp = CompareFunction::kLessEqual;
            break;
        case shaderlab::CompareFunction::kFuncGreater:
            comp = CompareFunction::kGreater;
            break;
        case shaderlab::CompareFunction::kFuncNotEqual:
            comp = CompareFunction::kNotEqual;
            break;
        case shaderlab::CompareFunction::kFuncGEqual:
            comp = CompareFunction::kGreaterEqual;
            break;
        case shaderlab::CompareFunction::kFuncAlways:
            comp = CompareFunction::kAlwaysPass;
            break;
        default:
            break;
        }

        return comp;
    }

    //--------------------------------------------------------------------------

    StencilOp ShaderCross::getStencilOp(shaderlab::SLFloat src) const
    {
        StencilOp op = StencilOp::kKeep;

        shaderlab::StencilOp o = (shaderlab::StencilOp)src.val;

        switch (o)
        {
        case shaderlab::StencilOp::kStencilOpKeep:
            op = StencilOp::kKeep;
            break;
        case shaderlab::StencilOp::kStencilOpZero:
            op = StencilOp::kZero;
            break;
        case shaderlab::StencilOp::kStencilOpReplace:
            op = StencilOp::kReplace;
            break;
        case shaderlab::StencilOp::kStencilOpIncrSat:
            op = StencilOp::kInc;
            break;
        case shaderlab::StencilOp::kStencilOpDecrSat:
            op = StencilOp::kDec;
            break;
        case shaderlab::StencilOp::kStencilOpInvert:
            op = StencilOp::kInvert;
            break;
        case shaderlab::StencilOp::kStencilOpIncrWrap:
            op = StencilOp::kIncWrap;
            break;
        case shaderlab::StencilOp::kStencilOpDecrWrap:
            op = StencilOp::kDecWrap;
            break;
        }

        return op;
    }

    //--------------------------------------------------------------------------

    // Script::ShaderSystem::ProgramType ShaderCross::getProgramType(shaderlab::ProgramType src) const
    // {
    //     Script::ShaderSystem::ProgramType type = Script::ShaderSystem::ProgramType::HLSL;
    //
    //     switch (src)
    //     {
    //     case shaderlab::ProgramType::kCG:
    //         type = Script::ShaderSystem::ProgramType::CG;
    //         break;
    //     case shaderlab::ProgramType::kHLSL:
    //         type = Script::ShaderSystem::ProgramType::HLSL;
    //         break;
    //     case shaderlab::ProgramType::kGLSL:
    //         type = Script::ShaderSystem::ProgramType::GLSL;
    //         break;
    //     }
    //
    //     return type;
    // }

    //--------------------------------------------------------------------------

    bool ShaderCross::translate(const shaderlab::SLProgram& src, PassPtr pass)
    {
        ShaderCompilerPtr compiler = ShaderCompiler::create();

        // Inject includeCode (from HLSLINCLUDE/CGINCLUDE) before the program source
        String source = src.source;
        if (mCurrentSource != nullptr && !mCurrentSource->includeCode.empty())
        {
            source = mCurrentSource->includeCode + "\n" + source;
        }

        return compiler->compile(source, pass, mInputFile, mOutputDir, mArgs);
    }

    //--------------------------------------------------------------------------

    void ShaderCross::printUsage()
    {
        printf("Usage : \n");
        printf("  scc input_file -t target[,target...] [options]\n");
        printf("    input_file : The source file.\n");
        printf("    -t target_language : Target shading language(s), comma-separated for multiple (glsl, hlsl, essl, spirv, msl_macos, msl_ios). e.g. -t hlsl,glsl,spirv\n");
        printf("    Options : \n");
        printf("      -v : Print version.\n");
        printf("      -h : Print help.\n");
        printf("      -o output_dir : Set the output dir.\n");
        printf("      -n base_name : Output file base name.\n");
        printf("      -m version : Override target language version (e.g. glsl: 400/430/450, essl: 300/310/320, hlsl: 40/50, msl: 2.0/2.1/20100).\n");
        printf("      -On : n is the optimization level from 0 to 3.\n");
        printf("      -d : Translate high level shader language to target shader language with debug information.\n");
        printf("      -b : Output file in binary file format. Default is json file format.\n");
        printf("      -i : Including file path.\n");
        printf("      -u uuid : Assigning UUID to the generated shader.\n");
        printf("      -N : The input shader is native shader, such as hlsl, glsl, metal. It is not shader lab.\n");
        printf("      -D macro[=value] : Define a preprocessor macro. Can be specified multiple times. Only effective with -N.\n");
    }

    //--------------------------------------------------------------------------

    void ShaderCross::printVersion()
    {
        printf("Shader Cross Compiler Version : %s\n", CURRENT_VERSION_STR);
    }

    //--------------------------------------------------------------------------

    void ShaderCross::printCommand(int32_t argc, const char* argv[]) const
    {
        int i = 0;

        for (i = 1; i < argc; ++i)
        {
            if (i > 1)
                printf(" ");
            printf(argv[i]);
        }

        printf("\n");
    }
    
    //--------------------------------------------------------------------------

    bool ShaderCross::parse(int32_t argc, const char* argv[], Args& args)
    {
        bool ret = true;

        if (argc == 0)
        {
            // 没参数，只能直接打印帮助，让用户知道如何使用
            args.options = Args::Options::OPT_PRINT_HELP;
            ret = false;
        }

        int i = 0;

        while (ret && i < argc)
        {
            if (strcmp(argv[i], "-h") == 0)
            {
                // 打印帮助信息
                args.options = Args::OPT_PRINT_HELP;
            }
            else if (strcmp(argv[i], "-v") == 0)
            {
                // 打印版本号
                args.options = Args::OPT_PRINT_VERSION;
            }
            else if (strcmp(argv[i], "-d") == 0)
            {
                // 设置输出调试信息
                args.options |= Args::OPT_ENABLE_DEBUG_INFO;
            }
            else if (strcmp(argv[i], "-t") == 0)
            {
                if (argc - 1 == i)
                {
                    // 参数不够
                    SCC_LOG_ERROR("Missing target platform ! Use -h for help.");
                    ret = false;
                    break;
                }

                ++i;
                // 支持逗号分隔的多目标语言：-t hlsl,glsl,spirv（单值时等价于单元素列表）
                {
                    String targetArg = argv[i];
                    args.targets.clear();
                    size_t start = 0;
                    while (start <= targetArg.length())
                    {
                        size_t comma = targetArg.find(',', start);
                        String one = (comma == String::npos)
                            ? targetArg.substr(start)
                            : targetArg.substr(start, comma - start);

                        // 去除单项首尾空白
                        size_t b = one.find_first_not_of(" \t");
                        size_t e = one.find_last_not_of(" \t");
                        if (b != String::npos && e != String::npos)
                        {
                            args.targets.push_back(one.substr(b, e - b + 1));
                        }

                        if (comma == String::npos)
                        {
                            break;
                        }
                        start = comma + 1;
                    }
                }
            }
            else if (strncmp(argv[i], "-O", 2) == 0)
            {
                // shader 优化级别
                args.optimizeLevel = atoi(argv[i] + 2);
            }
            else if (strcmp(argv[i], "-b") == 0)
            {
                // 是否输出二进制文件
                args.options |= Args::OPT_BINARY_FILE;
            }
            else if (strcmp(argv[i], "-i") == 0)
            {
                // 包含头文件路径
                if (argc - 1 == i)
                {
                    // 参数不够
                    SCC_LOG_ERROR("Missing include path ! Use -h for help.");
                    ret = false;
                    break;
                }

                ++i;
                args.include = argv[i];
            }
            else if (strcmp(argv[i], "-n") == 0)
            {
                // 输出文件的基础名称，所有输出文济名都是这个名称开头
                if (argc - 1 == i)
                {
                    // 参数不够
                    SCC_LOG_ERROR("Missing base name ! Use -h for help.");
                    ret = false;
                    break;
                }

                ++i;
                args.baseName = argv[i];
            }
            else if (strcmp(argv[i], "-m") == 0)
            {
                // 覆盖目标方言版本号（如 GLSL 430、ESSL 300/310、HLSL 50、MSL 2.1/20100）
                if (argc - 1 == i)
                {
                    SCC_LOG_ERROR("Missing target version ! Use -h for help.");
                    ret = false;
                    break;
                }

                ++i;
                args.targetVersion = argv[i];
            }
            else if (strcmp(argv[i], "-o") == 0)
            {
                // 输出路径
                if (argc - 1 == i)
                {
                    // 参数不够
                    SCC_LOG_ERROR("Missing output directory ! Use -h for help.");
                    ret = false;
                    break;
                }

                ++i;
                mOutputDir = argv[i];
            }
            else if (strcmp(argv[i], "-u") == 0)
            {
                // 指定 Shader 的 UUID
                if (argc - 1 == i)
                {
                    // 参数不够
                    SCC_LOG_ERROR("Missing UUID ! Use -h for help.");
                    ret = false;
                    break;
                }

                ++i;
                args.uuid.fromString(argv[i]);
            }
            else if (strcmp(argv[i], "-N") == 0)
            {
                // 原生 shader ，不是 shader lab
                args.options |= Args::OPT_NATIVE_SHADER;
            }
            else if (strcmp(argv[i], "-D") == 0)
            {
                // 宏定义
                if (argc - 1 == i)
                {
                    // 参数不够
                    SCC_LOG_ERROR("Missing macro definition ! Use -h for help.");
                    ret = false;
                    break;
                }

                ++i;
                MacroDefine define;
                String arg = argv[i];
                String::size_type eqPos = arg.find('=');
                if (eqPos != String::npos)
                {
                    define.name = arg.substr(0, eqPos);
                    define.value = arg.substr(eqPos + 1);
                }
                else
                {
                    define.name = arg;
                    define.value = "1";
                }
                args.defines.push_back(define);
            }
            else if (mInputFile.empty())
            {
                // 输入文件列表
                mInputFile = argv[i];
            }

            ++i;
        }

        return ret;
    }
}
