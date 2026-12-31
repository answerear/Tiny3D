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

#include "ComputeShaderSources.h"

#include <cstring>

#if defined(T3D_OS_WINDOWS)
#include "Generated/ComputeShaders_hlsl.h"
#include "Generated/ComputeShaders_gl4.h"
#include "ComputeLegacyTestShaders.h"
#elif defined(T3D_OS_LINUX)
#include "Generated/ComputeShaders_gl4.h"
#include "ComputeLegacyTestShaders.h"
#elif defined(T3D_OS_ANDROID)
#include "Generated/ComputeShaders_gles3.h"
#elif defined(T3D_OS_OSX)
#include "Generated/ComputeShaders_msl_osx.h"
#endif


using namespace Tiny3D;


namespace
{
#if defined(T3D_OS_OSX)
    SampleShaderBlob lookupMacOSSource(const char *shaderId);
#endif

    ComputeShaderSource makeSet(const char *shaderId, SHADER_STAGE stage,
        SampleShaderBlob hlsl, SampleShaderBlob glsl, SampleShaderBlob essl = SampleShaderBlob {})
    {
        ComputeShaderSource set {};
        set.sampleName = "ComputeApp";
        set.shaderId   = shaderId;
        set.stage      = stage;
        set.hlsl       = hlsl;
        set.glsl       = glsl;
        set.essl       = essl;
#if defined(T3D_OS_OSX)
        set.mslMacOS = lookupMacOSSource(shaderId);
#endif
        return set;
    }

#if defined(T3D_OS_OSX)
    SampleShaderBlob lookupMacOSSource(const char *shaderId)
    {
        if (shaderId == nullptr)
        {
            return SampleShaderBlob {};
        }
        if (std::strcmp(shaderId, "compute_linear_write") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_LINEAR_WRITE_MSL_OSX);
        if (std::strcmp(shaderId, "compute_saxpy") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_SAXPY_MSL_OSX);
        if (std::strcmp(shaderId, "compute_raw_typed") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_RAW_TYPED_MSL_OSX);
        if (std::strcmp(shaderId, "compute_reduce_pass0") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_REDUCE_PASS0_MSL_OSX);
        if (std::strcmp(shaderId, "compute_reduce_pass1") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_REDUCE_PASS1_MSL_OSX);
        if (std::strcmp(shaderId, "compute_texture_write") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_TEXTURE_WRITE_MSL_OSX);
        if (std::strcmp(shaderId, "compute_reflect_probe") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_REFLECT_PROBE_MSL_OSX);
        if (std::strcmp(shaderId, "compute_make_args") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_MAKE_ARGS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_filter_count") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_FILTER_COUNT_MSL_OSX);
        if (std::strcmp(shaderId, "compute_vertex_buffer_read") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_VERTEX_BUFFER_READ_MSL_OSX);
        if (std::strcmp(shaderId, "compute_structured_read") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_STRUCTURED_READ_MSL_OSX);
        if (std::strcmp(shaderId, "compute_particle_update") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_PARTICLE_UPDATE_MSL_OSX);
        if (std::strcmp(shaderId, "compute_particle_cull") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_PARTICLE_CULL_MSL_OSX);
        if (std::strcmp(shaderId, "compute_particle_draw_vs") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_PARTICLE_DRAW_VS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_particle_draw_cpu_vs") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_PARTICLE_DRAW_CPU_VS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_particle_draw_ps") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_PARTICLE_DRAW_PS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_fullscreen_vs") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_FULLSCREEN_VS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_solid_color_ps[green]") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_SOLID_GREEN_PS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_solid_color_ps[white]") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_SOLID_WHITE_PS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_solid_color_ps[red]") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_SOLID_RED_PS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_solid_color_ps[blue]") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_SOLID_BLUE_PS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_sample_outside_ps") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_SAMPLE_OUTSIDE_PS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_sample_center_ps") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_SAMPLE_CENTER_PS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_sample_texture_vs") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_SAMPLE_TEXTURE_VS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_combine_stage_textures_ps") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_COMBINE_STAGE_TEXTURES_PS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_msaa_texture_info_ps") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_MSAA_TEXTURE_INFO_PS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_msaa_array_texture_info_ps") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_MSAA_ARRAY_TEXTURE_INFO_PS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_cb_slots_cs") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_CB_SLOTS_CS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_cb_slot_color_ps") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_CB_SLOT_COLOR_PS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_two_samplers_ps") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_TWO_SAMPLERS_PS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_inline_sampler_ps") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_INLINE_SAMPLER_PS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_register_order_ps") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_REGISTER_ORDER_PS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_texture_array_ps") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_TEXTURE_ARRAY_PS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_buffer_kinds") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_BUFFER_KINDS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_buffer_counters") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_BUFFER_COUNTERS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_semantic_pos_color_vs") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_SEMANTIC_POS_COLOR_VS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_semantic_pos_only_vs") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_SEMANTIC_POS_ONLY_VS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_vertex_color_ps") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_VERTEX_COLOR_PS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_mrt_cb_colors_ps") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_MRT_CB_COLORS_PS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_combine_high_slot_srv_ps") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_COMBINE_HIGH_SLOT_SRV_PS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_ps_uav_write_ps") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_PS_UAV_WRITE_PS_MSL_OSX);
        if (std::strcmp(shaderId, "compute_cs_uav_write_tex") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_CS_UAV_WRITE_TEX_MSL_OSX);
        if (std::strcmp(shaderId, "compute_vertex_color_two_cb_ps") == 0) return makeTextShaderBlob(ComputeGenerated::COMPUTE_VERTEX_COLOR_TWO_CB_PS_MSL_OSX);
        return SampleShaderBlob {};
    }
