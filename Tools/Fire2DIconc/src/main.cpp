// Fire2DIconc - offline кукер иконок. Один source PNG → платформенные
// артефакты (выбор по присутствующим --out флагам):
//
//   --window-icon <out.fico>  плотный F2DI-блоб top-down RGBA8 (16/32/48) для
//                             рантайм glfwSetWindowIcon.
//   --emit-cpp <out.cpp>      тот же блоб как C++ байт-массив (engine-default /
//                             project EMBED). Символ через --symbol.
//   --ico <out.ico>           Windows exe-иконка: PNG-in-ICO для всех размеров
//                             (Win7+). --rc <out.rc> пишет ресурс на этот .ico.
//   --favicon <out.png>       web favicon (по умолчанию 32px).
//
// Resize: вписывает source в квадрат целевого размера С СОХРАНЕНИЕМ АСПЕКТА
// (центрируется на прозрачном фоне - непрямоугольная иконка не искажается).
// Фильтр по направлению масштабирования: апскейл → nearest (чётко, без мыла -
// pixel-art не замыливается), даунскейл → area-average alpha-weighted (без
// алиасинга и тёмных ореолов по краям). stb_image_resize в vendored-дереве
// нет - фильтры свои. Иконку НЕ premultiply (компоновщик ОС ждёт straight alpha).
//
// CLI:
//   Fire2DIconc --input <png> [--window-icon o.fico] [--emit-cpp o.cpp]
//               [--symbol id] [--ico o.ico] [--rc o.rc] [--favicon o.png]
//               [--sizes 16,32,48,256] [--verbose]

#include "Fire2D/IO/Icon/IconHeader.h"
#include "Fire2D/IO/Icon/IconImageEntry.h"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include "Fire2D/IO/Image/PngDecode.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

namespace {

struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;   // top-down RGBA8
};

struct CliArgs {
    fs::path input;
    fs::path outFico, outCpp, outIco, outRc, outFavicon;
    std::string symbol = "Default";
    std::vector<int> sizes = { 16, 32, 48, 256 };
    int faviconSize = 32;
    bool reg = false;     // --register: .cpp авто-регистрирует blob как override
    bool verbose = false;
};

void PrintUsage() {
    std::cerr <<
        "Fire2DIconc - cook one PNG into platform icon artifacts\n\n"
        "Usage:\n"
        "  Fire2DIconc --input <png>\n"
        "    [--window-icon <o.fico>]  runtime F2DI blob (RGBA8, glfwSetWindowIcon)\n"
        "    [--emit-cpp <o.cpp>]      runtime blob as C++ byte array\n"
        "    [--symbol <id>]           C symbol stem for --emit-cpp (default Default)\n"
        "    [--register]              --emit-cpp .cpp auto-registers blob as override\n"
        "    [--ico <o.ico>]           Windows .exe icon (PNG-in-ICO, Win7+)\n"
        "    [--rc  <o.rc>]            resource referencing the .ico (needs --ico)\n"
        "    [--favicon <o.png>]       web favicon (32px)\n"
        "    [--sizes 16,32,48,256]    size set (default)\n"
        "    [--verbose] [--help|-h]\n";
}

