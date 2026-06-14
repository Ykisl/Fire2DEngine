// Fire2DSettingsc — offline кукер ProjectSettings.
//
// Читает один или несколько .projectsettings (текстовые KV-декларации),
// МЁРЖИТ их по порядку (позднее перекрывает раннее), печёт F2PS-блоб и эмитит
// C++ байт-массив (как kShader_*/kIcon_Default), который embed'ится в бинарь и
// регистрируется через Fire2D::ProjectSettings::SetBakedBlob (--register).
//
// Per-platform поля - ОТДЕЛЬНЫМИ файлами, а не блоками в одном файле. CMake
// (fire2d_add_project_settings) передаёт базовый ProjectConfig первым, затем
// <Platform>PlatformConfig для целевой ОС - кукер их мёржит.
//
// Формат файла (.projectsettings):
//   projectsettings {            // обёртка опциональна (можно голый KV)
//       company "DefaultCompany"
//       product "ProjectName"
//       version "1.0.0"
//   }
//
// CLI:
//   Fire2DSettingsc --input <base.projectsettings> [--input <override> ...]
//                   --emit-cpp <out.cpp> [--symbol <id>] [--register] [--verbose]

#include "Fire2D/IO/ProjectSettings/ProjectSettingsBin.h"

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace {

struct CliArgs {
    std::vector<std::string> inputs;   // мёржатся по порядку (позднее перекрывает)
    std::string outCpp;
    std::string symbol = "Default";
    bool        reg = false;
    bool        verbose = false;
};

void PrintUsage() {
    std::cerr <<
        "Fire2DSettingsc --input <base.projectsettings> [--input <override> ...]\n"
        "    --emit-cpp <out.cpp> [--symbol <id>] [--register] [--verbose]\n";
}

bool ParseCli(int argc, char** argv, CliArgs& a) {
    for (int i = 1; i < argc; ++i) {
        std::string_view k = argv[i];
        auto next = [&](const char* what) -> const char* {
            if (i + 1 >= argc) { std::cerr << "missing value for " << what << "\n"; return nullptr; }
            return argv[++i];
        };
        if      (k == "--input")     { auto v = next("input");    if (!v) return false; a.inputs.emplace_back(v); }
        else if (k == "--emit-cpp")  { auto v = next("emit-cpp"); if (!v) return false; a.outCpp = v; }
        else if (k == "--symbol")    { auto v = next("symbol");   if (!v) return false; a.symbol = v; }
        else if (k == "--register")  { a.reg = true; }
        else if (k == "--verbose")   { a.verbose = true; }
        else if (k == "-h" || k == "--help") { PrintUsage(); return false; }
        else { std::cerr << "unknown arg: " << k << "\n"; return false; }
    }
    if (a.inputs.empty() || a.outCpp.empty()) { PrintUsage(); return false; }
    return true;
}

// ---- Минимальный токенайзер: ident / "string" / { / } ----
struct Token { enum Kind { Ident, Str, LBrace, RBrace, End } kind; std::string text; };

std::vector<Token> Tokenize(const std::string& src) {
    std::vector<Token> out;
    std::size_t i = 0, n = src.size();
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
            if (i < n) ++i;   // closing quote
            out.push_back({ Token::Str, std::move(s) });
            continue;
        }
        if (isIdent(c)) {
            std::string s;
            while (i < n && isIdent(src[i])) s.push_back(src[i++]);
            out.push_back({ Token::Ident, std::move(s) });
            continue;
        }
        ++i;   // skip unknown char
    }
    out.push_back({ Token::End, "" });
    return out;
}

// Распарсить ОДИН файл в плоский KV. Поддерживает обёртку
// `projectsettings { ... }` либо голый список `key "value"`. Вложенных блоков
// нет (platform-оверрайды - отдельными файлами).
bool ParseFileKv(const std::string& src, std::vector<std::pair<std::string, std::string>>& kv) {
    auto t = Tokenize(src);
    std::size_t i = 0;
    bool wrapped = false;
    if (t[i].kind == Token::Ident && t[i].text == "projectsettings") {
        ++i;
        if (t[i].kind != Token::LBrace) { std::cerr << "expected { after projectsettings\n"; return false; }
        ++i; wrapped = true;
    }
    while (t[i].kind != Token::End && !(wrapped && t[i].kind == Token::RBrace)) {
        if (t[i].kind != Token::Ident) { std::cerr << "expected key ident\n"; return false; }
        std::string key = t[i].text; ++i;
        if (t[i].kind == Token::LBrace) {
            std::cerr << "nested blocks не поддерживаются - platform-оверрайды вынеси в "
                         "отдельный <Platform>PlatformConfig файл\n";
            return false;
        }
        if (t[i].kind != Token::Str && t[i].kind != Token::Ident) {
            std::cerr << "expected value after '" << key << "'\n"; return false;
        }
        kv.emplace_back(std::move(key), t[i].text); ++i;
    }
    return true;
}

