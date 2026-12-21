#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace htxml::detail {

enum class entity_set { xml, html };

/// Appends `in` to `out` with character references decoded.
/// `strict`: a bad or unknown reference fails and `error_offset` gets the position of its '&'.
/// Otherwise it is copied as written.
bool decode_entities(std::string_view in, entity_set set, bool strict, std::string& out, std::size_t& error_offset);

} // namespace htxml::detail
