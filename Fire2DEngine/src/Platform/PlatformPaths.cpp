#include "Fire2D/Platform/PlatformPaths.h"
#include "PlatformPaths_Internal.h"

#include <filesystem>
#include <system_error>

namespace Fire2D::Platform {
namespace {

std::string g_Company = "Fire2D";
std::string g_Product = "";   // пусто → дефолт ниже

std::string g_Persistent, g_Data, g_Temp;
bool g_PersistentDone = false, g_DataDone = false, g_TempDone = false;

// Убрать сепараторы/проблемные символы из company/product (это компоненты
// пути, не произвольный текст). Пусто → fallback-имя.
std::string SanitizeComponent(const std::string& in, const char* fallback) {
    std::string out;
    out.reserve(in.size());
    for (char c : in) {
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' ||
            c == '"' || c == '<' || c == '>' || c == '|')
            out.push_back('_');
        else
            out.push_back(c);
    }
    // трим пробелов/точек по краям (Windows не любит trailing dot/space)
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
    while (!out.empty() && out.front() == ' ') out.erase(out.begin());
    return out.empty() ? std::string(fallback) : out;
}

} // namespace

void SetAppIdentity(std::string company, std::string product) {
    g_Company = std::move(company);
    g_Product = std::move(product);
    g_Persistent.clear();
    g_PersistentDone = false;   // пересчитать при следующем доступе
}

const std::string& PersistentDataPath() {
    if (!g_PersistentDone) {
        namespace fs = std::filesystem;
        const std::string company = SanitizeComponent(g_Company, "Fire2D");
        const std::string product = SanitizeComponent(g_Product, "Fire2DApp");
        fs::path p = fs::path(detail::SystemAppDataRoot()) / company / product;
        std::error_code ec;
        fs::create_directories(p, ec);   // best-effort; путь возвращаем в любом случае
        g_Persistent = p.string();
        g_PersistentDone = true;
    }
    return g_Persistent;
}

const std::string& DataPath() {
    if (!g_DataDone) {
        g_Data = detail::SystemExecutableDir();
        g_DataDone = true;
    }
    return g_Data;
}

const std::string& TemporaryCachePath() {
    if (!g_TempDone) {
        g_Temp = detail::SystemTempDir();
        g_TempDone = true;
    }
    return g_Temp;
}

} // namespace Fire2D::Platform
