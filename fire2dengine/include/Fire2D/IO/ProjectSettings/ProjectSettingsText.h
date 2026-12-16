#pragma once
#include <cctype>
#include <string>
#include <utility>
#include <vector>

namespace Fire2D::IO::SettingsText {
// ---- Минимальный токенайзер: ident / "string" / { / } ----
struct Token { enum Kind { Ident, Str, LBrace, RBrace, End } kind; std::string text; };

inline std::vector<Token> Tokenize(const std::string& src) {
    std::vector<Token> out;
    std::size_t i = src.starts_with("\xEF\xBB\xBF") ? 3 : 0, n = src.size();
    auto isIdent = [](char c) { return std::isalnum((unsigned char)c) || c == '_' || c == '-' || c == '.'; };
    while (i < n) {
        char c = src[i];
        if (std::isspace((unsigned char)c)) { ++i; continue; }
        if (c == '/' && i + 1 < n && src[i + 1] == '/') {           // // line comment
            while (i < n && src[i] != '\n') ++i;
            continue;
        }
        if (c == '{') { out.push_back({ Token::LBrace, "{" }); ++i; continue; }
        if (c == '}') { out.push_back({ Token::RBrace, "}" }); ++i; continue; }
        if (c == '"') {                                             // quoted string
            std::string s; ++i;
            while (i < n && src[i] != '"') {
                if (src[i] == '\\' && i + 1 < n) { ++i; s.push_back(src[i]); }
                else s.push_back(src[i]);
                ++i;
            }
            if (i == n) return {};
            ++i;
            out.push_back({ Token::Str, std::move(s) });
            continue;
        }
        if (isIdent(c)) {
            std::string s;
            while (i < n && isIdent(src[i])) s.push_back(src[i++]);
            out.push_back({ Token::Ident, std::move(s) });
            continue;
        }
        return {};
    }
    out.push_back({ Token::End, "" });
    return out;
}


// Config files contain a flat list of key/value pairs, optionally wrapped
// in projectsettings { ... }. Reject partial files before editing them.
inline bool Parse(const std::string& src,std::vector<std::pair<std::string,std::string>>& fields) {
    auto t=Tokenize(src);
    if (t.empty()) return false;
    size_t i=0;
    const bool wrapped=t[i].kind==Token::Ident && t[i].text=="projectsettings";
    if (wrapped && t[++i].kind!=Token::LBrace) return false;
    if (wrapped) ++i;
    while (t[i].kind==Token::Ident) {
        auto key=std::move(t[i++].text);
        if (t[i].kind!=Token::Str && t[i].kind!=Token::Ident) return false;
        fields.emplace_back(std::move(key),std::move(t[i++].text));
    }
    if (wrapped && t[i++].kind!=Token::RBrace) return false;
    return t[i].kind==Token::End;
}
} // namespace Fire2D::IO::SettingsText
