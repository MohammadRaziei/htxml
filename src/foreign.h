#pragma once

#include "htxml/types.h"

#include <string>

/// The HTML standard's "foreign content": SVG and MathML inside HTML, and HTML inside them again.
namespace htxml::detail {

/// HTML elements are allowed directly inside `e`.
bool is_integration_point(const element& e) noexcept;
/// The namespace of a start tag `name` whose parent is `parent` (null at the top level).
ns child_namespace(const element* parent, std::string_view name) noexcept;
/// A start tag that ends SVG/MathML content when it appears there.
bool breaks_out(std::string_view name, const std::vector<attribute>& attributes) noexcept;
/// Restores the camelCase names the HTML tokenizer lowercased.
void fix_foreign_case(element& node);

} // namespace htxml::detail
