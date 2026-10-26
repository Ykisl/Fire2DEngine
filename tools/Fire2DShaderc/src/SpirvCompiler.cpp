// glslang HLSL frontend → SPIR-V.
//
// glslang API верхнего уровня:
//   1. TShader - описание одного source (стадия + источник + опции).
//   2. TShader::parse() - лексика+парсинг+семантический анализ.
//   3. TProgram::link()  - собирает все стадии (нам пока - одна стадия за раз).
//   4. GlslangToSpv() - выдаёт SPIR-V для каждой собранной стадии.

#include "SpirvCompiler.h"

#include <glslang/Public/ShaderLang.h>
#include <glslang/Public/ResourceLimits.h>
#include <SPIRV/GlslangToSpv.h>

#include <sstream>

namespace Fire2D::Shaderc {

namespace {

EShLanguage ToGlslangStage(SpirvStage s) {
    switch (s) {
        case SpirvStage::Vertex:   return EShLangVertex;
        case SpirvStage::Fragment: return EShLangFragment;
    }
    return EShLangVertex;
}

// Преамбула для шейдера - #define'ы из active keyword'ов variant'а.
// glslang принимает их как один блок текста перед источником.
std::string BuildPreamble(const std::vector<std::string>& defines) {
    std::ostringstream o;
    for (const auto& d : defines) {
        if (d == "_") continue;       // Unity convention: "_" = "no keyword"
        o << "#define " << d << " 1\n";
    }
    return o.str();
}

} // namespace

void InitGlslang()     { glslang::InitializeProcess(); }
void FinalizeGlslang() { glslang::FinalizeProcess();   }

std::expected<SpirvBlob, SpirvError>
CompileHlslToSpirv(std::string_view hlslSource,
                   SpirvStage       stage,
                   std::string_view entryPoint,
                   const std::vector<std::string>& defines,
                   std::string_view debugName)
{
    const EShLanguage   gStage   = ToGlslangStage(stage);
    glslang::TShader    shader(gStage);

    // glslang требует строку с null-терминатором - переложим в std::string.
    const std::string src(hlslSource);
    const char* srcCStr = src.c_str();
    const int   srcLen  = (int)src.size();
    const std::string dbg(debugName);
    const char* dbgCStr = dbg.c_str();

    shader.setStringsWithLengthsAndNames(&srcCStr, &srcLen, &dbgCStr, 1);
    shader.setEntryPoint(std::string(entryPoint).c_str());
    shader.setSourceEntryPoint(std::string(entryPoint).c_str());

    // HLSL frontend. Vulkan 1.0 / SPIR-V 1.0 - самый совместимый таргет;
    // SPIRV-Cross умеет на него.
    shader.setEnvInput (glslang::EShSourceHlsl, gStage, glslang::EShClientVulkan, 100);
    shader.setEnvClient(glslang::EShClientVulkan,  glslang::EShTargetVulkan_1_0);
    shader.setEnvTarget(glslang::EShTargetSpv,     glslang::EShTargetSpv_1_0);

    const std::string preamble = BuildPreamble(defines);
    if (!preamble.empty()) shader.setPreamble(preamble.c_str());

    const EShMessages msgs = (EShMessages)(EShMsgSpvRules | EShMsgVulkanRules |
                                           EShMsgReadHlsl  | EShMsgHlslLegalization);

    if (!shader.parse(GetDefaultResources(), 100, false, msgs)) {
        return std::unexpected(SpirvError{
            "glslang parse failed:\n" + std::string(shader.getInfoLog()) +
            "\n" + std::string(shader.getInfoDebugLog())
        });
    }

    glslang::TProgram program;
    program.addShader(&shader);
    if (!program.link(msgs)) {
        return std::unexpected(SpirvError{
            "glslang link failed:\n" + std::string(program.getInfoLog())
        });
    }

    SpirvBlob blob;
    glslang::SpvOptions opts;
    opts.disableOptimizer = true;            // optimizer выключен (мы и не подключали)
    opts.generateDebugInfo = false;
    glslang::GlslangToSpv(*program.getIntermediate(gStage), blob.code, &opts);

    if (blob.code.empty()) {
        return std::unexpected(SpirvError{ "GlslangToSpv produced no code" });
    }
    return blob;
}

} // namespace Fire2D::Shaderc
