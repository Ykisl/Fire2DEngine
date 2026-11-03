# Fire2DSounds.cmake - bake WAV/OGG/FLAC/MP3 в .fsnd (Fire2DSoundc).
#
# Usage (singular, per-file):
#   fire2d_add_sound(TARGET <exe> ASSET <file.wav>
#                    [OUTPUT_DIR <dir>]
#                    [REL_DIR <subdir>]                  # relative dir внутри cooked-dir
#                    [CODEC pcm16|qoa|vorbis]            # default: vorbis для .ogg, иначе qoa
#                    [LOAD decompress|compressed|stream] # default: по длительности
#                    [SAMPLE_RATE <Hz>]
#                    [NORMALIZE <dBFS>]                  # пик, напр. -1
#                    [TRIM_DB <dBFS>]                    # порог тишины для TRIM (default -60)
#                    [LOOP_START <sec>] [LOOP_END <sec>] # иначе - из WAV smpl / Ogg LOOPSTART
#                    [MONO] [TRIM] [NO_LOOP])
#
# Usage (bulk, scan SOURCE_DIR):
#   fire2d_add_sounds(TARGET <exe> SOURCE_DIR <dir>
#                     [OUTPUT_DIR <cooked-dir>]
#                     [EXTENSIONS .wav .ogg]             # default: wav/ogg/flac/mp3
#                     [EXCLUDE <regex>]
#                     [те же опции - ко ВСЕМ файлам; per-file override - через
#                      fire2d_add_assets + sibling .meta])
#
# Выход: <cooked>/<rel>/<stem>.fsnd. Default STRIP_EXT в fire2d_add_pack
# включает .fsnd → entry в .fres = "<rel>/<stem>", runtime:
#   Assets::LoadAudioClip("fres://Sfx/Laser");

# Собрать аргументы Fire2DSoundc из распарсенных опций (prefix _P).
function(_fire2d_sound_cli OUTVAR _P)
    set(_args)
    if(${_P}_CODEC)
        string(TOLOWER "${${_P}_CODEC}" _v)
        list(APPEND _args --codec "${_v}")
    endif()
    if(${_P}_LOAD)
        string(TOLOWER "${${_P}_LOAD}" _v)
        list(APPEND _args --load "${_v}")
    endif()
    if(${_P}_SAMPLE_RATE)
        list(APPEND _args --sample-rate "${${_P}_SAMPLE_RATE}")
    endif()
    if(NOT "${${_P}_NORMALIZE}" STREQUAL "")
        list(APPEND _args --normalize "${${_P}_NORMALIZE}")
    endif()
    if(${_P}_TRIM)
        list(APPEND _args --trim)
    endif()
    if(NOT "${${_P}_TRIM_DB}" STREQUAL "")
        list(APPEND _args --trim-db "${${_P}_TRIM_DB}")
    endif()
    if(NOT "${${_P}_LOOP_START}" STREQUAL "")
        list(APPEND _args --loop-start "${${_P}_LOOP_START}")
    endif()
    if(NOT "${${_P}_LOOP_END}" STREQUAL "")
        list(APPEND _args --loop-end "${${_P}_LOOP_END}")
    endif()
    if(${_P}_MONO)
        list(APPEND _args --mono)
    endif()
    if(${_P}_NO_LOOP)
        list(APPEND _args --no-loop)
    endif()
    set(${OUTVAR} "${_args}" PARENT_SCOPE)
endfunction()

# Списки опций - макросом, а не переменной: функции зовутся и из проектов,
# подключивших Fire2D сабмодулем (переменные Fire2D-scope там не видны).
macro(_fire2d_sound_option_lists)
    set(_FIRE2D_SOUND_OPTS MONO TRIM NO_LOOP)
    set(_FIRE2D_SOUND_ONE  CODEC LOAD SAMPLE_RATE NORMALIZE TRIM_DB LOOP_START LOOP_END)
endmacro()

