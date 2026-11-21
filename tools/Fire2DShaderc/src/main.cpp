// Fire2DShaderc CLI.
//
// Режимы:
//   --dump-ast   - распарсить .shader и выдать AST как JSON
//   --target=X   - скомпилировать в указанный target (gles3 пока)
//                  выводит [VS] / [FS] секции с GLSL ES 3.00 кодом
//   (без флага)  - упаковать в .fgs (Phase 1.3, ещё не реализовано)
//
// Примеры:
//   Fire2DShaderc --dump-ast       input.shader [-o out.json]
//   Fire2DShaderc --target=gles3   input.shader [-o out.glsl]

#include "AstJsonDump.h"
#include "BinaryPackager.h"
#include "CppEmitter.h"
#include "HlslInjector.h"
#include "RayTracingCompiler.h"
#include "ShaderParser.h"
#include "SpirvCompiler.h"
#include "SpirvTranspiler.h"

#include "Fire2D/IO/Shader/RayTracingShaderSerialization.h"

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>

namespace {

void PrintUsage() {
    std::cerr <<
        "Fire2DShaderc - .shader compiler\n"
        "Usage:\n"
        "  Fire2DShaderc --dump-ast               <input.shader> [-o <out.json>]\n"
        "  Fire2DShaderc --target=gles3|msl|hlsl|spirv  <input.shader> [-o <out>]\n"
        "  Fire2DShaderc --emit-bin      <input.shader>  -o <out.fgs>\n"
        "  Fire2DShaderc --emit-cpp      <input.shader>  -o <out.cpp>\n"
        "  Fire2DShaderc --emit-bin      <input.raytrace> -o <out.frt>   (ray tracing, DXIL library)\n"
        "  Fire2DShaderc --emit-cpp      <input.raytrace> -o <out.cpp>\n";
}

std::string ReadFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    std::ostringstream ss; ss << f.rdbuf();
    return ss.str();
}

bool WriteFile(const std::string& path, std::string_view content) {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f.write(content.data(), (std::streamsize)content.size());
    return (bool)f;
}

