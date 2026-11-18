# Fire2DSoundc - offline компилятор звука: wav/flac/mp3/ogg → .fsnd.
#
# CLI поверх IO::CookSound движка (fire2dengine/src/IO/Sound/SoundCook.cpp):
# miniaudio декодирует исходник, Resampler движка (sinc) меняет частоту, QOA
# (Fire2DSoundCodec) кодирует, Ogg упаковывается как есть. Рантайм -
# AudioClip::FromMemory. Кук, ресемплер и реализация miniaudio - те же
# исходники, что в движке (одна конфигурация miniaudio), без линковки движка.

cmake_minimum_required(VERSION 3.24)

add_executable(Fire2DSoundc
    src/main.cpp
    ${PROJECT_SOURCE_DIR}/fire2dengine/src/IO/Sound/SoundCook.cpp
    # Ресемплер движка - один и тот же sinc в туле и в рантайме.
    ${PROJECT_SOURCE_DIR}/fire2dengine/src/Audio/Resampler.cpp
    ${PROJECT_SOURCE_DIR}/fire2dengine/src/ThirdParty/miniaudio_impl.cpp
)

target_include_directories(Fire2DSoundc PRIVATE
    src
    ${PROJECT_SOURCE_DIR}/fire2dengine/include                 # Fire2D/IO/Sound/*, Audio/Resampler.h
    ${PROJECT_BINARY_DIR}/fire2dengine/include                 # сгенерированный Fire2DExport.h
    ${PROJECT_SOURCE_DIR}/fire2dengine/src/ThirdParty/miniaudio
)
# Кук и Resampler.cpp собираются внутрь тула - FIRE2D_EXPORT пустой.
target_compile_definitions(Fire2DSoundc PRIVATE FIRE2D_STATIC_DEFINE)
target_compile_features(Fire2DSoundc PRIVATE cxx_std_20)

target_link_libraries(Fire2DSoundc PRIVATE Fire2DSoundCodec)

set_target_properties(Fire2DSoundc PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools")

if(EMSCRIPTEN)
    set_target_properties(Fire2DSoundc PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()
