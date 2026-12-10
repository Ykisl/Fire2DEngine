# fire2d_add_pack - паковка assets → <Target>.fres рядом с .exe.
#
# Usage:
#   fire2d_add_pack(TARGET <exe-target>
#                   [SOURCES <dir> [<dir> ...]]  # default: library/
#                   [OUTPUT <path>]              # default: <exeName>.fres
#                   [NAME <logical>]             # default "assets"
#                   [EXTERNAL]                   # положить .fpck рядом отдельно
#                   [EXCLUDE_EXT <.ext> ...]     # исключить расширения
#                   [STRIP_EXT   <.ext> ...])    # хранить без расширения
#
# Convention: если SOURCES не указан - пакуется per-target `library/` папка
# (по умолчанию туда пишут fire2d_add_<font/textures/shader/manifest/...>).
# Все эти helpers ещё и публикуют свои output-файлы через target property
# FIRE2D_PACK_DEPS - fire2d_add_pack читает её и добавляет в DEPENDS,
# гарантируя что cooked-артефакты будут готовы ДО Pack'а (ninja-ordering).
#
# По умолчанию STRIP_EXT включает все Fire2D cooked-форматы (`.fnt`,
# `.ftex`, `.fam`, `.fsa`, `.fgs`, `.fspr`, `.fsnd`, `.fmesh`) - они попадают в .fres как
# extension-less имена (Unity-style). В runtime код пишет `fres://SegoeUI`,
# не `fres://SegoeUI.fnt`. Пользователь может расширить через STRIP_EXT.
#
# Что происходит:
#   1. Регистрируется custom command: Fire2DPackc.exe собирает .fres из
#      SOURCES в OUTPUT.
#   2. .fres пересобирается если изменился любой файл в SOURCES (GLOB на
#      configure-step) ИЛИ любой файл из FIRE2D_PACK_DEPS (явные пути) ИЛИ
#      сам список входов (ассет удалён / добавлен).
#   3. .fres declared как dependency exe-target'а - собирается перед ним.
#   4. Удалённый ассет уходит из .fres: выходы, которые конвейер
#      регистрировал прошлой конфигурацией (FIRE2D_PACK_DEPS), а теперь нет,
#      стираются из library/ - иначе сканирование папки запаковало бы их.

# Записать строки в файл, только если содержимое другое: время файла меняется
# ровно при смене списка (вход custom command'а - "список изменился").
function(_fire2d_write_lines_if_changed _path)
    list(JOIN ARGN "\n" _content)
    set(_old "")
    if(EXISTS "${_path}")
        file(READ "${_path}" _old)
    endif()
    if(NOT _old STREQUAL _content)
        file(WRITE "${_path}" "${_content}")
    endif()
endfunction()

