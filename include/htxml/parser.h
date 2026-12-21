#pragma once

#include "handler.h"

namespace htxml {

struct xml_options {
    /// Accept common mistakes in real files instead of failing:
    ///  - HTML named references (&nbsp;); an unknown one is kept as written
    ///  - unclosed void elements (<br>), unclosed or stray tags, several roots
    ///  - unquoted and valueless attributes; a repeated attribute is ignored
    ///  - no xmlns: a root <svg> is SVG, and <foreignObject> content is HTML
    bool lenient = false;
    std::size_t max_depth = 512;  ///< deeper nesting is an error
};

/// Parses UTF-8 XML, resolving namespaces. A DOCTYPE is reported but never expanded.
/// On failure the handler has received the events up to the error.
parse_result parse_xml(std::string_view input, handler& out, const xml_options& options = {});

} // namespace htxml
