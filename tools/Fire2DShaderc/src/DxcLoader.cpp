// dxcapi.h рассчитан на MSVC (__declspec(uuid) / __uuidof), поэтому интерфейсы
// объявляются без uuid, а IID заданы здесь - так же собирается MinGW GCC.

#include "DxcLoader.h"

#if defined(_WIN32)

#include "DxcCom.h"

#include <mutex>
#include <string>

namespace Fire2D::Shaderc {

const DxcInstance& Dxc() {
    static DxcInstance dxc;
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
        if (FAILED(create(CLSID_DxcUtils, kIID_IDxcUtils, reinterpret_cast<void**>(&dxc.utils))))
            dxc.utils = nullptr;
    });
    return dxc;
}

} // namespace Fire2D::Shaderc

#else

namespace Fire2D::Shaderc {
const DxcInstance& Dxc() { static DxcInstance none; return none; }
} // namespace Fire2D::Shaderc

#endif
