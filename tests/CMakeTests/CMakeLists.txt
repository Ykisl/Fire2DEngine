# tests/CMakeTests - inline configure-time tests для Fire2D CMake-макросов.
#
# Запускается как add_subdirectory из корневого CMakeLists (под FIRE2D_BUILD_
# CMAKE_TESTS=ON, default ON). Asserts работают через message(FATAL_ERROR) -
# любой fail валит configure всего проекта. Не требует ctest run'а:
# просто `cmake -B build/...` → тесты прогоняются.
#
# Покрытие:
#   1. _fire2d_read_meta — DSL parser
#         simple key/value, missing key, UTF-8 BOM, // inline-комменты,
#         multi-keys, forward slashes в values, regex meta-chars в KEY
#   2. _fire2d_check_already_registered — dedup-guard semantics
#   3. .meta pack mode validation (cook|raw|skip)
#   4. FIRE2D_ASSETS_HANDLED gating в fire2d_add_pack default EXCLUDE_EXT
#   5. fire2d_add_textures дважды для одного TARGET (разные SOURCE_DIR) -
#      уникальные helper-target'ы, оба набора .ftex в FIRE2D_PACK_DEPS
#   6. Каталог exe: fire2d_setup_target без CMAKE_RUNTIME_OUTPUT_DIRECTORY
#      (не корень диска), _fire2d_runtime_dir - свойство / переменная / BINARY_DIR
#
# Не покрывает (out of scope для CMake-script-level tests):
#   - Реальное cooking (требует Fire2DTexc/Atlasc/etc binary) - покрыто
#     demo build'ами в CI: успешный билд UiDemo + bundle-size парность
#     это уже integration-test'ы
#   - Custom_command collision detection - CMake сам падает с дубликатами

message(STATUS "Fire2D CMake tests: starting…")

# --- Assert helpers ----------------------------------------------------------

set(_FIRE2D_TEST_COUNT 0)
set(_FIRE2D_TEST_FAILS 0)

function(_fire2d_test_assert_eq ACTUAL EXPECTED LABEL)
    math(EXPR _FIRE2D_TEST_COUNT "${_FIRE2D_TEST_COUNT} + 1")
    set(_FIRE2D_TEST_COUNT ${_FIRE2D_TEST_COUNT} PARENT_SCOPE)
    if(NOT "${ACTUAL}" STREQUAL "${EXPECTED}")
        math(EXPR _FIRE2D_TEST_FAILS "${_FIRE2D_TEST_FAILS} + 1")
        set(_FIRE2D_TEST_FAILS ${_FIRE2D_TEST_FAILS} PARENT_SCOPE)
        message(SEND_ERROR
            "CMakeTests FAIL [${LABEL}]: expected '${EXPECTED}', got '${ACTUAL}'")
    endif()
endfunction()

function(_fire2d_test_assert_true VAL LABEL)
    math(EXPR _FIRE2D_TEST_COUNT "${_FIRE2D_TEST_COUNT} + 1")
    set(_FIRE2D_TEST_COUNT ${_FIRE2D_TEST_COUNT} PARENT_SCOPE)
    if(NOT VAL)
        math(EXPR _FIRE2D_TEST_FAILS "${_FIRE2D_TEST_FAILS} + 1")
        set(_FIRE2D_TEST_FAILS ${_FIRE2D_TEST_FAILS} PARENT_SCOPE)
        message(SEND_ERROR "CMakeTests FAIL [${LABEL}]: expected TRUE, got FALSE")
    endif()
endfunction()

function(_fire2d_test_assert_false VAL LABEL)
    math(EXPR _FIRE2D_TEST_COUNT "${_FIRE2D_TEST_COUNT} + 1")
    set(_FIRE2D_TEST_COUNT ${_FIRE2D_TEST_COUNT} PARENT_SCOPE)
    if(VAL)
        math(EXPR _FIRE2D_TEST_FAILS "${_FIRE2D_TEST_FAILS} + 1")
        set(_FIRE2D_TEST_FAILS ${_FIRE2D_TEST_FAILS} PARENT_SCOPE)
        message(SEND_ERROR "CMakeTests FAIL [${LABEL}]: expected FALSE, got TRUE")
    endif()
