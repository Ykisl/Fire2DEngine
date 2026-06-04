#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Audio/AudioSource.h"

#include <memory>
#include <mutex>
#include <string>
#include <cstdint>

// Опаковый TSF-указатель — чтобы не тащить tsf.h в публичный заголовок.
struct tsf;

namespace Fire2D {

class MidiTrack;

// SoundFont — обёртка над TinySoundFont (tsf).
// Загружает .sf2, умеет живой синтез (NoteOn/NoteOff) и рендер MIDI-файла.
//
// ВАЖНО: один и тот же SoundFont делит state (активные voices) между
// живым синтезом и воспроизведением MIDI. Если надо независимо — создавай
// отдельный SoundFont для MIDI.
//
// Thread-safety: все TSF-вызовы защищены внутренним мьютексом. Игровой поток
// вызывает NoteOn/NoteOff, audio-thread рендерит. Контенция минимальна
// (tsf_render занимает ~мс для типичных буферов).
class FIRE2D_EXPORT SoundFont : public std::enable_shared_from_this<SoundFont> {
public:
    // Загрузить .sf2 из файла. targetSampleRate должен совпадать с AudioEngine.
    static std::shared_ptr<SoundFont> FromFile(const std::string& path,
                                               uint32_t targetSampleRate);

    // Загрузить из памяти (полезно если встраиваешь SF2 в ассеты).
    static std::shared_ptr<SoundFont> FromMemory(const void* data, size_t size,
                                                  uint32_t targetSampleRate);

    ~SoundFont();

    // --- Живой синтез (thread-safe) --------------------------------------
    // preset — номер пресета (0..PresetCount()-1), НЕ MIDI program.
    // Используй MidiProgramToPreset для маппинга program → preset.
    // velocity в [0..1].
    void NoteOn(int preset, int midiKey, float velocity);
    void NoteOff(int preset, int midiKey);
    void NoteOffAll();                    // стоп всех нот
    void ResetChannelState();              // сброс всего состояния TSF

    // Маппинг MIDI program-number → TSF preset (bank=0 по умолчанию).
    // Возвращает -1 если пресет не найден.
    int MidiProgramToPreset(int bank, int program) const;

    // --- Информация -------------------------------------------------------
    int PresetCount() const;
    std::string PresetName(int preset) const;
    uint32_t SampleRate() const { return m_SampleRate; }

    // --- Получить AudioSource, рендерящий активные voices ---------------
    // Добавь в AudioEngine, иначе голоса никто не услышит.
    std::shared_ptr<AudioSource> CreateSource();

    // --- MIDI ----------------------------------------------------------
    // Удобство: загрузить .mid и получить MidiTrack. Трек уже использует
    // этот SoundFont и готов для AudioEngine::AddSource.
    std::shared_ptr<MidiTrack> PlayMidi(const std::string& path, bool loop = false);

private:
    SoundFont() = default;
    friend class SoundFontSource;
    friend class MidiTrack;

    // TSF-вызовы идут под m_Mutex из любого потока. Render обёрнут тоже.
    // Это простая модель — lock contention низкий в реальных сценариях.
    void Render(float* out, uint32_t frames);
    void ApplyMidiEventUnlocked(int channel, int status, int data1, int data2);

    struct tsf*  m_Tsf        = nullptr;
    uint32_t     m_SampleRate = 0;
    std::mutex   m_Mutex;
};

} // namespace Fire2D
