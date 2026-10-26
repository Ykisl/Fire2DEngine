// AudioTests - headless регрессия spatial-audio DSP. Это эмпирический гейт для
// пана/затухания/ramp/mono-downmix: звук не "посмотреть", поэтому считаем
// реальные сэмплы. PanSpatializer тестируется pure-CPU (без device); микс -
// через AudioEngine::InitHeadless + ручной OnData (device-less).

#include "TestHarness.h"

#include "Fire2D/Audio/AudioEngine.h"
#include "Fire2D/Audio/AudioClip.h"
#include "Fire2D/Audio/OneShotVoice.h"
#include "Fire2D/Audio/RolloffCurve.h"
#include "Fire2D/Audio/Spatializer/PanSpatializer.h"
#include "Fire2D/Audio/VoiceSpatial.h"
#include "Fire2D/Audio/ListenerState.h"

#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

using namespace Fire2D;

namespace {

std::shared_ptr<AudioClip> MakeConstClip(uint32_t frames, float l, float r) {
    auto c = std::make_shared<AudioClip>();
    c->sampleRate = 48000;
    c->frames     = frames;
    c->samples.resize(static_cast<std::size_t>(frames) * 2);
    for (uint32_t i = 0; i < frames; ++i) { c->samples[i * 2] = l; c->samples[i * 2 + 1] = r; }
    return c;
}

ListenerState OriginListener() {
    ListenerState l;
    l.valid = true;
    l.position = { 0.0f, 0.0f, 0.0f };
    l.right    = { 1.0f, 0.0f, 0.0f };
    l.forward  = { 0.0f, 0.0f, -1.0f };
    l.up       = { 0.0f, 1.0f, 0.0f };
    return l;
}

} // namespace

