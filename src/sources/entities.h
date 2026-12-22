#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace htxml::detail {

/// `html` wants the ';'. The other two follow the HTML tokenizer, which also accepts old names and
/// numbers without it, but not in an attribute when '=' or a letter or digit follows ("?a=1&copy=2").
enum class entity_set { xml, html, html_text, html_attribute };

/// Appends `in` to `out` with character references decoded.
/// `strict`: a bad or unknown reference fails and `error_offset` gets the position of its '&'.
/// Otherwise it is copied as written.
bool decode_entities(std::string_view in, entity_set set, bool strict, std::string& out, std::size_t& error_offset);

} // namespace htxml::detail
