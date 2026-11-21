# Fire2DAssets.cmake - umbrella asset pipeline scanner + auto-cook dispatcher.
#
# Usage:
#   fire2d_add_assets(TARGET     <exe>
#                     SOURCE_DIR <dir>
#                     [EXCLUDE   <regex>])    # relative-path regex skip
#
# Что делает:
#   1. GLOB_RECURSE SOURCE_DIR (с фильтром EXCLUDE).
#   2. Для каждого файла:
#      - Если sibling `<file>.meta` существует - читает его (см. формат ниже).
#      - Если файл уже зарегистрирован через FIRE2D_REGISTERED_ASSETS
#        (explicit fire2d_add_<shader/font/...> до этого вызова) - skip.
#      - По pack-mode из meta (default: cook):
#         * cook → dispatch на нужный low-level cooker по расширению:
#             .shader        → fire2d_add_shader (MODE EXTERNAL)
#             .raytrace      → fire2d_add_raytracing_shader (.frt, трассировка лучей)
#             .font          → fire2d_add_font (REL_DIR = папка от SOURCE_DIR:
#                              assets/Fonts/X.font → fres://Fonts/X); его источники
#                              (лист PNG, TTF, BMFont + страницы) не пакуются
#             .manifest      → fire2d_add_manifest
#             .spriteatlas   → fire2d_add_spriteatlas (single-file vis dispatch)
#             .sprite        → fire2d_add_sprite
#             .png/.jpg/.jpeg/.tga/.bmp/.hdr → fire2d_add_texture (per-file, с meta options)
#             .wav/.ogg/.flac/.mp3      → fire2d_add_sound (per-file, с meta options)
#             .gltf/.glb/.fbx/.obj      → fire2d_add_mesh (per-file, с meta options);
#                                         .mtl и .bin рядом с .gltf - сайдкары, не пакуются
#             unknown ext    → auto-raw (copy to library/)
#          (лист готового атласа - `image "sheet.png"` в .spriteatlas - уже в
#          атласе: отдельной текстурой не пакуется.)
#          (.spriteatlas обрабатывается inline Fire2DAtlasc'ом - single-file
#          dispatch, fire2d_add_spriteatlases - bulk-only.)
#         * raw → copy file to library/ as-is (entry в bundle с original name)
#         * skip → ничего
#   3. Помечает target свойством FIRE2D_ASSETS_HANDLED=ON - это сигнал
#      fire2d_add_pack не применять default safety-net EXCLUDE_EXT (т.к.
#      assets уже отфильтровал всё что нужно).
#
# `.meta` файл - простой key-value DSL (одна пара на строку, // комменты):
#
#   pack     raw          # cook (default) | raw | skip
#   srgb     true         # (для image-форматов: --srgb)
#   premul   true         # (для image-форматов: --premul)
#   mipmaps  true         # (для image-форматов: --mipmaps)
#   filter   nearest      # (для image-форматов: --filter nearest|linear)
#                         # bake filter choice в .ftex header - runtime
#                         # форсит этот фильтр независимо от TextureOptions caller'а
#                         # (pixel-art: filter nearest; default - sentinel "Default" -
#                         # уважает opts.minFilter/magFilter, обратная совместимость)
#   compression auto      # auto (default) | none | bc7 | bc6h - блочное сжатие GPU;
#                         # auto - по платформе (см. Fire2DTextures.cmake)
#   compression.web none  # то же для одной платформы (windows | linux | web | android),
#                         # перекрывает compression
#   quality  normal       # fast | normal | slow - перебор кодировщика BC7
#
#   Аудио (wav/ogg/flac/mp3 → .fsnd, см. Fire2DSounds.cmake):
#   codec       qoa       # pcm16 | qoa | vorbis (default: vorbis для .ogg, иначе qoa)
#   load        stream    # decompress | compressed | stream (default: по длительности)
#   mono        true
#   sample_rate 22050
#   normalize   -1        # пик, dBFS
#   trim        true      # срезать тишину по краям (порог trim_db, default -60)
#   trim_db     -50
#   loop_start  12.48     # секунды; без них - петля из WAV smpl / Ogg LOOPSTART
#   loop_end    40.0
#   no_loop     true      # игнорировать петлю исходника
#
#   3D-модели (gltf/glb/fbx/obj → .fmesh, см. Fire2DMeshes.cmake):
#   scale          0.01   # множитель поверх перевода единиц исходника в метры
#   embed_textures true   # вшить и внешние текстуры (по умолчанию - ссылки)
#   include  Body Blush "Outfit_*"   # только эти меши (имена узлов, * ?; пробел - разделитель)
#   exclude  "Debug_*"               # кроме этих мешей
#   exclude_shape "Test*"            # не запекать эти шейпкеи
#   uv_discard Body=0,1 Body=1,0     # скрыть треугольники меша в плитках второго UV
#   weights_from "Outfit_*=Body"     # веса скина одежды - с кожи под ней (не протыкается)
#
# Этот же файл будет расширяться under demand: per-cooker options для
# других форматов (font pixel_size override, etc).

