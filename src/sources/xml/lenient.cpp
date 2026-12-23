#include "xml/lenient.h"

#include "common/entities.h"
#include "common/html_rules.h"
#include "common/namespaces.h"
#include "common/scanner.h"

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

class lenient_parser {
public:
    lenient_parser(std::string_view input, sax_handler& out, std::size_t max_depth)
        : m_in{input}, m_out(out), m_max_depth(max_depth)
    {
    }

    parse_result run()
    {
        m_in.consume("\xEF\xBB\xBF");
        while(!m_in.done() && m_result.ok) {
            if(m_in.peek() == '<')
                markup();
            else
                text();
        }
        if(!m_result.ok)
            return m_result;
        while(!m_stack.empty())
            close(m_in.pos, m_in.pos);
        return m_result;
    }

private:
    bool fail(std::size_t offset, const char* message)
    {
        m_result = detail::make_error(m_in.input, offset, message);
        return false;
    }

    static std::string decode(std::string_view raw)
    {
        std::string out;
        std::size_t at = 0;
        detail::decode_entities(raw, detail::entity_set::html, false, out, at);  // never fails
        return out;
    }

    void text()
    {
        const auto start = m_in.pos;
        auto end = m_in.input.find('<', start + (m_in.peek() == '<' ? 1 : 0));
        if(end == std::string_view::npos)
            end = m_in.input.size();
        m_in.pos = end;
        if(!m_stack.empty())  // outside the root it is dropped
            m_out.on_text(detail::normalize_newlines(decode(m_in.input.substr(start, end - start))));
    }

    /// Whatever is left unterminated runs to the end of the input.
    std::string_view rest_until(std::string_view end)
    {
        std::string_view body;
        if(!m_in.read_until(end, body)) {
            body = m_in.input.substr(m_in.pos);
            m_in.pos = m_in.input.size();
        }
        return body;
    }

    void markup()
    {
        if(m_in.consume("<!--"))
            m_out.on_comment(rest_until("-->"));
        else if(m_in.consume("<![CDATA["))
            m_out.on_cdata(detail::normalize_newlines(rest_until("]]>")));
        else if(m_in.consume("<!DOCTYPE"))
            doctype();
        else if(m_in.consume("<?"))
            instruction();
        else if(m_in.consume("</"))
            end_tag();
        else if(detail::is_name_start(m_in.peek(1)))
            start_tag();
        else
            text();  // "a < b"
    }

    void doctype()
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
                break;
            }
        }
        m_out.on_doctype(m_in.input.substr(start, m_in.pos - start));
        if(!m_in.done())
            ++m_in.pos;
    }

    void instruction()
    {
        const auto target = m_in.read_name();
        m_in.skip_space();
        const auto data = rest_until("?>");
        if(!target.empty() && target != "xml")
            m_out.on_instruction(target, data);
    }

    void attributes(element& node)
    {
        std::set<std::string_view> seen;
        for(;;) {
            m_in.skip_space();
            if(m_in.done() || m_in.peek() == '>' || m_in.starts_with("/>"))
                return;
            const auto name = m_in.read_name();
            if(name.empty()) {
                ++m_in.pos;  // skip the junk byte
                continue;
            }
            const bool repeated = !seen.insert(name).second;
            m_in.skip_space();
            std::string_view raw;
            if(m_in.consume("=")) {
                m_in.skip_space();
                const char quote = m_in.peek();
                if(quote == '"' || quote == '\'') {
                    ++m_in.pos;
                    raw = rest_until(std::string_view(&quote, 1));
                } else {
                    const auto start = m_in.pos;
                    while(!m_in.done() && !detail::is_space(m_in.peek()) && m_in.peek() != '>' && !m_in.starts_with("/>"))
                        ++m_in.pos;
                    raw = m_in.input.substr(start, m_in.pos - start);
                }
            }
            if(repeated)
                continue;
            std::string value = detail::normalize_newlines(raw);
            for(char& c : value)
                if(c == '\n' || c == '\t')
                    c = ' ';
            node.attributes.push_back({std::string(name), decode(value)});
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

    void resolve(element& node)
    {
        for(const auto& a : node.attributes) {
            if(a.name == "xmlns")
                m_bindings.emplace_back(std::string(), a.value);
            else if(a.name.size() > 6 && a.name.compare(0, 6, "xmlns:") == 0)
                m_bindings.emplace_back(a.name.substr(6), a.value);
        }
        const auto colon = node.name.find(':');
        const auto prefix = colon == std::string::npos ? std::string_view() : std::string_view(node.name).substr(0, colon);
        std::string_view uri;
        lookup(prefix, uri);  // an undeclared prefix has no namespace
        node.namespace_uri = uri;
        node.space = detail::classify(uri);
        if(prefix.empty() && !node.find_attribute("xmlns"))
            guess_namespace(node);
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

    void start_tag()
    {
        const auto begin = m_in.pos;
        ++m_in.pos;  // '<'
        const auto name = m_in.read_name();
        if(m_stack.size() >= m_max_depth) {
            fail(begin, "nesting is too deep");
            return;
        }
        frame f;
        f.node.name = name;
        f.range.begin = begin;
        f.bindings_before = m_bindings.size();
        attributes(f.node);
        const bool self_closing = m_in.consume("/>");
        if(!self_closing && !m_in.consume(">"))
            return;  // a tag cut off by the end of the input is dropped
        resolve(f.node);

        f.range.inner_begin = m_in.pos;
        const bool is_void = (f.node.space == ns::html || f.node.space == ns::svg)
            && detail::is_void_element(f.node.name);
        m_out.on_start(f.node);
        m_stack.push_back(std::move(f));
        if(self_closing || is_void)
            close(m_in.pos, m_in.pos);
    }

    // Close up to the nearest open element of that name; ignore a stray end tag.
    void end_tag()
    {
        const auto inner_end = m_in.pos - 2;
        const auto name = m_in.read_name();
        rest_until(">");
        std::size_t i = m_stack.size();
        while(i > 0 && m_stack[i - 1].node.name != name)
            --i;
        if(i == 0)
            return;
        while(m_stack.size() > i)
            close(inner_end, inner_end);
        close(inner_end, m_in.pos);
    }

    void close(std::size_t inner_end, std::size_t end)
    {
        frame& f = m_stack.back();
        f.range.inner_end = inner_end;
        f.range.end = end;
        m_out.on_end(f.node, f.range);
        m_bindings.resize(f.bindings_before);
        m_stack.pop_back();
    }

    scanner m_in;
    sax_handler& m_out;
    const std::size_t m_max_depth;
    parse_result m_result;
    std::vector<frame> m_stack;
    std::vector<std::pair<std::string, std::string>> m_bindings;
};

} // namespace

namespace detail {

parse_result parse_lenient_xml(std::string_view input, sax_handler& out, std::size_t max_depth)
{
    return lenient_parser(input, out, max_depth).run();
}

} // namespace detail
} // namespace htxml
