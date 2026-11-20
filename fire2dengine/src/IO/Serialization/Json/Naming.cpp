// Имена полей -> ключи JSON: слова режутся по '_', '-', пробелу и смене регистра
// (playerName -> player|Name, HTTPServer -> HTTP|Server, level2Boss -> level2|Boss).

#include "Fire2D/IO/Serialization/Json/Naming.h"

#include <vector>

namespace Fire2D::IO::Serialization::Json {

namespace {

bool IsUpper(char c) { return c >= 'A' && c <= 'Z'; }
bool IsLower(char c) { return c >= 'a' && c <= 'z'; }
bool IsDigit(char c) { return c >= '0' && c <= '9'; }
char ToLower(char c) { return IsUpper(c) ? char(c - 'A' + 'a') : c; }
char ToUpper(char c) { return IsLower(c) ? char(c - 'a' + 'A') : c; }

std::vector<std::string> SplitWords(std::string_view s) {
    std::vector<std::string> words;
    std::string cur;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (c == '_' || c == '-' || c == ' ') {
            if (!cur.empty()) words.push_back(std::move(cur)), cur.clear();
            continue;
        }
        if (!cur.empty() && IsUpper(c)) {
            const char prev = s[i - 1];
            const bool lowerToUpper = IsLower(prev) || IsDigit(prev);                         // aB, 2B
            const bool acronymEnd   = IsUpper(prev) && i + 1 < s.size() && IsLower(s[i + 1]); // HTTPServer
            if (lowerToUpper || acronymEnd) words.push_back(std::move(cur)), cur.clear();
        }
        cur += c;
    }
    if (!cur.empty()) words.push_back(std::move(cur));
    return words;
}

} // namespace

std::string ApplyNaming(std::string_view name, Naming naming) {
    if (naming == Naming::AsIs) return std::string(name);
    const std::vector<std::string> words = SplitWords(name);
    std::string out;
    for (std::size_t w = 0; w < words.size(); ++w) {
        const std::string& word = words[w];
        if (naming == Naming::SnakeCase && w > 0) out += '_';
        for (std::size_t i = 0; i < word.size(); ++i) {
            const bool capital = i == 0 && (naming == Naming::PascalCase || (naming == Naming::CamelCase && w > 0));
            out += capital ? ToUpper(word[i]) : ToLower(word[i]);
        }
    }
    return out;
}

} // namespace Fire2D::IO::Serialization::Json
