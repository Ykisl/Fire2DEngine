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
    m_Image = gameObject->GetComponent<Image>();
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
    const auto* spr = Assets::GetSprite(f.spriteName);
    if (!spr) return;  // sprite ещё не загружен — silent skip (попробуем в следующий кадр)
    if (m_Image) m_Image->SetSprite(*spr);
    else if (m_SR) m_SR->SetSprite(*spr);
}

void SpriteAnimator::OnUpdate(float dt) {
    if (!playing || !m_Anim || m_Anim->frames.empty() || m_Finished) return;
    TryResolveTarget();

    m_Time += dt * speed;

    const auto& frames = m_Anim->frames;
    const int   N      = static_cast<int>(frames.size());

    // Advance — может перешагнуть несколько frame'ов за один dt.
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
}

} // namespace Fire2D
