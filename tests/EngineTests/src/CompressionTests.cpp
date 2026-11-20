// IO::Compression::Lz4 + IO::XxHash32: свой LZ4 вместо сторонней библиотеки.
//
// Совместимость со стандартом держат эталонные образцы (tests/EngineTests/lz4),
// сделанные настоящей библиотекой LZ4 (блоки default/HC12) и python-lz4 (кадры:
// связанные 64 КБ-блоки с суммами, независимые без размера, склейка с
// пропускаемым кадром): наш декодер обязан читать их байт в байт. Наш выход
// обязан соблюдать правила формата (последние 5 байт - литералы, последнее
// совпадение - не ближе 12 байт к концу, смещение 1..65535) - тогда его читает
// любой LZ4-декодер. Плюс: круговые проверки на краевых данных, степень сжатия
// против HC12, ошибки на порче (никогда не "успех с мусором"), .fpck с LZ4.
#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/IO/Compression/Lz4.h>
#include <Fire2D/IO/Fpck/Fpck.h>
#include <Fire2D/IO/FpckReader.h>
#include <Fire2D/IO/Crc32.h>
#include <Fire2D/IO/XxHash32.h>

#include <cstring>
#include <fstream>
#include <span>
#include <random>
#include <string>
#include <vector>

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#else
#  include <sys/mman.h>
#  include <unistd.h>
#endif

using namespace Fire2D;
using namespace Fire2D::IO;
using Compression::CompressionLevel;
namespace Lz4 = Fire2D::IO::Compression::Lz4;

