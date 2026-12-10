include(GenerateExportHeader)

set(_SHARED_DEMO_SCRIPTS_TYPE STATIC)
if(FIRE2D_SHARED)
    set(_SHARED_DEMO_SCRIPTS_TYPE SHARED)
endif()

add_library(SharedDemoScripts ${_SHARED_DEMO_SCRIPTS_TYPE}
    src/GameScripts.cpp
    src/GameScripts.h
)
set_target_properties(SharedDemoScripts PROPERTIES OUTPUT_NAME "SharedDemoScripts")
generate_export_header(SharedDemoScripts
    BASE_NAME SHARED_DEMO_SCRIPTS
    EXPORT_FILE_NAME "${CMAKE_CURRENT_BINARY_DIR}/include/GameScriptsExport.h"
)
target_include_directories(SharedDemoScripts PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/include>)
target_link_libraries(SharedDemoScripts PRIVATE Fire2D::SceneSerialization)

add_executable(DemoSharedSerialization src/Main.cpp)
set_target_properties(DemoSharedSerialization PROPERTIES OUTPUT_NAME "SharedSerializationDemo")
target_link_libraries(DemoSharedSerialization PRIVATE
    SharedDemoScripts
    Fire2D::SceneSerialization
    Fire2D::Iris
)
fire2d_setup_target(DemoSharedSerialization)
fire2d_add_render_runtime(TARGET DemoSharedSerialization)

get_target_property(_shared_demo_dir DemoSharedSerialization RUNTIME_OUTPUT_DIRECTORY)
set_target_properties(SharedDemoScripts PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${_shared_demo_dir}"
    LIBRARY_OUTPUT_DIRECTORY "${_shared_demo_dir}"
)

if(FIRE2D_SHARED)
    add_custom_command(TARGET DemoSharedSerialization POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:DemoSharedSerialization>"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:Fire2DEngine>
            $<TARGET_FILE:Fire2DSerializationCore>
            $<TARGET_FILE:Fire2DSceneSerialization>
            "$<TARGET_FILE_DIR:DemoSharedSerialization>"
        COMMENT "SharedSerializationDemo: copy shared engine and serialization DLLs"
        VERBATIM)
endif()