bool ParseSizes(const std::string& s, std::vector<int>& out) {
    out.clear();
    std::stringstream ss(s);
    std::string tok;
    while (std::getline(ss, tok, ',')) {
        if (tok.empty()) continue;
        const int v = std::atoi(tok.c_str());
        if (v <= 0 || v > 1024) return false;
        out.push_back(v);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return !out.empty();
}

bool ParseCli(int argc, char** argv, CliArgs& a) {
    for (int i = 1; i < argc; ++i) {
        std::string_view k = argv[i];
        auto next = [&](const char* what) -> const char* {
            if (i + 1 >= argc) { std::cerr << "Missing " << what << "\n"; return nullptr; }
            return argv[++i];
        };
        if      (k == "--input")       { auto v = next("input");   if (!v) return false; a.input = v; }
        else if (k == "--window-icon") { auto v = next("fico");    if (!v) return false; a.outFico = v; }
        else if (k == "--emit-cpp")    { auto v = next("cpp");     if (!v) return false; a.outCpp = v; }
        else if (k == "--symbol")      { auto v = next("symbol");  if (!v) return false; a.symbol = v; }
        else if (k == "--ico")         { auto v = next("ico");     if (!v) return false; a.outIco = v; }
        else if (k == "--rc")          { auto v = next("rc");      if (!v) return false; a.outRc = v; }
        else if (k == "--favicon")     { auto v = next("favicon"); if (!v) return false; a.outFavicon = v; }
        else if (k == "--sizes")       { auto v = next("sizes");   if (!v) return false;
                                         if (!ParseSizes(v, a.sizes)) { std::cerr << "bad --sizes\n"; return false; } }
        else if (k == "--register")    { a.reg = true; }
        else if (k == "--verbose" || k == "-v") { a.verbose = true; }
        else if (k == "--help"    || k == "-h") { PrintUsage(); return false; }
        else { std::cerr << "Unknown arg: " << k << "\n"; PrintUsage(); return false; }
    }
    if (a.input.empty()) { std::cerr << "--input required\n"; PrintUsage(); return false; }
    if (!a.outRc.empty() && a.outIco.empty()) { std::cerr << "--rc requires --ico\n"; return false; }
    return true;
}

// Area-average resize, alpha-weighted (RGB усредняется по покрытию*alpha,
// alpha - по покрытию). Корректно для краёв иконки (нет тёмных ореолов).
Image Resize(const Image& s, int dw, int dh) {
    Image d; d.w = dw; d.h = dh; d.rgba.assign((size_t)dw * dh * 4, 0);
    if (s.w <= 0 || s.h <= 0) return d;
    for (int y = 0; y < dh; ++y) {
        const float sy0 = (float)y * s.h / dh, sy1 = (float)(y + 1) * s.h / dh;
        const int iy0 = std::max(0, (int)std::floor(sy0));
        const int iy1 = std::min(s.h, (int)std::ceil(sy1));
        for (int x = 0; x < dw; ++x) {
            const float sx0 = (float)x * s.w / dw, sx1 = (float)(x + 1) * s.w / dw;
            const int ix0 = std::max(0, (int)std::floor(sx0));
            const int ix1 = std::min(s.w, (int)std::ceil(sx1));
            double ar = 0, ag = 0, ab = 0, aa = 0, wsum = 0;
            for (int sy = iy0; sy < iy1; ++sy) {
                const float cy = std::min((float)sy + 1, sy1) - std::max((float)sy, sy0);
                if (cy <= 0) continue;
                for (int sx = ix0; sx < ix1; ++sx) {
                    const float cx = std::min((float)sx + 1, sx1) - std::max((float)sx, sx0);
                    if (cx <= 0) continue;
                    const double wgt = (double)cx * cy;
                    const uint8_t* p = &s.rgba[((size_t)sy * s.w + sx) * 4];
                    const double al = p[3] / 255.0;
                    ar += p[0] * al * wgt; ag += p[1] * al * wgt; ab += p[2] * al * wgt;
                    aa += al * wgt; wsum += wgt;
                }
            }
            uint8_t* o = &d.rgba[((size_t)y * dw + x) * 4];
            auto cl = [](double v) -> uint8_t { return (uint8_t)std::clamp(v + 0.5, 0.0, 255.0); };
            if (aa > 1e-9) { o[0] = cl(ar / aa); o[1] = cl(ag / aa); o[2] = cl(ab / aa); }
            o[3] = (wsum > 1e-9) ? cl(aa / wsum * 255.0) : 0;
        }
    }
    return d;
}

// Nearest-neighbour - для апскейла мелких/pixel-art иконок: пиксели остаются
// чёткими прямоугольниками, без интерполяционного мыла.
Image ResizeNearest(const Image& s, int dw, int dh) {
    Image d; d.w = dw; d.h = dh; d.rgba.assign((size_t)dw * dh * 4, 0);
    if (s.w <= 0 || s.h <= 0) return d;
    for (int y = 0; y < dh; ++y) {
        const int sy = std::min(s.h - 1, (int)(((double)y + 0.5) * s.h / dh));
        for (int x = 0; x < dw; ++x) {
            const int sx = std::min(s.w - 1, (int)(((double)x + 0.5) * s.w / dw));
            std::memcpy(&d.rgba[((size_t)y * dw + x) * 4],
                        &s.rgba[((size_t)sy * s.w + sx) * 4], 4);
        }
    }
    return d;
}

// Вписать source в target×target с СОХРАНЕНИЕМ АСПЕКТА и отцентрировать на
// прозрачном квадрате (letterbox/pillarbox прозрачностью). Фильтр выбирается
// по направлению: апскейл → nearest (чётко), даунскейл → area-average.
Image FitOnCanvas(const Image& src, int target) {
    Image canvas; canvas.w = target; canvas.h = target;
    canvas.rgba.assign((size_t)target * target * 4, 0);   // прозрачный фон
    if (src.w <= 0 || src.h <= 0) return canvas;

    const double scale = std::min((double)target / src.w, (double)target / src.h);
    const int fitW = std::clamp((int)std::lround(src.w * scale), 1, target);
    const int fitH = std::clamp((int)std::lround(src.h * scale), 1, target);

    const bool upscaling = (fitW >= src.w && fitH >= src.h);
    const Image fit = upscaling ? ResizeNearest(src, fitW, fitH)
                                : Resize(src, fitW, fitH);

    const int ox = (target - fitW) / 2;   // центрируем
    const int oy = (target - fitH) / 2;
    for (int y = 0; y < fitH; ++y) {
        std::memcpy(&canvas.rgba[((size_t)(oy + y) * target + ox) * 4],
                    &fit.rgba[((size_t)y * fitW) * 4],
                    (size_t)fitW * 4);
    }
    return canvas;
}

std::vector<uint8_t> EncodePngMem(const Image& img) {
    int len = 0;
    unsigned char* p = stbi_write_png_to_mem(
        img.rgba.data(), img.w * 4, img.w, img.h, 4, &len);
    std::vector<uint8_t> out;
    if (p) { out.assign(p, p + len); STBIW_FREE(p); }
    return out;
}

// F2DI runtime-блоб: IconHeader + IconImageEntry[N] + конкатенированный RGBA8.
std::vector<uint8_t> BuildFico(const std::vector<Image>& imgs) {
    using namespace Fire2D::IO;
    const uint16_t n = (uint16_t)imgs.size();
    const size_t entriesOff = sizeof(IconHeader);
    const size_t dataStart  = entriesOff + (size_t)n * sizeof(IconImageEntry);

    size_t total = dataStart;
    for (const auto& im : imgs) total += (size_t)im.w * im.h * 4;

    std::vector<uint8_t> blob(total, 0);
    IconHeader h{};
    std::memcpy(h.magic, kIconBinaryMagic, 4);
    h.version = kIconBinaryVersion; h.count = n; h.reserved = 0;
    std::memcpy(blob.data(), &h, sizeof(h));

    size_t cursor = dataStart;
    for (uint16_t i = 0; i < n; ++i) {
        IconImageEntry e{};
        e.width = (uint16_t)imgs[i].w; e.height = (uint16_t)imgs[i].h;
        e.dataOffset = (uint32_t)cursor;
        std::memcpy(blob.data() + entriesOff + (size_t)i * sizeof(IconImageEntry),
                    &e, sizeof(e));
        std::memcpy(blob.data() + cursor, imgs[i].rgba.data(),
                    (size_t)imgs[i].w * imgs[i].h * 4);
        cursor += (size_t)imgs[i].w * imgs[i].h * 4;
    }
    return blob;
}

// Windows .ico: ICONDIR(6) + ICONDIRENTRY(16)*N + PNG-payloads (Win7+ читает
// PNG для любого размера → не нужен fiddly BGRA/bottom-up/AND-mask DIB).
std::vector<uint8_t> BuildIco(const std::vector<Image>& imgs) {
    struct Entry { Image img; std::vector<uint8_t> png; };
    std::vector<Entry> es;
    for (const auto& im : imgs) es.push_back({ im, EncodePngMem(im) });

    auto put16 = [](std::vector<uint8_t>& v, uint16_t x) { v.push_back(x & 0xFF); v.push_back((x >> 8) & 0xFF); };
    auto put32 = [](std::vector<uint8_t>& v, uint32_t x) { for (int i = 0; i < 4; ++i) v.push_back((x >> (8 * i)) & 0xFF); };

    const uint16_t n = (uint16_t)es.size();
    uint32_t offset = 6u + 16u * n;                 // payloads начинаются после dir+entries

    std::vector<uint8_t> out;
    put16(out, 0); put16(out, 1); put16(out, n);    // reserved=0, type=1(icon), count
    for (const auto& e : es) {
        const int w = e.img.w, h = e.img.h;
        out.push_back(w >= 256 ? 0 : (uint8_t)w);   // bWidth (0 = 256)
        out.push_back(h >= 256 ? 0 : (uint8_t)h);   // bHeight
        out.push_back(0);                            // bColorCount
        out.push_back(0);                            // bReserved
        put16(out, 1);                               // wPlanes
        put16(out, 32);                              // wBitCount
        put32(out, (uint32_t)e.png.size());          // dwBytesInRes
        put32(out, offset);                          // dwImageOffset
        offset += (uint32_t)e.png.size();
    }
    for (const auto& e : es) out.insert(out.end(), e.png.begin(), e.png.end());
    return out;
}

std::string EmitCpp(const std::vector<uint8_t>& blob, const std::string& sym, bool reg) {
    std::ostringstream o;
    o << "// Generated by Fire2DIconc - do not edit. Runtime window-icon blob (F2DI).\n";
    o << "#include <cstddef>\n#include <cstdint>\n\n";
    o << "namespace Fire2D::Platform {\n\n";
    o << "extern const std::uint8_t kIcon_" << sym << "[] = {\n";
    char buf[8];
    for (size_t i = 0; i < blob.size(); ++i) {
        if (i % 16 == 0) o << "    ";
        std::snprintf(buf, sizeof(buf), "0x%02x,", blob[i]);
        o << buf;
        if (i % 16 == 15) o << "\n";
    }
    if (blob.size() % 16 != 0) o << "\n";
    o << "};\n";
    o << "extern const std::size_t kIcon_" << sym << "_Size = sizeof(kIcon_" << sym << ");\n";
    if (reg) {
        // Авто-регистрация: static-init вызывает engine'овый
        // SetWindowIconOverride ДО main → Window подхватит этот blob вместо
        // дефолта. Этот .cpp линкуется ПРЯМО в exe (не статик-либа) →
        // инициализатор не дропается, в отличие от registry в архиве.
        o << "\nvoid SetWindowIconOverride(const std::uint8_t* blob, std::size_t size);\n";
        o << "namespace {\n";
        o << "    const int kIconAutoReg_" << sym << " =\n";
        o << "        (Fire2D::Platform::SetWindowIconOverride(kIcon_" << sym
          << ", kIcon_" << sym << "_Size), 0);\n";
        o << "}\n";
    }
    o << "\n} // namespace Fire2D::Platform\n";
    return o.str();
}

std::string EmitRc(const fs::path& icoPath) {
    // .rc ссылается на .ico по basename (windres ищет в том же каталоге, что
    // и .rc - CMake-хелпер кладёт их рядом). Lowest resource id = иконка exe.
    return "IDI_ICON1 ICON \"" + icoPath.filename().generic_string() + "\"\n";
}

bool WriteBin(const fs::path& p, const std::vector<uint8_t>& d) {
    if (!p.parent_path().empty()) fs::create_directories(p.parent_path());
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    if (!d.empty()) f.write((const char*)d.data(), (std::streamsize)d.size());
    return f.good();
}

bool WriteText(const fs::path& p, const std::string& s) {
    if (!p.parent_path().empty()) fs::create_directories(p.parent_path());
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(s.data(), (std::streamsize)s.size());
    return f.good();
}

} // namespace

