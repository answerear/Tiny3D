add_library(UIContractSupport INTERFACE)
target_compile_features(UIContractSupport INTERFACE cxx_std_17)
target_compile_definitions(UIContractSupport INTERFACE SDL_MAIN_HANDLED)
target_include_directories(UIContractSupport INTERFACE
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
target_link_libraries(UIContractSupport INTERFACE
    T3DPlatform T3DSystem T3DLog T3DUtils T3DMath T3DFramework T3DCore rttr_core
)
add_executable(UIContractTests EXCLUDE_FROM_ALL UIContractTests.cpp)
target_link_libraries(UIContractTests PRIVATE UIContractSupport)
set_property(TARGET UIContractTests PROPERTY FOLDER "Tests")

if (TINY3D_BUILD_RMLUI)
    # 后端私有测试使用真实解析器及插件适配器，不给 Sample 或 Core 传播第三方依赖。
    set(_plugin "${CMAKE_SOURCE_DIR}/Plugins/RmlUi")
    add_executable(RmlModelTests EXCLUDE_FROM_ALL
        RmlModelTests.cpp "${_plugin}/Source/T3DRmlModelAdapter.cpp")
    target_include_directories(RmlModelTests PRIVATE "${_plugin}/Include")
    target_link_libraries(RmlModelTests PRIVATE UIContractSupport rmlui_core)
    set_target_properties(RmlModelTests PROPERTIES FOLDER "Tests"
        VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:RmlModelTests>")

    # 仅测试入口观察 DOM。业务代码、Agent 主循环、动态加载的后端均与真实样例相同。
    foreach (sample RmlUiApp DynamicBatchApp ClearColorMRTApp)
        set(_sample_target "${sample}")
        if (NOT TARGET "${_sample_target}")
            get_property(_mapped_target GLOBAL PROPERTY "TINY3D_SAMPLE_TARGET_${sample}")
            if (_mapped_target AND TARGET "${_mapped_target}")
                set(_sample_target "${_mapped_target}")
            endif ()
        endif ()
        set(test "${sample}UITests")
        get_target_property(sources ${_sample_target} SOURCES)
        list(FILTER sources EXCLUDE REGEX "/[Mm]ain\\.cpp$")
        foreach (_src IN LISTS sources)
            if (_src MATCHES "\\.generated\\.cpp$")
                set_source_files_properties("${_src}" PROPERTIES GENERATED TRUE)
            endif ()
        endforeach ()
        add_executable(${test} EXCLUDE_FROM_ALL SampleUITests.cpp ${sources})
        get_target_property(_reflect_tgt ${_sample_target} TINY3D_REFLECT_TARGET)
        if (_reflect_tgt AND TARGET ${_reflect_tgt})
            add_dependencies(${test} ${_reflect_tgt})
        endif ()
        get_target_property(_sample_src_dir ${_sample_target} SOURCE_DIR)
        target_include_directories(${test} PRIVATE "${_sample_src_dir}")
        target_link_libraries(${test} PRIVATE UIContractSupport rmlui_core)
        add_dependencies(${test} Tiny3DSampleRuntime)
        set_target_properties(${test} PROPERTIES FOLDER "Tests"
            VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:${test}>")
    endforeach ()
endif ()
