# Fire2DIcon.cmake - иконка приложения под целевую платформу.
#
# Usage:
#   fire2d_add_icon(TARGET <exe>
#                   [ICON <path>]       # source PNG; default = иконка движка
#                   [SIZES 16,32,48,256]
#                   [OUTPUT_DIR <dir>]) # default per-target Library/
#
# Что делает (Fire2DIconc пёчёт из одного PNG нужный формат под платформу):
#   Windows : <t>_icon.ico + <t>_icon.rc → windres линкует иконку В EXE-ФАЙЛ
#             (Explorer/taskbar). Плюс <t>_icon.cpp (--register) → window-иконка
#             приложения тоже становится этой (через SetWindowIconOverride).
#   Web     : favicon-32.png рядом с <t>.html (shell.html несёт <link>).
#   Linux/* : <t>_icon.cpp (--register) → window-иконка через glfwSetWindowIcon.
#
# ZERO-CONFIG: без вызова этого хелпера любой таргет, линкующий Fire2D::Engine,
# уже получает дефолтную Fire2D window-иконку (kIcon_Default встроен в движок).
# fire2d_add_icon нужен ТОЛЬКО для override (своя иконка / exe-файл / favicon).
#
# Source-PNG может отличаться по платформе - оберни вызов в if(WIN32)/if(EMSCRIPTEN)
# с разным ICON; хелпер просто принимает ICON.

function(fire2d_add_icon)
    set(_one   TARGET ICON OUTPUT_DIR)
    set(_multi SIZES)
    cmake_parse_arguments(FI "" "${_one}" "${_multi}" ${ARGN})

    if(NOT FI_TARGET)
        message(FATAL_ERROR "fire2d_add_icon: TARGET обязателен")
    endif()
    if(NOT TARGET Fire2DIconc)
        message(FATAL_ERROR "fire2d_add_icon: Fire2DIconc недоступен (FIRE2D_BUILD_TOOLS=OFF?).")
    endif()

    # Source PNG: override проекта или дефолтная иконка движка. FUNCTION_LIST_DIR
    # = каталог этого .cmake (submodule-safe, без опоры на CMAKE_SOURCE_DIR).
    if(FI_ICON)
        if(NOT IS_ABSOLUTE "${FI_ICON}")
            get_filename_component(FI_ICON "${FI_ICON}" ABSOLUTE
                BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
        endif()
    else()
        set(FI_ICON "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../Fire2DEngine/assets/Fire2D_Icon.png")
    endif()

    # ВАЖНО: НЕ Library/ - иконочные .ico/.rc/.cpp линкуются (target_sources),
    # а НЕ пакуются в .fres. Library/ пакуется fire2d_add_pack'ом → артефакты
    # туда нельзя. Отдельный Icon/.
    if(NOT FI_OUTPUT_DIR)
        set(FI_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/Icon")
    endif()

    set(_sizes_arg)
    if(FI_SIZES)
        string(REPLACE ";" "," _csv "${FI_SIZES}")
        set(_sizes_arg --sizes "${_csv}")
    endif()

    set(_outputs)

    if(EMSCRIPTEN)
        get_target_property(_dir ${FI_TARGET} RUNTIME_OUTPUT_DIRECTORY)
        if(NOT _dir)
            set(_dir "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
        endif()
        set(_fav "${_dir}/favicon-32.png")
        add_custom_command(OUTPUT "${_fav}"
            COMMAND $<TARGET_FILE:Fire2DIconc> --input "${FI_ICON}" --favicon "${_fav}"
            DEPENDS "${FI_ICON}" Fire2DIconc
            COMMENT "Fire2DIconc: ${FI_TARGET} favicon" VERBATIM)
        list(APPEND _outputs "${_fav}")
    elseif(WIN32)
        # enable_language(RC) включён в корневом CMakeLists (Windows). Здесь
        # просто target_sources .rc → CMake гонит его через windres.
        set(_ico "${FI_OUTPUT_DIR}/${FI_TARGET}_icon.ico")
        set(_rc  "${FI_OUTPUT_DIR}/${FI_TARGET}_icon.rc")
        set(_cpp "${FI_OUTPUT_DIR}/${FI_TARGET}_icon.cpp")
        add_custom_command(OUTPUT "${_ico}" "${_rc}" "${_cpp}"
            COMMAND $<TARGET_FILE:Fire2DIconc> --input "${FI_ICON}"
                    --ico "${_ico}" --rc "${_rc}"
                    --emit-cpp "${_cpp}" --symbol ${FI_TARGET} --register ${_sizes_arg}
            DEPENDS "${FI_ICON}" Fire2DIconc
            COMMENT "Fire2DIconc: ${FI_TARGET} .ico/.rc + window override" VERBATIM)
        target_sources(${FI_TARGET} PRIVATE "${_rc}" "${_cpp}")
        list(APPEND _outputs "${_ico}" "${_rc}" "${_cpp}")
    else()
        set(_cpp "${FI_OUTPUT_DIR}/${FI_TARGET}_icon.cpp")
        add_custom_command(OUTPUT "${_cpp}"
            COMMAND $<TARGET_FILE:Fire2DIconc> --input "${FI_ICON}"
                    --emit-cpp "${_cpp}" --symbol ${FI_TARGET} --register ${_sizes_arg}
            DEPENDS "${FI_ICON}" Fire2DIconc
            COMMENT "Fire2DIconc: ${FI_TARGET} window icon override" VERBATIM)
        target_sources(${FI_TARGET} PRIVATE "${_cpp}")
        list(APPEND _outputs "${_cpp}")
    endif()

    if(_outputs)
        add_custom_target(${FI_TARGET}_Icon DEPENDS ${_outputs})
        add_dependencies(${FI_TARGET} ${FI_TARGET}_Icon)
    endif()
endfunction()