#endif

#if defined(T3D_OS_WINDOWS)
    #define T3D_COMPUTE_HLSL_BLOB(sym)  makeTextShaderBlob(ComputeGenerated::sym)
    #define T3D_COMPUTE_GL_BLOB(sym)    makeTextShaderBlob(ComputeGenerated::sym##_GL)
    #define T3D_COMPUTE_GLES_BLOB(sym)  SampleShaderBlob {}
    #define T3D_COMPUTE_LEGACY_GL_BLOB(sym) makeTextShaderBlob(ComputeLegacyTestFixtures::sym)
#elif defined(T3D_OS_LINUX)
    #define T3D_COMPUTE_HLSL_BLOB(sym)  SampleShaderBlob {}
    #define T3D_COMPUTE_GL_BLOB(sym)    makeTextShaderBlob(ComputeGenerated::sym##_GL)
    #define T3D_COMPUTE_GLES_BLOB(sym)  SampleShaderBlob {}
    #define T3D_COMPUTE_LEGACY_GL_BLOB(sym) makeTextShaderBlob(ComputeLegacyTestFixtures::sym)
#elif defined(T3D_OS_ANDROID)
    #define T3D_COMPUTE_HLSL_BLOB(sym)  SampleShaderBlob {}
    #define T3D_COMPUTE_GL_BLOB(sym)    SampleShaderBlob {}
    #define T3D_COMPUTE_GLES_BLOB(sym)  makeTextShaderBlob(ComputeGenerated::sym##_GLES)
    #define T3D_COMPUTE_LEGACY_GL_BLOB(sym) SampleShaderBlob {}
#else
    #define T3D_COMPUTE_HLSL_BLOB(sym)  SampleShaderBlob {}
    #define T3D_COMPUTE_GL_BLOB(sym)    SampleShaderBlob {}
    #define T3D_COMPUTE_GLES_BLOB(sym)  SampleShaderBlob {}
    #define T3D_COMPUTE_LEGACY_GL_BLOB(sym) SampleShaderBlob {}
#endif
}


//------------------------------------------------------------------------------
// Batch 1: Core Compute Kernels (K1 - K8, K15, K21, K22, K34)
//------------------------------------------------------------------------------

ComputeShaderSource linearWriteSource()
{
    return makeSet("compute_linear_write", SHADER_STAGE::kCompute,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_LINEAR_WRITE),
        T3D_COMPUTE_GL_BLOB(COMPUTE_LINEAR_WRITE),
        T3D_COMPUTE_GLES_BLOB(COMPUTE_LINEAR_WRITE));
}

ComputeShaderSource saxpySource()
{
    return makeSet("compute_saxpy", SHADER_STAGE::kCompute,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_SAXPY),
        T3D_COMPUTE_GL_BLOB(COMPUTE_SAXPY),
        T3D_COMPUTE_GLES_BLOB(COMPUTE_SAXPY));
}

ComputeShaderSource rawTypedSource()
{
    return makeSet("compute_raw_typed", SHADER_STAGE::kCompute,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_RAW_TYPED),
        T3D_COMPUTE_GL_BLOB(COMPUTE_RAW_TYPED));
}

