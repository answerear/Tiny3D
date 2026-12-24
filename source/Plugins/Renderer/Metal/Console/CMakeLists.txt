#-------------------------------------------------------------------------------
# This file is part of the CMake build system for Tiny3D
#
# The contents of this file are placed in the public domain.
# Feel free to make use of it in any way you like.
#-------------------------------------------------------------------------------

set_project_name(MetalRendererConsole)

if (TINY3D_BUILD_SHARED_LIBS)
    add_definitions(-DMETALRENDERER_CONSOLE_EXPORT)
    if (MSVC)
        add_definitions(-D_USRDLL)
    endif (MSVC)
endif (TINY3D_BUILD_SHARED_LIBS)

add_definitions(-DT3D_EDITOR)

set(TINY3D_METAL_ROOT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(TINY3D_METAL_BASE_DIR ${TINY3D_METAL_ROOT_DIR}/Base)
set(TINY3D_METAL_CONSOLE_DIR ${CMAKE_CURRENT_SOURCE_DIR})

# Setup project include files path（无 Cocoa / Metal.framework 依赖）
include_directories(
    "${TINY3D_CORE_SOURCE_DIR}/Include"
    "${TINY3D_MATH_SOURCE_DIR}/Include"
    "${TINY3D_FRAMEWORK_SOURCE_DIR}/Include"
    "${TINY3D_PLATFORM_SOURCE_DIR}/Include"
    "${TINY3D_SYSTEM_SOURCE_DIR}/Include"
    "${TINY3D_LOG_SOURCE_DIR}/Include"
    "${TINY3D_UTILS_SOURCE_DIR}/Include"
    "${TINY3D_METAL_BASE_DIR}/Include"
    "${TINY3D_METAL_CONSOLE_DIR}/Include"
    "${SDL2_INCLUDE_DIR}"
    "${RTTR_INCLUDE_DIR}"
    "${T3D_COMMON_INCLUDE_DIR}"
    )

# Base 纯 C++ 头文件与源文件
set_project_files(BaseInclude ${TINY3D_METAL_BASE_DIR}/Include/ .h)
set_project_files(BaseSource ${TINY3D_METAL_BASE_DIR}/Source/ .cpp)

# Console 纯 C++ 头文件与源文件
set_project_files(Include ${TINY3D_METAL_CONSOLE_DIR}/Include/ .h)
set_project_files(Source ${TINY3D_METAL_CONSOLE_DIR}/Source/ .cpp)

if (TINY3D_BUILD_SHARED_LIBS)
    add_library(${LIB_NAME} SHARED ${SOURCE_FILES})
else (TINY3D_BUILD_SHARED_LIBS)
    add_library(${LIB_NAME} STATIC ${SOURCE_FILES})
endif (TINY3D_BUILD_SHARED_LIBS)

# 仅链接核心与编辑器库，严禁链接 Metal.framework 或 Cocoa
target_link_libraries(
    ${LIB_NAME}
    T3DMath
    T3DLog
    T3DUtils
    T3DPlatform
    T3DSystem
    T3DCoreEditor
    rttr_core
    )

add_dependencies(
    ${LIB_NAME}
    T3DCoreEditor
    T3DMath
    T3DLog
    T3DPlatform
    )

if (APPLE)
    target_link_options(${LIB_NAME} PRIVATE "-Wl,-dead_strip_dylibs")
    set_target_properties(${LIB_NAME} PROPERTIES
        BUILD_WITH_INSTALL_RPATH 1
        MACOSX_RPATH 1
        INSTALL_NAME_DIR "@rpath"
        BUILD_RPATH "@loader_path"
        INSTALL_RPATH "@loader_path"
        )
endif (APPLE)

# Setup project folder
set_property(TARGET ${LIB_NAME} PROPERTY FOLDER "Plugins/Renderer")

install(TARGETS ${LIB_NAME}
    RUNTIME DESTINATION bin/Debug CONFIGURATIONS Debug
    LIBRARY DESTINATION bin/Debug CONFIGURATIONS Debug
    )
