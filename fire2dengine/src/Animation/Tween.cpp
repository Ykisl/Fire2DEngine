#include "Fire2D/Animation/Tween.h"

#include "Fire2D/Animation/LazyStart.h"
#include "Fire2D/Animation/SequenceImpl.h"
#include "Fire2D/Animation/TweenImpl.h"
#include "Fire2D/Animation/TweenManager.h"
#include "Fire2D/Audio/AudioBus.h"
#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Audio/AudioHandle.h"
#include "Fire2D/Audio/AudioVoice.h"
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
    if (owner) impl->owner = owner->Lifetime();
    return impl;
}

// Хелпер: создаёт shared LazyStart<T> + ставит TweenImpl::resetLazy
// callback, который сбрасывает captured=false. Возвращает указатель для
// захвата в apply lambda.
template <typename T>
std::shared_ptr<LazyStart<T>> MakeLazy(TweenImpl& impl) {
    auto lazy = std::make_shared<LazyStart<T>>();
    impl.resetLazy = [lazy] { lazy->captured = false; };
    return lazy;
}

} // namespace

TweenHandle Move(GameObject& go, Vec2 target, float duration) {
    auto impl = MakeImpl(duration, &go);
    auto lazy = MakeLazy<Vec2>(*impl);
    GameObject* p = &go;
    impl->apply = [p, lazy, target](float t) {
        if (!lazy->captured) {
            // Capture XY only - Z остаётся sort-axis (Tween 2D).
            const Math::Vec3 cur = p->transform.position();
            lazy->value    = Vec2{ cur.x, cur.y };
            lazy->captured = true;
        }
        const Vec2 v = LerpV2(lazy->value, target, t);
        // Preserve Z: текущая Z под объектом.
        const float z = p->transform.position().z;
        p->transform.SetPosition(Math::Vec3{ v.x, v.y, z });
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

TweenHandle Scale(GameObject& go, Vec2 target, float duration) {
    auto impl = MakeImpl(duration, &go);
    auto lazy = MakeLazy<Vec2>(*impl);
    GameObject* p = &go;
    impl->apply = [p, lazy, target](float t) {
        if (!lazy->captured) {
            // localScale - Vec3; tween работает в XY (2D), Z остаётся.
            const Math::Vec3 ls = p->transform.localScale;
            lazy->value    = Vec2{ ls.x, ls.y };
            lazy->captured = true;
        }
        const Vec2 v = LerpV2(lazy->value, target, t);
        p->transform.localScale = Math::Vec3{ v.x, v.y, p->transform.localScale.z };
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

TweenHandle Rotate(GameObject& go, float target, float duration) {
    auto impl = MakeImpl(duration, &go);
    auto lazy = MakeLazy<float>(*impl);
    GameObject* p = &go;
    impl->apply = [p, lazy, target](float t) {
        if (!lazy->captured) {
            lazy->value    = p->transform.Rotation2D();
            lazy->captured = true;
        }
        p->transform.SetRotation2D(lazy->value + (target - lazy->value) * t);
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

TweenHandle Color(Image& img, Fire2D::Color target, float duration) {
    auto impl = MakeImpl(duration, img.gameObject);
    auto lazy = MakeLazy<Fire2D::Color>(*impl);
    Image* p = &img;
    impl->apply = [p, lazy, target](float t) {
        if (!lazy->captured) {
            lazy->value    = p->color;
            lazy->captured = true;
        }
        p->color = Fire2D::Color::Lerp(lazy->value, target, t);
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

TweenHandle Fade(Image& img, float targetA, float duration) {
    auto impl = MakeImpl(duration, img.gameObject);
    auto lazy = MakeLazy<float>(*impl);
    Image* p = &img;
    impl->apply = [p, lazy, targetA](float t) {
        if (!lazy->captured) {
            lazy->value    = p->color.a;
            lazy->captured = true;
        }
        p->color.a = lazy->value + (targetA - lazy->value) * t;
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

TweenHandle ColorSR(SpriteRenderer& sr, Fire2D::Color target, float duration) {
    auto impl = MakeImpl(duration, sr.gameObject);
    auto lazy = MakeLazy<Fire2D::Color>(*impl);
    SpriteRenderer* p = &sr;
    impl->apply = [p, lazy, target](float t) {
        if (!lazy->captured) {
            lazy->value    = p->color;
            lazy->captured = true;
        }
        p->color = Fire2D::Color::Lerp(lazy->value, target, t);
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

TweenHandle FadeSR(SpriteRenderer& sr, float targetA, float duration) {
    auto impl = MakeImpl(duration, sr.gameObject);
    auto lazy = MakeLazy<float>(*impl);
    SpriteRenderer* p = &sr;
    impl->apply = [p, lazy, targetA](float t) {
        if (!lazy->captured) {
            lazy->value    = p->color.a;
            lazy->captured = true;
        }
        p->color.a = lazy->value + (targetA - lazy->value) * t;
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

TweenHandle ValueTo(float& value, float target, float duration) {
    // owner = nullptr - caller отвечает за lifetime ссылочной переменной.
    auto impl = MakeImpl(duration, nullptr);
    auto lazy = MakeLazy<float>(*impl);
    float* p = &value;
    impl->apply = [p, lazy, target](float t) {
        if (!lazy->captured) {
            lazy->value    = *p;
            lazy->captured = true;
        }
        *p = lazy->value + (target - lazy->value) * t;
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

// --- Audio ---

TweenHandle Volume(std::shared_ptr<AudioVoice> src, float target, float duration) {
    // Lifetime: hold weak_ptr - если source died (последний shared_ptr
    // дропнут - AudioEngine ловит на IsFinished и удаляет), apply no-op,
    // tween естественно завершится по duration.
    auto impl = MakeImpl(duration, nullptr);
    auto lazy = MakeLazy<float>(*impl);
    std::weak_ptr<AudioVoice> weak = src;
    impl->apply = [weak, lazy, target](float t) {
        auto s = weak.lock();
        if (!s) return;
        if (!lazy->captured) {
            lazy->value    = s->volume;
            lazy->captured = true;
        }
        s->volume = lazy->value + (target - lazy->value) * t;
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

TweenHandle Volume(const AudioHandle& sound, float target, float duration) {
    // AudioHandle сам weak: доигравший голос -> IsValid() false -> no-op.
    auto impl = MakeImpl(duration, nullptr);
    auto lazy = MakeLazy<float>(*impl);
    impl->apply = [h = AudioHandle(sound), lazy, target](float t) mutable {
        if (!h.IsValid()) return;
        if (!lazy->captured) {
            lazy->value    = h.Volume();
            lazy->captured = true;
        }
        h.SetVolume(lazy->value + (target - lazy->value) * t);
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

TweenHandle Pitch(const AudioHandle& sound, float target, float duration) {
    auto impl = MakeImpl(duration, nullptr);
    auto lazy = MakeLazy<float>(*impl);
    impl->apply = [h = AudioHandle(sound), lazy, target](float t) mutable {
        if (!h.IsValid()) return;
        if (!lazy->captured) {
            lazy->value    = h.Pitch();
            lazy->captured = true;
        }
        h.SetPitch(lazy->value + (target - lazy->value) * t);
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

TweenHandle MasterVolume(float target, float duration) {
    auto impl = MakeImpl(duration, nullptr);
    auto lazy = MakeLazy<float>(*impl);
    impl->apply = [lazy, target](float t) {
        auto* eng = Audio::Current();
        if (!eng) return;
        if (!lazy->captured) {
            lazy->value    = eng->MasterVolume();
            lazy->captured = true;
        }
        eng->SetMasterVolume(lazy->value + (target - lazy->value) * t);
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

TweenHandle BusVolume(AudioBus* bus, float target, float duration) {
    // Bus lifetime = AudioEngine lifetime; capture raw pointer safe.
    auto impl = MakeImpl(duration, nullptr);
    auto lazy = MakeLazy<float>(*impl);
    impl->apply = [bus, lazy, target](float t) {
        if (!bus) return;
        if (!lazy->captured) {
            lazy->value    = bus->volume;
            lazy->captured = true;
        }
        bus->volume = lazy->value + (target - lazy->value) * t;
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

// --- RectTransform (UI) ---

TweenHandle RectMove(RectTransform& rt, Vec2 target, float duration) {
    auto impl = MakeImpl(duration, rt.gameObject);
    auto lazy = MakeLazy<Vec2>(*impl);
    RectTransform* p = &rt;
    impl->apply = [p, lazy, target](float t) {
        if (!lazy->captured) {
            lazy->value    = p->anchoredPosition;
            lazy->captured = true;
        }
        p->anchoredPosition = LerpV2(lazy->value, target, t);
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

TweenHandle RectScale(RectTransform& rt, Vec2 target, float duration) {
    auto impl = MakeImpl(duration, rt.gameObject);
    auto lazy = MakeLazy<Vec2>(*impl);
    RectTransform* p = &rt;
    impl->apply = [p, lazy, target](float t) {
        if (!lazy->captured) {
            lazy->value    = p->localScale;
            lazy->captured = true;
        }
        p->localScale = LerpV2(lazy->value, target, t);
    };
    return TweenManager::Instance().Submit(std::move(impl));
}

TweenHandle RectSize(RectTransform& rt, Vec2 target, float duration) {
    auto impl = MakeImpl(duration, rt.gameObject);
    auto lazy = MakeLazy<Vec2>(*impl);
    RectTransform* p = &rt;
    impl->apply = [p, lazy, target](float t) {
        if (!lazy->captured) {
            lazy->value    = p->sizeDelta;
            lazy->captured = true;
        }
        p->sizeDelta = LerpV2(lazy->value, target, t);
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