ComputeShaderSource reducePass0Source()
{
    return makeSet("compute_reduce_pass0", SHADER_STAGE::kCompute,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_REDUCE_PASS0),
        T3D_COMPUTE_GL_BLOB(COMPUTE_REDUCE_PASS0),
        T3D_COMPUTE_GLES_BLOB(COMPUTE_REDUCE_PASS0));
}

ComputeShaderSource reducePass1Source()
{
    return makeSet("compute_reduce_pass1", SHADER_STAGE::kCompute,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_REDUCE_PASS1),
        T3D_COMPUTE_GL_BLOB(COMPUTE_REDUCE_PASS1),
        T3D_COMPUTE_GLES_BLOB(COMPUTE_REDUCE_PASS1));
}

ComputeShaderSource textureWriteSource()
{
    return makeSet("compute_texture_write", SHADER_STAGE::kCompute,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_TEXTURE_WRITE),
        T3D_COMPUTE_GL_BLOB(COMPUTE_TEXTURE_WRITE),
        T3D_COMPUTE_GLES_BLOB(COMPUTE_TEXTURE_WRITE));
}

ComputeShaderSource reflectProbeSource()
{
    return makeSet("compute_reflect_probe", SHADER_STAGE::kCompute,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_REFLECT_PROBE),
        T3D_COMPUTE_GL_BLOB(COMPUTE_REFLECT_PROBE));
}

ComputeShaderSource makeArgsSource()
{
    return makeSet("compute_make_args", SHADER_STAGE::kCompute,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_MAKE_ARGS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_MAKE_ARGS));
}

ComputeShaderSource filterCountSource()
{
    return makeSet("compute_filter_count", SHADER_STAGE::kCompute,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_FILTER_COUNT),
        T3D_COMPUTE_GL_BLOB(COMPUTE_FILTER_COUNT));
}


//------------------------------------------------------------------------------
// Batch 2: Buffer SRV & Particle System (K9, K16, ParticleSystem)
//------------------------------------------------------------------------------

ComputeShaderSource vertexBufferReadSource()
{
    return makeSet("compute_vertex_buffer_read", SHADER_STAGE::kCompute,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_VERTEX_BUFFER_READ),
        T3D_COMPUTE_GL_BLOB(COMPUTE_VERTEX_BUFFER_READ),
        T3D_COMPUTE_GLES_BLOB(COMPUTE_VERTEX_BUFFER_READ));
}

ComputeShaderSource structuredReadSource()
{
    return makeSet("compute_structured_read", SHADER_STAGE::kCompute,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_STRUCTURED_READ),
        T3D_COMPUTE_GL_BLOB(COMPUTE_STRUCTURED_READ),
        T3D_COMPUTE_GLES_BLOB(COMPUTE_STRUCTURED_READ));
}

ComputeShaderSource particleUpdateSource()
{
    return makeSet("compute_particle_update", SHADER_STAGE::kCompute,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_PARTICLE_UPDATE),
        T3D_COMPUTE_GL_BLOB(COMPUTE_PARTICLE_UPDATE),
        T3D_COMPUTE_GLES_BLOB(COMPUTE_PARTICLE_UPDATE));
}

ComputeShaderSource particleCullSource()
{
    return makeSet("compute_particle_cull", SHADER_STAGE::kCompute,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_PARTICLE_CULL),
        T3D_COMPUTE_GL_BLOB(COMPUTE_PARTICLE_CULL),
        T3D_COMPUTE_GLES_BLOB(COMPUTE_PARTICLE_CULL));
}

ComputeShaderSource particleDrawVSSource()
{
    return makeSet("compute_particle_draw_vs", SHADER_STAGE::kVertex,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_PARTICLE_DRAW_VS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_PARTICLE_DRAW_VS),
        T3D_COMPUTE_GLES_BLOB(COMPUTE_PARTICLE_DRAW_VS));
}

ComputeShaderSource particleDrawCpuVSSource()
{
    return makeSet("compute_particle_draw_cpu_vs", SHADER_STAGE::kVertex,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_PARTICLE_DRAW_CPU_VS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_PARTICLE_DRAW_CPU_VS),
        T3D_COMPUTE_GLES_BLOB(COMPUTE_PARTICLE_DRAW_CPU_VS));
}

