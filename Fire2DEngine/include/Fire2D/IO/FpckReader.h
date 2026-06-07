#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/IO/Fpck/FpckEntry.h"
#include "Fire2D/IO/Fpck/FpckHeader.h"

#include <cstdint>
#include <span>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Fire2D::IO {

// Парсер одного .fpck blob'а в памяти. Не владеет данными — держит span
// на исходный buffer (либо inline-секция .fres, либо отдельно загруженный
// external .fpck).
//
// Sample flow:
//   FpckReader r;
//   r.Open(blobSpan);
//   for entry idx: r.ReadEntry(idx, out);  // decompress + CRC verify
class FIRE2D_EXPORT FpckReader {
public:
    // Парсит header + TOC из blob'а. Возвращает false если magic/version
    // не валидны или layout повреждён.
    bool Open(std::span<const uint8_t> blob);

    // Прочитать entry по индексу: decompress (если codec=Lz4) и CRC-verify
    // RAW данных. Возвращает false при corrupt/CRC mismatch.
    bool ReadEntry(uint32_t entryIndex, std::vector<uint8_t>& out) const;

    // Lookup entry по имени (медленный, O(N)) — обычно идёт через
    // FresMount->global index. Нужен для самостоятельного использования
    // и тестов.
    bool ReadByName(std::string_view name, std::vector<uint8_t>& out) const;

    uint32_t EntryCount() const { return m_Header.entryCount; }
    const FpckHeader& Header() const { return m_Header; }
    const FpckEntry&  Entry(uint32_t i) const { return m_Toc[i]; }

    // Получить имя entry как string_view в string-pool blob'а (валидно
    // пока живёт исходный buffer, на который указывает m_Blob).
    std::string_view EntryName(uint32_t i) const;

private:
    std::span<const uint8_t>    m_Blob;
    FpckHeader                   m_Header{};
    std::vector<FpckEntry>       m_Toc;
};

} // namespace Fire2D::IO
