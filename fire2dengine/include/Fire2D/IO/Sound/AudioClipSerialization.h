#pragma once

#include "Fire2D/IO/Sound/AudioClipData.h"
#include "Fire2D/IO/Sound/Layout/FsndHeader.h"
#include "Fire2D/IO/Sound/Layout/SoundFlags.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

// Запечённый звуковой ассет (.fsnd) <-> IO::AudioClipData. Единственное место,
// которое знает раскладку файла: движок читает, Fire2DSoundc / IO::CookSound пишут.
// Только заголовки.
//
//   IO::AudioClipData data;
//   if (!IO::ReadAudioClipData(std::move(bytes), data, &error)) ...   // поток без копии
//   std::vector<uint8_t> file = IO::WriteAudioClipData(data);
//
// Раскладка: FsndHeader (64 байта, Layout/) + поток кодека в родном виде.

namespace Fire2D::IO {

inline constexpr char     kFsndBinaryMagic[4] = { 'F', '2', 'S', 'N' };
inline constexpr uint16_t kFsndBinaryVersion  = 1;

// Байты начинаются с магии запечённого звука.
inline bool IsSerializedAudioClip(const void* data, std::size_t size) {
    return data && size >= sizeof(FsndHeader) && std::memcmp(data, kFsndBinaryMagic, 4) == 0;
}

namespace detail {

// Заголовок -> поля (без потока); payload - его место в файле.
inline bool ReadAudioClipHeader(const void* data, std::size_t size, AudioClipData& out, std::string* error) {
    if (!IsSerializedAudioClip(data, size)) {
        if (error) *error = "not a cooked sound (no F2SN header)";
        return false;
    }
    FsndHeader h;
    std::memcpy(&h, data, sizeof h);
    if (h.version != kFsndBinaryVersion) {
        if (error) *error = "unsupported .fsnd version - re-cook the sound";
        return false;
    }
    if (h.payloadOffset < sizeof(FsndHeader) || h.payloadOffset > size || h.payloadSize > size - h.payloadOffset) {
        if (error) *error = "payload out of bounds";
        return false;
    }
    out = AudioClipData{};
    out.codec         = h.codec;
    out.loadType      = h.loadType;
    out.channels      = h.channels;
    out.sampleRate    = h.sampleRate;
    out.frameCount    = h.frameCount;
    out.hasLoop       = (h.flags & static_cast<uint16_t>(SoundFlags::HasLoop)) != 0;
    out.loopStart     = out.hasLoop ? h.loopStart : 0;
    out.loopEnd       = out.hasLoop ? h.loopEnd : 0;
    out.payloadOffset = std::size_t(h.payloadOffset);
    out.payloadSize   = std::size_t(h.payloadSize);
    return true;
}

} // namespace detail

// Чтение с копией потока (байты остаются у вызывающего).
inline bool ReadAudioClipData(const void* data, std::size_t size, AudioClipData& out, std::string* error = nullptr) {
    if (!detail::ReadAudioClipHeader(data, size, out, error)) return false;
    const auto* p = static_cast<const uint8_t*>(data) + out.payloadOffset;
    out.SetPayload(std::vector<uint8_t>(p, p + out.payloadSize));
    return out.IsValid(error);
}

// Чтение с передачей буфера файла: поток остаётся на месте (без копии).
inline bool ReadAudioClipData(std::vector<uint8_t>&& bytes, AudioClipData& out, std::string* error = nullptr) {
    if (!detail::ReadAudioClipHeader(bytes.data(), bytes.size(), out, error)) return false;
    out.storage = std::move(bytes);
    return out.IsValid(error);
}

// Запись (данные IsValid); пустой вектор - данные битые (причина в error).
inline std::vector<uint8_t> WriteAudioClipData(const AudioClipData& data, std::string* error = nullptr) {
    if (!data.IsValid(error)) return {};
    FsndHeader h{};
    std::memcpy(h.magic, kFsndBinaryMagic, 4);
    h.version       = kFsndBinaryVersion;
    h.flags         = data.hasLoop ? static_cast<uint16_t>(SoundFlags::HasLoop) : uint16_t(0);
    h.codec         = data.codec;
    h.loadType      = data.loadType;
    h.channels      = static_cast<uint8_t>(data.channels);
    h.sampleRate    = data.sampleRate;
    h.frameCount    = data.frameCount;
    h.loopStart     = data.hasLoop ? data.loopStart : 0;
    h.loopEnd       = data.hasLoop ? data.loopEnd : 0;
    h.payloadOffset = sizeof(FsndHeader);
    h.payloadSize   = data.payloadSize;
    std::vector<uint8_t> out(sizeof(FsndHeader) + data.payloadSize);
    std::memcpy(out.data(), &h, sizeof h);
    if (data.payloadSize) std::memcpy(out.data() + sizeof h, data.storage.data() + data.payloadOffset, data.payloadSize);
    return out;
}

} // namespace Fire2D::IO
