#pragma once

#include <charconv>
#include <system_error>

#ifdef __ANDROID__
    #include <locale>
    #include <sstream>
    #include <string>
#endif

namespace Fire2D::IO {

struct ParseFloatingResult {
    std::errc   ec{};
    const char* ptr = nullptr;
};

template<typename T>
ParseFloatingResult ParseFloating(const char* first, const char* last, T& value) {
#ifdef __ANDROID__
    std::istringstream input(std::string(first, last));
    input.imbue(std::locale::classic());
    input >> value;
    if (input.fail())
        return { std::errc::result_out_of_range, last };
    if (input.peek() != std::char_traits<char>::eof())
        return { std::errc::invalid_argument, first };
    return { {}, last };
#else
    const auto result = std::from_chars(first, last, value);
    return { result.ec, result.ptr };
#endif
}

} // namespace Fire2D::IO
