#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Audio/AudioSource.h"

#include <memory>
#include <string>
#include <cstdint>

// Опаковый tml_message — TinyMidiLoader message node.
struct tml_message;

namespace Fire2D {

class SoundFont;

// MidiTrack — проигрывает MIDI-файл через SoundFont.
// Как AudioSource: добавляется в AudioEngine и рендерит stereo сэмплы.
//
// Использование:
//   auto sf   = Assets::LoadSoundFont("piano.sf2");
//   auto midi = sf->PlayMidi("song.mid", /*loop*/ true);   // внутри AddSource
//   ...
//   midi->Stop();
class FIRE2D_EXPORT MidiTrack : public AudioSource {
public:
    // Обычно создаётся через SoundFont::PlayMidi, не руками.
    MidiTrack(std::shared_ptr<SoundFont> font, tml_message* midiHead, bool loop);
    ~MidiTrack() override;

    uint32_t Render(float* out, uint32_t frames) override;
    bool     IsFinished() const override { return m_Finished; }
    void     Stop() override;

    // Текущая позиция воспроизведения в миллисекундах.
    double PositionMs() const { return m_TimeMs; }

    // Длительность трека (прочтена из TML).
    double DurationMs() const { return m_DurationMs; }

private:
    std::shared_ptr<SoundFont> m_Font;
    tml_message*  m_Head     = nullptr; // владеем, tml_free при деструкторе
    tml_message*  m_Cursor   = nullptr; // следующий event к проигрыванию
    double        m_TimeMs   = 0.0;
    double        m_DurationMs = 0.0;
    bool          m_Loop     = false;
    bool          m_Finished = false;
};

} // namespace Fire2D
