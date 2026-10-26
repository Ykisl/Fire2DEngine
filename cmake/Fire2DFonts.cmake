# Fire2DFonts.cmake - интеграция .font → .fnt offline bake'а.
#
# Использование:
#
#   fire2d_add_font(TARGET <name> ASSET path/to/asset.font)
#
# Где `asset.font` - текстовый файл-декларация (см. tools/Fire2DFontc для
# полного синтаксиса):
#
#   font "SegoeUI" {
#       source     "C:/Windows/Fonts/segoeui.ttf"   // относительный или абсолютный
#       pixel_size 64
#       atlas      2048
#       glyphs {
#           range 32 126
#           range 0x0400 0x04FF
#           chars "→←АБВ"
#       }
#   }
#
# Tool Fire2DFontc.exe запускается при билде, читает .font, пёкёт атлас
# stb_truetype'ом и пишет результат в `<basename>.fnt` рядом с .exe.
# В runtime:
#
#   auto font = Assets::LoadFont("<basename>.fnt");
#
# Output basename = stem файла asset (NAME_WE). Поле `font "Name"` внутри
# asset - informational (не используется для имени файла).

function(fire2d_add_font)
    set(options)
    set(oneValueArgs TARGET ASSET OUTPUT_DIR)
    set(multiValueArgs)
    cmake_parse_arguments(F2DF "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    if(NOT F2DF_TARGET OR NOT F2DF_ASSET)
        message(FATAL_ERROR "fire2d_add_font: TARGET и ASSET обязательны")
    endif()
    if(NOT TARGET Fire2DFontc)
        message(FATAL_ERROR
            "fire2d_add_font: Fire2DFontc недоступен (FIRE2D_BUILD_TOOLS=OFF?).")
    endif()

    if(IS_ABSOLUTE "${F2DF_ASSET}")
        set(_asset "${F2DF_ASSET}")
    else()
        set(_asset "${CMAKE_CURRENT_SOURCE_DIR}/${F2DF_ASSET}")
    endif()

    # Bidirectional dedup: skip если файл уже cook'нут (см. Fire2DAssets.cmake).
    _fire2d_check_already_registered(${F2DF_TARGET} "${_asset}" _already)
    if(_already)
        return()
    endif()

    # Регистрируем — fire2d_add_assets skip'ает уже обработанные файлы.
    set_property(TARGET ${F2DF_TARGET} APPEND
                 PROPERTY FIRE2D_REGISTERED_ASSETS "${_asset}")

    get_filename_component(_basename "${_asset}" NAME_WE)
    # OUTPUT_DIR: по умолчанию per-target `library/` - стандартная
    # convention для cooked-assets. fire2d_add_pack автоматически читает
    # оттуда и FIRE2D_PACK_DEPS picks up все .fnt без явных SOURCES.
    # Передавай OUTPUT_DIR <abs-path> только если хочешь другое место
    # (например, прямо рядом с .exe для loose-file deployment).
    if(F2DF_OUTPUT_DIR)
        set(_out_dir "${F2DF_OUTPUT_DIR}")
    else()
        set(_out_dir "${CMAKE_CURRENT_BINARY_DIR}/library")
    endif()
    set(_out "${_out_dir}/${_basename}.fnt")

    add_custom_command(
        OUTPUT  "${_out}"
        COMMAND $<TARGET_FILE:Fire2DFontc>
                --asset  "${_asset}"
                --output "${_out}"
        DEPENDS "${_asset}" Fire2DFontc
        COMMENT "Fire2DFontc: ${F2DF_ASSET} → ${_basename}.fnt"
        VERBATIM
    )
    set(_helper "${F2DF_TARGET}_${_basename}_fnt")
    add_custom_target(${_helper} DEPENDS "${_out}")
    add_dependencies(${F2DF_TARGET} ${_helper})
    set_property(TARGET ${F2DF_TARGET} APPEND
                 PROPERTY FIRE2D_PACK_DEPS "${_out}")
endfunction()
