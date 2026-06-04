#include "Fire2D/Audio/MidiTrack.h"
#include "Fire2D/Audio/SoundFont.h"
#include "Fire2D/Core/Log.h"

#include "tsf.h"
#include "tml.h"

#include <cstring>

namespace Fire2D {

MidiTrack::MidiTrack(std::shared_ptr<SoundFont> font, tml_message* head, bool loop)
    : m_Font(std::move(font)), m_Head(head), m_Cursor(head), m_Loop(loop)
{
    // Узнаём общую длительность трека — TML возвращает в миллисекундах.
    unsigned int dur = 0;
    tml_get_info(head, nullptr, nullptr, nullptr, nullptr, &dur);
    m_DurationMs = static_cast<double>(dur);
}

MidiTrack::~MidiTrack() {
    if (m_Head) tml_free(m_Head);
}

void MidiTrack::Stop() {
    m_Finished = true;
    if (m_Font) m_Font->NoteOffAll();
}

uint32_t MidiTrack::Render(float* out, uint32_t frames) {
    if (m_Finished || !m_Font || !m_Head) return 0;

    const double sampleRate = static_cast<double>(m_Font->SampleRate());
    if (sampleRate <= 0.0) return 0;

    // Идея: обрабатываем события + рендерим кусками. Когда очередное событие
    // попадает внутрь текущего блока — разбиваем блок на "до события" и
    // "после события", применяем MIDI event, продолжаем.
    //
    // Во избежание рваного рендера делаем один рендер на весь буфер,
    // но сначала "применяем" все события, чей timestamp <= (m_TimeMs + blockMs).
    // Это упрощение — события фаерятся в начале блока, не идеально-точно.
    // Для обычного MIDI (разрешение ~1ms, буфер ~5-20ms) — нормально.

    const double blockMs = 1000.0 * static_cast<double>(frames) / sampleRate;
    const double endMs   = m_TimeMs + blockMs;

    // TSF/TML рекомендует использовать LOCKED Render + обработку events
    // внутри того же блока. Мы сериализуем через SoundFont::m_Mutex:
    // ApplyMidiEventUnlocked вызывается ПОД тем же локом, что и tsf_render_float.
    std::lock_guard<std::mutex> lk(m_Font->m_Mutex);

    while (m_Cursor && m_Cursor->time <= static_cast<unsigned int>(endMs)) {
        m_Font->ApplyMidiEventUnlocked(
            m_Cursor->channel,
            m_Cursor->type,
            m_Cursor->key,
            m_Cursor->velocity);
        m_Cursor = m_Cursor->next;
    }

    // Сам рендер TSF (без ещё одного lock — уже держим).
    if (m_Font->m_Tsf)
        tsf_render_float(m_Font->m_Tsf, out, static_cast<int>(frames), /*mix=*/0);

    m_TimeMs = endMs;

    // Конец трека?
    if (!m_Cursor) {
        if (m_Loop) {
            // Сброс — снимаем все активные ноты и перезапускаем курсор.
            tsf_reset(m_Font->m_Tsf);
            m_Cursor = m_Head;
            m_TimeMs = 0.0;
        } else if (m_TimeMs >= m_DurationMs + 500.0) {
            // 500ms хвост для затухания.
            m_Finished = true;
        }
    }

    return frames;
}

} // namespace Fire2D
