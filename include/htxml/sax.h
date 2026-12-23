#pragma once

#include "sax_handler.h"

#include <type_traits>

namespace htxml {

/// Parses UTF-8 XML into callbacks, resolving namespaces. A DOCTYPE is reported but never expanded.
/// The input is not copied and must outlive the parser.
class xml_sax {
public:
    explicit xml_sax(std::string_view input) noexcept : m_input(input) {}
    template<class S, std::enable_if_t<std::is_same_v<S, std::string>, int> = 0>
    explicit xml_sax(S&&) = delete;  // a temporary string would dangle

    /// Accept common mistakes in real files instead of failing:
    ///  - HTML named references (&nbsp;); an unknown one is kept as written
    ///  - unclosed void elements (<br>), unclosed or stray tags, several roots
    ///  - unquoted and valueless attributes; a repeated attribute is ignored
    ///  - no xmlns: a root <svg> is SVG, and <foreignObject> content is HTML
    xml_sax& lenient(bool on = true) noexcept { m_lenient = on; return *this; }
    /// Deeper nesting is an error.
    xml_sax& max_depth(std::size_t depth) noexcept { m_max_depth = depth; return *this; }

    /// On failure the handler has received the events up to the error.
    parse_result parse(sax_handler& out) const;

private:
    std::string_view m_input;
    std::size_t m_max_depth = 512;
    bool m_lenient = false;
};

/// Parses UTF-8 HTML into callbacks. It never fails on bad markup, only on max_depth.
/// A practical subset of the HTML tree rules: void and raw-text elements, implied end tags, and
/// SVG/MathML content with the integration points that switch back to HTML, to any depth.
/// It does not add <html>/<head>/<body>, move content out of tables or rebuild misnested formatting.
class html_sax {
public:
    explicit html_sax(std::string_view input) noexcept : m_input(input) {}
    template<class S, std::enable_if_t<std::is_same_v<S, std::string>, int> = 0>
    explicit html_sax(S&&) = delete;

    html_sax& max_depth(std::size_t depth) noexcept { m_max_depth = depth; return *this; }

    parse_result parse(sax_handler& out) const;

private:
    std::string_view m_input;
    std::size_t m_max_depth = 512;
};

} // namespace htxml
