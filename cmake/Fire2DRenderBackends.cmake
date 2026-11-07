# Fire2DRenderBackends.cmake - выбор GLES-провайдера контекста + копирование
# его runtime-файлов рядом с exe.
#
# ДВА независимых измерения:
#   RHI backend      - чем рисуем (сегодня один: gles3). Растёт отдельно.
#   Context provider - откуда берём GLES-контекст:
#       gles3  → родной драйвер: WGL (Windows), GLX/EGL (Linux), Cocoa (macOS)
#       angle  → ANGLE: EGL поверх D3D11 (Windows). Требует libEGL.dll +
#                libGLESv2.dll рядом с exe (см. fire2d_add_render_runtime).
#
# FIRE2D_RHI_BACKENDS - УПОРЯДОЧЕННЫЙ список: порядок = приоритет в рантайме
# (движок пробует провайдеры по очереди и остаётся на первом успешном).
# Дев-сборка без ANGLE: -DFIRE2D_RHI_BACKENDS=gles3
set(FIRE2D_RHI_BACKENDS "gles3;angle" CACHE STRING
    "GLES context providers in priority order: gles3;angle (angle = EGL/ANGLE on Windows)")

# fire2d_render_backend_enabled(<backend> <out-var>)
#   → TRUE если <backend> есть в FIRE2D_RHI_BACKENDS (регистр/пробелы терпим).
function(fire2d_render_backend_enabled backend out_var)
    set(_found FALSE)
    string(TOUPPER "${backend}" _needle)
    string(REPLACE "," ";" _list "${FIRE2D_RHI_BACKENDS}")
    foreach(_b IN LISTS _list)
        string(STRIP "${_b}" _b)
        string(TOUPPER "${_b}" _b)
        if(_b STREQUAL _needle)
            set(_found TRUE)
        endif()
    endforeach()
    set(${out_var} ${_found} PARENT_SCOPE)
endfunction()

# fire2d_apply_render_backends(<engine-target>)
#   Проставляет compile-definitions движку: какие провайдеры вообще собраны.
#   Оба могут быть собраны одновременно - рантайм тогда пробует по порядку.
function(fire2d_apply_render_backends target)
    if(NOT TARGET ${target})
        message(FATAL_ERROR
            "fire2d_apply_render_backends: TARGET ${target} не объявлен.")
    endif()

    fire2d_render_backend_enabled(gles3 _gles3)
    fire2d_render_backend_enabled(angle _angle)

    if(_gles3)
        target_compile_definitions(${target} PRIVATE FIRE2D_HAS_GL_NATIVE)
    endif()
    if(_angle AND WIN32)
        target_compile_definitions(${target} PRIVATE FIRE2D_HAS_GL_ANGLE)
    elseif(_angle AND NOT WIN32)
        message(STATUS
            "Fire2D: backend 'angle' запрошен, но поддерживается только на "
            "Windows - пропускаю (родной GLES останется).")
    endif()

    if(NOT _gles3 AND NOT (_angle AND WIN32))
        message(WARNING
            "Fire2D: FIRE2D_RHI_BACKENDS='${FIRE2D_RHI_BACKENDS}' не даёт ни "
            "одного доступного провайдера - собираю с родным GLES.")
        target_compile_definitions(${target} PRIVATE FIRE2D_HAS_GL_NATIVE)
    endif()
endfunction()

# fire2d_add_render_runtime(TARGET <t>)
#   Копирует runtime-файлы включённых бэкендов в папку exe (POST_BUILD):
#     angle (Windows) → libEGL.dll, libGLESv2.dll, d3dcompiler_47.dll
#                       из fire2dengine/external/angle/win64
#   Для 'gles3' (родной драйвер) копировать нечего.
#   Файлы попадают в target-property FIRE2D_RENDER_RUNTIME (для упаковки/CI).
# ВАЖНО: путь к модулю снимаем в переменную на этапе include - внутри
# function() CMAKE_CURRENT_LIST_DIR указывает на вызывающий CMakeLists.
set(FIRE2D_CMAKE_DIR "${CMAKE_CURRENT_LIST_DIR}" CACHE INTERNAL
    "Fire2D cmake modules directory")

function(fire2d_add_render_runtime)
    cmake_parse_arguments(RR "" "TARGET" "" ${ARGN})
    if(NOT RR_TARGET)
        message(FATAL_ERROR "fire2d_add_render_runtime: TARGET required")
    endif()

    set(_files "")
    fire2d_render_backend_enabled(angle _angle)
    if(_angle AND WIN32)
        set(_angle_dir
            "${FIRE2D_CMAKE_DIR}/../fire2dengine/external/angle/win64")
        foreach(_f libEGL.dll libGLESv2.dll d3dcompiler_47.dll)
            if(EXISTS "${_angle_dir}/${_f}")
                list(APPEND _files "${_angle_dir}/${_f}")
            else()
                message(WARNING
                    "fire2d_add_render_runtime: нет '${_angle_dir}/${_f}'. "
                    "ANGLE-фоллбэк не будет работать у конечного пользователя "
                    "(родной GLES останется). Файлы: libEGL.dll, libGLESv2.dll, "
                    "d3dcompiler_47.dll.")
            endif()
        endforeach()
    endif()

    if(NOT _files)
        return()
    endif()

    add_custom_command(TARGET ${RR_TARGET} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${RR_TARGET}>"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_files}
                "$<TARGET_FILE_DIR:${RR_TARGET}>"
        COMMENT "Fire2D: copy render backend runtime (ANGLE) → $<TARGET_FILE_DIR:${RR_TARGET}>"
        VERBATIM)

    set_property(TARGET ${RR_TARGET} APPEND PROPERTY
        FIRE2D_RENDER_RUNTIME ${_files})
endfunction()