namespace {

using Bytes = std::vector<uint8_t>;

// Буфер вплотную к недоступной странице: чтение или запись хоть на байт за конец -
// немедленное падение теста. Без этого чтение декодером пары байт за входом
// (не портит результат) обычный тест не видит.
class GuardedBuffer {
public:
    explicit GuardedBuffer(std::size_t size) : m_Size(size) {
#if defined(_WIN32)
        SYSTEM_INFO si;
        GetSystemInfo(&si);
        const std::size_t page = si.dwPageSize;
#else
        const std::size_t page = std::size_t(sysconf(_SC_PAGESIZE));
#endif
        m_Total = (size + page - 1) / page * page + page;
#if defined(_WIN32)
        m_Base = static_cast<uint8_t*>(VirtualAlloc(nullptr, m_Total, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        DWORD old;
        VirtualProtect(m_Base + m_Total - page, page, PAGE_NOACCESS, &old);
#else
        m_Base = static_cast<uint8_t*>(mmap(nullptr, m_Total, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
        mprotect(m_Base + m_Total - page, page, PROT_NONE);
#endif
        m_Data = m_Base + m_Total - page - size;
    }
    GuardedBuffer(const Bytes& v) : GuardedBuffer(v.size()) { if (!v.empty()) std::memcpy(m_Data, v.data(), v.size()); }
    ~GuardedBuffer() {
#if defined(_WIN32)
        VirtualFree(m_Base, 0, MEM_RELEASE);
#else
        munmap(m_Base, m_Total);
#endif
    }
    GuardedBuffer(const GuardedBuffer&) = delete;
    GuardedBuffer& operator=(const GuardedBuffer&) = delete;

    uint8_t*                 data()       { return m_Data; }
    std::size_t              size() const { return m_Size; }
    std::span<const uint8_t> span() const { return { m_Data, m_Size }; }
    bool Equals(const Bytes& v) const { return v.size() == m_Size && (m_Size == 0 || std::memcmp(m_Data, v.data(), m_Size) == 0); }

private:
    uint8_t*    m_Base  = nullptr;
    uint8_t*    m_Data  = nullptr;
    std::size_t m_Size  = 0;
    std::size_t m_Total = 0;
};

// Распаковка блока, у которого и вход, и выход упираются в недоступную страницу.
bool GuardedDecode(const Bytes& block, const Bytes& expected) {
    GuardedBuffer in(block), out(expected.size());
    return Lz4::DecompressBlock(in.data(), in.size(), out.data(), out.size()) && out.Equals(expected);
}

Bytes ReadFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return Bytes((std::istreambuf_iterator<char>(f)), {});
}

Bytes Block(const Bytes& src, CompressionLevel level) {
    Bytes out(Lz4::CompressBound(src.size()));
    out.resize(Lz4::CompressBlock(src.data(), src.size(), out.data(), out.size(), level));
    return out;
}

bool BlockRoundTrip(const Bytes& src, CompressionLevel level) {
    const Bytes b = Block(src, level);
    return !b.empty() && GuardedDecode(b, src);
}

bool FrameRoundTrip(const Bytes& src, CompressionLevel level) {
    Bytes back;
    return Lz4::Decompress(Lz4::Compress(src, level), back) && back == src;
}

// Разбор нашего блока по последовательностям: правила формата LZ4 (их проверяет
// эталонный декодер). n - размер распакованного.
bool FollowsBlockRules(const Bytes& b, std::size_t n) {
    std::size_t ip = 0, op = 0, lastMatchStart = 0, lastMatchEnd = 0;
    bool anyMatch = false;
    auto len = [&](std::size_t l) {
        if (l != 15) return l;
        uint8_t x;
        do { x = b[ip++]; l += x; } while (x == 255);
        return l;
    };
    for (;;) {
        const uint8_t token = b[ip++];
        const std::size_t lit = len(token >> 4);
        ip += lit; op += lit;
        if (ip == b.size()) break;
        const std::size_t offset = b[ip] | (b[ip + 1] << 8);
        ip += 2;
        const std::size_t ml = len(token & 15) + 4;
        if (offset == 0 || offset > op) return false;
        anyMatch = true; lastMatchStart = op; op += ml; lastMatchEnd = op;
    }
    if (op != n) return false;
    if (!anyMatch) return true;
    return lastMatchEnd + 5 <= n && lastMatchStart + 12 <= n;
}

Bytes Random(std::size_t n, uint32_t seed) {
    std::mt19937 rng(seed);
    Bytes v(n);
    for (auto& b : v) b = uint8_t(rng());
    return v;
}

} // namespace

void RunCompressionTests() {
    Test::Suite s("Compression");

    // ---------- xxHash32: опубликованные значения ----------
    CHECK(XxHash32::Compute("", 0) == 0x02CC5D05u);
    CHECK(XxHash32::Compute("Nobody inspects the spammish repetition", 39) == 0xE2293B2Fu);
    CHECK(XxHash32::Compute("abc", 3, 1) != XxHash32::Compute("abc", 3, 0));

#if defined(FIRE2D_TEST_LZ4_DIR)
    const std::string dir = FIRE2D_TEST_LZ4_DIR;
    const Bytes sample = ReadFile(dir + "/sample.bin");
    CHECK(sample.size() == 77000);

    // ---------- эталонные блоки (библиотека LZ4) -> наш декодер ----------
    for (const char* name : { "/sample.default.block", "/sample.hc12.block" }) {
        CHECK_MSG(GuardedDecode(ReadFile(dir + name), sample), name);
    }

    // ---------- эталонные кадры (python-lz4) -> наш декодер ----------
    for (const char* name : { "/sample.linked64k.lz4", "/sample.indep-nosize.lz4" }) {
        Bytes out;
        std::string err;
        const GuardedBuffer frame(ReadFile(dir + name));
        const bool ok = Lz4::Decompress(frame.span(), out, &err);
        CHECK_MSG(ok && out == sample, name);
        if (!ok) CHECK_MSG(false, err.c_str());
    }
    {
        Bytes out;
        Bytes expected(sample.begin(), sample.begin() + 30000);
        for (char c : std::string("tail")) expected.push_back(uint8_t(c));
        CHECK_MSG(Lz4::Decompress(ReadFile(dir + "/concat.lz4"), out) && out == expected,
                  "concatenated frames + skippable frames");
    }

    // ---------- наш выход: правила формата + степень сжатия против HC12 ----------
    {
        const std::size_t hc12 = ReadFile(dir + "/sample.hc12.block").size();
        const std::size_t def  = ReadFile(dir + "/sample.default.block").size();
        const Bytes fast = Block(sample, CompressionLevel::Fast);
        const Bytes high = Block(sample, CompressionLevel::High);
        const Bytes max  = Block(sample, CompressionLevel::Max);
        CHECK(FollowsBlockRules(fast, sample.size()));
        CHECK(FollowsBlockRules(high, sample.size()));
        CHECK(FollowsBlockRules(max, sample.size()));
        CHECK_MSG(fast.size() <= def, "Fast is not worse than LZ4 default");
        CHECK_MSG(double(high.size()) <= double(hc12) * 1.02, "High within 2% of LZ4 HC12");
        CHECK_MSG(double(max.size()) <= double(hc12) * 1.01, "Max within 1% of LZ4 HC12");
        CHECK(max.size() <= high.size() && high.size() < fast.size());
    }
#endif

    // ---------- круговые проверки: краевые размеры и данные ----------
    {
        std::vector<Bytes> cases;
        for (std::size_t n : { 0, 1, 4, 11, 12, 13, 14, 16, 17, 20, 64 }) cases.push_back(Random(n, uint32_t(n)));
        for (std::size_t n : { 13, 64, 1000 }) cases.push_back(Bytes(n, 'a'));
        cases.push_back(Bytes(70000, 0));                              // длинные совпадения, продолжения длины
        cases.push_back(Random(100000, 5));                            // несжимаемое
        for (std::size_t period : { 1, 2, 3, 5, 7, 8, 9, 15, 16, 17, 31 }) {   // перекрывающиеся копии
            Bytes v(5000);
            for (std::size_t i = 0; i < v.size(); ++i) v[i] = uint8_t((i % period) * 37 + 1);
            cases.push_back(v);
        }
        // Повтор в самом хвосте (последние 4..16 байт копируют начало): совпадение там
        // запрещено правилами блока (последние 5 байт - литералы, последнее совпадение
        // начинается не ближе 12 байт к концу) - только литералы.
        for (std::size_t tail = 4; tail <= 16; ++tail) {
            Bytes v = Random(300, uint32_t(100 + tail));
            v.insert(v.end(), v.begin() + 100, v.begin() + 100 + std::ptrdiff_t(tail));
            cases.push_back(v);
        }
        {   // повтор дальше окна 64 КБ: совпадение недопустимо, должно уйти литералами
            Bytes v = Random(4000, 11), mid = Random(70000, 12);
            v.insert(v.end(), mid.begin(), mid.end());
            v.insert(v.end(), v.begin(), v.begin() + 4000);
            cases.push_back(v);
        }
        int ok = 0, total = 0;
        for (const Bytes& c : cases)
            for (CompressionLevel l : { CompressionLevel::Fast, CompressionLevel::High, CompressionLevel::Max }) {
                total += 2;
                ok += BlockRoundTrip(c, l);
                ok += FrameRoundTrip(c, l);
                const Bytes b = Block(c, l);
                if (!FollowsBlockRules(b, c.size())) CHECK_MSG(false, "block rules");
            }
        CHECK_MSG(ok == total, "round trip: every size, period and level");
    }

    // ---------- кадр: заголовок, несжимаемое, IsFrame ----------
    {
        const Bytes empty = Lz4::Compress(Bytes{});
        CHECK(empty.size() == 23);                                     // магия + FLG/BD + размер + HC + EndMark + сумма
        CHECK(Lz4::IsFrame(empty) && empty[4] == 0x6C && empty[5] == 0x70);
        CHECK(!Lz4::IsFrame(Bytes{ 1, 2, 3, 4, 5 }));
        const Bytes noise = Random(50000, 3);
        const Bytes f = Lz4::Compress(noise);
        CHECK_MSG(f.size() == noise.size() + 27, "incompressible data goes as a stored block");
        Bytes out;
        CHECK(Lz4::Decompress(f, out) && out == noise);
        const Bytes big = Random(9u << 20, 4);                         // 3 блока по 4 МБ
        CHECK(FrameRoundTrip(big, CompressionLevel::Fast));
    }

    // ---------- блок: место, точный размер ----------
    {
        const Bytes src(1000, 'z');
        Bytes small(5);
        CHECK(Lz4::CompressBlock(src.data(), src.size(), small.data(), small.size()) == 0);
        CHECK(Lz4::CompressBound(Lz4::kMaxBlockInput + 1) == 0);
        const Bytes b = Block(src, CompressionLevel::Fast);
        Bytes out(1001);
        CHECK_MSG(!Lz4::DecompressBlock(b.data(), b.size(), out.data(), 999), "too small dst is an error");
        CHECK_MSG(!Lz4::DecompressBlock(b.data(), b.size(), out.data(), 1001), "wrong size is an error");
        CHECK(Lz4::DecompressBlock(b.data(), b.size(), out.data(), 1000));
    }

    // ---------- порча: ошибка, а не падение и не "успех с мусором" ----------
    {
        Bytes text;
        for (int i = 0; i < 3000; ++i) for (char c : std::string("frame corruption test ")) text.push_back(uint8_t(c + i % 7));
        const Bytes frame = Lz4::Compress(text, CompressionLevel::High);
        Bytes out;
        std::string err;
        CHECK(!Lz4::Decompress(Bytes{ 'P', 'K', 3, 4, 0, 0 }, out, &err) && err.find("magic") != std::string::npos);
        int wrong = 0;
        for (std::size_t n = 0; n < frame.size(); n += (n < 64 ? 1 : 97)) {
            const Bytes cut(frame.begin(), frame.begin() + std::ptrdiff_t(n));
            if (Lz4::Decompress(cut, out)) ++wrong;
        }
        CHECK_MSG(wrong == 0, "every truncation is an error");
        std::mt19937 rng(9);
        for (int i = 0; i < 400; ++i) {
            Bytes bad = frame;
            bad[rng() % bad.size()] ^= uint8_t(1u << (rng() % 8));
            if (Lz4::Decompress(bad, out) && out != text) ++wrong;
        }
        CHECK_MSG(wrong == 0, "bit flips never decode to wrong data (checksums)");
        Bytes hc = frame;
        hc[14] ^= 0x01;                                                // байт суммы заголовка (магия 4 + FLG/BD 2 + размер 8)
        CHECK(!Lz4::Decompress(hc, out, &err) && err.find("header checksum") != std::string::npos);
        Bytes dict = frame;
        dict[4] |= 0x01;                                               // флаг DictID
        CHECK(!Lz4::Decompress(dict, out, &err) && err.find("dictionary") != std::string::npos);

        const Bytes block = Block(text, CompressionLevel::Fast);
        for (int i = 0; i < 2000; ++i) {                               // мусорные блоки: не выйти за буферы
            Bytes bad = block;
            for (int k = 0; k < 4; ++k) bad[rng() % bad.size()] = uint8_t(rng());
            if (i % 2) bad.resize(rng() % bad.size());                 // и обрезанные
            GuardedBuffer in(bad), o(text.size());
            Lz4::DecompressBlock(in.data(), in.size(), o.data(), o.size());
        }
        CHECK(Lz4::DecompressBlock(block.data(), block.size(), out.data(), 0) == false);
    }

    // ---------- .fpck: LZ4-запись читается FpckReader, порча ловится ----------
    {
        const std::string payload(5000, 'q');
        const Bytes raw(payload.begin(), payload.end());
        const Bytes packed = Block(raw, CompressionLevel::Max);
        const std::string name = "Fonts/X";

        FpckHeader h{};
        std::memcpy(h.magic, kFpckBinaryMagic, 4);
        h.version          = kFpckBinaryVersion;
        h.entryCount       = 1;
        h.stringPoolOffset = sizeof(FpckHeader) + sizeof(FpckEntry);
        h.stringPoolSize   = uint32_t(name.size());
        FpckEntry e{};
        e.nameLen        = uint16_t(name.size());
        e.codec          = FpckCodec::Lz4;
        e.crc32          = Crc32::Compute(raw.data(), raw.size());
        e.rawSize        = uint32_t(raw.size());
        e.dataOffset     = h.stringPoolOffset + h.stringPoolSize;
        e.compressedSize = uint32_t(packed.size());

        Bytes blob(sizeof h + sizeof e);
        std::memcpy(blob.data(), &h, sizeof h);
        std::memcpy(blob.data() + sizeof h, &e, sizeof e);
        blob.insert(blob.end(), name.begin(), name.end());
        blob.insert(blob.end(), packed.begin(), packed.end());

        FpckReader r;
        Bytes out;
        CHECK(r.Open(blob) && r.ReadByName(name, out) && out == raw);
        blob[blob.size() - 3] ^= 0x40;                                 // порча сжатых данных
        FpckReader r2;
        CHECK_MSG(r2.Open(blob) && !r2.ReadByName(name, out), "corrupted LZ4 entry is rejected");
    }
}
