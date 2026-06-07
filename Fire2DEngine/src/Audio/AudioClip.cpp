#include "Fire2D/Audio/AudioClip.h"
#include "Fire2D/Core/Log.h"

#include "miniaudio.h"

#include <cmath>
#include <cstring>

namespace Fire2D {

namespace {

// Общая логика — драйнит уже инициализированный ma_decoder в свежий
// AudioClip. uninit'ит decoder при выходе.
std::shared_ptr<AudioClip> DrainDecoder(ma_decoder& dec) {
    auto clip = std::shared_ptr<AudioClip>(new AudioClip());
    clip->sampleRate = dec.outputSampleRate;

    ma_uint64 totalFrames = 0;
    ma_decoder_get_length_in_pcm_frames(&dec, &totalFrames);

    if (totalFrames == 0) {
        // Streaming decoder (например MP3) не знает длины — читаем по chunk'ам.
        constexpr size_t kChunkFrames = 4096;
        std::vector<float> accum;
        while (true) {
            size_t before = accum.size();
            accum.resize(before + kChunkFrames * 2);
            ma_uint64 got = 0;
            ma_decoder_read_pcm_frames(&dec, accum.data() + before, kChunkFrames, &got);
            accum.resize(before + got * 2);
            if (got < kChunkFrames) break;
        }
        clip->frames  = static_cast<uint32_t>(accum.size() / 2);
        clip->samples = std::move(accum);
    } else {
        clip->frames = static_cast<uint32_t>(totalFrames);
        clip->samples.resize(totalFrames * 2);
        ma_uint64 read = 0;
        ma_decoder_read_pcm_frames(&dec, clip->samples.data(), totalFrames, &read);
        clip->samples.resize(read * 2);
        clip->frames = static_cast<uint32_t>(read);
    }

    ma_decoder_uninit(&dec);
    return clip;
}

} // namespace

std::shared_ptr<AudioClip> AudioClip::FromFile(const std::string& path, uint32_t targetSampleRate) {
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 2, targetSampleRate);
    ma_decoder dec;
    if (ma_decoder_init_file(path.c_str(), &cfg, &dec) != MA_SUCCESS) {
        FIRE2D_ERROR(("AudioClip::FromFile failed: " + path).c_str());
        return nullptr;
    }
    return DrainDecoder(dec);
}

std::shared_ptr<AudioClip> AudioClip::FromMemory(const void* data, std::size_t size,
                                                  uint32_t targetSampleRate) {
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 2, targetSampleRate);
    ma_decoder dec;
    if (ma_decoder_init_memory(data, size, &cfg, &dec) != MA_SUCCESS) {
        FIRE2D_ERROR("AudioClip::FromMemory: ma_decoder_init_memory failed");
        return nullptr;
    }
    return DrainDecoder(dec);
}

std::shared_ptr<AudioClip> AudioClip::FromPCM(std::vector<float> pcm,
                                              uint32_t sampleRate,
                                              uint32_t channels)
{
    auto clip = std::shared_ptr<AudioClip>(new AudioClip());
    clip->sampleRate = sampleRate;

    if (channels == 2) {
        clip->frames  = static_cast<uint32_t>(pcm.size() / 2);
        clip->samples = std::move(pcm);
    } else if (channels == 1) {
        // Моно → стерео (дублируем канал).
        clip->frames = static_cast<uint32_t>(pcm.size());
        clip->samples.resize(clip->frames * 2);
        for (uint32_t i = 0; i < clip->frames; ++i) {
            clip->samples[i*2 + 0] = pcm[i];
            clip->samples[i*2 + 1] = pcm[i];
        }
    } else {
        FIRE2D_ERROR("AudioClip::FromPCM: unsupported channel count (only 1 or 2)");
        return nullptr;
    }
    return clip;
}

std::shared_ptr<AudioClip> AudioClip::MakeSineBeep(float frequencyHz,
                                                   float durationSec,
                                                   uint32_t sampleRate)
{
    const uint32_t frames = static_cast<uint32_t>(durationSec * sampleRate);
    std::vector<float> pcm(frames);

    // Простейшая синусоида с fade-in/out чтоб не щёлкало на границах.
    const float twoPi = 6.28318530718f;
    const uint32_t fade = std::min<uint32_t>(frames / 20, sampleRate / 50); // ~20мс
    for (uint32_t i = 0; i < frames; ++i) {
        float amp = 0.4f;
        if (i < fade)              amp *= static_cast<float>(i) / fade;
        else if (i > frames - fade) amp *= static_cast<float>(frames - i) / fade;
        pcm[i] = amp * std::sin(twoPi * frequencyHz * i / sampleRate);
    }
    return FromPCM(std::move(pcm), sampleRate, 1);
}

// --- OneShotSource ----------------------------------------------------------

OneShotSource::OneShotSource(std::shared_ptr<AudioClip> clip, float vol) : m_Clip(std::move(clip)) {
    volume = vol;
}

uint32_t OneShotSource::Render(float* out, uint32_t frames) {
    if (!m_Clip || m_Cursor >= m_Clip->frames) return 0;
    uint32_t remaining = m_Clip->frames - m_Cursor;
    uint32_t toRender  = frames < remaining ? frames : remaining;
    std::memcpy(out, m_Clip->samples.data() + m_Cursor * 2, sizeof(float) * toRender * 2);
    m_Cursor += toRender;
    return toRender;
}

void OneShotSource::Stop() {
    m_Cursor = m_Clip ? m_Clip->frames : 0;
}

} // namespace Fire2D
