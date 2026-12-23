#include "common/entities.h"
#include "common/scanner.h"

#include <algorithm>
#include <iterator>

namespace htxml::detail {
namespace {

struct entity {
    std::string_view name;
    std::string_view value;
};

constexpr entity html_entities[] = {
#include "entities_table.inc"
};

constexpr std::string_view legacy_names[] = {
#include "legacy_entities_table.inc"
};

void append_utf8(std::string& out, unsigned long cp)
{
    if(cp < 0x80) {
        out += static_cast<char>(cp);
    } else if(cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if(cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

bool valid_code_point(unsigned long cp) noexcept
{
    return cp == 0x9 || cp == 0xA || cp == 0xD || (cp >= 0x20 && cp <= 0xD7FF) || (cp >= 0xE000 && cp <= 0xFFFD)
        || (cp >= 0x10000 && cp <= 0x10FFFF);
}

// HTML reads &#128;..&#159; as Windows-1252.
unsigned long html_remap(unsigned long cp) noexcept
{
    static constexpr unsigned long table[32] = {
        0x20AC, 0x81, 0x201A, 0x192, 0x201E, 0x2026, 0x2020, 0x2021, 0x2C6, 0x2030, 0x160, 0x2039, 0x152, 0x8D, 0x17D, 0x8F,
        0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x2DC, 0x2122, 0x161, 0x203A, 0x153, 0x9D, 0x17E, 0x178};
    return cp >= 0x80 && cp <= 0x9F ? table[cp - 0x80] : cp;
}

// `body` is the text between '&' and ';'.
bool decode_one(std::string_view body, entity_set set, std::string& out)
{
    if(body.size() > 1 && body[0] == '#') {
        const bool hex = body[1] == 'x' || (set != entity_set::xml && body[1] == 'X');
        std::size_t i = hex ? 2 : 1;
        if(i == body.size())
            return false;
        unsigned long cp = 0;
        for(; i < body.size(); ++i) {
            const char c = body[i];
            int digit = -1;
            if(is_digit(c))
                digit = c - '0';
            else if(hex && c >= 'a' && c <= 'f')
                digit = c - 'a' + 10;
            else if(hex && c >= 'A' && c <= 'F')
                digit = c - 'A' + 10;
            if(digit < 0)
                return false;
            cp = cp * (hex ? 16 : 10) + static_cast<unsigned long>(digit);
            if(cp > 0x10FFFF)
                return false;
        }
        if(set != entity_set::xml)
            cp = html_remap(cp);
        if(!valid_code_point(cp))
            return false;
        append_utf8(out, cp);
        return true;
    }

    if(set == entity_set::xml) {
        if(body == "amp") out += '&';
        else if(body == "lt") out += '<';
        else if(body == "gt") out += '>';
        else if(body == "quot") out += '"';
        else if(body == "apos") out += '\'';
        else return false;
        return true;
    }

    const auto it = std::lower_bound(std::begin(html_entities), std::end(html_entities), body,
                                     [](const entity& e, std::string_view key) { return e.name < key; });
    if(it == std::end(html_entities) || it->name != body)
        return false;
    out += it->value;
    return true;
}

// A reference with no ';'. Returns the bytes used after '&', or 0.
std::size_t decode_unterminated(std::string_view rest, entity_set set, std::string& out)
{
    if(!rest.empty() && rest[0] == '#') {
        const bool hex = rest.size() > 1 && (rest[1] == 'x' || rest[1] == 'X');
        std::size_t end = hex ? 2 : 1;
        while(end < rest.size()
              && (is_digit(rest[end]) || (hex && ((rest[end] >= 'a' && rest[end] <= 'f') || (rest[end] >= 'A' && rest[end] <= 'F')))))
            ++end;
        return decode_one(rest.substr(0, end), set, out) ? end : 0;
    }
    // The longest old name that starts here: "&notit" is "&not" followed by "it".
    std::size_t best = 0;
    for(auto name : legacy_names)
        if(name.size() > best && rest.substr(0, name.size()) == name)
            best = name.size();
    if(best == 0)
        return 0;
    if(set == entity_set::html_attribute && best < rest.size()
       && (rest[best] == '=' || is_alpha(rest[best]) || is_digit(rest[best])))
        return 0;
    return decode_one(rest.substr(0, best), set, out) ? best : 0;
}

} // namespace

bool decode_entities(std::string_view in, entity_set set, bool strict, std::string& out, std::size_t& error_offset)
{
    constexpr std::size_t max_body = 32;
    std::size_t pos = 0;
    while(pos < in.size()) {
        const auto amp = in.find('&', pos);
        if(amp == std::string_view::npos) {
            out += in.substr(pos);
            break;
        }
        out += in.substr(pos, amp - pos);
        std::size_t end = amp + 1;
        while(end < in.size() && end - amp <= max_body && (is_name_char(in[end]) || in[end] == '#'))
            ++end;
        if(end < in.size() && in[end] == ';' && decode_one(in.substr(amp + 1, end - amp - 1), set, out)) {
            pos = end + 1;
            continue;
        }
        if(set == entity_set::html_text || set == entity_set::html_attribute) {
            if(const auto used = decode_unterminated(in.substr(amp + 1), set, out)) {
                pos = amp + 1 + used;
                continue;
            }
        }
        if(strict) {
            error_offset = amp;
            return false;
        }
        out += '&';
        pos = amp + 1;
    }
    return true;
}

} // namespace htxml::detail
