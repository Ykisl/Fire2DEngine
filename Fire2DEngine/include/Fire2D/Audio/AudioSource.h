#pragma once

#include "Fire2D/Fire2DExport.h"
#include <cstdint>

namespace Fire2D {

class AudioBus;

// Базовый интерфейс источника звука. Реализация производит stereo float32
// сэмплы (interleaved LR) по запросу AudioEngine'а из audio-thread'а.
//
// ВАЖНО: Render() вызывается на RT-thread — никаких аллокаций, file IO или
// незащищённых блокировок. Команды от игрового потока должны проходить через
// lock-free очередь или thread-safe API конкретной реализации.
class FIRE2D_EXPORT AudioSource {
public:
    virtual ~AudioSource() = default;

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
};

} // namespace Fire2D
