# Fire2DSpriteAtlases.cmake - bake .spriteatlas → .fsa + _atlas.ftex пара.
#
# Usage:
#   fire2d_add_spriteatlases(TARGET     <exe-target>
#                            SOURCE_DIR <dir>           # ищет *.spriteatlas
#                            OUTPUT_DIR <cooked-dir>
#                            [EXCLUDE <regex>])
#
# Что происходит:
#   - GLOB_RECURSE по SOURCE_DIR/*.spriteatlas
#   - Для каждого <name>.spriteatlas регистрирует custom_command:
#       Fire2DAtlasc → <cooked>/<rel>/<name>.fsa + <cooked>/<rel>/<name>_atlas.ftex
#   - texture-uri = "<rel-stem>_atlas" (после STRIP_EXT .ftex в .fres
#     этот стем и попадает; .fsa изнутри ссылается на него)
#   - Custom target <TARGET>_SpriteAtlases в dep-граф TARGET'а
#
# Затем fire2d_add_pack по умолчанию STRIP_EXT .ftex .fnt .fam .fsa →
# entry в .fres называется <rel-stem> (для .fsa) и <rel-stem>_atlas (для
# texture). Runtime: Assets::LoadSpriteAtlas("fres://<rel-stem>").

function(fire2d_add_spriteatlases)
    set(_opts)
    set(_one TARGET SOURCE_DIR OUTPUT_DIR EXCLUDE)
    set(_multi)
    cmake_parse_arguments(FA "${_opts}" "${_one}" "${_multi}" ${ARGN})

    if(NOT FA_TARGET OR NOT FA_SOURCE_DIR)
        message(FATAL_ERROR
            "fire2d_add_spriteatlases: TARGET и SOURCE_DIR обязательны")
    endif()
    if(NOT TARGET Fire2DAtlasc)
        message(FATAL_ERROR
            "fire2d_add_spriteatlases: Fire2DAtlasc недоступен (FIRE2D_BUILD_TOOLS=OFF?).")
    endif()

    if(NOT IS_ABSOLUTE "${FA_SOURCE_DIR}")
        get_filename_component(FA_SOURCE_DIR "${FA_SOURCE_DIR}" ABSOLUTE
            BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()
    # OUTPUT_DIR default = library/ (см. fire2d_add_font для convention).
    if(NOT FA_OUTPUT_DIR)
        set(FA_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/library")
    elseif(NOT IS_ABSOLUTE "${FA_OUTPUT_DIR}")
        set(FA_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/${FA_OUTPUT_DIR}")
    endif()

    file(GLOB_RECURSE _decls LIST_DIRECTORIES FALSE
        "${FA_SOURCE_DIR}/*.spriteatlas")
    list(SORT _decls)

    # Снимок уже-cook'нутых файлов для per-file dedup'а в loop.
    get_target_property(_registered ${FA_TARGET} FIRE2D_REGISTERED_ASSETS)
    if(NOT _registered)
        set(_registered "")
    endif()

    set(_all_outputs)
    foreach(_decl IN LISTS _decls)
        if(FA_EXCLUDE)
            file(RELATIVE_PATH _rel_for_test "${FA_SOURCE_DIR}" "${_decl}")
            if(_rel_for_test MATCHES "${FA_EXCLUDE}")
                continue()
            endif()
        endif()
        # Bidirectional dedup: skip если уже cook'нут другим макросом.
        if("${_decl}" IN_LIST _registered)
            continue()
        endif()
        file(RELATIVE_PATH _rel "${FA_SOURCE_DIR}" "${_decl}")
        get_filename_component(_relDir "${_rel}" DIRECTORY)
        get_filename_component(_stem   "${_rel}" NAME_WE)

        if(_relDir)
            set(_subdir "${FA_OUTPUT_DIR}/${_relDir}")
            set(_uri_stem "${_relDir}/${_stem}_atlas")
        else()
            set(_subdir "${FA_OUTPUT_DIR}")
            set(_uri_stem "${_stem}_atlas")
        endif()

        set(_outFsa "${_subdir}/${_stem}.fsa")
        set(_outTex "${_subdir}/${_stem}_atlas.ftex")
        # depfile: картинки (sprite-файлы, source-кадры, image-лист) и папки
        # source - перерисованный/добавленный кадр перекукивает атлас.
        string(MAKE_C_IDENTIFIER "${_rel}" _depId)
        set(_dep "${CMAKE_CURRENT_BINARY_DIR}/fire2d_depfiles/${FA_TARGET}_Atlas_${_depId}.d")

        add_custom_command(
            OUTPUT  "${_outFsa}" "${_outTex}"
            COMMAND $<TARGET_FILE:Fire2DAtlasc>
                    --input          "${_decl}"
                    --output-fsa     "${_outFsa}"
                    --output-texture "${_outTex}"
                    --texture-uri    "${_uri_stem}"
                    --depfile        "${_dep}"
            DEPENDS "${_decl}" Fire2DAtlasc
            DEPFILE "${_dep}"
            COMMENT "Fire2DAtlasc: ${_rel} → ${_stem}.fsa + ${_stem}_atlas.ftex"
            VERBATIM
        )
        list(APPEND _all_outputs "${_outFsa}" "${_outTex}")
        # Регистрируем — fire2d_add_assets skip'ает уже обработанные файлы.
        set_property(TARGET ${FA_TARGET} APPEND
                     PROPERTY FIRE2D_REGISTERED_ASSETS "${_decl}")
    endforeach()

    if(_all_outputs)
        # Повторный вызов для того же target'а (другая папка атласов) - своя
        # helper-цель со свободным именем.
        set(_helper "${FA_TARGET}_SpriteAtlases")
        set(_n 2)
        while(TARGET ${_helper})
            set(_helper "${FA_TARGET}_SpriteAtlases${_n}")
            math(EXPR _n "${_n} + 1")
        endwhile()
        add_custom_target(${_helper} DEPENDS ${_all_outputs})
        add_dependencies(${FA_TARGET} ${_helper})
        set_property(TARGET ${FA_TARGET} APPEND
                     PROPERTY FIRE2D_PACK_DEPS ${_all_outputs})
    endif()
endfunction()
