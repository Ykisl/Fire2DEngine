#include "Fire2D/IO/FpckReader.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/IO/Crc32.h"
#include "Fire2D/IO/Fpck/Fpck.h"

#include "Fire2D/IO/Compression/Lz4.h"

#include <cstring>
#include <string>

namespace Fire2D::IO {

bool FpckReader::Open(std::span<const uint8_t> blob) {
    if (blob.size() < sizeof(FpckHeader)) {
        FIRE2D_ERROR("FpckReader: blob too small for header");
        return false;
    }

    std::memcpy(&m_Header, blob.data(), sizeof(FpckHeader));

    if (std::memcmp(m_Header.magic, kFpckBinaryMagic, 4) != 0) {
        FIRE2D_ERROR("FpckReader: bad magic");
        return false;
    }
    if (m_Header.version != kFpckBinaryVersion) {
        FIRE2D_ERROR(std::string("FpckReader: unsupported version ") +
                     std::to_string(m_Header.version));
        return false;
    }

    const uint64_t tocSize = uint64_t(m_Header.entryCount) * sizeof(FpckEntry);
    const uint64_t tocEnd  = sizeof(FpckHeader) + tocSize;
    if (tocEnd > blob.size() ||
        m_Header.stringPoolOffset < tocEnd || m_Header.stringPoolOffset > blob.size() ||
        m_Header.stringPoolSize > blob.size()-m_Header.stringPoolOffset) {
        FIRE2D_ERROR("FpckReader: TOC or string pool out of bounds");
        return false;
    }

    m_Toc.resize(m_Header.entryCount);
    if (m_Header.entryCount > 0) {
        std::memcpy(m_Toc.data(),
                    blob.data() + sizeof(FpckHeader),
                    tocSize);
    }

    for (const auto& entry:m_Toc) {
        if (uint64_t(entry.nameOffset)+entry.nameLen>m_Header.stringPoolSize ||
            entry.dataOffset<m_Header.stringPoolOffset+m_Header.stringPoolSize ||
            entry.dataOffset>blob.size() || entry.compressedSize>blob.size()-entry.dataOffset)
            return false;
    }
    m_Blob = blob;
    return true;
}

std::string_view FpckReader::EntryName(uint32_t i) const {
    const FpckEntry& e = m_Toc[i];
    const char* p = reinterpret_cast<const char*>(m_Blob.data())
                  + m_Header.stringPoolOffset + e.nameOffset;
    return std::string_view(p, e.nameLen);
}

bool FpckReader::ReadEntry(uint32_t entryIndex, std::vector<uint8_t>& out) const {
    if (entryIndex >= m_Header.entryCount) return false;
    const FpckEntry& e = m_Toc[entryIndex];

    if (e.dataOffset + e.compressedSize > m_Blob.size()) {
        FIRE2D_ERROR(std::string("FpckReader: entry data out of bounds: ") +
                     std::string(EntryName(entryIndex)));
        return false;
    }

    const uint8_t* src = m_Blob.data() + e.dataOffset;

    switch (e.codec) {
        case FpckCodec::Raw: {
            if (e.compressedSize != e.rawSize) {
                FIRE2D_ERROR(std::string("FpckReader: raw size mismatch: ") +
                             std::string(EntryName(entryIndex)));
                return false;
            }
            out.assign(src, src + e.rawSize);
            break;
        }
        case FpckCodec::Lz4: {
            out.resize(e.rawSize);
            if (!Compression::Lz4::DecompressBlock(src, e.compressedSize, out.data(), e.rawSize)) {
                FIRE2D_ERROR(std::string("FpckReader: lz4 decode failed for ") +
                             std::string(EntryName(entryIndex)));
                return false;
            }
            break;
        }
        default:
            FIRE2D_ERROR(std::string("FpckReader: unknown codec ") +
                         std::to_string(static_cast<int>(e.codec)) + " for " +
                         std::string(EntryName(entryIndex)));
            return false;
    }

    const uint32_t actualCrc = Crc32::Compute(out.data(), out.size());
    if (actualCrc != e.crc32) {
        FIRE2D_ERROR(std::string("FpckReader: CRC mismatch for ") +
                     std::string(EntryName(entryIndex)));
        out.clear();
        return false;
    }

    return true;
}

bool FpckReader::ReadByName(std::string_view name, std::vector<uint8_t>& out) const {
    for (uint32_t i = 0; i < m_Header.entryCount; ++i) {
        if (EntryName(i) == name) return ReadEntry(i, out);
    }
    return false;
}

} // namespace Fire2D::IO
