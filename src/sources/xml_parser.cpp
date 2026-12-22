#include "htxml/parser.h"

#include "entities.h"
#include "html_rules.h"
#include "namespaces.h"
#include "scanner.h"

#include <set>
#include <utility>

namespace htxml {
namespace {

using detail::scanner;

struct frame {
    element node;
    source_range range;
    std::size_t bindings_before;  ///< size of the namespace stack before this element
};

class xml_parser {
public:
    xml_parser(std::string_view input, handler& out, const xml_options& options)
        : m_in{input}, m_out(out), m_options(options)
    {
    }

    parse_result run()
    {
        m_in.consume("\xEF\xBB\xBF");
        while(!m_in.done()) {
            const bool ok = m_in.peek() == '<' ? markup() : text();
            if(!ok)
                return m_result;
        }
        if(m_options.lenient)
            while(!m_stack.empty())
                close(m_in.pos, m_in.pos);
        if(!m_stack.empty())
            fail("unclosed element <" + m_stack.back().node.name + ">");
        else if(!m_has_root)
            fail("no root element");
        return m_result;
    }

private:
    bool fail(std::string message) { return fail_at(m_in.pos, std::move(message)); }
    bool fail_at(std::size_t offset, std::string message)
    {
        m_result = detail::make_error(m_in.input, offset, std::move(message));
        return false;
    }

    bool decode(std::string_view raw, std::size_t raw_offset, std::string& out)
    {
        std::size_t at = 0;
        const auto set = m_options.lenient ? detail::entity_set::html : detail::entity_set::xml;
        if(detail::decode_entities(raw, set, !m_options.lenient, out, at))
            return true;
        return fail_at(raw_offset + at, "unknown or malformed entity");
    }

    bool text()
    {
        const auto start = m_in.pos;
        auto end = m_in.input.find('<', start + (m_in.peek() == '<' ? 1 : 0));
        if(end == std::string_view::npos)
            end = m_in.input.size();
        const auto raw = m_in.input.substr(start, end - start);
        m_in.pos = end;
        if(m_stack.empty()) {
            if(m_options.lenient)
                return true;
            for(char c : raw)
                if(!detail::is_space(c))
                    return fail_at(start, "text outside the root element");
            return true;
        }
        std::string value;
        // Offsets are those of the original input, so decode first and normalize after.
        if(!decode(raw, start, value))
            return false;
        m_out.text(detail::normalize_newlines(value));
        return true;
    }

    bool markup()
    {
        std::string_view body;
        if(m_in.consume("<!--")) {
            if(!m_in.read_until("-->", body))
                return fail("unterminated comment");
            m_out.comment(body);
            return true;
        }
        if(m_in.consume("<![CDATA[")) {
            if(m_stack.empty())
                return fail("CDATA outside the root element");
            if(!m_in.read_until("]]>", body))
                return fail("unterminated CDATA section");
            m_out.cdata(detail::normalize_newlines(body));
            return true;
        }
        if(m_in.consume("<!DOCTYPE"))
            return doctype();
        if(m_in.consume("<?"))
            return processing_instruction();
        if(m_in.consume("</"))
            return end_tag();
        if(m_options.lenient && !detail::is_name_start(m_in.peek(1)))
            return text();  // "a < b"
        return start_tag();
    }

    bool doctype()
    {
        const auto start = m_in.pos;
        int depth = 0;
        char quote = 0;
        for(; !m_in.done(); ++m_in.pos) {
            const char c = m_in.peek();
            if(quote) {
                if(c == quote) quote = 0;
            } else if(c == '"' || c == '\'') {
                quote = c;
            } else if(c == '[') {
                ++depth;
            } else if(c == ']') {
                --depth;
            } else if(c == '>' && depth <= 0) {
                m_out.doctype(m_in.input.substr(start, m_in.pos - start));
                ++m_in.pos;
                return true;
            }
        }
        return fail("unterminated DOCTYPE");
    }

