// DXC через COM API: dxcompiler.dll грузится из каталога Fire2DShaderc.exe
// (не из PATH - чужая версия дала бы другие байты). dxcapi.h рассчитан на MSVC
// (__declspec(uuid) / __uuidof), поэтому интерфейсы объявляются без uuid, а IID
// заданы здесь - так же собирается MinGW GCC.

#include "DxilCompiler.h"

#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#  define NOMINMAX
#endif
#include <windows.h>
#include <unknwn.h>

#define CROSS_PLATFORM_UUIDOF(interface, spec) struct interface;
#include "dxcapi.h"

#include <cstring>
#include <mutex>

namespace Fire2D::Shaderc {

namespace {

// IID из dxcapi.h.
constexpr GUID kIID_IDxcCompiler3 = { 0x228b4687, 0x5a6a, 0x4730, { 0x90, 0x0c, 0x97, 0x02, 0xb2, 0x20, 0x3f, 0x54 } };
constexpr GUID kIID_IDxcResult    = { 0x58346cda, 0xdde7, 0x4497, { 0x94, 0x61, 0x6f, 0x87, 0xaf, 0x5e, 0x06, 0x59 } };
constexpr GUID kIID_IDxcBlob      = { 0x8ba5fb08, 0x5195, 0x40e2, { 0xac, 0x58, 0x0d, 0x98, 0x9c, 0x3a, 0x01, 0x02 } };
constexpr GUID kIID_IDxcBlobUtf8  = { 0x3da636c9, 0xba71, 0x4024, { 0xa3, 0x01, 0x30, 0xcb, 0xf1, 0x25, 0x30, 0x5b } };

template <class T>
struct ComPtr {
    T* p = nullptr;
    ~ComPtr() { if (p) p->Release(); }
    T** operator&() { return &p; }
    T*  operator->() const { return p; }
    explicit operator bool() const { return p != nullptr; }
};

struct Dxc {
    IDxcCompiler3* compiler = nullptr;
};

Dxc& Instance() {
    static Dxc dxc;
    static std::once_flag once;
    std::call_once(once, [] {
        wchar_t path[MAX_PATH];
        const DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
        if (n == 0 || n >= MAX_PATH) return;
        std::wstring dll(path, n);
        dll = dll.substr(0, dll.find_last_of(L"\\/") + 1) + L"dxcompiler.dll";
        HMODULE module = LoadLibraryExW(dll.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!module) return;
        auto create = reinterpret_cast<DxcCreateInstanceProc>(
            reinterpret_cast<void*>(GetProcAddress(module, "DxcCreateInstance")));
        if (!create) return;
        if (FAILED(create(CLSID_DxcCompiler, kIID_IDxcCompiler3, reinterpret_cast<void**>(&dxc.compiler))))
            dxc.compiler = nullptr;
    });
    return dxc;
}

std::wstring Widen(std::string_view s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring out(std::size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
    return out;
}

} // namespace

bool DxilCompilerAvailable() { return Instance().compiler != nullptr; }

std::expected<std::vector<uint8_t>, DxilError>
CompileHlslToDxil(std::string_view hlslSource, SpirvStage stage, std::string_view entryPoint,
                  const std::vector<std::string>& defines, std::string_view debugName) {
    IDxcCompiler3* compiler = Instance().compiler;
    if (!compiler) return std::unexpected(DxilError{ "DXC (dxcompiler.dll) is not available" });

    std::vector<std::wstring> owned = {
        L"-E", Widen(entryPoint),
        L"-T", stage == SpirvStage::Vertex ? L"vs_6_0" : L"ps_6_0",
        L"-HV", L"2021",
        L"-Wno-unknown-pragmas",   // #pragma vertex/fragment/multi_compile остаются в тексте
        L"-Qstrip_debug",
        L"-Qstrip_reflect",
        L"-D", L"FIRE2D_UV_STARTS_AT_TOP=1",   // строка 0 render target'а - верх кадра
    };
    for (const auto& d : defines) { owned.push_back(L"-D"); owned.push_back(Widen(d)); }
    std::vector<const wchar_t*> args;
    for (const auto& a : owned) args.push_back(a.c_str());

    DxcBuffer source{ hlslSource.data(), hlslSource.size(), DXC_CP_UTF8 };
    ComPtr<IDxcResult> result;
    if (FAILED(compiler->Compile(&source, args.data(), UINT32(args.size()), nullptr, kIID_IDxcResult,
                                 reinterpret_cast<void**>(&result))) || !result)
        return std::unexpected(DxilError{ std::string(debugName) + ": DXC call failed" });

    HRESULT status = E_FAIL;
    result->GetStatus(&status);
    ComPtr<IDxcBlobUtf8> errors;
    result->GetOutput(DXC_OUT_ERRORS, kIID_IDxcBlobUtf8, reinterpret_cast<void**>(&errors), nullptr);
    if (FAILED(status)) {
        std::string text = errors && errors->GetStringLength()
                         ? std::string(errors->GetStringPointer(), errors->GetStringLength())
                         : std::string("unknown error");
        return std::unexpected(DxilError{ text });
    }
    ComPtr<IDxcBlob> object;
    result->GetOutput(DXC_OUT_OBJECT, kIID_IDxcBlob, reinterpret_cast<void**>(&object), nullptr);
    if (!object || object->GetBufferSize() == 0)
        return std::unexpected(DxilError{ std::string(debugName) + ": DXC produced no object" });
    const auto* bytes = static_cast<const uint8_t*>(object->GetBufferPointer());
    return std::vector<uint8_t>(bytes, bytes + object->GetBufferSize());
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

} // namespace Fire2D::Shaderc

#endif
