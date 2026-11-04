# Fire2DFonts.cmake - интеграция .font → .fnt offline bake'а (Fire2DFontc).
#
# Использование:
#
#   fire2d_add_font(TARGET <name> ASSET path/to/asset.font
#                   [OUTPUT_DIR <dir>]       # default: <binary>/library
#                   [REL_DIR <subdir>])      # подпапка в OUTPUT_DIR (ключ .fres)
#
# `asset.font` - текстовая декларация, первая строка - тип шрифта:
#
#   font "UI"    { type sdf  source "fonts/Inter.ttf"  pixel_size 48
#                  glyphs { range 32 126  range 0x0400 0x045F } }
#   font "Pixel" { type bitmap  sheet "pixel_font.png" { grid 6 8  chars "ABC..." }
#                  baseline 7  case_fallback true }
#   font "Fancy" { type bitmap  bmfont "fancy.fnt" }   // BMFont / Hiero / Littera (text)
#   font "Hud"   { type bitmap                          // гибрид: глифы из атласа спрайтов
#                  atlas "HudSprites.spriteatlas" { grid 6 8  chars "0123456789" }   // без копии
#                  glyph "★" image "star.png" }         // + отдельная картинка (в свой атлас)
#
# Полный синтаксис - CLAUDE.md, секция "Шрифты и текст".
#
# Выход: <OUTPUT_DIR>/<REL_DIR>/<stem>.fnt. Default STRIP_EXT пака включает .fnt,
# runtime: Assets::LoadFont("fres://<REL_DIR>/<stem>").
#
# depfile: тул пишет прочитанные файлы (TTF, листы, картинки, BMFont и его
# страницы, атласы спрайтов и их картинки) -
# правка любого из них перекукивает шрифт.

function(fire2d_add_font)
    set(options)
    set(oneValueArgs TARGET ASSET OUTPUT_DIR REL_DIR)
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
    if(F2DF_OUTPUT_DIR)
        set(_out_dir "${F2DF_OUTPUT_DIR}")
    else()
        set(_out_dir "${CMAKE_CURRENT_BINARY_DIR}/library")
    endif()
    if(F2DF_REL_DIR)
        set(_out_dir "${_out_dir}/${F2DF_REL_DIR}")
    endif()
    set(_out "${_out_dir}/${_basename}.fnt")
    string(MAKE_C_IDENTIFIER "${F2DF_REL_DIR}_${_basename}" _id)
    set(_dep "${CMAKE_CURRENT_BINARY_DIR}/fire2d_depfiles/${F2DF_TARGET}_Font_${_id}.d")

    add_custom_command(
        OUTPUT  "${_out}"
        COMMAND $<TARGET_FILE:Fire2DFontc>
                --asset   "${_asset}"
                --output  "${_out}"
                --depfile "${_dep}"
        DEPENDS "${_asset}" Fire2DFontc
        DEPFILE "${_dep}"
        COMMENT "Fire2DFontc: ${F2DF_ASSET} → ${_basename}.fnt"
        VERBATIM
    )
    set(_helper "${F2DF_TARGET}_Font_${_id}")
    add_custom_target(${_helper} DEPENDS "${_out}")
    add_dependencies(${F2DF_TARGET} ${_helper})
    set_property(TARGET ${F2DF_TARGET} APPEND
                 PROPERTY FIRE2D_PACK_DEPS "${_out}")
endfunction()
