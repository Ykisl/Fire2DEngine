#pragma once

#include <cstdint>

// Подбор концов одной области блока BC7: главная ось (PCA) -> концы по крайним
// проекциям -> квантование под режим (p-биты) -> индексы по ближайшему цвету
// палитры -> уточнение концов наименьшими квадратами. Каналы - любой набор
// из R, G, B, A (режимы 4/5 подбирают цвет и альфу раздельно).

namespace Fire2D::IO::Bc7 {

// Как квантуются концы области. One - p-бит обоих концов 1 (непрозрачный блок
// режима 6: альфа 127 с p-битом 1 = ровно 255).
enum class PBitMode : uint8_t { None, PerEndpoint, Shared, One };

struct FitRequest {
    const int (*pixels)[4] = nullptr;   // 16 пикселей блока RGBA
    const int*  list       = nullptr;   // номера пикселей области
    int         count      = 0;
    const int*  channels   = nullptr;   // каналы, которые кодирует область (0..3)
    int         channelCount = 0;
    int         channelBits[4] = {};    // бит конца по каналам (без p-бита)
    PBitMode    pbits      = PBitMode::None;
    int         indexBits  = 2;
    const float* weights   = nullptr;   // вес ошибки по каналам
    int         refineIterations = 2;
};

struct FitResult {
    int   q[2][4] = {};   // концы без p-бита
    int   p[2]    = {};
    int   index[16] = {}; // индекс палитры по номеру пикселя (для пикселей области)
    float error   = 1e30f;
};

FitResult FitSubset(const FitRequest& request);

// Ошибка, которую не объясняет главная ось области (оценка разбиения без
// полного подбора): сумма квадратов отклонений минус дисперсия вдоль оси.
float ResidualError(const int (*pixels)[4], const int* list, int count,
                    const int* channels, int channelCount, const float* weights);

// Переставить концы и обратить индексы области (якорь требует индекса с нулевым
// старшим битом).
void SwapEnds(FitResult& fit, const int* list, int count, int indexBits);

} // namespace Fire2D::IO::Bc7