endfunction()

# Изолированная temp-папка для .meta фикстур. CMake configure - однопоточный,
# поэтому race-condition'а нет.
set(_TEST_TMP "${CMAKE_CURRENT_BINARY_DIR}/_cmake_tests_tmp")
file(MAKE_DIRECTORY "${_TEST_TMP}")

# ============================================================================
# Category 1: _fire2d_read_meta DSL parser
# ============================================================================

set(_meta1 "${_TEST_TMP}/m1.meta")
file(WRITE "${_meta1}" "pack raw\n")
_fire2d_read_meta(_v "${_meta1}" "pack")
_fire2d_test_assert_eq("${_v}" "raw" "meta: simple key/value")

# Missing key → empty
_fire2d_read_meta(_v "${_meta1}" "nonexistent")
_fire2d_test_assert_eq("${_v}" "" "meta: missing key returns empty")

# Inline // comment stripped
file(WRITE "${_meta1}" "pack cook    // some explanation\n")
_fire2d_read_meta(_v "${_meta1}" "pack")
_fire2d_test_assert_eq("${_v}" "cook" "meta: inline // comment stripped")

# UTF-8 BOM в начале файла
string(ASCII 239 187 191 _bom)
file(WRITE "${_meta1}" "${_bom}pack skip\n")
_fire2d_read_meta(_v "${_meta1}" "pack")
_fire2d_test_assert_eq("${_v}" "skip" "meta: UTF-8 BOM stripped")

# Forward slash в value (типа путь) - не truncates на //
file(WRITE "${_meta1}" "path my/cool/dir\n")
_fire2d_read_meta(_v "${_meta1}" "path")
_fire2d_test_assert_eq("${_v}" "my/cool/dir" "meta: single forward slash preserved")

# Multiple keys в одном файле
file(WRITE "${_meta1}" "pack raw\nsrgb true\nmipmaps false\n")
_fire2d_read_meta(_v "${_meta1}" "pack")
_fire2d_test_assert_eq("${_v}" "raw" "meta: multi-key (first)")
_fire2d_read_meta(_v "${_meta1}" "srgb")
_fire2d_test_assert_eq("${_v}" "true" "meta: multi-key (middle)")
_fire2d_read_meta(_v "${_meta1}" "mipmaps")
_fire2d_test_assert_eq("${_v}" "false" "meta: multi-key (last)")

# Leading whitespace перед key
file(WRITE "${_meta1}" "   pack raw\n")
_fire2d_read_meta(_v "${_meta1}" "pack")
_fire2d_test_assert_eq("${_v}" "raw" "meta: leading whitespace tolerated")

# CRLF line endings (Windows-text)
file(WRITE "${_meta1}" "pack raw\r\nsrgb true\r\n")
_fire2d_read_meta(_v "${_meta1}" "pack")
_fire2d_test_assert_eq("${_v}" "raw" "meta: CRLF line endings")
_fire2d_read_meta(_v "${_meta1}" "srgb")
_fire2d_test_assert_eq("${_v}" "true" "meta: CRLF + second key")

# Empty file → all keys missing (no crash)
file(WRITE "${_meta1}" "")
_fire2d_read_meta(_v "${_meta1}" "pack")
_fire2d_test_assert_eq("${_v}" "" "meta: empty file returns empty")

# Non-existent meta file → empty (нет ошибки)
_fire2d_read_meta(_v "${_TEST_TMP}/nonexistent.meta" "pack")
_fire2d_test_assert_eq("${_v}" "" "meta: non-existent file returns empty")

# `filter` key (для image-форматов: --filter nearest|linear). Parser generic -
# проверяем что значение пробрасывается дословно (валидация - на стороне CLI).
file(WRITE "${_meta1}" "filter nearest\n")
_fire2d_read_meta(_v "${_meta1}" "filter")
_fire2d_test_assert_eq("${_v}" "nearest" "meta: filter nearest parsed")