void RunAudioTests() {
    Test::Suite suite("Audio");

    const float kCenter = 0.70710678f;  // equal-power центр (-3 dB)

    // ---- RolloffCurve (кусочно-линейная, пустая -> 1) ----
    {
        RolloffCurve empty;
        CHECK_NEAR(empty.Evaluate(0.5f), 1.0f, 1e-6);

        RolloffCurve c;
        c.AddKey(0.0f, 1.0f);
        c.AddKey(1.0f, 0.0f);
        CHECK_NEAR(c.Evaluate(0.0f),  1.0f, 1e-6);
        CHECK_NEAR(c.Evaluate(1.0f),  0.0f, 1e-6);
        CHECK_NEAR(c.Evaluate(0.5f),  0.5f, 1e-6);
        CHECK_NEAR(c.Evaluate(-1.0f), 1.0f, 1e-6);  // clamp слева
        CHECK_NEAR(c.Evaluate(2.0f),  0.0f, 1e-6);  // clamp справа

        RolloffCurve d;  // вставка не по порядку -> AddKey держит сортировку
        d.AddKey(1.0f, 0.0f);
        d.AddKey(0.0f, 1.0f);
        d.AddKey(0.5f, 0.8f);
        CHECK_NEAR(d.Evaluate(0.25f), 0.9f, 1e-6);  // lerp 1.0->0.8 на половине
    }

    // ---- PanSpatializer 2D (g2 = panStereo passthrough, центр = 0 dB) ----
    {
        PanSpatializer ps;
        ListenerState  l;  // valid=false (2D не зависит от listener'а)
        VoiceSpatial   s;
        float g2L, g2R, g3L, g3R;

        s.panStereo = 0.0f;  ps.ComputeGains(s, l, g2L, g2R, g3L, g3R);
        CHECK_NEAR(g2L, 1.0f, 1e-6); CHECK_NEAR(g2R, 1.0f, 1e-6);  // центр = 0 dB
        s.panStereo = -1.0f; ps.ComputeGains(s, l, g2L, g2R, g3L, g3R);
        CHECK_NEAR(g2L, 1.0f, 1e-6); CHECK_NEAR(g2R, 0.0f, 1e-6);
        s.panStereo = 1.0f;  ps.ComputeGains(s, l, g2L, g2R, g3L, g3R);
        CHECK_NEAR(g2L, 0.0f, 1e-6); CHECK_NEAR(g2R, 1.0f, 1e-6);
        s.panStereo = 0.5f;  ps.ComputeGains(s, l, g2L, g2R, g3L, g3R);
        CHECK_NEAR(g2L, 0.5f, 1e-6); CHECK_NEAR(g2R, 1.0f, 1e-6);
    }

    // ---- PanSpatializer 3D (equal-power пан по направлению * затухание) ----
    {
        PanSpatializer ps;
        ListenerState  l = OriginListener();
        float g2L, g2R, g3L, g3R;

        VoiceSpatial base;
        base.minDistance = 1.0f; base.maxDistance = 500.0f;
        base.rolloffMode = AudioRolloffMode::Logarithmic;

        // центр (forward), dist 1 = min -> atten 1 -> equal-power центр
        VoiceSpatial c = base; c.position = { 0.0f, 0.0f, -1.0f };
        ps.ComputeGains(c, l, g2L, g2R, g3L, g3R);
        CHECK_NEAR(g3L, kCenter, 1e-4); CHECK_NEAR(g3R, kCenter, 1e-4);

        // справа (dist 5) -> pan +1 -> g3L~0, g3R = atten = min/dist = 0.2
        VoiceSpatial r = base; r.position = { 5.0f, 0.0f, 0.0f };
        ps.ComputeGains(r, l, g2L, g2R, g3L, g3R);
        CHECK(g3R > g3L);
        CHECK_NEAR(g3L, 0.0f, 1e-4);
        CHECK_NEAR(g3R, 0.2f, 1e-4);

        // слева -> pan -1 -> g3L = atten, g3R ~ 0
        VoiceSpatial lf = base; lf.position = { -5.0f, 0.0f, 0.0f };
        ps.ComputeGains(lf, l, g2L, g2R, g3L, g3R);
        CHECK(g3L > g3R);
        CHECK_NEAR(g3R, 0.0f, 1e-4);
        CHECK_NEAR(g3L, 0.2f, 1e-4);

        // Linear на maxDistance -> atten 0
        VoiceSpatial far = base; far.rolloffMode = AudioRolloffMode::Linear;
        far.position = { 0.0f, 0.0f, -500.0f };
        ps.ComputeGains(far, l, g2L, g2R, g3L, g3R);
        CHECK_NEAR(g3L, 0.0f, 1e-4); CHECK_NEAR(g3R, 0.0f, 1e-4);

        // нет listener'а -> 3D-доля = центр без затухания
        ListenerState none;
        ps.ComputeGains(r, none, g2L, g2R, g3L, g3R);
        CHECK_NEAR(g3L, kCenter, 1e-4); CHECK_NEAR(g3R, kCenter, 1e-4);
    }

    // ---- Offline render: legacy-путь байт-идентичен (out == in * vol) ----
    {
        auto clip = MakeConstClip(64, 1.0f, 1.0f);
        AudioEngine eng; eng.InitHeadless(48000);
        eng.AddSource(std::make_shared<OneShotVoice>(clip, 0.5f));  // spatializeEnabled=false
        std::vector<float> out(64 * 2, -123.0f);
        eng.OnData(out.data(), 64);
        bool ok = true;
        for (float x : out) if (std::fabs(x - 0.5f) > 1e-5f) ok = false;
        CHECK_MSG(ok, "legacy path: out == in*vol (0.5)");
    }

    // ---- Offline render: 2D passthrough, центр = 0 dB (decision #3) ----
    {
        auto clip = MakeConstClip(32, 1.0f, 1.0f);
        AudioEngine eng; eng.InitHeadless(48000);
        auto v = std::make_shared<OneShotVoice>(clip, 1.0f);
        v->spatial.spatializeEnabled = true;
        v->spatial.spatialBlend = 0.0f;
        v->spatial.panStereo = 0.0f;
        eng.AddSource(v);
        std::vector<float> out(32 * 2, 0.0f);
        eng.OnData(out.data(), 32);
        CHECK_NEAR(out[0], 1.0f, 1e-4); CHECK_NEAR(out[1], 1.0f, 1e-4);   // L==R==1
        CHECK_NEAR(out[62], 1.0f, 1e-4); CHECK_NEAR(out[63], 1.0f, 1e-4);
    }

    // ---- Offline render: 3D пан вправо (mono L=R=1) ----
    {
        auto clip = MakeConstClip(32, 1.0f, 1.0f);
        AudioEngine eng; eng.InitHeadless(48000);
        eng.SetListener(OriginListener());
        auto v = std::make_shared<OneShotVoice>(clip, 1.0f);
        v->spatial.spatializeEnabled = true;
        v->spatial.spatialBlend = 1.0f;
        v->spatial.position = { 5.0f, 0.0f, 0.0f };
        v->spatial.minDistance = 1.0f; v->spatial.maxDistance = 500.0f;
        eng.AddSource(v);
        std::vector<float> out(32 * 2, 0.0f);
        eng.OnData(out.data(), 32);
        CHECK(out[1] > out[0]);            // правее
        CHECK_NEAR(out[0], 0.0f, 1e-3);    // L ~ 0
        CHECK_NEAR(out[1], 0.2f, 1e-3);    // R = atten (min/dist)
    }

    // ---- Offline render: mono-downmix стерео-клипа в 3D (DSP MF1) ----
    {
        auto clip = MakeConstClip(16, 1.0f, -1.0f);  // стерео L=1, R=-1
        ListenerState l = OriginListener();

        // blend=1 -> mono = 0.5*(1 + -1) = 0 -> выход ~ 0
        {
            AudioEngine eng; eng.InitHeadless(48000); eng.SetListener(l);
            auto v = std::make_shared<OneShotVoice>(clip, 1.0f);
            v->spatial.spatializeEnabled = true; v->spatial.spatialBlend = 1.0f;
            v->spatial.position = { 0.0f, 0.0f, -1.0f };
            eng.AddSource(v);
            std::vector<float> out(16 * 2, 9.0f);
            eng.OnData(out.data(), 16);
            CHECK_NEAR(out[0], 0.0f, 1e-4); CHECK_NEAR(out[1], 0.0f, 1e-4);
        }
        // blend=0 -> стерео passthrough (L=1, R=-1)
        {
            AudioEngine eng; eng.InitHeadless(48000); eng.SetListener(l);
            auto v = std::make_shared<OneShotVoice>(clip, 1.0f);
            v->spatial.spatializeEnabled = true; v->spatial.spatialBlend = 0.0f;
            v->spatial.panStereo = 0.0f;
            eng.AddSource(v);
            std::vector<float> out(16 * 2, 9.0f);
            eng.OnData(out.data(), 16);
            CHECK_NEAR(out[0], 1.0f, 1e-4); CHECK_NEAR(out[1], -1.0f, 1e-4);
        }
    }

    // ---- Offline render: затухание (ближе громче) ----
    {
        auto clip = MakeConstClip(16, 1.0f, 1.0f);
        ListenerState l = OriginListener();
        auto energy = [&](float dist) {
            AudioEngine eng; eng.InitHeadless(48000); eng.SetListener(l);
            auto v = std::make_shared<OneShotVoice>(clip, 1.0f);
            v->spatial.spatializeEnabled = true; v->spatial.spatialBlend = 1.0f;
            v->spatial.position = { 0.0f, 0.0f, -dist };
            v->spatial.minDistance = 1.0f; v->spatial.maxDistance = 500.0f;
            eng.AddSource(v);
            std::vector<float> out(16 * 2, 0.0f);
            eng.OnData(out.data(), 16);
            return std::fabs(out[0]) + std::fabs(out[1]);
        };
        CHECK(energy(2.0f) > energy(50.0f));
    }

    // ---- OneShotVoice transport (loop/stop/pause/seek, audio-thread-private cursor) ----
    {
        auto clip = MakeConstClip(4, 1.0f, 1.0f);
        float out[16];

        // one-shot: доигрывает и финиширует
        { OneShotVoice v(clip);
          CHECK(v.Render(out, 2) == 2); CHECK(!v.IsFinished());
          CHECK(v.Render(out, 2) == 2);
          CHECK(v.Render(out, 2) == 0); CHECK(v.IsFinished()); }

        // loop: не финиширует, заполняет с wrap'ом
        { OneShotVoice v(clip); v.SetLoop(true);
          CHECK(v.Render(out, 8) == 8); CHECK(!v.IsFinished()); }

        // stop: финиширует, Render -> 0
        { OneShotVoice v(clip); v.Stop();
          CHECK(v.IsFinished()); CHECK(v.Render(out, 4) == 0); }

        // pause: тишина, voice жив
        { OneShotVoice v(clip); v.SetPaused(true);
          for (float& x : out) x = 9.0f;
          CHECK(v.Render(out, 4) == 4); CHECK(!v.IsFinished());
          bool sil = true; for (int i = 0; i < 8; ++i) if (out[i] != 0.0f) sil = false;
          CHECK(sil); }

        // seek: стартует со 2-го кадра, затем доигрывает
        { OneShotVoice v(clip); v.SeekFrame(2);
          CHECK(v.Render(out, 2) == 2); CHECK(!v.IsFinished());  // кадры 2,3
          CHECK(v.Render(out, 2) == 0); CHECK(v.IsFinished()); }
    }

    // ---- AudioHandle: управление конкретным one-shot'ом ----
    {
        auto clip = MakeConstClip(1000, 1.0f, 1.0f);  // длинный -> не доиграет за блок

        // Stop конкретного голоса: один стоп, другой продолжает играть
        {
            AudioEngine eng; eng.InitHeadless(48000);
            AudioHandle h1 = eng.PlayOneShot(clip, 1.0f);
            AudioHandle h2 = eng.PlayOneShot(clip, 1.0f);
            CHECK(eng.SourceCount() == 2);
            CHECK(h1.IsPlaying());
            h1.Stop();
            std::vector<float> out(64 * 2, 0.0f);
            eng.OnData(out.data(), 64);          // h1 stopped -> снят со следующим OnData
            CHECK(eng.SourceCount() == 1);       // остался только h2
            CHECK(!h1.IsValid());                // h1 голос снят -> handle expired
            CHECK(h2.IsPlaying());
            CHECK_NEAR(out[0], 1.0f, 1e-4);      // в миксе только h2 (vol 1)
        }

        // Expired handle = безопасный no-op (доигравший голос), без краша
        {
            auto shortClip = MakeConstClip(2, 1.0f, 1.0f);
            AudioEngine eng; eng.InitHeadless(48000);
            AudioHandle h = eng.PlayOneShot(shortClip, 1.0f);
            std::vector<float> out(8 * 2, 0.0f);
            eng.OnData(out.data(), 8);           // 2-кадровый -> доиграл -> снят
            CHECK(eng.SourceCount() == 0);
            CHECK(!h.IsValid());
            h.Stop(); h.Pause(); h.SetVolume(0.5f); h.SetPosition({ 1.0f, 2.0f, 3.0f });  // no-op
            CHECK(!h.IsPlaying());
        }

        // SetPosition двигает позиционный голос (PlayClipAtPoint справа -> слева)
        {
            AudioEngine eng; eng.InitHeadless(48000);
            eng.SetListener(OriginListener());
            AudioHandle h = eng.PlayClipAtPoint(clip, { 5.0f, 0.0f, 0.0f }, 1.0f);
            std::vector<float> a(32 * 2, 0.0f); eng.OnData(a.data(), 32);
            CHECK(a[1] > a[0]);                  // справа: R > L
            h.SetPosition({ -5.0f, 0.0f, 0.0f });
            std::vector<float> ramp(32 * 2, 0.0f); eng.OnData(ramp.data(), 32);  // рампит право->лево
            std::vector<float> b(32 * 2, 0.0f);    eng.OnData(b.data(), 32);     // устаканилось слева
            CHECK(b[0] > b[1]);                  // слева: L > R
        }

        // Глобальный путь (Audio::) + null-safety current'а
        {
            AudioEngine eng; eng.InitHeadless(48000);
            Audio::SetCurrent(&eng);
            AudioHandle h = Audio::PlayOneShot(clip, 0.5f);
            CHECK(h.IsValid());
            CHECK(eng.SourceCount() == 1);
            h.Stop();
            Audio::SetCurrent(nullptr);
            AudioHandle h2 = Audio::PlayOneShot(clip, 1.0f);  // нет current -> invalid handle
            CHECK(!h2.IsValid());
        }
    }
}
