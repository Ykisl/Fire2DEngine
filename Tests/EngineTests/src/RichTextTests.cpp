// RichText::ParseStyledText (tags, LIFO, invalid passthrough) + DecodeUtf8Char.
// Pure-cpu parsers, много edge-cases, было ноль покрытия.
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/UI/Text/RichText.h>
#include <Fire2D/UI/Text/Utf8.h>
#include <Fire2D/Graphics/Color.h>
#include <vector>
#include <string_view>

using namespace Fire2D;
using Fire2D::UI::StyledLine;

namespace {
std::vector<StyledLine> Parse(std::string_view t, bool rich, float size = 32.0f) {
    std::vector<StyledLine> out;
    UI::ParseStyledText(t, Color::White(), size, rich, out);
    return out;
}
}

void RunRichTextTests() {
    Test::Suite s("RichText");

    // ---------- plain ----------
    {
        auto ls = Parse("AB", false);
        CHECK(ls.size() == 1 && ls[0].chars.size() == 2);
        CHECK(ls[0].chars[0].codepoint == 'A' && ls[0].chars[1].codepoint == 'B');
        CHECK(!ls[0].chars[0].bold && !ls[0].chars[0].italic);
        CHECK_NEAR(ls[0].chars[0].fontSize, 32.0, 1e-6);
    }
    // ---------- <b> depth ----------
    {
        auto ls = Parse("<b>X</b>Y", true);
        CHECK(ls[0].chars.size() == 2);
        CHECK(ls[0].chars[0].codepoint == 'X' && ls[0].chars[0].bold);
        CHECK(ls[0].chars[1].codepoint == 'Y' && !ls[0].chars[1].bold);
    }
    // ---------- <color> LIFO ----------
    {
        auto ls = Parse("<color=#FF0000>R</color>G", true);
        CHECK(ls[0].chars.size() == 2);
        CHECK_NEAR(ls[0].chars[0].color.r, 1.0, 1e-6);   // R red
        CHECK_NEAR(ls[0].chars[0].color.g, 0.0, 1e-6);
        CHECK_NEAR(ls[0].chars[1].color.r, 1.0, 1e-6);   // G back to white
        CHECK_NEAR(ls[0].chars[1].color.g, 1.0, 1e-6);
    }
    // ---------- <size> absolute + line maxFontSize ----------
    {
        auto ls = Parse("<size=48>A</size>", true);
        CHECK_NEAR(ls[0].chars[0].fontSize, 48.0, 1e-6);
        CHECK_NEAR(ls[0].maxFontSize, 48.0, 1e-6);
    }
    // ---------- <br> and \n new lines ----------
    {
        auto ls = Parse("A<br>B", true);
        CHECK(ls.size() == 2 && ls[0].chars.size() == 1 && ls[1].chars.size() == 1);
        auto ls2 = Parse("A\nB", true);
        CHECK(ls2.size() == 2);
    }
    // ---------- invalid tag passthrough ----------
    {
        auto ls = Parse("<foo>Z", true);
        // "<foo>" emitted literally then 'Z' => 6 chars: < f o o > Z
        CHECK(ls[0].chars.size() == 6);
        CHECK(ls[0].chars[0].codepoint == '<' && ls[0].chars[5].codepoint == 'Z');
    }
    // ---------- richText=false => tags literal ----------
    {
        auto ls = Parse("<b>x", false);
        CHECK(ls[0].chars.size() == 4);  // < b > x
    }

    // ============ DecodeUtf8Char ============
    {
        std::string_view a = "A";
        std::size_t i = 0;
        CHECK(UI::DecodeUtf8Char(a, i) == 0x41u && i == 1);
    }
    {
        std::string_view euro = "\xE2\x82\xAC";   // U+20AC, 3 bytes
        std::size_t i = 0;
        CHECK(UI::DecodeUtf8Char(euro, i) == 0x20ACu && i == 3);
    }
    {
        std::string_view emoji = "\xF0\x9F\x98\x80"; // U+1F600, 4 bytes
        std::size_t i = 0;
        CHECK(UI::DecodeUtf8Char(emoji, i) == 0x1F600u && i == 4);
    }
    {
        std::string_view lone = "\x80";   // lone continuation -> '?'
        std::size_t i = 0;
        CHECK(UI::DecodeUtf8Char(lone, i) == (uint32_t)'?' && i == 1);
    }
    {
        std::string_view empty = "X";
        std::size_t i = 1;                // i >= size -> 0 sentinel
        CHECK(UI::DecodeUtf8Char(empty, i) == 0u);
    }
}
