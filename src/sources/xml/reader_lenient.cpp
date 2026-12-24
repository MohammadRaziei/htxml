// The forgiving side of xml_reader: whatever is wrong, make the best of it and go on.
#include "htxml/reader.h"

#include "common/entities.h"
#include "common/html_rules.h"
#include "common/namespaces.h"
#include "common/scanner.h"
#include "xml/lexer.h"

#include <algorithm>

namespace htxml {
namespace {

constexpr std::size_t npos = std::string_view::npos;
constexpr std::size_t text_chunk = 64 * 1024;

/// Appends `raw` with HTML references decoded; line ends normalized, and spaces in attributes.
void decode_lenient(std::string_view raw, bool attribute, std::string& out)
{
    std::string plain = detail::normalize_newlines(raw);
    if(attribute)
        for(char& c : plain)
            if(c == '\n' || c == '\t')
                c = ' ';
    std::size_t at = 0;
    detail::decode_entities(plain, detail::entity_set::html, false, out, at);  // never fails
}

} // namespace

/// Reads one token. False when it is not complete yet; `out` stays empty for tokens without an event.
bool xml_reader::lenient_token(event& out)
{
    const std::string_view rest = m_view.substr(m_pos);
    const auto starts = [&](std::string_view s) { return rest.substr(0, s.size()) == s; };

    bool markup = rest[0] == '<';
    if(markup) {
        for(std::string_view opening : {"<!--", "<![CDATA[", "<!DOCTYPE"})
            if(!m_finished && rest.size() < opening.size() && opening.substr(0, rest.size()) == rest)
                return false;
        if(rest.size() < 2 && !m_finished)
            return false;
        markup = starts("<!--") || starts("<![CDATA[") || starts("<!DOCTYPE") || starts("<?") || starts("</")
            || (rest.size() > 1 && detail::is_name_start(rest[1]));
    }

    if(!markup) {  // text, including a '<' that opens nothing
        auto size = rest.find('<', std::max<std::size_t>(m_scan, rest[0] == '<' ? 1 : 0));
        if(size == npos) {
            size = rest.size();
            if(!m_finished) {
                m_scan = rest.size();
                if(rest.size() < text_chunk)
                    return false;
                if(rest[size - 1] == '\r')
                    --size;
                const auto amp = rest.rfind('&', size - 1);
                if(amp != npos && size - amp <= 40 && rest.find(';', amp) == npos)
                    size = amp;
                size = detail::utf8_boundary(rest.substr(0, size));
                if(size == 0)
                    return false;
            }
        }
        consume(m_pos + size);
        if(!m_stack.empty()) {  // outside the root it is dropped
            m_text.clear();
            decode_lenient(rest.substr(0, size), false, m_text);
            out.m_type = event_type::text;
            out.m_value = m_text;
        }
        return true;
    }

    // The body up to `terminator`; whatever is left unterminated runs to the end of the input.
    std::string_view body;
    const auto until = [&](std::size_t from, std::string_view terminator) {
        const auto at = rest.find(terminator, std::max(from, m_scan));
        if(at == npos && !m_finished) {
            m_scan = rest.size() >= terminator.size() ? std::max(from, rest.size() - terminator.size() + 1) : from;
            return false;
        }
        body = rest.substr(from, at == npos ? npos : at - from);
        consume(at == npos ? m_view.size() : m_pos + at + terminator.size());
        return true;
    };

    if(starts("<!--")) {
        if(!until(4, "-->"))
            return false;
        out.m_type = event_type::comment;
        out.m_value = body;
    } else if(starts("<![CDATA[")) {
        if(!until(9, "]]>"))
            return false;
        m_text = detail::normalize_newlines(body);
        out.m_type = event_type::cdata;
        out.m_value = m_text;
    } else if(starts("<!DOCTYPE")) {
        int depth = 0;
        char quote = 0;
        std::size_t i = 9;
        for(; i < rest.size(); ++i) {
            const char c = rest[i];
            if(quote) {
                if(c == quote) quote = 0;
            } else if(c == '"' || c == '\'') {
                quote = c;
            } else if(c == '[') {
                ++depth;
            } else if(c == ']') {
                --depth;
            } else if(c == '>' && depth <= 0) {
                break;
            }
        }
        if(i == rest.size() && !m_finished)
            return false;
        consume(m_pos + std::min(i + 1, rest.size()));
        out.m_type = event_type::doctype;
        out.m_value = rest.substr(9, i - 9);
    } else if(starts("<?")) {
        const std::size_t target_end = detail::name_end(rest, 2, rest.size());
        const std::size_t data = detail::skip_space(rest, target_end, rest.size());
        if(!until(data, "?>"))
            return false;
        const auto target = rest.substr(2, target_end - 2);
        if(!target.empty() && target != "xml") {
            out.m_type = event_type::processing_instruction;
            out.m_name = target;
            out.m_value = body;
        }
    } else if(starts("</")) {
        const auto at = rest.find('>', std::max<std::size_t>(m_scan, 2));
        if(at == npos && !m_finished) {
            m_scan = rest.size();
            return false;
        }
        lenient_end_tag(at == npos ? m_view.size() : m_pos + at + 1);
    } else {
        // Only a new '>' can complete the tag, so do not read it again before one arrives.
        if(!m_finished) {
            const auto at = rest.find('>', m_scan);
            if(at == npos) {
                m_scan = rest.size();
                return false;
            }
            m_scan = at;
        }
        const std::size_t seen = m_scan;
        if(!lenient_start_tag(out)) {
            m_scan = seen + 1;
            return false;
        }
    }
    return true;
}

// Close up to the nearest open element of that name; ignore a stray end tag.
void xml_reader::lenient_end_tag(std::size_t end)
{
    const std::size_t start = m_pos;
    const std::size_t stop = detail::name_end(m_view, start + 2, end);
    const auto name = m_view.substr(start + 2, stop - start - 2);
    consume(end);
    const std::string_view arena = m_arena;
    std::size_t i = m_stack.size();
    while(i > 0 && arena.substr(m_stack[i - 1].name_offset, m_stack[i - 1].name_size) != name)
        --i;
    if(i == 0)
        return;
    m_closing = m_stack.size() - i + 1;
    m_close_inner = m_base + start;
    m_close_end = m_base + end;
}

/// False when the input ends inside the tag and more may come.
bool xml_reader::lenient_start_tag(event& out)
{
    const std::size_t begin = m_pos;
    const std::string_view in = m_view;
    const std::size_t end = in.size();
    std::size_t pos = detail::name_end(in, begin + 1, end);
    const auto name = in.substr(begin + 1, pos - begin - 1);
    if(m_stack.size() >= m_max_depth) {
        fail(begin, "nesting is too deep");
        return true;
    }

    m_attributes.clear();
    m_decoded.clear();
    m_text.clear();
    bool self_closing = false, closed = false;
    while(!closed) {
        pos = detail::skip_space(in, pos, end);
        if(pos >= end)
            break;
        if(in[pos] == '>' || in.substr(pos, 2) == "/>") {
            self_closing = in[pos] == '/';
            pos += self_closing ? 2 : 1;
            closed = true;
            continue;
        }
        std::size_t stop = detail::name_end(in, pos, end);
        if(stop == pos) {
            ++pos;  // skip the junk byte
            continue;
        }
        const auto key = in.substr(pos, stop - pos);
        pos = detail::skip_space(in, stop, end);
        std::string_view raw;
        if(pos < end && in[pos] == '=') {
            pos = detail::skip_space(in, pos + 1, end);
            const char quote = pos < end ? in[pos] : '\0';
            if(quote == '"' || quote == '\'') {
                stop = in.find(quote, ++pos);
                raw = in.substr(pos, stop == npos ? npos : stop - pos);
                pos = stop == npos ? end : stop + 1;
            } else {
                stop = pos;
                while(stop < end && !detail::is_space(in[stop]) && in[stop] != '>' && in.substr(stop, 2) != "/>")
                    ++stop;
                raw = in.substr(pos, stop - pos);
                pos = stop;
            }
        }
        const bool repeated = std::any_of(m_attributes.begin(), m_attributes.end(),
                                          [&](const htxml::attribute& a) { return a.name() == key; });
        if(repeated)
            continue;
        const std::size_t offset = m_text.size();
        decode_lenient(raw, true, m_text);
        m_decoded.emplace_back(m_attributes.size(), offset);
        m_attributes.push_back({key, std::string_view(nullptr, m_text.size() - offset)});
    }
    if(!closed) {
        if(!m_finished)
            return false;
        consume(end);  // a tag cut off by the end of the input is dropped
        return true;
    }
    for(const auto& [index, offset] : m_decoded)
        m_attributes[index] = {m_attributes[index].name(), std::string_view(m_text.data() + offset, m_attributes[index].value().size())};

    m_pending_bindings = m_bindings.size();
    m_pending_arena = m_arena.size();
    bool declares_default = false;
    for(const auto& a : m_attributes) {
        std::string_view prefix;
        if(a.name().size() > 6 && a.name().compare(0, 6, "xmlns:") == 0)
            prefix = a.name().substr(6);
        else if(a.name() != "xmlns")
            continue;
        declares_default = declares_default || a.name() == "xmlns";
        binding b{m_arena.size(), prefix.size(), 0, a.value().size()};
        m_arena += prefix;
        b.uri_offset = m_arena.size();
        m_arena += a.value();
        m_bindings.push_back(b);
    }
    const auto colon = name.find(':');
    std::string_view uri;
    const auto prefix = colon == npos ? std::string_view() : name.substr(0, colon);
    lookup(prefix, uri);  // undeclared: no namespace
    ns space = detail::classify(uri);
    if(prefix.empty() && !declares_default)
        guess_namespace(name, space, uri);

    consume(pos);
    if(self_closing || ((space == ns::html || space == ns::svg) && detail::is_void_element(name))) {
        m_closing = 1;
        m_close_inner = m_close_end = m_base + pos;
    }
    out = open_element(name, uri, space, begin, pos);
    return true;
}

// What a browser would assume where a file does not declare its namespaces.
void xml_reader::guess_namespace(std::string_view name, ns& space, std::string_view& uri) const
{
    ns guessed = space;
    if(name == "svg") {
        guessed = ns::svg;
    } else if(name == "math") {
        guessed = ns::mathml;
    } else if(!m_stack.empty()) {
        const element_record& parent = m_stack.back();
        const auto parent_name = std::string_view(m_arena).substr(parent.name_offset, parent.name_size);
        const bool glyph = parent.space == ns::mathml && parent_name != "annotation-xml"
            && (name == "mglyph" || name == "malignmark");
        guessed = parent.html_content && !glyph ? ns::html : parent.space;
    }
    if(guessed == ns::other || guessed == ns::none)
        return;  // the declared URI, if any, is already right
    space = guessed;
    uri = detail::uri_of(guessed);
}

} // namespace htxml
