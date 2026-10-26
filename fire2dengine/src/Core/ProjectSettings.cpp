#include "Fire2D/Core/ProjectSettings.h"
#include "Fire2D/IO/ProjectSettings/ProjectSettingsBin.h"

#include <cstring>
#include <unordered_map>

namespace Fire2D::ProjectSettings {
namespace {

const std::uint8_t* g_Blob     = nullptr;
std::size_t         g_BlobSize = 0;
bool                g_Parsed   = false;

std::unordered_map<std::string, std::string> g_Fields;
std::string g_Company, g_Product, g_Version;

uint16_t ReadU16(const std::uint8_t* p) {
    return (uint16_t)(p[0] | (p[1] << 8));   // little-endian
}

void ParseBlob() {
    g_Fields.clear();
    const std::uint8_t* p = g_Blob;
    std::size_t n = g_BlobSize;
    // header: magic[4] + version(u16) + count(u16) = 8 байт
    if (p && n >= 8 &&
        std::memcmp(p, IO::kProjectSettingsMagic, 4) == 0 &&
        ReadU16(p + 4) == IO::kProjectSettingsVersion)
    {
        const uint16_t count = ReadU16(p + 6);
        std::size_t off = 8;
        for (uint16_t i = 0; i < count; ++i) {
            if (off + 2 > n) break;
            const uint16_t keyLen = ReadU16(p + off); off += 2;
            if (off + keyLen > n) break;
            std::string key((const char*)p + off, keyLen); off += keyLen;
            if (off + 2 > n) break;
            const uint16_t valLen = ReadU16(p + off); off += 2;
            if (off + valLen > n) break;
            std::string val((const char*)p + off, valLen); off += valLen;
            g_Fields.emplace(std::move(key), std::move(val));
        }
    }

    auto field = [](const char* k, const char* def) -> std::string {
        auto it = g_Fields.find(k);
        return it != g_Fields.end() ? it->second : std::string(def);
    };
    g_Company = field("company", "DefaultCompany");
    g_Product = field("product", "App");
    g_Version = field("version", "0.1.0");
    g_Parsed  = true;
}

void EnsureParsed() { if (!g_Parsed) ParseBlob(); }

} // namespace

void SetBakedBlob(const std::uint8_t* data, std::size_t size) {
    g_Blob     = data;
    g_BlobSize = size;
    g_Parsed   = false;   // перепарсить при следующем доступе
}

const std::string& Company() { EnsureParsed(); return g_Company; }
const std::string& Product() { EnsureParsed(); return g_Product; }
const std::string& Version() { EnsureParsed(); return g_Version; }

std::string Get(std::string_view key, std::string_view fallback) {
    EnsureParsed();
    auto it = g_Fields.find(std::string(key));
    return it != g_Fields.end() ? it->second : std::string(fallback);
}

} // namespace Fire2D::ProjectSettings
