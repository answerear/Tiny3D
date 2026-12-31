#-------------------------------------------------------------------------------
# This file is part of the CMake build system for Tiny3D
#
# The contents of this file are placed in the public domain.
# Feel free to make use of it in any way you like.
#-------------------------------------------------------------------------------

set_project_name(TinyEditor)

message(STATUS "Generating project : ${BIN_NAME}")

if (MSVC)
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} /ENTRY:mainCRTStartup ")
    
    add_definitions(
        /wd4244 # 'conversion' conversion from 'type1' to 'type2', possible loss of data
        /wd4267 # 'var' : conversion from 'size_t' to 'type', possible loss of data
        /wd4309 # 'conversion' : truncation of constant value
        /wd4800 # 'type' : forcing value to bool 'true' or 'false' (performance warning)
    )
endif (MSVC)

add_definitions(-DT3D_EDITOR)

set(TINY3D_TINYIMGUI_INC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../TinyImGui/Include)

execute_process(COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_SOURCE_DIR}/Language")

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
    "${PROTOBUF_INCLUDE_DIR}"
    "${IMGUI_DIR}"
    "${IMGUI_BACKENDS_DIR}"
    "${T3D_COMMON_INCLUDE_DIR}"
    "${TINY3D_TINYIMGUI_INC_DIR}"
    )

# Setup project header files
set_project_files(include ${CMAKE_CURRENT_SOURCE_DIR}/ .h)
set_project_files(include\\\\Documents ${CMAKE_CURRENT_SOURCE_DIR}/Documents/ .h)
set_project_files(include\\\\Edit ${CMAKE_CURRENT_SOURCE_DIR}/Edit/ .h)
set_project_files(include\\\\GUIExtension ${CMAKE_CURRENT_SOURCE_DIR}/GUIExtension/ .h)
set_project_files(include\\\\Language ${CMAKE_CURRENT_SOURCE_DIR}/Language/ .h)
set_project_files(include\\\\Tasks ${CMAKE_CURRENT_SOURCE_DIR}/Tasks/ .h)
set_project_files(include\\\\Undo ${CMAKE_CURRENT_SOURCE_DIR}/Undo/ .h)


# Setup project source files
set_project_files(source ${CMAKE_CURRENT_SOURCE_DIR}/ .cpp)
set_project_files(source\\\\Documents ${CMAKE_CURRENT_SOURCE_DIR}/Documents/ .cpp)
set_project_files(source\\\\Edit ${CMAKE_CURRENT_SOURCE_DIR}/Edit/ .cpp)
set_project_files(source\\\\GUIExtension ${CMAKE_CURRENT_SOURCE_DIR}/GUIExtension/ .cpp)
set_project_files(source\\\\Tasks ${CMAKE_CURRENT_SOURCE_DIR}/Tasks/ .cpp)
set_project_files(source\\\\Undo ${CMAKE_CURRENT_SOURCE_DIR}/Undo/ .cpp)
#set_project_files(source\\\\MainEditor ${CMAKE_CURRENT_SOURCE_DIR}/MainEditor/ .cpp)


# protobuf source files
set_project_files(proto ${CMAKE_CURRENT_SOURCE_DIR}/proto/ .pb.h)
set_project_files(proto ${CMAKE_CURRENT_SOURCE_DIR}/proto/ .pb.cc)

# Generated source for reflection.
tiny3d_declare_generated_sources(Generated ${TINY3D_GENERATED_BASE_DIR}/Editor/TinyEditor/Generated/)

# common header files
list (APPEND SOURCE_FILES ${T3D_COMMON_INCLUDE_DIR}/ImGuiImpl.h ${T3D_COMMON_INCLUDE_DIR}/ImGuiApp.h)


