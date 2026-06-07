#include "Fire2D/Animation/Tween.h"

#include "Fire2D/Animation/SequenceImpl.h"
#include "Fire2D/Animation/TweenImpl.h"
#include "Fire2D/Animation/TweenManager.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/SpriteRenderer.h"
#include "Fire2D/UI/Image.h"
#include "Fire2D/UI/RectTransform.h"

#include <memory>

namespace Fire2D::Animation::Tween {

using namespace Math;

namespace {

inline Vec2 LerpV2(const Vec2& a, const Vec2& b, float t) {
    return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t };
}
inline Vec4 LerpV4(const Vec4& a, const Vec4& b, float t) {
    return { a.x + (b.x - a.x) * t,
             a.y + (b.y - a.y) * t,
             a.z + (b.z - a.z) * t,
             a.w + (b.w - a.w) * t };
}

std::shared_ptr<TweenImpl> MakeImpl(float duration, GameObject* owner) {
    auto impl = std::make_shared<TweenImpl>();
    impl->duration = duration < 0.0f ? 0.0f : duration;
    impl->owner    = owner;
    return impl;
}

} // namespace

TweenHandle Move(GameObject& go, Vec2 target, float duration) {
    auto impl = MakeImpl(duration, &go);
    const Vec2 start = go.transform.position();
    GameObject* p = &go;
    impl->apply = [p, start, target](float t) {
        p->transform.SetPosition(LerpV2(start, target, t));
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

TweenHandle Scale(GameObject& go, Vec2 target, float duration) {
    auto impl = MakeImpl(duration, &go);
    const Vec2 start = go.transform.localScale;
    GameObject* p = &go;
    impl->apply = [p, start, target](float t) {
        p->transform.localScale = LerpV2(start, target, t);
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

TweenHandle Rotate(GameObject& go, float target, float duration) {
    auto impl = MakeImpl(duration, &go);
    const float start = go.transform.rotation();
    GameObject* p = &go;
    impl->apply = [p, start, target](float t) {
        p->transform.SetRotation(start + (target - start) * t);
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

TweenHandle Color(Image& img, Vec4 target, float duration) {
    auto impl = MakeImpl(duration, img.gameObject);
    const Vec4 start = img.color;
    Image* p = &img;
    impl->apply = [p, start, target](float t) {
        p->color = LerpV4(start, target, t);
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

TweenHandle Fade(Image& img, float targetA, float duration) {
    auto impl = MakeImpl(duration, img.gameObject);
    const float start = img.color.w;
    Image* p = &img;
    impl->apply = [p, start, targetA](float t) {
        p->color.w = start + (targetA - start) * t;
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

TweenHandle ColorSR(SpriteRenderer& sr, Vec4 target, float duration) {
    auto impl = MakeImpl(duration, sr.gameObject);
    const Vec4 start = sr.color;
    SpriteRenderer* p = &sr;
    impl->apply = [p, start, target](float t) {
        p->color = LerpV4(start, target, t);
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

TweenHandle FadeSR(SpriteRenderer& sr, float targetA, float duration) {
    auto impl = MakeImpl(duration, sr.gameObject);
    const float start = sr.color.w;
    SpriteRenderer* p = &sr;
    impl->apply = [p, start, targetA](float t) {
        p->color.w = start + (targetA - start) * t;
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

TweenHandle ValueTo(float& value, float target, float duration) {
    // owner = nullptr — caller отвечает за lifetime ссылочной переменной.
    auto impl = MakeImpl(duration, nullptr);
    const float start = value;
    float* p = &value;
    impl->apply = [p, start, target](float t) {
        *p = start + (target - start) * t;
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

// --- RectTransform (UI) ---

TweenHandle RectMove(RectTransform& rt, Vec2 target, float duration) {
    auto impl = MakeImpl(duration, rt.gameObject);
    const Vec2 start = rt.anchoredPosition;
    RectTransform* p = &rt;
    impl->apply = [p, start, target](float t) {
        p->anchoredPosition = LerpV2(start, target, t);
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

TweenHandle RectScale(RectTransform& rt, Vec2 target, float duration) {
    auto impl = MakeImpl(duration, rt.gameObject);
    const Vec2 start = rt.localScale;
    RectTransform* p = &rt;
    impl->apply = [p, start, target](float t) {
        p->localScale = LerpV2(start, target, t);
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

TweenHandle RectSize(RectTransform& rt, Vec2 target, float duration) {
    auto impl = MakeImpl(duration, rt.gameObject);
    const Vec2 start = rt.sizeDelta;
    RectTransform* p = &rt;
    impl->apply = [p, start, target](float t) {
        p->sizeDelta = LerpV2(start, target, t);
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

} // namespace Fire2D::Animation::Tween

namespace Fire2D::Animation {

SequenceHandle Sequence() {
    auto impl = std::make_shared<SequenceImpl>();
    TweenManager::Instance().SubmitSequence(impl);
    return SequenceHandle{ impl };
}

} // namespace Fire2D::Animation
