// AudioPlayTests - фишки проигрывания: pitch (голос / шина / на лету), кэш
// ядер Resampler'а, AudioPlayParams (разброс, задержка и PlayScheduled,
// старт со смещения, фейды, лимит экземпляров, кулдаун), слышимая позиция,
// Tween::Pitch. Всё - offline-рендер через AudioEngine::InitHeadless.

#include "TestHarness.h"

#include "Fire2D/Animation/Tween.h"
#include "Fire2D/Animation/TweenManager.h"
#include "Fire2D/Audio/AudioBus.h"
#include "Fire2D/Audio/AudioClip.h"
#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Audio/AudioHandle.h"
#include "Fire2D/Audio/OneShotVoice.h"
#include "Fire2D/Audio/Resampler.h"
#include "Fire2D/Scene/AudioSource.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/Scene.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

using namespace Fire2D;

namespace {

constexpr double kTwoPi = 6.283185307179586;

std::shared_ptr<AudioClip> Sine(double hz, uint32_t rate, uint32_t frames, float amp) {
    std::vector<float> pcm(frames);
    for (uint32_t i = 0; i < frames; ++i) pcm[i] = amp * static_cast<float>(std::sin(kTwoPi * hz * i / rate));
    return AudioClip::FromPCM(pcm, rate, 1);
}

std::shared_ptr<AudioClip> Const(uint32_t frames, float v) {
    return AudioClip::FromPCM(std::vector<float>(frames, v), 48000, 1);
}

// Голос целиком (левый канал), блоками.
std::vector<float> RenderLeft(OneShotVoice& v, uint32_t block = 256, uint32_t maxFrames = 1u << 20) {
    std::vector<float> out, buf(static_cast<std::size_t>(block) * 2);
    while (out.size() < maxFrames) {
        const uint32_t n = v.Render(buf.data(), block);
        for (uint32_t i = 0; i < n; ++i) out.push_back(buf[i * 2]);
        if (n < block) break;
    }
    return out;
}

double ZeroCrossFreq(const std::vector<float>& v, double rate, std::size_t from, std::size_t to) {
    int crossings = 0;
    std::size_t first = 0, last = 0;
    for (std::size_t i = from + 1; i < to && i < v.size(); ++i) {
        if ((v[i - 1] < 0.0f) != (v[i] < 0.0f)) {
            if (crossings == 0) first = i;
            last = i;
            ++crossings;
        }
    }
    if (crossings < 2) return 0.0;
    return (crossings - 1) / 2.0 / ((last - first) / rate);
}

// Микс движка, левый канал.
std::vector<float> Mix(AudioEngine& eng, uint32_t frames) {
    std::vector<float> st(static_cast<std::size_t>(frames) * 2), left(frames);
    eng.OnData(st.data(), frames);
    for (uint32_t i = 0; i < frames; ++i) left[i] = st[i * 2];
    return left;
}

} // namespace

