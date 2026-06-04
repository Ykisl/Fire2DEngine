#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Audio/AudioClip.h"
#include "Fire2D/Audio/SoundFont.h"
#include "Fire2D/Graphics/Texture.h"

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>

namespace Fire2D {

// AssetManager — кэш ассетов с weak-ссылками.
//
// Логика: пользователи получают shared_ptr<Texture>. Менеджер хранит weak_ptr
// по ключу. Повторный запрос с тем же ключом вернёт ту же текстуру, если
// она ещё жива. Когда последний shared_ptr исчезает — ассет выгружается
// автоматически (weak_ptr протухает; UnloadUnused() удалит запись).
//
// Для удержания "навсегда" — просто держи shared_ptr где-то (например в
// GameObject-компоненте). Никаких ref-count-ов вручную считать не надо.
class FIRE2D_EXPORT AssetManager {
public:
    // --- Текстуры из файла ----------------------------------------------------
    // Ключ кэша — сам path. Одинаковые пути с разными opts возвращают ТУ ЖЕ
    // текстуру (первые opts «выигрывают»). Если нужно раздельно — используй
    // GetOrCreateTexture с разными ключами.
    std::shared_ptr<Graphics::Texture> LoadTexture(
        const std::string& path,
        const Graphics::TextureOptions& opts = Graphics::TextureOptions{});

    // --- Процедурные текстуры -------------------------------------------------
    // Ключ задаёт пользователь; factory вызывается только при промахе кэша.
    // Пример:
    //   auto tex = Assets::GetOrCreateTexture("circle_yellow",
    //       []{ return MakeCircle({1,.9f,.2f,1}); });
    std::shared_ptr<Graphics::Texture> GetOrCreateTexture(
        const std::string& key,
        const std::function<std::shared_ptr<Graphics::Texture>()>& factory);

    // Удалить конкретный ключ из кэша. Если на него ещё держат shared_ptr —
    // текстура останется жива, но следующий Load/GetOrCreate создаст новую.
    void Unload(const std::string& key);

    // Удалить все протухшие weak-записи (ассеты, которые никто не держит).
    // Полезно после смены сцены, если хочешь сжать таблицу.
    void UnloadUnused();

    // Очистить всю таблицу (не влияет на живущие shared_ptr у пользователей).
    void Clear();

    // --- Audio ---------------------------------------------------------------
    std::shared_ptr<AudioClip> LoadAudioClip(const std::string& path);

    // SoundFont (.sf2) — sampleRate берётся из текущего AudioEngine через
    // Audio::Current(), поэтому Init движка должен быть до загрузки.
    std::shared_ptr<SoundFont> LoadSoundFont(const std::string& path);

    std::size_t CachedCount() const {
        return m_Textures.size() + m_AudioClips.size() + m_SoundFonts.size();
    }

private:
    std::unordered_map<std::string, std::weak_ptr<Graphics::Texture>> m_Textures;
    std::unordered_map<std::string, std::weak_ptr<AudioClip>>         m_AudioClips;
    std::unordered_map<std::string, std::weak_ptr<SoundFont>>         m_SoundFonts;
};

// --- Глобальный доступ (current asset manager) ------------------------------
// Application регистрирует свой AssetManager как "текущий" при создании.
// Это даёт свободный доступ из любого места кода, не таская указатель через
// цепочки вызовов. Аналог Graphics::MainCamera().
namespace Assets {

FIRE2D_EXPORT AssetManager* Current();
FIRE2D_EXPORT void           SetCurrent(AssetManager* mgr);

FIRE2D_EXPORT std::shared_ptr<Graphics::Texture> LoadTexture(
    const std::string& path,
    const Graphics::TextureOptions& opts = Graphics::TextureOptions{});

FIRE2D_EXPORT std::shared_ptr<Graphics::Texture> GetOrCreateTexture(
    const std::string& key,
    const std::function<std::shared_ptr<Graphics::Texture>()>& factory);

FIRE2D_EXPORT std::shared_ptr<AudioClip> LoadAudioClip(const std::string& path);
FIRE2D_EXPORT std::shared_ptr<SoundFont> LoadSoundFont(const std::string& path);

} // namespace Assets

} // namespace Fire2D
