# Fire2DMeshes.cmake - bake glTF/GLB/FBX/OBJ в .fmesh (Fire2DMeshc).
#
# Usage (singular, per-file):
#   fire2d_add_mesh(TARGET <exe> ASSET <model.fbx>
#                   [OUTPUT_DIR <dir>]
#                   [REL_DIR <subdir>]          # relative dir внутри cooked-dir
#                   [SCALE <f>]                 # множитель поверх перевода в метры
#                   [ASSET_ROOT <dir>]          # на текстуры внутри можно ссылаться
#                   [EMBED_TEXTURES]            # вшить и внешние текстуры
#                   [INCLUDE <pattern>...]      # только меши с такими именами узлов (* ?)
#                   [EXCLUDE <pattern>...]      # кроме этих мешей
#                   [EXCLUDE_SHAPE <pattern>...]   # не запекать эти шейпкеи
#                   [UV_DISCARD <mesh>=<u>,<v>...]   # скрыть плитки второго UV, по одной
#                   [WEIGHTS_FROM <mesh>=<source>[,<m>]...])  # веса скина меша - с
#                                               # поверхности source (одежда по коже)
#
# Usage (bulk, scan SOURCE_DIR):
#   fire2d_add_meshes(TARGET <exe> SOURCE_DIR <dir>
#                     [OUTPUT_DIR <cooked-dir>]
#                     [EXTENSIONS .fbx .glb]    # default: gltf/glb/fbx/obj
#                     [EXCLUDE <regex>]
#                     [SCALE <f>] [EMBED_TEXTURES])   # ко ВСЕМ файлам
#
# Выход: <cooked>/<rel>/<stem>.fmesh. Default STRIP_EXT в fire2d_add_pack
# включает .fmesh → entry в .fres = "<rel>/<stem>", runtime:
#   auto model = Assets::LoadModel("fres://Models/Ship");
#
# Зависимости (.bin glTF, .mtl OBJ, файлы текстур) тул пишет в depfile -
# правка любого из них перекукивает модель.
#
# Текстуры: встроенные в исходник (GLB, data-URI, FBX embedded) вшиваются в
# .fmesh. Внешние файлы по умолчанию остаются ССЫЛКАМИ на соседние ассеты
# (путь от папки модели) - положи их в assets/ рядом, fire2d_add_assets
# запечёт их как обычные текстуры (для linear-пайплайна: `srgb true` в .meta).
# Файл вне ASSET_ROOT (или с EMBED_TEXTURES) вшивается в .fmesh.
#
# Скинированный FBX (аватар, персонаж) запекается со скелетом, весами и
# шейпкеями - рисует его SkinnedMeshRenderer. INCLUDE выбирает меши по имени
# узла (невидимый в исходнике меш берётся, если INCLUDE назвал его явно):
#   fire2d_add_mesh(TARGET Game ASSET assets/Avatar.fbx
#                   INCLUDE Body "Outfit_*" EXCLUDE_SHAPE "Debug_*")

macro(_fire2d_mesh_option_lists)
    set(_FIRE2D_MESH_OPTS EMBED_TEXTURES)
    set(_FIRE2D_MESH_ONE  SCALE ASSET_ROOT)
endmacro()

