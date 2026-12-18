#-------------------------------------------------------------------------------
# This file is part of the CMake build system for Tiny3D
#
# The contents of this file are placed in the public domain.
# Feel free to make use of it in any way you like.
#-------------------------------------------------------------------------------

set_project_name(ClearColorMRTApp)


if (MSVC)
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} /ENTRY:mainCRTStartup ")
endif (MSVC)

# Setup project include files path
include_directories(
    "${TINY3D_PLATFORM_INC_DIR}"
    "${TINY3D_SYSTEM_INC_DIR}"
    "${TINY3D_MATH_INC_DIR}"
    "${TINY3D_FRAMEWORK_INC_DIR}"
    "${TINY3D_LOG_INC_DIR}"
    "${TINY3D_UTILS_INC_DIR}"
    "${TINY3D_CORE_INC_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/Plugins/RmlUi/Include"
    "${CMAKE_SOURCE_DIR}/External/RmlUi/RmlUi-6.3/Include"
    "${SDL2_INCLUDE_DIR}"
    "${RTTR_INCLUDE_DIR}"
    )

# Setup project header files
set_project_files(include ${CMAKE_CURRENT_SOURCE_DIR}/ .h)
set_project_files(common ${CMAKE_CURRENT_SOURCE_DIR}/../Common/ .h)

# Filter shader header files by platform
set(COMMON_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../Common)
if (TINY3D_OS_WINDOWS)
    list(REMOVE_ITEM SOURCE_FILES "${COMMON_DIR}/SampleShaders_gles3.h")
elseif (TINY3D_OS_ANDROID)
    list(REMOVE_ITEM SOURCE_FILES
        "${COMMON_DIR}/SampleShaders_hlsl.h"
        "${COMMON_DIR}/SampleShaders_gl4.h")
elseif (TINY3D_OS_LINUX)
    list(REMOVE_ITEM SOURCE_FILES
        "${COMMON_DIR}/SampleShaders_hlsl.h"
        "${COMMON_DIR}/SampleShaders_gl4.h"
        "${COMMON_DIR}/SampleShaders_gles3.h"
        "${COMMON_DIR}/SampleShaders_vk.h")
elseif (TINY3D_OS_IOS OR TINY3D_OS_MACOSX)
    list(REMOVE_ITEM SOURCE_FILES
        "${COMMON_DIR}/SampleShaders_hlsl.h"
        "${COMMON_DIR}/SampleShaders_gl4.h"
        "${COMMON_DIR}/SampleShaders_gles3.h"
        "${COMMON_DIR}/SampleShaders_vk.h")
endif ()

# Setup project source files
set_project_files(source ${CMAKE_CURRENT_SOURCE_DIR}/ .cpp)
set_project_files(common ${CMAKE_CURRENT_SOURCE_DIR}/../Common/ .cpp)

set(_clear_mrt_extra_libs "")
if (TINY3D_BUILD_RMLUI)
    list(APPEND _clear_mrt_extra_libs T3DRmlUi)
endif ()

if (TINY3D_OS_WINDOWS)
    add_executable(
        ${BIN_NAME} WIN32
        ${SOURCE_FILES}
        )

    target_link_libraries(
        ${LIB_NAME}
        T3DPlatform
        T3DSystem
        T3DLog
        T3DUtils
        T3DMath
        T3DFramework
        T3DCore
        ${_clear_mrt_extra_libs}
        rttr_core
        )

    install(TARGETS ${BIN_NAME}
        RUNTIME DESTINATION bin/debug CONFIGURATIONS Debug
        LIBRARY DESTINATION bin/debug CONFIGURATIONS Debug
        ARCHIVE DESTINATION lib/debug CONFIGURATIONS Debug
        )
elseif (TINY3D_OS_LINUX)
    add_executable(
        ${BIN_NAME}
        ${SOURCE_FILES}
        )

    target_link_libraries(
        ${LIB_NAME}
        T3DPlatform
        T3DSystem
        T3DLog
        T3DUtils
        T3DMath
        T3DFramework
        T3DCore
        ${_clear_mrt_extra_libs}
        rttr_core
        )

    install(TARGETS ${BIN_NAME}
        RUNTIME DESTINATION bin/debug CONFIGURATIONS Debug
        LIBRARY DESTINATION bin/debug CONFIGURATIONS Debug
        ARCHIVE DESTINATION lib/debug CONFIGURATIONS Debug
        )
elseif (TINY3D_OS_MACOSX)
    add_executable(
        ${BIN_NAME} MACOSX_BUNDLE
        ${SOURCE_FILES}
        )

    target_link_libraries(
        ${LIB_NAME}
        T3DPlatform
        T3DSystem
        T3DLog
        T3DUtils
        T3DMath
        T3DFramework
        T3DCore
        ${_clear_mrt_extra_libs}
        rttr_core
        )

    tiny3d_setup_macos_sample(${BIN_NAME})
endif ()

set_property(TARGET ${BIN_NAME} PROPERTY FOLDER "Samples")
if (TINY3D_BUILD_RMLUI AND TARGET ${BIN_NAME})
    add_dependencies(${BIN_NAME} T3DRmlUi)
endif ()

tiny3d_enable_reflection(${BIN_NAME}
    SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}
    GENERATED_DIR ${TINY3D_GENERATED_BASE_DIR}/Samples/ClearColorMRTApp/Generated
    SETTINGS_DIR ${CMAKE_CURRENT_BINARY_DIR}/Reflect
    BASE_SETTINGS ${CMAKE_SOURCE_DIR}/nmake/Core/Runtime/ReflectionSettings.json
    EXTRA_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}
    )
