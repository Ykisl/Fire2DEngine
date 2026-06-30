#include "Fire2D/Audio/OneShotVoice.h"

#include "Fire2D/Audio/AudioClip.h"

#include <algorithm>
#include <cstring>

namespace Fire2D {

OneShotVoice::OneShotVoice(std::shared_ptr<AudioClip> clip, float vol)
    : m_Clip(std::move(clip)) {
    volume = vol;
}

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

uint32_t OneShotVoice::Render(float* out, uint32_t frames) {
    const uint32_t clipFrames = m_Clip ? m_Clip->frames : 0;

    // Pending seek (game-thread команда) - применяем на audio-thread'е.
    const int64_t seek = m_SeekFrame.exchange(-1, std::memory_order_relaxed);
    if (seek >= 0) {
        m_Cursor = static_cast<uint32_t>(std::min<int64_t>(seek, clipFrames));
        m_Ended.store(false, std::memory_order_relaxed);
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
    uint32_t written = 0;
    while (written < frames) {
        if (m_Cursor >= clipFrames) {
            if (loop) m_Cursor = 0;
            else { m_Ended.store(true, std::memory_order_relaxed); break; }
        }
        const uint32_t remain = clipFrames - m_Cursor;
        const uint32_t toCopy = std::min(frames - written, remain);
        std::memcpy(out + static_cast<std::size_t>(written) * 2,
                    m_Clip->samples.data() + static_cast<std::size_t>(m_Cursor) * 2,
                    sizeof(float) * toCopy * 2);
        m_Cursor += toCopy;
        written  += toCopy;
    }

    PublishCursor();
    return written;
}

} // namespace Fire2D