std::vector<std::uint8_t> BuildF2PS(const std::vector<std::pair<std::string, std::string>>& kv) {
    std::vector<std::uint8_t> b;
    auto u16 = [&](std::uint16_t v) { b.push_back((std::uint8_t)(v & 0xFF)); b.push_back((std::uint8_t)(v >> 8)); };
    b.insert(b.end(), Fire2D::IO::kProjectSettingsMagic, Fire2D::IO::kProjectSettingsMagic + 4);
    u16(Fire2D::IO::kProjectSettingsVersion);
    u16((std::uint16_t)kv.size());
    for (auto& [k, v] : kv) {
        u16((std::uint16_t)k.size()); b.insert(b.end(), k.begin(), k.end());
        u16((std::uint16_t)v.size()); b.insert(b.end(), v.begin(), v.end());
    }
    return b;
}

std::string EmitCpp(const std::vector<std::uint8_t>& blob, const std::string& sym, bool reg) {
    std::string o;
    o += "// Generated by Fire2DSettingsc. Do not edit.\n";
    o += "#include <cstdint>\n#include <cstddef>\n\n";
    o += "namespace Fire2D::ProjectSettings {\n\n";
    o += "extern const std::uint8_t kProjectSettings_" + sym + "[] = {\n";
    char buf[8];
    for (std::size_t i = 0; i < blob.size(); ++i) {
        if (i % 16 == 0) o += "    ";
        std::snprintf(buf, sizeof(buf), "0x%02X,", blob[i]);
        o += buf;
        o += (i % 16 == 15) ? "\n" : " ";
    }
    if (blob.size() % 16 != 0) o += "\n";
    o += "};\n";
    o += "extern const std::size_t kProjectSettings_" + sym +
         "_Size = sizeof(kProjectSettings_" + sym + ");\n";
    if (reg) {
        o += "\n// Авто-регистрация блоба как override ДО main (static-init).\n";
        o += "void SetBakedBlob(const std::uint8_t*, std::size_t);\n";
        o += "namespace {\n";
        o += "    const int kPSAutoReg_" + sym + " =\n";
        o += "        (Fire2D::ProjectSettings::SetBakedBlob(kProjectSettings_" + sym +
             ", kProjectSettings_" + sym + "_Size), 0);\n";
        o += "}\n";
    }
    o += "\n} // namespace Fire2D::ProjectSettings\n";
    return o;
}

} // namespace

int main(int argc, char** argv) {
    CliArgs a;
    if (!ParseCli(argc, argv, a)) return 1;

    // Мёрж входных файлов по порядку: позднее значение ключа перекрывает раннее,
    // порядок ключей - первого появления.
    std::vector<std::pair<std::string, std::string>> merged;
    std::map<std::string, std::size_t> idx;
    auto put = [&](const std::string& k, const std::string& v) {
        auto it = idx.find(k);
        if (it == idx.end()) { idx[k] = merged.size(); merged.emplace_back(k, v); }
        else                 { merged[it->second].second = v; }
    };

    for (const auto& path : a.inputs) {
        std::ifstream in(path, std::ios::binary);
        if (!in) { std::cerr << "Fire2DSettingsc: cannot open " << path << "\n"; return 1; }
        std::string src((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        std::vector<std::pair<std::string, std::string>> kv;
        if (!ParseFileKv(src, kv)) { std::cerr << "Fire2DSettingsc: parse failed: " << path << "\n"; return 1; }
        for (auto& [k, v] : kv) put(k, v);
    }

    auto blob = BuildF2PS(merged);

    if (a.verbose) {
        std::cout << "Fire2DSettingsc: " << a.inputs.size() << " input(s), "
                  << merged.size() << " fields, " << blob.size() << " bytes\n";
        for (auto& [k, v] : merged) std::cout << "    " << k << " = \"" << v << "\"\n";
    }

    fs::path out = a.outCpp;
    if (out.has_parent_path()) { std::error_code ec; fs::create_directories(out.parent_path(), ec); }
    std::ofstream of(out, std::ios::binary | std::ios::trunc);
    if (!of) { std::cerr << "Fire2DSettingsc: cannot write " << a.outCpp << "\n"; return 1; }
    of << EmitCpp(blob, a.symbol, a.reg);
    std::cout << "Fire2DSettingsc: " << out.filename().string()
              << " (symbol kProjectSettings_" << a.symbol << ", " << merged.size() << " fields)\n";
    return 0;
}
