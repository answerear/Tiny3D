#-------------------------------------------------------------------------------
# This file is part of the CMake build system for Tiny3D
#
# The contents of this file are placed in the public domain.
# Feel free to make use of it in any way you like.
#-------------------------------------------------------------------------------

set_project_name(MetalRHIProbe)

set(TINY3D_METALRENDERER_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(TINY3D_SAMPLES_COMMON_DIR "${CMAKE_SOURCE_DIR}/Samples/Common")

include_directories(
    "${TINY3D_PLATFORM_SOURCE_DIR}/Include"
    "${TINY3D_SYSTEM_SOURCE_DIR}/Include"
    "${TINY3D_MATH_SOURCE_DIR}/Include"
    "${TINY3D_FRAMEWORK_SOURCE_DIR}/Include"
    "${TINY3D_LOG_SOURCE_DIR}/Include"
    "${TINY3D_UTILS_SOURCE_DIR}/Include"
    "${TINY3D_CORE_SOURCE_DIR}/Include"
    "${TINY3D_METALRENDERER_SOURCE_DIR}/Include"
    "${TINY3D_METALRENDERER_SOURCE_DIR}/Base/Include"
    "${TINY3D_SAMPLES_COMMON_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${SDL2_INCLUDE_DIR}"
    "${RTTR_INCLUDE_DIR}"
    "${T3D_COMMON_INCLUDE_DIR}"
    )

set(PROBE_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/MetalRHIProbeApp.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/MetalRHIProbeApp.mm"
    "${CMAKE_CURRENT_SOURCE_DIR}/CaseFirstFrame.mm"
    "${CMAKE_CURRENT_SOURCE_DIR}/CaseClearSwitch.mm"
    "${CMAKE_CURRENT_SOURCE_DIR}/CaseDynamicWrite.mm"
    "${CMAKE_CURRENT_SOURCE_DIR}/CaseReflection.mm"
    "${CMAKE_CURRENT_SOURCE_DIR}/CaseDepthMsaa.mm"
    "${CMAKE_CURRENT_SOURCE_DIR}/CaseBlitCopy.mm"
    "${CMAKE_CURRENT_SOURCE_DIR}/CaseTextureUpload.mm"
    "${CMAKE_CURRENT_SOURCE_DIR}/CaseSubresources.mm"
    "${CMAKE_CURRENT_SOURCE_DIR}/CaseReadOnlyDepth.mm"
    "${CMAKE_CURRENT_SOURCE_DIR}/CaseResize.mm"
    "${CMAKE_CURRENT_SOURCE_DIR}/CaseReadback.mm"
    "${CMAKE_CURRENT_SOURCE_DIR}/CaseQueries.mm"
    "${CMAKE_CURRENT_SOURCE_DIR}/CaseComputeUAV.mm"
    "${TINY3D_SAMPLES_COMMON_DIR}/SampleApp.h"
    "${TINY3D_SAMPLES_COMMON_DIR}/SampleApp.cpp"
    "${TINY3D_SAMPLES_COMMON_DIR}/main.cpp"
    )

add_executable(
    ${BIN_NAME} MACOSX_BUNDLE
    ${PROBE_SOURCES}
    )

find_library(COCOA_LIBRARY Cocoa)

target_link_libraries(
    ${BIN_NAME}
    T3DPlatform
    T3DSystem
    T3DLog
    T3DUtils
    T3DMath
    T3DFramework
    T3DCore
    MetalRenderer
    rttr_core
    ${METAL_LIBRARIES}
    ${COCOA_LIBRARY}
    )

target_compile_options(${BIN_NAME} PRIVATE $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)

set_target_properties(${BIN_NAME}
    PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME ${BIN_NAME}
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.tiny3d.metalrhiprobe"
    MACOSX_BUNDLE_LONG_VERSION_STRING "0.1.0.0"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "0.1.0"
    XCODE_ATTRIBUTE_CLANG_ENABLE_OBJC_ARC "YES"
    XCODE_ATTRIBUTE_LD_RUNPATH_SEARCH_PATHS "@executable_path"
    BUILD_WITH_INSTALL_RPATH 1
    MACOSX_RPATH 1
    BUILD_RPATH "@executable_path"
    INSTALL_RPATH "@executable_path"
    XCODE_ATTRIBUTE_OTHER_CODE_SIGN_FLAGS "--deep"
    )

# 在本目录直接挂载 POST_BUILD 打包（$<TARGET_FILE:...> 为生成期求值），
# 仅将跨目录的 add_dependencies 延迟到顶层 CMakeLists 末尾执行
set(_probe_macos_dir "$<TARGET_FILE_DIR:${BIN_NAME}>")
set(_probe_cfg "${CMAKE_SOURCE_DIR}/../assets/config/OSX/Tiny3D.cfg")
set(_probe_sdl "${CMAKE_SOURCE_DIR}/../dependencies/sdl2/prebuilt/osx/libSDL2-2.0.0.dylib")
set(_probe_freeimage "${CMAKE_SOURCE_DIR}/../dependencies/freeimage/prebuilt/OSX/libfreeimage-3.18.0.dylib")

add_custom_command(TARGET ${BIN_NAME}
    POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${_probe_cfg}"
        "${_probe_macos_dir}/Tiny3D.cfg"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:T3DPlatform>"
        "$<TARGET_FILE:T3DSystem>"
        "$<TARGET_FILE:T3DLog>"
        "$<TARGET_FILE:T3DUtils>"
        "$<TARGET_FILE:T3DMath>"
        "$<TARGET_FILE:T3DFramework>"
        "$<TARGET_FILE:T3DCore>"
        "$<TARGET_FILE:rttr_core>"
        "$<TARGET_FILE:MetalRenderer>"
        "$<TARGET_FILE:FileSystemArchive>"
        "$<TARGET_FILE:FreeImageCodec>"
        "$<TARGET_FILE:BundleFSArchive>"
        "${_probe_macos_dir}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${_probe_sdl}"
        "${_probe_macos_dir}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${_probe_freeimage}"
        "${_probe_macos_dir}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_probe_macos_dir}/assets"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/../assets/icon"
        "${_probe_macos_dir}/assets/icon"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/../assets/samples"
        "${_probe_macos_dir}/assets/samples"
    COMMENT "Packaging ${BIN_NAME} macOS runtime files"
    )

cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL add_dependencies MetalRHIProbe
    MetalRenderer
    FileSystemArchive
    FreeImageCodec
    BundleFSArchive
    )

set_property(TARGET ${BIN_NAME} PROPERTY FOLDER "Plugins/Renderer/Tests")
