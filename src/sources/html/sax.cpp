#include "htxml/sax.h"

#include "common/entities.h"
#include "html/foreign.h"
#include "html/tag.h"
#include "common/html_rules.h"
#include "common/namespaces.h"
#include "common/scanner.h"

#include <set>

namespace htxml {
namespace {

using detail::one_of;
using detail::scanner;

struct frame {
    detail::tag node;
    source_range range;
};

bool is_heading(std::string_view n) noexcept { return n.size() == 2 && n[0] == 'h' && n[1] >= '1' && n[1] <= '6'; }

/// An implied end tag never reaches past one of these.
bool is_scope_boundary(const detail::tag& e) noexcept
{
    return e.space != ns::html
        || one_of(e.name, {"html", "table", "td", "th", "template", "button", "object", "caption", "marquee"});
}

class html_parser {
public:
    html_parser(std::string_view input, sax_handler& out, std::size_t max_depth)
        : m_in{input}, m_out(out), m_max_depth(max_depth)
    {
    }

    parse_result run()
    {
        m_in.consume("\xEF\xBB\xBF");
        while(!m_in.done() && m_result.ok) {
            if(m_in.peek() == '<' && opens_markup())
                markup();
            else
                text();
        }
        if(m_result.ok)
            while(!m_stack.empty())
                close(m_in.input.size(), m_in.input.size());
        return m_result;
    }

private:
    bool opens_markup() const noexcept
    {
        const char c = m_in.peek(1);
        return detail::is_alpha(c) || c == '/' || c == '!' || c == '?';
    }

    std::string decode(std::string_view raw, detail::entity_set set = detail::entity_set::html_text) const
    {
        std::string out;
        std::size_t at = 0;
        detail::decode_entities(detail::normalize_newlines(raw), set, false, out, at);
        return out;
    }

    void text()
    {
        const auto start = m_in.pos;
        do {
            const auto next = m_in.input.find('<', m_in.pos + 1);
            m_in.pos = next == std::string_view::npos ? m_in.input.size() : next;
        } while(!m_in.done() && !opens_markup());
        m_out.on_text(decode(m_in.input.substr(start, m_in.pos - start)));
    }

    bool in_foreign() const noexcept { return !m_stack.empty() && m_stack.back().node.space != ns::html; }
    const detail::tag* current() const noexcept { return m_stack.empty() ? nullptr : &m_stack.back().node; }

    // Leaves SVG/MathML content: close up to the nearest HTML element or integration point.
    void break_out(std::size_t at)
    {
        while(in_foreign() && !detail::is_integration_point(m_stack.back().node))
            close(at, at);
    }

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
        const auto begin = m_in.pos;
        if(m_in.consume("<!--")) {
            m_out.on_comment(rest_until("-->"));
        } else if(in_foreign() && m_in.consume("<![CDATA[")) {
            m_out.on_cdata(detail::normalize_newlines(rest_until("]]>")));
        } else if(m_in.consume("<!")) {
            const auto body = rest_until(">");
            if(detail::to_lower(body.substr(0, 7)) == "doctype")
                m_out.on_doctype(body.substr(7));
            else
                m_out.on_comment(body);
        } else if(m_in.consume("<?")) {
            m_out.on_comment(rest_until(">"));
        } else if(m_in.consume("</")) {
            if(detail::is_alpha(m_in.peek()))
                end_tag(begin);
            else
                m_out.on_comment(rest_until(">"));
        } else {
            start_tag();
        }
    }

    std::string read_tag_name()
    {
        const auto start = m_in.pos;
        while(!m_in.done() && !detail::is_space(m_in.peek()) && m_in.peek() != '/' && m_in.peek() != '>')
            ++m_in.pos;
        return detail::to_lower(m_in.input.substr(start, m_in.pos - start));
    }

