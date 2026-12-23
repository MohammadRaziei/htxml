#include "common/scanner.h"

namespace htxml::detail {

std::string to_lower(std::string_view text)
{
    std::string out(text);
    for(char& c : out)
        if(c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    return out;
}

std::string normalize_newlines(std::string_view text)
{
    std::string out;
    out.reserve(text.size());
    for(std::size_t i = 0; i < text.size(); ++i) {
        if(text[i] != '\r') {
            out += text[i];
            continue;
        }
        out += '\n';
        if(i + 1 < text.size() && text[i + 1] == '\n')
            ++i;
    }
    return out;
}

parse_result make_error(std::string_view input, std::size_t offset, std::string message)
{
    parse_result r;
    r.ok = false;
    r.error.message = std::move(message);
    r.error.offset = offset < input.size() ? offset : input.size();
    r.error.line = r.error.column = 1;
    for(std::size_t i = 0; i < r.error.offset; ++i) {
        if(input[i] == '\n') {
            ++r.error.line;
            r.error.column = 1;
        } else {
            ++r.error.column;
        }
    }
    return r;
}

std::string_view scanner::read_name() noexcept
{
    const auto start = pos;
    if(done() || !is_name_start(input[pos]))
        return {};
    while(!done() && is_name_char(input[pos]))
        ++pos;
    return input.substr(start, pos - start);
}

bool scanner::read_until(std::string_view end, std::string_view& out) noexcept
{
    const auto at = input.find(end, pos);
    if(at == std::string_view::npos)
        return false;
    out = input.substr(pos, at - pos);
    pos = at + end.size();
    return true;
}

} // namespace htxml::detail
