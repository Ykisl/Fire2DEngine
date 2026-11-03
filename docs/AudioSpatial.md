# Fire2D Spatial Audio

Unity-style пространственный звук: компоненты `AudioListener` + `AudioSource`,
2D/3D-спатиализация (equal-power пан + дистанционное затухание), engine-scoped
fire-and-forget one-shot'ы с `AudioHandle`, и сменный spatializer-seam под
будущий HRTF. Низкоуровневый аудио-стек (miniaudio + AudioEngine + voices)
описан в основном CLAUDE.md; здесь - пространственный слой поверх него.

---

## Слои и файлы (DAG: Scene -> Audio -> Math)

`AudioVoice`/`AudioEngine`/спатиализатор живут в `Audio/` (ниже Scene); два
Component'а - в `Scene/` (могут включать `Audio/`, не наоборот).

| Файл | Что |
|---|---|
| `Audio/AudioVoice.h` | базовый render-node (бывш. `AudioSource`); + `VoiceSpatial spatial` / `VoiceRampState ramp` |
| `Audio/OneShotVoice.{h,cpp}` | voice поверх `AudioClip` (PCM16 или свой декодер сжатого); transport через atomics; lock-free Render -> спатиализуем |
| `Audio/VoiceSpatial.h` | per-voice spatial-параметры (game пишет, audio читает) |
| `Audio/VoiceRampState.h` | audio-thread-private gain-ramp (анти-щелчок) |
| `Audio/ListenerState.h` | снимок "ушей" (POD: position/right/forward/up/velocity/valid) |
| `Audio/AudioRolloffMode.h` | `Logarithmic / Linear / Custom` |
| `Audio/RolloffCurve.h` | кусочно-линейная кривая для Custom (self-contained, не Particles) |
| `Audio/Spatializer/ISpatializer.h` | seam: `ComputeGains(voice, listener, g2L,g2R,g3L,g3R)` |
| `Audio/Spatializer/PanSpatializer.{h,cpp}` | MVP: equal-power пан + затухание |
| `Audio/AudioHandle.{h,cpp}` | невладеющий handle на конкретный one-shot (weak_ptr) |
| `Scene/AudioListener.{h,cpp}` | "уши" сцены (singleton, как Camera::MakeMain) |
| `Scene/AudioSource.{h,cpp}` | Unity-parity компонент-эмиттер |

### Ренейм (HARD BREAK, без shim)
Низкоуровневый render-node `Fire2D::AudioSource` -> **`Fire2D::AudioVoice`**,
чтобы освободить имя `AudioSource` под Unity-компонент. `OneShotSource` ->
`OneShotVoice` (вынесен в свой файл). Наследники (`MidiTrack`/`SoundFont`-
voices) и `AudioEngine::AddSource`/`RemoveSource` мигрированы. (`Music` позже
удалён целиком: музыка - тот же `AudioClip` с `load stream`, см. CLAUDE.md
"Asset bundles → .fsnd".)
Downstream (submodule) - правит исходники при бампе.

---

## AudioListener

"Уши" в мире. Обычно на главной камере. Один активный (как `Camera::MakeMain`):
первый созданный активируется автоматически, `MakeActive()` перебивает. Каждый
кадр (`OnLateUpdate`) пушит свою позу в `AudioEngine`; нет активного -> 3D-звук
непозиционирован (центр без затухания).

```cpp
auto* camGo = Instantiate<GameObject>();
auto* cam   = camGo->AddComponent<Camera>(9.0f);
cam->MakeMain();
camGo->AddComponent<AudioListener>();   // "уши" в позиции этого GameObject'а
```

Снимает `transform.position()` + `right()/forward()/up()` + velocity (дельта
позиции / dt, под Phase-2 доплер). Teardown (`OnDisable`, вкл. scene-swap) ->
снимает active + пушит `Identity` -> движок откатывается к 2D.

---

## AudioSource (компонент)

Unity-parity эмиттер. Играет `AudioClip` (любой load type) с 2D/3D-пространственностью.
Привязан к GameObject -> глохнет со сценой (`OnDisable` детачит все голоса).