ComputeShaderSource particleDrawPSSource()
{
    return makeSet("compute_particle_draw_ps", SHADER_STAGE::kPixel,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_PARTICLE_DRAW_PS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_PARTICLE_DRAW_PS),
        T3D_COMPUTE_GLES_BLOB(COMPUTE_PARTICLE_DRAW_PS));
}


//------------------------------------------------------------------------------
// Batch 3: Graphics / Geometry / RHI Contract Test Shaders (K11 - K43)
//------------------------------------------------------------------------------

ComputeShaderSource fullscreenVSSource()
{
    return makeSet("compute_fullscreen_vs", SHADER_STAGE::kVertex,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_FULLSCREEN_VS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_FULLSCREEN_VS),
        T3D_COMPUTE_GLES_BLOB(COMPUTE_FULLSCREEN_VS));
}

ComputeShaderSource solidGreenPSSource()
{
    return makeSet("compute_solid_color_ps[green]", SHADER_STAGE::kPixel,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_SOLID_GREEN_PS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_SOLID_GREEN_PS),
        T3D_COMPUTE_GLES_BLOB(COMPUTE_SOLID_GREEN_PS));
}

ComputeShaderSource solidWhitePSSource()
{
    return makeSet("compute_solid_color_ps[white]", SHADER_STAGE::kPixel,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_SOLID_WHITE_PS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_SOLID_WHITE_PS),
        T3D_COMPUTE_GLES_BLOB(COMPUTE_SOLID_WHITE_PS));
}

ComputeShaderSource solidRedPSSource()
{
    return makeSet("compute_solid_color_ps[red]", SHADER_STAGE::kPixel,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_SOLID_RED_PS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_SOLID_RED_PS),
        T3D_COMPUTE_GLES_BLOB(COMPUTE_SOLID_RED_PS));
}

ComputeShaderSource solidBluePSSource()
{
    return makeSet("compute_solid_color_ps[blue]", SHADER_STAGE::kPixel,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_SOLID_BLUE_PS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_SOLID_BLUE_PS),
        T3D_COMPUTE_GLES_BLOB(COMPUTE_SOLID_BLUE_PS));
}

ComputeShaderSource sampleOutsidePSSource()
{
    return makeSet("compute_sample_outside_ps", SHADER_STAGE::kPixel,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_SAMPLE_OUTSIDE_PS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_SAMPLE_OUTSIDE_PS),
        T3D_COMPUTE_GLES_BLOB(COMPUTE_SAMPLE_OUTSIDE_PS));
}

ComputeShaderSource sampleCenterPSSource()
{
    return makeSet("compute_sample_center_ps", SHADER_STAGE::kPixel,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_SAMPLE_CENTER_PS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_SAMPLE_CENTER_PS),
        T3D_COMPUTE_GLES_BLOB(COMPUTE_SAMPLE_CENTER_PS));
}

ComputeShaderSource sampleTextureVSSource()
{
    return makeSet("compute_sample_texture_vs", SHADER_STAGE::kVertex,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_SAMPLE_TEXTURE_VS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_SAMPLE_TEXTURE_VS),
        T3D_COMPUTE_GLES_BLOB(COMPUTE_SAMPLE_TEXTURE_VS));
}

ComputeShaderSource combineStageTexturesPSSource()
{
    return makeSet("compute_combine_stage_textures_ps", SHADER_STAGE::kPixel,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_COMBINE_STAGE_TEXTURES_PS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_COMBINE_STAGE_TEXTURES_PS),
        T3D_COMPUTE_GLES_BLOB(COMPUTE_COMBINE_STAGE_TEXTURES_PS));
}

ComputeShaderSource msaaTextureInfoPSSource()
{
    return makeSet("compute_msaa_texture_info_ps", SHADER_STAGE::kPixel,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_MSAA_TEXTURE_INFO_PS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_MSAA_TEXTURE_INFO_PS));
}

ComputeShaderSource msaaArrayTextureInfoPSSource()
{
    return makeSet("compute_msaa_array_texture_info_ps", SHADER_STAGE::kPixel,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_MSAA_ARRAY_TEXTURE_INFO_PS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_MSAA_ARRAY_TEXTURE_INFO_PS));
}

ComputeShaderSource cbSlotsCSSource()
{
    return makeSet("compute_cb_slots_cs", SHADER_STAGE::kCompute,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_CB_SLOTS_CS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_CB_SLOTS_CS));
}

