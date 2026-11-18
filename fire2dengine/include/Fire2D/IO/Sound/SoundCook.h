#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/IO/Sound/FsndHeader.h"
#include "Fire2D/IO/Sound/SoundCodec.h"
#include "Fire2D/IO/Sound/SoundLoadType.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Fire2D::IO {

// Запекание звука в .fsnd в памяти - то же, что делает Fire2DSoundc (тул - CLI
// поверх этой функции). Для редакторов и тулов, которые пекут сами (импорт
// ассета, экспорт уровня), без запуска внешнего процесса.
//
//   SoundCookOptions o;
//   o.loopStartSec = 12.48;                  // интро 12.48 с, дальше петля до конца
//   o.load = SoundLoadType::Streaming;
//   SoundCookResult r = CookSound(bytes.data(), bytes.size(), o);
//   if (r.ok) WriteFile("Stage1.fsnd", r.fsnd);   // AudioClip::FromMemory читает
//
// Конвейер:
//   1. Исходник (wav/flac/mp3/ogg) декодируется в родных каналах и частоте
//      (больше двух каналов - сводятся в стерео). Исключение - кодек vorbis
//      (дефолт для .ogg): .ogg упаковывается как есть, без перекодирования.
//   2. Петля: loopStartSec/loopEndSec, иначе из исходника - WAV-чанк `smpl`,
//      Ogg-теги LOOPSTART + LOOPLENGTH/LOOPEND (сэмплы, конвенция RPG Maker);
//      noLoop игнорирует петлю исходника.
//   3. Обработка (в этом порядке): mono → trim → sampleRate (sinc-Resampler
//      движка) → normalizeDb (пик). Обрезка тишины не заходит в петлю и сдвигает
//      её, ресемплинг масштабирует.
//   4. Кодек: pcm16 | qoa (дефолт не-ogg) | vorbis (только .ogg без обработки).
//   5. Способ загрузки: load, иначе по длительности: < 10 с - decompress,
//      < 60 с - compressed, длиннее - stream.
struct SoundCookOptions {
    std::optional<SoundCodec>    codec;          // нет - vorbis для .ogg, иначе qoa
    std::optional<SoundLoadType> load;           // нет - по длительности
    bool                         mono       = false;
    uint32_t                     sampleRate = 0;     // 0 - как в исходнике
    bool                         trim       = false;
    double                       trimDb     = -60.0; // порог тишины, dBFS
    std::optional<double>        normalizeDb;        // пик после обработки, dBFS (<= 0)
    std::optional<double>        loopStartSec;       // есть хотя бы одно - петля из опций
    std::optional<double>        loopEndSec;         // нет - до конца звука
    bool                         noLoop     = false; // игнорировать петлю исходника
};

struct SoundCookResult {
    bool                 ok = false;
    std::string          error;      // причина, если !ok
    std::vector<uint8_t> fsnd;       // готовый .fsnd (header + payload)
    FsndHeader           header{};   // его заголовок (частота, длина, петля, ...)
    std::string          notes;      // что сделала обработка ("mono trim(...)") - для лога
};

FIRE2D_EXPORT SoundCookResult CookSound(const void* source, std::size_t size,
                                        const SoundCookOptions& options);

// Имена для CLI/лога/текстовых настроек: "pcm16" | "qoa" | "vorbis",
// "decompress" | "compressed" | "stream". Parse* - без учёта регистра.
FIRE2D_EXPORT const char*                  SoundCodecName(SoundCodec codec);
FIRE2D_EXPORT const char*                  SoundLoadTypeName(SoundLoadType load);
FIRE2D_EXPORT std::optional<SoundCodec>    ParseSoundCodec(const std::string& name);
FIRE2D_EXPORT std::optional<SoundLoadType> ParseSoundLoadType(const std::string& name);

} // namespace Fire2D::IO