function(fire2d_add_mesh)
    _fire2d_mesh_option_lists()
    cmake_parse_arguments(FM "${_FIRE2D_MESH_OPTS}"
                          "TARGET;ASSET;OUTPUT_DIR;REL_DIR;${_FIRE2D_MESH_ONE}"
                          "INCLUDE;EXCLUDE;EXCLUDE_SHAPE;UV_DISCARD;WEIGHTS_FROM" ${ARGN})

    if(NOT FM_TARGET OR NOT FM_ASSET)
        message(FATAL_ERROR "fire2d_add_mesh: TARGET и ASSET обязательны")
    endif()
    if(NOT TARGET Fire2DMeshc)
        message(FATAL_ERROR
            "fire2d_add_mesh: Fire2DMeshc недоступен (FIRE2D_BUILD_TOOLS=OFF?).")
    endif()

    if(NOT IS_ABSOLUTE "${FM_ASSET}")
        set(FM_ASSET "${CMAKE_CURRENT_SOURCE_DIR}/${FM_ASSET}")
    endif()
    if(NOT FM_OUTPUT_DIR)
        set(FM_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/library")
    elseif(NOT IS_ABSOLUTE "${FM_OUTPUT_DIR}")
        set(FM_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/${FM_OUTPUT_DIR}")
    endif()

    # Bidirectional dedup: skip если файл уже cook'нут (см. Fire2DAssets.cmake).
    _fire2d_check_already_registered(${FM_TARGET} "${FM_ASSET}" _already)
    if(_already)
        return()
    endif()

    get_filename_component(_stem "${FM_ASSET}" NAME_WE)
    if(FM_REL_DIR)
        set(_out "${FM_OUTPUT_DIR}/${FM_REL_DIR}/${_stem}.fmesh")
    else()
        set(_out "${FM_OUTPUT_DIR}/${_stem}.fmesh")
    endif()
    # depfile - вне library/ (иначе пак забрал бы его в .fres).
    string(MAKE_C_IDENTIFIER "${FM_REL_DIR}_${_stem}" _id)
    set(_dep "${CMAKE_CURRENT_BINARY_DIR}/fire2d_depfiles/${FM_TARGET}_Mesh_${_id}.d")

    set(_extra)
    if(NOT "${FM_SCALE}" STREQUAL "")
        list(APPEND _extra --scale "${FM_SCALE}")
    endif()
    if(FM_ASSET_ROOT)
        if(NOT IS_ABSOLUTE "${FM_ASSET_ROOT}")
            set(FM_ASSET_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/${FM_ASSET_ROOT}")
        endif()
        list(APPEND _extra --asset-root "${FM_ASSET_ROOT}")
    endif()
    if(FM_EMBED_TEXTURES)
        list(APPEND _extra --embed-textures)
    endif()
    foreach(_p IN LISTS FM_INCLUDE)
        list(APPEND _extra --include "${_p}")
    endforeach()
    foreach(_p IN LISTS FM_EXCLUDE)
        list(APPEND _extra --exclude "${_p}")
    endforeach()
    foreach(_p IN LISTS FM_EXCLUDE_SHAPE)
        list(APPEND _extra --exclude-shape "${_p}")
    endforeach()
    foreach(_p IN LISTS FM_UV_DISCARD)
        list(APPEND _extra --uv-discard "${_p}")
    endforeach()
    foreach(_p IN LISTS FM_WEIGHTS_FROM)
        list(APPEND _extra --weights-from "${_p}")
    endforeach()

    add_custom_command(
        OUTPUT  "${_out}"
        COMMAND $<TARGET_FILE:Fire2DMeshc>
                --input "${FM_ASSET}" --output "${_out}" --depfile "${_dep}" ${_extra}
        DEPENDS "${FM_ASSET}" Fire2DMeshc
        DEPFILE "${_dep}"
        COMMENT "Fire2DMeshc: ${_stem}.fmesh"
        VERBATIM
    )
    set(_helper "${FM_TARGET}_Mesh_${_id}")
    add_custom_target(${_helper} DEPENDS "${_out}")
    add_dependencies(${FM_TARGET} ${_helper})

    set_property(TARGET ${FM_TARGET} APPEND PROPERTY FIRE2D_PACK_DEPS "${_out}")
    set_property(TARGET ${FM_TARGET} APPEND
                 PROPERTY FIRE2D_REGISTERED_ASSETS "${FM_ASSET}")
endfunction()

function(fire2d_add_meshes)
    _fire2d_mesh_option_lists()
    cmake_parse_arguments(FM "${_FIRE2D_MESH_OPTS}"
                          "TARGET;SOURCE_DIR;OUTPUT_DIR;EXCLUDE;${_FIRE2D_MESH_ONE}"
                          "EXTENSIONS" ${ARGN})

    if(NOT FM_TARGET OR NOT FM_SOURCE_DIR)
        message(FATAL_ERROR "fire2d_add_meshes: TARGET и SOURCE_DIR обязательны")
    endif()
    if(NOT FM_EXTENSIONS)
        set(FM_EXTENSIONS .gltf .glb .fbx .obj)
    endif()
    if(NOT IS_ABSOLUTE "${FM_SOURCE_DIR}")
        get_filename_component(FM_SOURCE_DIR "${FM_SOURCE_DIR}" ABSOLUTE
            BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()

    set(_globs)
    foreach(_e IN LISTS FM_EXTENSIONS)
        list(APPEND _globs "${FM_SOURCE_DIR}/*${_e}")
    endforeach()
    file(GLOB_RECURSE _src_files LIST_DIRECTORIES FALSE ${_globs})
    list(SORT _src_files)

    set(_fwd)
    if(FM_EMBED_TEXTURES)
        list(APPEND _fwd EMBED_TEXTURES)
    endif()
    if(NOT "${FM_SCALE}" STREQUAL "")
        list(APPEND _fwd SCALE "${FM_SCALE}")
    endif()
    if(FM_ASSET_ROOT)
        list(APPEND _fwd ASSET_ROOT "${FM_ASSET_ROOT}")
    else()
        list(APPEND _fwd ASSET_ROOT "${FM_SOURCE_DIR}")
    endif()
    if(FM_OUTPUT_DIR)
        list(APPEND _fwd OUTPUT_DIR "${FM_OUTPUT_DIR}")
    endif()

    foreach(_src IN LISTS _src_files)
        file(RELATIVE_PATH _rel "${FM_SOURCE_DIR}" "${_src}")
        if(FM_EXCLUDE AND _rel MATCHES "${FM_EXCLUDE}")
            continue()
        endif()
        get_filename_component(_rel_dir "${_rel}" DIRECTORY)
        if(_rel_dir)
            fire2d_add_mesh(TARGET ${FM_TARGET} ASSET "${_src}" REL_DIR "${_rel_dir}" ${_fwd})
        else()
            fire2d_add_mesh(TARGET ${FM_TARGET} ASSET "${_src}" ${_fwd})
        endif()
    endforeach()
endfunction()
