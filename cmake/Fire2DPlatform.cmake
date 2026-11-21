# Fire2DPlatform.cmake - целевая платформа сборки ассетов.
#
#   fire2d_target_platform(<out>)   -> windows | linux | web | android
#
# По тулчейну (Android NDK -> android, Emscripten -> web, WIN32 -> windows,
# остальное -> linux); FIRE2D_TARGET_PLATFORM перекрывает (собрать пак под
# другую платформу). Имена - как у <Platform>PlatformConfig.projectsettings
# (с маленькой буквы) и у per-platform ключей .meta (`compression.android bc7`).
#
#   fire2d_target_rows_bottom_up(<out>)   -> TRUE | FALSE
#
# Порядок строк, который ждёт основной бэкенд рендера платформы: TRUE - снизу
# вверх (OpenGL / GLES / WebGL), FALSE - сверху вниз (Direct3D 12). Нужен
# блочно-сжатым текстурам: их строки нельзя перевернуть на заливке, кук
# кодирует картинку уже в порядке бэкенда. Windows - по первому бэкенду
# FIRE2D_RHI_BACKENDS; на GL-откате такие текстуры распаковываются на CPU.

set(FIRE2D_TARGET_PLATFORM "" CACHE STRING
    "Целевая платформа ассетов: windows | linux | web | android (пусто - по тулчейну)")

function(fire2d_target_platform OUT)
    if(FIRE2D_TARGET_PLATFORM)
        string(TOLOWER "${FIRE2D_TARGET_PLATFORM}" _p)
        if(NOT _p MATCHES "^(windows|linux|web|android)$")
            message(FATAL_ERROR "FIRE2D_TARGET_PLATFORM='${FIRE2D_TARGET_PLATFORM}': "
                                "ожидается windows | linux | web | android")
        endif()
    elseif(ANDROID)
        set(_p android)
    elseif(EMSCRIPTEN)
        set(_p web)
    elseif(WIN32)
        set(_p windows)
    else()
        set(_p linux)
    endif()
    set(${OUT} "${_p}" PARENT_SCOPE)
endfunction()

function(fire2d_target_rows_bottom_up OUT)
    fire2d_target_platform(_p)
    set(_bottomUp TRUE)
    if(_p STREQUAL "windows")
        string(REPLACE "," ";" _list "${FIRE2D_RHI_BACKENDS}")
        list(LENGTH _list _n)
        if(_n GREATER 0)
            list(GET _list 0 _first)
            string(STRIP "${_first}" _first)
            string(TOLOWER "${_first}" _first)
            if(_first STREQUAL "d3d12")
                set(_bottomUp FALSE)
            endif()
        endif()
    endif()
    set(${OUT} ${_bottomUp} PARENT_SCOPE)
endfunction()
