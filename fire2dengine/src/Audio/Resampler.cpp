#include "Fire2D/Audio/Resampler.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Fire2D {

namespace {

constexpr double kPi = 3.14159265358979323846;

// Модифицированная функция Бесселя I0 (ряд; для окна Кайзера хватает).
double BesselI0(double x) {
    double sum  = 1.0;
    double term = 1.0;
    const double half = x * 0.5;
    for (int k = 1; k < 64; ++k) {
        const double t = half / k;
        term *= t * t;
        sum  += term;
        if (term < sum * 1e-14) break;
    }
    return sum;
}

double Sinc(double x) {
    if (std::fabs(x) < 1e-12) return 1.0;
    return std::sin(kPi * x) / (kPi * x);
}

} // namespace

Resampler::Resampler(uint32_t channels, Quality quality)
    : m_Channels(std::clamp<uint32_t>(channels, 1, kMaxChannels)), m_Quality(quality) {
    m_Buf.resize(static_cast<std::size_t>(2 * kMaxHalfTaps + kBlockFrames) * m_Channels);
    m_Taps.resize(2 * kMaxHalfTaps);
    BuildKernel(kRolloff);
    Reset();
}

void Resampler::SetRatio(double ratio) {
    if (!(ratio > 0.0)) return;
    m_Ratio = ratio;
    if (m_Quality != Quality::Sinc) return;

    // Полоса среза - доля входного Найквиста: при понижении частоты режем по
    // выходному Найквисту (анти-алиасинг), при повышении - по входному.
    const double cutoff = (ratio > 1.0 ? 1.0 / ratio : 1.0) * kRolloff;
    if (std::fabs(cutoff - m_Cutoff) > m_Cutoff * kCutoffSlack)
        BuildKernel(cutoff);
}

void Resampler::BuildKernel(double cutoff) {
    const uint32_t oldHalf = m_HalfTaps;
    m_Cutoff = cutoff;

    if (m_Quality == Quality::Linear) {
        m_HalfTaps = 1;   // треугольное ядро считается на лету, таблица не нужна
    } else {
        const double half = std::ceil(kZeroCrossings / cutoff);
        m_HalfTaps = static_cast<uint32_t>(std::clamp(half, 1.0, static_cast<double>(kMaxHalfTaps)));

        const uint32_t taps = 2 * m_HalfTaps;
        m_Kernel.resize(static_cast<std::size_t>(kPhases + 1) * taps);
        const double i0Beta = BesselI0(kKaiserBeta);
        for (uint32_t p = 0; p <= kPhases; ++p) {
            const double frac = static_cast<double>(p) / kPhases;
            float* row = &m_Kernel[static_cast<std::size_t>(p) * taps];
            double sum = 0.0;
            for (uint32_t k = 0; k < taps; ++k) {
                // Отсчёт k лежит на смещении (k - half + 1) от floor(позиции).
                const double x = static_cast<double>(k) - (m_HalfTaps - 1) - frac;
                const double u = x / m_HalfTaps;
                const double w = std::fabs(u) < 1.0 ? BesselI0(kKaiserBeta * std::sqrt(1.0 - u * u)) / i0Beta : 0.0;
                const double h = cutoff * Sinc(cutoff * x) * w;
                row[k] = static_cast<float>(h);
                sum += h;
            }
            // Единичное усиление на DC в каждой фазе - без "пульсации" постоянки.
            if (sum != 0.0)
                for (uint32_t k = 0; k < taps; ++k) row[k] = static_cast<float>(row[k] / sum);
        }
    }

    // Ядро шире прежнего - перед текущей позицией нужно больше истории:
    // добавляем нули в начало окна, позиция сдвигается вместе с данными.
    if (m_HalfTaps > oldHalf && m_BufFrames > 0) {
        const uint32_t grow = m_HalfTaps - oldHalf;
        const uint32_t keep = std::min<uint32_t>(m_BufFrames, 2 * kMaxHalfTaps + kBlockFrames - grow);
        std::memmove(&m_Buf[static_cast<std::size_t>(grow) * m_Channels], m_Buf.data(),
                     sizeof(float) * keep * m_Channels);
        std::memset(m_Buf.data(), 0, sizeof(float) * grow * m_Channels);
        m_BufFrames = keep + grow;
        m_Pos += grow;
    }
}

void Resampler::Reset() {
    // История ядра - тишина: первый выходной кадр совпадает по времени с
    // первым входным (задержка = m_HalfTaps входных кадров до первого вывода).
    m_BufFrames = m_HalfTaps - 1;
    std::memset(m_Buf.data(), 0, sizeof(float) * m_BufFrames * m_Channels);
    m_Pos = static_cast<double>(m_HalfTaps - 1);
}

