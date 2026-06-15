# Fire2DManifest.cmake - bake text .manifest → binary .fam (Fire Asset
# Manifest, F2DM blob). Полностью аналогично fire2d_add_font для .font/.fnt.
#
# Usage:
#   fire2d_add_manifest(TARGET       <exe-target>
#                       ASSET        assets/main.manifest
#                       OUTPUT_DIR   <cooked-dir>
#                       [ASSETS_ROOT <dir>])
#
# ASSETS_ROOT (опционально) - корень assets для резолва `base "./"` директивы
# в манифесте. Без него `base "./"` degenerates в no-prefix. Default не
# подставляется (по умолчанию manifest entries берутся as-is = root-relative).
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
    set(oneValueArgs TARGET ASSET OUTPUT_DIR ASSETS_ROOT)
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

    # Bidirectional dedup: skip если файл уже cook'нут (см. Fire2DAssets.cmake).
    _fire2d_check_already_registered(${F2DM_TARGET} "${_asset}" _already)
    if(_already)
        return()
    endif()

    # Регистрируем — fire2d_add_assets skip'ает уже обработанные файлы.
    set_property(TARGET ${F2DM_TARGET} APPEND
                 PROPERTY FIRE2D_REGISTERED_ASSETS "${_asset}")

    # OUTPUT_DIR default = library/ (см. fire2d_add_font для convention).
    if(NOT F2DM_OUTPUT_DIR)
        set(F2DM_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/library")
    elseif(NOT IS_ABSOLUTE "${F2DM_OUTPUT_DIR}")
        set(F2DM_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/${F2DM_OUTPUT_DIR}")
    endif()

    get_filename_component(_basename "${_asset}" NAME_WE)
    set(_out "${F2DM_OUTPUT_DIR}/${_basename}.fam")

    # Build --assets-root arg conditionally.
    set(_root_args)
    if(F2DM_ASSETS_ROOT)
        if(IS_ABSOLUTE "${F2DM_ASSETS_ROOT}")
            set(_assets_root "${F2DM_ASSETS_ROOT}")
        else()
            set(_assets_root "${CMAKE_CURRENT_SOURCE_DIR}/${F2DM_ASSETS_ROOT}")
        endif()
        set(_root_args --assets-root "${_assets_root}")
    endif()

    add_custom_command(
        OUTPUT  "${_out}"
        COMMAND $<TARGET_FILE:Fire2DManifestc>
                --input  "${_asset}"
                --output "${_out}"
                ${_root_args}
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
