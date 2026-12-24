#include "htxml/reader.h"

#include "common/entities.h"
#include "common/namespaces.h"
#include "html/foreign.h"
#include "common/scanner.h"
#include "xml/lexer.h"

#include <algorithm>
#include <cstring>
#include <functional>

namespace htxml {
namespace {

using detail::has;
using detail::name_end;
using detail::skip_space;

constexpr std::size_t npos = std::string_view::npos;
constexpr std::size_t text_chunk = 64 * 1024;  ///< longer unfinished text is delivered in pieces

bool only_space(std::string_view in) noexcept { return skip_space(in, 0, in.size()) == in.size(); }

/// Appends `raw` with line ends normalized (or turned into spaces, in attributes) and references decoded.
bool decode(std::string_view raw, bool attribute, std::string& out, std::size_t& error_at)
{
    if(!has(raw, '\r') && !(attribute && (has(raw, '\n') || has(raw, '\t'))))
        return detail::decode_entities(raw, detail::entity_set::xml, true, out, error_at);
    std::string plain = detail::normalize_newlines(raw);
    if(attribute)
        for(char& c : plain)
            if(c == '\n' || c == '\t')
                c = ' ';
    return detail::decode_entities(plain, detail::entity_set::xml, true, out, error_at);
}

} // namespace

void xml_reader::feed(std::string_view chunk)
{
    if(m_finished || !m_result)
        return;
    // Drop what has been read; remember where that leaves the line and column.
    const std::string_view read = std::string_view(m_buffer).substr(0, m_pos);
    if(const auto newline = read.rfind('\n'); newline != npos) {
        m_lines += static_cast<std::size_t>(std::count(read.begin(), read.end(), '\n'));
        m_column = read.size() - newline - 1;
    } else {
        m_column += read.size();
    }
    m_buffer.erase(0, m_pos);
    m_base += m_pos;
    m_pos = 0;
    m_buffer.append(chunk);
    m_view = m_buffer;
}

void xml_reader::consume(std::size_t to) noexcept
{
    m_pos = to;
    m_scan = 0;
    m_quote = 0;
    m_brackets = 0;
}

event xml_reader::fail(std::size_t at, const char* message)
{
    m_result = detail::make_error(m_view, at, message);
    auto& e = m_result.error;
    if(e.line == 1)
        e.column += m_column;
    e.line += m_lines;
    e.offset += m_base;
    return {};
}

/// Finds where the token at m_pos ends. False when the input does not hold all of it yet.
/// The search resumes where it stopped, so feeding in small pieces stays linear.
bool xml_reader::token_end(std::size_t& end)
{
    const std::string_view rest = m_view.substr(m_pos);
    const auto find = [&](std::string_view terminator, std::size_t from) {
        from = std::max(from, m_scan);
        const auto at = rest.find(terminator, from);
        if(at == npos) {
            m_scan = rest.size() >= terminator.size() ? std::max(from, rest.size() - terminator.size() + 1) : from;
            return false;
        }
        end = m_pos + at + terminator.size();
        return true;
    };

    if(rest[0] != '<') {
        const auto at = rest.find('<', m_scan);
        if(at != npos || m_finished) {
            end = at == npos ? m_view.size() : m_pos + at;
            return true;
        }
        m_scan = rest.size();
        if(rest.size() < text_chunk)
            return false;
        // Cut before anything that the next piece could continue: a reference or a CR LF pair.
        std::size_t cut = rest.size();
        if(rest[cut - 1] == '\r')
            --cut;
        const auto amp = rest.rfind('&', cut - 1);
        if(amp != npos && cut - amp <= 40 && rest.find(';', amp) == npos)
            cut = amp;
        cut = detail::utf8_boundary(rest.substr(0, cut));
        end = m_pos + cut;
        return cut > 0;
    }

    for(std::string_view opening : {"<!--", "<![CDATA[", "<!DOCTYPE"})
        if(rest.size() < opening.size() && opening.substr(0, rest.size()) == rest)
            return false;
    if(rest.size() < 2)
        return false;
    if(rest.substr(0, 4) == "<!--")
        return find("-->", 4);
    if(rest.substr(0, 9) == "<![CDATA[")
        return find("]]>", 9);
    if(rest.substr(0, 2) == "<?")
        return find("?>", 2);
    if(rest.substr(0, 2) == "</")
        return find(">", 2);

    const bool doctype = rest.substr(0, 9) == "<!DOCTYPE";
    // With the whole input at hand a start tag is bounded by its own parser.
    if(!doctype && m_finished) {
        end = m_view.size();
        return true;
    }
    for(std::size_t i = std::max<std::size_t>(m_scan, 1); i < rest.size(); ++i) {
        const char c = rest[i];
        if(m_quote) {
            // Jump over the quoted value.
            const auto close = rest.find(m_quote, i);
            if(close == npos)
                break;
            i = close;
            m_quote = 0;
        } else if(c == '"' || c == '\'') {
            m_quote = c;
        } else if(doctype && c == '[') {
            ++m_brackets;
        } else if(doctype && c == ']') {
            --m_brackets;
        } else if(c == '>' && m_brackets <= 0) {
            end = m_pos + i + 1;
            return true;
        }
    }
    m_scan = rest.size();
    return false;
}

event xml_reader::next()
{
    if(!m_result)
        return {};
    if(m_pop_pending) {
        const element_record& r = m_stack.back();
        m_bindings.resize(r.bindings);
        m_arena.resize(r.arena);
        m_stack.pop_back();
        m_pop_pending = false;
    }
    if(m_closing) {
        --m_closing;
        return close_element(m_close_inner, m_closing ? m_close_inner : m_close_end);
    }

    for(;;) {
        if(!m_started) {
            const std::string_view bom = "\xEF\xBB\xBF";
            if(m_view.size() < bom.size() && !m_finished && bom.substr(0, m_view.size()) == m_view)
                return {};
            if(m_view.substr(0, bom.size()) == bom)
                m_pos = bom.size();
            m_started = true;
        }
        if(m_pos >= m_view.size()) {
            if(!m_finished)
                return {};
            if(m_lenient) {
                if(m_stack.empty())
                    return {};
                m_closing = m_stack.size() - 1;
                m_close_inner = m_close_end = m_base + m_view.size();
                return close_element(m_close_inner, m_close_end);
            }
            if(!m_stack.empty())
                return fail(m_pos, "unclosed element");
            if(!m_has_root)
                return fail(m_pos, "no root element");
            return {};
        }

        if(m_lenient) {
            event e;
            if(!lenient_token(e)) {  // needs more input
                if(m_view.size() - m_pos > m_max_token)
                    return fail(m_pos, "token is too large");
                return {};
            }
            if(e || !m_result)
                return e;
            if(m_closing) {  // an end tag
                --m_closing;
                return close_element(m_close_inner, m_closing ? m_close_inner : m_close_end);
            }
            continue;
        }

        std::size_t end = 0;
        if(!token_end(end)) {
            if(m_finished)
                return fail(m_pos, "unterminated markup");
            if(m_view.size() - m_pos > m_max_token)
                return fail(m_pos, "token is too large");
            return {};
        }
        const event e = m_view[m_pos] == '<' ? markup_token(end) : text_token(end);
        if(e || !m_result)
            return e;
        // White space outside the root and the XML declaration produce nothing.
    }
}

event xml_reader::text_token(std::size_t end)
{
    const std::size_t start = m_pos;
    const std::string_view raw = m_view.substr(start, end - start);
    consume(end);
    if(m_stack.empty()) {
        if(!only_space(raw))
            return fail(start, "text outside the root element");
        return {};
    }
    event e;
    e.m_type = event_type::text;
    if(!has(raw, '&') && !has(raw, '\r')) {
        e.m_value = raw;  // nothing to change: no copy
        return e;
    }
    m_text.clear();
    std::size_t at = 0;
    if(!decode(raw, false, m_text, at))
        return fail(start + at, "unknown or malformed entity");
    e.m_value = m_text;
    return e;
}

event xml_reader::markup_token(std::size_t end)
{
    const std::size_t start = m_pos;
    const std::string_view token = m_view.substr(start, end - start);
    event e;
    if(token.substr(0, 2) == "</")
        return end_tag(end);
    if(token.substr(0, 4) == "<!--") {
        consume(end);
        e.m_type = event_type::comment;
        e.m_value = token.substr(4, token.size() - 7);
        return e;
    }
    if(token.substr(0, 9) == "<![CDATA[") {
        if(m_stack.empty())
            return fail(start, "CDATA outside the root element");
        consume(end);
        e.m_type = event_type::cdata;
        e.m_value = token.substr(9, token.size() - 12);
        if(has(e.m_value, '\r')) {
            m_text = detail::normalize_newlines(e.m_value);
            e.m_value = m_text;
        }
        return e;
    }
    if(token.substr(0, 9) == "<!DOCTYPE") {
        consume(end);
        e.m_type = event_type::doctype;
        e.m_value = token.substr(9, token.size() - 10);
        return e;
    }
    if(token.substr(0, 2) == "<?") {
        const std::size_t target_end = name_end(token, 2, token.size() - 2);
        if(target_end == 2)
            return fail(start, "expected a processing instruction target");
        consume(end);
        e.m_name = token.substr(2, target_end - 2);
        if(e.m_name == "xml")
            return {};
        const std::size_t data = skip_space(token, target_end, token.size() - 2);
        e.m_type = event_type::processing_instruction;
        e.m_value = token.substr(data, token.size() - 2 - data);
        return e;
    }
    return start_tag(end);
}

bool xml_reader::lookup(std::string_view prefix, std::string_view& uri) const noexcept
{
    const std::string_view arena = m_arena;
    for(auto it = m_bindings.rbegin(); it != m_bindings.rend(); ++it) {
        if(arena.substr(it->prefix_offset, it->prefix_size) == prefix) {
            uri = arena.substr(it->uri_offset, it->uri_size);
            return true;
        }
    }
    if(prefix == "xml") {
        uri = detail::xml_uri;
        return true;
    }
    uri = {};
    return prefix.empty();
}

event xml_reader::start_tag(std::size_t end)
{
    const std::size_t begin = m_pos;
    const std::string_view in = m_view.substr(0, end);
    std::size_t pos = name_end(in, begin + 1, end);
    if(pos == begin + 1)
        return fail(begin, "expected an element name");
    const std::string_view name = in.substr(begin + 1, pos - begin - 1);
    if(m_stack.empty() && m_has_root)
        return fail(begin, "a second root element");
    if(m_stack.size() >= m_max_depth)
        return fail(begin, "nesting is too deep");

    m_attributes.clear();
    m_decoded.clear();
    m_text.clear();
    bool declares = false, prefixed = false, self_closing = false;
    for(;;) {
        const std::size_t before = pos;
        pos = skip_space(in, pos, end);
        if(pos >= end)
            return fail(begin, "unterminated tag");
        if(in[pos] == '>') {
            ++pos;
            break;
        }
        if(in[pos] == '/') {
            if(pos + 1 >= end || in[pos + 1] != '>')
                return fail(pos, "expected '>'");
            pos += 2;
            self_closing = true;
            break;
        }
        if(pos == before)
            return fail(pos, "expected whitespace before an attribute");
        std::size_t stop = name_end(in, pos, end);
        if(stop == pos)
            return fail(pos, "expected an attribute name");
        const std::string_view key = in.substr(pos, stop - pos);
        pos = skip_space(in, stop, end);
        if(pos >= end || in[pos] != '=')
            return fail(pos, "expected '='");
        pos = skip_space(in, pos + 1, end);
        if(pos >= end || (in[pos] != '"' && in[pos] != '\''))
            return fail(pos, "expected a quoted value");
        const char quote = in[pos++];
        stop = in.find(quote, pos);
        if(stop == npos)
            return fail(pos, "unterminated attribute value");
        std::string_view value = in.substr(pos, stop - pos);

        bool plain = true;
        for(const char c : value) {
            if(c == '<')
                return fail(pos, "'<' in an attribute value");
            plain = plain && c != '&' && c != '\r' && c != '\n' && c != '\t';
        }
        if(!plain) {
            // m_text may still move: note the range now and point into it after the last attribute.
            const std::size_t offset = m_text.size();
            std::size_t at = 0;
            if(!decode(value, true, m_text, at))
                return fail(pos + at, "unknown or malformed entity");
            m_decoded.emplace_back(m_attributes.size(), offset);
            value = std::string_view(nullptr, m_text.size() - offset);
        }
        declares = declares || (key.size() >= 5 && key.compare(0, 5, "xmlns") == 0);
        prefixed = prefixed || has(key, ':');
        m_attributes.push_back({key, value});
        pos = stop + 1;
    }
    for(const auto& [index, offset] : m_decoded)
        m_attributes[index] = {m_attributes[index].name(), std::string_view(m_text.data() + offset, m_attributes[index].value().size())};

    // Duplicates: compare pairs for the usual few attributes, sort for many.
    if(m_attributes.size() <= 16) {
        for(std::size_t i = 1; i < m_attributes.size(); ++i)
            for(std::size_t j = 0; j < i; ++j)
                if(m_attributes[i].name() == m_attributes[j].name())
                    return fail(begin, "duplicate attribute");
    } else {
        std::vector<std::string_view> names;
        for(const auto& a : m_attributes)
            names.push_back(a.name());
        std::sort(names.begin(), names.end());
        if(std::adjacent_find(names.begin(), names.end()) != names.end())
            return fail(begin, "duplicate attribute");
    }

    m_pending_bindings = m_bindings.size();
    m_pending_arena = m_arena.size();
    if(declares) {
        for(const auto& a : m_attributes) {
            std::string_view prefix;
            if(a.name() == "xmlns:")
                return fail(begin, "empty namespace prefix");
            if(a.name().compare(0, 6, "xmlns:") == 0)
                prefix = a.name().substr(6);
            else if(a.name() != "xmlns")
                continue;
            binding b{m_arena.size(), prefix.size(), 0, a.value().size()};
            m_arena += prefix;
            b.uri_offset = m_arena.size();
            m_arena += a.value();
            m_bindings.push_back(b);
        }
    }
    const auto colon = name.find(':');
    std::string_view uri;
    if(!lookup(colon == npos ? std::string_view() : name.substr(0, colon), uri))
        return fail(begin, "undeclared namespace prefix");
    if(prefixed) {
        for(const auto& a : m_attributes) {
            const auto at = a.name().find(':');
            std::string_view ignored;
            if(at != npos && a.name().compare(0, 6, "xmlns:") != 0 && !lookup(a.name().substr(0, at), ignored))
                return fail(begin, "undeclared namespace prefix");
        }
    }
    consume(pos);
    if(self_closing) {
        m_closing = 1;
        m_close_inner = m_close_end = m_base + pos;
    }
    return open_element(name, uri, detail::classify(uri), begin, pos);
}

/// Pushes the element whose attributes are in m_attributes. `uri` is in the arena or static.
event xml_reader::open_element(std::string_view name, std::string_view uri, ns space, std::size_t begin, std::size_t inner)
{
    element_record r{};
    r.space = space;
    r.uri_size = uri.size();
    const std::less<const char*> before;
    const bool in_arena = !uri.empty() && !before(uri.data(), m_arena.data()) && before(uri.data(), m_arena.data() + m_arena.size());
    std::size_t uri_offset = in_arena ? static_cast<std::size_t>(uri.data() - m_arena.data()) : 0;
    // The bindings of this element are already at the end of the arena: its own size marks go below them.
    r.bindings = m_pending_bindings;
    r.arena = m_pending_arena;
    r.name_offset = m_arena.size();
    r.name_size = name.size();
    m_arena += name;
    if(!in_arena && !uri.empty()) {
        uri_offset = m_arena.size();
        m_arena += uri;
    }
    r.uri_offset = uri_offset;
    if(m_lenient && (space == ns::svg || space == ns::mathml)) {
        detail::tag probe;
        probe.name = name;
        probe.space = space;
        for(const auto& a : m_attributes)
            if(a.name() == "encoding")
                probe.attributes.push_back({"encoding", std::string(a.value())});
        r.html_content = detail::is_integration_point(probe);
    }
    r.begin = m_base + begin;
    r.inner_begin = m_base + inner;
    m_stack.push_back(r);
    m_has_root = true;

    event e;
    e.m_type = event_type::start_element;
    e.m_name = std::string_view(m_arena).substr(r.name_offset, r.name_size);
    e.m_uri = std::string_view(m_arena).substr(r.uri_offset, r.uri_size);
    e.m_space = r.space;
    e.m_attributes = {m_attributes.data(), m_attributes.size()};
    e.m_range.begin = r.begin;
    e.m_range.inner_begin = r.inner_begin;
    return e;
}

event xml_reader::end_tag(std::size_t end)
{
    const std::size_t start = m_pos;
    const std::size_t stop = name_end(m_view, start + 2, end - 1);
    if(stop == start + 2 || skip_space(m_view, stop, end - 1) != end - 1)
        return fail(start, "malformed end tag");
    const std::string_view name = m_view.substr(start + 2, stop - start - 2);
    if(m_stack.empty() || std::string_view(m_arena).substr(m_stack.back().name_offset, m_stack.back().name_size) != name)
        return fail(start, "unexpected end tag");
    consume(end);
    return close_element(m_base + start, m_base + end);
}

event xml_reader::close_element(std::size_t inner_end, std::size_t end)
{
    const element_record& r = m_stack.back();
    event e;
    e.m_type = event_type::end_element;
    e.m_name = std::string_view(m_arena).substr(r.name_offset, r.name_size);
    e.m_uri = std::string_view(m_arena).substr(r.uri_offset, r.uri_size);
    e.m_space = r.space;
    e.m_range = {r.begin, r.inner_begin, inner_end, end};
    m_pop_pending = true;  // the views above stay valid until the next call
    return e;
}

} // namespace htxml
