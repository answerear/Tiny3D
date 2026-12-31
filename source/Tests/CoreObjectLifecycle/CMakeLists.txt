#-------------------------------------------------------------------------------
# Core 对象生命周期与编辑器受控操作自动化测试
# 分别链接 T3DCore (Runtime) 与 T3DCoreEditor (Editor)，不在同一进程混链两套 Core
#-------------------------------------------------------------------------------

set(_t3d_lifecycle_test_includes
    "${CMAKE_SOURCE_DIR}/Platform/Include"
    "${CMAKE_SOURCE_DIR}/System/Include"
    "${CMAKE_SOURCE_DIR}/Math/Include"
    "${CMAKE_SOURCE_DIR}/Framework/Include"
    "${CMAKE_SOURCE_DIR}/Log/Include"
    "${CMAKE_SOURCE_DIR}/Core/Include"
    "${CMAKE_SOURCE_DIR}/Utils/Include"
    "${SDL2_INCLUDE_DIR}"
    ${RTTR_INCLUDE_DIR}
)

if (TARGET T3DCore)
    add_executable(CoreObjectLifecycleTests EXCLUDE_FROM_ALL CoreObjectLifecycleTests.cpp)
    target_compile_features(CoreObjectLifecycleTests PRIVATE cxx_std_17)
    target_compile_definitions(CoreObjectLifecycleTests PRIVATE SDL_MAIN_HANDLED)
    target_include_directories(CoreObjectLifecycleTests PRIVATE ${_t3d_lifecycle_test_includes})
    target_link_libraries(CoreObjectLifecycleTests PRIVATE
        T3DPlatform T3DSystem T3DLog T3DUtils T3DMath T3DFramework T3DCore rttr_core
    )
    add_dependencies(CoreObjectLifecycleTests T3DCore)
    set_target_properties(CoreObjectLifecycleTests PROPERTIES
        FOLDER "Tests"
        VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:CoreObjectLifecycleTests>"
    )
endif ()

if (TARGET T3DCoreEditor)
    add_executable(CoreEditorObjectLifecycleTests EXCLUDE_FROM_ALL CoreObjectLifecycleTests.cpp)
    target_compile_features(CoreEditorObjectLifecycleTests PRIVATE cxx_std_17)
    target_compile_definitions(CoreEditorObjectLifecycleTests PRIVATE SDL_MAIN_HANDLED T3D_EDITOR)
    target_include_directories(CoreEditorObjectLifecycleTests PRIVATE ${_t3d_lifecycle_test_includes})
    target_link_libraries(CoreEditorObjectLifecycleTests PRIVATE
        T3DPlatform T3DSystem T3DLog T3DUtils T3DMath T3DFramework T3DCoreEditor rttr_core
    )
    add_dependencies(CoreEditorObjectLifecycleTests T3DCoreEditor)
    set_target_properties(CoreEditorObjectLifecycleTests PROPERTIES
        FOLDER "Tests"
        VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:CoreEditorObjectLifecycleTests>"
    )
endif ()

unset(_t3d_lifecycle_test_includes)
