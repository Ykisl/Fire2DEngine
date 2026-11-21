# Fire2DProjectSettings.cmake - запечь project_settings/ проекта в бинарь.
#
# Usage:
#   fire2d_add_project_settings(TARGET <exe>
#                               DIR <folder>              # папка с конфигами
#                               [SYMBOL <C identifier>]   # default = TARGET
#                               [OUTPUT_DIR <dir>])
#
# Конвенция имён в DIR:
#   ProjectConfig.projectsettings          - базовый конфиг проекта (обязателен)
#   <Platform>PlatformConfig.projectsettings - оверрайд + платформенные поля
#       <Platform> = Windows | Web | Linux | Android  (fire2d_target_platform)
#
# Хелпер берёт ProjectConfig + (если файл есть) <Platform>PlatformConfig под
# текущую платформу и мёржит их Fire2DSettingsc'ом (платформа перекрывает базу).
# Результат - F2PS-блоб, эмитится .cpp с байт-массивом + static-init
# регистрацией через ProjectSettings::SetBakedBlob (как kShader_*/kIcon_Default).
#
# Без вызова - code-дефолты движка (DefaultCompany/App/0.1.0).

function(fire2d_add_project_settings)
    cmake_parse_arguments(PS "" "TARGET;DIR;SYMBOL;OUTPUT_DIR" "" ${ARGN})

    if(NOT PS_TARGET)
        message(FATAL_ERROR "fire2d_add_project_settings: TARGET обязателен")
    endif()
    if(NOT PS_DIR)
        message(FATAL_ERROR "fire2d_add_project_settings: DIR обязателен")
    endif()
    if(NOT TARGET Fire2DSettingsc)
        message(FATAL_ERROR "fire2d_add_project_settings: Fire2DSettingsc недоступен (FIRE2D_BUILD_TOOLS=OFF?).")
    endif()

    if(NOT IS_ABSOLUTE "${PS_DIR}")
        get_filename_component(PS_DIR "${PS_DIR}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()
    if(NOT PS_SYMBOL)
        set(PS_SYMBOL "${PS_TARGET}")
    endif()
    if(NOT PS_OUTPUT_DIR)
        set(PS_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/project_settings")
    endif()

    # Платформа сборки → имя платформенного конфига (windows -> Windows).
    fire2d_target_platform(_plat)
    string(SUBSTRING "${_plat}" 0 1 _first)
    string(SUBSTRING "${_plat}" 1 -1 _rest)
    string(TOUPPER "${_first}" _first)
    set(_plat "${_first}${_rest}")

    set(_base "${PS_DIR}/ProjectConfig.projectsettings")
    if(NOT EXISTS "${_base}")
        message(FATAL_ERROR "fire2d_add_project_settings: нет базового ${_base}")
    endif()

    # Аргументы кукера: база первой, затем (если есть) платформенный оверрайд.
    set(_inputs --input "${_base}")
    set(_deps "${_base}")
    set(_platCfg "${PS_DIR}/${_plat}PlatformConfig.projectsettings")
    if(EXISTS "${_platCfg}")
        list(APPEND _inputs --input "${_platCfg}")
        list(APPEND _deps "${_platCfg}")
    endif()

    set(_cpp "${PS_OUTPUT_DIR}/${PS_TARGET}_projectsettings.cpp")
    add_custom_command(
        OUTPUT "${_cpp}"
        COMMAND $<TARGET_FILE:Fire2DSettingsc>
                ${_inputs}
                --emit-cpp "${_cpp}"
                --symbol ${PS_SYMBOL}
                --register
        DEPENDS ${_deps} Fire2DSettingsc
        COMMENT "Fire2DSettingsc: ${PS_TARGET} project_settings (${_plat})"
        VERBATIM)

    target_sources(${PS_TARGET} PRIVATE "${_cpp}")
    add_custom_target(${PS_TARGET}_project_settings DEPENDS "${_cpp}")
    add_dependencies(${PS_TARGET} ${PS_TARGET}_project_settings)
endfunction()
