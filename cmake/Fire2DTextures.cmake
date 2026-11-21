# Fire2DTextures.cmake - bake PNG/JPG/TGA/BMP/HDR в .ftex.
#
# Usage (singular, per-file):
#   fire2d_add_texture(TARGET <exe> ASSET <file.png>
#                      [OUTPUT_DIR <dir>]
#                      [REL_DIR <subdir>]        # relative dir внутри cooked-dir
#                      [MIPMAPS] [SRGB] [PREMUL]
#                      [FILTER <nearest|linear>] # bake filter choice в .ftex header
#                      [COMPRESSION <auto|none|bc7|bc6h>]   # default auto
#                      [QUALITY <fast|normal|slow>])        # перебор BC7, default normal
#
# Usage (bulk, scan SOURCE_DIR):
#   fire2d_add_textures(TARGET     <exe-target>
#                       SOURCE_DIR <dir>
#                       [OUTPUT_DIR <cooked-dir>]
#                       [MIPMAPS] [SRGB] [PREMUL]
#                       [FILTER <nearest|linear>] # применяется ко ВСЕМ текстурам;
#                                                 # per-file override - через
#                                                 # fire2d_add_assets + .meta
#                       [COMPRESSION <...>] [QUALITY <...>]
#                       [EXTENSIONS .png .jpg]    # default: png/jpg/jpeg/tga/bmp/hdr
#                       [EXCLUDE <regex>])
#
# Сжатие (блоки GPU, IO::BlockCompression) - под целевую платформу
# (fire2d_target_platform): auto = windows / linux - BC7 (HDR-исходник .hdr -
# BC6H), web / android - без сжатия (ASTC - позже); без сжатия всегда R8,
# filter nearest (пиксель-арт) и картинки со сторонами не кратными 4. Порядок
# строк блоков - под основной бэкенд (fire2d_target_rows_bottom_up). Решает
# Fire2DTexc (знает размер картинки): CMake передаёт ему платформу.
#
# Сканит SOURCE_DIR на configure-step, для каждого matching файла
# регистрирует custom_command: Fire2DTexc.exe <src> → <cooked>/<relpath>.ftex.
# Custom target <TARGET>_Textures зависит от всех .ftex'ов и attached
# к <TARGET> через add_dependencies.
#
# Можно звать НЕСКОЛЬКО раз для одного TARGET (разные SOURCE_DIR - например,
# выход редактора уровней и собственные текстуры игры): ключ = relpath от
# СВОЕГО SOURCE_DIR. Helper-target первого вызова - <TARGET>_Textures,
# следующих - <TARGET>_Textures2, _Textures3, ...
#
# Затем fire2d_add_pack(SOURCES SOURCE_DIR cooked-dir) подхватит .ftex
# из cooked-dir и упакует в .fres (с автоматическим STRIP_EXT .ftex).

# Per-file texture cooker. Используется fire2d_add_assets (через .meta override
# на конкретные файлы) и game-кодом для нестандартных одиночных текстур.
# Аргументы сжатия Fire2DTexc: --compression <c> --platform <p> [--quality q] [--flip-y].
function(_fire2d_texture_compression_args OUT COMPRESSION QUALITY)
    if(NOT COMPRESSION)
        set(COMPRESSION auto)
    endif()
    string(TOLOWER "${COMPRESSION}" COMPRESSION)
    if(NOT COMPRESSION MATCHES "^(auto|none|bc7|bc6h)$")
        message(FATAL_ERROR "fire2d_add_texture: COMPRESSION '${COMPRESSION}' - ожидается auto | none | bc7 | bc6h")
    endif()
    fire2d_target_platform(_plat)
    set(_args --compression ${COMPRESSION} --platform ${_plat})
    if(QUALITY)
        string(TOLOWER "${QUALITY}" QUALITY)
        if(NOT QUALITY MATCHES "^(fast|normal|slow)$")
            message(FATAL_ERROR "fire2d_add_texture: QUALITY '${QUALITY}' - ожидается fast | normal | slow")
        endif()
        list(APPEND _args --quality ${QUALITY})
    endif()
    fire2d_target_rows_bottom_up(_bottomUp)
    if(_bottomUp)
        list(APPEND _args --flip-y)   # только сжатым блокам; пиксели остаются сверху вниз
    endif()
    set(${OUT} ${_args} PARENT_SCOPE)
endfunction()

