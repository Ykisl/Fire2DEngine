# Fire2DIconc — offline кукер иконок: один PNG → платформенные артефакты.
#
# Декодирует source через stb_image (Fire2D::IO::DecodePng), area-average
# resize в нужные размеры, пишет:
#   - .fico  (F2DI runtime-блоб top-down RGBA8 для glfwSetWindowIcon)
#   - .cpp   (тот же блоб как C++ байт-массив: engine-default / project EMBED)
#   - .ico   (Windows exe-иконка: PNG-in-ICO для всех размеров, Win7+)
#   - .rc    (ресурс, ссылающийся на .ico → windres → иконка .exe)
#   - favicon .png (web)

cmake_minimum_required(VERSION 3.24)

add_executable(Fire2DIconc
    src/main.cpp
)

target_include_directories(Fire2DIconc PRIVATE
    src
    ${PROJECT_SOURCE_DIR}/Fire2DEngine/src/ThirdParty/stb  # stb_image + stb_image_write
    ${PROJECT_SOURCE_DIR}/Fire2DEngine/include             # Fire2D/IO/Icon|Image/*
)
target_compile_features(Fire2DIconc PRIVATE cxx_std_20)

set_target_properties(Fire2DIconc PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools")

if(EMSCRIPTEN)
    set_target_properties(Fire2DIconc PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()
