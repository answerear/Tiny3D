#-------------------------------------------------------------------------------
# This file is part of the CMake build system for Tiny3D
#
# The contents of this file are placed in the public domain.
# Feel free to make use of it in any way you like.
#-------------------------------------------------------------------------------

set_project_name(TransformationApp)


if (MSVC)
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} /SUBSYSTEM:CONSOLE /ENTRY:mainCRTStartup ")
endif (MSVC)

# Setup project include files path
include_directories(
	"${TINY3D_PLATFORM_INC_DIR}"
    "${TINY3D_SYSTEM_INC_DIR}"
    "${TINY3D_MATH_INC_DIR}"
    "${TINY3D_FRAMEWORK_INC_DIR}"
    "${TINY3D_LOG_INC_DIR}"
    "${TINY3D_CORE_INC_DIR}"
	"${TINY3D_UTILS_INC_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}"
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



if (TINY3D_OS_WINDOWS)
    # Setup executable project for Windows.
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
        rttr_core
        )
    
    # Setup install files and path for Windows.
    install(TARGETS ${BIN_NAME}
        RUNTIME DESTINATION bin/debug CONFIGURATIONS Debug
        LIBRARY DESTINATION bin/debug CONFIGURATIONS Debug
        ARCHIVE DESTINATION lib/debug CONFIGURATIONS Debug
        )
elseif (TINY3D_OS_ANDROID)
    # Setup dynamic library (.so) project for Android. Because all libraries in Android is dynamics (.so).
    message(FATAL_ERROR "This sample does not be supported in Android !!!")
elseif (TINY3D_OS_IOS OR TINY3D_OS_MACOSX)
    # Setup executable project for iOS or Mac OS X.
    add_executable(
#        ${BIN_NAME} MACOSX_BUNDLE
        ${BIN_NAME}
        ${SOURCE_FILES}
        )

    if (TINY3D_OS_IOS)
        message(FATAL_ERROR "This sample does not be supported in iOS !!!")
    elseif (TINY3D_OS_MACOSX)
        # Setup all link libraries frameworks for Mac OS X
        target_link_libraries(
            ${LIB_NAME}
            T3DPlatform
            T3DSystem
            T3DLog
            T3DUtils
            T3DMath
            T3DFramework
            T3DCore
            rttr_core
            )

        tiny3d_setup_macos_console_sample(${BIN_NAME})

        # Setup all properties for this Mac OS X project.
#	    set_target_properties(${BIN_NAME}
#	        PROPERTIES
#	        MACOSX_BUNDLE_BUNDLE_NAME ${BIN_NAME}									# Bundle name for this app.
#	        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/OSX/Info.plist"	# Info.plist for this app.
#	        MACOSX_BUNDLE_GUI_IDENTIFIER "com.tiny3d.hello"							# Bundle ID for this app.
#			MACOSX_BUNDLE_LONG_VERSION_STRING "0.1.0.0"								# Long version string for this app.
#			MACOSX_BUNDLE_SHORT_VERSION_STRING "0.1.0"								# Short version string for this app.
#	        )

        # Setup installing files for making a *.app for this project
#		set(APPS "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG}/${BIN_NAME}.app")
#		set(DIRS "${CMAKE_LIBRARY_OUTPUT_DIRECTORY_DEBUG}")
#		install(CODE "
#			include(BundleUtilities)
#			fixup_bundle(\"${APPS}\" \"\" \"${DIRS}\")
#			" COMPONENT Runtime)

        install(TARGETS ${BIN_NAME}
            BUNDLE DESTINATION bin/debug CONFIGURATIONS Debug
            RUNTIME DESTINATION bin/debug CONFIGURATIONS Debug
            LIBRARY DESTINATION bin/debug CONFIGURATIONS Debug
            ARCHIVE DESTINATION lib/debug CONFIGURATIONS Debug
            )
    endif (TINY3D_OS_IOS)
elseif (TINY3D_OS_LINUX)
    # Setup executable project for Linux.
    add_executable(
        ${BIN_NAME}
        ${SOURCE_FILES}
        )

    target_link_libraries(
        ${LIB_NAME}
        T3DPlatform
        T3DSystem
        T3DUtils
        T3DMath
        rttr_core
        )

    # Setup install files and path for Windows.
    install(TARGETS ${BIN_NAME}
        RUNTIME DESTINATION bin/debug CONFIGURATIONS Debug
        LIBRARY DESTINATION bin/debug CONFIGURATIONS Debug
        ARCHIVE DESTINATION lib/debug CONFIGURATIONS Debug
        )
endif (TINY3D_OS_WINDOWS)


# Setup project folder
set_property(TARGET ${BIN_NAME} PROPERTY FOLDER "Samples")
tiny3d_deploy_sample(${BIN_NAME})