function(fire2d_add_texture)
    set(_opts MIPMAPS SRGB PREMUL)
    set(_one TARGET ASSET OUTPUT_DIR REL_DIR FILTER COMPRESSION QUALITY)
    cmake_parse_arguments(FT "${_opts}" "${_one}" "" ${ARGN})

    if(NOT FT_TARGET OR NOT FT_ASSET)
        message(FATAL_ERROR "fire2d_add_texture: TARGET и ASSET обязательны")
    endif()
    if(NOT TARGET Fire2DTexc)
        message(FATAL_ERROR
            "fire2d_add_texture: Fire2DTexc недоступен (FIRE2D_BUILD_TOOLS=OFF?).")
    endif()

    if(NOT IS_ABSOLUTE "${FT_ASSET}")
        set(FT_ASSET "${CMAKE_CURRENT_SOURCE_DIR}/${FT_ASSET}")
    endif()
    if(NOT FT_OUTPUT_DIR)
        set(FT_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/library")
    elseif(NOT IS_ABSOLUTE "${FT_OUTPUT_DIR}")
        set(FT_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/${FT_OUTPUT_DIR}")
    endif()

    # Bidirectional dedup: skip если файл уже cook'нут (см. Fire2DAssets.cmake).
    _fire2d_check_already_registered(${FT_TARGET} "${FT_ASSET}" _already)
    if(_already)
        return()
    endif()

    get_filename_component(_stem "${FT_ASSET}" NAME_WE)
    if(FT_REL_DIR)
        set(_out "${FT_OUTPUT_DIR}/${FT_REL_DIR}/${_stem}.ftex")
    else()
        set(_out "${FT_OUTPUT_DIR}/${_stem}.ftex")
    endif()

    set(_extra)
    if(FT_FILTER)
        # Нормализуем case - Fire2DTexc принимает только lowercase
        # (nearest|linear). Юзер мог написать FILTER Nearest в CMakeLists.
        string(TOLOWER "${FT_FILTER}" FT_FILTER)
        list(APPEND _extra "--filter" "${FT_FILTER}")
    endif()
    if(FT_MIPMAPS)
        list(APPEND _extra "--mipmaps")
    endif()
    if(FT_SRGB)
        list(APPEND _extra "--srgb")
    endif()
    if(FT_PREMUL)
        list(APPEND _extra "--premul")
    endif()
    _fire2d_texture_compression_args(_compress "${FT_COMPRESSION}" "${FT_QUALITY}")
    list(APPEND _extra ${_compress})

    add_custom_command(
        OUTPUT  "${_out}"
        COMMAND $<TARGET_FILE:Fire2DTexc>
                --input "${FT_ASSET}" --output "${_out}" ${_extra}
        DEPENDS "${FT_ASSET}" Fire2DTexc
        COMMENT "Fire2DTexc: ${_stem}.ftex"
        VERBATIM
    )
    set_property(TARGET ${FT_TARGET} APPEND PROPERTY FIRE2D_PACK_DEPS "${_out}")
    # Регистрируем — fire2d_add_assets skip'ает уже обработанные файлы.
    set_property(TARGET ${FT_TARGET} APPEND
                 PROPERTY FIRE2D_REGISTERED_ASSETS "${FT_ASSET}")
endfunction()

function(fire2d_add_textures)
    set(_opts MIPMAPS SRGB PREMUL)
    set(_one TARGET SOURCE_DIR OUTPUT_DIR EXCLUDE FILTER COMPRESSION QUALITY)
    set(_multi EXTENSIONS)
    cmake_parse_arguments(FT "${_opts}" "${_one}" "${_multi}" ${ARGN})

    if(NOT FT_TARGET OR NOT FT_SOURCE_DIR)
        message(FATAL_ERROR
            "fire2d_add_textures: TARGET и SOURCE_DIR обязательны")
    endif()
    if(NOT TARGET Fire2DTexc)
        message(FATAL_ERROR
            "fire2d_add_textures: Fire2DTexc недоступен (FIRE2D_BUILD_TOOLS=OFF?).")
    endif()

    if(NOT FT_EXTENSIONS)
        set(FT_EXTENSIONS .png .jpg .jpeg .tga .bmp .hdr)
    endif()

    if(NOT IS_ABSOLUTE "${FT_SOURCE_DIR}")
        get_filename_component(FT_SOURCE_DIR "${FT_SOURCE_DIR}" ABSOLUTE
            BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()
    # OUTPUT_DIR default = library/ (см. fire2d_add_font для convention).
    if(NOT FT_OUTPUT_DIR)
        set(FT_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/library")
    elseif(NOT IS_ABSOLUTE "${FT_OUTPUT_DIR}")
        set(FT_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/${FT_OUTPUT_DIR}")
    endif()

    # Build extension glob: *.png;*.jpg;...
    set(_globs)
    foreach(_e IN LISTS FT_EXTENSIONS)
        list(APPEND _globs "${FT_SOURCE_DIR}/*${_e}")
    endforeach()
    file(GLOB_RECURSE _src_files LIST_DIRECTORIES FALSE ${_globs})
    list(SORT _src_files)

    # Bulk variant: один FILTER применяется ко ВСЕМ найденным текстурам.
    # Per-file override - через fire2d_add_assets + sibling .meta (filter <…>).
    set(_extra_args)
    if(FT_FILTER)
        string(TOLOWER "${FT_FILTER}" FT_FILTER)
        list(APPEND _extra_args "--filter" "${FT_FILTER}")
    endif()
    if(FT_MIPMAPS)
        list(APPEND _extra_args "--mipmaps")
    endif()
    if(FT_SRGB)
        list(APPEND _extra_args "--srgb")
    endif()
    if(FT_PREMUL)
        list(APPEND _extra_args "--premul")
    endif()
    _fire2d_texture_compression_args(_compress "${FT_COMPRESSION}" "${FT_QUALITY}")
    list(APPEND _extra_args ${_compress})

    # Снимок уже-cook'нутых файлов для per-file dedup'а внутри loop.
    get_target_property(_registered ${FT_TARGET} FIRE2D_REGISTERED_ASSETS)
    if(NOT _registered)
        set(_registered "")
    endif()

    set(_all_texture_outputs)
    foreach(_src IN LISTS _src_files)
        if(FT_EXCLUDE)
            file(RELATIVE_PATH _rel_for_test "${FT_SOURCE_DIR}" "${_src}")
            if(_rel_for_test MATCHES "${FT_EXCLUDE}")
                continue()
            endif()
        endif()
        # Bidirectional dedup: skip если уже cook'нут другим макросом.
        if("${_src}" IN_LIST _registered)
            continue()
        endif()

        file(RELATIVE_PATH _rel "${FT_SOURCE_DIR}" "${_src}")
        get_filename_component(_relDir "${_rel}" DIRECTORY)
        get_filename_component(_stem   "${_rel}" NAME_WE)
        if(_relDir)
            set(_out "${FT_OUTPUT_DIR}/${_relDir}/${_stem}.ftex")
        else()
            set(_out "${FT_OUTPUT_DIR}/${_stem}.ftex")
        endif()

        add_custom_command(
            OUTPUT  "${_out}"
            COMMAND $<TARGET_FILE:Fire2DTexc>
                    --input "${_src}"
                    --output "${_out}"
                    ${_extra_args}
            DEPENDS "${_src}" Fire2DTexc
            COMMENT "Fire2DTexc: ${_rel} → ${_stem}.ftex"
            VERBATIM
        )
        list(APPEND _all_texture_outputs "${_out}")
        # Регистрируем — fire2d_add_assets skip'ает уже обработанные файлы.
        set_property(TARGET ${FT_TARGET} APPEND
                     PROPERTY FIRE2D_REGISTERED_ASSETS "${_src}")
    endforeach()

    if(_all_texture_outputs)
        # Имя helper-target'а уникально на КАЖДЫЙ вызов: раньше оно было
        # фиксированным, и второй fire2d_add_textures для того же TARGET
        # падал на configure (CMP0002, target уже существует). Первый вызов
        # сохраняет прежнее имя - внешние ссылки на <TARGET>_Textures живы.
        get_property(_calls TARGET ${FT_TARGET} PROPERTY FIRE2D_TEXTURES_CALLS)
        if(NOT _calls)
            set(_calls 0)
        endif()
        math(EXPR _calls "${_calls} + 1")
        set_property(TARGET ${FT_TARGET} PROPERTY FIRE2D_TEXTURES_CALLS ${_calls})
        set(_helper "${FT_TARGET}_Textures")
        if(_calls GREATER 1)
            set(_helper "${FT_TARGET}_Textures${_calls}")
        endif()
        add_custom_target(${_helper} DEPENDS ${_all_texture_outputs})
        add_dependencies(${FT_TARGET} ${_helper})
        set_property(TARGET ${FT_TARGET} APPEND
                     PROPERTY FIRE2D_PACK_DEPS ${_all_texture_outputs})
    endif()
endfunction()
