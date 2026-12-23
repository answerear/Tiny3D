#-------------------------------------------------------------------------------
# This file is part of the CMake build system for Tiny3D
#
# The contents of this file are placed in the public domain. 
# Feel free to make use of it in any way you like.
#-------------------------------------------------------------------------------



# Setup all cmake variables for this project.
set(TINY3D_PLATFORM_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Platform")
set(TINY3D_SYSTEM_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../System")
set(TINY3D_MATH_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Math")
set(TINY3D_UTILS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Utils")
set(TINY3D_LOG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Log")
set(TINY3D_FRAMEWORK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Framework")
set(TINY3D_DEP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../dependencies")

add_subdirectory(Runtime)
if (TINY3D_OS_DESKTOP)
    add_subdirectory(Editor)
endif (TINY3D_OS_DESKTOP)

# Core、CoreEditor 和所有样例共享同一启动目录。即使没有重新链接，也要同步配置和资源。
if (TINY3D_OS_WINDOWS)
    set(_runtime_dir "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
    if (CMAKE_CONFIGURATION_TYPES)
        set(_runtime_dir "")
        foreach (_config IN LISTS CMAKE_CONFIGURATION_TYPES)
            string(TOUPPER "${_config}" _upper)
            string(APPEND _runtime_dir "$<$<CONFIG:${_config}>:${CMAKE_RUNTIME_OUTPUT_DIRECTORY_${_upper}}>")
        endforeach ()
    endif ()
    add_custom_target(Tiny3DSampleAssets
        COMMAND "${CMAKE_COMMAND}" -DPLATFORM=Windows
            "-DTINY3D_BUILD_RMLUI=${TINY3D_BUILD_RMLUI}"
            "-DSTAGE_DIR=${CMAKE_BINARY_DIR}/SampleRuntime/$<CONFIG>"
            "-DRUNTIME_DIR=${_runtime_dir}"
            -P "${CMAKE_SOURCE_DIR}/CMake/Utils/DeploySampleAssets.cmake"
        VERBATIM)
    set_property(TARGET Tiny3DSampleAssets PROPERTY FOLDER "CMakeTargets")
    add_dependencies(T3DCore Tiny3DSampleAssets)
    add_dependencies(T3DCoreEditor Tiny3DSampleAssets)
endif ()