    bool processing_instruction()
    {
        const auto target = m_in.read_name();
        if(target.empty())
            return fail("expected a processing instruction target");
        m_in.skip_space();
        std::string_view data;
        if(!m_in.read_until("?>", data))
            return fail("unterminated processing instruction");
        if(target != "xml")  // the XML declaration is not an instruction
            m_out.processing_instruction(target, data);
        return true;
    }

    bool attributes(element& node)
    {
        std::set<std::string_view> seen;
        for(;;) {
            const bool spaced = m_in.skip_space();
            if(m_in.done() || m_in.peek() == '>' || m_in.peek() == '/')
                return true;
            if(!spaced && !m_options.lenient)
                return fail("expected whitespace before an attribute");
            const auto name = m_in.read_name();
            if(name.empty()) {
                if(!m_options.lenient)
                    return fail("expected an attribute name");
                ++m_in.pos;  // skip the junk byte
                continue;
            }
            const bool repeated = !seen.insert(name).second;
            if(repeated && !m_options.lenient)
                return fail("duplicate attribute " + std::string(name));
            m_in.skip_space();
            if(!m_in.consume("=")) {
                if(!m_options.lenient)
                    return fail("expected '=' after " + std::string(name));
                if(!repeated)
                    node.attributes.push_back({std::string(name), std::string()});
                continue;
            }
            m_in.skip_space();
            const char quote = m_in.peek();
            const bool quoted = quote == '"' || quote == '\'';
            if(!quoted && !m_options.lenient)
                return fail("expected a quoted value");
            if(quoted)
                ++m_in.pos;
            const auto start = m_in.pos;
            std::string_view raw;
            if(!quoted) {
                while(!m_in.done() && !detail::is_space(m_in.peek()) && m_in.peek() != '>' && !m_in.starts_with("/>"))
                    ++m_in.pos;
                raw = m_in.input.substr(start, m_in.pos - start);
            } else if(!m_in.read_until(std::string_view(&quote, 1), raw)) {
                return fail("unterminated attribute value");
            }
            if(const auto lt = raw.find('<'); lt != std::string_view::npos && !m_options.lenient)
                return fail_at(start + lt, "'<' in an attribute value");
            // Literal white space becomes a space; "&#10;" stays a newline.
            std::string spaced_out = detail::normalize_newlines(raw);
            for(char& c : spaced_out)
                if(c == '\n' || c == '\t' || c == '\r')
                    c = ' ';
            std::string value;
            if(!decode(spaced_out, start, value))
                return false;
            if(!repeated)
                node.attributes.push_back({std::string(name), std::move(value)});
        }
    }