```cpp
auto* sr = go->AddComponent<AudioSource>();
sr->clip         = Assets::LoadAudioClip("fres://Audio/engine.ogg");
sr->loop         = true;
sr->playOnAwake  = true;
sr->volume       = 0.8f;
sr->spatialBlend = 1.0f;                       // 0 = 2D, 1 = 3D
sr->minDistance  = 1.0f;
sr->maxDistance  = 30.0f;
sr->rolloffMode  = AudioRolloffMode::Linear;   // или Logarithmic / Custom(+customRolloff)
sr->outputBus    = Audio::GetBus("SFX");
// API: Play/Stop/Pause/UnPause/PlayOneShot/IsPlaying/SetTime/Time.
```

| Поле | Дефолт | Что |
|---|---|---|
| `clip` | null | `AudioClip` |
| `playOnAwake` | true | `Play()` в `OnStart` если есть clip |
| `loop` / `mute` | false | |
| `volume` | 1 | 0..1 |
| `spatialBlend` | 0 | 0=2D (panStereo), 1=3D (пан+затухание) |
| `panStereo` | 0 | -1..1 (2D-доля) |
| `minDistance` / `maxDistance` | 1 / 500 | окно затухания |
| `rolloffMode` (+`customRolloff`) | Logarithmic | Log / Linear / Custom |
| `outputBus` | null=master | mixer-шина |
| `pitch` | 1 | скорость/высота (× pitch шины), можно менять каждый кадр |
| `dopplerLevel` / `spread` | 0 / 0 | **Phase-2** (warn-once при != дефолт) |

Каждый кадр (`OnLateUpdate`) пушит мировую позицию + spatial-параметры + scalar
volume в свой voice. `PlayOneShot(clip)` слоит транзиент поверх primary'а
(трекается -> детачится с компонентом), возвращает `AudioHandle`.

---

## Спатиализация (DSP)

`OnData` для voice с `spatial.spatializeEnabled` идёт через спатилайзер:
**`ComputeGains` -> blend(2D, 3D) + mono-downmix + gain-ramp**.

- **2D-доля** (`g2`): линейный `panStereo` passthrough по исходным L/R. Центр =
  **0 dB** (совпадает с legacy one-shot, без -3 dB провала).
- **3D-доля** (`g3`): equal-power пан по listener-relative направлению
  (`pan = dot(normalize(srcPos - listenerPos), listener.right)`,
  `gainL=cos((pan+1)*pi/4)`, `gainR=sin(...)`; центр = -3 dB, мощность константна)
  × затухание. Считается по **mono = 0.5*(L+R)** -> стерео-клип в 3D не панится
  дважды.
- **`spatialBlend`** лерпит: `out = (1-blend)*g2*stereo + blend*g3*mono`.
- **Затухание**: `Logarithmic` (Unity-дефолт) `min/dist`; `Linear` `1->0` над
  `[min,max]`; `Custom` по `RolloffCurve`. За `maxDistance` замирает на значении
  в max.
- **gain-ramp**: целевые гейны интерполируются по блоку (`VoiceRampState`,
  audio-thread-private) -> нет zipper/щелчков при резком изменении пана/затухания.
  Первый блок прайм'ится на target (без фейда из нуля); под-заполнение (EOF)
  замораживает cur на последнем кадре.

### Spatializer seam
`ISpatializer` - сменный. MVP = `PanSpatializer`. Phase-2 HRTF/surround
подменяет его через `AudioEngine::SetSpatializer` - **AudioEngine-микс,
компоненты и handoff не трогаются** (выход остаётся стерео; меняется только
"как из позиции получаются 2 канала": пан -> свёртка с HRIR).

> **Это чистое стерео** (2 канала): амплитудный пан L/R + затухание - ровно как
> 3D-аудио Unity по умолчанию (без HRTF-плагина). Перёд/зад и высота на стерео
> неразрешимы без HRTF (Phase-2, тот же seam). Surround 5.1/7.1 - многоканальный
> выход (Phase-2).

---

## Engine-scoped звуки + AudioHandle

Звук может быть **scene-scoped** (компонент, глохнет со сценой) или
**engine-scoped** (free-функция, под полным контролем игры - не глушится
автоматически):

```cpp
Audio::PlayOneShot(clip, vol);                    // 2D безхозный блип (UI)
Audio::PlayClipAtPoint(clip, worldPos, vol);      // позиционный, переживает эмиттер
Audio::StopAll();                                  // явный рез (выход в меню)
Audio::StopAll(Audio::GetBus("SFX"));              // по шине
```

