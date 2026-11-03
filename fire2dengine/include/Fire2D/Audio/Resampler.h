#pragma once

#include "Fire2D/Fire2DExport.h"

#include <cstdint>
#include <vector>

namespace Fire2D {

// Потоковый ресемплер interleaved float32 (1..kMaxChannels каналов) с
// произвольным и меняющимся на лету соотношением частот.
//
//   Resampler rs(2);
//   rs.SetRates(63360, 48000);
//   uint32_t used = 0;
//   uint32_t made = rs.Process(in, inFrames, used, out, outCapacity);
//   // used входных кадров съедено (остаток подать в следующий вызов),
//   // made выходных кадров записано.
//
// Качество:
//   - Sinc   - windowed-sinc (окно Кайзера), полифазная таблица с линейной
//              интерполяцией между фазами. Полоса среза = min(вход, выход) / 2
//              с запасом (kRolloff) - при понижении частоты это анти-алиасинг.
//   - Linear - линейная интерполяция (дёшево, без фильтрации).
//
// Thread-model: объект не потокобезопасен - один поток (обычно audio-thread
// голоса). Process() не аллоцирует. SetRatio() перестраивает таблицу (и может
// аллоцировать), только если полоса среза меняется заметно (> kCutoffSlack);
// мелкая подстройка (дрейф часов, ±0.5%) ядро не трогает - её можно звать из
// Render().
class FIRE2D_EXPORT Resampler {
public:
    enum class Quality : uint8_t { Linear, Sinc };

    static constexpr uint32_t kMaxChannels = 8;

    explicit Resampler(uint32_t channels = 2, Quality quality = Quality::Sinc);

    // Соотношение = входных кадров на один выходной (inRate / outRate).
    void   SetRatio(double ratio);
    void   SetRates(double inRate, double outRate) { SetRatio(inRate / outRate); }
    double Ratio() const { return m_Ratio; }

    // Сбросить историю (следующий Process начнёт с тишины).
    void Reset();

    // Ресемплировать. Берёт из `in` сколько влезет во внутренний буфер
    // (inUsed), пишет до `outFrames` кадров в `out`. Возвращает число
    // записанных кадров: меньше outFrames - значит кончился вход.
    uint32_t Process(const float* in, uint32_t inFrames, uint32_t& inUsed,
                     float* out, uint32_t outFrames);

    // Входные кадры, которые уже внутри и ещё не "прошли" в выход (для учёта
    // задержки/заполненности снаружи). Включает историю ядра.
    uint32_t BufferedFrames() const { return m_BufFrames; }

    uint32_t Channels() const { return m_Channels; }
    Quality  GetQuality() const { return m_Quality; }

    // Ресемплировать буфер целиком (загрузка клипа, запекание .fsnd). Выход -
    // round(frames * outRate / inRate) кадров, хвост ядра дочищается тишиной;
    // первый выходной кадр совпадает по времени с первым входным. Равные
    // частоты - копия. Пусто при неверных аргументах.
    static std::vector<float> Convert(const float* in, uint32_t frames, uint32_t channels,
                                      double inRate, double outRate,
                                      Quality quality = Quality::Sinc);

private:
    void BuildKernel(double cutoff);

    static constexpr uint32_t kPhases        = 256;   // строк полифазной таблицы
    static constexpr uint32_t kZeroCrossings = 16;    // нулей sinc на сторону при cutoff = 1
    static constexpr uint32_t kMaxHalfTaps   = 64;    // предел ширины ядра (cutoff ~ 1/4)
    static constexpr uint32_t kBlockFrames   = 4096;  // вход, принимаемый за раз
    static constexpr double   kRolloff       = 0.94;  // полоса среза от Найквиста
    static constexpr double   kCutoffSlack   = 0.02;  // допуск до перестройки ядра
    static constexpr double   kKaiserBeta    = 8.0;   // ~ -80 dB в полосе заграждения

    uint32_t m_Channels = 2;
    Quality  m_Quality  = Quality::Sinc;
    double   m_Ratio    = 1.0;
    double   m_Cutoff   = 0.0;      // текущее ядро (доля входного Найквиста)
    uint32_t m_HalfTaps = 1;        // ядро = 2 * m_HalfTaps отсчётов

    // (kPhases + 1) строк по 2 * m_HalfTaps коэффициентов: строка p - ядро,
    // сдвинутое на дробь p / kPhases.
    std::vector<float> m_Kernel;
    std::vector<float> m_Taps;      // смешанная строка текущего выходного кадра

    // Окно входа: m_BufFrames кадров interleaved. m_Pos - позиция следующего
    // выходного кадра (дробный индекс входа внутри окна).
    std::vector<float> m_Buf;
    uint32_t m_BufFrames = 0;
    double   m_Pos       = 0.0;
};

} // namespace Fire2D