# Bidirectional dedup helper для explicit fire2d_add_<X> макросов. Каждый
# из них в начале зовёт _fire2d_check_already_registered(TARGET FILE OUT) -
# если файл уже cook'нут (assets или predшествующим explicit'ом), OUT=ON и
# caller должен вернуть. Иначе OUT=OFF, caller продолжает + сам пишет в
# FIRE2D_REGISTERED_ASSETS в конце своей работы.
#
# Эта симметричная dedup-схема защищает от double-cook'а независимо от
# порядка вызовов (assets → explicit, explicit → assets, любая комбинация).
function(_fire2d_check_already_registered TARGET_NAME FILE_PATH OUTVAR)
    set(${OUTVAR} OFF PARENT_SCOPE)
    if(NOT TARGET ${TARGET_NAME})
        return()
    endif()
    get_target_property(_reg ${TARGET_NAME} FIRE2D_REGISTERED_ASSETS)
    if(_reg AND "${FILE_PATH}" IN_LIST _reg)
        set(${OUTVAR} ON PARENT_SCOPE)
    endif()
endfunction()

# Прочитать значение поля KEY из .meta файла. Возвращает "" если не нашёл.
# Формат: `KEY VALUE` (пробельный разделитель, VALUE до конца строки; '//'
# inline-комменты вырезаются после капчи). Strip'аем UTF-8 BOM (Windows-
# редакторы любят его добавлять) - иначе regex на ^ не сматчится.
function(_fire2d_read_meta OUTVAR META_FILE KEY)
    set(${OUTVAR} "" PARENT_SCOPE)
    if(NOT EXISTS "${META_FILE}")
        return()
    endif()
    file(READ "${META_FILE}" _content)
    # Strip UTF-8 BOM (EF BB BF) - Windows-редакторы часто его добавляют, и
    # тогда regex с `^` anchor не сматчится. CMake не поддерживает \xNN escape
    # в string literals — конструируем BOM из ASCII codes через string(ASCII).
    string(ASCII 239 187 191 _bom)
    if(_content MATCHES "^${_bom}")
        string(REGEX REPLACE "^${_bom}" "" _content "${_content}")
    endif()
    # Match: начало строки, optional whitespace, KEY, whitespace, value (rest of line)
    if(_content MATCHES "(^|[\r\n])[ \t]*${KEY}[ \t]+([^\r\n]+)")
        set(_val "${CMAKE_MATCH_2}")
        # Strip inline '//' comment + trailing whitespace.
        string(REGEX REPLACE "//.*$" "" _val "${_val}")
        string(STRIP "${_val}" _val)
        set(${OUTVAR} "${_val}" PARENT_SCOPE)
    endif()
endfunction()

