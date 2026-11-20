// Json::SaveFile / LoadFile. Атомарная запись: <path>.tmp, затем замена <path>
// одним системным вызовом (Windows MoveFileExW REPLACE_EXISTING, иначе rename) -
// при сбое посреди записи на диске остаётся либо старый файл, либо новый целиком.

#include "Fire2D/IO/Serialization/Json/File.h"

#include "Fire2D/IO/Compression/Lz4.h"
#include "Fire2D/IO/Serialization/Json/Parse.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>
#include <vector>

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#endif

namespace Fire2D::IO::Serialization::Json {

namespace fs = std::filesystem;
namespace Lz4 = Compression::Lz4;

namespace {

bool SetError(std::string* error, std::string message) {
    if (error) *error = std::move(message);
    return false;
}

bool WriteBytes(const fs::path& path, const void* data, std::size_t size) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(static_cast<const char*>(data), std::streamsize(size));
    f.flush();
    return bool(f);
}

bool ReplaceFile(const fs::path& from, const fs::path& to) {
#if defined(_WIN32)
    return MoveFileExW(from.wstring().c_str(), to.wstring().c_str(),
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    return std::rename(from.c_str(), to.c_str()) == 0;
#endif
}

} // namespace

bool SaveFile(const std::string& path, const Value& document, const SaveOptions& options, std::string* error) {
    const std::string text = document.Dump(options.write);
    std::vector<uint8_t> packed;
    const void*  data = text.data();
    std::size_t  size = text.size();
    if (options.compress) {
        packed = Lz4::Compress(text.data(), text.size());
        data   = packed.data();
        size   = packed.size();
    }

    const fs::path target(path);
    if (!options.atomic) {
        if (!WriteBytes(target, data, size)) return SetError(error, "cannot write '" + path + "'");
        return true;
    }
    const fs::path tmp(path + ".tmp");
    if (!WriteBytes(tmp, data, size)) {
        std::error_code ec;
        fs::remove(tmp, ec);
        return SetError(error, "cannot write '" + tmp.string() + "'");
    }
    if (!ReplaceFile(tmp, target)) {
        std::error_code ec;
        fs::remove(tmp, ec);
        return SetError(error, "cannot replace '" + path + "' with the new file");
    }
    return true;
}

ParseResult LoadFile(const std::string& path, const ParseOptions& options) {
    ParseResult r;
    std::ifstream f(fs::path(path), std::ios::binary);
    if (!f) {
        r.error.source  = path;
        r.error.message = "cannot open the file";
        return r;
    }
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (Lz4::IsFrame(bytes)) {
        std::vector<uint8_t> text;
        std::string why;
        if (!Lz4::Decompress(bytes, text, &why)) {
            r.error.source  = path;
            r.error.message = "corrupt compressed file (" + why + ")";
            return r;
        }
        bytes = std::move(text);
    }
    r = Parse(std::span<const uint8_t>(bytes), options);
    if (!r) r.error.source = path;
    return r;
}

} // namespace Fire2D::IO::Serialization::Json
