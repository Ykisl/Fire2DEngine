#include "Fire2D/Audio/OneShotVoice.h"

#include "Fire2D/Audio/AudioBus.h"
#include "Fire2D/Audio/AudioClip.h"
#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Audio/Resampler.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/IO/Sound/Fsnd.h"

#include "Audio/SoundDecoder.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Fire2D {

namespace {

constexpr float    kInt16ToFloat = 1.0f / 32767.0f;   // симметрично энкоду (x * 32767): ±1 и 0 точные
constexpr uint32_t kInBlock      = 256;               // кадров входа ресемплера за раз
constexpr uint32_t kDecBlock     = 512;               // кадров декодера за раз
constexpr double   kMinRatio     = 1.0 / 64.0;        // предел итоговой скорости (pitch × частоты × шина)
constexpr double   kMaxRatio     = 16.0;

} // namespace

OneShotVoice::OneShotVoice(std::shared_ptr<AudioClip> clip, float vol, uint32_t outputRate)
    : m_Clip(std::move(clip)) {
    volume = vol;
    if (outputRate == 0 && Audio::Current()) outputRate = Audio::Current()->SampleRate();
    if (outputRate == 0 && m_Clip) outputRate = m_Clip->sampleRate;
    m_OutputRate = outputRate;
    if (m_Clip && m_Clip->sampleRate && outputRate)
        m_BaseRatio = static_cast<double>(m_Clip->sampleRate) / outputRate;

    if (m_Clip && m_Clip->IsCompressed()) {
        IO::FsndView view;
        const auto* blob = m_Clip->EncodedBlob();
        if (IO::ParseFsnd(blob->data(), blob->size(), view)) m_Decoder = SoundDecoder::Create(view);
        if (m_Decoder) m_DecBuf.resize(static_cast<std::size_t>(kDecBlock) * m_Decoder->Channels());
        else FIRE2D_ERROR("OneShotVoice: cannot decode the compressed clip");
    }

    Resampler::PrepareRatio(m_BaseRatio);
    m_Resampler = std::make_unique<Resampler>(2, Resampler::Quality::Sinc, kInBlock);
    m_InBuf.resize(static_cast<std::size_t>(kInBlock) * 2);
    ResetSource();
}

OneShotVoice::~OneShotVoice() = default;

void OneShotVoice::Stop() {
    // game-thread: ставим ТОЛЬКО флаг, m_Cursor не трогаем (его двигает Render).
    m_Stopped.store(true, std::memory_order_relaxed);
}

void OneShotVoice::Stop(float fadeOutSeconds) {
    if (fadeOutSeconds <= 0.0f) { Stop(); return; }
    m_FadeOutRequest.store(fadeOutSeconds, std::memory_order_relaxed);
}

void OneShotVoice::Restart() {
    m_Ended.store(false, std::memory_order_relaxed);
    m_Stopped.store(false, std::memory_order_relaxed);
    m_FadeOutRequest.store(-1.0f, std::memory_order_relaxed);
    m_RestartFade.store(true, std::memory_order_relaxed);
    m_SeekFrame.store(0, std::memory_order_relaxed);
}

void OneShotVoice::SeekFrame(uint64_t frame) {
    m_SeekFrame.store(static_cast<int64_t>(frame), std::memory_order_relaxed);
}

void OneShotVoice::SetPitch(float pitch) {
    if (!(pitch > 0.0f)) pitch = kMinPitch;   // и NaN
    pitch = std::clamp(pitch, kMinPitch, kMaxPitch);
    Resampler::PrepareRatio(m_BaseRatio * pitch);   // ядро - здесь, не на audio-thread'е
    m_Pitch.store(pitch, std::memory_order_relaxed);
}

bool OneShotVoice::IsActive() const {
    return !m_Stopped.load(std::memory_order_relaxed)
        && !m_Ended.load(std::memory_order_relaxed);
}