**`PlayClipAtPoint`** - Unity-идиома для звука, переживающего эмиттер (взрыв на
смерти объекта): ловит мировую позицию СЕЙЧАС, спавнит самозавершающийся
3D-голос. Движок НЕ глушит engine-scoped на scene-swap (полный контроль у игры).

### AudioHandle (выше Unity)
`PlayOneShot`/`PlayClipAtPoint` возвращают **`AudioHandle`** - то, чего в Unity
нет (там `void`): управление ИМЕННО этим звуком.

```cpp
AudioHandle h = Audio::PlayClipAtPoint(whoosh, pos, 1.0f);
h.SetPosition(rocketPos);   // двигать позиционный звук без GameObject'а
h.SetVolume(0.5f);          // fade/ducking конкретного звука
if (cancelled) h.Stop();    // оборвать ИМЕННО его
```

**Невладеющий (`weak_ptr`)** - не создаёт утечек/ручной очистки:
- handle НЕ держит голос живым; владелец один - `AudioEngine` (авто-cleanup на
  `IsFinished`, как и без handle);
- доигравший/снятый голос -> `lock()`==null -> все методы тихий **no-op** (нет
  dangling);
- бросить handle безопасно - чистить нечего.
- Лупящий fire-and-forget = единственная "ответственность": его надо остановить
  явно (логика геймплея, не память). Для лупов безопаснее `AudioSource`-компонент
  (авто-teardown).

---

## Lifetime & threading

- **Listener handoff**: `SetListener` пишет под `m_Mutex`; `OnData` читает под
  тем же локом (audio-thread его и так держит весь микс - отдельный lock-free
  double-buffer НЕ нужен).
- **Per-voice spatial**: пишет game-thread (компонент), читает audio-thread -
  через no-tear aligned-поля (тот же паттерн, что `volume`/`bus`); ramp
  поглощает одно-блочную staleness.
- **Voice transport**: `Stop/Pause/Seek/Loop` - atomic-команды; `m_Cursor`
  audio-thread-private (чинит torn-write).
- **Ownership**: компонент со-владеет своими голосами (shared_ptr) + детачит на
  `OnDisable`; engine - единственный владелец fire-and-forget. Снятие под
  `m_Mutex` (OnData его держит) -> голос не рушится во время Render.
- **Спатиализуется любой AudioClip**: `OneShotVoice` lock-free - распакованный
  PCM16 читает напрямую, у сжатого клипа (CompressedInMemory/Streaming) свой
  декодер без локов. Музыка/радио на `AudioSource` - позиционные, как любой
  клип. Остальные голоса (`MidiTrack`/`SoundFont`/`AudioStream`) - legacy
  non-spatial ветка.

---

## Staging

| MVP (готово) | Phase-2 (нужен ресемплер / доп. DSP) |
|---|---|
| 2D/3D blend + equal-power пан + затухание | (pitch - сделан: голос + шина + AudioPlayParams) |
| Log/Linear/Custom rolloff | `dopplerLevel` (relative-velocity pitch) |
| mono-downmix + gain-ramp | `spread` стерео-конус |
| AudioListener + AudioSource + транспорт | HRTF-спатилайзер (тот же seam) |
| PlayClipAtPoint / StopAll / AudioHandle | стрим с диска + декод на рабочем потоке |
| спатиализация любого AudioClip (в т.ч. музыки) | |

Phase-2-инертные поля (`dopplerLevel`/`spread`) при != дефолт ->
**warn-once** (no silent footgun).

---

## Тесты и демо

- **`tests/EngineTests` Audio suite** (70 checks, headless): PanSpatializer
  пан/затухание pure-CPU; offline-render через `AudioEngine::InitHeadless` +
  ручной `OnData` (legacy байт-идентичность, 2D-passthrough 0 dB, 3D пан вправо
  = atten, mono-downmix, near>far); OneShotVoice transport; RolloffCurve;
  AudioHandle (stop-конкретного / expired-no-op / SetPosition / global+null).
  Звук нельзя "посмотреть" -> проверяем реальными сэмплами (empirical > abstract).
- **`demos/AudioListenerDemo`**: движущийся 3D-источник вокруг listener'а
  (пан + затухание на слух); 1 = 2D/3D A/B, 2 = PlayClipAtPoint, 3 = StopAll.
