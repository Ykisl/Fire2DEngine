// Кадр LZ4 (lz4_Frame_format.md): магия 0x184D2204, дескриптор (FLG, BD,
// [размер содержимого], [DictID], HC), блоки (размер LE32, старший бит - блок
// не сжат; [xxHash32 блока]), EndMark 0, [xxHash32 содержимого].
//
// Пишем: независимые блоки по 4 МБ, размер и контрольную сумму содержимого.
// Читаем всё стандартное, кроме кадров со словарём: связанные блоки, суммы
// блоков, кадры без размера, несколько кадров подряд, пропускаемые кадры.

#include "Fire2D/IO/Compression/Lz4.h"
#include "Fire2D/IO/XxHash32.h"
#include "Lz4Internal.h"

#include <algorithm>

namespace Fire2D::IO::Compression::Lz4 {

namespace {

using namespace detail;

constexpr uint32_t kFrameMagic     = 0x184D2204u;
constexpr uint32_t kSkippableMagic = 0x184D2A50u;   // 0x184D2A50..0x184D2A5F
constexpr uint32_t kSkippableMask  = 0xFFFFFFF0u;
constexpr uint32_t kUncompressed   = 0x80000000u;

// FLG: версия 01, независимые блоки, размер содержимого, сумма содержимого.
constexpr uint8_t kFlgVersion      = 0x40;
constexpr uint8_t kFlgBlockIndep   = 0x20;
constexpr uint8_t kFlgBlockSum     = 0x10;
constexpr uint8_t kFlgContentSize  = 0x08;
constexpr uint8_t kFlgContentSum   = 0x04;
constexpr uint8_t kFlgReserved     = 0x02;
constexpr uint8_t kFlgDictId       = 0x01;

constexpr uint8_t     kBdWrite     = 7 << 4;                  // блоки до 4 МБ
constexpr std::size_t kBlockWrite  = std::size_t(1) << 22;

void PutLE32(std::vector<uint8_t>& out, uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(uint8_t(v >> (8 * i)));
}
void PutLE64(std::vector<uint8_t>& out, uint64_t v) {
    for (int i = 0; i < 8; ++i) out.push_back(uint8_t(v >> (8 * i)));
}

bool Fail(std::string* error, const char* why) {
    if (error) *error = std::string("LZ4: ") + why;
    return false;
}

// Один кадр с позиции pos (магия уже проверена). Содержимое дописывается в out.
bool DecodeFrame(std::span<const uint8_t> in, std::size_t& pos, std::vector<uint8_t>& out,
                 std::string* error) {
    const uint8_t* const base = in.data();
    auto left = [&]() { return in.size() - pos; };

    pos += 4;
    if (left() < 3) return Fail(error, "truncated frame descriptor");
    const std::size_t descStart = pos;
    const uint8_t flg = base[pos++];
    const uint8_t bd  = base[pos++];

    if ((flg >> 6) != 1)        return Fail(error, "unsupported frame version");
    if (flg & kFlgReserved)     return Fail(error, "reserved frame flag is set");
    if (bd & 0x8F)              return Fail(error, "reserved block descriptor bits are set");
    const unsigned bmsId = (bd >> 4) & 7;
    if (bmsId < 4)              return Fail(error, "invalid block maximum size");
    const std::size_t blockMax = std::size_t(1) << (2 * bmsId + 8);   // 64 КБ, 256 КБ, 1 МБ, 4 МБ

    const bool indep      = (flg & kFlgBlockIndep) != 0;
    const bool blockSum   = (flg & kFlgBlockSum) != 0;
    const bool hasSize    = (flg & kFlgContentSize) != 0;
    const bool contentSum = (flg & kFlgContentSum) != 0;

    uint64_t contentSize = 0;
    if (hasSize) {
        if (left() < 8) return Fail(error, "truncated frame descriptor");
        contentSize = ReadLE64(base + pos);
        pos += 8;
    }
    if (flg & kFlgDictId) return Fail(error, "frames with a dictionary (DictID) are not supported");

    if (left() < 1) return Fail(error, "truncated frame descriptor");
    const uint8_t hc = uint8_t(XxHash32::Compute(base + descStart, pos - descStart) >> 8);
    if (base[pos++] != hc) return Fail(error, "frame header checksum mismatch");

    const std::size_t frameStart = out.size();
    if (hasSize) {
        // Заявленный размер не может превышать ~255x от оставшегося входа:
        // не резервировать гигабайты по испорченному заголовку.
        if (contentSize > uint64_t(left()) * 255 + 64) return Fail(error, "declared content size is impossible");
        out.reserve(frameStart + std::size_t(contentSize));
    }

    for (;;) {
        if (left() < 4) return Fail(error, "truncated block header");
        uint32_t blockSize = ReadLE32(base + pos);
        pos += 4;
        if (blockSize == 0) break;                                    // EndMark
        const bool stored = (blockSize & kUncompressed) != 0;
        blockSize &= ~kUncompressed;
        if (blockSize > blockMax) return Fail(error, "block is larger than the frame's block size");
        if (left() < std::size_t(blockSize) + (blockSum ? 4 : 0)) return Fail(error, "truncated block");

        const uint8_t* block = base + pos;
        if (blockSum && XxHash32::Compute(block, blockSize) != ReadLE32(block + blockSize))
            return Fail(error, "block checksum mismatch");

        if (stored) {
            out.insert(out.end(), block, block + blockSize);
        } else {
            const std::size_t old    = out.size();
            const std::size_t prefix = indep ? 0 : std::min(old - frameStart, kWindow);
            out.resize(old + blockMax);
            const std::ptrdiff_t n = DecodeBlock(block, blockSize, out.data() + old, blockMax, prefix);
            if (n < 0) { out.resize(old); return Fail(error, "corrupt compressed block"); }
            out.resize(old + std::size_t(n));
        }
        pos += blockSize + (blockSum ? 4 : 0);
    }

    if (contentSum) {
        if (left() < 4) return Fail(error, "truncated content checksum");
        if (XxHash32::Compute(out.data() + frameStart, out.size() - frameStart) != ReadLE32(base + pos))
            return Fail(error, "content checksum mismatch");
        pos += 4;
    }
    if (hasSize && out.size() - frameStart != contentSize)
        return Fail(error, "content size does not match the frame header");
    return true;
}

} // namespace

std::vector<uint8_t> Compress(const void* data, std::size_t size, CompressionLevel level) {
    const auto* src = static_cast<const uint8_t*>(data);
    std::vector<uint8_t> out;
    out.reserve(size / 2 + 32);

    PutLE32(out, kFrameMagic);
    const std::size_t descStart = out.size();
    out.push_back(kFlgVersion | kFlgBlockIndep | kFlgContentSize | kFlgContentSum);
    out.push_back(kBdWrite);
    PutLE64(out, size);
    out.push_back(uint8_t(XxHash32::Compute(out.data() + descStart, out.size() - descStart) >> 8));

    std::vector<uint8_t> tmp;
    for (std::size_t at = 0; at < size; at += kBlockWrite) {
        const std::size_t chunk = std::min(kBlockWrite, size - at);
        // Сжатый блок пишем, только если он меньше исходного; иначе - как есть.
        tmp.resize(chunk);
        const std::size_t packed = EncodeBlock(src + at, chunk, tmp.data(), chunk - 1, level);
        if (packed > 0) {
            PutLE32(out, uint32_t(packed));
            out.insert(out.end(), tmp.begin(), tmp.begin() + std::ptrdiff_t(packed));
        } else {
            PutLE32(out, uint32_t(chunk) | kUncompressed);
            out.insert(out.end(), src + at, src + at + chunk);
        }
    }
    PutLE32(out, 0);                                                   // EndMark
    PutLE32(out, XxHash32::Compute(src, size));
    return out;
}

std::vector<uint8_t> Compress(std::span<const uint8_t> data, CompressionLevel level) {
    return Compress(data.data(), data.size(), level);
}

bool Decompress(std::span<const uint8_t> frame, std::vector<uint8_t>& out, std::string* error) {
    out.clear();
    if (frame.size() < 4) return Fail(error, "not an LZ4 frame (too short)");

    std::size_t pos = 0;
    bool        first = true;
    while (pos < frame.size()) {
        if (frame.size() - pos < 4) return Fail(error, "trailing bytes after the last frame");
        const uint32_t magic = ReadLE32(frame.data() + pos);
        if ((magic & kSkippableMask) == kSkippableMagic) {
            if (frame.size() - pos < 8) return Fail(error, "truncated skippable frame");
            const uint32_t skip = ReadLE32(frame.data() + pos + 4);
            if (frame.size() - pos - 8 < skip) return Fail(error, "truncated skippable frame");
            pos += 8 + std::size_t(skip);
        } else if (magic == kFrameMagic) {
            if (!DecodeFrame(frame, pos, out, error)) { out.clear(); return false; }
        } else {
            return Fail(error, first ? "not an LZ4 frame (bad magic)" : "trailing bytes after the last frame");
        }
        first = false;
    }
    return true;
}

bool IsFrame(std::span<const uint8_t> bytes) {
    return bytes.size() >= 4 && ReadLE32(bytes.data()) == kFrameMagic;
}

} // namespace Fire2D::IO::Compression::Lz4
