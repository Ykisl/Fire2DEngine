#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Audio/VoiceSpatial.h"
#include "Fire2D/Audio/VoiceRampState.h"
#include <cstdint>

namespace Fire2D {

class AudioBus;

// Базовый интерфейс источника звука. Реализация производит stereo float32
// сэмплы (interleaved LR) по запросу AudioEngine'а из audio-thread'а.
//
// ВАЖНО: Render() вызывается на RT-thread - никаких аллокаций, file IO или
// незащищённых блокировок. Команды от игрового потока должны проходить через
// lock-free очередь или thread-safe API конкретной реализации.
class FIRE2D_EXPORT AudioVoice {
public:
    virtual ~AudioVoice() = default;

    // Срендерить `frames` stereo-кадров в `out` (interleaved LR float32).
    // Возвращает число фактически записанных кадров (может быть < frames
    // если источник закончился).
    virtual uint32_t Render(float* out, uint32_t frames) = 0;

    // Источник можно снять из миксера.
    virtual bool IsFinished() const = 0;

    // Попросить остановить воспроизведение. Следующий Render может вернуть 0.
    virtual void Stop() = 0;

    // Общая громкость (множитель). Применяется движком ПОСЛЕ Render.
    float volume = 1.0f;

    // Опциональная привязка к mixer bus'у. nullptr = звук идёт только под
    // master. Effective vol = source.volume × (bus ? bus->volume : 1) × master.
    // Получить bus через Audio::GetBus("SFX") / AudioEngine::GetOrCreateBus.
    AudioBus* bus = nullptr;

    // Запланированный старт: абсолютный DSP-кадр движка (AudioEngine::DspFrame),
    // с которого голос звучит; 0 - сразу. Микс не рендерит голос до этого кадра
    // и вступает с точностью до сэмпла внутри блока (Unity PlayScheduled).
    // Ставится до AddSource.
    uint64_t startFrame = 0;

    // Пространственные параметры. Пишет AudioSource-компонент из game-thread'а,
    // читает спатилайзер в OnData (audio-thread). spatial.spatializeEnabled =
    // false (дефолт) -> legacy scalar-путь: MidiTrack/SoundFont/AudioStream и
    // fire-and-forget one-shot'ы НЕ затронуты (байт-идентичны прежнему миксу).
    VoiceSpatial spatial;

    // Состояние гейн-рампы - ПРИВАТНОЕ для audio-thread'а (читает/пишет только
    // OnData). Сглаживает скачки пространственного гейна между блоками.
    VoiceRampState ramp;
};

} // namespace Fire2D
