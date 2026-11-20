#pragma once

// Windows-заголовки DXC + IID интерфейсов (без __uuidof - для MinGW GCC) и
// минимальный COM-указатель. Только для .cpp под _WIN32.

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

namespace Fire2D::Shaderc {

// IID из dxcapi.h / d3d12shader.h.
inline constexpr GUID kIID_IDxcCompiler3 = { 0x228b4687, 0x5a6a, 0x4730, { 0x90, 0x0c, 0x97, 0x02, 0xb2, 0x20, 0x3f, 0x54 } };
inline constexpr GUID kIID_IDxcUtils     = { 0x4605c4cb, 0x2019, 0x492a, { 0xad, 0xa4, 0x65, 0xf2, 0x0b, 0xb7, 0xd6, 0x7f } };
inline constexpr GUID kIID_IDxcResult    = { 0x58346cda, 0xdde7, 0x4497, { 0x94, 0x61, 0x6f, 0x87, 0xaf, 0x5e, 0x06, 0x59 } };
inline constexpr GUID kIID_IDxcBlob      = { 0x8ba5fb08, 0x5195, 0x40e2, { 0xac, 0x58, 0x0d, 0x98, 0x9c, 0x3a, 0x01, 0x02 } };
inline constexpr GUID kIID_IDxcBlobUtf8  = { 0x3da636c9, 0xba71, 0x4024, { 0xa3, 0x01, 0x30, 0xcb, 0xf1, 0x25, 0x30, 0x5b } };
inline constexpr GUID kIID_ID3D12LibraryReflection =
    { 0x8e349d19, 0x54db, 0x4a56, { 0x9d, 0xc9, 0x11, 0x9d, 0x87, 0xbd, 0xb8, 0x04 } };

template <class T>
struct DxcPtr {
    T* p = nullptr;
    DxcPtr() = default;
    DxcPtr(const DxcPtr&) = delete;
    DxcPtr& operator=(const DxcPtr&) = delete;
    ~DxcPtr() { if (p) p->Release(); }
    T** operator&() { return &p; }
    T*  operator->() const { return p; }
    explicit operator bool() const { return p != nullptr; }
};

} // namespace Fire2D::Shaderc
