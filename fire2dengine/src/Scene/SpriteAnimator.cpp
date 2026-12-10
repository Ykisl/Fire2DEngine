#include "Fire2D/Scene/SpriteAnimator.h"

#include "Fire2D/Core/AssetManager.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/SpriteRenderer.h"
#include "Fire2D/UI/Image.h"

namespace Fire2D {

void SpriteAnimator::Play(std::shared_ptr<const Graphics::SpriteAnimation> anim) {
    m_Anim     = std::move(anim);
    m_Time     = 0.0f;
    m_FrameIdx = 0;
    m_Dir      = 1;
    m_Finished = false;
    playing    = true;
    // Apply first frame immediately (если есть animation+target).
    TryResolveTarget();
    if (m_Anim && !m_Anim->frames.empty()) ApplyFrame(0);
}

void SpriteAnimator::Stop() {
    playing    = false;
    m_Time     = 0.0f;
    m_FrameIdx = 0;
    m_Dir      = 1;
    m_Finished = false;
}

void SpriteAnimator::TryResolveTarget() {
    if (m_TargetResolved) return;
    if (!gameObject) return;
    m_Image = gameObject->GetComponent<UI::Image>();
    if (!m_Image) m_SR = gameObject->GetComponent<SpriteRenderer>();
    m_TargetResolved = true;

    if (!m_Image && !m_SR && !m_NoTargetWarned) {
        FIRE2D_WARN("SpriteAnimator: no sibling Image or SpriteRenderer found");
        m_NoTargetWarned = true;
    }
}

void SpriteAnimator::ApplyFrame(int idx) {
    if (!m_Anim || idx < 0 || idx >= static_cast<int>(m_Anim->frames.size())) return;
    const auto& f = m_Anim->frames[idx];
    if (m_Image) {
        const auto* sprite = Assets::GetSprite(f.spriteName);
        if (sprite) m_Image->SetSprite(*sprite);
    } else if (m_SR) {
        if (auto sprite = Assets::GetSpriteAsset(f.spriteName)) m_SR->SetSprite(std::move(sprite));
    }
}

void SpriteAnimator::OnUpdate(float dt) {
    if (!playing || !m_Anim || m_Anim->frames.empty() || m_Finished) return;
    TryResolveTarget();

    m_Time += dt * speed;

    const auto& frames = m_Anim->frames;
    const int   N      = static_cast<int>(frames.size());

    // Forward advance (speed > 0) - может перешагнуть несколько frame'ов за dt.
    while (m_Time >= frames[m_FrameIdx].duration) {
        m_Time -= frames[m_FrameIdx].duration;

        switch (m_Anim->loopMode) {
            case Graphics::AnimationLoopMode::Once: {
                if (m_FrameIdx + 1 >= N) {
                    m_FrameIdx = N - 1;  // зафиксироваться на последнем
                    m_Finished = true;
                    if (onComplete) onComplete();
                    return;
                }
                ++m_FrameIdx;
                break;
            }
            case Graphics::AnimationLoopMode::Loop: {
                m_FrameIdx = (m_FrameIdx + 1) % N;
                if (m_FrameIdx == 0 && onCompleteEveryLoop && onComplete) onComplete();
                break;
            }
            case Graphics::AnimationLoopMode::PingPong: {
                m_FrameIdx += m_Dir;
                if (m_FrameIdx >= N - 1) {
                    m_FrameIdx = N - 1;
                    m_Dir = -1;
                    if (onCompleteEveryLoop && onComplete) onComplete();
                } else if (m_FrameIdx <= 0) {
                    m_FrameIdx = 0;
                    m_Dir = 1;
                }
                break;
            }
        }
        ApplyFrame(m_FrameIdx);
    }

    // Reverse advance (speed < 0): m_Time ушло ниже нуля - откатываемся на
    // предыдущий frame и заряжаем его длительность (зеркало forward-ветки).
    // Reverse-playback: `speed = -1` проигрывает анимацию в обратную сторону
    // (напр. ходьба "спиной вперёд" при движении против facing'а). prev-guard
    // защищает от бесконечного цикла на Once@0 и single-frame анимациях.
    while (m_Time < 0.0f) {
        const int prev = m_FrameIdx;

        switch (m_Anim->loopMode) {
            case Graphics::AnimationLoopMode::Once: {
                if (m_FrameIdx > 0) --m_FrameIdx;   // на 0 - стоп (clamp ниже)
                break;
            }
            case Graphics::AnimationLoopMode::Loop: {
                m_FrameIdx = (m_FrameIdx - 1 + N) % N;
                break;
            }
            case Graphics::AnimationLoopMode::PingPong: {
                m_FrameIdx -= m_Dir;
                if (m_FrameIdx >= N - 1)  { m_FrameIdx = N - 1; m_Dir = -1; }
                else if (m_FrameIdx <= 0) { m_FrameIdx = 0;     m_Dir =  1; }
                break;
            }
        }

        if (m_FrameIdx == prev) {   // не сдвинулись (Once@0 / N==1) - стоп
            m_Time = 0.0f;
            break;
        }
        m_Time += frames[m_FrameIdx].duration;
        ApplyFrame(m_FrameIdx);
    }
}

} // namespace Fire2D