bool OneShotVoice::IsFinished() const {
    return m_Stopped.load(std::memory_order_relaxed)
        || m_Ended.load(std::memory_order_relaxed);
}

void OneShotVoice::ResetSource() {
    m_Resampler->Reset();
    m_InFrames    = 0;
    m_InPos       = 0;
    m_InputFed    = 0;
    m_LastWrapAbs = -1;
    m_SourceDone  = false;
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

uint32_t OneShotVoice::ReadClip(float* out, uint32_t frames, bool loop, uint64_t wrapBase) {
    const AudioClip& clip    = *m_Clip;
    const uint32_t   loopEnd = clip.LoopEndFrame();
    if (clip.IsCompressed() && !m_Decoder) return 0;

    uint32_t written = 0;
    while (written < frames) {
        const uint32_t end = loop ? loopEnd : clip.frames;
        if (m_Cursor >= end) {
            if (!loop) break;
            m_Cursor      = clip.loopStart;
            m_LastWrapAbs = static_cast<int64_t>(wrapBase + written);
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
        // Клип кончился: выход ровно до последнего настоящего кадра (хвост ядра
        // выталкивается тишиной, но дальше конца клипа не звучит).
        uint32_t room = frames - produced;
        if (m_SourceDone) {
            const double remain = static_cast<double>(m_InputFed) - m_Resampler->InputPosition();
            if (remain <= 0.0) break;
            room = std::min<uint32_t>(room, static_cast<uint32_t>(std::ceil(remain / m_AppliedRatio)));
            if (room == 0) break;
        }

        // Сначала - выход из того, что уже внутри ядра (+ остаток блока). Новый
        // вход подкладываем, только если этого не хватило: иначе окно ядра
        // копилось бы, и в конце клипа накопленное так и не прозвучало бы.
        uint32_t used = 0;
        const uint32_t n = m_Resampler->Process(m_InBuf.data() + static_cast<std::size_t>(m_InPos) * 2,
                                                m_InFrames - m_InPos, used,
                                                out + static_cast<std::size_t>(produced) * 2, room);
        m_InPos  += used;
        produced += n;
        if (produced == frames) break;
        if (m_InPos < m_InFrames) {           // окно ядра заполнено - дожимаем
            if (n == 0 && used == 0) break;   // нет прогресса - не крутимся
            continue;
        }

        m_InPos    = 0;
        m_InFrames = 0;
        if (!m_SourceDone) {
            m_InFrames  = ReadClip(m_InBuf.data(), kInBlock, loop, m_InputFed);
            m_InputFed += m_InFrames;
            if (m_InFrames < kInBlock) m_SourceDone = true;
        }
        if (m_InFrames == 0) {
            m_InFrames = kInBlock;
            std::memset(m_InBuf.data(), 0, sizeof(float) * kInBlock * 2);
        }
    }
    return produced;
}

uint32_t OneShotVoice::ApplyEnvelope(float* out, uint32_t frames) {
    if (m_GainStep == 0.0f && m_Gain == 1.0f) return frames;
    for (uint32_t i = 0; i < frames; ++i) {
        out[i * 2]     *= m_Gain;
        out[i * 2 + 1] *= m_Gain;
        if (m_GainStep == 0.0f) continue;
        m_Gain += m_GainStep;
        if ((m_GainStep > 0.0f && m_Gain >= m_GainTarget) || (m_GainStep < 0.0f && m_Gain <= m_GainTarget)) {
            m_Gain     = m_GainTarget;
            m_GainStep = 0.0f;
            if (m_FadingOut) {
                // Фейд-аут дошёл до нуля: остаток блока - тишина, голос остановлен.
                std::memset(out + static_cast<std::size_t>(i + 1) * 2, 0,
                            sizeof(float) * (frames - i - 1) * 2);
                m_Stopped.store(true, std::memory_order_relaxed);
                return i + 1;
            }
        }
    }
    return frames;
}

void OneShotVoice::PublishCursor() {
    // Слышно сейчас то, что ресемплер выдаёт, а не то, что уже прочитано.
    const double pos = m_Resampler->InputPosition();
    double audible;
    if (m_LastWrapAbs >= 0 && static_cast<double>(m_LastWrapAbs) > pos)
        audible = static_cast<double>(m_Clip->LoopEndFrame()) - (static_cast<double>(m_LastWrapAbs) - pos);
    else
        audible = static_cast<double>(m_Cursor) - (static_cast<double>(m_InputFed) - pos);
    audible = std::clamp(audible, 0.0, static_cast<double>(m_Clip->frames));
    m_CursorPub.store(static_cast<uint64_t>(audible), std::memory_order_relaxed);
}

uint32_t OneShotVoice::Render(float* out, uint32_t frames) {
    const uint32_t clipFrames = m_Clip ? m_Clip->frames : 0;

    // Pending seek (game-thread команда) - применяем на audio-thread'е.
    const int64_t seek = m_SeekFrame.exchange(-1, std::memory_order_relaxed);
    if (seek >= 0) {
        m_Cursor = static_cast<uint32_t>(std::min<int64_t>(seek, clipFrames));
        m_Ended.store(false, std::memory_order_relaxed);
        if (m_Decoder) m_Decoder->Seek(m_Cursor);
        ResetSource();
    }
    if (m_RestartFade.exchange(false, std::memory_order_relaxed)) {
        m_Rendered  = false;          // огибающая заново (фейд-ин)
        m_FadingOut = false;
    }

    if (m_Stopped.load(std::memory_order_relaxed)) return 0;

    const bool  paused  = m_Paused.load(std::memory_order_relaxed);
    const float fadeOut = m_FadeOutRequest.exchange(-1.0f, std::memory_order_relaxed);
    if (fadeOut >= 0.0f) {
        if (!m_Rendered || paused || m_Gain <= 0.0f || m_OutputRate == 0) {
            m_Stopped.store(true, std::memory_order_relaxed);   // тишина и так - сразу
            return 0;
        }
        m_FadingOut  = true;
        m_GainTarget = 0.0f;
        m_GainStep   = -m_Gain / std::max(1.0f, fadeOut * static_cast<float>(m_OutputRate));
    }

    // Pause -> тишина, позиция стоит, voice остаётся живым (вернёт frames).
    if (paused) {
        std::memset(out, 0, sizeof(float) * frames * 2);
        return frames;
    }

    if (!m_Clip || clipFrames == 0) {
        m_Ended.store(true, std::memory_order_relaxed);
        return 0;
    }

    if (!m_Rendered) {
        m_Rendered = true;
        const float fadeIn = m_FadeInSeconds.load(std::memory_order_relaxed);
        m_GainTarget = 1.0f;
        if (fadeIn > 0.0f && m_OutputRate) {
            m_Gain     = 0.0f;
            m_GainStep = 1.0f / (fadeIn * static_cast<float>(m_OutputRate));
        } else {
            m_Gain     = 1.0f;
            m_GainStep = 0.0f;
        }
    }

    const float  busPitch = bus ? bus->pitch : 1.0f;
    const double ratio    = std::clamp(m_BaseRatio * m_Pitch.load(std::memory_order_relaxed) * busPitch,
                                       kMinRatio, kMaxRatio);
    if (ratio != m_AppliedRatio) {
        m_Resampler->SetRatioRealtime(ratio);   // audio-thread: ядра не строим
        m_AppliedRatio = ratio;
    }

    const bool loop = m_Loop.load(std::memory_order_relaxed);
    uint32_t written = RenderResampled(out, frames, loop);
    written = ApplyEnvelope(out, written);
    if (written < frames && !m_Stopped.load(std::memory_order_relaxed))
        m_Ended.store(true, std::memory_order_relaxed);

    PublishCursor();
    return written;
}

} // namespace Fire2D
