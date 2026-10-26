#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Vec3.h"

#include <memory>

namespace Fire2D {

class OneShotVoice;

// AudioHandle - НЕВЛАДЕЮЩИЙ handle на конкретный one-shot голос (от
// Audio::PlayOneShot / PlayClipAtPoint). Закрывает дыру Unity: позволяет
// остановить/изменить ИМЕННО этот звук после запуска (в Unity PlayOneShot/
// PlayClipAtPoint возвращают void - управлять нельзя).
//
// Lifetime (важно - не создаёт утечек/ручной очистки):
//   - weak_ptr -> handle НЕ держит голос живым. Владелец один: AudioEngine
//     (m_Sources). Голос авто-удаляется на IsFinished (как и сейчас).
//   - Доигравший/снятый голос -> lock() == null -> все методы no-op (нет
//     dangling). Бросить handle безопасно - чистить нечего.
//
// Thread-safe: дёргает уже-atomic transport (Stop/Pause) и no-tear поля
// (volume/position) голоса. SetPosition действует только на spatial-голоса
// (PlayClipAtPoint, spatializeEnabled=true); у 2D PlayOneShot позиции нет (no-op).
class FIRE2D_EXPORT AudioHandle {
public:
    AudioHandle() = default;
    explicit AudioHandle(std::weak_ptr<OneShotVoice> voice) : m_Voice(std::move(voice)) {}

    bool IsValid()   const;   // голос ещё жив (не доиграл / не снят)
    bool IsPlaying() const;   // жив И активен И не на паузе

    void Stop();
    void Pause();
    void UnPause();
    void SetVolume(float volume);             // громкость этого звука (fade/ducking)
    void SetPosition(Math::Vec3 worldPos);    // двигать позиционный звук

private:
    std::weak_ptr<OneShotVoice> m_Voice;
};

} // namespace Fire2D