    /// Reads attributes and the closing '>'. False when the input ends inside the tag.
    bool attributes(std::vector<detail::tag::owned_attribute>& out, bool& self_closing)
    {
        std::set<std::string> seen;
        for(;;) {
            m_in.skip_space();
            if(m_in.done())
                return false;
            if(m_in.consume(">"))
                return true;
            if(m_in.consume("/>")) {
                self_closing = true;
                return true;
            }
            if(m_in.consume("/"))
                continue;
            const auto start = m_in.pos++;
            while(!m_in.done() && !detail::is_space(m_in.peek()) && !one_of(m_in.input.substr(m_in.pos, 1), {"=", "/", ">"}))
                ++m_in.pos;
            auto name = detail::to_lower(m_in.input.substr(start, m_in.pos - start));
            std::string value;
            m_in.skip_space();
            if(m_in.consume("=")) {
                m_in.skip_space();
                const char quote = m_in.peek();
                if(quote == '"' || quote == '\'') {
                    ++m_in.pos;
                    value = decode(rest_until(std::string_view(&quote, 1)), detail::entity_set::html_attribute);
                } else {
                    const auto from = m_in.pos;
                    while(!m_in.done() && !detail::is_space(m_in.peek()) && m_in.peek() != '>')
                        ++m_in.pos;
                    value = decode(m_in.input.substr(from, m_in.pos - from), detail::entity_set::html_attribute);
                }
            }
            if(seen.insert(name).second)
                out.push_back({std::move(name), std::move(value)});
        }
    }

    /// Closes the nearest open `names` element, if no boundary (or `stop`) is in between.
    void close_implied(std::initializer_list<std::string_view> names, std::initializer_list<std::string_view> stop,
                       std::size_t at)
    {
        for(std::size_t i = m_stack.size(); i-- > 0;) {
            const detail::tag& e = m_stack[i].node;
            if(e.space == ns::html && one_of(e.name, names)) {
                while(m_stack.size() > i)
                    close(at, at);
                return;
            }
            if(is_scope_boundary(e) || one_of(e.name, stop))
                return;
        }
    }

    void implied_end_tags(std::string_view name, std::size_t at)
    {
        if(one_of(name, {"address", "article", "aside", "blockquote", "center", "details", "dialog", "dir", "div", "dl",
                         "fieldset", "figcaption", "figure", "footer", "header", "hr", "main", "menu", "nav", "ol", "p",
                         "pre", "section", "summary", "table", "ul", "li", "dd", "dt", "form"})
           || is_heading(name))
            close_implied({"p"}, {}, at);
        if(name == "li")
            close_implied({"li"}, {"ul", "ol", "menu"}, at);
        else if(name == "dd" || name == "dt")
            close_implied({"dd", "dt"}, {"dl"}, at);
        else if(name == "option")
            close_implied({"option"}, {"select"}, at);
        else if(name == "optgroup") {
            close_implied({"option"}, {"select"}, at);
            close_implied({"optgroup"}, {"select"}, at);
        } else if(is_heading(name)) {
            if(!m_stack.empty() && is_heading(m_stack.back().node.name))
                close(at, at);
        } else if(name == "tr")
            close_table_part({"tr"}, at);
        else if(name == "td" || name == "th")
            close_table_part({"td", "th"}, at);
        else if(name == "tbody" || name == "thead" || name == "tfoot")
            close_table_part({"tbody", "thead", "tfoot"}, at);
    }

    // Table parts are scope boundaries themselves, so search up to the enclosing table.
    void close_table_part(std::initializer_list<std::string_view> names, std::size_t at)
    {
        for(std::size_t i = m_stack.size(); i-- > 0;) {
            const detail::tag& e = m_stack[i].node;
            if(e.space != ns::html || e.name == "table")
                return;
            if(one_of(e.name, names)) {
                while(m_stack.size() > i)
                    close(at, at);
                return;
            }
        }
    }

