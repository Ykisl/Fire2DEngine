#include "ImportScene.h"

#include <cstdlib>

namespace Fire2D::Meshc {

bool MatchesPattern(const std::string& text, const std::string& pattern) {
    // Жадный разбор с откатом к последней '*' - линейно для обычных шаблонов.
    size_t t = 0, p = 0, star = std::string::npos, mark = 0;
    while (t < text.size()) {
        if (p < pattern.size() && (pattern[p] == '?' || pattern[p] == text[t])) { ++t; ++p; }
        else if (p < pattern.size() && pattern[p] == '*') { star = p++; mark = t; }
        else if (star != std::string::npos) { p = star + 1; t = ++mark; }
        else return false;
    }
    while (p < pattern.size() && pattern[p] == '*') ++p;
    return p == pattern.size();
}

bool ImportOptions::IncludesMesh(const std::string& nodeName) const {
    bool in = include.empty();
    for (const auto& pat : include) if (MatchesPattern(nodeName, pat)) { in = true; break; }
    if (!in) return false;
    for (const auto& pat : exclude) if (MatchesPattern(nodeName, pat)) return false;
    return true;
}

bool UvDiscard::Parse(const std::string& text, UvDiscard& out) {
    const size_t eq = text.find('=');
    if (eq == std::string::npos || eq == 0) return false;
    out.mesh = text.substr(0, eq);
    out.tiles.clear();
    size_t pos = eq + 1;
    while (pos < text.size()) {
        const size_t end = std::min(text.find(';', pos), text.size());
        const std::string tile = text.substr(pos, end - pos);
        const size_t comma = tile.find(',');
        if (comma == std::string::npos) return false;
        char* e1 = nullptr;
        char* e2 = nullptr;
        const long u = std::strtol(tile.c_str(), &e1, 10);
        const long v = std::strtol(tile.c_str() + comma + 1, &e2, 10);
        if (e1 != tile.c_str() + comma || *e2 != '\0') return false;
        out.tiles.emplace_back(int(u), int(v));
        pos = end + 1;
    }
    return !out.tiles.empty();
}

} // namespace Fire2D::Meshc