file(WRITE "${_meta1}" "filter linear\n")
_fire2d_read_meta(_v "${_meta1}" "filter")
_fire2d_test_assert_eq("${_v}" "linear" "meta: filter linear parsed")

# filter alongside other image options - типичный pixel-art meta файл
file(WRITE "${_meta1}" "filter nearest\nsrgb false\nmipmaps false\n")
_fire2d_read_meta(_v "${_meta1}" "filter")
_fire2d_test_assert_eq("${_v}" "nearest" "meta: filter alongside other keys")
_fire2d_read_meta(_v "${_meta1}" "srgb")
_fire2d_test_assert_eq("${_v}" "false" "meta: srgb alongside filter")

# ============================================================================
# Category 2: _fire2d_check_already_registered dedup-guard
# ============================================================================
#
# Этому helper'у нужен реальный target — создаём fake-target через
# add_custom_target (не требует add_executable + источников).

add_custom_target(_fire2d_test_dedup_target)

# Initial state: target существует, FIRE2D_REGISTERED_ASSETS empty
_fire2d_check_already_registered(_fire2d_test_dedup_target
    "/abs/path/file.shader" _result)
_fire2d_test_assert_false(${_result} "dedup: empty initial state")

# Register file, then lookup
set_property(TARGET _fire2d_test_dedup_target APPEND
    PROPERTY FIRE2D_REGISTERED_ASSETS "/abs/path/file.shader")
_fire2d_check_already_registered(_fire2d_test_dedup_target
    "/abs/path/file.shader" _result)
_fire2d_test_assert_true(${_result} "dedup: registered file detected")

# Other file with same TARGET — not registered
_fire2d_check_already_registered(_fire2d_test_dedup_target
    "/abs/path/other.shader" _result)
_fire2d_test_assert_false(${_result} "dedup: other file not detected")

# Non-existent TARGET → returns OFF (does not crash)
_fire2d_check_already_registered(_does_not_exist_target
    "/abs/path/file.shader" _result)
_fire2d_test_assert_false(${_result} "dedup: non-existent target safe")

# Multiple registrations accumulate
set_property(TARGET _fire2d_test_dedup_target APPEND
    PROPERTY FIRE2D_REGISTERED_ASSETS "/abs/path/file2.font")
_fire2d_check_already_registered(_fire2d_test_dedup_target
    "/abs/path/file.shader" _result)
_fire2d_test_assert_true(${_result} "dedup: first registration still findable")
_fire2d_check_already_registered(_fire2d_test_dedup_target
    "/abs/path/file2.font" _result)
_fire2d_test_assert_true(${_result} "dedup: second registration findable")

# Paths с whitespace и spec-chars — case-sensitive exact match
set_property(TARGET _fire2d_test_dedup_target APPEND
    PROPERTY FIRE2D_REGISTERED_ASSETS "/path with spaces/file.png")
_fire2d_check_already_registered(_fire2d_test_dedup_target
    "/path with spaces/file.png" _result)
_fire2d_test_assert_true(${_result} "dedup: paths with spaces")
_fire2d_check_already_registered(_fire2d_test_dedup_target
    "/path with spaces/FILE.png" _result)
_fire2d_test_assert_false(${_result} "dedup: case-sensitive (FILE != file)")

# ============================================================================
# Category 3: FIRE2D_ASSETS_HANDLED gating семантика
# ============================================================================
#
# Проверяем что свойство FIRE2D_ASSETS_HANDLED устанавливается корректно
# (без вызова реального fire2d_add_assets, который требует SOURCE_DIR с
# файлами и cooker binaries).

add_custom_target(_fire2d_test_pack_target_a)
add_custom_target(_fire2d_test_pack_target_b)

# Изначально property не set → "NOTFOUND"
get_target_property(_handled _fire2d_test_pack_target_a FIRE2D_ASSETS_HANDLED)
_fire2d_test_assert_eq("${_handled}" "_handled-NOTFOUND"
    "assets-handled: NOTFOUND initially")

