// RDAT (runtime data) DXIL-контейнера библиотеки: таблица функций с видом
// шейдера и размерами payload / атрибутов (их D3D12 сверяет с конфигом
// конвейера). Формат - DxilRuntimeReflection.h DXC:
//   контейнер: 'DXBC', digest[16], версия u16x2, размер u32, число частей u32,
//              смещения частей u32[]; часть: fourcc u32, размер u32, данные;
//   RDAT:      версия u32 (0x10), число частей u32, смещения u32[] (от начала RDAT);
//              часть: тип u32, размер u32, данные (1 - строки, 4 - функции);
//   таблица:   число записей u32, шаг u32, записи. Функция: Name, UnmangledName,
//              Resources, FunctionDependencies, ShaderKind, PayloadSizeInBytes,
//              AttributeSizeInBytes, ... (u32).

#include "DxilReflection.h"

#include <cstring>

namespace Fire2D::Shaderc {

namespace {

constexpr uint32_t FourCC(char a, char b, char c, char d) {
    return uint32_t(uint8_t(a)) | uint32_t(uint8_t(b)) << 8 | uint32_t(uint8_t(c)) << 16 | uint32_t(uint8_t(d)) << 24;
}

bool ReadU32(const uint8_t* base, std::size_t size, std::size_t offset, uint32_t& out) {
    if (offset > size || size - offset < 4) return false;
    std::memcpy(&out, base + offset, 4);
    return true;
}

} // namespace

std::vector<DxilRayTracingSizes> ReadDxilRayTracingSizes(const std::vector<uint8_t>& container) {
    std::vector<DxilRayTracingSizes> out;
    const uint8_t* c = container.data();
    const std::size_t n = container.size();
    uint32_t magic = 0, partCount = 0;
    if (!ReadU32(c, n, 0, magic) || magic != FourCC('D', 'X', 'B', 'C') || !ReadU32(c, n, 28, partCount))
        return out;

    // Часть RDAT.
    const uint8_t* rdat = nullptr;
    uint32_t rdatSize = 0;
    for (uint32_t i = 0; i < partCount; ++i) {
        uint32_t offset = 0, fourcc = 0, size = 0;
        if (!ReadU32(c, n, 32 + std::size_t(i) * 4, offset) || !ReadU32(c, n, offset, fourcc) ||
            !ReadU32(c, n, std::size_t(offset) + 4, size) || std::size_t(offset) + 8 + size > n)
            return out;
        if (fourcc == FourCC('R', 'D', 'A', 'T')) { rdat = c + offset + 8; rdatSize = size; break; }
    }
    if (!rdat) return out;

    uint32_t version = 0, parts = 0;
    if (!ReadU32(rdat, rdatSize, 0, version) || !ReadU32(rdat, rdatSize, 4, parts) || version < 0x10) return out;
    const uint8_t* strings = nullptr;
    uint32_t stringsSize = 0;
    const uint8_t* functions = nullptr;
    uint32_t functionsSize = 0;
    for (uint32_t i = 0; i < parts; ++i) {
        uint32_t offset = 0, type = 0, size = 0;
        if (!ReadU32(rdat, rdatSize, 8 + std::size_t(i) * 4, offset) || !ReadU32(rdat, rdatSize, offset, type) ||
            !ReadU32(rdat, rdatSize, std::size_t(offset) + 4, size) || std::size_t(offset) + 8 + size > rdatSize)
            return out;
        if (type == 1) { strings = rdat + offset + 8; stringsSize = size; }
        if (type == 4) { functions = rdat + offset + 8; functionsSize = size; }
    }
    uint32_t count = 0, stride = 0;
    if (!strings || !functions || !ReadU32(functions, functionsSize, 0, count) ||
        !ReadU32(functions, functionsSize, 4, stride) || stride < 28 ||
        8 + std::size_t(count) * stride > functionsSize)
        return out;

    auto str = [&](uint32_t offset) -> std::string {
        if (offset >= stringsSize) return {};
        const char* s = reinterpret_cast<const char*>(strings + offset);
        return std::string(s, strnlen(s, stringsSize - offset));
    };
    for (uint32_t i = 0; i < count; ++i) {
        const std::size_t r = 8 + std::size_t(i) * stride;
        uint32_t unmangled = 0, kind = 0, payload = 0, attributes = 0;
        ReadU32(functions, functionsSize, r + 4, unmangled);
        ReadU32(functions, functionsSize, r + 16, kind);
        ReadU32(functions, functionsSize, r + 20, payload);
        ReadU32(functions, functionsSize, r + 24, attributes);
        if (kind < uint32_t(DxilShaderKind::RayGeneration) || kind > uint32_t(DxilShaderKind::Callable)) continue;
        out.push_back({ str(unmangled), DxilShaderKind(kind), payload, attributes });
    }
    return out;
}

} // namespace Fire2D::Shaderc