function(fire2d_add_assets)
    set(_one TARGET SOURCE_DIR EXCLUDE)
    cmake_parse_arguments(FAA "" "${_one}" "" ${ARGN})

    if(NOT FAA_TARGET OR NOT FAA_SOURCE_DIR)
        message(FATAL_ERROR "fire2d_add_assets: TARGET и SOURCE_DIR обязательны")
    endif()
    # Target должен существовать к моменту вызова - мы будем set_property'ить
    # на него (FIRE2D_PACK_DEPS, FIRE2D_ASSETS_HANDLED). Без явной проверки
    # CMake выдал бы криптограф 'non-existent target' - дадим понятную диагностику.
    if(NOT TARGET ${FAA_TARGET})
        message(FATAL_ERROR
            "fire2d_add_assets: TARGET '${FAA_TARGET}' не объявлен. "
            "Вызывай fire2d_add_assets ПОСЛЕ add_executable/add_library.")
    endif()

    if(NOT IS_ABSOLUTE "${FAA_SOURCE_DIR}")
        get_filename_component(FAA_SOURCE_DIR "${FAA_SOURCE_DIR}" ABSOLUTE
            BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()

    if(NOT EXISTS "${FAA_SOURCE_DIR}")
        message(WARNING "fire2d_add_assets: SOURCE_DIR не существует: ${FAA_SOURCE_DIR}")
        return()
    endif()

    set(_lib_dir "${CMAKE_CURRENT_BINARY_DIR}/library")

    # Уже зарегистрированные explicit'ом файлы (fire2d_add_shader/font/etc
    # должны быть вызваны ДО fire2d_add_assets, иначе double-cook).
    get_target_property(_registered ${FAA_TARGET} FIRE2D_REGISTERED_ASSETS)
    if(NOT _registered)
        set(_registered "")
    endif()

    # Все файлы в SOURCE_DIR. SORT для reproducible builds (GLOB не гарантирует).
    file(GLOB_RECURSE _files LIST_DIRECTORIES FALSE "${FAA_SOURCE_DIR}/*")
    list(SORT _files)

    # Папки с .gltf: лежащие там .bin - буферы моделей (не raw-ассеты).
    set(_fire2d_gltf_dirs)
    foreach(_file IN LISTS _files)
        if(_file MATCHES "\\.[gG][lL][tT][fF]$")
            get_filename_component(_d "${_file}" DIRECTORY)
            list(APPEND _fire2d_gltf_dirs "${_d}")
        endif()
    endforeach()

    # Листы готовых атласов (`image "sheet.png"` в .spriteatlas) уже входят в
    # атлас - отдельной текстурой их не пакуем (иначе картинка в .fres дважды).
    set(_fire2d_atlas_sheets)
    foreach(_file IN LISTS _files)
        if(NOT _file MATCHES "\\.spriteatlas$")
            continue()
        endif()
        file(READ "${_file}" _decl_text)
        string(REGEX MATCHALL "(^|[\r\n])[ \t]*image[ \t]+\"[^\"]+\"" _sheet_refs "${_decl_text}")
        get_filename_component(_decl_dir "${_file}" DIRECTORY)
        foreach(_ref IN LISTS _sheet_refs)
            string(REGEX REPLACE ".*image[ \t]+\"([^\"]+)\".*" "\\1" _sheet "${_ref}")
            get_filename_component(_sheet_abs "${_decl_dir}/${_sheet}" ABSOLUTE)
            list(APPEND _fire2d_atlas_sheets "${_sheet_abs}")
        endforeach()
    endforeach()
    # То же для шрифтов: листы, отдельные картинки глифов (glyph "c" image),
    # TTF и BMFont (+ его страницы) читает Fire2DFontc - в бандл попадает только
    # .fnt. Атласы спрайтов (atlas "x.spriteatlas" { }) - обычные ассеты, пакуются.
    foreach(_file IN LISTS _files)
        if(NOT _file MATCHES "\\.font$")
            continue()
        endif()
        file(READ "${_file}" _decl_text)
        string(REGEX MATCHALL "(^|[\r\n])[ \t]*(sheet|bmfont|source)[ \t]+\"[^\"]+\"" _font_refs "${_decl_text}")
        string(REGEX MATCHALL "image[ \t]+\"[^\"]+\"" _font_images "${_decl_text}")
        list(APPEND _font_refs ${_font_images})
        get_filename_component(_decl_dir "${_file}" DIRECTORY)
        foreach(_ref IN LISTS _font_refs)
            string(REGEX REPLACE ".*(sheet|bmfont|source|image)[ \t]+\"([^\"]+)\".*" "\\2" _src "${_ref}")
            if(IS_ABSOLUTE "${_src}")
                set(_src_abs "${_src}")
            else()
                get_filename_component(_src_abs "${_decl_dir}/${_src}" ABSOLUTE)
            endif()
            list(APPEND _fire2d_atlas_sheets "${_src_abs}")
            if(_ref MATCHES "bmfont" AND EXISTS "${_src_abs}")
                file(READ "${_src_abs}" _bm_text)
                string(REGEX MATCHALL "file=\"[^\"]+\"" _pages "${_bm_text}")
                get_filename_component(_bm_dir "${_src_abs}" DIRECTORY)
                foreach(_pg IN LISTS _pages)
                    string(REGEX REPLACE "file=\"([^\"]+)\"" "\\1" _pg_file "${_pg}")
                    get_filename_component(_pg_abs "${_bm_dir}/${_pg_file}" ABSOLUTE)
                    list(APPEND _fire2d_atlas_sheets "${_pg_abs}")
                endforeach()
            endif()
        endforeach()
    endforeach()

    foreach(_file IN LISTS _files)
        # Skip .meta companion files (читаются on-demand).
        if(_file MATCHES "\\.meta$")
            continue()
        endif()

        # Relative path для проверки EXCLUDE regex.
        file(RELATIVE_PATH _rel "${FAA_SOURCE_DIR}" "${_file}")
        if(FAA_EXCLUDE AND _rel MATCHES "${FAA_EXCLUDE}")
            continue()
        endif()

        # Skip если файл уже cook'нут explicit'ом или это лист готового атласа.
        if(_file IN_LIST _registered OR _file IN_LIST _fire2d_atlas_sheets)
            continue()
        endif()

        # Читаем meta (если есть).
        set(_meta_path "${_file}.meta")
        _fire2d_read_meta(_pack_mode "${_meta_path}" "pack")
        if(NOT _pack_mode)
            set(_pack_mode "cook")
        endif()
        # Normalize case (user может написать 'Cook'/'RAW').
        string(TOLOWER "${_pack_mode}" _pack_mode)
        # Validate: только {cook, raw, skip}. Invalid value не должен молча
        # default'иться к cook - это потеря user intent.
        if(NOT _pack_mode STREQUAL "cook"
                AND NOT _pack_mode STREQUAL "raw"
                AND NOT _pack_mode STREQUAL "skip")
            message(WARNING "fire2d_add_assets: '${_meta_path}' имеет invalid "
                            "pack mode '${_pack_mode}' (ожидается cook|raw|skip). "
                            "Trеат как cook.")
            set(_pack_mode "cook")
        endif()

        if(_pack_mode STREQUAL "skip")
            continue()
        endif()

        get_filename_component(_ext "${_file}" EXT)
        string(TOLOWER "${_ext}" _ext)
        get_filename_component(_file_dir "${_file}" DIRECTORY)

        if(_pack_mode STREQUAL "raw")
            # Copy в library/ as-is. Pack подхватит автоматом (он pack'ает library/
            # по дефолту). Сохраняем relative path для namespacing.
            get_filename_component(_rel_dir "${_rel}" DIRECTORY)
            get_filename_component(_name    "${_rel}" NAME)
            if(_rel_dir)
                set(_dst "${_lib_dir}/${_rel_dir}/${_name}")
            else()
                set(_dst "${_lib_dir}/${_name}")
            endif()
            configure_file("${_file}" "${_dst}" COPYONLY)
            set_property(TARGET ${FAA_TARGET} APPEND
                         PROPERTY FIRE2D_PACK_DEPS "${_dst}")
            continue()
        endif()

        # pack: cook → dispatch по расширению.
        if(_ext STREQUAL ".shader" OR _ext STREQUAL ".raytrace")
            # Ключ в .fres - путь от SOURCE_DIR без расширения, как у остальных
            # ассетов: assets/Shaders/Toon.shader -> fres://Shaders/Toon.
            get_filename_component(_rel_dir "${_rel}" DIRECTORY)
            set(_shader_out "${_lib_dir}")
            if(_rel_dir)
                set(_shader_out "${_lib_dir}/${_rel_dir}")
            endif()
            if(_ext STREQUAL ".shader")
                fire2d_add_shader(TARGET ${FAA_TARGET} SHADER "${_file}" MODE EXTERNAL
                                  OUTPUT_DIR "${_shader_out}")
            else()
                fire2d_add_raytracing_shader(TARGET ${FAA_TARGET} SHADER "${_file}" MODE EXTERNAL
                                             OUTPUT_DIR "${_shader_out}")
            endif()
        elseif(_ext STREQUAL ".font")
            get_filename_component(_rel_dir "${_rel}" DIRECTORY)
            if(_rel_dir)
                fire2d_add_font(TARGET ${FAA_TARGET} ASSET "${_file}" REL_DIR "${_rel_dir}")
            else()
                fire2d_add_font(TARGET ${FAA_TARGET} ASSET "${_file}")
            endif()
        elseif(_ext STREQUAL ".manifest")
            fire2d_add_manifest(TARGET ${FAA_TARGET} ASSET "${_file}")
        elseif(_ext STREQUAL ".sprite")
            fire2d_add_sprite(TARGET ${FAA_TARGET} ASSET "${_file}")
        elseif(_ext STREQUAL ".spriteatlas")
            # Fire2DAtlasc - one-shot per file. Inline вместо macro (fire2d_add_
            # spriteatlases scan-based, не single-file). Output paths следуют
            # convention'и: <stem>.fsa + <stem>_atlas.ftex в library/<rel_dir>.
            get_filename_component(_rel_dir "${_rel}" DIRECTORY)
            get_filename_component(_stem    "${_rel}" NAME_WE)
            if(_rel_dir)
                set(_subdir "${_lib_dir}/${_rel_dir}")
                set(_uri    "${_rel_dir}/${_stem}_atlas")
            else()
                set(_subdir "${_lib_dir}")
                set(_uri    "${_stem}_atlas")
            endif()
            set(_outFsa "${_subdir}/${_stem}.fsa")
            set(_outTex "${_subdir}/${_stem}_atlas.ftex")
            # depfile: перерисованный/добавленный кадр перекукивает атлас.
            string(MAKE_C_IDENTIFIER "${_rel}" _depId)
            set(_dep "${CMAKE_CURRENT_BINARY_DIR}/fire2d_depfiles/${FAA_TARGET}_Atlas_${_depId}.d")
            add_custom_command(
                OUTPUT  "${_outFsa}" "${_outTex}"
                COMMAND $<TARGET_FILE:Fire2DAtlasc>
                        --input          "${_file}"
                        --output-fsa     "${_outFsa}"
                        --output-texture "${_outTex}"
                        --texture-uri    "${_uri}"
                        --depfile        "${_dep}"
                DEPENDS "${_file}" Fire2DAtlasc
                DEPFILE "${_dep}"
                COMMENT "Fire2DAtlasc: ${_rel} → ${_stem}.fsa + ${_stem}_atlas.ftex"
                VERBATIM)
            set(_helper "${FAA_TARGET}_AssetsAtlas_${_stem}")
            add_custom_target(${_helper} DEPENDS "${_outFsa}" "${_outTex}")
            add_dependencies(${FAA_TARGET} ${_helper})
            set_property(TARGET ${FAA_TARGET} APPEND
                         PROPERTY FIRE2D_PACK_DEPS "${_outFsa}" "${_outTex}")
            # Регистрируем для dedup'а — если потом вызовут explicit
            # fire2d_add_spriteatlases на этот же файл, IN_LIST guard skip'нет.
            set_property(TARGET ${FAA_TARGET} APPEND
                         PROPERTY FIRE2D_REGISTERED_ASSETS "${_file}")
        elseif(_ext MATCHES "^\\.(png|jpg|jpeg|tga|bmp|hdr)$")
            # Read per-file image options из meta.
            _fire2d_read_meta(_srgb    "${_meta_path}" "srgb")
            _fire2d_read_meta(_premul  "${_meta_path}" "premul")
            _fire2d_read_meta(_mipmaps "${_meta_path}" "mipmaps")
            _fire2d_read_meta(_filter  "${_meta_path}" "filter")
            _fire2d_read_meta(_quality "${_meta_path}" "quality")
            # Сжатие: ключ платформы перекрывает общий.
            fire2d_target_platform(_plat)
            _fire2d_read_meta(_compression "${_meta_path}" "compression")
            _fire2d_read_meta(_compressionPlat "${_meta_path}" "compression[.]${_plat}")
            if(NOT "${_compressionPlat}" STREQUAL "")
                set(_compression "${_compressionPlat}")
            endif()
            set(_opts)
            if(NOT "${_compression}" STREQUAL "")
                list(APPEND _opts COMPRESSION "${_compression}")
            endif()
            if(NOT "${_quality}" STREQUAL "")
                list(APPEND _opts QUALITY "${_quality}")
            endif()
            if(_srgb STREQUAL "true")
                list(APPEND _opts SRGB)
            endif()
            if(_premul STREQUAL "true")
                list(APPEND _opts PREMUL)
            endif()
            if(_mipmaps STREQUAL "true")
                list(APPEND _opts MIPMAPS)
            endif()
            if(_filter)
                # FILTER - single-value arg fire2d_add_texture; "FILTER value"
                # пара через ${_opts} раскрывается в "FILTER nearest|linear",
                # cmake_parse_arguments скушает корректно. Нормализуем case до
                # передачи (Fire2DTexc принимает только lowercase nearest|linear,
                # 'Nearest'/'NEAREST' в .meta иначе ломал бы билд).
                string(TOLOWER "${_filter}" _filter)
                list(APPEND _opts FILTER "${_filter}")
            endif()
            # Preserve relative subdir в cooked output (для namespacing типа
            # Sprites/Player.png → library/Sprites/Player.ftex).
            get_filename_component(_rel_dir "${_rel}" DIRECTORY)
            if(_rel_dir)
                fire2d_add_texture(TARGET ${FAA_TARGET} ASSET "${_file}"
                                   REL_DIR "${_rel_dir}" ${_opts})
            else()
                fire2d_add_texture(TARGET ${FAA_TARGET} ASSET "${_file}" ${_opts})
            endif()
        elseif(_ext MATCHES "^\\.(wav|ogg|flac|mp3)$")
            # Аудио → .fsnd. Per-file опции из meta (см. шапку файла).
            set(_opts)
            foreach(_pair codec:CODEC load:LOAD sample_rate:SAMPLE_RATE
                          normalize:NORMALIZE trim_db:TRIM_DB
                          loop_start:LOOP_START loop_end:LOOP_END)
                string(REPLACE ":" ";" _kv "${_pair}")
                list(GET _kv 0 _key)
                list(GET _kv 1 _arg)
                _fire2d_read_meta(_val "${_meta_path}" "${_key}")
                if(NOT "${_val}" STREQUAL "")
                    list(APPEND _opts ${_arg} "${_val}")
                endif()
            endforeach()
            foreach(_pair mono:MONO trim:TRIM no_loop:NO_LOOP)
                string(REPLACE ":" ";" _kv "${_pair}")
                list(GET _kv 0 _key)
                list(GET _kv 1 _arg)
                _fire2d_read_meta(_val "${_meta_path}" "${_key}")
                string(TOLOWER "${_val}" _val)
                if(_val STREQUAL "true")
                    list(APPEND _opts ${_arg})
                endif()
            endforeach()
            get_filename_component(_rel_dir "${_rel}" DIRECTORY)
            if(_rel_dir)
                fire2d_add_sound(TARGET ${FAA_TARGET} ASSET "${_file}"
                                 REL_DIR "${_rel_dir}" ${_opts})
            else()
                fire2d_add_sound(TARGET ${FAA_TARGET} ASSET "${_file}" ${_opts})
            endif()
        elseif(_ext MATCHES "^\\.(gltf|glb|fbx|obj)$")
            # 3D-модель → .fmesh. Текстуры внутри SOURCE_DIR - ссылками.
            set(_opts ASSET_ROOT "${FAA_SOURCE_DIR}")
            _fire2d_read_meta(_val "${_meta_path}" "scale")
            if(NOT "${_val}" STREQUAL "")
                list(APPEND _opts SCALE "${_val}")
            endif()
            _fire2d_read_meta(_val "${_meta_path}" "embed_textures")
            string(TOLOWER "${_val}" _val)
            if(_val STREQUAL "true")
                list(APPEND _opts EMBED_TEXTURES)
            endif()
            foreach(_key include exclude exclude_shape uv_discard weights_from)
                _fire2d_read_meta(_val "${_meta_path}" "${_key}")
                if(NOT "${_val}" STREQUAL "")
                    separate_arguments(_names UNIX_COMMAND "${_val}")
                    string(TOUPPER "${_key}" _kw)
                    list(APPEND _opts ${_kw} ${_names})
                endif()
            endforeach()
            get_filename_component(_rel_dir "${_rel}" DIRECTORY)
            if(_rel_dir)
                fire2d_add_mesh(TARGET ${FAA_TARGET} ASSET "${_file}"
                                REL_DIR "${_rel_dir}" ${_opts})
            else()
                fire2d_add_mesh(TARGET ${FAA_TARGET} ASSET "${_file}" ${_opts})
            endif()
        elseif(_ext STREQUAL ".mtl")
            # Сайдкар OBJ - читается Fire2DMeshc, в бандле не нужен.
        elseif(_ext STREQUAL ".bin" AND _fire2d_gltf_dirs
               AND _file_dir IN_LIST _fire2d_gltf_dirs)
            # Буфер glTF (.gltf + .bin) - запекается в .fmesh, в бандле не нужен.
        else()
            # Unknown extension → auto-raw (copy to library/). Покрывает .sf2,
            # .mid, .json и т.п. - всё что не Fire2D source-формат.
            get_filename_component(_rel_dir "${_rel}" DIRECTORY)
            get_filename_component(_name    "${_rel}" NAME)
            if(_rel_dir)
                set(_dst "${_lib_dir}/${_rel_dir}/${_name}")
            else()
                set(_dst "${_lib_dir}/${_name}")
            endif()
            configure_file("${_file}" "${_dst}" COPYONLY)
            set_property(TARGET ${FAA_TARGET} APPEND
                         PROPERTY FIRE2D_PACK_DEPS "${_dst}")
        endif()
    endforeach()

    # Сигнал для fire2d_add_pack: skip default safety-net EXCLUDE_EXT - все
    # source-форматы уже либо cook'нуты в library/, либо raw-copy'нуты, либо
    # явно skip'нуты через .meta. Сейф-net избыточен и может мешать raw-режиму.
    set_property(TARGET ${FAA_TARGET} PROPERTY FIRE2D_ASSETS_HANDLED ON)
endfunction()
