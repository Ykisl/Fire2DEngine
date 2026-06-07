# Fire2DManifest.cmake — bake text .manifest → binary .fam (Fire Asset
# Manifest, F2DM blob). Полностью аналогично fire2d_add_font для .font/.fnt.
#
# Usage:
#   fire2d_add_manifest(TARGET     <exe-target>
#                       ASSET      assets/main.manifest
#                       OUTPUT_DIR <cooked-dir>)
#
# Что происходит:
#   - Custom command: Fire2DManifestc.exe assets/main.manifest → <cooked>/main.fam
#   - Custom target <TARGET>_<basename>_fam добавлен в dep-граф TARGET'а.
#   - fire2d_add_pack по default'у STRIP_EXT .fam → URI fres://main.
#
# Runtime:
#   Assets::PreloadManifest("fres://main");

function(fire2d_add_manifest)
    set(options)
    set(oneValueArgs TARGET ASSET OUTPUT_DIR)
    set(multiValueArgs)
    cmake_parse_arguments(F2DM "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    if(NOT F2DM_TARGET OR NOT F2DM_ASSET)
        message(FATAL_ERROR
            "fire2d_add_manifest: TARGET и ASSET обязательны")
    endif()
    if(NOT TARGET Fire2DManifestc)
        message(FATAL_ERROR
            "fire2d_add_manifest: Fire2DManifestc недоступен (FIRE2D_BUILD_TOOLS=OFF?).")
    endif()

    if(IS_ABSOLUTE "${F2DM_ASSET}")
        set(_asset "${F2DM_ASSET}")
    else()
        set(_asset "${CMAKE_CURRENT_SOURCE_DIR}/${F2DM_ASSET}")
    endif()

    # OUTPUT_DIR default = Library/ (см. fire2d_add_font для convention).
    if(NOT F2DM_OUTPUT_DIR)
        set(F2DM_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/Library")
    elseif(NOT IS_ABSOLUTE "${F2DM_OUTPUT_DIR}")
        set(F2DM_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/${F2DM_OUTPUT_DIR}")
    endif()

    get_filename_component(_basename "${_asset}" NAME_WE)
    set(_out "${F2DM_OUTPUT_DIR}/${_basename}.fam")

    add_custom_command(
        OUTPUT  "${_out}"
        COMMAND $<TARGET_FILE:Fire2DManifestc>
                --input  "${_asset}"
                --output "${_out}"
        DEPENDS "${_asset}" Fire2DManifestc
        COMMENT "Fire2DManifestc: ${F2DM_ASSET} → ${_basename}.fam"
        VERBATIM
    )
    set(_helper "${F2DM_TARGET}_${_basename}_fam")
    add_custom_target(${_helper} DEPENDS "${_out}")
    add_dependencies(${F2DM_TARGET} ${_helper})
    set_property(TARGET ${F2DM_TARGET} APPEND
                 PROPERTY FIRE2D_PACK_DEPS "${_out}")
endfunction()
