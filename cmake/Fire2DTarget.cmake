# fire2d_setup_target - convention helpers для game/demo targets.
#
# Что делает:
#   1. Ставит per-target RUNTIME_OUTPUT_DIRECTORY:
#        ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/<TargetName>/
#      (переменная не задана - игра подключила движок через add_subdirectory
#      и сама её не ставила - тогда ${CMAKE_BINARY_DIR}/bin/<TargetName>/,
#      как у движка; раньше пустая переменная давала /<TargetName> - корень диска)
#      → .exe, .fres и любые run-time артефакты идут в одну изолированную
#      папку (легко зашиппить = скопировать всю подпапку).
#   2. На Windows: WIN32_EXECUTABLE = TRUE в non-Debug билдах (без console).
#
# Использование:
#   add_executable(MyGame src/Main.cpp)
#   target_link_libraries(MyGame PRIVATE Fire2D::Engine)
#   fire2d_setup_target(MyGame)
#
#   # Asset pipeline автоматом подхватит per-target dir для .fres bundle:
#   fire2d_add_pack(TARGET MyGame)
#
# Результат: build/<preset>/bin/MyGame/{MyGame.exe, MyGame.fres, ...}.

function(fire2d_setup_target target)
    if(NOT TARGET ${target})
        message(FATAL_ERROR
            "fire2d_setup_target: TARGET ${target} не объявлен. "
            "Вызывай ПОСЛЕ add_executable.")
    endif()

    get_target_property(_name ${target} OUTPUT_NAME)
    if(NOT _name)
        set(_name "${target}")
    endif()

    set(_base "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
    if(NOT _base)
        set(_base "${CMAKE_BINARY_DIR}/bin")
    endif()

    set_target_properties(${target} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${_base}/${_name}")

    if(WIN32)
        set_target_properties(${target} PROPERTIES
            WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>)
    endif()
endfunction()

# _fire2d_runtime_dir(<target> <out-var>) - каталог, куда ляжет exe target'а
# (туда же хелперы кладут .fres, favicon и т.п.):
#   1. свойство RUNTIME_OUTPUT_DIRECTORY (fire2d_setup_target / вручную);
#   2. переменная CMAKE_RUNTIME_OUTPUT_DIRECTORY;
#   3. BINARY_DIR target'а - дефолт CMake для single-config генераторов
#      (Ninja / Makefiles; multi-config кладёт exe в подпапку конфигурации).
function(_fire2d_runtime_dir target out_var)
    get_target_property(_dir ${target} RUNTIME_OUTPUT_DIRECTORY)
    if(NOT _dir)
        set(_dir "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
    endif()
    if(NOT _dir)
        get_target_property(_dir ${target} BINARY_DIR)
    endif()
    set(${out_var} "${_dir}" PARENT_SCOPE)
endfunction()
