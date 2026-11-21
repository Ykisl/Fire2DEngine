# Fire2DShaders.cmake - интеграция .shader-компиляции в билд-систему.
#
# Использование:
#
#   fire2d_add_shader(TARGET     <name>
#                     SHADER     path/to/file.shader
#                     [MODE      EMBED | EXTERNAL]    # default: EMBED
#                     [SYMBOL    <C identifier>]      # only with EMBED
#                     [OUTPUT_DIR <dir>])             # only with EXTERNAL
#
# MODE EMBED (default):
#   • Шейдер компилируется в .fgs → .cpp с byte-массивом через --emit-cpp
#   • .cpp добавляется в sources TARGET'а → встраивается в .lib/.exe
#   • Игре не нужно таскать файлы. Удобно для движковых built-in шейдеров
#     и для шейдеров, которые точно не будут переключаться/редактироваться.
#
#   В коде потребитель пишет:
#     namespace Fire2D::Shading {
#         extern const uint8_t kShader_<SYMBOL>[];
#         extern const size_t  kShader_<SYMBOL>_Size;
#     }
#     IO::ShaderData data;   // IO::ReadShaderData + Graphics::Shader::Create
#     IO::ReadShaderData(kShader_<SYMBOL>, kShader_<SYMBOL>_Size, data);
#
# MODE EXTERNAL:
#   • Шейдер компилируется в .fgs через --emit-bin
#   • Default OUTPUT_DIR = per-target ${CMAKE_CURRENT_BINARY_DIR}/library/
#     (та же convention что у fire2d_add_font/textures/manifest). fire2d_add_pack
#     по дефолту читает оттуда и FIRE2D_PACK_DEPS обеспечивает build-order.
#     Передавай OUTPUT_DIR <runtime-dir> только если хочешь loose-file
#     deployment (без .fres bundle).
#   • Грузится в runtime через Assets::LoadShader("fres://<name>") если
#     запакован в bundle, либо ("<name>.fgs") если loose-file рядом с .exe.

function(fire2d_add_shader)
    set(options)
    set(oneValueArgs TARGET SHADER SYMBOL MODE OUTPUT_DIR)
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
        # Резолвим относительно CALLER'а (CMakeLists вызывающего fire2d_add_shader),
        # не top-level project. Это нужно когда Fire2D подключён как submodule -
        # CMAKE_SOURCE_DIR указывает на parent project, не на Fire2D.
        set(_input "${CMAKE_CURRENT_SOURCE_DIR}/${F2DS_SHADER}")
    else()
        set(_input "${F2DS_SHADER}")
    endif()

    # Bidirectional dedup: skip если этот файл уже был cook'нут (e.g.
    # fire2d_add_assets обработал его до нас) - предотвращает custom_command
    # collision.
    _fire2d_check_already_registered(${F2DS_TARGET} "${_input}" _already)
    if(_already)
        return()
    endif()

    # Регистрируем абсолютный путь в target property — fire2d_add_assets
    # видит это и skip'ает автоматическую обработку этого файла (защита от
    # double-cook'а при mixed explicit + auto-scan usage).
    set_property(TARGET ${F2DS_TARGET} APPEND
                 PROPERTY FIRE2D_REGISTERED_ASSETS "${_input}")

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
        # ---- .shader → .fgs в OUTPUT_DIR (default: per-target library/) ----
        if(F2DS_OUTPUT_DIR)
            set(_out_dir "${F2DS_OUTPUT_DIR}")
        else()
            set(_out_dir "${CMAKE_CURRENT_BINARY_DIR}/library")
        endif()
        file(MAKE_DIRECTORY "${_out_dir}")
        set(_out_bin "${_out_dir}/${_basename}.fgs")

        add_custom_command(
            OUTPUT  "${_out_bin}"
            COMMAND $<TARGET_FILE:Fire2DShaderc> --emit-bin "${_input}" -o "${_out_bin}"
            DEPENDS "${_input}" Fire2DShaderc
            COMMENT "Fire2DShaderc[external]: ${F2DS_SHADER} → ${_basename}.fgs"
            VERBATIM
        )
        # Заводим dummy-target, цепляем зависимость к executable'у - чтобы
        # build тянул bin при сборке target'а.
        set(_helper "${F2DS_TARGET}_${_basename}_fgs")
        add_custom_target(${_helper} DEPENDS "${_out_bin}")
        add_dependencies(${F2DS_TARGET} ${_helper})

        # Публикуем .fgs как extra dep для fire2d_add_pack - если pack
        # вызван на этом же таргете, он добавит .fgs в свои DEPENDS и
        # ninja гарантирует правильный build order (shader → pack).
        set_property(TARGET ${F2DS_TARGET} APPEND
                     PROPERTY FIRE2D_PACK_DEPS "${_out_bin}")

    else()
        message(FATAL_ERROR
            "fire2d_add_shader: MODE must be EMBED or EXTERNAL (got '${F2DS_MODE}')")
    endif()