    void start_tag()
    {
        const auto begin = m_in.pos;
        ++m_in.pos;  // '<'
        detail::tag node;
        node.name = read_tag_name();
        bool self_closing = false;
        if(!attributes(node.attributes, self_closing))
            return;  // a tag cut off by the end of the input is dropped
        node.space = detail::child_namespace(current(), node.name);
        if(node.space != ns::html && in_foreign() && detail::breaks_out(node.name, node.attributes)
           && !detail::is_integration_point(*current())) {
            break_out(begin);
            node.space = detail::child_namespace(current(), node.name);
        }
        node.namespace_uri = detail::uri_of(node.space);

        if(node.space != ns::html) {
            detail::fix_foreign_case(node);
            open(std::move(node), begin, self_closing);  // "/>" counts here, not in HTML
            return;
        }
        implied_end_tags(node.name, begin);
        const std::string name = node.name;
        const bool is_void = detail::is_void_element(name);
        open(std::move(node), begin, is_void);
        if(!is_void && m_result.ok)
            raw_text(name);
    }

    // The content of these is not markup: it ends only at their own end tag.
    void raw_text(const std::string& name)
    {
        const bool escapable = name == "textarea" || name == "title";
        if(!escapable && !one_of(name, {"script", "style", "xmp", "iframe", "noembed", "noframes"}))
            return;
        if(name == "textarea" && !m_in.consume("\r\n"))
            m_in.consume("\n");
        const auto start = m_in.pos;
        auto end = start;
        for(;; ++end) {
            end = m_in.input.find("</", end);
            if(end == std::string_view::npos) {
                end = m_in.input.size();
                break;
            }
            const auto after = end + 2 + name.size();
            if(detail::to_lower(m_in.input.substr(end + 2, name.size())) == name && after < m_in.input.size()
               && (detail::is_space(m_in.input[after]) || m_in.input[after] == '/' || m_in.input[after] == '>'))
                break;
        }
        const auto raw = m_in.input.substr(start, end - start);
        m_in.pos = end;
        if(!raw.empty())
            m_out.on_text(escapable ? decode(raw) : detail::normalize_newlines(raw));
    }

    void open(detail::tag node, std::size_t begin, bool closed)
    {
        if(m_stack.size() >= m_max_depth) {
            m_result = detail::make_error(m_in.input, begin, "nesting is too deep");
            return;
        }
        source_range range;
        range.begin = begin;
        range.inner_begin = m_in.pos;
        m_views.clear();
        for(const auto& a : node.attributes)
            m_views.emplace_back(a.name, a.value);
        m_out.on_start({node.name, node.space, node.namespace_uri, {m_views.data(), m_views.size()}});
        m_stack.push_back({std::move(node), range});
        if(closed)
            close(m_in.pos, m_in.pos);
    }

    void end_tag(std::size_t begin)
    {
        const auto name = read_tag_name();
        rest_until(">");
        if(in_foreign() && (name == "br" || name == "p"))
            break_out(begin);
        for(std::size_t i = m_stack.size(); i-- > 0;) {
            if(detail::to_lower(m_stack[i].node.name) == name) {
                while(m_stack.size() > i + 1)
                    close(begin, begin);
                close(begin, m_in.pos);
                return;
            }
            // HTML inside foreignObject cannot close an element outside it.
            if(detail::is_integration_point(m_stack[i].node))
                break;
        }
        if(name == "br" || name == "p") {  // browsers turn </br> into <br> and a lone </p> into <p></p>
            detail::tag node;
            node.name = name;
            node.space = ns::html;
            node.namespace_uri = detail::html_uri;
            open(std::move(node), begin, true);
        }
    }

    void close(std::size_t inner_end, std::size_t end)
    {
        frame& f = m_stack.back();
        f.range.inner_end = inner_end;
        f.range.end = end;
        m_out.on_end({f.node.name, f.node.space, f.node.namespace_uri}, f.range);
        m_stack.pop_back();
    }

    scanner m_in;
    sax_handler& m_out;
    const std::size_t m_max_depth;
    parse_result m_result;
    std::vector<frame> m_stack;
    std::vector<attribute> m_views;  ///< of the tag being reported
};

} // namespace

parse_result html_sax::parse(sax_handler& out) const
{
    return html_parser(m_input, out, m_max_depth).run();
}

} // namespace htxml
