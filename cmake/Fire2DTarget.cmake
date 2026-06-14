# fire2d_setup_target - convention helpers для game/demo targets.
#
# Что делает:
#   1. Ставит per-target RUNTIME_OUTPUT_DIRECTORY:
#        ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/<TargetName>/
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

    set_target_properties(${target} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/${_name}")

    if(WIN32)
        set_target_properties(${target} PROPERTIES
            WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>)
    endif()
endfunction()
