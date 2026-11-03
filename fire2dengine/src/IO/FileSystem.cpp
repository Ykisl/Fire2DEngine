#include "Fire2D/IO/FileSystem.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/IO/FresMount.h"

#include <algorithm>
#include <mutex>

namespace Fire2D::IO {

FileSystem& FileSystem::Instance() {
    static FileSystem instance;
    return instance;
}

std::string_view FileSystem::StripScheme(std::string_view uri) {
    constexpr std::string_view kFresPrefix = "fres://";
    if (uri.size() >= kFresPrefix.size() &&
        uri.substr(0, kFresPrefix.size()) == kFresPrefix) {
        return uri.substr(kFresPrefix.size());
    }
    return uri;
}

bool FileSystem::MountFres(const std::string& fresPath) {
    auto mount = std::make_unique<FresMount>();
    if (!mount->Open(fresPath)) {
        FIRE2D_ERROR(std::string("FileSystem: failed to mount .fres: ") + fresPath);
        return false;
    }
    std::unique_lock lock(m_Mutex);
    m_Mounts.push_back(std::move(mount));
    return true;
}

IMount* FileSystem::Mount(std::unique_ptr<IMount> mount, bool front) {
    if (!mount) {
        return nullptr;
    }

    IMount* raw = mount.get();
    std::unique_lock lock(m_Mutex);
    if (front) {
        m_Mounts.insert(m_Mounts.begin(), std::move(mount));
    } else {
        m_Mounts.push_back(std::move(mount));
    }
    return raw;
}

bool FileSystem::Unmount(const IMount* mount) {
    std::unique_lock lock(m_Mutex);
    const auto it = std::find_if(m_Mounts.begin(), m_Mounts.end(),
        [mount](const std::unique_ptr<IMount>& m) { return m.get() == mount; });
    if (it == m_Mounts.end()) {
        return false;
    }
    m_Mounts.erase(it);
    return true;
}

void FileSystem::UnmountAll() {
    std::unique_lock lock(m_Mutex);
    m_Mounts.clear();
}

bool FileSystem::ReadAsset(std::string_view uri, std::vector<uint8_t>& out) {
    const std::string_view path = StripScheme(uri);
    std::shared_lock lock(m_Mutex);
    for (auto& m : m_Mounts) {
        if (m->ReadAsset(path, out)) return true;
    }
    return false;
}

bool FileSystem::Exists(std::string_view uri) const {
    const std::string_view path = StripScheme(uri);
    std::shared_lock lock(m_Mutex);
    for (const auto& m : m_Mounts) {
        if (m->Exists(path)) return true;
    }
    return false;
}

} // namespace Fire2D::IO
