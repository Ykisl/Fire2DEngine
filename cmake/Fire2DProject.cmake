# Fire2DProject.cmake - единая точка идентичности проекта из project_settings/.
#
# Usage:
#   fire2d_add_project(TARGET <exe> DIR <project_settings-папка> [SYMBOL <id>])
#
# Делает ВСЁ из конфига (ProjectConfig + <Platform>PlatformConfig в DIR):
#   1. Запекает runtime-блоб (company/product/version/...) - fire2d_add_project_settings.
#   2. Иконка из поля `icon` (путь относительно DIR - иконка лежит в самой
#      project_settings/-папке) - гоняет fire2d_add_icon (window-иконка + Windows
#      .exe .ico). Нет поля - остаётся дефолтная иконка движка.
#   3. Windows: VERSIONINFO .rc из company/product/version/copyright/description →
#      windres → метаданные .exe (Explorer → Свойства → Подробно).
#
# Поддерживаемые поля конфига: company, product, version, icon, copyright,
# description (description пустой → product). Per-platform оверрайды работают
# (значение из <Platform>PlatformConfig перекрывает ProjectConfig).
#
# fire2d_add_project_settings / fire2d_add_icon остаются как low-level.

# Прочитать поле KEY из FILE (формат `key "value"`). Пусто если нет.
function(_fire2d_read_field OUTVAR FILE KEY)
    set(${OUTVAR} "" PARENT_SCOPE)
    if(EXISTS "${FILE}")
        file(READ "${FILE}" _content)
        if(_content MATCHES "(^|[\r\n])[ \t]*${KEY}[ \t]+\"([^\"]*)\"")
            set(${OUTVAR} "${CMAKE_MATCH_2}" PARENT_SCOPE)
        endif()
    endif()
endfunction()

# Разрешить поле: база + платформенный оверрайд (платформенный перекрывает).
function(_fire2d_resolve_field OUTVAR DIR PLAT KEY)
    _fire2d_read_field(_b "${DIR}/ProjectConfig.projectsettings" "${KEY}")
    _fire2d_read_field(_p "${DIR}/${PLAT}PlatformConfig.projectsettings" "${KEY}")
    if(_p STREQUAL "")
        set(${OUTVAR} "${_b}" PARENT_SCOPE)
    else()
        set(${OUTVAR} "${_p}" PARENT_SCOPE)
    endif()
endfunction()

function(fire2d_add_project)
    cmake_parse_arguments(FP "" "TARGET;DIR;SYMBOL" "" ${ARGN})
    if(NOT FP_TARGET)
        message(FATAL_ERROR "fire2d_add_project: TARGET обязателен")
    endif()
    if(NOT FP_DIR)
        message(FATAL_ERROR "fire2d_add_project: DIR обязателен")
    endif()

    set(_dirAbs "${FP_DIR}")
    if(NOT IS_ABSOLUTE "${_dirAbs}")
        get_filename_component(_dirAbs "${_dirAbs}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()

    if(EMSCRIPTEN)
        set(_plat Web)
    elseif(WIN32)
        set(_plat Windows)
    else()
        set(_plat Linux)
    endif()

    # 1. Runtime-блоб (переиспользуем low-level хелпер).
    if(FP_SYMBOL)
        fire2d_add_project_settings(TARGET ${FP_TARGET} DIR "${FP_DIR}" SYMBOL ${FP_SYMBOL})
    else()
        fire2d_add_project_settings(TARGET ${FP_TARGET} DIR "${FP_DIR}")
    endif()

    # 2. Иконка из поля `icon` (опционально). Путь относительно DIR -
    #    иконка живёт в самой project_settings/-папке (самодостаточная идентичность).
    _fire2d_resolve_field(_icon "${_dirAbs}" "${_plat}" "icon")
    if(NOT _icon STREQUAL "")
        set(_iconAbs "${_icon}")
        if(NOT IS_ABSOLUTE "${_iconAbs}")
            get_filename_component(_iconAbs "${_iconAbs}" ABSOLUTE BASE_DIR "${_dirAbs}")
        endif()
        if(EXISTS "${_iconAbs}")
            fire2d_add_icon(TARGET ${FP_TARGET} ICON "${_iconAbs}")
        else()
            message(WARNING "fire2d_add_project: icon '${_iconAbs}' не найден - пропускаю")
        endif()
    endif()

    # 3. Windows VERSIONINFO → метаданные .exe.
    if(WIN32 AND NOT EMSCRIPTEN)
        _fire2d_resolve_field(_company     "${_dirAbs}" "${_plat}" "company")
        _fire2d_resolve_field(_product     "${_dirAbs}" "${_plat}" "product")
        _fire2d_resolve_field(_version     "${_dirAbs}" "${_plat}" "version")
        _fire2d_resolve_field(_copyright   "${_dirAbs}" "${_plat}" "copyright")
        _fire2d_resolve_field(_description "${_dirAbs}" "${_plat}" "description")

        if(_company STREQUAL "")
            set(_company "DefaultCompany")
        endif()
        if(_product STREQUAL "")
            set(_product "App")
        endif()
        if(_version STREQUAL "")
            set(_version "0.0.0")
        endif()
        if(_description STREQUAL "")
            set(_description "${_product}")
        endif()

        # version "a.b.c" → числовые компоненты (недостающие = 0).
        set(FP_VER_MAJOR 0)
        set(FP_VER_MINOR 0)
        set(FP_VER_PATCH 0)
        string(REPLACE "." ";" _vparts "${_version}")
        list(LENGTH _vparts _vn)
        if(_vn GREATER 0)
            list(GET _vparts 0 FP_VER_MAJOR)
        endif()
        if(_vn GREATER 1)
            list(GET _vparts 1 FP_VER_MINOR)
        endif()
        if(_vn GREATER 2)
            list(GET _vparts 2 FP_VER_PATCH)
        endif()
        # очистить от не-цифр (на случай "0.3.1-win")
        string(REGEX REPLACE "[^0-9].*$" "" FP_VER_MAJOR "${FP_VER_MAJOR}")
        string(REGEX REPLACE "[^0-9].*$" "" FP_VER_MINOR "${FP_VER_MINOR}")
        string(REGEX REPLACE "[^0-9].*$" "" FP_VER_PATCH "${FP_VER_PATCH}")
        if(FP_VER_MAJOR STREQUAL "")
            set(FP_VER_MAJOR 0)
        endif()
        if(FP_VER_MINOR STREQUAL "")
            set(FP_VER_MINOR 0)
        endif()
        if(FP_VER_PATCH STREQUAL "")
            set(FP_VER_PATCH 0)
        endif()

        set(FP_COMPANY     "${_company}")
        set(FP_PRODUCT     "${_product}")
        set(FP_VERSION     "${_version}")
        set(FP_COPYRIGHT   "${_copyright}")
        set(FP_DESCRIPTION "${_description}")
        # OriginalFilename: genex в configure_file нельзя - берём OUTPUT_NAME.
        get_target_property(_outName ${FP_TARGET} OUTPUT_NAME)
        if(_outName)
            set(FP_ORIGINAL "${_outName}.exe")
        else()
            set(FP_ORIGINAL "${FP_TARGET}.exe")
        endif()

        set(_rc "${CMAKE_CURRENT_BINARY_DIR}/project_settings/${FP_TARGET}_versioninfo.rc")
        configure_file(
            "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/templates/Fire2DVersionInfo.rc.in"
            "${_rc}" @ONLY)
        target_sources(${FP_TARGET} PRIVATE "${_rc}")
    endif()
endfunction()
