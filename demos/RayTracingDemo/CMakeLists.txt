add_executable(DemoRayTracingDemo src/Main.cpp)
target_link_libraries(DemoRayTracingDemo PRIVATE Fire2D::Engine)
set_target_properties(DemoRayTracingDemo PROPERTIES OUTPUT_NAME "RayTracingDemo")

# assets/Shaders/RayTraced.raytrace -> RayTraced.frt (Fire2DShaderc, DXIL-библиотека)
# -> RayTracingDemo.fres. Runtime: Assets::LoadRayTracingShader("fres://Shaders/RayTraced").
fire2d_add_assets(TARGET DemoRayTracingDemo SOURCE_DIR assets)
fire2d_add_pack(TARGET DemoRayTracingDemo)

if(TARGET Fire2DSettingsc)
    fire2d_add_project(TARGET DemoRayTracingDemo DIR project_settings)
endif()

if(WIN32)
    set_target_properties(DemoRayTracingDemo PROPERTIES
        WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>
    )
endif()