uint32_t Resampler::Process(const float* in, uint32_t inFrames, uint32_t& inUsed,
                            float* out, uint32_t outFrames) {
    const uint32_t capacity = 2 * kMaxHalfTaps + kBlockFrames;
    const uint32_t ch       = m_Channels;
    const uint32_t taps     = 2 * m_HalfTaps;
    uint32_t produced = 0;
    inUsed = 0;

    for (;;) {
        // 1. Дописать вход в окно, сколько влезет.
        const uint32_t take = std::min(inFrames - inUsed, capacity - m_BufFrames);
        if (take > 0) {
            std::memcpy(&m_Buf[static_cast<std::size_t>(m_BufFrames) * ch],
                        in + static_cast<std::size_t>(inUsed) * ch, sizeof(float) * take * ch);
            m_BufFrames += take;
            inUsed      += take;
        }

        // 2. Выход, пока окно покрывает ядро вокруг позиции.
        const uint32_t before = produced;
        while (produced < outFrames) {
            const double   fl = std::floor(m_Pos);
            const int64_t  i  = static_cast<int64_t>(fl);
            if (i + m_HalfTaps >= m_BufFrames) break;
            const double frac = m_Pos - fl;

            if (m_Quality == Quality::Linear) {
                m_Taps[0] = static_cast<float>(1.0 - frac);
                m_Taps[1] = static_cast<float>(frac);
            } else {
                const double   phase = frac * kPhases;
                const uint32_t p     = std::min<uint32_t>(static_cast<uint32_t>(phase), kPhases - 1);
                const float    t     = static_cast<float>(phase - p);
                const float*   r0    = &m_Kernel[static_cast<std::size_t>(p) * taps];
                const float*   r1    = r0 + taps;
                for (uint32_t k = 0; k < taps; ++k) m_Taps[k] = r0[k] + (r1[k] - r0[k]) * t;
            }

            const float* src = &m_Buf[static_cast<std::size_t>(i - (m_HalfTaps - 1)) * ch];
            float*       dst = out + static_cast<std::size_t>(produced) * ch;
            for (uint32_t c = 0; c < ch; ++c) {
                float acc = 0.0f;
                for (uint32_t k = 0; k < taps; ++k) acc += src[k * ch + c] * m_Taps[k];
                dst[c] = acc;
            }
            ++produced;
            m_Pos += m_Ratio;
        }

        // 3. Выбросить вход, который ядру больше не нужен.
        const int64_t drop = std::min<int64_t>(static_cast<int64_t>(std::floor(m_Pos)) - (m_HalfTaps - 1), m_BufFrames);
        if (drop > 0) {
            const uint32_t d = static_cast<uint32_t>(drop);
            std::memmove(m_Buf.data(), &m_Buf[static_cast<std::size_t>(d) * ch],
                         sizeof(float) * (m_BufFrames - d) * ch);
            m_BufFrames -= d;
            m_Pos       -= d;
        }

        if (produced == outFrames || inUsed == inFrames) break;
        if (produced == before && take == 0 && drop <= 0) break;   // нет прогресса - не крутимся
    }
    return produced;
}

std::vector<float> Resampler::Convert(const float* in, uint32_t frames, uint32_t channels,
                                      double inRate, double outRate, Quality quality) {
    std::vector<float> out;
    if (!in || frames == 0 || channels == 0 || channels > kMaxChannels ||
        !(inRate > 0.0) || !(outRate > 0.0))
        return out;
    if (inRate == outRate) {
        out.assign(in, in + static_cast<std::size_t>(frames) * channels);
        return out;
    }

    const uint64_t want = std::max<uint64_t>(1, static_cast<uint64_t>(std::llround(frames * outRate / inRate)));
    out.resize(static_cast<std::size_t>(want) * channels);

    Resampler rs(channels, quality);
    rs.SetRates(inRate, outRate);

    // После входа - тишина, пока ядро не отдаст последние кадры.
    constexpr uint32_t kTail = 256;
    std::vector<float> zeros(static_cast<std::size_t>(kTail) * channels, 0.0f);
    uint64_t made = 0;
    uint32_t fed  = 0;
    while (made < want) {
        const bool     tail  = fed >= frames;
        const float*   src   = tail ? zeros.data() : in + static_cast<std::size_t>(fed) * channels;
        const uint32_t avail = tail ? kTail : frames - fed;
        const uint32_t room  = static_cast<uint32_t>(std::min<uint64_t>(want - made, 1u << 20));
        uint32_t used = 0;
        const uint32_t n = rs.Process(src, avail, used, out.data() + static_cast<std::size_t>(made) * channels, room);
        made += n;
        if (!tail) fed += used;
        if (n == 0 && used == 0) break;   // нет прогресса - защита от зацикливания
    }
    out.resize(static_cast<std::size_t>(made) * channels);
    return out;
}

} // namespace Fire2D
