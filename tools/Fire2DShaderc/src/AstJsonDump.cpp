#include "AstJsonDump.h"

#include <cstdio>
#include <sstream>

namespace Fire2D::Shaderc {

namespace {

const char* PropTypeName(PropertyType t) {
    switch (t) {
        case PropertyType::Float:     return "Float";
        case PropertyType::Range:     return "Range";
        case PropertyType::Color:     return "Color";
        case PropertyType::Vector:    return "Vector";
        case PropertyType::Texture2D: return "Texture2D";
    }
    return "?";
}

void EmitString(std::ostringstream& o, std::string_view v) {
    o << '"';
    for (char c : v) {
        switch (c) {
            case '"':  o << "\\\""; break;
            case '\\': o << "\\\\"; break;
            case '\n': o << "\\n";  break;
            case '\r': o << "\\r";  break;
            case '\t': o << "\\t";  break;
            default:
                if ((unsigned char)c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", (unsigned)c);
                    o << buf;
                } else {
                    o << c;
                }
        }
    }
    o << '"';
}

} // namespace

std::string DumpAstJson(const ShaderAsset& asset) {
    std::ostringstream o;

    o << "{\n  \"name\": ";       EmitString(o, asset.name);       o << ",\n";
    o << "  \"sourcePath\": ";    EmitString(o, asset.sourcePath); o << ",\n";

    // --- Properties ---------------------------------------------------------
    o << "  \"properties\": [";
    for (size_t i = 0; i < asset.properties.size(); ++i) {
        const auto& p = asset.properties[i];
        if (i) o << ",";
        o << "\n    {\"name\":";
        EmitString(o, p.name);
        o << ",\"display\":";
        EmitString(o, p.displayName);
        o << ",\"type\":";
        EmitString(o, PropTypeName(p.type));
        if (p.type == PropertyType::Range) {
            o << ",\"range\":[" << p.rangeMin << "," << p.rangeMax << "]";
        }
        o << ",\"default\":";
        if (std::holds_alternative<std::monostate>(p.defaultValue.value)) {
            o << "null";
        } else if (auto* f = std::get_if<float>(&p.defaultValue.value)) {
            o << *f;
        } else if (auto* t = std::get_if<Vec4Lit>(&p.defaultValue.value)) {
            o << "[" << t->x << "," << t->y << "," << t->z << "," << t->w << "]";
        } else if (auto* s = std::get_if<std::string>(&p.defaultValue.value)) {
            EmitString(o, *s);
        }
        o << "}";
    }
    o << "\n  ],\n";

    // --- SubShaders ---------------------------------------------------------
    o << "  \"subShaders\": [";
    for (size_t i = 0; i < asset.subShaders.size(); ++i) {
        const auto& ss = asset.subShaders[i];
        if (i) o << ",";
        o << "\n    {\"tags\":{";
        bool first = true;
        for (auto& [k, v] : ss.tags) {
            if (!first) o << ",";
            first = false;
            EmitString(o, k);
            o << ":";
            EmitString(o, v);
        }
        o << "},\"passes\":[";
        for (size_t j = 0; j < ss.passes.size(); ++j) {
            const auto& p = ss.passes[j];
            if (j) o << ",";
            o << "\n      {";
            if (!p.name.empty()) {
                o << "\"name\":";
                EmitString(o, p.name);
                o << ",";
            }
            if (!p.tags.empty()) {
                o << "\"tags\":{";
                for (size_t t = 0; t < p.tags.size(); ++t) {
                    if (t) o << ",";
                    EmitString(o, p.tags[t].first);
                    o << ":";
                    EmitString(o, p.tags[t].second);
                }
                o << "},";
            }
            // blend
            o << "\"blend\":";
            if (p.state.blend.enabled) {
                o << "{\"src\":";  EmitString(o, p.state.blend.srcColor);
                o << ",\"dst\":";  EmitString(o, p.state.blend.dstColor);
                o << ",\"srcA\":"; EmitString(o, p.state.blend.srcAlpha);
                o << ",\"dstA\":"; EmitString(o, p.state.blend.dstAlpha);
                o << ",\"opColor\":"; EmitString(o, p.state.blend.opColor);
                o << ",\"opAlpha\":"; EmitString(o, p.state.blend.opAlpha);
                o << "}";
            } else {
                o << "null";
            }
            // cull
            o << ",\"cull\":";
            EmitString(o, p.state.cull.mode);
            // depth
            o << ",\"zwrite\":";
            if (p.state.depth.zwrite) {
                o << (*p.state.depth.zwrite ? "true" : "false");
            } else {
                o << "null";
            }
            o << ",\"ztest\":";
            if (p.state.depth.ztest) EmitString(o, *p.state.depth.ztest);
            else                     o << "null";
            // stencil
            o << ",\"stencil\":" << (p.state.stencil.present ? "true" : "false");
            // program
            o << ",\"program\":{\"lang\":";
            EmitString(o, p.program.language == ShaderLanguage::HLSL ? "HLSL" : "GLSL");
            o << ",\"vertex\":";   EmitString(o, p.program.vertexEntry);
            o << ",\"fragment\":"; EmitString(o, p.program.fragmentEntry);
            o << ",\"variants\":[";
            for (size_t k = 0; k < p.program.variants.size(); ++k) {
                if (k) o << ",";
                o << "[";
                for (size_t m = 0; m < p.program.variants[k].keywords.size(); ++m) {
                    if (m) o << ",";
                    EmitString(o, p.program.variants[k].keywords[m]);
                }
                o << "]";
            }
            o << "],\"sourceBytes\":" << p.program.source.size() << "}}";
        }
        o << "]}";
    }
    o << "\n  ],\n";

    // --- Fallback -----------------------------------------------------------
    o << "  \"fallback\": ";
    if (asset.fallback) EmitString(o, *asset.fallback);
    else                o << "null";
    o << "\n}\n";

    return o.str();
}

} // namespace Fire2D::Shaderc