int main(int argc, char** argv) {
    CliArgs a;
    if (!ParseCli(argc, argv, a)) return 1;

    // Read + decode source.
    std::ifstream f(a.input, std::ios::binary | std::ios::ate);
    if (!f) { std::cerr << "Fire2DIconc: cannot open " << a.input << "\n"; return 1; }
    const auto sz = f.tellg(); f.seekg(0);
    std::vector<uint8_t> bytes((size_t)sz);
    if (sz > 0) f.read((char*)bytes.data(), sz);

    auto dec = Fire2D::IO::DecodePng(bytes.data(), bytes.size());
    if (!dec.ok()) {
        std::cerr << "Fire2DIconc: decode failed for " << a.input << ": "
                  << (dec.error ? dec.error : "?") << "\n";
        return 1;
    }
    Image src; src.w = (int)dec.width; src.h = (int)dec.height; src.rgba = std::move(dec.rgba);
    if (a.verbose) std::cout << "Fire2DIconc: source " << src.w << "x" << src.h << "\n";

    // Resize cache по размеру.
    auto sizedImage = [&](int s) -> Image {
        if (s == src.w && s == src.h) return src;
        Image r = FitOnCanvas(src, s);
        if (a.verbose) std::cout << "  fit -> " << s << "x" << s
                                 << " (aspect-preserved)\n";
        return r;
    };

    // --- Runtime F2DI blob (window icon / emit-cpp): только <=64 (GLFW сам
    //     выбирает; 256 в lib раздувало бы exe).
    if (!a.outFico.empty() || !a.outCpp.empty()) {
        std::vector<Image> rt;
        for (int s : a.sizes) if (s <= 64) rt.push_back(sizedImage(s));
        if (rt.empty()) rt.push_back(sizedImage(32));
        const auto blob = BuildFico(rt);
        if (!a.outFico.empty()) {
            if (!WriteBin(a.outFico, blob)) { std::cerr << "write " << a.outFico << " failed\n"; return 1; }
            std::cout << "Fire2DIconc: " << a.outFico.filename() << " (" << blob.size() << " B, "
                      << rt.size() << " sizes)\n";
        }
        if (!a.outCpp.empty()) {
            if (!WriteText(a.outCpp, EmitCpp(blob, a.symbol, a.reg))) { std::cerr << "write " << a.outCpp << " failed\n"; return 1; }
            std::cout << "Fire2DIconc: " << a.outCpp.filename() << " (symbol kIcon_" << a.symbol << ")\n";
        }
    }

    // --- Windows .ico (+ optional .rc).
    if (!a.outIco.empty()) {
        std::vector<Image> ic;
        for (int s : a.sizes) ic.push_back(sizedImage(s));
        const auto ico = BuildIco(ic);
        if (!WriteBin(a.outIco, ico)) { std::cerr << "write " << a.outIco << " failed\n"; return 1; }
        std::cout << "Fire2DIconc: " << a.outIco.filename() << " (" << ico.size() << " B, "
                  << ic.size() << " sizes)\n";
        if (!a.outRc.empty()) {
            if (!WriteText(a.outRc, EmitRc(a.outIco))) { std::cerr << "write " << a.outRc << " failed\n"; return 1; }
            std::cout << "Fire2DIconc: " << a.outRc.filename() << "\n";
        }
    }

    // --- Web favicon.
    if (!a.outFavicon.empty()) {
        const Image fav = sizedImage(a.faviconSize);
        const auto png = EncodePngMem(fav);
        if (!WriteBin(a.outFavicon, png)) { std::cerr << "write " << a.outFavicon << " failed\n"; return 1; }
        std::cout << "Fire2DIconc: " << a.outFavicon.filename() << " (" << a.faviconSize << "px)\n";
    }

    return 0;
}
