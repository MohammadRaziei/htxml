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

struct html_options {
    std::size_t max_depth = 512;  ///< deeper nesting is an error
};

/// Parses UTF-8 HTML. Never fails on bad markup, only on max_depth.
/// A practical subset of the HTML tree rules: void and raw-text elements, implied end tags, and
/// SVG/MathML content with the integration points that switch back to HTML, to any depth.
/// It does not add <html>/<head>/<body>, move content out of tables or rebuild misnested formatting.
parse_result parse_html(std::string_view input, handler& out, const html_options& options = {});

} // namespace htxml
