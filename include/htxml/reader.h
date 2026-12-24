#pragma once

#include "types.h"

#include <utility>

namespace htxml {

enum class event_type { none, start_element, end_element, text, cdata, comment, doctype, processing_instruction };

struct attribute_view {
    std::string_view name;
    std::string_view value;
};

/// One step of a document. The views are valid until the next call of next() or feed().
struct event {
    event_type type = event_type::none;
    std::string_view name;           ///< element name, or processing instruction target
    std::string_view value;          ///< text, CDATA, comment, DOCTYPE or instruction data
    std::string_view namespace_uri;  ///< of an element
    ns space = ns::none;             ///< of an element
    const attribute_view* attributes = nullptr;
    std::size_t attribute_count = 0;
    source_range range;              ///< complete for end_element; begin/inner_begin for start_element

    explicit operator bool() const noexcept { return type != event_type::none; }
    const attribute_view* begin_attributes() const noexcept { return attributes; }
    const attribute_view* end_attributes() const noexcept { return attributes + attribute_count; }
};

/// A pull reader for XML, strict unless lenient(). Give it the whole document, or feed() it piece by piece:
///
///     htxml::xml_reader reader;
///     while (read_chunk(chunk)) { reader.feed(chunk); while (auto e = reader.next()) use(e); }
///     reader.finish();
///     while (auto e = reader.next()) use(e);
///     if (!reader.result()) report(reader.result().error);
///
/// Memory grows with the depth and the largest token, not with the document. Long text may arrive in several events.
class xml_reader {
public:
    xml_reader() = default;
    /// Reads `input` in place, without copying it; it must outlive the reader.
    explicit xml_reader(std::string_view input) : m_view(input), m_finished(true) {}

    xml_reader(const xml_reader&) = delete;
    xml_reader& operator=(const xml_reader&) = delete;

    /// See xml_sax::lenient(). Set it before the first next().
    xml_reader& lenient(bool on = true) noexcept { m_lenient = on; return *this; }
    xml_reader& max_depth(std::size_t depth) noexcept { m_max_depth = depth; return *this; }
    /// The largest tag, comment, CDATA section or instruction accepted while feeding.
    xml_reader& max_token_size(std::size_t bytes) noexcept { m_max_token = bytes; return *this; }

    void feed(std::string_view chunk);
    void finish() noexcept { m_finished = true; }

    /// The next event; an empty one when more input is needed, at the end, or after an error.
    event next();
    const parse_result& result() const noexcept { return m_result; }

private:
    struct element_record {
        std::size_t name_offset, name_size;
        std::size_t uri_offset, uri_size;
        std::size_t bindings, arena;  ///< sizes to restore when it closes
        std::size_t begin, inner_begin;
        ns space;
        bool html_content;  ///< SVG or MathML element that holds HTML; used when guessing namespaces
    };
    struct binding {
        std::size_t prefix_offset, prefix_size, uri_offset, uri_size;
    };

    bool token_end(std::size_t& end);
    event fail(std::size_t at, const char* message);
    event text_token(std::size_t end);
    event markup_token(std::size_t end);
    event start_tag(std::size_t end);
    event end_tag(std::size_t end);
    event close_element(std::size_t inner_end, std::size_t end);
    void consume(std::size_t to) noexcept;
    event open_element(std::string_view name, std::string_view uri, ns space, std::size_t begin, std::size_t inner);

    // reader_lenient.cpp
    bool lenient_token(event& out);
    bool lenient_start_tag(event& out);
    void lenient_end_tag(std::size_t end);
    void guess_namespace(std::string_view name, ns& space, std::string_view& uri) const;
    bool lookup(std::string_view prefix, std::string_view& uri) const noexcept;

    std::string_view m_view;  ///< the unread and current input
    std::string m_buffer;     ///< owns it when feeding
    std::size_t m_pos = 0;    ///< in m_view
    std::size_t m_base = 0;   ///< document offset of m_view[0]
    std::size_t m_lines = 0, m_column = 0;  ///< position of m_view[0], for errors
    std::size_t m_scan = 0;   ///< how far the current token has been searched
    char m_quote = 0;
    int m_brackets = 0;

    std::string m_arena;  ///< names and namespace URIs of the open elements
    std::string m_text;   ///< decoded text or attribute values
    std::vector<element_record> m_stack;
    std::vector<binding> m_bindings;
    std::vector<attribute_view> m_attributes;
    std::vector<std::pair<std::size_t, std::size_t>> m_decoded;  ///< attribute values that live in m_text

    std::size_t m_pending_bindings = 0, m_pending_arena = 0;  ///< sizes before the tag being read
    std::size_t m_max_depth = 512;
    std::size_t m_max_token = 16u << 20;
    bool m_finished = false;
    bool m_started = false;
    bool m_has_root = false;
    bool m_pop_pending = false;
    bool m_lenient = false;
    std::size_t m_closing = 0;  ///< elements still to be closed, one per next()
    std::size_t m_close_inner = 0, m_close_end = 0;  ///< the last of them ends at m_close_end
    parse_result m_result;
};

} // namespace htxml
