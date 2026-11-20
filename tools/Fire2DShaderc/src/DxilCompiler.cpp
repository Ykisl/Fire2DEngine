// HLSL -> DXIL через DXC (COM API, dxcompiler.dll - см. DxcLoader).

#include "DxilCompiler.h"
#include "DxcLoader.h"

#if defined(_WIN32)

#include "DxcCom.h"

namespace Fire2D::Shaderc {

namespace {

std::wstring Widen(std::string_view s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring out(std::size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
    return out;
}

std::vector<uint8_t> BlobBytes(IDxcBlob* blob) {
    if (!blob || blob->GetBufferSize() == 0) return {};
    const auto* bytes = static_cast<const uint8_t*>(blob->GetBufferPointer());
    return std::vector<uint8_t>(bytes, bytes + blob->GetBufferSize());
}

// Общий вызов DXC: объект + (по запросу) отражение. Аргументы - без -D для defines.
std::expected<DxilLibraryBlobs, DxilError>
Compile(std::string_view hlslSource, std::vector<std::wstring> args, const std::vector<std::string>& defines,
        std::string_view debugName, bool wantReflection) {
    IDxcCompiler3* compiler = Dxc().compiler;
    if (!compiler) return std::unexpected(DxilError{ "DXC (dxcompiler.dll) is not available" });

    for (const auto& d : defines) { args.push_back(L"-D"); args.push_back(Widen(d)); }
    std::vector<const wchar_t*> argv;
    for (const auto& a : args) argv.push_back(a.c_str());

    DxcBuffer source{ hlslSource.data(), hlslSource.size(), DXC_CP_UTF8 };
    DxcPtr<IDxcResult> result;
    if (FAILED(compiler->Compile(&source, argv.data(), UINT32(argv.size()), nullptr, kIID_IDxcResult,
                                 reinterpret_cast<void**>(&result))) || !result)
        return std::unexpected(DxilError{ std::string(debugName) + ": DXC call failed" });

    HRESULT status = E_FAIL;
    result->GetStatus(&status);
    DxcPtr<IDxcBlobUtf8> errors;
    result->GetOutput(DXC_OUT_ERRORS, kIID_IDxcBlobUtf8, reinterpret_cast<void**>(&errors), nullptr);
    if (FAILED(status)) {
        std::string text = errors && errors->GetStringLength()
                         ? std::string(errors->GetStringPointer(), errors->GetStringLength())
                         : std::string("unknown error");
        return std::unexpected(DxilError{ text });
    }
    DxilLibraryBlobs out;
    DxcPtr<IDxcBlob> object;
    result->GetOutput(DXC_OUT_OBJECT, kIID_IDxcBlob, reinterpret_cast<void**>(&object), nullptr);
    out.object = BlobBytes(object.p);
    if (out.object.empty())
        return std::unexpected(DxilError{ std::string(debugName) + ": DXC produced no object" });
    if (wantReflection) {
        DxcPtr<IDxcBlob> reflection;
        result->GetOutput(DXC_OUT_REFLECTION, kIID_IDxcBlob, reinterpret_cast<void**>(&reflection), nullptr);
        out.reflection = BlobBytes(reflection.p);
    }
    return out;
}

} // namespace

bool DxilCompilerAvailable() { return Dxc().compiler != nullptr; }

std::expected<std::vector<uint8_t>, DxilError>
CompileHlslToDxil(std::string_view hlslSource, SpirvStage stage, std::string_view entryPoint,
                  const std::vector<std::string>& defines, std::string_view debugName) {
    auto r = Compile(hlslSource, {
        L"-E", Widen(entryPoint),
        L"-T", stage == SpirvStage::Vertex ? L"vs_6_0" : L"ps_6_0",
        L"-HV", L"2021",
        L"-Wno-unknown-pragmas",   // #pragma vertex/fragment/multi_compile остаются в тексте
        L"-Qstrip_debug",
        L"-Qstrip_reflect",
        L"-D", L"FIRE2D_UV_STARTS_AT_TOP=1",   // строка 0 render target'а - верх кадра
    }, defines, debugName, false);
    if (!r) return std::unexpected(r.error());
    return std::move(r->object);
}

std::expected<DxilLibraryBlobs, DxilError>
CompileHlslToDxilLibrary(std::string_view hlslSource, std::string_view target,
                         const std::vector<std::string>& defines, std::string_view debugName) {
    return Compile(hlslSource, {
        L"-T", Widen(target),
        L"-HV", L"2021",
        L"-Wno-unknown-pragmas",            // #pragma hitgroup / max_recursion_depth ...
        L"-auto-binding-space", L"0",       // ресурсы без register(...) - в space0 по порядку
        L"-Qstrip_debug",
        L"-Qstrip_reflect",                 // отражение - отдельным блобом (DXC_OUT_REFLECTION)
        L"-D", L"FIRE2D_UV_STARTS_AT_TOP=1",
        L"-D", L"FIRE2D_RAYTRACING=1",
    }, defines, debugName, true);
}

} // namespace Fire2D::Shaderc

#else   // не Windows: DXC-цели нет

namespace Fire2D::Shaderc {

bool DxilCompilerAvailable() { return false; }

std::expected<std::vector<uint8_t>, DxilError>
CompileHlslToDxil(std::string_view, SpirvStage, std::string_view, const std::vector<std::string>&,
                  std::string_view) {
    return std::unexpected(DxilError{ "DXIL target is only available on Windows hosts" });
}

std::expected<DxilLibraryBlobs, DxilError>
CompileHlslToDxilLibrary(std::string_view, std::string_view, const std::vector<std::string>&, std::string_view) {
    return std::unexpected(DxilError{ "DXIL target is only available on Windows hosts" });
}

} // namespace Fire2D::Shaderc

#endif
