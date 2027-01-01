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

# Xcode 生成器不支持 PROJECT_LABEL，Target 与 Scheme 名称直接取自 CMake 目标名；
# 在 Xcode 下将 Sample 逻辑目标名设为带编号的目录名（如 01-HelloApp），
# 其余平台（Visual Studio / Android / Linux）继续保留原逻辑目标名。
if (CMAKE_GENERATOR STREQUAL "Xcode")
    set(_TINY3D_USE_SAMPLE_DIR_AS_TARGET_NAME TRUE)
endif ()

function(tiny3d_deploy_sample target)
    get_target_property(_sample_source_dir ${target} SOURCE_DIR)
    get_target_property(_sample_binary_dir ${target} BINARY_DIR)
    get_filename_component(_sample_name "${_sample_source_dir}" NAME)
    string(REGEX REPLACE "^[0-9]+-" "" _sample_base_name "${_sample_name}")
    set_property(GLOBAL PROPERTY "TINY3D_SAMPLE_TARGET_${_sample_base_name}" "${target}")

    if (CMAKE_GENERATOR MATCHES "Visual Studio")
        set_property(TARGET ${target} PROPERTY PROJECT_LABEL "${_sample_name}")
    endif ()
    if (NOT TINY3D_OS_ANDROID)
        set_property(TARGET ${target} PROPERTY OUTPUT_NAME "${_sample_name}")
        get_target_property(_is_bundle ${target} MACOSX_BUNDLE)
        if (_is_bundle)
            set_property(TARGET ${target} PROPERTY MACOSX_BUNDLE_BUNDLE_NAME "${_sample_name}")
        endif ()
    endif ()

    # 为每个示例生成独立头文件提供带编号的示例名，供窗口标题栏显示（不污染 COMPILE_DEFINITIONS）。
    configure_file(
        "${CMAKE_SOURCE_DIR}/Samples/Common/SampleName.h.in"
        "${_sample_binary_dir}/SampleName.h"
        @ONLY)
    target_include_directories(${target} PRIVATE "${_sample_binary_dir}")

    if (TARGET Tiny3DSampleRuntime)
        add_dependencies(${target} Tiny3DSampleRuntime)
    elseif (TINY3D_BUILD_RMLUI AND _sample_base_name MATCHES "^(DynamicBatchApp|ClearColorMRTApp|RmlUiApp)$")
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

add_subdirectory(01-HelloApp)
add_subdirectory(04-CameraApp)
add_subdirectory(05-GeometryApp)
add_subdirectory(06-TextureApp)
add_subdirectory(07-SceneApp)
add_subdirectory(08-DirectionalLightApp)
add_subdirectory(09-PointLightApp)
add_subdirectory(10-SpotLightApp)
add_subdirectory(11-LightApp)
add_subdirectory(12-ShadowApp)
add_subdirectory(13-SkeletalAnimationApp)
add_subdirectory(14-ResourceApp)
add_subdirectory(15-BehaviourApp)
add_subdirectory(16-SkyboxApp)
add_subdirectory(18-InputApp)
add_subdirectory(19-PostProcessingApp)
add_subdirectory(20-ComputeApp)
add_subdirectory(22-DynamicBatchApp)
add_subdirectory(34-ResizeWindowApp)
add_subdirectory(35-ReadbackApp)
add_subdirectory(36-GPUQueryApp)
add_subdirectory(37-MSAAResolveApp)

if (TINY3D_BUILD_RMLUI)
    add_subdirectory(21-RmlUiApp)
endif (TINY3D_BUILD_RMLUI)

if (TINY3D_OS_DESKTOP)
    add_subdirectory(02-TransformationApp)
    add_subdirectory(03-IntersectionApp)
    add_subdirectory(17-PrefabApp)
    add_subdirectory(23-HDRApp)
    add_subdirectory(24-SRGBApp)
    add_subdirectory(25-PointLightShadowApp)
    add_subdirectory(26-OcclusionCullingApp)
    add_subdirectory(27-SoftParticleApp)
    add_subdirectory(28-OITApp)
    add_subdirectory(29-TextureUpdateApp)
    add_subdirectory(30-ClearColorMRTApp)
    add_subdirectory(31-ReflectionProbeApp)
    add_subdirectory(32-HiZOcclusionApp)
    add_subdirectory(33-ReversedZApp)
endif (TINY3D_OS_DESKTOP)
