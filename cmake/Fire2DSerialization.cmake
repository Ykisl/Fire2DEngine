# Fire2DSerialization - сериализация движка (IO::Serialization): JSON - дерево
# Value, разбор/вывод, Pointer/Merge Patch, структуры одной строкой (FIRE2D_JSON),
# файлы. Свой код, без сторонних библиотек.
#
# Статическая библиотека (как Fire2DCompression): линкуют Fire2DEngine (PUBLIC -
# игры зовут IO::Serialization::Json напрямую) и программы без движка (редактор,
# свои тулы). Заголовки - fire2dengine/include/Fire2D/IO/Serialization/ (без
# FIRE2D_EXPORT). Из движка нужны только header-only Math/Color.

set(_FIRE2D_SERIALIZATION_DIR "${CMAKE_CURRENT_SOURCE_DIR}/fire2dengine")

add_library(Fire2DSerialization STATIC
    "${_FIRE2D_SERIALIZATION_DIR}/src/IO/Serialization/Json/Value.cpp"
    "${_FIRE2D_SERIALIZATION_DIR}/src/IO/Serialization/Json/ValuePath.cpp"
    "${_FIRE2D_SERIALIZATION_DIR}/src/IO/Serialization/Json/Parser.cpp"
    "${_FIRE2D_SERIALIZATION_DIR}/src/IO/Serialization/Json/Writer.cpp"
    "${_FIRE2D_SERIALIZATION_DIR}/src/IO/Serialization/Json/Naming.cpp"
    "${_FIRE2D_SERIALIZATION_DIR}/src/IO/Serialization/Json/ReadContext.cpp"
    "${_FIRE2D_SERIALIZATION_DIR}/src/IO/Serialization/Json/File.cpp"
)

target_include_directories(Fire2DSerialization PUBLIC
    $<BUILD_INTERFACE:${_FIRE2D_SERIALIZATION_DIR}/include>)
target_compile_features(Fire2DSerialization PUBLIC cxx_std_20)
# Json::SaveFile(compress) / LoadFile - кадры LZ4.
target_link_libraries(Fire2DSerialization PUBLIC Fire2DCompression)

# MSVC: FIRE2D_JSON-макросы используют __VA_OPT__ - он есть только у стандартного
# препроцессора (/Zc:preprocessor); заголовки - UTF-8. PUBLIC: нужно и коду игры.
target_compile_options(Fire2DSerialization PUBLIC
    "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/Zc:preprocessor;/utf-8>")

if(MSVC)
    target_compile_options(Fire2DSerialization PRIVATE /W4 /permissive-)
else()
    target_compile_options(Fire2DSerialization PRIVATE -Wall -Wextra -Wpedantic)
endif()

set_target_properties(Fire2DSerialization PROPERTIES POSITION_INDEPENDENT_CODE ON)

unset(_FIRE2D_SERIALIZATION_DIR)
