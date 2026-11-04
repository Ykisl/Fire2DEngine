add_executable(DemoModelDemo src/Main.cpp)
target_link_libraries(DemoModelDemo PRIVATE Fire2D::Engine)
set_target_properties(DemoModelDemo PROPERTIES OUTPUT_NAME "ModelDemo")

# Модели: assets/Models/*.gltf|.obj|.fbx -> .fmesh (Fire2DMeshc), текстуры -> .ftex,
# всё -> ModelDemo.fres. Runtime: Assets::LoadModel("fres://Models/Torus").
fire2d_add_assets(TARGET DemoModelDemo SOURCE_DIR assets)
fire2d_add_pack(TARGET DemoModelDemo)

# Project identity (persistentDataPath + window icon + Windows VERSIONINFO).
if(TARGET Fire2DSettingsc)
    fire2d_add_project(TARGET DemoModelDemo DIR project_settings)
endif()

if(EMSCRIPTEN)
    set_target_properties(DemoModelDemo PROPERTIES SUFFIX ".html")
    target_link_options(DemoModelDemo PRIVATE
        "-sALLOW_MEMORY_GROWTH=1"
        "-sINITIAL_MEMORY=67108864"
        "-sMIN_WEBGL_VERSION=2"
        "-sMAX_WEBGL_VERSION=2"
        "-sFULL_ES3=1"
        "-sUSE_GLFW=3"
        "--shell-file=${CMAKE_SOURCE_DIR}/web/shell.html"
    )
elseif(WIN32)
    set_target_properties(DemoModelDemo PROPERTIES
        WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>
    )
endif()
