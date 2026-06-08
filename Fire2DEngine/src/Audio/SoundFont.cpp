#include "Fire2D/Audio/SoundFont.h"
#include "Fire2D/Audio/MidiTrack.h"
#include "Fire2D/Core/AssetManager.h"
#include "Fire2D/Core/Log.h"

#include "tsf.h"
#include "tml.h"

#include <cstring>

namespace Fire2D {

// --- SoundFontSource --------------------------------------------------------
// AudioSource, который рендерит активные voices SoundFont'а.
class SoundFontSource : public AudioSource {
public:
    explicit SoundFontSource(std::shared_ptr<SoundFont> font) : m_Font(std::move(font)) {}

    uint32_t Render(float* out, uint32_t frames) override {
        if (!m_Font || !m_Running) return 0;
        m_Font->Render(out, frames);
        return frames;
    }

    bool IsFinished() const override { return !m_Running; }
    void Stop() override             { m_Running = false; }

private:
    std::shared_ptr<SoundFont> m_Font;
    bool m_Running = true;
};

// --- SoundFont --------------------------------------------------------------

std::shared_ptr<SoundFont> SoundFont::FromFile(const std::string& path, uint32_t targetSampleRate) {
    tsf* t = tsf_load_filename(path.c_str());
    if (!t) {
        FIRE2D_ERROR(("SoundFont::FromFile failed: " + path).c_str());
        return nullptr;
    }
    tsf_set_output(t, TSF_STEREO_INTERLEAVED, static_cast<int>(targetSampleRate), 0.0f);

    auto sf = std::shared_ptr<SoundFont>(new SoundFont());
    sf->m_Tsf        = t;
    sf->m_SampleRate = targetSampleRate;
    return sf;
}

std::shared_ptr<SoundFont> SoundFont::FromMemory(const void* data, size_t size, uint32_t targetSampleRate) {
    tsf* t = tsf_load_memory(data, static_cast<int>(size));
    if (!t) {
        FIRE2D_ERROR("SoundFont::FromMemory failed");
        return nullptr;
    }
    tsf_set_output(t, TSF_STEREO_INTERLEAVED, static_cast<int>(targetSampleRate), 0.0f);

    auto sf = std::shared_ptr<SoundFont>(new SoundFont());
    sf->m_Tsf        = t;
    sf->m_SampleRate = targetSampleRate;
    return sf;
}

SoundFont::~SoundFont() {
    if (m_Tsf) tsf_close(m_Tsf);
}

void SoundFont::NoteOn(int preset, int midiKey, float velocity) {
    std::lock_guard<std::mutex> lk(m_Mutex);
    if (m_Tsf) tsf_note_on(m_Tsf, preset, midiKey, velocity);
}

void SoundFont::NoteOff(int preset, int midiKey) {
    std::lock_guard<std::mutex> lk(m_Mutex);
    if (m_Tsf) tsf_note_off(m_Tsf, preset, midiKey);
}

void SoundFont::NoteOffAll() {
    std::lock_guard<std::mutex> lk(m_Mutex);
    if (m_Tsf) tsf_note_off_all(m_Tsf);
}

void SoundFont::ResetChannelState() {
    std::lock_guard<std::mutex> lk(m_Mutex);
    if (m_Tsf) tsf_reset(m_Tsf);
}

int SoundFont::MidiProgramToPreset(int bank, int program) const {
    return m_Tsf ? tsf_get_presetindex(m_Tsf, bank, program) : -1;
}

int SoundFont::PresetCount() const {
    return m_Tsf ? tsf_get_presetcount(m_Tsf) : 0;
}

std::string SoundFont::PresetName(int preset) const {
    if (!m_Tsf) return {};
    const char* n = tsf_get_presetname(m_Tsf, preset);
    return n ? std::string(n) : std::string();
}

void SoundFont::Render(float* out, uint32_t frames) {
    std::lock_guard<std::mutex> lk(m_Mutex);
    if (!m_Tsf) return;
    tsf_render_float(m_Tsf, out, static_cast<int>(frames), /*flag_mixing=*/0);
}

void SoundFont::ApplyMidiEventUnlocked(int channel, int status, int data1, int data2) {
    // Вызывается из MidiTrack::Render, который УЖЕ держит m_Mutex через Render().
    // Поэтому здесь lock НЕ берём.
    if (!m_Tsf) return;

    switch (status) {
        case 0x80: // Note Off
            tsf_channel_note_off(m_Tsf, channel, data1);
            break;
        case 0x90: // Note On (velocity 0 = note off)
            if (data2 == 0) tsf_channel_note_off(m_Tsf, channel, data1);
            else            tsf_channel_note_on(m_Tsf, channel, data1, data2 / 127.0f);
            break;
        case 0xB0: // Control Change
            tsf_channel_midi_control(m_Tsf, channel, data1, data2);
            break;
        case 0xC0: // Program Change
            tsf_channel_set_presetnumber(m_Tsf, channel, data1, channel == 9);
            break;
        case 0xE0: // Pitch Bend (14-bit LSB + MSB*128)
            tsf_channel_set_pitchwheel(m_Tsf, channel, data1 + (data2 << 7));
            break;
        default:
            break;
    }
}

std::shared_ptr<AudioSource> SoundFont::CreateSource() {
    return std::make_shared<SoundFontSource>(shared_from_this());
}

std::shared_ptr<MidiTrack> SoundFont::PlayMidi(const std::string& path, bool loop) {
    // Через AssetManager::ReadAssetBytes → VFS-aware (поддержка fres:// и
    // disk fallback). tml_load_filename ходит мимо нашей FileSystem'ы и
    // ломается на любой fres://-URI.
    std::vector<uint8_t> bytes;
    if (!AssetManager::ReadAssetBytes(path, bytes)) {
        FIRE2D_ERROR(("SoundFont::PlayMidi: cannot read " + path).c_str());
        return nullptr;
    }
    tml_message* head = tml_load_memory(bytes.data(), static_cast<int>(bytes.size()));
    if (!head) {
        FIRE2D_ERROR(("SoundFont::PlayMidi: tml parse failed for " + path).c_str());
        return nullptr;
    }
    return std::make_shared<MidiTrack>(shared_from_this(), head, loop);
}

} // namespace Fire2D
