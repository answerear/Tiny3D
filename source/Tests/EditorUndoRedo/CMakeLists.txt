#-------------------------------------------------------------------------------
# ED-02 Editor Undo / Redo 系统自动化验收测试（V1 ~ V12）
# 链接 T3DCoreEditor + TinyEditor 编辑与撤销核心源文件，无 UI/渲染窗口依赖
#-------------------------------------------------------------------------------

if (TARGET T3DCoreEditor)
    set(_t3d_editor_root "${CMAKE_SOURCE_DIR}/Editor/TinyEditor")

    add_executable(EditorUndoRedoTests EXCLUDE_FROM_ALL
        EditorUndoRedoTests.cpp
        "${_t3d_editor_root}/Documents/EditorDocumentManager.cpp"
        "${_t3d_editor_root}/Tasks/EditorTaskManager.cpp"
        "${_t3d_editor_root}/SelectionManager.cpp"
        "${_t3d_editor_root}/Edit/EditorObjectAccess.cpp"
        "${_t3d_editor_root}/Edit/EditorObjectSnapshot.cpp"
        "${_t3d_editor_root}/Edit/EditorPropertyHandle.cpp"
        "${_t3d_editor_root}/Edit/EditorEditService.cpp"
        "${_t3d_editor_root}/Undo/UndoOperations.cpp"
        "${_t3d_editor_root}/Undo/UndoTransaction.cpp"
        "${_t3d_editor_root}/Undo/UndoManager.cpp"
    )

    target_compile_features(EditorUndoRedoTests PRIVATE cxx_std_17)
    target_compile_definitions(EditorUndoRedoTests PRIVATE SDL_MAIN_HANDLED T3D_EDITOR)
    target_include_directories(EditorUndoRedoTests PRIVATE
        "${CMAKE_SOURCE_DIR}/Platform/Include"
        "${CMAKE_SOURCE_DIR}/System/Include"
        "${CMAKE_SOURCE_DIR}/Math/Include"
        "${CMAKE_SOURCE_DIR}/Framework/Include"
        "${CMAKE_SOURCE_DIR}/Log/Include"
        "${CMAKE_SOURCE_DIR}/Core/Include"
        "${CMAKE_SOURCE_DIR}/Utils/Include"
        "${_t3d_editor_root}"
        "${SDL2_INCLUDE_DIR}"
        ${RTTR_INCLUDE_DIR}
    )
    target_link_libraries(EditorUndoRedoTests PRIVATE
        T3DPlatform T3DSystem T3DLog T3DUtils T3DMath T3DFramework T3DCoreEditor rttr_core
    )
    add_dependencies(EditorUndoRedoTests T3DCoreEditor)
    set_target_properties(EditorUndoRedoTests PROPERTIES
        FOLDER "Tests"
        VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:EditorUndoRedoTests>"
    )
    unset(_t3d_editor_root)
endif ()