function(fire2d_add_pack)
    set(_opts EXTERNAL)
    set(_one  TARGET OUTPUT NAME)
    set(_multi SOURCES EXCLUDE_EXT STRIP_EXT)
    cmake_parse_arguments(FP "${_opts}" "${_one}" "${_multi}" ${ARGN})

    if(NOT FP_TARGET)
        message(FATAL_ERROR "fire2d_add_pack: TARGET required")
    endif()

    # Default strip-ext: cooked artefacts хранятся в .fres без расширения.
    # Пользователь может расширить через STRIP_EXT.
    list(APPEND FP_STRIP_EXT .fnt .ftex .fam .fsa .fgs .fspr .fsnd .fmesh .frt)
    list(REMOVE_DUPLICATES FP_STRIP_EXT)

    # Default exclude-ext: Fire2D source-форматы НИКОГДА не должны попадать в
    # .fres (cooked артефакты их заменяют). Safety net: если разработчик
    # положил .shader/.font/etc в SOURCES dir, pack их отбросит.
    #
    # ИСКЛЮЧЕНИЕ: если на target вызван fire2d_add_assets - skip default
    # exclude. Assets-pipeline уже отфильтровал source-файлы (либо cook'нул в
    # library/, либо raw-copy'нул, либо skip'нул через .meta). Default exclude
    # в этом случае избыточен и блокировал бы raw-режим для .shader/.font.
    # Пользователь всё ещё может pass'ить explicit EXCLUDE_EXT - они работают
    # независимо от safety net.
    set(_assets_handled "")
    if(TARGET ${FP_TARGET})
        get_target_property(_assets_handled ${FP_TARGET} FIRE2D_ASSETS_HANDLED)
    endif()
    # Explicit STREQUAL "ON" check - не truthy. Защита от случайного 'OFF'
    # значения (которое в truthy-семантике зашло бы как TRUE и пропустило
    # safety net).
    if(NOT "${_assets_handled}" STREQUAL "ON")
        list(APPEND FP_EXCLUDE_EXT
            .shader .raytrace .font .spriteatlas .sprite .manifest .projectsettings .meta
            .png .jpg .jpeg .tga .bmp .hdr
            .wav .ogg .flac .mp3
            .gltf .glb .fbx .obj .mtl)
    endif()
    list(REMOVE_DUPLICATES FP_EXCLUDE_EXT)
    # Default SOURCES = per-target library/. fire2d_add_<X> по умолчанию
    # пишут туда, и FIRE2D_PACK_DEPS добавит правильный build-ordering.
    if(NOT FP_SOURCES)
        set(FP_SOURCES "${CMAKE_CURRENT_BINARY_DIR}/library")
    endif()
    if(NOT TARGET Fire2DPackc)
        message(FATAL_ERROR
            "fire2d_add_pack: Fire2DPackc target not found "
            "(включи FIRE2D_BUILD_TOOLS=ON)")
    endif()

    # OUTPUT по умолчанию = <target runtime dir>/<output name>.fres
    # (_fire2d_runtime_dir: per-target RUNTIME_OUTPUT_DIRECTORY, иначе global
    # CMAKE_RUNTIME_OUTPUT_DIRECTORY, иначе BINARY_DIR target'а). Так .fres
    # всегда оказывается ровно там же где .exe.
    if(NOT FP_OUTPUT)
        if(NOT TARGET ${FP_TARGET})
            message(FATAL_ERROR
                "fire2d_add_pack: TARGET ${FP_TARGET} не объявлен. "
                "Вызывай fire2d_add_pack ПОСЛЕ add_executable.")
        endif()
        get_target_property(_out_name ${FP_TARGET} OUTPUT_NAME)
        if(NOT _out_name)
            set(_out_name "${FP_TARGET}")
        endif()
        _fire2d_runtime_dir(${FP_TARGET} _out_dir)
        set(FP_OUTPUT "${_out_dir}/${_out_name}.fres")
    endif()

    if(NOT FP_NAME)
        set(FP_NAME "assets")
    endif()

    # --- CLI флаги ---
    set(_cli "--output" "${FP_OUTPUT}" "--name" "${FP_NAME}")
    foreach(_src IN LISTS FP_SOURCES)
        # Нормализуем к абсолютному пути относительно CMAKE_CURRENT_SOURCE_DIR.
        if(NOT IS_ABSOLUTE "${_src}")
            get_filename_component(_src "${_src}" ABSOLUTE
                BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
        endif()
        list(APPEND _cli "--input" "${_src}")
    endforeach()
    if(FP_EXTERNAL)
        list(APPEND _cli "--external")
    endif()
    foreach(_ex IN LISTS FP_EXCLUDE_EXT)
        list(APPEND _cli "--exclude-ext" "${_ex}")
    endforeach()
    foreach(_st IN LISTS FP_STRIP_EXT)
        list(APPEND _cli "--strip-ext" "${_st}")
    endforeach()

    # --- Удалённые ассеты ---
    # Выход, который прошлая конфигурация регистрировала, а эта нет (исходник
    # удалён, переименован, pack skip), стирается: library/ пакуется
    # сканированием папки. Трогаются только файлы из FIRE2D_PACK_DEPS - то,
    # что создал сам конвейер. До GLOB'а ниже - он не должен их увидеть.
    get_target_property(_pack_extra_deps ${FP_TARGET} FIRE2D_PACK_DEPS)
    if(NOT _pack_extra_deps)
        set(_pack_extra_deps "")
    endif()
    set(_state_dir "${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/fire2d_pack_${FP_TARGET}")
    if(EXISTS "${_state_dir}/outputs.txt")
        file(STRINGS "${_state_dir}/outputs.txt" _previous_outputs)
        foreach(_old IN LISTS _previous_outputs)
            if(NOT _old IN_LIST _pack_extra_deps AND EXISTS "${_old}")
                file(REMOVE "${_old}")
                message(STATUS "fire2d_add_pack(${FP_TARGET}): removed stale ${_old}")
            endif()
        endforeach()
    endif()
    _fire2d_write_lines_if_changed("${_state_dir}/outputs.txt" ${_pack_extra_deps})

    # --- Файловые зависимости ---
    # 1. GLOB по SOURCES (configure-step) - для static-source файлов
    #    (raw assets/, etc). CMake пересоберёт .fres при их изменении.
    #    Добавление новых файлов требует cmake reconfigure.
    # 2. FIRE2D_PACK_DEPS target property - явные пути cooked-артефактов
    #    от fire2d_add_<font/textures/shader/manifest/...>. Это gen-файлы,
    #    их нет на configure-step, поэтому GLOB их не видит. Property
    #    гарантирует и build-ordering, и rebuild при изменении.
    set(_deps)
    foreach(_src IN LISTS FP_SOURCES)
        if(NOT IS_ABSOLUTE "${_src}")
            get_filename_component(_src "${_src}" ABSOLUTE
                BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
        endif()
        if(EXISTS "${_src}")
            file(GLOB_RECURSE _files
                LIST_DIRECTORIES FALSE
                "${_src}/*")
            list(APPEND _deps ${_files})
        endif()
    endforeach()

    list(APPEND _deps ${_pack_extra_deps})
    list(REMOVE_DUPLICATES _deps)
    list(SORT _deps)
    # 3. Сам список входов: пропавший вход ninja пересборкой не считает (нечему
    #    стать новее .fres) - файл списка меняется и становится новее.
    set(_inputs_file "${_state_dir}/inputs.txt")
    _fire2d_write_lines_if_changed("${_inputs_file}" ${_deps})

    add_custom_command(
        OUTPUT  "${FP_OUTPUT}"
        COMMAND $<TARGET_FILE:Fire2DPackc> ${_cli}
        DEPENDS Fire2DPackc ${_deps} "${_inputs_file}"
        COMMENT "Fire2DPackc → ${FP_OUTPUT}"
        VERBATIM
    )

    # Custom target - чтобы fres-генерация попала в dependency-граф exe.
    set(_pack_target "${FP_TARGET}_Pack")
    add_custom_target(${_pack_target} ALL DEPENDS "${FP_OUTPUT}")
    add_dependencies(${FP_TARGET} ${_pack_target})
    set_property(TARGET ${FP_TARGET} PROPERTY FIRE2D_PACK_OUTPUT "${FP_OUTPUT}")
endfunction()
