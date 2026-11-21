#include "Fire2D/Audio/AudioClip.h"
#include "Fire2D/Audio/Resampler.h"
#include "Fire2D/Core/Log.h"

#include "Audio/SoundDecoder.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Fire2D {

namespace {

int16_t ToInt16(float x) {
    x = std::clamp(x, -1.0f, 1.0f);
    return static_cast<int16_t>(std::lrintf(x * 32767.0f));
}

// float-PCM (interleaved, `channels`) с частотой `rate` -> клип с частотой
// `target` (0 - оставить). Петля [loopStart, loopEnd) в кадрах исходника;
// loopEnd = 0 - нет петли.
std::shared_ptr<AudioClip> BuildClip(std::vector<float> pcm, uint32_t channels, uint32_t rate,
                                     uint32_t target, uint64_t loopStart, uint64_t loopEnd) {
    if (channels < 1 || channels > 2 || rate == 0 || pcm.size() < channels) return nullptr;

    if (target && target != rate) {
        const double k = static_cast<double>(target) / rate;
        pcm = Resampler::Convert(pcm.data(), static_cast<uint32_t>(pcm.size() / channels),
                                 channels, rate, target);
        loopStart = static_cast<uint64_t>(std::llround(loopStart * k));
        loopEnd   = static_cast<uint64_t>(std::llround(loopEnd * k));
        rate      = target;
    }

    auto clip = std::make_shared<AudioClip>();
    clip->sampleRate = rate;
    clip->channels   = channels;
    clip->frames     = static_cast<uint32_t>(pcm.size() / channels);
    clip->samples.resize(static_cast<std::size_t>(clip->frames) * channels);
    for (std::size_t i = 0; i < clip->samples.size(); ++i) clip->samples[i] = ToInt16(pcm[i]);

    loopEnd = std::min<uint64_t>(loopEnd, clip->frames);
    if (loopStart < loopEnd && !(loopStart == 0 && loopEnd == clip->frames)) {
        clip->loopStart = static_cast<uint32_t>(loopStart);
        clip->loopEnd   = static_cast<uint32_t>(loopEnd);
    }
    return clip;
}

// Распаковка потока целиком (DecompressOnLoad) -> PCM16 в частоте `target`.
std::shared_ptr<AudioClip> Decompress(const IO::AudioClipData& data, uint32_t target) {
    if (data.frameCount > std::numeric_limits<uint32_t>::max()) {
        FIRE2D_ERROR("AudioClip: the sound is too long to decompress into memory");
        return nullptr;
    }
    auto dec = SoundDecoder::Create(data);
    if (!dec) return nullptr;

    const uint32_t frames = static_cast<uint32_t>(data.frameCount);
    std::vector<float> pcm(static_cast<std::size_t>(frames) * dec->Channels());
    const uint32_t got = dec->Read(pcm.data(), frames);
    if (got < frames) {
        FIRE2D_WARN("AudioClip: the sound stream ended early (" + std::to_string(got) + " of " +
                    std::to_string(frames) + " frames)");
        pcm.resize(static_cast<std::size_t>(got) * dec->Channels());
    }
    return BuildClip(std::move(pcm), dec->Channels(), dec->SampleRate(), target,
                     data.hasLoop ? data.loopStart : 0, data.hasLoop ? data.loopEnd : 0);
}

} // namespace

std::shared_ptr<AudioClip> AudioClip::Create(IO::AudioClipData data, uint32_t targetSampleRate) {
    std::string error;
    if (!data.IsValid(&error)) {
        FIRE2D_ERROR("AudioClip::Create: " + error);
        return nullptr;
    }
    if (data.loadType == IO::SoundLoadType::DecompressOnLoad) return Decompress(data, targetSampleRate);

    if (data.frameCount > std::numeric_limits<uint32_t>::max()) {
        FIRE2D_ERROR("AudioClip::Create: the sound is too long");
        return nullptr;
    }
    // Сжатый: данные живут в клипе, голоса декодируют их сами.
    auto compressed = std::make_shared<const IO::AudioClipData>(std::move(data));
    if (!SoundDecoder::Create(*compressed)) return nullptr;   // битый поток - отказ при загрузке, не тишина в игре

    auto clip = std::make_shared<AudioClip>();
    clip->sampleRate = compressed->sampleRate;
    clip->channels   = compressed->channels;
    clip->frames     = static_cast<uint32_t>(compressed->frameCount);
    if (compressed->hasLoop) {
        clip->loopStart = static_cast<uint32_t>(compressed->loopStart);
        clip->loopEnd   = static_cast<uint32_t>(compressed->loopEnd);
    }
    clip->loadType     = static_cast<AudioClipLoadType>(compressed->loadType);
    clip->m_Compressed = std::move(compressed);
    return clip;
}

std::shared_ptr<AudioClip> AudioClip::FromPCM(const std::vector<float>& pcm,
                                              uint32_t sampleRate,
                                              uint32_t channels)
{
    if (channels != 1 && channels != 2) {
        FIRE2D_ERROR("AudioClip::FromPCM: unsupported channel count (only 1 or 2)");
        return nullptr;
    }
    return BuildClip(pcm, channels, sampleRate, 0, 0, 0);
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
    return FromPCM(pcm, sampleRate, 1);
}

} // namespace Fire2D
