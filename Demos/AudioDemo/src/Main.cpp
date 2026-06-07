// Демо «AudioDemo» — miniaudio + TinySoundFont realtime синтез.
//
// Управление:
//   ЛКМ / пробел   — процедурный beep (sine через AudioClip::MakeSineBeep)
//   Q W E R T Y U  — live SF2 NoteOn (C D E F G A B), только если загружен piano.sf2
//   1              — запустить MIDI (assets/song.mid через piano.sf2)
//   2              — стоп MIDI
//   0              — все ноты off
//
// Файлы SF2/MIDI:
//   Демо работает и без них — только beep'ы. Для полного опыта положи:
//     Demos/AudioDemo/assets/piano.sf2   (например GeneralUser-GS или FluidR3)
//     Demos/AudioDemo/assets/song.mid    (любой .mid)
//   Тогда при старте консоль напишет "SF2 loaded" и клавиши заработают.

#include <Fire2D/Fire2D.h>
#include <cstdio>
#include <memory>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;

// --- Маленький индикатор состояния в виде цветного квадрата ----------------

class StatusIndicator : public GameObject {
public:
    void OnInit() override {
        auto tex = Assets::GetOrCreateTexture("audio_square_white", [] {
            constexpr int N = 32;
            std::vector<uint32_t> px(N * N, 0xFFFFFFFFu);
            Graphics::TextureOptions o; o.flipY = false;
            return Graphics::Texture::FromPixels(px.data(), N, N, RHI::PixelFormat::RGBA8, o);
        });
        auto* sr = AddComponent<SpriteRenderer>();
        sr->texture = tex;
        sr->size    = { 1.5f, 1.5f };
        sr->color   = { 0.3f, 0.8f, 0.3f, 1.0f };
    }
    void OnUpdate(float dt) override {
        // Плавно затухаем к зелёному (idle-цвет).
        if (auto* sr = GetComponent<SpriteRenderer>()) {
            const Color idle{ 0.3f, 0.8f, 0.3f, 1.0f };
            sr->color.r += (idle.r - sr->color.r) * dt * 3.0f;
            sr->color.g += (idle.g - sr->color.g) * dt * 3.0f;
            sr->color.b += (idle.b - sr->color.b) * dt * 3.0f;
        }
    }
    void Flash(Color c) {
        if (auto* sr = GetComponent<SpriteRenderer>()) sr->color = c;
    }
};

// --- Корневой объект сцены — слушает ввод, управляет аудио -----------------

class AudioDemoRoot : public GameObject {
public:
    void OnInit() override {
        // Процедурные beep'ы — разной частоты.
        m_ClipLow  = AudioClip::MakeSineBeep(220.0f, 0.2f, 48000);
        m_ClipMid  = AudioClip::MakeSineBeep(440.0f, 0.2f, 48000);
        m_ClipHigh = AudioClip::MakeSineBeep(880.0f, 0.2f, 48000);

        m_Indicator = GetScene()->Instantiate<StatusIndicator>();

        // Попытка загрузить SF2 и MIDI (опционально).
        m_SoundFont = Assets::LoadSoundFont("assets/piano.sf2");
        if (m_SoundFont) {
            m_SoundFont->ResetChannelState();
            auto src = m_SoundFont->CreateSource();
            Audio::Current()->AddSource(src);
            m_SfSource = src;
            std::printf("[AudioDemo] SF2 loaded: %d пресетов\n", m_SoundFont->PresetCount());
            if (m_SoundFont->PresetCount() > 0)
                std::printf("[AudioDemo] Пресет 0: %s\n", m_SoundFont->PresetName(0).c_str());
        } else {
            std::printf("[AudioDemo] SF2 не найден (положи assets/piano.sf2 — клавиши Q W E R T Y U активируются)\n");
        }
    }

    void OnUpdate(float /*dt*/) override {
        using namespace Input;

        // --- Процедурные beep'ы --------------------------------------------
        if (IsMousePressed(MouseButton::Left) || IsKeyPressed(Key::Space)) {
            Audio::PlayOneShot(m_ClipMid);
            m_Indicator->Flash({ 1, 1, 0.2f, 1 });
        }

        // --- SF2 live-синтез ----------------------------------------------
        if (m_SoundFont) {
            // Q=C4, W=D4, E=E4, R=F4, T=G4, Y=A4, U=B4 (MIDI 60, 62, 64, 65, 67, 69, 71)
            HandlePianoKey(Key::Q, 60);
            HandlePianoKey(Key::W, 62);
            HandlePianoKey(Key::E, 64);
            HandlePianoKey(Key::R, 65);
            HandlePianoKey(Key::T, 67);
            HandlePianoKey(Key::Y, 69);
            HandlePianoKey(Key::U, 71);
        }

        // --- MIDI playback ------------------------------------------------
        if (m_SoundFont && IsKeyPressed(Key::Num1) && !m_Midi) {
            m_Midi = m_SoundFont->PlayMidi("assets/song.mid", /*loop=*/true);
            if (m_Midi) {
                Audio::Current()->AddSource(m_Midi);
                std::printf("[AudioDemo] MIDI длина: %.1fs\n", m_Midi->DurationMs() / 1000.0);
                m_Indicator->Flash({ 0.4f, 0.4f, 1, 1 });
            } else {
                std::printf("[AudioDemo] assets/song.mid не найден\n");
            }
        }
        if (IsKeyPressed(Key::Num2) && m_Midi) {
            m_Midi->Stop();
            m_Midi.reset();
            m_Indicator->Flash({ 1, 0.3f, 0.3f, 1 });
        }
        if (m_SoundFont && IsKeyPressed(Key::Num0)) {
            m_SoundFont->NoteOffAll();
        }
    }

private:
    void HandlePianoKey(Input::Key key, int midiKey) {
        if (Input::IsKeyPressed(key)) {
            m_SoundFont->NoteOn(0, midiKey, 0.9f);
            m_Indicator->Flash({ 0.6f, 0.3f, 1, 1 });
        }
        if (Input::IsKeyReleased(key)) {
            m_SoundFont->NoteOff(0, midiKey);
        }
    }

    std::shared_ptr<AudioClip>   m_ClipLow, m_ClipMid, m_ClipHigh;
    std::shared_ptr<SoundFont>   m_SoundFont;
    std::shared_ptr<AudioSource> m_SfSource;
    std::shared_ptr<MidiTrack>   m_Midi;
    StatusIndicator*             m_Indicator = nullptr;
};

// --- Сцена -----------------------------------------------------------------

class AudioScene : public Scene {
public:
    void OnLoad() override {
        clearColor = { 0.07f, 0.07f, 0.1f, 1.0f };
        auto* cam = Instantiate<GameObject>()->AddComponent<Camera>(8.0f);
        cam->MakeMain();
        Instantiate<AudioDemoRoot>();
    }
};

class Game : public Application {
public:
    Game() : Application({ "Fire2D — Audio Demo (LMB/Space beep, QWERTYU piano, 1 MIDI, 2 stop, 0 allOff)", 1280, 720 }) {}
    void OnInit() override {
        LoadScene(std::make_unique<AudioScene>());
    }
};

int main(int, char**) { Game{}.Run(); }