endfunction()

# fire2d_add_raytracing_shader - .raytrace (HLSL трассировки лучей) -> .frt.
#
#   fire2d_add_raytracing_shader(TARGET <exe> SHADER <file.raytrace>
#                                [MODE EXTERNAL|EMBED] [SYMBOL <name>] [OUTPUT_DIR <dir>])
#
# EXTERNAL (дефолт): <OUTPUT_DIR|library>/<stem>.frt - пакуется в .fres, runtime
#   Assets::LoadRayTracingShader("fres://<stem>").
# EMBED: .cpp с kRayTracingShader_<SYMBOL>[] / _Size (IO::ReadRayTracingShaderData + RayTracingShader::Create).
# DXIL-библиотеку собирает вшитый DXC (только Windows-хост; иначе .frt без
# библиотеки - трассировки в рантайме не будет, сборка не падает).
function(fire2d_add_raytracing_shader)
    cmake_parse_arguments(F2RT "" "TARGET;SHADER;SYMBOL;MODE;OUTPUT_DIR" "" ${ARGN})
    if(NOT F2RT_TARGET OR NOT F2RT_SHADER)
        message(FATAL_ERROR "fire2d_add_raytracing_shader: TARGET и SHADER обязательны")
    endif()
    if(NOT TARGET Fire2DShaderc)
        message(FATAL_ERROR "fire2d_add_raytracing_shader: Fire2DShaderc недоступен (FIRE2D_BUILD_TOOLS=OFF?).")
    endif()
    if(NOT F2RT_MODE)
        set(F2RT_MODE "EXTERNAL")
    endif()
    get_filename_component(_basename "${F2RT_SHADER}" NAME_WE)
    if(NOT F2RT_SYMBOL)
        set(F2RT_SYMBOL "${_basename}")
    endif()
    if(IS_ABSOLUTE "${F2RT_SHADER}")
        set(_input "${F2RT_SHADER}")
    else()
        set(_input "${CMAKE_CURRENT_SOURCE_DIR}/${F2RT_SHADER}")
    endif()

    _fire2d_check_already_registered(${F2RT_TARGET} "${_input}" _already)
    if(_already)
        return()
    endif()
    set_property(TARGET ${F2RT_TARGET} APPEND PROPERTY FIRE2D_REGISTERED_ASSETS "${_input}")

    if(F2RT_MODE STREQUAL "EMBED")
        set(_gen_dir "${CMAKE_CURRENT_BINARY_DIR}/generated/shaders")
        set(_gen_cpp "${_gen_dir}/${F2RT_SYMBOL}.raytrace.cpp")
        file(MAKE_DIRECTORY "${_gen_dir}")
        add_custom_command(
            OUTPUT  "${_gen_cpp}"
            COMMAND $<TARGET_FILE:Fire2DShaderc> --emit-cpp "${_input}" -o "${_gen_cpp}"
            DEPENDS "${_input}" Fire2DShaderc
            COMMENT "Fire2DShaderc[embed]: ${F2RT_SHADER} -> ${F2RT_SYMBOL}.raytrace.cpp"
            VERBATIM)
        target_sources(${F2RT_TARGET} PRIVATE "${_gen_cpp}")
    elseif(F2RT_MODE STREQUAL "EXTERNAL")
        if(F2RT_OUTPUT_DIR)
            set(_out_dir "${F2RT_OUTPUT_DIR}")
        else()
            set(_out_dir "${CMAKE_CURRENT_BINARY_DIR}/library")
        endif()
        file(MAKE_DIRECTORY "${_out_dir}")
        set(_out_bin "${_out_dir}/${_basename}.frt")
        add_custom_command(
            OUTPUT  "${_out_bin}"
            COMMAND $<TARGET_FILE:Fire2DShaderc> --emit-bin "${_input}" -o "${_out_bin}"
            DEPENDS "${_input}" Fire2DShaderc
            COMMENT "Fire2DShaderc[raytrace]: ${F2RT_SHADER} -> ${_basename}.frt"
            VERBATIM)
        set(_helper "${F2RT_TARGET}_${_basename}_frt")
        add_custom_target(${_helper} DEPENDS "${_out_bin}")
        add_dependencies(${F2RT_TARGET} ${_helper})
        set_property(TARGET ${F2RT_TARGET} APPEND PROPERTY FIRE2D_PACK_DEPS "${_out_bin}")
    else()
        message(FATAL_ERROR "fire2d_add_raytracing_shader: MODE must be EMBED or EXTERNAL (got '${F2RT_MODE}')")
    endif()
endfunction()
