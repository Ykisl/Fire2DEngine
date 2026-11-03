#pragma once

#include "Fire2D/IO/Sound/FsndHeader.h"
#include "Fire2D/IO/Sound/SoundCodec.h"
#include "Fire2D/IO/Sound/SoundFlags.h"
#include "Fire2D/IO/Sound/SoundLoadType.h"

#include <cstddef>
#include <cstdint>
#include <cstring>

// .fsnd (Fire2D Sound) - offline-запечённый звук. Fire2DSoundc один раз
// декодирует исходник (wav/flac/mp3/ogg), обрабатывает (моно, частота, обрезка
// тишины, нормализация), кодирует и кладёт рядом всё, что рантайму нужно знать
// заранее: частоту, каналы, длину, петлю, способ загрузки.
//
// LAYOUT (little-endian, packed):
//
//   FsndHeader header;          (64 байта)
//   uint8_t    payload[];       (с header.payloadOffset, header.payloadSize байт)
//
// Payload - поток кодека в его родном формате (см. SoundCodec). Рантайм:
// AudioClip::FromMemory узнаёт magic и декодирует; иначе - исходный файл через
// miniaudio (dev-итерация без запекания, как PNG у текстур).

namespace Fire2D::IO {

inline constexpr char     kFsndBinaryMagic[4] = { 'F', '2', 'S', 'N' };
inline constexpr uint16_t kFsndBinaryVersion  = 1;

// Разобранный .fsnd: копия заголовка + указатель на payload внутри blob'а
// (blob должен жить, пока используется payload).
struct FsndView {
    FsndHeader     header{};
    const uint8_t* payload     = nullptr;
    std::size_t    payloadSize = 0;

    bool HasLoop() const {
        return (header.flags & static_cast<uint16_t>(SoundFlags::HasLoop)) != 0;
    }
};

inline bool IsFsnd(const void* data, std::size_t size) {
    return data && size >= sizeof(FsndHeader) &&
           std::memcmp(data, kFsndBinaryMagic, sizeof(kFsndBinaryMagic)) == 0;
}

// Разбор + валидация. false - не .fsnd либо битый/несовместимый; `error`
// (если не null) получает причину (статическая строка).
inline bool ParseFsnd(const void* data, std::size_t size, FsndView& out,
                      const char** error = nullptr) {
    auto fail = [&](const char* why) { if (error) *error = why; return false; };

    if (!IsFsnd(data, size)) return fail("not an .fsnd blob (magic)");
    std::memcpy(&out.header, data, sizeof(FsndHeader));
    const FsndHeader& h = out.header;

    if (h.version != kFsndBinaryVersion)            return fail("unsupported .fsnd version");
    if (h.codec > SoundCodec::Vorbis)               return fail("unknown codec");
    if (h.loadType > SoundLoadType::Streaming)      return fail("unknown load type");
    if (h.channels != 1 && h.channels != 2)         return fail("channels must be 1 or 2");
    if (h.sampleRate == 0 || h.sampleRate > 384000) return fail("bad sample rate");
    if (h.frameCount == 0)                          return fail("empty sound");
    if (h.payloadOffset < sizeof(FsndHeader) || h.payloadOffset > size ||
        h.payloadSize > size - h.payloadOffset)     return fail("payload out of bounds");
    if (h.codec == SoundCodec::Pcm16 &&
        h.payloadSize != h.frameCount * h.channels * 2ull)
                                                    return fail("pcm16 payload size mismatch");
    if ((h.flags & static_cast<uint16_t>(SoundFlags::HasLoop)) &&
        !(h.loopStart < h.loopEnd && h.loopEnd <= h.frameCount))
                                                    return fail("bad loop region");

    out.payload     = static_cast<const uint8_t*>(data) + h.payloadOffset;
    out.payloadSize = static_cast<std::size_t>(h.payloadSize);
    return true;
}

} // namespace Fire2D::IO
