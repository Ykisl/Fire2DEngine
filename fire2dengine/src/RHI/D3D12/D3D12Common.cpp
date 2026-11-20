#include "D3D12Common.h"

#include <cstdio>
#include <mutex>

namespace Fire2D::RHI::D3D12 {

namespace {

Api g_Api;

template <class F>
F Proc(HMODULE module, const char* name) {
    return reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(module, name)));
}

} // namespace

bool LoadApi() {
    static std::once_flag once;
    static bool ok = false;
    std::call_once(once, [] {
        HMODULE d3d12 = LoadLibraryExW(L"d3d12.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        HMODULE dxgi  = LoadLibraryExW(L"dxgi.dll",  nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!d3d12 || !dxgi) return;
        g_Api.CreateDevice           = Proc<PFN_D3D12_CREATE_DEVICE>(d3d12, "D3D12CreateDevice");
        g_Api.GetDebugInterface      = Proc<PFN_D3D12_GET_DEBUG_INTERFACE>(d3d12, "D3D12GetDebugInterface");
        g_Api.SerializeRootSignature = Proc<PFN_D3D12_SERIALIZE_ROOT_SIGNATURE>(d3d12, "D3D12SerializeRootSignature");
        g_Api.CreateDXGIFactory2     = Proc<decltype(g_Api.CreateDXGIFactory2)>(dxgi, "CreateDXGIFactory2");
        ok = g_Api.CreateDevice && g_Api.SerializeRootSignature && g_Api.CreateDXGIFactory2;
    });
    return ok;
}

const Api& GetApi() { return g_Api; }

std::string HrText(HRESULT hr) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "0x%08lX", static_cast<unsigned long>(hr));
    std::string s = buf;
    switch (hr) {
        case DXGI_ERROR_DEVICE_REMOVED:  s += " (DXGI_ERROR_DEVICE_REMOVED)"; break;
        case DXGI_ERROR_DEVICE_HUNG:     s += " (DXGI_ERROR_DEVICE_HUNG)"; break;
        case DXGI_ERROR_DEVICE_RESET:    s += " (DXGI_ERROR_DEVICE_RESET)"; break;
        case DXGI_ERROR_INVALID_CALL:    s += " (DXGI_ERROR_INVALID_CALL)"; break;
        case E_OUTOFMEMORY:              s += " (E_OUTOFMEMORY)"; break;
        case E_INVALIDARG:               s += " (E_INVALIDARG)"; break;
        default: break;
    }
    return s;
}

} // namespace Fire2D::RHI::D3D12
