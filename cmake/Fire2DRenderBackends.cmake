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
# d3d12 - Direct3D 12 (Windows): окно без GL-контекста, swapchain DXGI. Первым:
# не поднялся (нет D3D12 / драйвера) - Application откатывается на GL.
set(FIRE2D_RHI_BACKENDS "d3d12;gles3;angle" CACHE STRING
    "Render backends in priority order: d3d12;gles3;angle (d3d12 = Direct3D 12, angle = EGL/ANGLE; Windows)")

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
    fire2d_render_backend_enabled(d3d12 _d3d12)

    # Direct3D 12: исходники бэкенда + define. d3d12.dll/dxgi.dll грузятся в
    # рантайме (без линковки) - exe стартует и там, где D3D12 нет.
    if(_d3d12 AND WIN32 AND NOT EMSCRIPTEN)
        target_compile_definitions(${target} PRIVATE FIRE2D_HAS_D3D12)
        target_sources(${target} PRIVATE
            ${FIRE2D_ENGINE_SOURCE_DIR}/src/RHI/D3D12/D3D12AccelerationStructure.cpp
            ${FIRE2D_ENGINE_SOURCE_DIR}/src/RHI/D3D12/D3D12Buffer.cpp
            ${FIRE2D_ENGINE_SOURCE_DIR}/src/RHI/D3D12/D3D12Common.cpp
            ${FIRE2D_ENGINE_SOURCE_DIR}/src/RHI/D3D12/D3D12CpuDescriptors.cpp
            ${FIRE2D_ENGINE_SOURCE_DIR}/src/RHI/D3D12/D3D12Device.cpp
            ${FIRE2D_ENGINE_SOURCE_DIR}/src/RHI/D3D12/D3D12DeviceCopy.cpp
            ${FIRE2D_ENGINE_SOURCE_DIR}/src/RHI/D3D12/D3D12DeviceDraw.cpp
            ${FIRE2D_ENGINE_SOURCE_DIR}/src/RHI/D3D12/D3D12DeviceRayTracing.cpp
            ${FIRE2D_ENGINE_SOURCE_DIR}/src/RHI/D3D12/D3D12DeviceTimers.cpp
            ${FIRE2D_ENGINE_SOURCE_DIR}/src/RHI/D3D12/D3D12DeviceResources.cpp
            ${FIRE2D_ENGINE_SOURCE_DIR}/src/RHI/D3D12/D3D12Formats.cpp
            ${FIRE2D_ENGINE_SOURCE_DIR}/src/RHI/D3D12/D3D12GpuDescriptorRing.cpp
            ${FIRE2D_ENGINE_SOURCE_DIR}/src/RHI/D3D12/D3D12Mips.cpp
            ${FIRE2D_ENGINE_SOURCE_DIR}/src/RHI/D3D12/D3D12Pipeline.cpp
            ${FIRE2D_ENGINE_SOURCE_DIR}/src/RHI/D3D12/D3D12RayTracingPipeline.cpp
            ${FIRE2D_ENGINE_SOURCE_DIR}/src/RHI/D3D12/D3D12RenderTarget.cpp
            ${FIRE2D_ENGINE_SOURCE_DIR}/src/RHI/D3D12/D3D12Shader.cpp
            ${FIRE2D_ENGINE_SOURCE_DIR}/src/RHI/D3D12/D3D12Texture.cpp
            ${FIRE2D_ENGINE_SOURCE_DIR}/src/RHI/D3D12/D3D12UploadRing.cpp
            ${FIRE2D_ENGINE_SOURCE_DIR}/src/RHI/D3D12/DxilSignature.cpp)
    endif()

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

    # Порядок устройств для рантайма (Application): d3d12 / gles3 (gles3 и angle -
    # один GL-бэкенд, их порядок между собой выбирает окно).
    set(_order "")
    string(REPLACE "," ";" _list "${FIRE2D_RHI_BACKENDS}")
    foreach(_b IN LISTS _list)
        string(STRIP "${_b}" _b)
        string(TOLOWER "${_b}" _b)
        if(_b STREQUAL "d3d12" AND WIN32 AND NOT EMSCRIPTEN)
            list(APPEND _order "d3d12")
        elseif((_b STREQUAL "gles3" OR _b STREQUAL "angle") AND NOT "gles3" IN_LIST _order)
            list(APPEND _order "gles3")
        endif()
    endforeach()
    if(NOT _order)
        set(_order "gles3")
    endif()
    list(JOIN _order "," _orderText)
    target_compile_definitions(${target} PRIVATE FIRE2D_RHI_ORDER="${_orderText}")

    if(NOT _gles3 AND NOT (_angle AND WIN32) AND NOT (_d3d12 AND WIN32))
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
