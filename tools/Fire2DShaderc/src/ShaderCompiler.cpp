#include <Fire2D/Tools/ShaderCompiler.h>
#include "ShaderParser.h"
#include "BinaryPackager.h"
#include <fstream>
#include <iterator>

namespace Fire2D::Shaderc {
namespace {
struct GlslangSession {
    GlslangSession() { InitGlslang(); }
    ~GlslangSession() { FinalizeGlslang(); }
};
}

bool CompileShader(const std::filesystem::path& source, std::vector<uint8_t>& bytes, std::string& error) {
    error.clear();
    std::ifstream input(source,std::ios::binary);
    if (!input) { error="Cannot open "+source.filename().string(); return false; }
    std::string text(std::istreambuf_iterator<char>(input),{});
    auto parsed = ParseShader(text,source.string());
    if (!parsed) {
        const auto& e = parsed.error();
        error = source.filename().string()+":"+std::to_string(e.line)+":"+std::to_string(e.column)+": "+e.message;
        return false;
    }
    static GlslangSession session;
    auto packed = PackShaderBinary(*parsed);
    if (!packed) { error=packed.error().message; return false; }
    bytes = std::move(*packed);
    return true;
}
}