if (TINY3D_OS_WINDOWS)
    # Setup executable project for Windows.
    add_executable(
        ${BIN_NAME} WIN32
        ${SOURCE_FILES}
        )

    target_link_libraries(
        ${LIB_NAME}
        LINK_PRIVATE T3DPlatform
        LINK_PRIVATE T3DSystem
        LINK_PRIVATE T3DLog
		LINK_PRIVATE T3DUtils
        LINK_PRIVATE T3DMath
        LINK_PRIVATE T3DFramework
        LINK_PRIVATE T3DCoreEditor
        LINK_PRIVATE rttr_core
        LINK_PRIVATE imgui_dx11
        LINK_PRIVATE ${SDL2_LIBRARY}
        LINK_PRIVATE ${PROTOBUF_LIBRARY}
        LINK_PRIVATE TinyImGui
        )
    
    if (TINY3D_COPY_RESOURCE)
        # 在生成工程前，先产生语言文件，并移动到对应文件夹下
        message(STATUS "Editor runtime debug dir : ${CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG}")
        message(STATUS "Editor runtime release dir : ${CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE}")
        #execute_process(COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG}/Editor")
        #execute_process(COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE}/Editor")
        # copy_directory 只叠加、不删目标里多出来的文件。模板从 Include/Source
        # 摊平到根目录后，必须先清掉旧 templates，否则新建工程会把残留子目录一并拷走。
        execute_process(COMMAND ${CMAKE_COMMAND} -E remove_directory "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG}/Editor/templates")
        execute_process(COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/../../../Assets/editor" "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG}/Editor")
        execute_process(COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG}/Editor/Language")
        execute_process(COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE}/Editor/Language")
        #execute_process(COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG}/Editor/fonts")
        #execute_process(COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE}/Editor/fonts")
        execute_process(COMMAND cmd /c "${CMAKE_CURRENT_SOURCE_DIR}/../../Tools/LanguageGenerator/Editor/generate-language.bat")
        execute_process(COMMAND ${CMAKE_COMMAND} -E rename "${CMAKE_CURRENT_SOURCE_DIR}/../../Tools/LanguageGenerator/Editor/lang-en-us.h" "${CMAKE_CURRENT_SOURCE_DIR}/Language/Language.h")
        execute_process(COMMAND ${CMAKE_COMMAND} -E rename "${CMAKE_CURRENT_SOURCE_DIR}/../../Tools/LanguageGenerator/Editor/lang-zh-hans.h" "${CMAKE_CURRENT_SOURCE_DIR}/Language/Language.h")
        execute_process(COMMAND ${CMAKE_COMMAND} -E rename "${CMAKE_CURRENT_SOURCE_DIR}/../../Tools/LanguageGenerator/Editor/lang-en-us.txt" "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG}/Editor/Language/lang-en-us.txt")
        execute_process(COMMAND ${CMAKE_COMMAND} -E rename "${CMAKE_CURRENT_SOURCE_DIR}/../../Tools/LanguageGenerator/Editor/lang-en-us.txt" "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE}/Editor/Language/lang-en-us.txt")
        execute_process(COMMAND ${CMAKE_COMMAND} -E rename "${CMAKE_CURRENT_SOURCE_DIR}/../../Tools/LanguageGenerator/Editor/lang-zh-hans.txt" "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG}/Editor/Language/lang-zh-hans.txt")
        execute_process(COMMAND ${CMAKE_COMMAND} -E rename "${CMAKE_CURRENT_SOURCE_DIR}/../../Tools/LanguageGenerator/Editor/lang-zh-hans.txt" "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE}/Editor/Language/lang-zh-hans.txt")
        #execute_process(COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_SOURCE_DIR}/../../../Assets/fonts/arial unicode ms.ttf" "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG}/Editor/fonts/arial unicode ms.ttf")
        #execute_process(COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_SOURCE_DIR}/../../../Assets/fonts/arial unicode ms.ttf" "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE}/Editor/fonts/arial unicode ms.ttf")
    endif (TINY3D_COPY_RESOURCE)

    #add_custom_command(TARGET ${BIN_NAME}
    #    PRE_BUILD
    #    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG}/Language"
    #    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_SOURCE_DIR}/Language"
    #    COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_SOURCE_DIR}/../../Tools/LanguageGenerator/lang-zh-hans.h" "${CMAKE_CURRENT_SOURCE_DIR}/Language/Language.h"
    #    COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_SOURCE_DIR}/../../Tools/LanguageGenerator/lang-zh-hans.txt" "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG}/Language/lang-zh-hans.txt"
    #    )

        
    add_custom_command(TARGET ${BIN_NAME}
        POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy ${PROJECT_SOURCE_DIR}/../assets/config/TinyEditorGUI.ini ${CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG}/TinyEditorGUI.ini
        COMMAND ${CMAKE_COMMAND} -E copy ${PROJECT_SOURCE_DIR}/../assets/config/TinyEditorGUI.ini ${CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE}/TinyEditorGUI.ini
        COMMAND ${CMAKE_COMMAND} -E remove_directory
            "$<TARGET_FILE_DIR:${BIN_NAME}>/Editor/templates"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/../../../assets/editor/templates"
            "$<TARGET_FILE_DIR:${BIN_NAME}>/Editor/templates"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/../../../assets/editor/builtin"
            "$<TARGET_FILE_DIR:${BIN_NAME}>/Editor/builtin"
        )
        
    # Setup install files and path for Windows.
    install(TARGETS ${BIN_NAME}
        RUNTIME DESTINATION bin/debug CONFIGURATIONS Debug
        LIBRARY DESTINATION bin/debug CONFIGURATIONS Debug
        ARCHIVE DESTINATION lib/debug CONFIGURATIONS Debug
        )
