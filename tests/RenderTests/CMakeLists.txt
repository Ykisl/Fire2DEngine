add_executable(TestRender
    src/Main.cpp
    src/LightingTests.cpp
)
target_include_directories(TestRender PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../Common
)
target_link_libraries(TestRender PRIVATE Fire2D::Engine)
set_target_properties(TestRender PROPERTIES OUTPUT_NAME "RenderTests")

# Модель с текстурой для LightingTests: Cube.obj (фикстура EngineTests) -
# вариант со вшитой текстурой и вариант со ссылкой "Tex/checker.png" (картинка
# копируется рядом с .fmesh, как её положил бы пак).
if(TARGET Fire2DMeshc)
    set(_src "${CMAKE_CURRENT_SOURCE_DIR}/../EngineTests/meshes")
    set(_out "${CMAKE_CURRENT_BINARY_DIR}/meshes")
    configure_file("${_src}/Tex/checker.png" "${_out}/Tex/checker.png" COPYONLY)
    set(_outs)
    foreach(_v "Cube.fmesh|" "Cube_embed.fmesh|--embed-textures")
        string(REPLACE "|" ";" _parts "${_v}")
        list(GET _parts 0 _name)
        list(GET _parts 1 _flag)
        add_custom_command(
            OUTPUT  "${_out}/${_name}"
            COMMAND $<TARGET_FILE:Fire2DMeshc> --input "${_src}/Cube.obj"
                    --output "${_out}/${_name}" ${_flag}
            DEPENDS "${_src}/Cube.obj" "${_src}/Cube.mtl" "${_src}/Tex/checker.png" Fire2DMeshc
            COMMENT "Fire2DMeshc: ${_name} (render test fixture)"
            VERBATIM)
        list(APPEND _outs "${_out}/${_name}")
    endforeach()
    add_custom_target(TestRender_Meshes DEPENDS ${_outs})
    add_dependencies(TestRender TestRender_Meshes)
    target_compile_definitions(TestRender PRIVATE FIRE2D_TEST_MESH_OUT="${_out}")
endif()
