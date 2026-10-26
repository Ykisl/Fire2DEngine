#include "Fire2D/IO/FileSystem.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/IO/FresMount.h"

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
    m_Mounts.push_back(std::move(mount));
    return true;
}

void FileSystem::UnmountAll() {
    m_Mounts.clear();
}

bool FileSystem::ReadAsset(std::string_view uri, std::vector<uint8_t>& out) {
    const std::string_view path = StripScheme(uri);
    for (auto& m : m_Mounts) {
        if (m->ReadAsset(path, out)) return true;
    }
    return false;
}

bool FileSystem::Exists(std::string_view uri) const {
    const std::string_view path = StripScheme(uri);
    for (const auto& m : m_Mounts) {
        if (m->Exists(path)) return true;
    }
    return false;
}

} // namespace Fire2D::IO
