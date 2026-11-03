#include "Fire2D/Audio/Resampler.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>

namespace Fire2D {

struct Resampler::Kernel {
    double             cutoff   = 0.0;   // доля входного Найквиста
    uint32_t           halfTaps = 1;
    std::vector<float> table;            // (kPhases + 1) строк по 2 * halfTaps
};

namespace {

constexpr double   kPi              = 3.14159265358979323846;
constexpr uint32_t kPhases          = 256;   // строк полифазной таблицы
constexpr uint32_t kZeroCrossings   = 16;    // нулей sinc на сторону при cutoff = 1
constexpr uint32_t kMaxHalfTaps     = 64;    // предел ширины ядра (cutoff ~ 1/4)
constexpr double   kRolloff         = 0.94;  // полоса среза от Найквиста
constexpr double   kKaiserBeta      = 8.0;   // ~ -80 dB в полосе заграждения
constexpr int      kBuckets         = 32;    // корзины полосы: ratio до 2^(32/8) = 16
constexpr double   kBucketsPerOctave = 8.0;
constexpr double   kBucketSlack     = 0.1;   // доля корзины: ratio чуть выше границы - ещё она
                                             // (дрейф часов ±0.5% вокруг 1 не прыгает)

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

// Корзина: полоса kRolloff * 2^(-b/8) не шире нужной kRolloff / ratio.
int BucketFor(double ratio) {
    if (!(ratio > 1.0)) return 0;
    const int b = static_cast<int>(std::ceil(kBucketsPerOctave * std::log2(ratio) - kBucketSlack));
    return std::clamp(b, 0, kBuckets - 1);
}

// Общие ядра: владеет g_Storage, читается lock-free через g_Kernels.
std::array<std::unique_ptr<Resampler::Kernel>, kBuckets>     g_Storage;
std::array<std::atomic<const Resampler::Kernel*>, kBuckets>  g_Kernels{};
std::array<std::atomic<bool>, kBuckets>                      g_Requested{};
std::mutex                                                   g_BuildMutex;

const Resampler::Kernel* LoadKernel(int b) {
    return g_Kernels[static_cast<std::size_t>(b)].load(std::memory_order_acquire);
}

const Resampler::Kernel* BuildKernel(int b) {
    if (const auto* k = LoadKernel(b)) return k;
    std::lock_guard<std::mutex> lk(g_BuildMutex);
    if (const auto* k = LoadKernel(b)) return k;

    auto kernel = std::make_unique<Resampler::Kernel>();
    const double cutoff = kRolloff * std::exp2(-b / kBucketsPerOctave);
    const double half   = std::ceil(kZeroCrossings / cutoff);
    kernel->cutoff   = cutoff;
    kernel->halfTaps = static_cast<uint32_t>(std::clamp(half, 1.0, static_cast<double>(kMaxHalfTaps)));

    const uint32_t ht   = kernel->halfTaps;
    const uint32_t taps = 2 * ht;
    kernel->table.resize(static_cast<std::size_t>(kPhases + 1) * taps);
    const double i0Beta = BesselI0(kKaiserBeta);
    for (uint32_t p = 0; p <= kPhases; ++p) {
        const double frac = static_cast<double>(p) / kPhases;
        float* row = &kernel->table[static_cast<std::size_t>(p) * taps];
        double sum = 0.0;
        for (uint32_t k = 0; k < taps; ++k) {
            // Отсчёт k лежит на смещении (k - half + 1) от floor(позиции).
            const double x = static_cast<double>(k) - (ht - 1) - frac;
            const double u = x / ht;
            const double w = std::fabs(u) < 1.0 ? BesselI0(kKaiserBeta * std::sqrt(1.0 - u * u)) / i0Beta : 0.0;
            const double h = cutoff * Sinc(cutoff * x) * w;
            row[k] = static_cast<float>(h);
            sum += h;
        }
        // Единичное усиление на DC в каждой фазе - без "пульсации" постоянки.
        if (sum != 0.0)
            for (uint32_t k = 0; k < taps; ++k) row[k] = static_cast<float>(row[k] / sum);
    }

    const Resampler::Kernel* raw = kernel.get();
    g_Storage[static_cast<std::size_t>(b)] = std::move(kernel);
    g_Kernels[static_cast<std::size_t>(b)].store(raw, std::memory_order_release);
    return raw;
}

} // namespace

Resampler::Resampler(uint32_t channels, Quality quality, uint32_t maxBlockFrames)
    : m_Channels(std::clamp<uint32_t>(channels, 1, kMaxChannels)), m_Quality(quality),
      m_BlockFrames(std::max<uint32_t>(maxBlockFrames, 16)) {
    m_Buf.resize(static_cast<std::size_t>(kHistory + kMaxHalfTaps + m_BlockFrames) * m_Channels);
    m_Taps.resize(2 * kMaxHalfTaps);
    if (m_Quality == Quality::Sinc) ApplyKernel(BuildKernel(0), 0);
    else                            m_HalfTaps = 1;   // треугольное ядро считается на лету
    Reset();
}

void Resampler::ApplyKernel(const Kernel* kernel, int bucket) {
    m_Kernel   = kernel;
    m_Bucket   = bucket;
    m_HalfTaps = kernel->halfTaps;
}

void Resampler::SetRatio(double ratio) {
    if (!(ratio > 0.0)) return;
    if (m_Quality == Quality::Sinc) BuildKernel(BucketFor(ratio));
    SetRatioRealtime(ratio);
}

void Resampler::SetRatioRealtime(double ratio) {
    if (!(ratio > 0.0)) return;
    m_Ratio = ratio;
    if (m_Quality != Quality::Sinc) return;

    const int want = BucketFor(ratio);
    if (want == m_Bucket) return;
    const Kernel* k = LoadKernel(want);
    int got = want;
    if (!k) {
        g_Requested[static_cast<std::size_t>(want)].store(true, std::memory_order_relaxed);
        // Пока нужного нет - ближайшее готовое с более узкой полосой (без
        // алиасинга), иначе - с более широкой. Корзина 0 строится всегда.
        for (int b = want + 1; b < kBuckets && !k; ++b) if ((k = LoadKernel(b))) got = b;
        for (int b = want - 1; b >= 0 && !k; --b)       if ((k = LoadKernel(b))) got = b;
    }
    if (k && got != m_Bucket) ApplyKernel(k, got);
}

void Resampler::PrepareRatio(double ratio) {
    if (ratio > 0.0) BuildKernel(BucketFor(ratio));
}

void Resampler::BuildRequestedKernels() {
    for (int b = 0; b < kBuckets; ++b)
        if (g_Requested[static_cast<std::size_t>(b)].exchange(false, std::memory_order_relaxed))
            BuildKernel(b);
}

void Resampler::Reset() {
    // История - тишина под самое широкое ядро: первый выходной кадр совпадает
    // по времени с первым входным при любом ядре.
    m_BufFrames = kHistory;
    std::memset(m_Buf.data(), 0, sizeof(float) * m_BufFrames * m_Channels);
    m_Pos     = static_cast<double>(kHistory);
    m_Dropped = 0;
}

uint32_t Resampler::BufferedFrames() const {
    const double ahead = m_BufFrames - std::floor(m_Pos);
    return static_cast<uint32_t>(std::max(0.0, ahead)) + (m_HalfTaps - 1);
}

double Resampler::InputPosition() const {
    return static_cast<double>(m_Dropped) + m_Pos - kHistory;
}

uint32_t Resampler::Process(const float* in, uint32_t inFrames, uint32_t& inUsed,
                            float* out, uint32_t outFrames) {
    const uint32_t capacity = kHistory + kMaxHalfTaps + m_BlockFrames;
    const uint32_t ch       = m_Channels;
    const uint32_t ht       = m_HalfTaps;
    const uint32_t taps     = 2 * ht;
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
            if (i + ht >= m_BufFrames) break;
            const double frac = m_Pos - fl;
            float*       dst  = out + static_cast<std::size_t>(produced) * ch;

            if (m_Ratio == 1.0 && frac == 0.0) {
                // Скорость 1 на целой позиции - отсчёт как есть (без фильтра,
                // та же задержка, что у ядра: переход на ресемплинг бесшовный).
                std::memcpy(dst, &m_Buf[static_cast<std::size_t>(i) * ch], sizeof(float) * ch);
            } else {
                if (m_Quality == Quality::Linear) {
                    m_Taps[0] = static_cast<float>(1.0 - frac);
                    m_Taps[1] = static_cast<float>(frac);
                } else {
                    const double   phase = frac * kPhases;
                    const uint32_t p     = std::min<uint32_t>(static_cast<uint32_t>(phase), kPhases - 1);
                    const float    t     = static_cast<float>(phase - p);
                    const float*   r0    = &m_Kernel->table[static_cast<std::size_t>(p) * taps];
                    const float*   r1    = r0 + taps;
                    for (uint32_t k = 0; k < taps; ++k) m_Taps[k] = r0[k] + (r1[k] - r0[k]) * t;
                }
                const float* src = &m_Buf[static_cast<std::size_t>(i - (ht - 1)) * ch];
                for (uint32_t c = 0; c < ch; ++c) {
                    float acc = 0.0f;
                    for (uint32_t k = 0; k < taps; ++k) acc += src[k * ch + c] * m_Taps[k];
                    dst[c] = acc;
                }
            }
            ++produced;
            m_Pos += m_Ratio;
        }

        // 3. Выбросить вход, который не нужен даже самому широкому ядру.
        const int64_t drop = std::min<int64_t>(static_cast<int64_t>(std::floor(m_Pos)) - kHistory, m_BufFrames);
        if (drop > 0) {
            const uint32_t d = static_cast<uint32_t>(drop);
            std::memmove(m_Buf.data(), &m_Buf[static_cast<std::size_t>(d) * ch],
                         sizeof(float) * (m_BufFrames - d) * ch);
            m_BufFrames -= d;
            m_Pos       -= d;
            m_Dropped   += d;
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

    PrepareRatio(inRate / outRate);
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
