#pragma once

#include <cstdint>

namespace Fire2D {

class AudioBus;

// Что делать, когда клип уже звучит maxInstances раз.
enum class AudioStealMode : uint8_t {
    StopOldest,   // самый старый экземпляр быстро гаснет (без щелчка), новый играет
    RejectNew,    // новый не играет (handle невалиден)
};

// Параметры одного проигрывания клипа: Audio::Play / PlayClipAtPoint /
// AudioSource::PlayOneShot. Все поля опциональны - дефолт = "просто сыграть".
//
//   AudioPlayParams p;
//   p.bus          = Audio::GetBus("SFX");
//   p.pitchRandom  = 0.06f;   // каждый шаг чуть другой - нет "пулемёта"
//   p.volumeRandom = 0.1f;
//   p.maxInstances = 3;       // 30 монет за кадр -> 3 чистых звона
//   Audio::Play(coin, p);
struct AudioPlayParams {
    // --- Громкость и высота ---
    float volume       = 1.0f;
    float volumeRandom = 0.0f;   // ± доля: 0.1 -> volume * [0.9, 1.1]
    float pitch        = 1.0f;   // множитель скорости: 2 - октава вверх и вдвое быстрее
    float pitchRandom  = 0.0f;   // ± доля: 0.06 -> pitch * [0.94, 1.06] (~±1 полутон)

    // --- Старт ---
    float  delay        = 0.0f;  // сек от сейчас, с точностью до сэмпла (Unity PlayDelayed)
    double startDspTime = 0.0;   // абсолютное Audio::DspTime() старта (PlayScheduled); 0 - нет
    float  startTime    = 0.0f;  // начать с этой позиции клипа, сек
    bool   randomStart  = false; // со случайной позиции (одинаковые эмбиент-петли не в унисон)
    float  fadeIn       = 0.0f;  // нарастание с нуля, сек
    bool   loop         = false; // зациклить (уважает петлю клипа; стоп - через handle)

    AudioBus* bus = nullptr;     // nullptr - только master

    // --- Лимиты на одинаковые звуки (считаются по клипу, на весь движок) ---
    int            maxInstances = 0;     // одновременно звучащих экземпляров; 0 - без лимита
    AudioStealMode steal        = AudioStealMode::StopOldest;
    float          cooldown     = 0.0f;  // мин. интервал между стартами клипа, сек
};

} // namespace Fire2D
