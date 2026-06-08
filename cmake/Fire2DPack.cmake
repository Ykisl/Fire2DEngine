# fire2d_add_pack — паковка assets → <Target>.fres рядом с .exe.
#
# Usage:
#   fire2d_add_pack(TARGET <exe-target>
#                   [SOURCES <dir> [<dir> ...]]  # default: Library/
#                   [OUTPUT <path>]              # default: <exeName>.fres
#                   [NAME <logical>]             # default "assets"
#                   [EXTERNAL]                   # положить .fpck рядом отдельно
#                   [EXCLUDE_EXT <.ext> ...]     # исключить расширения
#                   [STRIP_EXT   <.ext> ...])    # хранить без расширения
#
# Convention: если SOURCES не указан — пакуется per-target `Library/` папка
# (по умолчанию туда пишут fire2d_add_<font/textures/shader/manifest/...>).
# Все эти helpers ещё и публикуют свои output-файлы через target property
# FIRE2D_PACK_DEPS — fire2d_add_pack читает её и добавляет в DEPENDS,
# гарантируя что cooked-артефакты будут готовы ДО Pack'а (ninja-ordering).
#
# По умолчанию STRIP_EXT включает все Fire2D cooked-форматы (`.fnt`,
# `.texture`, `.fam`, `.fsa`, `.fgs`, `.fspr`) — они попадают в .fres как
# extension-less имена (Unity-style). В runtime код пишет `fres://SegoeUI`,
# не `fres://SegoeUI.fnt`. Пользователь может расширить через STRIP_EXT.
#
# Что происходит:
#   1. Регистрируется custom command: Fire2DPackc.exe собирает .fres из
#      SOURCES в OUTPUT.
#   2. .fres пересобирается если изменился любой файл в SOURCES (GLOB на
#      configure-step) ИЛИ любой файл из FIRE2D_PACK_DEPS (явные пути).
#   3. .fres declared как dependency exe-target'а — собирается перед ним.

function(fire2d_add_pack)
    set(_opts EXTERNAL)
    set(_one  TARGET OUTPUT NAME)
    set(_multi SOURCES EXCLUDE_EXT STRIP_EXT)
    cmake_parse_arguments(FP "${_opts}" "${_one}" "${_multi}" ${ARGN})

    # Default strip-ext: cooked artefacts хранятся в .fres без расширения.
    # Пользователь может расширить через STRIP_EXT.
    list(APPEND FP_STRIP_EXT .fnt .texture .fam .fsa .fgs .fspr)
    list(REMOVE_DUPLICATES FP_STRIP_EXT)

    if(NOT FP_TARGET)
        message(FATAL_ERROR "fire2d_add_pack: TARGET required")
    endif()
    # Default SOURCES = per-target Library/. fire2d_add_<X> по умолчанию
    # пишут туда, и FIRE2D_PACK_DEPS добавит правильный build-ordering.
    if(NOT FP_SOURCES)
        set(FP_SOURCES "${CMAKE_CURRENT_BINARY_DIR}/Library")
    endif()
    if(NOT TARGET Fire2DPackc)
        message(FATAL_ERROR
            "fire2d_add_pack: Fire2DPackc target not found "
            "(включи FIRE2D_BUILD_TOOLS=ON)")
    endif()

    # OUTPUT по умолчанию = <target runtime dir>/<output name>.fres.
    # Берём per-target RUNTIME_OUTPUT_DIRECTORY если задан (fire2d_setup_target
    # ставит per-target subdir), иначе global CMAKE_RUNTIME_OUTPUT_DIRECTORY.
    # Так .fres всегда оказывается ровно там же где .exe.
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
        get_target_property(_out_dir ${FP_TARGET} RUNTIME_OUTPUT_DIRECTORY)
        if(NOT _out_dir)
            set(_out_dir "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
        endif()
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

    # --- Файловые зависимости ---
    # 1. GLOB по SOURCES (configure-step) — для static-source файлов
    #    (raw assets/, etc). CMake пересоберёт .fres при их изменении.
    #    Добавление новых файлов требует cmake reconfigure.
    # 2. FIRE2D_PACK_DEPS target property — явные пути cooked-артефактов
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

    get_target_property(_pack_extra_deps ${FP_TARGET} FIRE2D_PACK_DEPS)
    if(_pack_extra_deps)
        list(APPEND _deps ${_pack_extra_deps})
    endif()

    add_custom_command(
        OUTPUT  "${FP_OUTPUT}"
        COMMAND $<TARGET_FILE:Fire2DPackc> ${_cli}
        DEPENDS Fire2DPackc ${_deps}
        COMMENT "Fire2DPackc → ${FP_OUTPUT}"
        VERBATIM
    )

    # Custom target — чтобы fres-генерация попала в dependency-граф exe.
    set(_pack_target "${FP_TARGET}_Pack")
    add_custom_target(${_pack_target} ALL DEPENDS "${FP_OUTPUT}")
    add_dependencies(${FP_TARGET} ${_pack_target})
endfunction()