function(fire2d_add_sound)
    _fire2d_sound_option_lists()
    cmake_parse_arguments(FS "${_FIRE2D_SOUND_OPTS}"
                          "TARGET;ASSET;OUTPUT_DIR;REL_DIR;${_FIRE2D_SOUND_ONE}" "" ${ARGN})

    if(NOT FS_TARGET OR NOT FS_ASSET)
        message(FATAL_ERROR "fire2d_add_sound: TARGET и ASSET обязательны")
    endif()
    if(NOT TARGET Fire2DSoundc)
        message(FATAL_ERROR
            "fire2d_add_sound: Fire2DSoundc недоступен (FIRE2D_BUILD_TOOLS=OFF?).")
    endif()

    if(NOT IS_ABSOLUTE "${FS_ASSET}")
        set(FS_ASSET "${CMAKE_CURRENT_SOURCE_DIR}/${FS_ASSET}")
    endif()
    if(NOT FS_OUTPUT_DIR)
        set(FS_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/library")
    elseif(NOT IS_ABSOLUTE "${FS_OUTPUT_DIR}")
        set(FS_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/${FS_OUTPUT_DIR}")
    endif()

    # Bidirectional dedup: skip если файл уже cook'нут (см. Fire2DAssets.cmake).
    _fire2d_check_already_registered(${FS_TARGET} "${FS_ASSET}" _already)
    if(_already)
        return()
    endif()

    get_filename_component(_stem "${FS_ASSET}" NAME_WE)
    if(FS_REL_DIR)
        set(_out "${FS_OUTPUT_DIR}/${FS_REL_DIR}/${_stem}.fsnd")
    else()
        set(_out "${FS_OUTPUT_DIR}/${_stem}.fsnd")
    endif()

    _fire2d_sound_cli(_extra FS)

    add_custom_command(
        OUTPUT  "${_out}"
        COMMAND $<TARGET_FILE:Fire2DSoundc>
                --input "${FS_ASSET}" --output "${_out}" ${_extra}
        DEPENDS "${FS_ASSET}" Fire2DSoundc
        COMMENT "Fire2DSoundc: ${_stem}.fsnd"
        VERBATIM
    )
    # Свой custom target на файл - output попадает в граф даже когда пак не
    # объявлен (тесты/инструменты читают .fsnd напрямую).
    string(MAKE_C_IDENTIFIER "${FS_REL_DIR}_${_stem}" _id)
    set(_helper "${FS_TARGET}_Sound_${_id}")
    add_custom_target(${_helper} DEPENDS "${_out}")
    add_dependencies(${FS_TARGET} ${_helper})

    set_property(TARGET ${FS_TARGET} APPEND PROPERTY FIRE2D_PACK_DEPS "${_out}")
    set_property(TARGET ${FS_TARGET} APPEND
                 PROPERTY FIRE2D_REGISTERED_ASSETS "${FS_ASSET}")
endfunction()

function(fire2d_add_sounds)
    _fire2d_sound_option_lists()
    cmake_parse_arguments(FS "${_FIRE2D_SOUND_OPTS}"
                          "TARGET;SOURCE_DIR;OUTPUT_DIR;EXCLUDE;${_FIRE2D_SOUND_ONE}"
                          "EXTENSIONS" ${ARGN})

    if(NOT FS_TARGET OR NOT FS_SOURCE_DIR)
        message(FATAL_ERROR "fire2d_add_sounds: TARGET и SOURCE_DIR обязательны")
    endif()
    if(NOT FS_EXTENSIONS)
        set(FS_EXTENSIONS .wav .ogg .flac .mp3)
    endif()
    if(NOT IS_ABSOLUTE "${FS_SOURCE_DIR}")
        get_filename_component(FS_SOURCE_DIR "${FS_SOURCE_DIR}" ABSOLUTE
            BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()

    set(_globs)
    foreach(_e IN LISTS FS_EXTENSIONS)
        list(APPEND _globs "${FS_SOURCE_DIR}/*${_e}")
    endforeach()
    file(GLOB_RECURSE _src_files LIST_DIRECTORIES FALSE ${_globs})
    list(SORT _src_files)

    # Общие опции → пробрасываем в singular-вариант.
    set(_fwd)
    foreach(_o IN LISTS _FIRE2D_SOUND_OPTS)
        if(FS_${_o})
            list(APPEND _fwd ${_o})
        endif()
    endforeach()
    foreach(_o IN LISTS _FIRE2D_SOUND_ONE)
        if(NOT "${FS_${_o}}" STREQUAL "")
            list(APPEND _fwd ${_o} "${FS_${_o}}")
        endif()
    endforeach()
    if(FS_OUTPUT_DIR)
        list(APPEND _fwd OUTPUT_DIR "${FS_OUTPUT_DIR}")
    endif()

    foreach(_src IN LISTS _src_files)
        file(RELATIVE_PATH _rel "${FS_SOURCE_DIR}" "${_src}")
        if(FS_EXCLUDE AND _rel MATCHES "${FS_EXCLUDE}")
            continue()
        endif()
        get_filename_component(_rel_dir "${_rel}" DIRECTORY)
        if(_rel_dir)
            fire2d_add_sound(TARGET ${FS_TARGET} ASSET "${_src}" REL_DIR "${_rel_dir}" ${_fwd})
        else()
            fire2d_add_sound(TARGET ${FS_TARGET} ASSET "${_src}" ${_fwd})
        endif()
    endforeach()
endfunction()
