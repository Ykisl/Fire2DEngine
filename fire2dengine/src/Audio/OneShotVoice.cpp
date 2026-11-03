#include "Fire2D/Audio/OneShotVoice.h"

#include "Fire2D/Audio/AudioClip.h"
#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Audio/Resampler.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/IO/Sound/Fsnd.h"

#include "Audio/SoundDecoder.h"

#include <algorithm>
#include <cstring>

namespace Fire2D {

namespace {

constexpr float    kInt16ToFloat = 1.0f / 32767.0f;   // симметрично энкоду (x * 32767): ±1 и 0 точные
constexpr uint32_t kInBlock      = 256;   // кадров входа ресемплера за раз
constexpr uint32_t kDecBlock     = 512;   // кадров декодера за раз
constexpr uint32_t kTail         = 128;   // >= полной ширины ядра Resampler'а

} // namespace

OneShotVoice::OneShotVoice(std::shared_ptr<AudioClip> clip, float vol, uint32_t outputRate)
    : m_Clip(std::move(clip)) {
    volume = vol;
    if (m_Clip && m_Clip->IsCompressed()) {
        IO::FsndView view;
        const auto* blob = m_Clip->EncodedBlob();
        if (IO::ParseFsnd(blob->data(), blob->size(), view)) m_Decoder = SoundDecoder::Create(view);
        if (m_Decoder) m_DecBuf.resize(static_cast<std::size_t>(kDecBlock) * m_Decoder->Channels());
        else FIRE2D_ERROR("OneShotVoice: cannot decode the compressed clip");
    }
    if (outputRate == 0 && Audio::Current()) outputRate = Audio::Current()->SampleRate();
    if (m_Clip && m_Clip->sampleRate && outputRate && m_Clip->sampleRate != outputRate) {
        m_Resampler = std::make_unique<Resampler>(2);
        m_Resampler->SetRates(m_Clip->sampleRate, outputRate);
        m_InBuf.resize(static_cast<std::size_t>(kInBlock) * 2);
        ResetResampler();
    }
}

OneShotVoice::~OneShotVoice() = default;

void OneShotVoice::Stop() {
    // game-thread: ставим ТОЛЬКО флаг, m_Cursor не трогаем (его двигает Render).
    m_Stopped.store(true, std::memory_order_relaxed);
}

void OneShotVoice::Restart() {
    m_Ended.store(false, std::memory_order_relaxed);
    m_Stopped.store(false, std::memory_order_relaxed);
    m_SeekFrame.store(0, std::memory_order_relaxed);
}

void OneShotVoice::SeekFrame(uint64_t frame) {
    m_SeekFrame.store(static_cast<int64_t>(frame), std::memory_order_relaxed);
}

bool OneShotVoice::IsActive() const {
    return !m_Stopped.load(std::memory_order_relaxed)
        && !m_Ended.load(std::memory_order_relaxed);
}

bool OneShotVoice::IsFinished() const {
    return m_Stopped.load(std::memory_order_relaxed)
        || m_Ended.load(std::memory_order_relaxed);
}

void OneShotVoice::ResetResampler() {
    if (!m_Resampler) return;
    m_Resampler->Reset();
    m_InFrames = m_InPos = 0;
    m_TailFrames = kTail;
    m_SourceDone = false;
}

uint32_t OneShotVoice::ReadPcm(float* out, uint32_t frames, uint32_t end) {
    const AudioClip& clip = *m_Clip;
    const uint32_t   n    = std::min(frames, end - m_Cursor);
    if (clip.channels == 1) {
        const int16_t* s = clip.samples.data() + m_Cursor;
        for (uint32_t i = 0; i < n; ++i) out[i * 2] = out[i * 2 + 1] = s[i] * kInt16ToFloat;
    } else {
        const int16_t* s = clip.samples.data() + static_cast<std::size_t>(m_Cursor) * 2;
        for (uint32_t i = 0; i < n * 2; ++i) out[i] = s[i] * kInt16ToFloat;
    }
    return n;
}

uint32_t OneShotVoice::ReadEncoded(float* out, uint32_t frames, uint32_t end) {
    const uint32_t want = std::min({ frames, end - m_Cursor, kDecBlock });
    const uint32_t n    = m_Decoder->Read(m_DecBuf.data(), want);
    if (m_Decoder->Channels() == 1) {
        for (uint32_t i = 0; i < n; ++i) out[i * 2] = out[i * 2 + 1] = m_DecBuf[i];
    } else {
        std::memcpy(out, m_DecBuf.data(), sizeof(float) * n * 2);
    }
    return n;
}

uint32_t OneShotVoice::ReadClip(float* out, uint32_t frames, bool loop) {
    const AudioClip& clip    = *m_Clip;
    const uint32_t   loopEnd = clip.LoopEndFrame();
    if (clip.IsCompressed() && !m_Decoder) return 0;

    uint32_t written = 0;
    while (written < frames) {
        const uint32_t end = loop ? loopEnd : clip.frames;
        if (m_Cursor >= end) {
            if (!loop) break;
            m_Cursor = clip.loopStart;
            if (m_Decoder) m_Decoder->Seek(m_Cursor);
        }
        float* dst = out + static_cast<std::size_t>(written) * 2;
        const uint32_t n = m_Decoder ? ReadEncoded(dst, frames - written, end)
                                     : ReadPcm(dst, frames - written, end);
        if (n == 0) break;          // payload кончился раньше заголовка - конец
        m_Cursor += n;
        written  += n;
    }
    return written;
}

uint32_t OneShotVoice::RenderResampled(float* out, uint32_t frames, bool loop) {
    uint32_t produced = 0;
    for (;;) {
        // Сначала - выход из того, что уже внутри ядра (+ остаток блока). Новый
        // вход подкладываем, только если этого не хватило: иначе окно ядра
        // копилось бы, и в конце клипа накопленное так и не прозвучало бы.
        uint32_t used = 0;
        const uint32_t n = m_Resampler->Process(m_InBuf.data() + static_cast<std::size_t>(m_InPos) * 2,
                                                m_InFrames - m_InPos, used,
                                                out + static_cast<std::size_t>(produced) * 2,
                                                frames - produced);
        m_InPos  += used;
        produced += n;
        if (produced == frames) break;
        if (m_InPos < m_InFrames) {           // окно ядра заполнено - дожимаем
            if (n == 0 && used == 0) break;   // нет прогресса - не крутимся
            continue;
        }

        m_InPos = 0;
        m_InFrames = 0;
        if (!m_SourceDone) {
            m_InFrames = ReadClip(m_InBuf.data(), kInBlock, loop);
            if (m_InFrames < kInBlock) m_SourceDone = true;
        }
        if (m_InFrames == 0) {
            // Клип кончился: тишиной выталкиваем из ядра последние кадры.
            if (m_TailFrames == 0) break;
            m_InFrames = std::min(m_TailFrames, kInBlock);
            std::memset(m_InBuf.data(), 0, sizeof(float) * m_InFrames * 2);
            m_TailFrames -= m_InFrames;
        }
    }
    return produced;
}

uint32_t OneShotVoice::Render(float* out, uint32_t frames) {
    const uint32_t clipFrames = m_Clip ? m_Clip->frames : 0;

    // Pending seek (game-thread команда) - применяем на audio-thread'е.
    const int64_t seek = m_SeekFrame.exchange(-1, std::memory_order_relaxed);
    if (seek >= 0) {
        m_Cursor = static_cast<uint32_t>(std::min<int64_t>(seek, clipFrames));
        m_Ended.store(false, std::memory_order_relaxed);
        if (m_Decoder) m_Decoder->Seek(m_Cursor);
        ResetResampler();
    }

    if (m_Stopped.load(std::memory_order_relaxed)) return 0;

    // Pause -> тишина, позиция стоит, voice остаётся живым (вернёт frames).
    if (m_Paused.load(std::memory_order_relaxed)) {
        std::memset(out, 0, sizeof(float) * frames * 2);
        PublishCursor();
        return frames;
    }

    if (!m_Clip || clipFrames == 0) {
        m_Ended.store(true, std::memory_order_relaxed);
        return 0;
    }

    const bool loop = m_Loop.load(std::memory_order_relaxed);
    const uint32_t written = m_Resampler ? RenderResampled(out, frames, loop)
                                         : ReadClip(out, frames, loop);
    if (written < frames) m_Ended.store(true, std::memory_order_relaxed);

    PublishCursor();
    return written;
}

} // namespace Fire2D
