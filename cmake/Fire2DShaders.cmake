# Fire2DShaders.cmake — интеграция .shader-компиляции в билд-систему.
#
# Использование:
#
#   fire2d_add_shader(TARGET   <name>
#                     SHADER   path/to/file.shader
#                     [MODE    EMBED | EXTERNAL]     # default: EMBED
#                     [SYMBOL  <C identifier>])      # only with EMBED
#
# MODE EMBED (default):
#   • Шейдер компилируется в .shader.bin → .cpp с byte-массивом через --emit-cpp
#   • .cpp добавляется в sources TARGET'а → встраивается в .lib/.exe
#   • Игре не нужно таскать файлы. Удобно для движковых built-in шейдеров
#     и для шейдеров, которые точно не будут переключаться/редактироваться.
#
#   В коде потребитель пишет:
#     namespace Fire2D::Shading {
#         extern const uint8_t kShader_<SYMBOL>[];
#         extern const size_t  kShader_<SYMBOL>_Size;
#     }
#     auto asset = ParseShaderBinary(kShader_<SYMBOL>, kShader_<SYMBOL>_Size);
#
# MODE EXTERNAL:
#   • Шейдер компилируется в .shader.bin рядом с .exe через --emit-bin
#   • Файл становится игровым ассетом — грузится в runtime через
#     Assets::LoadShader("<basename>.shader.bin", layout).
#   • Удобно для пользовательских шейдеров (часто меняются, можно swap'ать
#     без рекомпиляции игры) и для будущего hot-reload'а.

function(fire2d_add_shader)
    set(options)
    set(oneValueArgs TARGET SHADER SYMBOL MODE)
    set(multiValueArgs)
    cmake_parse_arguments(F2DS "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    if(NOT F2DS_TARGET OR NOT F2DS_SHADER)
        message(FATAL_ERROR "fire2d_add_shader: TARGET и SHADER обязательны")
    endif()

    if(NOT TARGET Fire2DShaderc)
        message(FATAL_ERROR "fire2d_add_shader: Fire2DShaderc недоступен "
                            "(FIRE2D_BUILD_TOOLS=OFF?).")
    endif()

    if(NOT F2DS_MODE)
        set(F2DS_MODE "EMBED")
    endif()

    get_filename_component(_basename "${F2DS_SHADER}" NAME_WE)
    if(NOT F2DS_SYMBOL)
        set(F2DS_SYMBOL "${_basename}")
    endif()

    if(NOT IS_ABSOLUTE "${F2DS_SHADER}")
        set(_input "${CMAKE_SOURCE_DIR}/${F2DS_SHADER}")
    else()
        set(_input "${F2DS_SHADER}")
    endif()

    if(F2DS_MODE STREQUAL "EMBED")
        # ---- .shader → .cpp с byte-массивом, встраивается в target ----
        set(_gen_dir "${CMAKE_CURRENT_BINARY_DIR}/generated/shaders")
        set(_gen_cpp "${_gen_dir}/${F2DS_SYMBOL}.shader.cpp")
        file(MAKE_DIRECTORY "${_gen_dir}")

        add_custom_command(
            OUTPUT  "${_gen_cpp}"
            COMMAND $<TARGET_FILE:Fire2DShaderc> --emit-cpp "${_input}" -o "${_gen_cpp}"
            DEPENDS "${_input}" Fire2DShaderc
            COMMENT "Fire2DShaderc[embed]: ${F2DS_SHADER} → ${F2DS_SYMBOL}.shader.cpp"
            VERBATIM
        )
        target_sources(${F2DS_TARGET} PRIVATE "${_gen_cpp}")

    elseif(F2DS_MODE STREQUAL "EXTERNAL")
        # ---- .shader → .shader.bin рядом с executable ----
        set(_out_bin "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/${_basename}.shader.bin")

        add_custom_command(
            OUTPUT  "${_out_bin}"
            COMMAND $<TARGET_FILE:Fire2DShaderc> --emit-bin "${_input}" -o "${_out_bin}"
            DEPENDS "${_input}" Fire2DShaderc
            COMMENT "Fire2DShaderc[external]: ${F2DS_SHADER} → ${_basename}.shader.bin"
            VERBATIM
        )
        # Заводим dummy-target, цепляем зависимость к executable'у — чтобы
        # build тянул bin при сборке target'а.
        set(_helper "${F2DS_TARGET}_${_basename}_shader_bin")
        add_custom_target(${_helper} DEPENDS "${_out_bin}")
        add_dependencies(${F2DS_TARGET} ${_helper})

    else()
        message(FATAL_ERROR
            "fire2d_add_shader: MODE must be EMBED or EXTERNAL (got '${F2DS_MODE}')")
    endif()
endfunction()
