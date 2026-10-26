// Препроцессор #include для HLSL внутри .shader/hlslprogram блока.
//
// Реализация - рекурсивная:
//   1. Идём построчно. Не-include-строки копируем в output as-is.
//   2. Встретили `#include "name"` - резолвим path относительно
//      директории включающего файла, читаем файл, рекурсивно его
//      препроцессим, копируем результат в output.
//   3. Уже включённые (canonical absolute path) файлы пропускаем - это
//      дефолтный pragma-once семантика.
//
// Расстановка `#line N "filename"` directives: glslang при ошибке использует
// эти подсказки, поэтому error message сразу указывает на исходный файл и
// номер строки, а не на сводный собранный HLSL.

#include "HlslPreprocessor.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_set>

namespace fs = std::filesystem;

namespace Fire2D::Shaderc {

namespace {

bool StartsWith(std::string_view s, std::string_view prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

std::string ReadFile(const fs::path& p, bool& ok) {
    std::ifstream f(p, std::ios::binary);
    if (!f) { ok = false; return {}; }
    std::ostringstream ss; ss << f.rdbuf();
    ok = true;
    return ss.str();
}

// Извлекает имя из строки `#include "name.hlsli"`. Возвращает пустую строку
// если строка не валидная #include-директива.
std::string ExtractIncludeName(std::string_view line) {
    size_t i = 0;
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
    if (!StartsWith(line.substr(i), "#include")) return {};
    i += sizeof("#include") - 1;
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
    if (i >= line.size() || line[i] != '"') return {};
    ++i;
    const size_t start = i;
    while (i < line.size() && line[i] != '"') ++i;
    if (i >= line.size()) return {};
    return std::string(line.substr(start, i - start));
}

// `#line N "path"` директива. HLSL/glslang её распарсивает и в error message
// заменяет implicit line/file на эти значения. Path экранировать не нужно
// (нет специальных символов в обычных file paths кроме '\' на Windows).
std::string LineDirective(uint32_t line, std::string_view path) {
    std::string p(path);
    // Backslash → forward slash, чтобы строка не порождала escapes в HLSL.
    for (auto& c : p) if (c == '\\') c = '/';
    return "#line " + std::to_string(line) + " \"" + p + "\"\n";
}

struct Ctx {
    std::unordered_set<std::string> included;
    std::vector<std::string>        includedList;
};

std::expected<std::string, PreprocessError>
ProcessImpl(std::string_view source, const fs::path& ownerFile, Ctx& ctx)
{
    const fs::path ownerDir = ownerFile.parent_path();
    std::ostringstream out;

    // Базовый #line для этого файла.
    out << LineDirective(1, ownerFile.string());

    uint32_t lineNo = 0;
    size_t pos = 0;
    while (pos <= source.size()) {
        const size_t eol = source.find('\n', pos);
        const std::string_view line = source.substr(pos,
            eol == std::string_view::npos ? source.size() - pos : eol - pos);
        ++lineNo;

        std::string inc = ExtractIncludeName(line);
        if (!inc.empty()) {
            fs::path target = ownerDir / inc;
            std::error_code ec;
            const fs::path canon = fs::weakly_canonical(target, ec);
            const std::string canonStr = canon.string();

            if (ctx.included.count(canonStr)) {
                // Уже включён - пустая строка, но сохраняем нумерацию.
                out << '\n';
            } else {
                bool ok = false;
                std::string fileSrc = ReadFile(canon.empty() ? target : canon, ok);
                if (!ok) {
                    return std::unexpected(PreprocessError{
                        "cannot open #include \"" + inc + "\" (looked for: " +
                        target.string() + ")"
                    });
                }
                ctx.included.insert(canonStr);
                ctx.includedList.push_back(canonStr);

                auto processed = ProcessImpl(fileSrc, canon.empty() ? target : canon, ctx);
                if (!processed) return std::unexpected(processed.error());

                out << *processed;
                if (!processed->empty() && processed->back() != '\n') out << '\n';

                // Возвращаем счётчик строк на исходный owner, на ту же
                // позицию (+1 - следующая строка после #include).
                out << LineDirective(lineNo + 1, ownerFile.string());
            }
        } else {
            out.write(line.data(), (std::streamsize)line.size());
            out << '\n';
        }

        if (eol == std::string_view::npos) break;
        pos = eol + 1;
    }
    return out.str();
}

} // namespace

std::expected<PreprocessResult, PreprocessError>
PreprocessHlslIncludes(std::string_view source,
                        std::string_view ownerPath)
{
    Ctx ctx;
    fs::path owner = std::string(ownerPath);
    std::error_code ec;
    const fs::path canon = fs::weakly_canonical(owner, ec);
    if (!canon.empty()) {
        ctx.included.insert(canon.string());
    }
    auto expanded = ProcessImpl(source, canon.empty() ? owner : canon, ctx);
    if (!expanded) return std::unexpected(expanded.error());
    PreprocessResult r;
    r.source        = *std::move(expanded);
    r.includedFiles = std::move(ctx.includedList);
    return r;
}

} // namespace Fire2D::Shaderc