// Скомпилировать один pass для запрошенного target'а (gles3 | msl | hlsl).
// Spirv target дампит количество слов, не raw bytes (двоичный поток в stdout
// неудобен) - для inspection используй --emit-bin + hexdump.
std::string EmitPassForTarget(const Fire2D::Shaderc::ShaderAsset& asset,
                              const Fire2D::Shaderc::ShaderPass&  pass,
                              const std::string& target)
{
    using namespace Fire2D::Shaderc;
    std::ostringstream out;

    const std::string hlsl = BuildHlslPrefix(asset, pass.program.source) + pass.program.source;

    auto emitStage = [&](SpirvStage stage, const char* tag, const std::string& entry) {
        auto spv = CompileHlslToSpirv(hlsl, stage, entry, /*defines*/{}, asset.sourcePath);
        if (!spv) {
            out << "// [" << tag << "] glslang error:\n// " << spv.error().message << "\n";
            return;
        }

        std::expected<std::string, SpirvError> code;
        if      (target == "gles3") code = TranspileSpirvToGlslES300(*spv);
        else if (target == "msl")   code = TranspileSpirvToMsl(*spv);
        else if (target == "hlsl")  code = TranspileSpirvToHlsl(*spv);
        else if (target == "spirv") {
            out << "// [" << tag << "] SPIR-V: " << spv->code.size() << " words ("
                << (spv->code.size() * 4) << " bytes)\n";
            return;
        } else {
            out << "// [" << tag << "] unknown target: " << target << "\n";
            return;
        }

        if (!code) {
            out << "// [" << tag << "] transpile error:\n// " << code.error().message << "\n";
            return;
        }
        out << "// =================== [" << tag << "] ===================\n";
        out << *code << "\n";
    };

    emitStage(SpirvStage::Vertex,   "VERTEX",   pass.program.vertexEntry);
    emitStage(SpirvStage::Fragment, "FRAGMENT", pass.program.fragmentEntry);
    return out.str();
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) { PrintUsage(); return 2; }

    bool        dumpAst = false;
    bool        emitBin = false;
    bool        emitCpp = false;
    std::string target;
    std::string input;
    std::string output;

    for (int i = 1; i < argc; ++i) {
        std::string_view a = argv[i];
        if (a == "--dump-ast") {
            dumpAst = true;
        } else if (a == "--emit-bin") {
            emitBin = true;
        } else if (a == "--emit-cpp") {
            emitCpp = true;
        } else if (a.starts_with("--target=")) {
            target = std::string(a.substr(9));
        } else if (a == "-o" || a == "--output") {
            if (i + 1 >= argc) { PrintUsage(); return 2; }
            output = argv[++i];
        } else if (a == "-h" || a == "--help") {
            PrintUsage(); return 0;
        } else if (!a.empty() && a.front() == '-') {
            std::cerr << "Unknown option: " << a << "\n";
            PrintUsage();
            return 2;
        } else {
            if (!input.empty()) {
                std::cerr << "Multiple input files not supported.\n";
                return 2;
            }
            input = std::string(a);
        }
    }

    if (input.empty()) { PrintUsage(); return 2; }

    const std::string src = ReadFile(input);
    if (src.empty()) {
        std::cerr << "Cannot read: " << input << "\n";
        return 1;
    }

    // .raytrace - шейдер трассировки лучей: свой путь (HLSL + прагмы -> .frt).
    if (input.ends_with(".raytrace")) {
        if (!(emitBin || emitCpp) || output.empty()) {
            std::cerr << ".raytrace needs --emit-bin or --emit-cpp with -o <output>\n";
            return 2;
        }
        std::string warning;
        auto asset = Fire2D::Shaderc::CompileRayTracingShader(src, input, warning);
        if (!warning.empty()) std::cerr << warning << "\n";
        if (!asset) {
            std::cerr << asset.error().message << "\n";
            return 1;
        }
        const std::vector<uint8_t> bin = Fire2D::IO::WriteRayTracingShaderData(*asset);
        const std::string text = emitBin
            ? std::string(reinterpret_cast<const char*>(bin.data()), bin.size())
            : Fire2D::Shaderc::EmitCppByteArray(asset->name, bin, "kRayTracingShader_");
        if (!WriteFile(output, text)) {
            std::cerr << "Cannot write: " << output << "\n";
            return 1;
        }
        std::cerr << "Wrote " << bin.size() << " bytes -> " << output << " (raygen " << asset->rayGeneration.size()
                  << ", miss " << asset->miss.size() << ", hit groups " << asset->hitGroups.size()
                  << ", payload " << asset->maxPayloadSize << " B, recursion " << asset->maxRecursionDepth
                  << ", " << asset->bindings.size() << " bindings)\n";
        return 0;
    }

    auto parsed = Fire2D::Shaderc::ParseShader(src, input);
    if (!parsed) {
        const auto& e = parsed.error();
        std::cerr << input << ":" << e.line << ":" << e.column
                  << ": error: " << e.message << "\n";
        return 1;
    }

    if (dumpAst) {
        std::string json = Fire2D::Shaderc::DumpAstJson(*parsed);
        if (output.empty()) std::cout << json;
        else if (!WriteFile(output, json)) {
            std::cerr << "Cannot write: " << output << "\n";
            return 1;
        }
        return 0;
    }

    if (target == "gles3" || target == "msl" || target == "hlsl" || target == "spirv") {
        Fire2D::Shaderc::InitGlslang();

        std::ostringstream agg;
        for (size_t i = 0; i < parsed->subShaders.size(); ++i) {
            agg << "// ========== SubShader " << i << " ==========\n";
            for (size_t j = 0; j < parsed->subShaders[i].passes.size(); ++j) {
                agg << "// --- Pass " << j << " ---\n";
                agg << EmitPassForTarget(*parsed, parsed->subShaders[i].passes[j], target);
            }
        }

        Fire2D::Shaderc::FinalizeGlslang();

        const std::string text = agg.str();
        if (output.empty()) std::cout << text;
        else if (!WriteFile(output, text)) {
            std::cerr << "Cannot write: " << output << "\n";
            return 1;
        }
        return 0;
    }

    if (emitBin || emitCpp) {
        if (output.empty()) {
            std::cerr << (emitCpp ? "--emit-cpp" : "--emit-bin")
                      << " requires -o <output>\n";
            return 2;
        }
        Fire2D::Shaderc::InitGlslang();
        auto bin = Fire2D::Shaderc::PackShaderBinary(*parsed);
        Fire2D::Shaderc::FinalizeGlslang();
        if (!bin) {
            std::cerr << "Pack failed: " << bin.error().message << "\n";
            return 1;
        }
        if (emitBin) {
            std::string_view bytes((const char*)bin->data(), bin->size());
            if (!WriteFile(output, bytes)) {
                std::cerr << "Cannot write: " << output << "\n";
                return 1;
            }
            std::cerr << "Wrote " << bin->size() << " bytes → " << output << "\n";
        } else {
            std::string cpp = Fire2D::Shaderc::EmitCppByteArray(parsed->name, *bin);
            if (!WriteFile(output, cpp)) {
                std::cerr << "Cannot write: " << output << "\n";
                return 1;
            }
            std::cerr << "Wrote " << cpp.size() << " chars (" << bin->size()
                      << " shader bytes) → " << output << "\n";
        }
        return 0;
    }

    std::cerr << "No mode selected. Use --dump-ast, --target=gles3, --emit-bin, or --emit-cpp.\n";
    return 2;
}
