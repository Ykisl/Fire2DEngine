add_executable(DemoPremulDemo src/Main.cpp)
target_link_libraries(DemoPremulDemo PRIVATE Fire2D::Engine)
set_target_properties(DemoPremulDemo PROPERTIES OUTPUT_NAME "PremulDemo")

# Одна и та же halo-prone текстура (assets/glow.png) запекается ДВАЖДЫ через
# прямые Fire2DTexc-команды (fire2d_add_textures нельзя звать дважды на таргет -
# он создаёт <target>_Textures custom target → коллизия):
#   pm/glow.ftex — с --premul (флаг PremulAlpha, RGB×A)
#   st/glow.ftex — без флага (обычная straight-alpha)
set(_lib "${CMAKE_CURRENT_BINARY_DIR}/Library")
set(_src "${CMAKE_CURRENT_SOURCE_DIR}/assets/glow.png")
set(_pm  "${_lib}/pm/glow.ftex")
set(_st  "${_lib}/st/glow.ftex")

add_custom_command(OUTPUT "${_pm}"
    COMMAND $<TARGET_FILE:Fire2DTexc> --input "${_src}" --output "${_pm}" --premul
    DEPENDS "${_src}" Fire2DTexc
    COMMENT "Fire2DTexc(premul): glow.png → pm/glow.ftex" VERBATIM)
add_custom_command(OUTPUT "${_st}"
    COMMAND $<TARGET_FILE:Fire2DTexc> --input "${_src}" --output "${_st}"
    DEPENDS "${_src}" Fire2DTexc
    COMMENT "Fire2DTexc: glow.png → st/glow.ftex" VERBATIM)

add_custom_target(DemoPremulDemo_Tex DEPENDS "${_pm}" "${_st}")
add_dependencies(DemoPremulDemo DemoPremulDemo_Tex)
# Зарегистрировать cooked .ftex'ы для pack'а (build-ordering + rebuild).
set_property(TARGET DemoPremulDemo APPEND PROPERTY FIRE2D_PACK_DEPS "${_pm}" "${_st}")

# Pack Library/ → PremulDemo.fres. Entries (STRIP_EXT .ftex): pm/glow, st/glow.
fire2d_add_pack(TARGET DemoPremulDemo)

if(EMSCRIPTEN)
    set_target_properties(DemoPremulDemo PROPERTIES SUFFIX ".html")
    target_link_options(DemoPremulDemo PRIVATE
        "-sALLOW_MEMORY_GROWTH=1"
        "-sINITIAL_MEMORY=67108864"
        "-sMIN_WEBGL_VERSION=2"
        "-sMAX_WEBGL_VERSION=2"
        "-sFULL_ES3=1"
        "-sUSE_GLFW=3"
        "--shell-file=${CMAKE_SOURCE_DIR}/web/shell.html"
    )
elseif(WIN32)
    set_target_properties(DemoPremulDemo PROPERTIES
        WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>
    )
endif()
