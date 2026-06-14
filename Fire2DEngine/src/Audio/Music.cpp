#include "Fire2D/Audio/Music.h"
#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Core/Log.h"

#include "miniaudio.h"

#include <cstring>

namespace Fire2D {

namespace {

uint32_t ResolveSampleRate(uint32_t requested) {
    if (requested != 0) return requested;
    if (auto* engine = Audio::Current()) return engine->SampleRate();
    return 0;   // 0 = native of file (ma_decoder default)
}

ma_decoder* AsDecoder(void* h) { return static_cast<ma_decoder*>(h); }

} // namespace

std::shared_ptr<Music> Music::FromMemory(const void* data, std::size_t size,
                                          uint32_t targetSampleRate)
{
    if (!data || size == 0) {
        FIRE2D_ERROR("Music::FromMemory: empty buffer");
        return nullptr;
    }

    auto music = std::shared_ptr<Music>(new Music());
    // Копируем bytes - decoder ссылается на них в течение жизни Music.
    music->m_OwnedBytes.assign(static_cast<const uint8_t*>(data),
                                static_cast<const uint8_t*>(data) + size);

    auto* dec = new ma_decoder{};
    const uint32_t sr = ResolveSampleRate(targetSampleRate);
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 2, sr);
    if (ma_decoder_init_memory(music->m_OwnedBytes.data(),
                                music->m_OwnedBytes.size(),
                                &cfg, dec) != MA_SUCCESS) {
        FIRE2D_ERROR("Music::FromMemory: ma_decoder_init_memory failed");
        delete dec;
        return nullptr;
    }

    ma_uint64 total = 0;
    ma_decoder_get_length_in_pcm_frames(dec, &total);   // 0 если streaming-only кодек

    music->m_DecoderHandle = dec;
    music->m_SampleRate    = dec->outputSampleRate;
    music->m_TotalFrames   = static_cast<uint64_t>(total);
    return music;
}

std::shared_ptr<Music> Music::FromFile(const std::string& path, uint32_t targetSampleRate) {
    auto music = std::shared_ptr<Music>(new Music());
    auto* dec = new ma_decoder{};
    const uint32_t sr = ResolveSampleRate(targetSampleRate);
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 2, sr);
    if (ma_decoder_init_file(path.c_str(), &cfg, dec) != MA_SUCCESS) {
        FIRE2D_ERROR(("Music::FromFile: ma_decoder_init_file failed for " + path).c_str());
        delete dec;
        return nullptr;
    }

    ma_uint64 total = 0;
    ma_decoder_get_length_in_pcm_frames(dec, &total);

    music->m_DecoderHandle = dec;
    music->m_SampleRate    = dec->outputSampleRate;
    music->m_TotalFrames   = static_cast<uint64_t>(total);
    return music;
}

Music::~Music() {
    if (m_DecoderHandle) {
        std::lock_guard<std::mutex> lk(m_DecoderMutex);
        ma_decoder_uninit(AsDecoder(m_DecoderHandle));
        delete AsDecoder(m_DecoderHandle);
        m_DecoderHandle = nullptr;
    }
}

uint32_t Music::Render(float* out, uint32_t frames) {
    if (m_Stopped.load() || !m_DecoderHandle) return 0;

    // Пауза - заполняем silence (чтоб engine не ловил `rendered < chunk`
    // как "источник закончился") и не двигаем cursor.
    if (!m_Playing.load()) {
        std::memset(out, 0, sizeof(float) * frames * 2);
        return frames;
    }

    std::lock_guard<std::mutex> lk(m_DecoderMutex);
    auto* dec = AsDecoder(m_DecoderHandle);

    uint32_t written = 0;
    while (written < frames) {
        ma_uint64 got = 0;
        ma_decoder_read_pcm_frames(dec, out + written * 2, frames - written, &got);
        if (got > 0) {
            written += static_cast<uint32_t>(got);
            m_Cursor.fetch_add(got, std::memory_order_relaxed);
        }
        if (written >= frames) break;

        // EOF - либо луп, либо stop.
        if (m_Loop.load()) {
            ma_decoder_seek_to_pcm_frame(dec, 0);
            m_Cursor.store(0, std::memory_order_relaxed);
            continue;
        }
        // Не loop'аем - заполним остаток тишиной, отметим finished.
        std::memset(out + written * 2, 0, sizeof(float) * (frames - written) * 2);
        m_Stopped.store(true);
        return frames;
    }
    return written;
}

void Music::Stop() {
    m_Stopped.store(true);
    m_Playing.store(false);
}

void Music::Play() {
    if (m_Stopped.load()) return;        // Stop - терминальное состояние
    m_Playing.store(true);
}

void Music::Pause() {
    m_Playing.store(false);
}

double Music::CurrentTime() const {
    if (m_SampleRate == 0) return 0.0;
    return static_cast<double>(m_Cursor.load()) / static_cast<double>(m_SampleRate);
}

double Music::Duration() const {
    if (m_SampleRate == 0 || m_TotalFrames == 0) return 0.0;
    return static_cast<double>(m_TotalFrames) / static_cast<double>(m_SampleRate);
}

void Music::Seek(double seconds) {
    if (!m_DecoderHandle || m_SampleRate == 0) return;
    if (seconds < 0.0) seconds = 0.0;

    const uint64_t targetFrame = static_cast<uint64_t>(seconds * m_SampleRate);

    std::lock_guard<std::mutex> lk(m_DecoderMutex);
    if (ma_decoder_seek_to_pcm_frame(AsDecoder(m_DecoderHandle), targetFrame) == MA_SUCCESS) {
        m_Cursor.store(targetFrame, std::memory_order_relaxed);
    }
}

} // namespace Fire2D