    bool lookup(std::string_view prefix, std::string_view& uri) const
    {
        for(auto it = m_bindings.rbegin(); it != m_bindings.rend(); ++it) {
            if(it->first == prefix) {
                uri = it->second;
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

    bool resolve(element& node, std::size_t tag_offset)
    {
        for(const auto& a : node.attributes) {
            if(a.name == "xmlns")
                m_bindings.emplace_back(std::string(), a.value);
            else if(a.name == "xmlns:" && !m_options.lenient)
                return fail_at(tag_offset, "empty namespace prefix");
            else if(a.name.size() > 6 && a.name.compare(0, 6, "xmlns:") == 0)
                m_bindings.emplace_back(a.name.substr(6), a.value);
        }
        const auto colon = node.name.find(':');
        const auto prefix = colon == std::string::npos ? std::string_view() : std::string_view(node.name).substr(0, colon);
        std::string_view uri;
        if(!lookup(prefix, uri) && !m_options.lenient)
            return fail_at(tag_offset, "undeclared namespace prefix in <" + node.name + ">");
        node.namespace_uri = uri;
        node.space = detail::classify(uri);
        if(m_options.lenient && prefix.empty() && !node.find_attribute("xmlns"))
            guess_namespace(node);
        for(const auto& a : node.attributes) {
            const auto at = a.name.find(':');
            if(at == std::string::npos || a.name.compare(0, 6, "xmlns:") == 0)
                continue;
            if(!lookup(std::string_view(a.name).substr(0, at), uri) && !m_options.lenient)
                return fail_at(tag_offset, "undeclared namespace prefix in " + a.name);
        }
        return true;
    }

    // What a browser would assume where a file does not declare its namespaces.
    void guess_namespace(element& node) const
    {
        const element* parent = m_stack.empty() ? nullptr : &m_stack.back().node;
        ns space = parent ? parent->space : node.space;
        if(node.name == "svg")
            space = ns::svg;
        else if(node.name == "math")
            space = ns::mathml;
        else if(parent && parent->space == ns::svg && detail::one_of(parent->local_name(), {"foreignObject", "desc", "title"}))
            space = ns::html;
        if(space == ns::other || space == ns::none)
            return;  // the declared URI, if any, is already right
        node.space = space;
        node.namespace_uri = detail::uri_of(space);
    }

    bool start_tag()
    {
        const auto begin = m_in.pos;
        ++m_in.pos;  // '<'
        const auto name = m_in.read_name();
        if(name.empty())
            return fail("expected an element name");
        if(m_stack.empty() && m_has_root && !m_options.lenient)
            return fail_at(begin, "a second root element");
        if(m_stack.size() >= m_options.max_depth)
            return fail_at(begin, "nesting is too deep");

        frame f;
        f.node.name = name;
        f.range.begin = begin;
        f.bindings_before = m_bindings.size();
        if(!attributes(f.node))
            return false;
        const bool self_closing = m_in.consume("/>");
        if(!self_closing && !m_in.consume(">"))
            return fail("expected '>'");
        if(!resolve(f.node, begin))
            return false;

        f.range.inner_begin = m_in.pos;
        m_has_root = true;
        const bool is_void = m_options.lenient && (f.node.space == ns::html || f.node.space == ns::svg)
            && detail::is_void_element(f.node.name);
        m_out.start_element(f.node);
        m_stack.push_back(std::move(f));
        if(self_closing || is_void)
            close(m_in.pos, m_in.pos);
        return true;
    }

    bool end_tag()
    {
        const auto inner_end = m_in.pos - 2;
        const auto name = m_in.read_name();
        m_in.skip_space();
        if(name.empty() || !m_in.consume(">")) {
            if(!m_options.lenient)
                return fail("malformed end tag");
            std::string_view junk;
            if(!m_in.read_until(">", junk))
                m_in.pos = m_in.input.size();
        }
        if(m_options.lenient) {
            // Close up to the nearest open element of that name; ignore a stray end tag.
            std::size_t i = m_stack.size();
            while(i > 0 && m_stack[i - 1].node.name != name)
                --i;
            if(i > 0) {
                while(m_stack.size() > i)
                    close(inner_end, inner_end);
                close(inner_end, m_in.pos);
            }
            return true;
        }
        if(m_stack.empty() || m_stack.back().node.name != name)
            return fail_at(inner_end, "unexpected </" + std::string(name) + ">");
        close(inner_end, m_in.pos);
        return true;
    }

    void close(std::size_t inner_end, std::size_t end)
    {
        frame& f = m_stack.back();
        f.range.inner_end = inner_end;
        f.range.end = end;
        m_out.end_element(f.node, f.range);
        m_bindings.resize(f.bindings_before);
        m_stack.pop_back();
    }

    scanner m_in;
    handler& m_out;
    const xml_options& m_options;
    parse_result m_result;
    std::vector<frame> m_stack;
    std::vector<std::pair<std::string, std::string>> m_bindings;
    bool m_has_root = false;
};

} // namespace

parse_result parse_xml(std::string_view input, handler& out, const xml_options& options)
{
    return xml_parser(input, out, options).run();
}

} // namespace htxml
