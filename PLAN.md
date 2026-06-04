# План 2D движка на C++ с фокусом на WebGL

## 1. Архитектура и стек

- **Язык**: C++20 (модули, concepts, ranges)
- **Компиляция в Web**: Emscripten → WebAssembly + WebGL2
- **Нативная сборка**: та же кодовая база через SDL2/GLFW + OpenGL ES 3.0 (совместим с WebGL2)
- **Сборка**: CMake + пресеты (native/web), vcpkg для зависимостей
- **Причина WebGL2, а не WebGPU**: максимальное покрытие браузеров; API близок к GLES3

## 2. Слои движка (снизу вверх)

**Platform Layer**
- Абстракция окна/контекста (SDL2 нативно, `emscripten_set_main_loop` для web)
- Ввод: клавиатура, мышь, тач, геймпад
- Файловая система: нативно `std::filesystem`, web — virtual FS через Emscripten preload/IDBFS
- Таймер, лог, ассерты

**RHI (Render Hardware Interface)**
- Тонкая обёртка над GL: `Buffer`, `Texture`, `Shader`, `Pipeline`, `Framebuffer`
- Единый GLSL диалект (ES 3.00 es), препроцессор для вариантов
- State cache (убрать избыточные `glBindXxx`)

**Рендер 2D**
- Batch renderer (sprite batching по текстуре/материалу, динамический VBO)
- Texture atlas / bindless-эмуляция через texture arrays
- Камера 2D (ortho), world/screen coords
- Слои и сортировка (z-order, y-sort)
- Primitives: lines, quads, polygons, SDF-текст
- Postprocess chain (FBO ping-pong): bloom, vignette, CRT
- Тайлмапы (chunked, frustum culling)
- Частицы (CPU emitter → GPU instancing)
- Skeletal 2D (Spine-like) — опционально

**Ассеты**
- Асинхронная загрузка (на web — `fetch` через Emscripten)
- Форматы: PNG/QOI (изобр.), KTX2 (сжатые текстуры), JSON/TOML (сцены), MSDF (шрифты)
- Hot-reload в dev-сборке

**Сцена / Gameplay**
- ECS (EnTT или свой) — лучше для 2D с тысячами объектов
- Transform иерархия, Scene graph
- Компоненты: Sprite, Animator, Tilemap, Collider, RigidBody, Script, AudioSource

**Физика**
- Box2D (есть emscripten-порт) для твёрдых тел
- Свои коллайдеры для простых случаев (AABB, circle, raycast)

**Аудио**
- OpenAL-soft / miniaudio (работает в браузере через WebAudio backend)

**Скриптинг**
- Lua (sol2) или отказ в пользу C++ hot-reload через dll/wasm-модули

**UI**
- Dear ImGui для редактора/дебага
- Игровой UI: свой retained-mode (anchors, layout, 9-slice)

## 3. Web-специфика

- Main loop через `emscripten_set_main_loop_arg` с `simulate_infinite_loop=false`
- Размер heap, `ALLOW_MEMORY_GROWTH`
- Потоки: `-pthread` + COOP/COEP заголовки на сервере
- Потеря контекста WebGL → обработчик восстановления ресурсов
- DPR/resize через `emscripten_set_resize_callback`
- Сохранения: IndexedDB через IDBFS

## 4. Дорожная карта (этапы)

1. **MVP ядро** (2–3 нед): CMake + Emscripten сборка, окно, GL-контекст, очистка экрана в браузере
2. **RHI + sprite batch** (3 нед): загрузка PNG, один спрайт, батчинг 10k+ спрайтов
3. **Input + камера + тайлмап** (2 нед)
4. **Ассет-пайплайн + hot-reload** (2 нед)
5. **ECS + сцены** (3 нед)
6. **Физика + аудио** (2 нед)
7. **Текст (MSDF) + UI** (2 нед)
8. **Постпроцесс + частицы** (2 нед)
9. **Редактор на ImGui** (4 нед): иерархия, инспектор, сцен-вьюпорт
10. **Демо-игра** для валидации API

## 5. Ключевые решения заранее

- Координаты: Y-вверх, метры, pixel-per-unit настраиваемый
- Цвет: linear в шейдерах, sRGB в текстурах
- Единый аллокатор для кадровых данных (frame arena)
- Детерминизм fixed-step симуляции + интерполяция рендера
