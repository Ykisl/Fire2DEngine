# Fire2DFonts.cmake — интеграция .font → .fnt offline bake'а.
#
# Использование:
#
#   fire2d_add_font(TARGET <name> ASSET path/to/asset.font)
#
# Где `asset.font` — текстовый файл-декларация (см. Tools/Fire2DFontc для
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
# asset — informational (не используется для имени файла).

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

    get_filename_component(_basename "${_asset}" NAME_WE)
    # OUTPUT_DIR: по умолчанию рядом с .exe (backward-compat для тех, кто
    # грузит .fnt с диска). Если ассет идёт через fire2d_add_pack, передавай
    # OUTPUT_DIR <cooked-dir> чтобы Pack видел .fnt как входной файл.
    if(F2DF_OUTPUT_DIR)
        set(_out "${F2DF_OUTPUT_DIR}/${_basename}.fnt")
    else()
        set(_out "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/${_basename}.fnt")
    endif()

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
endfunction()
