#include "Fire2D/Audio/AudioClip.h"
#include "Fire2D/Audio/Resampler.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/IO/Sound/Fsnd.h"

#include "Audio/SoundDecoder.h"

#include "miniaudio.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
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

std::shared_ptr<AudioClip> DecodeFsnd(const IO::FsndView& view, uint32_t target) {
    if (view.header.frameCount > std::numeric_limits<uint32_t>::max()) {
        FIRE2D_ERROR("AudioClip: .fsnd is too long to decompress into memory");
        return nullptr;
    }
    auto dec = SoundDecoder::Create(view);
    if (!dec) return nullptr;

    const uint32_t frames = static_cast<uint32_t>(view.header.frameCount);
    std::vector<float> pcm(static_cast<std::size_t>(frames) * dec->Channels());
    const uint32_t got = dec->Read(pcm.data(), frames);
    if (got < frames) {
        FIRE2D_WARN("AudioClip: .fsnd payload ended early (" + std::to_string(got) + " of " +
                    std::to_string(frames) + " frames)");
        pcm.resize(static_cast<std::size_t>(got) * dec->Channels());
    }
    const bool loop = view.HasLoop();
    return BuildClip(std::move(pcm), dec->Channels(), dec->SampleRate(), target,
                     loop ? view.header.loopStart : 0, loop ? view.header.loopEnd : 0);
}

// Исходный файл (dev-итерация): miniaudio декодирует в родных каналах и
// частоте (больше двух каналов - сводит в стерео), частоту приводит наш sinc.
std::shared_ptr<AudioClip> DecodeSource(const void* data, std::size_t size, uint32_t target) {
    ma_decoder dec;
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 0, 0);
    if (ma_decoder_init_memory(data, size, &cfg, &dec) != MA_SUCCESS) {
        FIRE2D_ERROR("AudioClip::FromMemory: unknown audio format (not .fsnd/wav/ogg/mp3/flac)");
        return nullptr;
    }
    if (dec.outputChannels > 2) {
        ma_decoder_uninit(&dec);
        cfg = ma_decoder_config_init(ma_format_f32, 2, 0);
        if (ma_decoder_init_memory(data, size, &cfg, &dec) != MA_SUCCESS) return nullptr;
    }
    const uint32_t channels = dec.outputChannels;
    const uint32_t rate     = dec.outputSampleRate;

    std::vector<float> pcm;
    constexpr ma_uint64 kChunk = 4096;
    for (;;) {
        const std::size_t before = pcm.size();
        pcm.resize(before + kChunk * channels);
        ma_uint64 got = 0;
        ma_decoder_read_pcm_frames(&dec, pcm.data() + before, kChunk, &got);
        pcm.resize(before + static_cast<std::size_t>(got) * channels);
        if (got < kChunk) break;
    }
    ma_decoder_uninit(&dec);
    return BuildClip(std::move(pcm), channels, rate, target, 0, 0);
}

} // namespace

std::shared_ptr<AudioClip> AudioClip::FromFile(const std::string& path, uint32_t targetSampleRate) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        FIRE2D_ERROR("AudioClip::FromFile: cannot open " + path);
        return nullptr;
    }
    const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    auto clip = FromMemory(bytes.data(), bytes.size(), targetSampleRate);
    if (!clip) FIRE2D_ERROR("AudioClip::FromFile failed: " + path);
    return clip;
}

std::shared_ptr<AudioClip> AudioClip::FromFsnd(const void* data, std::size_t size,
                                                std::vector<uint8_t>* owned,
                                                uint32_t targetSampleRate) {
    IO::FsndView view;
    const char* why = nullptr;
    if (!IO::ParseFsnd(data, size, view, &why)) {
        FIRE2D_ERROR(std::string("AudioClip: ") + why);
        return nullptr;
    }
    if (view.header.loadType == IO::SoundLoadType::DecompressOnLoad)
        return DecodeFsnd(view, targetSampleRate);

    if (view.header.frameCount > std::numeric_limits<uint32_t>::max()) {
        FIRE2D_ERROR("AudioClip: .fsnd is too long");
        return nullptr;
    }
    // Сжатый: blob живёт в клипе (забираем буфер без копии, если он наш).
    auto blob = owned
        ? std::make_shared<const std::vector<uint8_t>>(std::move(*owned))
        : std::make_shared<const std::vector<uint8_t>>(static_cast<const uint8_t*>(data),
                                                       static_cast<const uint8_t*>(data) + size);
    IO::FsndView own;
    IO::ParseFsnd(blob->data(), blob->size(), own);
    if (!SoundDecoder::Create(own)) return nullptr;   // битый payload - отказ при загрузке, не тишина в игре

    auto clip = std::make_shared<AudioClip>();
    clip->sampleRate = own.header.sampleRate;
    clip->channels   = own.header.channels;
    clip->frames     = static_cast<uint32_t>(own.header.frameCount);
    if (own.HasLoop()) {
        clip->loopStart = static_cast<uint32_t>(own.header.loopStart);
        clip->loopEnd   = static_cast<uint32_t>(own.header.loopEnd);
    }
    clip->loadType  = static_cast<AudioClipLoadType>(own.header.loadType);
    clip->m_Encoded = std::move(blob);
    return clip;
}

std::shared_ptr<AudioClip> AudioClip::FromMemory(const void* data, std::size_t size,
                                                  uint32_t targetSampleRate) {
    if (!data || size == 0) return nullptr;
    if (IO::IsFsnd(data, size)) return FromFsnd(data, size, nullptr, targetSampleRate);
    return DecodeSource(data, size, targetSampleRate);
}

std::shared_ptr<AudioClip> AudioClip::FromBytes(std::vector<uint8_t> bytes, uint32_t targetSampleRate) {
    if (bytes.empty()) return nullptr;
    if (IO::IsFsnd(bytes.data(), bytes.size()))
        return FromFsnd(bytes.data(), bytes.size(), &bytes, targetSampleRate);
    return DecodeSource(bytes.data(), bytes.size(), targetSampleRate);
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