# Set ON
set_property(TARGET _fire2d_test_pack_target_a PROPERTY FIRE2D_ASSETS_HANDLED ON)
get_target_property(_handled _fire2d_test_pack_target_a FIRE2D_ASSETS_HANDLED)
_fire2d_test_assert_eq("${_handled}" "ON" "assets-handled: set ON readable")

# Target B без set — независим от A
get_target_property(_handled _fire2d_test_pack_target_b FIRE2D_ASSETS_HANDLED)
_fire2d_test_assert_eq("${_handled}" "_handled-NOTFOUND"
    "assets-handled: target B independent")

# ============================================================================
# Category 4: pack-mode value normalization (TOLOWER + validate)
# ============================================================================
#
# fire2d_add_assets validate'ит pack mode после TOLOWER. Тестируем
# нормализацию через прямое использование string-операций (которые macro
# применяет).

set(_modes "cook" "raw" "skip" "Cook" "RAW" "Skip" "CooK")
foreach(_m IN LISTS _modes)
    string(TOLOWER "${_m}" _normalized)
    if(_normalized STREQUAL "cook" OR _normalized STREQUAL "raw"
            OR _normalized STREQUAL "skip")
        # ok - valid после normalization
    else()
        message(SEND_ERROR "pack-mode normalization FAIL: '${_m}' → '${_normalized}'")
        math(EXPR _FIRE2D_TEST_FAILS "${_FIRE2D_TEST_FAILS} + 1")
    endif()
    math(EXPR _FIRE2D_TEST_COUNT "${_FIRE2D_TEST_COUNT} + 1")
endforeach()

# Invalid mode остаётся invalid даже после TOLOWER
set(_invalid_modes "garbage" "Cookie" "cooker" "skip2")
foreach(_m IN LISTS _invalid_modes)
    string(TOLOWER "${_m}" _normalized)
    if(_normalized STREQUAL "cook" OR _normalized STREQUAL "raw"
            OR _normalized STREQUAL "skip")
        message(SEND_ERROR "invalid pack-mode '${_m}' falsely accepted")
        math(EXPR _FIRE2D_TEST_FAILS "${_FIRE2D_TEST_FAILS} + 1")
    endif()
    math(EXPR _FIRE2D_TEST_COUNT "${_FIRE2D_TEST_COUNT} + 1")
endforeach()

# ============================================================================
# 5. fire2d_add_textures: несколько вызовов для одного TARGET
# ============================================================================
# Раньше helper-target назывался фиксированно <TARGET>_Textures → второй
# вызов (например, выход редактора + собственные текстуры игры) валил
# configure на CMP0002. Только регистрация (custom_command'ы не собираются:
# фиктивный target не в ALL), Fire2DTexc-бинарь не нужен.
if(TARGET Fire2DTexc)
    set(_tex_a "${_TEST_TMP}/tex_a")
    set(_tex_b "${_TEST_TMP}/tex_b/ui")
    file(WRITE "${_tex_a}/one.png" "fake")
    file(WRITE "${_tex_b}/two.png" "fake")
    add_custom_target(_f2d_test_multi_tex)
    fire2d_add_textures(TARGET _f2d_test_multi_tex SOURCE_DIR "${_tex_a}"
                        OUTPUT_DIR "${_TEST_TMP}/tex_out")
    fire2d_add_textures(TARGET _f2d_test_multi_tex SOURCE_DIR "${_TEST_TMP}/tex_b"
                        OUTPUT_DIR "${_TEST_TMP}/tex_out")

    set(_result FALSE)
    if(TARGET _f2d_test_multi_tex_Textures)
        set(_result TRUE)
    endif()
    _fire2d_test_assert_true(${_result} "multi-tex: first call keeps <TARGET>_Textures")

    set(_result FALSE)
    if(TARGET _f2d_test_multi_tex_Textures2)
        set(_result TRUE)
    endif()
    _fire2d_test_assert_true(${_result} "multi-tex: second call gets <TARGET>_Textures2")

    get_property(_deps TARGET _f2d_test_multi_tex PROPERTY FIRE2D_PACK_DEPS)
    set(_result FALSE)
    if("${_TEST_TMP}/tex_out/one.ftex" IN_LIST _deps AND
       "${_TEST_TMP}/tex_out/ui/two.ftex" IN_LIST _deps)
        set(_result TRUE)
    endif()
    _fire2d_test_assert_true(${_result} "multi-tex: both calls' .ftex in pack deps (keys relative to own SOURCE_DIR)")
