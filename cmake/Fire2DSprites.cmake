# Fire2DSprites.cmake - bake .sprite → .ftex + .fspr пара.
#
# Usage:
#   fire2d_add_sprite(TARGET <exe> ASSET <file.sprite> [OUTPUT_DIR <dir>])
#   fire2d_add_sprites(TARGET <exe>
#                      SOURCE_DIR <dir>            # ищет *.sprite recursively
#                      [OUTPUT_DIR <dir>]
#                      [EXCLUDE <regex>])
#
# Что происходит:
#   - Для каждого <name>.sprite регистрирует custom_command:
#       Fire2DSpritec → <cooked>/<rel>/<name>_image.ftex + <cooked>/<rel>/<name>.fspr
#   - .fspr изнутри хранит texture URI = "<rel>/<name>_image"
#   - Custom target <TARGET>_Sprites в dep-граф TARGET'а
#
# В .fres после default STRIP_EXT (.fspr и .ftex стрипаются):
#   <rel>/<name>          ← .fspr  (метаданные sprite'а)
#   <rel>/<name>_image    ← .ftex
#
# Suffix "_image" защищает от collision'а stem'ов (.fspr и .ftex
# одинаково "<rel>/<name>" → конфликт). Аналог "_atlas" для атласов.
#
# Runtime:
#   Assets::LoadSprite("fres://<rel>/<name>");   // короткий URI
#   // внутри LoadSprite читает texture URI из .fspr → LoadTexture("fres://<rel>/<name>_image")

function(fire2d_add_sprite)
    set(_opts)
    set(_one TARGET ASSET OUTPUT_DIR)
    set(_multi)
    cmake_parse_arguments(FA "${_opts}" "${_one}" "${_multi}" ${ARGN})

    if(NOT FA_TARGET OR NOT FA_ASSET)
        message(FATAL_ERROR "fire2d_add_sprite: TARGET и ASSET обязательны")
    endif()
    if(NOT TARGET Fire2DSpritec)
        message(FATAL_ERROR
            "fire2d_add_sprite: Fire2DSpritec недоступен (FIRE2D_BUILD_TOOLS=OFF?).")
    endif()

    if(NOT IS_ABSOLUTE "${FA_ASSET}")
        set(FA_ASSET "${CMAKE_CURRENT_SOURCE_DIR}/${FA_ASSET}")
    endif()
    if(NOT FA_OUTPUT_DIR)
        set(FA_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/library")
    elseif(NOT IS_ABSOLUTE "${FA_OUTPUT_DIR}")
        set(FA_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/${FA_OUTPUT_DIR}")
    endif()

    # Bidirectional dedup: skip если файл уже cook'нут (см. Fire2DAssets.cmake).
    _fire2d_check_already_registered(${FA_TARGET} "${FA_ASSET}" _already)
    if(_already)
        return()
    endif()

    get_filename_component(_stem "${FA_ASSET}" NAME_WE)
    set(_outTex  "${FA_OUTPUT_DIR}/${_stem}_image.ftex")
    set(_outFspr "${FA_OUTPUT_DIR}/${_stem}.fspr")
    set(_uri     "${_stem}_image")

    add_custom_command(
        OUTPUT  "${_outTex}" "${_outFspr}"
        COMMAND $<TARGET_FILE:Fire2DSpritec>
                --input          "${FA_ASSET}"
                --output-texture "${_outTex}"
                --output-fspr    "${_outFspr}"
                --texture-uri    "${_uri}"
        DEPENDS "${FA_ASSET}" Fire2DSpritec
        COMMENT "Fire2DSpritec: ${_stem}.sprite → ${_stem}_image.ftex + ${_stem}.fspr"
        VERBATIM
    )

    set(_helper "${FA_TARGET}_Sprite_${_stem}")
    add_custom_target(${_helper} DEPENDS "${_outTex}" "${_outFspr}")
    add_dependencies(${FA_TARGET} ${_helper})
    set_property(TARGET ${FA_TARGET} APPEND
                 PROPERTY FIRE2D_PACK_DEPS "${_outTex}" "${_outFspr}")
    # Регистрируем — fire2d_add_assets skip'ает уже обработанные файлы.
    set_property(TARGET ${FA_TARGET} APPEND
                 PROPERTY FIRE2D_REGISTERED_ASSETS "${FA_ASSET}")
endfunction()

function(fire2d_add_sprites)
    set(_opts)
    set(_one TARGET SOURCE_DIR OUTPUT_DIR EXCLUDE)
    set(_multi)
    cmake_parse_arguments(FA "${_opts}" "${_one}" "${_multi}" ${ARGN})

    if(NOT FA_TARGET OR NOT FA_SOURCE_DIR)
        message(FATAL_ERROR
            "fire2d_add_sprites: TARGET и SOURCE_DIR обязательны")
    endif()
    if(NOT TARGET Fire2DSpritec)
        message(FATAL_ERROR
            "fire2d_add_sprites: Fire2DSpritec недоступен (FIRE2D_BUILD_TOOLS=OFF?).")
    endif()

    if(NOT IS_ABSOLUTE "${FA_SOURCE_DIR}")
        get_filename_component(FA_SOURCE_DIR "${FA_SOURCE_DIR}" ABSOLUTE
            BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()
    if(NOT FA_OUTPUT_DIR)
        set(FA_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/library")
    elseif(NOT IS_ABSOLUTE "${FA_OUTPUT_DIR}")
        set(FA_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/${FA_OUTPUT_DIR}")
    endif()

    file(GLOB_RECURSE _decls LIST_DIRECTORIES FALSE "${FA_SOURCE_DIR}/*.sprite")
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
            set(_uri    "${_relDir}/${_stem}_image")
        else()
            set(_subdir "${FA_OUTPUT_DIR}")
            set(_uri    "${_stem}_image")
        endif()

        set(_outTex  "${_subdir}/${_stem}_image.ftex")
        set(_outFspr "${_subdir}/${_stem}.fspr")

        add_custom_command(
            OUTPUT  "${_outTex}" "${_outFspr}"
            COMMAND $<TARGET_FILE:Fire2DSpritec>
                    --input          "${_decl}"
                    --output-texture "${_outTex}"
                    --output-fspr    "${_outFspr}"
                    --texture-uri    "${_uri}"
            DEPENDS "${_decl}" Fire2DSpritec
            COMMENT "Fire2DSpritec: ${_rel} → ${_stem}_image.ftex + ${_stem}.fspr"
            VERBATIM
        )
        list(APPEND _all_outputs "${_outTex}" "${_outFspr}")
        # Регистрируем — fire2d_add_assets skip'ает уже обработанные файлы.
        set_property(TARGET ${FA_TARGET} APPEND
                     PROPERTY FIRE2D_REGISTERED_ASSETS "${_decl}")
    endforeach()

    if(_all_outputs)
        set(_helper "${FA_TARGET}_Sprites")
        add_custom_target(${_helper} DEPENDS ${_all_outputs})
        add_dependencies(${FA_TARGET} ${_helper})
        set_property(TARGET ${FA_TARGET} APPEND
                     PROPERTY FIRE2D_PACK_DEPS ${_all_outputs})
    endif()
endfunction()
