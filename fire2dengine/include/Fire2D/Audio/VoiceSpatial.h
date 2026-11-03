#pragma once

#include "Fire2D/Audio/AudioRolloffMode.h"
#include "Fire2D/Math/Vec3.h"

namespace Fire2D {

struct RolloffCurve;

// Пространственные параметры одного voice'а. Пишет AudioSource-компонент из
// game-thread'а (раз в кадр, OnLateUpdate); читает спатилайзер в OnData
// (audio-thread). Поля - простые скаляры/POD: каждый aligned-read без tear'а
// (тот же no-tear паттерн, что AudioVoice::volume / AudioBus::volume).
// Возможная torn-смесь полей за один блок безвредна (значения медленные,
// gain-ramp поглощает) - финального гейна нет в этой структуре, его считает
// спатилайзер.
//
// spatializeEnabled = false (дефолт) -> voice идёт по legacy scalar-пути в
// миксе. Только AudioSource-компонент над in-RAM AudioClip (lock-free Render)
// ставит true; MidiTrack/SoundFont/AudioStream и fire-and-forget 2D one-shot'ы
// остаются false (байт-идентичны прежнему миксу).
struct VoiceSpatial {
    bool spatializeEnabled = false;

    // Мировая позиция источника (для 3D-доли). Пишется компонентом.
    Math::Vec3 position{ 0.0f, 0.0f, 0.0f };

    // 0 = 2D (panStereo passthrough, без затухания), 1 = 3D (пан+затухание).
    float spatialBlend = 0.0f;

    // 2D-пан [-1..1] (Unity AudioSource.panStereo). Линейный -> центр = 0 dB.
    float panStereo = 0.0f;

    // Дистанции затухания + режим. Custom -> rolloffCurve (валиден пока voice
    // прикреплён; компонент владеет и ставит до Play, трактуется как immutable).
    float minDistance = 1.0f;
    float maxDistance = 500.0f;
    AudioRolloffMode    rolloffMode  = AudioRolloffMode::Logarithmic;
    const RolloffCurve* rolloffCurve = nullptr;
};

} // namespace Fire2D
