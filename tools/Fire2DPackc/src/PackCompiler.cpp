#include "Fire2D/Tools/PackCompiler.h"
#include "Fire2D/IO/Crc32.h"
#include "Fire2D/IO/Fres/Fres.h"
#include "Fire2D/IO/Compression/Lz4.h"
#include <cstring>
#include <utility>
#include <stdexcept>

namespace Fire2D::IO::Pack {
// Попробовать lz4-сжать; если выигрыш < 5% - оставить raw.
StagedEntry StageEntry(AssetFile af, bool forceRaw) {
    if (af.relPath.size()>UINT16_MAX || af.rawData.size()>UINT32_MAX)
        throw std::length_error("FPCK entry exceeds format limits: "+af.relPath);
    StagedEntry s;
    s.name    = af.relPath;
    s.rawSize = static_cast<uint32_t>(af.rawData.size());
    s.crc32   = Crc32::Compute(af.rawData.data(), af.rawData.size());

    if (forceRaw || af.rawData.empty()) {
        s.codec    = FpckCodec::Raw;
        s.dataBlob = std::move(af.rawData);
        return s;
    }

    namespace Lz4 = Fire2D::IO::Compression::Lz4;
    const std::size_t srcSize = af.rawData.size();
    std::vector<uint8_t> tmp(Lz4::CompressBound(srcSize));
    const std::size_t compressedSize = Lz4::CompressBlock(
        af.rawData.data(), srcSize, tmp.data(), tmp.size(),
        Fire2D::IO::Compression::CompressionLevel::Max);

    const bool worthIt = compressedSize > 0 &&
                         static_cast<double>(compressedSize) < static_cast<double>(srcSize) * 0.95;
    if (!worthIt) {
        s.codec    = FpckCodec::Raw;
        s.dataBlob = std::move(af.rawData);
    } else {
        s.codec = FpckCodec::Lz4;
        tmp.resize(compressedSize);
        s.dataBlob = std::move(tmp);
    }
    return s;
}

// --- Сериализация .fpck blob -------------------------------------------------
//
// Layout:
//   FpckHeader   (32)
//   FpckEntry[N] (32 каждая)
//   StringPool   (UTF-8, plain bytes)
//   DataBlob     (entry blobs последовательно)

std::vector<uint8_t> BuildFpck(const std::vector<StagedEntry>& staged) {
    // 1. Layout offsets.
    const uint64_t headerOffset = 0;
    const uint64_t tocOffset    = sizeof(FpckHeader);
    const uint64_t tocSize      = staged.size() * sizeof(FpckEntry);

    const uint64_t stringPoolOffset = tocOffset + tocSize;
    uint32_t stringPoolSize = 0;
    std::vector<uint32_t> nameOffsets(staged.size());
    for (std::size_t i = 0; i < staged.size(); ++i) {
        nameOffsets[i] = stringPoolSize;
        stringPoolSize += static_cast<uint32_t>(staged[i].name.size());
    }

    const uint64_t dataBlobOffset = stringPoolOffset + stringPoolSize;
    uint64_t totalSize = dataBlobOffset;
    std::vector<uint64_t> entryDataOffsets(staged.size());
    for (std::size_t i = 0; i < staged.size(); ++i) {
        entryDataOffsets[i] = totalSize;
        totalSize += staged[i].dataBlob.size();
    }

    // 2. Allocate + write.
    std::vector<uint8_t> blob(totalSize, 0);

    FpckHeader header{};
    std::memcpy(header.magic, kFpckBinaryMagic, 4);
    header.version          = kFpckBinaryVersion;
    header.flags            = 0;
    header.entryCount       = static_cast<uint32_t>(staged.size());
    header.stringPoolOffset = stringPoolOffset;
    header.stringPoolSize   = stringPoolSize;
    std::memcpy(blob.data() + headerOffset, &header, sizeof(header));

    for (std::size_t i = 0; i < staged.size(); ++i) {
        FpckEntry e{};
        e.nameOffset     = nameOffsets[i];
        e.nameLen        = static_cast<uint16_t>(staged[i].name.size());
        e.codec          = staged[i].codec;
        e.crc32          = staged[i].crc32;
        e.rawSize        = staged[i].rawSize;
        e.dataOffset     = entryDataOffsets[i];
        e.compressedSize = static_cast<uint32_t>(staged[i].dataBlob.size());
        std::memcpy(blob.data() + tocOffset + i * sizeof(FpckEntry),
                    &e, sizeof(FpckEntry));
    }

    for (std::size_t i = 0; i < staged.size(); ++i) {
        std::memcpy(blob.data() + stringPoolOffset + nameOffsets[i],
                    staged[i].name.data(), staged[i].name.size());
    }

    for (std::size_t i = 0; i < staged.size(); ++i) {
        std::memcpy(blob.data() + entryDataOffsets[i],
                    staged[i].dataBlob.data(), staged[i].dataBlob.size());
    }

    return blob;
}

// --- Сериализация .fres blob -------------------------------------------------
//
// Layout (один .fpck в v1):
//   FresHeader            (32)
//   FresFpckEntry[1]      (40)
//   FresAssetEntry[N]     (16 каждая)
//   StringPool            (fpck-имя или external-путь + все asset-пути)
//   [optional] inline .fpck blob

std::vector<uint8_t> BuildFres(const std::vector<StagedEntry>& staged,
                                const std::vector<uint8_t>&    fpckBlob,
                                const std::string&             fpckName,
                                bool                           inlinePack)
{
    const uint64_t fpckCount  = 1;
    const uint64_t assetCount = staged.size();

    const uint64_t headerOffset    = 0;
    const uint64_t fpckTableOffset = sizeof(FresHeader);
    const uint64_t fpckTableSize   = fpckCount * sizeof(FresFpckEntry);

    const uint64_t assetTableOffset = fpckTableOffset + fpckTableSize;
    const uint64_t assetTableSize   = assetCount * sizeof(FresAssetEntry);

    const uint64_t stringPoolOffset = assetTableOffset + assetTableSize;

    // String pool: имя .fpck + все asset paths.
    const uint32_t fpckNameOffset = 0;
    uint32_t       cursor         = static_cast<uint32_t>(fpckName.size());
    std::vector<uint32_t> assetNameOffsets(staged.size());
    for (std::size_t i = 0; i < staged.size(); ++i) {
        assetNameOffsets[i] = cursor;
        cursor += static_cast<uint32_t>(staged[i].name.size());
    }
    const uint32_t stringPoolSize = cursor;

    const uint64_t inlineBlobOffset = stringPoolOffset + stringPoolSize;
    const uint64_t totalSize        = inlineBlobOffset +
                                       (inlinePack ? fpckBlob.size() : 0);

    std::vector<uint8_t> out(totalSize, 0);

    FresHeader header{};
    std::memcpy(header.magic, kFresBinaryMagic, 4);
    header.version          = kFresBinaryVersion;
    header.flags            = 0;
    header.fpckCount        = static_cast<uint32_t>(fpckCount);
    header.assetCount       = static_cast<uint32_t>(assetCount);
    header.stringPoolSize   = stringPoolSize;
    header.stringPoolOffset = stringPoolOffset;
    std::memcpy(out.data() + headerOffset, &header, sizeof(header));

    FresFpckEntry fp{};
    fp.nameOffset = fpckNameOffset;
    fp.nameLen    = static_cast<uint16_t>(fpckName.size());
    fp.flags      = inlinePack
        ? static_cast<uint16_t>(FresFpckFlags::Inline)
        : static_cast<uint16_t>(FresFpckFlags::External);
    fp.crc32      = Crc32::Compute(fpckBlob.data(), fpckBlob.size());
    fp.fileOffset = inlinePack ? inlineBlobOffset : 0;
    fp.fileSize   = fpckBlob.size();
    std::memcpy(out.data() + fpckTableOffset, &fp, sizeof(fp));

    for (std::size_t i = 0; i < staged.size(); ++i) {
        FresAssetEntry ae{};
        ae.nameOffset = assetNameOffsets[i];
        ae.nameLen    = static_cast<uint16_t>(staged[i].name.size());
        ae.fpckIndex  = 0;
        ae.entryIndex = static_cast<uint32_t>(i);
        std::memcpy(out.data() + assetTableOffset + i * sizeof(FresAssetEntry),
                    &ae, sizeof(ae));
    }

    std::memcpy(out.data() + stringPoolOffset + fpckNameOffset,
                fpckName.data(), fpckName.size());
    for (std::size_t i = 0; i < staged.size(); ++i) {
        std::memcpy(out.data() + stringPoolOffset + assetNameOffsets[i],
                    staged[i].name.data(), staged[i].name.size());
    }

    if (inlinePack && !fpckBlob.empty()) {
        std::memcpy(out.data() + inlineBlobOffset,
                    fpckBlob.data(), fpckBlob.size());
    }

    return out;
}

} // namespace Fire2D::IO::Pack
