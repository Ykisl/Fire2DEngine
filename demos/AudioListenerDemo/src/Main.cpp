// AudioListenerDemo - живой ear-check spatial-audio (AudioListener + AudioSource).
//
// Сцена: ortho-камера в центре с AudioListener ("уши" в origin). Оранжевый
// источник (AudioSource, зацикленный гул) движется по сцене вокруг центра -
// слышно, как он панорамируется лево<->право и громче у центра (затухание по
// дистанции). Бирюзовый маркер = listener.
//
// Звуки - запечённые .fsnd из assets/Sfx (Fire2DSoundc, см. CMakeLists + .meta):
//   Hum  - .ogg, load compressed: Vorbis в RAM как есть, голос декодирует сам;
//   Ping - .wav -> QOA, распакован при загрузке, тишина в начале срезана.
// Гул меняет высоту со скоростью источника (AudioSource::pitch, как обороты).
//
// Управление:
//   1 - spatialBlend 1.0 (3D: пан+затухание) <-> 0.0 (2D: центр, без позиции)
//   2 - PlayClipAtPoint: позиционный one-shot на месте источника (engine-scoped,
//       переживает эмиттер). Каждый звон чуть другой (pitchRandom), не больше
//       3 сразу (maxInstances) - зажми клавишу/долби: не каша
//   3 - StopAll (жёсткий стоп всех голосов)
//   4 - slow-mo шины SFX (bus pitch 1 <-> 0.5): всё на шине - вдвое медленнее

#include <Fire2D/Fire2D.h>

#include <cmath>
#include <memory>
#include <string>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

// Движущийся 3D-источник: зацикленный тон + орбита вокруг listener'а (origin).
class SoundSource : public GameObject {
public:
    void OnInit() override {
        auto* sr = AddComponent<SpriteRenderer>();
        sr->SetTexture(Graphics::Texture::White());
        sr->size    = { 0.7f, 0.7f };
        sr->color   = { 1.0f, 0.55f, 0.2f, 1.0f };

        m_Audio = AddComponent<AudioSource>();
        m_Audio->clip         = Assets::LoadAudioClip("fres://Sfx/Hum");
        m_Audio->loop         = true;
        m_Audio->playOnAwake  = true;
        m_Audio->volume       = 0.6f;
        m_Audio->spatialBlend = 1.0f;                      // 3D
        m_Audio->minDistance  = 1.0f;
        m_Audio->maxDistance  = 12.0f;
        m_Audio->rolloffMode  = AudioRolloffMode::Linear;  // для демо нагляднее
        m_Audio->outputBus    = Audio::GetBus("SFX");
    }

    void OnStart() override {
        m_Ping = Assets::LoadAudioClip("fres://Sfx/Ping");   // держим: кэш ассетов - weak
    }

    void OnUpdate(float dt) override {
        m_T += dt;
        // Проходит сквозь центр (близко/громко/центр) и к краям (далеко/панорама).
        const float x = std::sin(m_T * 0.8f) * 7.0f;
        const float y = std::cos(m_T * 0.5f) * 2.0f;
        transform.SetPosition(Vec2{ x, y });
        // Быстрее летит - выше гудит (|vx| до 5.6 ед/с -> pitch 0.85..1.25).
        const float speed = std::fabs(std::cos(m_T * 0.8f));
        m_Audio->pitch = 0.85f + 0.4f * speed;

        if (Input::IsKeyPressed(Input::Key::Num1)) {
            m_3D = !m_3D;
            m_Audio->spatialBlend = m_3D ? 1.0f : 0.0f;
            FIRE2D_INFO(std::string("spatialBlend: ")
                        + (m_3D ? "1.0 (3D - пан + затухание)" : "0.0 (2D - центр)"));
        }
        if (Input::IsKeyPressed(Input::Key::Num2)) {
            AudioPlayParams p;
            p.volume       = 0.9f;
            p.pitchRandom  = 0.08f;                  // каждый звон чуть другой
            p.maxInstances = 3;                      // долбёжка клавиши - не каша
            p.bus          = Audio::GetBus("SFX");
            Audio::PlayClipAtPoint(m_Ping, transform.position(), p);
            FIRE2D_INFO("PlayClipAtPoint - позиционный one-shot (переживает эмиттер)");
        }
        if (Input::IsKeyPressed(Input::Key::Num3)) {
            Audio::StopAll();
            FIRE2D_INFO("StopAll");
        }
        if (Input::IsKeyPressed(Input::Key::Num4)) {
            AudioBus* sfx = Audio::GetBus("SFX");
            sfx->pitch = sfx->pitch == 1.0f ? 0.5f : 1.0f;
            FIRE2D_INFO(sfx->pitch == 1.0f ? "SFX bus pitch 1.0" : "SFX bus pitch 0.5 (slow-mo)");
        }

        // Визуал: кольца min/max вокруг listener'а + луч к источнику.
        Debug::DrawCircle({ 0.0f, 0.0f }, m_Audio->minDistance, { 0.3f, 0.9f, 0.9f, 0.5f });
        Debug::DrawCircle({ 0.0f, 0.0f }, m_Audio->maxDistance, { 0.3f, 0.5f, 0.9f, 0.22f });
        Debug::DrawLine({ 0.0f, 0.0f }, transform.position(), { 1.0f, 1.0f, 1.0f, 0.3f }, 0.03f);
    }

private:
    AudioSource* m_Audio = nullptr;
    std::shared_ptr<AudioClip> m_Ping;
    float m_T  = 0.0f;
    bool  m_3D = true;
};

// Бирюзовый маркер на месте listener'а (origin).
class ListenerMarker : public GameObject {
public:
    void OnInit() override {
        auto* sr = AddComponent<SpriteRenderer>();
        sr->SetTexture(Graphics::Texture::White());
        sr->size    = { 0.5f, 0.5f };
        sr->color   = { 0.3f, 0.95f, 0.95f, 1.0f };
    }
};

class DemoScene : public Scene {
public:
    void OnLoad() override {
        auto* camGo = Instantiate<GameObject>();
        auto* cam   = camGo->AddComponent<Camera>(9.0f);
        cam->backgroundColor = { 0.06f, 0.07f, 0.10f, 1.0f };
        cam->MakeMain();
        camGo->AddComponent<AudioListener>();   // "уши" в центре (origin) - авто-активен

        Instantiate<ListenerMarker>();
        Instantiate<SoundSource>();

        FIRE2D_INFO("AudioListenerDemo: 1 = 2D/3D, 2 = PlayClipAtPoint, 3 = StopAll, 4 = slow-mo");
    }
};

class AudioListenerDemo : public Application {
public:
    AudioListenerDemo()
        : Application(WindowDesc{ "Fire2D - AudioListenerDemo (spatial audio)", 1024, 768 }) {}

    void OnInit() override {
        Assets::MountFres("AudioListenerDemo.fres");
        LoadScene(std::make_unique<DemoScene>());
    }
};

} // namespace

int main(int, char**) {
    AudioListenerDemo demo;
    demo.Run();
    return 0;
}