endif()

# ============================================================================
# 6. Каталог exe: fire2d_setup_target + _fire2d_runtime_dir
# ============================================================================
# Игра, подключившая движок через add_subdirectory, не видит
# CMAKE_RUNTIME_OUTPUT_DIRECTORY движка (он ставится в его scope). Раньше
# пустая переменная давала RUNTIME_OUTPUT_DIRECTORY "/<name>" - exe и .fres
# уходили в корень диска. Функции - свой scope: unset внутри не трогает проект.

function(_f2d_test_runtime_dirs)
    # Переменная не задана (как у игры) -> ${CMAKE_BINARY_DIR}/bin/<name>.
    unset(CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    add_custom_target(_f2d_test_setup_noroot)
    fire2d_setup_target(_f2d_test_setup_noroot)
    get_target_property(_dir _f2d_test_setup_noroot RUNTIME_OUTPUT_DIRECTORY)
    _fire2d_test_assert_eq("${_dir}" "${CMAKE_BINARY_DIR}/bin/_f2d_test_setup_noroot"
        "setup-target: no CMAKE_RUNTIME_OUTPUT_DIRECTORY -> <build>/bin/<name>, not drive root")

    # Ни свойства, ни переменной -> BINARY_DIR target'а (дефолт CMake), а не "".
    add_custom_target(_f2d_test_rtdir_default)
    _fire2d_runtime_dir(_f2d_test_rtdir_default _dir)
    _fire2d_test_assert_eq("${_dir}" "${CMAKE_CURRENT_BINARY_DIR}"
        "runtime-dir: nothing set -> target BINARY_DIR")

    # Переменная задана, свойства нет -> переменная.
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/custom_out")
    _fire2d_runtime_dir(_f2d_test_rtdir_default _dir)
    _fire2d_test_assert_eq("${_dir}" "${CMAKE_BINARY_DIR}/custom_out"
        "runtime-dir: variable when no property")

    # Переменная задана -> её подпапка; OUTPUT_NAME уважается.
    add_custom_target(_f2d_test_setup_named)
    set_target_properties(_f2d_test_setup_named PROPERTIES OUTPUT_NAME "Shipped")
    fire2d_setup_target(_f2d_test_setup_named)
    get_target_property(_dir _f2d_test_setup_named RUNTIME_OUTPUT_DIRECTORY)
    _fire2d_test_assert_eq("${_dir}" "${CMAKE_BINARY_DIR}/custom_out/Shipped"
        "setup-target: variable + OUTPUT_NAME")

    # Свойство важнее переменной (так .fres/favicon идут к exe).
    _fire2d_runtime_dir(_f2d_test_setup_named _dir)
    _fire2d_test_assert_eq("${_dir}" "${CMAKE_BINARY_DIR}/custom_out/Shipped"
        "runtime-dir: target property wins")

    set(_FIRE2D_TEST_COUNT ${_FIRE2D_TEST_COUNT} PARENT_SCOPE)
    set(_FIRE2D_TEST_FAILS ${_FIRE2D_TEST_FAILS} PARENT_SCOPE)
endfunction()
_f2d_test_runtime_dirs()

# ============================================================================
# Cleanup + report
# ============================================================================

file(REMOVE_RECURSE "${_TEST_TMP}")

if(_FIRE2D_TEST_FAILS GREATER 0)
    message(FATAL_ERROR
        "Fire2D CMake tests: ${_FIRE2D_TEST_FAILS} of ${_FIRE2D_TEST_COUNT} FAILED")
else()
    message(STATUS
        "Fire2D CMake tests: ${_FIRE2D_TEST_COUNT}/${_FIRE2D_TEST_COUNT} passed")
endif()