void RunAudioPlayTests() {
    Test::Suite suite("AudioPlay");

    // ---- Resampler: ratio 1 - отсчёты как есть; InputPosition считает вход ----
    {
        Resampler rs(1, Resampler::Quality::Sinc, 256);
        std::vector<float> in(1000);
        for (int i = 0; i < 1000; ++i) in[i] = std::sin(i * 0.37f) * 0.8f;
        std::vector<float> out(900);
        uint32_t used = 0;
        const uint32_t made = rs.Process(in.data(), 1000, used, out.data(), 900);
        CHECK(made == 900);
        bool exact = true;
        for (uint32_t i = 0; i < made; ++i) if (out[i] != in[i]) exact = false;
        CHECK_MSG(exact, "ratio 1: bit-exact passthrough");
        CHECK_NEAR(rs.InputPosition(), 900.0, 1e-9);

        // Realtime-путь: никогда не строит; заказ строит BuildRequestedKernels.
        Resampler hi(1, Resampler::Quality::Sinc, 256);
        hi.SetRatioRealtime(11.3);
        CHECK_NEAR(hi.Ratio(), 11.3, 1e-12);
        Resampler::BuildRequestedKernels();
        hi.SetRatioRealtime(11.31);       // та же корзина - теперь готовое ядро
        std::vector<float> o2(50);
        CHECK(hi.Process(in.data(), 1000, used, o2.data(), 50) == 50);
    }

    // ---- Pitch: длина и частота ----
    {
        auto clip = Sine(1000.0, 48000, 4800, 0.5f);   // 0.1 с, 1 кГц
        OneShotVoice up(clip, 1.0f, 48000);
        up.SetPitch(2.0f);
        const auto o2 = RenderLeft(up);
        CHECK_MSG(o2.size() == 2400, "pitch 2: half length");
        CHECK_NEAR(ZeroCrossFreq(o2, 48000, 100, 2300), 2000.0, 10.0);
        CHECK(up.IsFinished());

        OneShotVoice down(clip, 1.0f, 48000);
        down.SetPitch(0.5f);
        const auto oh = RenderLeft(down);
        CHECK_MSG(oh.size() == 9600, "pitch 0.5: double length");
        CHECK_NEAR(ZeroCrossFreq(oh, 48000, 200, 9400), 500.0, 3.0);

        OneShotVoice clamped(clip, 1.0f, 48000);
        clamped.SetPitch(100.0f);
        CHECK_NEAR(clamped.Pitch(), OneShotVoice::kMaxPitch, 1e-6);
        clamped.SetPitch(-1.0f);
        CHECK_NEAR(clamped.Pitch(), OneShotVoice::kMinPitch, 1e-6);
    }

    // ---- Pitch шины множится на pitch голоса ----
    {
        AudioBus bus("SFX");
        bus.pitch = 0.5f;
        auto clip = Sine(1000.0, 48000, 4800, 0.5f);
        OneShotVoice v(clip, 1.0f, 48000);
        v.bus = &bus;
        Resampler::PrepareRatio(0.5);
        CHECK_MSG(RenderLeft(v).size() == 9600, "bus pitch 0.5: double length");

        OneShotVoice both(clip, 1.0f, 48000);
        both.bus = &bus;
        both.SetPitch(2.0f);                       // 2 * 0.5 = 1
        CHECK(RenderLeft(both).size() == 4800);
    }

    // ---- Pitch на лету - без скачков (обороты мотора) ----
    {
        auto clip = Sine(440.0, 48000, 48000, 0.5f);
        OneShotVoice v(clip, 1.0f, 48000);
        std::vector<float> out, buf(256 * 2);
        for (int block = 0; block < 120; ++block) {
            v.SetPitch(1.0f + 0.5f * static_cast<float>(std::sin(block * 0.2)));   // 0.5 .. 1.5
            const uint32_t n = v.Render(buf.data(), 256);
            for (uint32_t i = 0; i < n; ++i) out.push_back(buf[i * 2]);
        }
        double maxStep = 0.0;   // 0.5 * 2*pi*660/48000 = 0.043 на самой высокой скорости
        for (std::size_t i = 1; i < out.size(); ++i)
            maxStep = std::max(maxStep, std::fabs(static_cast<double>(out[i] - out[i - 1])));
        CHECK_MSG(maxStep < 0.06, "no clicks while pitch changes every block");
    }

    // ---- Слышимая позиция: Time() = прозвучавшее, не прочитанное ----
    {
        AudioEngine eng; eng.InitHeadless(48000);
        auto clip = Const(48000, 0.5f);
        AudioHandle h = eng.Play(clip, AudioPlayParams{});
        Mix(eng, 1000);
        CHECK_NEAR(h.Time(), 1000.0 / 48000.0, 1e-7);
        h.SetPitch(2.0f);
        Mix(eng, 1000);
        CHECK_NEAR(h.Time(), 3000.0 / 48000.0, 1.0 / 48000.0);   // +2000 кадров клипа
    }

    // ---- AudioPlayParams: разброс громкости и pitch (воспроизводимо по сиду) ----
    {
        AudioEngine eng; eng.InitHeadless(48000);
        eng.SetRandomSeed(12345);
        auto clip = Const(4800, 0.5f);
        AudioPlayParams p;
        p.volume = 0.5f;  p.volumeRandom = 0.2f;
        p.pitch  = 1.0f;  p.pitchRandom  = 0.1f;
        float minP = 9, maxP = 0, minV = 9, maxV = 0;
        for (int i = 0; i < 64; ++i) {
            AudioHandle h = eng.Play(clip, p);
            minP = std::min(minP, h.Pitch());  maxP = std::max(maxP, h.Pitch());
            minV = std::min(minV, h.Volume()); maxV = std::max(maxV, h.Volume());
        }
        CHECK(minP >= 0.9f - 1e-5f && maxP <= 1.1f + 1e-5f);
        CHECK(minV >= 0.4f - 1e-5f && maxV <= 0.6f + 1e-5f);
        CHECK_MSG(maxP - minP > 0.1f && maxV - minV > 0.1f, "values actually spread");

        AudioEngine a; a.InitHeadless(48000); a.SetRandomSeed(7);
        AudioEngine b; b.InitHeadless(48000); b.SetRandomSeed(7);
        CHECK_NEAR(a.Play(clip, p).Pitch(), b.Play(clip, p).Pitch(), 0.0);   // тот же сид - то же
    }

    // ---- Задержка и PlayScheduled: старт с точностью до сэмпла ----
    {
        AudioEngine eng; eng.InitHeadless(48000);
        auto clip = Const(4800, 0.5f);
        AudioPlayParams p;
        p.delay = 0.01f;                                   // 480 кадров
        eng.Play(clip, p);
        const auto out = Mix(eng, 1024);
        CHECK_NEAR(out[479], 0.0, 1e-9);
        CHECK_NEAR(out[480], 0.5, 1e-4);
        CHECK_NEAR(out[1023], 0.5, 1e-4);
        CHECK(eng.DspFrame() == 1024);
        CHECK_NEAR(eng.DspTime(), 1024.0 / 48000.0, 1e-12);

        AudioPlayParams s;
        s.startDspTime = (eng.DspFrame() + 2000) / 48000.0;   // через блок, в его середине
        AudioHandle h = eng.Play(Const(4800, 0.25f), s);
        Mix(eng, 1024);                                     // ещё не вступил
        CHECK(h.IsValid());
        const auto o2 = Mix(eng, 1024);
        CHECK_NEAR(o2[2000 - 1024 - 1], 0.5, 1e-4);          // только первый звук
        CHECK_NEAR(o2[2000 - 1024], 0.75, 1e-4);             // + второй ровно с кадра 2000
    }

    // ---- Старт со смещения / со случайной позиции ----
    {
        AudioEngine eng; eng.InitHeadless(48000);
        std::vector<float> ramp(48000);
        for (int i = 0; i < 48000; ++i) ramp[i] = i / 48000.0f;
        auto clip = AudioClip::FromPCM(ramp, 48000, 1);
        AudioPlayParams p;
        p.startTime = 0.25f;
        eng.Play(clip, p);
        const auto out = Mix(eng, 16);
        CHECK_NEAR(out[0], 0.25, 1e-3);

        AudioEngine r; r.InitHeadless(48000); r.SetRandomSeed(99);
        AudioPlayParams q;
        q.randomStart = true;
        AudioHandle h1 = r.Play(clip, q);
        AudioHandle h2 = r.Play(clip, q);
        Mix(r, 16);
        CHECK(h1.Time() < 1.0f && h2.Time() < 1.0f);
        CHECK_MSG(std::fabs(h1.Time() - h2.Time()) > 0.01f, "two loops start at different points");
    }

    // ---- Фейд-ин и Stop(fadeOut) - без щелчков ----
    {
        AudioEngine eng; eng.InitHeadless(48000);
        AudioPlayParams p;
        p.fadeIn = 0.01f;                                  // 480 кадров
        p.loop   = true;
        AudioHandle h = eng.Play(Const(4800, 1.0f), p);
        const auto in = Mix(eng, 1024);
        CHECK_NEAR(in[0], 0.0, 1e-6);
        CHECK_NEAR(in[240], 0.5, 0.01);
        CHECK_NEAR(in[600], 1.0, 1e-4);

        h.Stop(0.01f);
        const auto fade = Mix(eng, 1024);
        CHECK_NEAR(fade[0], 1.0, 0.01);
        CHECK_NEAR(fade[240], 0.5, 0.01);
        CHECK_NEAR(fade[600], 0.0, 1e-6);
        CHECK(eng.SourceCount() == 0);                     // догорел - снят
        CHECK(!h.IsValid());
    }

    // ---- Лимит экземпляров: вытеснить старый / отклонить новый ----
    {
        AudioEngine eng; eng.InitHeadless(48000);
        auto clip = Const(48000, 0.1f);
        AudioPlayParams p;
        p.maxInstances = 2;
        AudioHandle a = eng.Play(clip, p);
        AudioHandle b = eng.Play(clip, p);
        AudioHandle c = eng.Play(clip, p);                 // a гаснет (15 мс)
        CHECK(c.IsValid());
        Mix(eng, 1024);
        CHECK(!a.IsValid());
        CHECK(b.IsValid() && eng.SourceCount() == 2);

        p.steal = AudioStealMode::RejectNew;
        AudioHandle d = eng.Play(clip, p);
        CHECK_MSG(!d.IsValid(), "RejectNew: over the limit - not played");
        CHECK(eng.SourceCount() == 2);

        // Другой клип - свой счёт
        CHECK(eng.Play(Const(480, 0.1f), p).IsValid());
    }

    // ---- Кулдаун ----
    {
        AudioEngine eng; eng.InitHeadless(48000);
        auto clip = Const(480, 0.1f);
        AudioPlayParams p;
        p.cooldown = 0.05f;                                // 2400 кадров
        CHECK(eng.Play(clip, p).IsValid());
        CHECK_MSG(!eng.Play(clip, p).IsValid(), "within cooldown - rejected");
        Mix(eng, 2048);
        CHECK(!eng.Play(clip, p).IsValid());
        Mix(eng, 512);
        CHECK(eng.Play(clip, p).IsValid());
    }

    // ---- AudioSource: поле pitch (и на лету через кадр сцены), Stop(fade),
    //      PlayOneShot(params) - pitch компонента × pitch параметров ----
    {
        AudioEngine eng; eng.InitHeadless(48000);
        Audio::SetCurrent(&eng);
        {
            Scene scene;
            auto* go  = scene.Instantiate<GameObject>();
            auto* src = go->AddComponent<AudioSource>();
            auto  sine = Sine(1000.0, 48000, 48000, 0.5f);
            src->clip        = sine;
            src->playOnAwake = false;
            src->loop        = true;
            src->pitch       = 2.0f;
            src->Play();
            const auto fast = Mix(eng, 4800);
            CHECK_NEAR(ZeroCrossFreq(fast, 48000, 100, 4700), 2000.0, 10.0);
            CHECK_NEAR(src->Time(), 9600.0 / 48000.0, 2.0 / 48000.0);

            src->pitch = 0.5f;
            scene.Update(0.016f);                          // OnLateUpdate пушит pitch в голос
            const auto slow = Mix(eng, 4800);
            CHECK_NEAR(ZeroCrossFreq(slow, 48000, 100, 4700), 500.0, 3.0);

            src->Stop(0.01f);
            CHECK(!src->IsPlaying());
            Mix(eng, 1024);
            CHECK_MSG(eng.SourceCount() == 0, "faded-out primary voice removed");

            AudioPlayParams p;
            p.pitch = 2.0f;
            AudioHandle h = src->PlayOneShot(sine, p);
            CHECK_NEAR(h.Pitch(), 1.0f, 1e-6);            // 0.5 (компонент) × 2 (params)
            src->pitch = 1.0f;
            src->Play();                                   // новый primary после Stop(fade)
            CHECK(src->IsPlaying());
        }
        Audio::SetCurrent(nullptr);
    }

    // ---- Tween::Pitch по handle ----
    {
        AudioEngine eng; eng.InitHeadless(48000);
        AudioHandle h = eng.Play(Const(48000, 0.1f), AudioPlayParams{});
        auto& tm = Animation::TweenManager::Instance();
        tm.KillAll();
        Animation::Tween::Pitch(h, 2.0f, 1.0f);
        tm.Tick(0.5f);
        CHECK_NEAR(h.Pitch(), 1.5f, 1e-4);
        tm.Tick(0.5f);
        CHECK_NEAR(h.Pitch(), 2.0f, 1e-4);
        tm.KillAll();
    }
}
