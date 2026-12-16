#include "Fire2D/Scene/SceneManager.h"
#include "Fire2D/Scene/Scene.h"
#include <algorithm>
#include <exception>
#include <unordered_set>
#include <utility>

namespace Fire2D {
namespace {
bool NormalizeGuid(std::string& value) {
    if (value.size() != 32 || value.find_first_not_of('0') == value.npos) return false;
    for (char& c : value) {
        if (c >= 'A' && c <= 'F') c += 'a' - 'A';
        if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'f')) return false;
    }
    return true;
}

bool ValidPath(std::string_view path) {
    if (!path.starts_with("Assets/") || path.find('\0') != path.npos ||
        path.find(':') != path.npos || path.find("//") != path.npos ||
        path.find("/../") != path.npos || path.find("/./") != path.npos) return false;
    const auto file = path.substr(path.rfind('/') + 1);
    if (file.size() <= 5) return false;
    auto ext = std::string(file.substr(file.size() - 5));
    for (char& c : ext) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return ext == ".fscn";
}
}

SceneManager::SceneManager() = default;
SceneManager::~SceneManager() = default;

std::string_view SceneManager::Entry::Name() const {
    auto file = std::string_view(path).substr(path.rfind('/') + 1);
    return file.substr(0, file.rfind('.'));
}

bool SceneManager::Fail(std::string message) {
    m_Error = std::move(message);
    return false;
}

bool SceneManager::Configure(std::vector<Entry> entries, Loader load, Activator activate) {
    if (m_Load) return Fail("Scene catalog is already installed");
    if (entries.empty() || !load) return Fail("Missing scene catalog or loader");
    std::unordered_set<std::string> paths, guids;
    for (auto& entry : entries) {
        std::replace(entry.path.begin(), entry.path.end(), '\\', '/');
        if (!ValidPath(entry.path) || !paths.insert(entry.path).second)
            return Fail("Invalid or duplicate scene path: " + entry.path);
        if (!NormalizeGuid(entry.guid) || !guids.insert(entry.guid).second)
            return Fail("Invalid or duplicate scene GUID for " + entry.path);
    }
    m_Entries = std::move(entries);
    m_Load = std::move(load);
    m_Activate = std::move(activate);
    m_Error.clear();
    return true;
}

const SceneManager::Entry* SceneManager::GetScene(size_t index) const {
    return index < m_Entries.size() ? &m_Entries[index] : nullptr;
}

bool SceneManager::LoadScene(size_t index) {
    const auto* entry = GetScene(index);
    if (!entry) return Fail("Scene index out of range: " + std::to_string(index));
    if (m_Loading) return Fail("Recursive scene load");
    m_Loading = true;
    struct Reset { bool& flag; ~Reset() { flag = false; } } reset{m_Loading};
    std::string reason;
    try {
        auto scene = m_Load(index, reason);
        if (!scene) return Fail("Cannot load " + entry->path + (reason.empty() ? "" : ": " + reason));
        m_Pending = std::move(scene);
        m_PendingIndex = index;
        m_Error.clear();
        return true;
    } catch (const std::exception& e) {
        return Fail("Cannot load " + entry->path + ": " + e.what());
    }
}

bool SceneManager::LoadScene(std::string_view nameOrPath) {
    std::string key(nameOrPath);
    std::replace(key.begin(), key.end(), '\\', '/');
    const bool full = key.find('/') != key.npos;
    std::optional<size_t> match;
    for (size_t i = 0; i < m_Entries.size(); ++i) {
        const auto& entry = m_Entries[i];
        if (full ? entry.path != key : entry.Name() != key) continue;
        if (match) return Fail("Ambiguous scene name: " + key + ". Use the project path or GUID");
        match = i;
    }
    return match ? LoadScene(*match) : Fail("Scene not in build: " + key);
}

bool SceneManager::LoadSceneByGuid(std::string_view guid) {
    std::string key(guid);
    if (!NormalizeGuid(key)) return Fail("Invalid scene GUID");
    for (size_t i = 0; i < m_Entries.size(); ++i)
        if (m_Entries[i].guid == key) return LoadScene(i);
    return Fail("Scene GUID not in build: " + key);
}
} // namespace Fire2D
