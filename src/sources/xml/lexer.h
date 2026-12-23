#pragma once

#include "common/scanner.h"

#include <cstring>

/// The lexical rules of strict XML, shared by xml_reader and the document loader.
namespace htxml::detail {

enum : unsigned char { name_start_byte = 1, name_byte = 2, value_stop_byte = 4 };

struct char_table {
    unsigned char of[256] = {};
    constexpr char_table()
    {
        for(int c = 0; c < 256; ++c) {
            if((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == ':' || c >= 0x80)
                of[c] = name_start_byte | name_byte;
            else if((c >= '0' && c <= '9') || c == '-' || c == '.')
                of[c] = name_byte;
        }
        for(const char c : {'"', '\'', '<', '&', '\r', '\n', '\t'})
            of[static_cast<unsigned char>(c)] |= value_stop_byte;
    }
};
inline constexpr char_table chars;

inline bool is_byte(char c, unsigned char kind) noexcept { return chars.of[static_cast<unsigned char>(c)] & kind; }

/// The end of the name starting at `p`; `p` itself when there is none.
inline const char* name_end(const char* p, const char* end) noexcept
{
    if(p == end || !is_byte(*p, name_start_byte))
        return p;
    do
        ++p;
    while(p != end && is_byte(*p, name_byte));
    return p;
}

inline std::size_t name_end(std::string_view in, std::size_t pos, std::size_t end) noexcept
{
    return static_cast<std::size_t>(name_end(in.data() + pos, in.data() + end) - in.data());
}

inline const char* skip_space(const char* p, const char* end) noexcept
{
    while(p != end && is_space(*p))
        ++p;
    return p;
}

inline std::size_t skip_space(std::string_view in, std::size_t pos, std::size_t end) noexcept
{
    while(pos < end && is_space(in[pos]))
        ++pos;
    return pos;
}

inline bool has(std::string_view in, char c) noexcept { return !in.empty() && std::memchr(in.data(), c, in.size()); }

} // namespace htxml::detail
