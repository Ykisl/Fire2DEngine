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
//              ratio == 1 на целой позиции - отсчёты проходят как есть.
//   - Linear - линейная интерполяция (дёшево, без фильтрации).
//
// Ядра (sinc-таблицы) общие на процесс и неизменяемые: по одному на корзину
// полосы среза с шагом 1/8 октавы (полоса корзины не шире нужной - без
// алиасинга, уже максимум на ~9%). Строятся один раз: конструктор - ядро для
// ratio <= 1, PrepareRatio - под заданный ratio, BuildRequestedKernels - всё,
// что заказал audio-thread.
//
// Thread-model: объект не потокобезопасен - один поток (обычно audio-thread
// голоса). Process() не аллоцирует. SetRatio() строит недостающее ядро (может
// аллоцировать) - для кода вне audio-thread'а. На audio-thread'е -
// SetRatioRealtime(): ничего не строит; если ядра для нового ratio ещё нет,
// берёт ближайшее готовое с более узкой полосой (безопасно: глуше, но без
// алиасинга) и заказывает нужное - его построит BuildRequestedKernels
// (AudioEngine::Update, game-thread), и следующий вызов его подхватит. Окно
// держит историю под самое широкое ядро - смена ядра на лету без щелчка.
class FIRE2D_EXPORT Resampler {
public:
    enum class Quality : uint8_t { Linear, Sinc };

    static constexpr uint32_t kMaxChannels = 8;

    // maxBlockFrames - сколько входа окно принимает за раз (память окна
    // ~ (128 + maxBlockFrames) * channels float'ов).
    explicit Resampler(uint32_t channels = 2, Quality quality = Quality::Sinc,
                       uint32_t maxBlockFrames = 4096);

    // Соотношение = входных кадров на один выходной (inRate / outRate).
    // Строит ядро, если его ещё нет (см. выше) - не для audio-thread'а.
    void   SetRatio(double ratio);
    void   SetRates(double inRate, double outRate) { SetRatio(inRate / outRate); }

    // То же без аллокаций и построения ядер - для audio-thread'а (см. выше).
    void   SetRatioRealtime(double ratio);
    double Ratio() const { return m_Ratio; }

    // Сбросить историю (следующий Process начнёт с тишины).
    void Reset();

    // Ресемплировать. Берёт из `in` сколько влезет во внутренний буфер
    // (inUsed), пишет до `outFrames` кадров в `out`. Возвращает число
    // записанных кадров: меньше outFrames - значит кончился вход.
    uint32_t Process(const float* in, uint32_t inFrames, uint32_t& inUsed,
                     float* out, uint32_t outFrames);

    // Входные кадры, которые уже внутри и ещё не "прошли" в выход (для учёта
    // задержки/заполненности снаружи). Включает историю текущего ядра.
    uint32_t BufferedFrames() const;

    // Позиция входа (дробные кадры с последнего Reset), на которую придётся
    // следующий выходной кадр: InputPosition() >= N - выход прошёл все N
    // поданных кадров.
    double InputPosition() const;

    uint32_t Channels() const { return m_Channels; }
    Quality  GetQuality() const { return m_Quality; }

    // Построить ядро под ratio заранее (game-thread / загрузчик): SetRatio на
    // audio-thread'е найдёт его готовым.
    static void PrepareRatio(double ratio);

    // Построить ядра, которые заказали SetRatio. Game-thread, раз в кадр
    // (AudioEngine::Update); дёшево, если заказов нет.
    static void BuildRequestedKernels();

    // Ресемплировать буфер целиком (загрузка клипа, запекание .fsnd). Выход -
    // round(frames * outRate / inRate) кадров, хвост ядра дочищается тишиной;
    // первый выходной кадр совпадает по времени с первым входным. Равные
    // частоты - копия. Пусто при неверных аргументах.
    static std::vector<float> Convert(const float* in, uint32_t frames, uint32_t channels,
                                      double inRate, double outRate,
                                      Quality quality = Quality::Sinc);

    struct Kernel;   // общее неизменяемое ядро (Resampler.cpp)

private:
    void ApplyKernel(const Kernel* kernel, int bucket);

    static constexpr uint32_t kMaxHalfTaps = 64;   // предел ширины ядра (cutoff ~ 1/4)
    static constexpr uint32_t kHistory     = kMaxHalfTaps - 1;   // история окна под любое ядро

    uint32_t m_Channels    = 2;
    Quality  m_Quality     = Quality::Sinc;
    double   m_Ratio       = 1.0;
    uint32_t m_HalfTaps    = 1;          // ядро = 2 * m_HalfTaps отсчётов
    uint32_t m_BlockFrames = 4096;

    const Kernel* m_Kernel = nullptr;    // общее, живёт до конца процесса
    int           m_Bucket = -1;         // корзина m_Kernel

    std::vector<float> m_Taps;           // смешанная строка текущего выходного кадра

    // Окно входа: m_BufFrames кадров interleaved, первые - история. m_Pos -
    // позиция следующего выходного кадра (дробный индекс входа внутри окна).
    std::vector<float> m_Buf;
    uint32_t m_BufFrames = 0;
    double   m_Pos       = 0.0;
    uint64_t m_Dropped   = 0;            // кадров выброшено из окна с Reset
};

} // namespace Fire2D
