#include "Fire2D/UI/Text/RichText.h"
#include "Fire2D/UI/Text/Utf8.h"

#include <cstdlib>
#include <string>
#include <string_view>

namespace Fire2D::UI {

namespace {

int HexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool ParseHexColor(std::string_view hex, Math::Vec4& out) {
    if (hex.empty()) return false;
    if (hex.size() != 3 && hex.size() != 6 && hex.size() != 8) return false;
    int v[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    for (size_t i = 0; i < hex.size(); ++i) {
        const int d = HexDigit(hex[i]);
        if (d < 0) return false;
        v[i] = d;
    }
    if (hex.size() == 3) {
        out.x = (v[0] * 17) / 255.0f;
        out.y = (v[1] * 17) / 255.0f;
        out.z = (v[2] * 17) / 255.0f;
        out.w = 1.0f;
    } else {
        out.x = (v[0] * 16 + v[1]) / 255.0f;
        out.y = (v[2] * 16 + v[3]) / 255.0f;
        out.z = (v[4] * 16 + v[5]) / 255.0f;
        out.w = hex.size() == 8 ? (v[6] * 16 + v[7]) / 255.0f : 1.0f;
    }
    return true;
}

bool StartsWith(std::string_view s, std::string_view prefix) {
    return s.size() >= prefix.size() &&
           s.substr(0, prefix.size()) == prefix;
}

} // namespace

void ParseStyledText(std::string_view src,
                     Math::Vec4 defaultColor, float defaultSize, bool richText,
                     std::vector<StyledLine>& outLines)
{
    Math::Vec4 curColor  = defaultColor;
    float      curSize   = defaultSize;
    int        boldDepth = 0;
    int        italDepth = 0;

    std::vector<Math::Vec4> colorStack;
    std::vector<float>      sizeStack;

    outLines.clear();
    outLines.emplace_back();
    outLines.back().maxFontSize = curSize;

    auto pushChar = [&](std::uint32_t cp) {
        auto& line = outLines.back();
        line.chars.push_back({ cp, curColor, curSize, boldDepth > 0, italDepth > 0 });
        if (curSize > line.maxFontSize) line.maxFontSize = curSize;
    };
    auto newLine = [&]() {
        outLines.emplace_back();
        outLines.back().maxFontSize = curSize;
    };

    for (size_t i = 0; i < src.size(); ) {
        const char c = src[i];

        if (c == '\n') { newLine(); ++i; continue; }

        if (richText && c == '<') {
            const size_t end = src.find('>', i + 1);
            if (end != std::string_view::npos && end - i <= 64) {
                const std::string_view tag = src.substr(i + 1, end - i - 1);

                bool handled = true;
                if (tag == "br") {
                    newLine();
                } else if (StartsWith(tag, "color=#")) {
                    Math::Vec4 cc;
                    if (ParseHexColor(tag.substr(7), cc)) {
                        colorStack.push_back(curColor);
                        curColor = cc;
                    } else {
                        handled = false;
                    }
                } else if (tag == "/color") {
                    if (!colorStack.empty()) {
                        curColor = colorStack.back();
                        colorStack.pop_back();
                    }
                } else if (StartsWith(tag, "size=")) {
                    const std::string_view num = tag.substr(5);
                    if (num.empty()) {
                        handled = false;
                    } else {
                        const char sign = num[0];
                        float val = (float)std::atof(std::string(num).c_str());
                        if (sign == '+' || sign == '-') {
                            val = curSize + val;
                        }
                        if (val > 0.0f) {
                            sizeStack.push_back(curSize);
                            curSize = val;
                        } else {
                            handled = false;
                        }
                    }
                } else if (tag == "/size") {
                    if (!sizeStack.empty()) {
                        curSize = sizeStack.back();
                        sizeStack.pop_back();
                    }
                } else if (tag == "b") {
                    ++boldDepth;
                } else if (tag == "/b") {
                    if (boldDepth > 0) --boldDepth;
                } else if (tag == "i") {
                    ++italDepth;
                } else if (tag == "/i") {
                    if (italDepth > 0) --italDepth;
                } else {
                    handled = false;
                }

                if (handled) {
                    i = end + 1;
                    continue;
                }
            }
        }

        const size_t before = i;
        const std::uint32_t cp = DecodeUtf8Char(src, i);
        if (cp == 0) break;
        if (i == before) ++i;
        pushChar(cp);
    }
}

} // namespace Fire2D::UI
