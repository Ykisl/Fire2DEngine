#pragma once

#include "Fire2D/Fire2DExport.h"
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Fire2D {
class Scene;

// One per Application. The host supplies the asset format and loading policy.
// All calls run on the game thread. Scene replacement happens at the frame boundary.
class FIRE2D_EXPORT SceneManager {
public:
    struct Entry {
        std::string guid;
        std::string path; // project-relative, e.g. Assets/Levels/Menu.fscn
        std::string_view Name() const;
    };
    using Loader = std::function<std::unique_ptr<Scene>(size_t, std::string&)>;
    using Activator = std::function<void(Scene&)>;

    SceneManager();
    ~SceneManager();
    SceneManager(const SceneManager&) = delete;
    SceneManager& operator=(const SceneManager&) = delete;

    // Install once, before the startup request. The order defines build indices.
    bool Configure(std::vector<Entry> entries, Loader load, Activator activate = {});
    size_t SceneCount() const { return m_Entries.size(); }
    const Entry* GetScene(size_t index) const;
    std::optional<size_t> ActiveIndex() const { return m_Active; }
    std::optional<size_t> PendingIndex() const { return m_PendingIndex; }
    const std::string& LastError() const { return m_Error; }

    // A failed request preserves both the active scene and any valid queued request.
    bool LoadScene(size_t buildIndex);
    bool LoadScene(std::string_view nameOrPath);
    bool LoadSceneByGuid(std::string_view guid);

private:
    friend class Application;
    std::vector<Entry> m_Entries;
    Loader m_Load;
    Activator m_Activate;
    std::optional<size_t> m_Active, m_PendingIndex;
    std::unique_ptr<Scene> m_Pending;
    std::string m_Error;
    bool m_Loading = false;
    bool Fail(std::string message);
};
} // namespace Fire2D
