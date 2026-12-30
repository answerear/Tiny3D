#-------------------------------------------------------------------------------
# This file is part of the CMake build system for Tiny3D
#
# The contents of this file are placed in the public domain. 
# Feel free to make use of it in any way you like.
#-------------------------------------------------------------------------------



set(TINY3D_PLATFORM_INC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Platform/Include")
set(TINY3D_SYSTEM_INC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../System/Include")
set(TINY3D_LOG_INC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Log/Include")
set(TINY3D_UTILS_INC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Utils/Include")
set(TINY3D_FRAMEWORK_INC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Framework/Include")
set(TINY3D_MATH_INC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Math/Include")
set(TINY3D_CORE_INC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Core/Include")
set(TINY3D_DEP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../dependencies")

# 共享 cfg 里的插件属于运行时依赖，不把它们的头文件或链接项传给业务目标。
# Windows DLL 已在启动目录；Android 由 AGP 从 CMake shared targets 收集各 ABI 的 so。
if (TINY3D_OS_WINDOWS OR TINY3D_OS_ANDROID)
    set(_runtime_plugins FileSystemArchive BundleFSArchive FreeImageCodec)
    if (TINY3D_OS_WINDOWS)
        list(APPEND _runtime_plugins D3D11Renderer GL4Renderer VKRenderer)
    else ()
        list(APPEND _runtime_plugins AndroidAssetArchive GLES3Renderer NullRenderer)
    endif ()
    if (TINY3D_BUILD_RMLUI)
        list(APPEND _runtime_plugins T3DRmlUi)
    endif ()

    if (TINY3D_OS_ANDROID AND NOT TINY3D_GRADLE_DEPLOY)
        # 独立 NDK 构建也提供同一份 assets 树。Gradle 构建由合并前的单个任务生成，
        # 避免多个 ABI 并发写一个目录，或仅修改资源时因未重链而漏掉更新。
        add_custom_target(Tiny3DSampleRuntime
            COMMAND "${CMAKE_COMMAND}" -DPLATFORM=Android
                "-DTINY3D_BUILD_RMLUI=${TINY3D_BUILD_RMLUI}"
                "-DSTAGE_DIR=${CMAKE_BINARY_DIR}/SampleRuntime/assets"
                -P "${CMAKE_SOURCE_DIR}/CMake/Utils/DeploySampleAssets.cmake"
            VERBATIM)
    else ()
        add_custom_target(Tiny3DSampleRuntime)
    endif ()
    set_property(TARGET Tiny3DSampleRuntime PROPERTY FOLDER "CMakeTargets")
    foreach (_plugin IN LISTS _runtime_plugins)
        if (TARGET ${_plugin})
            add_dependencies(Tiny3DSampleRuntime ${_plugin})
        endif ()
    endforeach ()
endif ()

function(tiny3d_deploy_sample target)
    if (TARGET Tiny3DSampleRuntime)
        add_dependencies(${target} Tiny3DSampleRuntime)
    elseif (TINY3D_BUILD_RMLUI AND target MATCHES "^(DynamicBatchApp|ClearColorMRTApp|RmlUiApp)$")
        add_dependencies(${target} T3DRmlUi)
    endif ()
endfunction()

# 按平台过滤 Common 目录下由 scc 生成的公共 Shader 头文件，仅保留当前平台需要的文件。
function(tiny3d_filter_common_sample_shaders source_list_var common_dir)
    string(REGEX REPLACE "/+$" "" _common_dir "${common_dir}")
    set(_files "${${source_list_var}}")
    if (TINY3D_OS_WINDOWS)
        list(REMOVE_ITEM _files
            "${_common_dir}/SampleShaders_gles3.h"
            "${_common_dir}/SampleShaders_msl_osx.h"
            "${_common_dir}/SampleShaders_msl_ios.h")
    elseif (TINY3D_OS_ANDROID)
        list(REMOVE_ITEM _files
            "${_common_dir}/SampleShaders_hlsl.h"
            "${_common_dir}/SampleShaders_gl4.h"
            "${_common_dir}/SampleShaders_msl_osx.h"
            "${_common_dir}/SampleShaders_msl_ios.h")
    elseif (TINY3D_OS_LINUX)
        list(REMOVE_ITEM _files
            "${_common_dir}/SampleShaders_hlsl.h"
            "${_common_dir}/SampleShaders_gles3.h"
            "${_common_dir}/SampleShaders_msl_osx.h"
            "${_common_dir}/SampleShaders_msl_ios.h")
    elseif (TINY3D_OS_MACOSX)
        list(REMOVE_ITEM _files
            "${_common_dir}/SampleShaders_hlsl.h"
            "${_common_dir}/SampleShaders_gl4.h"
            "${_common_dir}/SampleShaders_gles3.h"
            "${_common_dir}/SampleShaders_vk.h"
            "${_common_dir}/SampleShaders_msl_ios.h")
    elseif (TINY3D_OS_IOS)
        list(REMOVE_ITEM _files
            "${_common_dir}/SampleShaders_hlsl.h"
            "${_common_dir}/SampleShaders_gl4.h"
            "${_common_dir}/SampleShaders_gles3.h"
            "${_common_dir}/SampleShaders_vk.h"
            "${_common_dir}/SampleShaders_msl_osx.h")
    endif ()
    set(${source_list_var} "${_files}" PARENT_SCOPE)
endfunction()

add_subdirectory(HelloApp)
add_subdirectory(CameraApp)
add_subdirectory(GeometryApp)
add_subdirectory(SceneApp)
add_subdirectory(DirectionalLightApp)
add_subdirectory(PointLightApp)
add_subdirectory(SpotLightApp)
add_subdirectory(LightApp)
add_subdirectory(ShadowApp)
add_subdirectory(DynamicBatchApp)
add_subdirectory(BehaviourApp)
add_subdirectory(PostProcessingApp)
add_subdirectory(InputApp)
add_subdirectory(TextureApp)
add_subdirectory(SkeletalAnimationApp)
add_subdirectory(ResourceApp)
add_subdirectory(SkyboxApp)
add_subdirectory(ComputeApp)
add_subdirectory(ResizeWindowApp)
add_subdirectory(ReadbackApp)
add_subdirectory(GPUQueryApp)

if (TINY3D_BUILD_RMLUI)
    add_subdirectory(RmlUiApp)
endif (TINY3D_BUILD_RMLUI)

if (TINY3D_OS_DESKTOP)
    add_subdirectory(TransformationApp)
    add_subdirectory(IntersectionApp)
    add_subdirectory(PrefabApp)
    add_subdirectory(HDRApp)
    add_subdirectory(PointLightShadowApp)
    add_subdirectory(SoftParticleApp)
    add_subdirectory(SRGBApp)
    add_subdirectory(OcclusionCullingApp)
    add_subdirectory(OITApp)
    add_subdirectory(ClearColorMRTApp)
    add_subdirectory(TextureUpdateApp)
    add_subdirectory(ReflectionProbeApp)
    add_subdirectory(HiZOcclusionApp)
    add_subdirectory(ReversedZApp)
endif (TINY3D_OS_DESKTOP)
