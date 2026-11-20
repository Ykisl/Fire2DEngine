#pragma once

// Общее для D3D12-бэкенда: заголовки Windows/D3D12/DXGI, COM-указатель,
// функции d3d12.dll / dxgi.dll (грузятся в рантайме - exe стартует и на
// системе без D3D12, Application тогда берёт следующий бэкенд).

#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#  define NOMINMAX
#endif
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>

#include <cstdint>
#include <string>
#include <utility>

namespace Fire2D::RHI::D3D12 {

// Минимальный COM-указатель (без WRL): AddRef при копировании, Release в деструкторе.
template <class T>
class ComPtr {
public:
    ComPtr() = default;
    ComPtr(T* p) : m_P(p) { if (m_P) m_P->AddRef(); }
    ComPtr(const ComPtr& o) : m_P(o.m_P) { if (m_P) m_P->AddRef(); }
    ComPtr(ComPtr&& o) noexcept : m_P(o.m_P) { o.m_P = nullptr; }
    ~ComPtr() { Reset(); }
    ComPtr& operator=(const ComPtr& o) { ComPtr(o).Swap(*this); return *this; }
    ComPtr& operator=(ComPtr&& o) noexcept { ComPtr(std::move(o)).Swap(*this); return *this; }

    T*   Get() const { return m_P; }
    T*   operator->() const { return m_P; }
    T**  Put() { Reset(); return &m_P; }            // для out-параметров Create*
    void Reset() { if (m_P) { m_P->Release(); m_P = nullptr; } }
    void Swap(ComPtr& o) noexcept { std::swap(m_P, o.m_P); }
    explicit operator bool() const { return m_P != nullptr; }

    template <class U>
    ComPtr<U> As() const {
        ComPtr<U> out;
        if (m_P) m_P->QueryInterface(__uuidof(U), reinterpret_cast<void**>(out.Put()));
        return out;
    }

private:
    T* m_P = nullptr;
};

// Функции из системных DLL. Load - один раз; false - D3D12 на системе нет.
struct Api {
    PFN_D3D12_CREATE_DEVICE             CreateDevice           = nullptr;
    PFN_D3D12_GET_DEBUG_INTERFACE       GetDebugInterface      = nullptr;
    PFN_D3D12_SERIALIZE_ROOT_SIGNATURE  SerializeRootSignature = nullptr;
    HRESULT (WINAPI* CreateDXGIFactory2)(UINT, REFIID, void**) = nullptr;
};
bool       LoadApi();
const Api& GetApi();

// "0x887A0005 (DXGI_ERROR_DEVICE_REMOVED)" - для логов.
std::string HrText(HRESULT hr);

// Число кадров "в полёте": CPU пишет кадр N+1, пока GPU рисует N.
inline constexpr uint32_t kFramesInFlight = 2;

// Слоты привязок (совпадают с регистрами, которые инжектит Fire2DShaderc):
// b0 Engine, b1 Material, b2 Instance, b3 Light; t0..t15 + s0..s15 - текстуры.
inline constexpr uint32_t kMaxConstantBuffers = 4;
inline constexpr uint32_t kMaxTextureUnits    = 16;

} // namespace Fire2D::RHI::D3D12