ComputeShaderSource cbSlotColorPSSource()
{
    return makeSet("compute_cb_slot_color_ps", SHADER_STAGE::kPixel,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_CB_SLOT_COLOR_PS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_CB_SLOT_COLOR_PS));
}

ComputeShaderSource twoSamplersPSSource()
{
    // K25：D3D11 走 scc 生成的 HLSL；GL 侧显式使用登记测试特例覆盖旧版 SPIRV_Cross_Combined 命名路径
    return makeSet("compute_two_samplers_ps", SHADER_STAGE::kPixel,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_TWO_SAMPLERS_PS),
        T3D_COMPUTE_LEGACY_GL_BLOB(K25_TWO_SAMPLERS_LEGACY_COMBINED_PS_GL));
}

ComputeShaderSource inlineSamplerPSSource()
{
    return makeSet("compute_inline_sampler_ps", SHADER_STAGE::kPixel,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_INLINE_SAMPLER_PS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_INLINE_SAMPLER_PS));
}

ComputeShaderSource registerOrderPSSource()
{
    return makeSet("compute_register_order_ps", SHADER_STAGE::kPixel,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_REGISTER_ORDER_PS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_REGISTER_ORDER_PS));
}

ComputeShaderSource textureArrayPSSource()
{
    return makeSet("compute_texture_array_ps", SHADER_STAGE::kPixel,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_TEXTURE_ARRAY_PS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_TEXTURE_ARRAY_PS));
}

ComputeShaderSource bufferKindsSource()
{
    return makeSet("compute_buffer_kinds", SHADER_STAGE::kCompute,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_BUFFER_KINDS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_BUFFER_KINDS));
}

ComputeShaderSource bufferCountersSource()
{
    return makeSet("compute_buffer_counters", SHADER_STAGE::kCompute,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_BUFFER_COUNTERS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_BUFFER_COUNTERS));
}

ComputeShaderSource semanticPositionColorVSSource()
{
    return makeSet("compute_semantic_pos_color_vs", SHADER_STAGE::kVertex,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_SEMANTIC_POS_COLOR_VS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_SEMANTIC_POS_COLOR_VS));
}

ComputeShaderSource semanticPositionOnlyVSSource()
{
    return makeSet("compute_semantic_pos_only_vs", SHADER_STAGE::kVertex,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_SEMANTIC_POS_ONLY_VS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_SEMANTIC_POS_ONLY_VS));
}

ComputeShaderSource vertexColorPSSource()
{
    return makeSet("compute_vertex_color_ps", SHADER_STAGE::kPixel,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_VERTEX_COLOR_PS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_VERTEX_COLOR_PS));
}

ComputeShaderSource mrtCBColorsPSSource()
{
    return makeSet("compute_mrt_cb_colors_ps", SHADER_STAGE::kPixel,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_MRT_CB_COLORS_PS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_MRT_CB_COLORS_PS));
}

ComputeShaderSource pointExpandFullscreenGSSource()
{
    return makeSet("compute_point_expand_fullscreen_gs", SHADER_STAGE::kGeometry,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_POINT_EXPAND_FULLSCREEN_GS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_POINT_EXPAND_FULLSCREEN_GS));
}

ComputeShaderSource combineHighSlotSRVAndVSColorPSSource()
{
    return makeSet("compute_combine_high_slot_srv_ps", SHADER_STAGE::kPixel,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_COMBINE_HIGH_SLOT_SRV_PS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_COMBINE_HIGH_SLOT_SRV_PS));
}

ComputeShaderSource psUavWritePSSource()
{
    return makeSet("compute_ps_uav_write_ps", SHADER_STAGE::kPixel,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_PS_UAV_WRITE_PS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_PS_UAV_WRITE_PS));
}

ComputeShaderSource csUavWriteTexSource()
{
    return makeSet("compute_cs_uav_write_tex", SHADER_STAGE::kCompute,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_CS_UAV_WRITE_TEX),
        T3D_COMPUTE_GL_BLOB(COMPUTE_CS_UAV_WRITE_TEX));
}

ComputeShaderSource vertexColorWithTwoCBColorsPSSource()
{
    return makeSet("compute_vertex_color_two_cb_ps", SHADER_STAGE::kPixel,
        T3D_COMPUTE_HLSL_BLOB(COMPUTE_VERTEX_COLOR_TWO_CB_PS),
        T3D_COMPUTE_GL_BLOB(COMPUTE_VERTEX_COLOR_TWO_CB_PS));
}