elseif (TINY3D_OS_MACOSX)
    if (TINY3D_COPY_RESOURCE)
        find_package(Python3 COMPONENTS Interpreter)
        if (Python3_EXECUTABLE)
            set(_lang_gen "${CMAKE_CURRENT_SOURCE_DIR}/../../Tools/LanguageGenerator/excel_to_hpp.py")
            set(_lang_src_dir "${CMAKE_CURRENT_SOURCE_DIR}/../../Tools/LanguageGenerator/Editor")
            execute_process(COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG}/Editor/Language")
            execute_process(COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE}/Editor/Language")
            execute_process(
                COMMAND "${Python3_EXECUTABLE}" "${_lang_gen}"
                    "${_lang_src_dir}/lang-en-us.xlsx"
                    "${CMAKE_CURRENT_SOURCE_DIR}/Language/Language.h"
                    "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG}/Editor/Language/lang-en-us.txt"
                RESULT_VARIABLE _lang_en_res)
            execute_process(
                COMMAND "${Python3_EXECUTABLE}" "${_lang_gen}"
                    "${_lang_src_dir}/lang-zh-hans.xlsx"
                    "${CMAKE_CURRENT_SOURCE_DIR}/Language/Language.h"
                    "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG}/Editor/Language/lang-zh-hans.txt"
                RESULT_VARIABLE _lang_zh_res)
            if (_lang_en_res EQUAL 0 AND _lang_zh_res EQUAL 0)
                execute_process(COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG}/Editor/Language/lang-en-us.txt"
                    "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE}/Editor/Language/lang-en-us.txt")
                execute_process(COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG}/Editor/Language/lang-zh-hans.txt"
                    "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE}/Editor/Language/lang-zh-hans.txt")
            else ()
                message(WARNING "TinyEditor: failed to generate Language.h (en=${_lang_en_res}, zh=${_lang_zh_res})")
            endif ()
            unset(_lang_gen)
            unset(_lang_src_dir)
            unset(_lang_en_res)
            unset(_lang_zh_res)
        else ()
            message(WARNING "TinyEditor: Python3 not found; skipping Language.h generation")
        endif ()
    endif (TINY3D_COPY_RESOURCE)

    # Setup executable project for iOS or Mac OS X.
    add_executable(
        ${BIN_NAME} MACOSX_BUNDLE
        ${SOURCE_FILES}
        )

    
	# Setup all link libraries frameworks for Mac OS X
	target_link_libraries(
		${LIB_NAME}
		LINK_PRIVATE T3DPlatform
		LINK_PRIVATE T3DSystem
		LINK_PRIVATE T3DLog
		LINK_PRIVATE T3DUtils
		LINK_PRIVATE T3DMath
		LINK_PRIVATE T3DFramework
		LINK_PRIVATE T3DCoreEditor
		LINK_PRIVATE rttr_core
        LINK_PRIVATE imgui_osx
        LINK_PRIVATE ${SDL2_LIBRARY}
        LINK_PRIVATE ${PROTOBUF_LIBRARY}
        LINK_PRIVATE TinyImGui
		)

	# Setup all properties for this Mac OS X project.
	set_target_properties(${BIN_NAME}
		PROPERTIES
		MACOSX_BUNDLE_BUNDLE_NAME ${BIN_NAME}                                   # Bundle name for this app.
		MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/OSX/Info.plist"   # Info.plist for this app.
		MACOSX_BUNDLE_GUI_IDENTIFIER "com.tiny3d.hello"                         # Bundle ID for this app.
		MACOSX_BUNDLE_LONG_VERSION_STRING "0.1.0.0"                             # Long version string for this app.
		MACOSX_BUNDLE_SHORT_VERSION_STRING "0.1.0"                              # Short version string for this app.
		XCODE_ATTRIBUTE_LD_RUNPATH_SEARCH_PATHS "@executable_path"
		XCODE_ATTRIBUTE_OTHER_CODE_SIGN_FLAGS "--deep"
		)

	# Setup installing files for making a *.app for this project
	set(APPS "${CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG}/${BIN_NAME}.app")
	set(DIRS "${CMAKE_LIBRARY_OUTPUT_DIRECTORY_DEBUG}")
	install(CODE "
		include(BundleUtilities)
		fixup_bundle(\"${APPS}\" \"\" \"${DIRS}\")
		" COMPONENT Runtime)

	install(TARGETS ${BIN_NAME}
		BUNDLE DESTINATION bin/debug CONFIGURATIONS Debug
		RUNTIME DESTINATION bin/debug CONFIGURATIONS Debug
		LIBRARY DESTINATION bin/debug CONFIGURATIONS Debug
		ARCHIVE DESTINATION lib/debug CONFIGURATIONS Debug
		)

	set(ASSETS_DIR "${APPS}/Contents/MacOS/assets/")

	add_custom_command(TARGET ${BIN_NAME}
		POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/../assets/config/Tiny3D.cfg" "${APPS}/Contents/MacOS"
		COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_LIBRARY_OUTPUT_DIRECTORY_DEBUG}/*" "${APPS}/Contents/MacOS"
		#COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_LIBRARY_OUTPUT_DIRECTORY_DEBUG}/Plugins" "${APPS}/Contents/MacOS/Plugins"
		COMMAND ${CMAKE_COMMAND} -E make_directory "${ASSETS_DIR}"
		COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/../assets/icon ${ASSETS_DIR}/icon
		)
elseif (TINY3D_OS_LINUX)
    # Setup executable project for Linux.
    add_executable(
        ${BIN_NAME}
        ${SOURCE_FILES}
        )

    target_link_libraries(
        ${LIB_NAME}
        LINK_PRIVATE T3DPlatform
        LINK_PRIVATE T3DSystem
        LINK_PRIVATE T3DLog
		LINK_PRIVATE T3DUtils
        LINK_PRIVATE T3DFramework
        LINK_PRIVATE T3DCoreEditor
        LINK_PRIVATE rttr_core
        LINK_PRIVATE ${SDL2_LIBRARY}
        LINK_PRIVATE ${PROTOBUF_LIBRARY}
        LINK_PRIVATE TinyImGui
        )

    # Setup install files and path for Windows.
    install(TARGETS ${BIN_NAME}
        RUNTIME DESTINATION bin/debug CONFIGURATIONS Debug
        LIBRARY DESTINATION bin/debug CONFIGURATIONS Debug
        ARCHIVE DESTINATION lib/debug CONFIGURATIONS Debug
        )
endif (TINY3D_OS_WINDOWS)


# Setup project folder
set_property(TARGET ${BIN_NAME} PROPERTY FOLDER "Editor/Editor")

message(STATUS "Generating project : ${BIN_NAME} - done")