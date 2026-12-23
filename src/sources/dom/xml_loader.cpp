// Strict XML straight into the tree, in one pass: no events, no element stack (the tree is the stack),
// and strings that need no decoding stay where they are in the input.
#include "common/entities.h"
#include "common/namespaces.h"
#include "dom/storage.h"
#include "xml/lexer.h"

#include <cstring>
#include <new>

namespace htxml {
namespace {

using detail::name_end;
using detail::skip_space;
using detail::is_byte;

inline bool has(const char* p, const char* end, char c) noexcept
{
    return p != end && std::memchr(p, c, static_cast<std::size_t>(end - p));
}

inline std::string_view view(const char* p, const char* end) noexcept
{
    return {p, static_cast<std::size_t>(end - p)};
}

} // namespace

class document::xml_loader {
public:
    xml_loader(document& doc, std::string_view input, std::size_t max_depth)
        : m_doc(doc), m_input(input), m_p(input.data()), m_end(input.data() + input.size()),
          m_max_depth(max_depth), m_current(doc.m_root)
    {
    }

    parse_result run()
    {
        if(starts("\xEF\xBB\xBF"))
            m_p += 3;
        while(m_p != m_end) {
            const bool ok = *m_p == '<' ? markup() : text();
            if(!ok)
                return m_result;
        }
        if(m_depth)
            fail(m_p, "unclosed element");
        else if(!m_has_root)
            fail(m_p, "no root element");
        return m_result;
    }

private:
    struct binding {
        std::string_view prefix;
        const std::string_view* uri;
        std::size_t depth;
    };

    bool fail(const char* at, const char* message)
    {
        m_result = detail::make_error(m_input, static_cast<std::size_t>(at - m_input.data()), message);
        return false;
    }

    bool starts(std::string_view s) const noexcept
    {
        return static_cast<std::size_t>(m_end - m_p) >= s.size() && std::memcmp(m_p, s.data(), s.size()) == 0;
    }

    node& add(node_type type) { return m_doc.append(*m_current, type); }

    static void name(node& n, std::string_view s) noexcept
    {
        n.m_name = s.data();
        n.m_name_size = static_cast<std::uint32_t>(s.size());
    }

    static void value(node& n, std::string_view s) noexcept
    {
        n.m_value = s.data();
        n.m_extra = static_cast<std::uint32_t>(s.size());
    }

    /// `raw` with line ends normalized and references decoded, copied into the document.
    bool decode(const char* p, const char* end, bool attribute, std::string_view& out)
    {
        std::string plain = detail::normalize_newlines(view(p, end));
        if(attribute)
            for(char& c : plain)
                if(c == '\n' || c == '\t')
                    c = ' ';
        m_scratch.clear();
        std::size_t at = 0;
        if(!detail::decode_entities(plain, detail::entity_set::xml, true, m_scratch, at))
            return fail(p, "unknown or malformed entity");
        out = m_doc.store(m_scratch);
        return true;
    }

    bool text()
    {
        const char* start = m_p;
        const auto* stop = static_cast<const char*>(std::memchr(start, '<', static_cast<std::size_t>(m_end - start)));
        m_p = stop ? stop : m_end;
        const bool blank = skip_space(start, m_p) == m_p;
        if(!m_depth)
            return blank || fail(start, "text outside the root element");
        if(blank && m_doc.m_skip_blank)
            return true;
        std::string_view data = view(start, m_p);
        if((has(start, m_p, '&') || has(start, m_p, '\r')) && !decode(start, m_p, false, data))
            return false;
        value(add(node_type::text), data);
        return true;
    }

    /// The text before `terminator`, consuming both.
    bool until(std::string_view terminator, std::string_view& out)
    {
        const auto rest = view(m_p, m_end);
        const auto at = rest.find(terminator);
        if(at == std::string_view::npos)
            return fail(m_p, "unterminated markup");
        out = rest.substr(0, at);
        m_p += at + terminator.size();
        return true;
    }

    bool markup()
    {
        const char next = m_end - m_p > 1 ? m_p[1] : '\0';
        if(next == '/')
            return end_tag();
        if(next != '!' && next != '?')
            return start_tag();

        std::string_view body;
        if(starts("<!--")) {
            m_p += 4;
            if(!until("-->", body))
                return false;
            value(add(node_type::comment), body);
            return true;
        }
        if(starts("<![CDATA[")) {
            if(!m_depth)
                return fail(m_p, "CDATA outside the root element");
            m_p += 9;
            if(!until("]]>", body))
                return false;
            if(has(body.data(), body.data() + body.size(), '\r'))
                body = m_doc.store(detail::normalize_newlines(body));
            value(add(node_type::cdata), body);
            return true;
        }
        if(starts("<!DOCTYPE"))
            return doctype();
        if(next == '?')
            return instruction();
        return fail(m_p, "expected an element name");
    }

    bool doctype()
    {
        const char* start = m_p += 9;
        int depth = 0;
        char quote = 0;
        for(; m_p != m_end; ++m_p) {
            const char c = *m_p;
            if(quote) {
                if(c == quote) quote = 0;
            } else if(c == '"' || c == '\'') {
                quote = c;
            } else if(c == '[') {
                ++depth;
            } else if(c == ']') {
                --depth;
            } else if(c == '>' && depth <= 0) {
                value(add(node_type::doctype), view(start, m_p));
                ++m_p;
                return true;
            }
        }
        return fail(start, "unterminated DOCTYPE");
    }

    bool instruction()
    {
        const char* target = m_p + 2;
        const char* target_end = name_end(target, m_end);
        if(target_end == target)
            return fail(m_p, "expected a processing instruction target");
        m_p = skip_space(target_end, m_end);
        std::string_view data;
        if(!until("?>", data))
            return false;
        if(view(target, target_end) != "xml") {
            node& n = add(node_type::processing_instruction);
            name(n, view(target, target_end));
            value(n, data);
        }
        return true;
    }

    bool attributes(node& element, bool& self_closing, bool& declares, bool& prefixed)
    {
        attribute_node* first = nullptr;
        attribute_node** link = &first;
        std::size_t count = 0;
        const char* p = m_p;
        for(;;) {
            const char* before = p;
            p = skip_space(p, m_end);
            if(p == m_end)
                return fail(p, "unterminated tag");
            if(*p == '>') {
                ++p;
                break;
            }
            if(*p == '/') {
                if(m_end - p < 2 || p[1] != '>')
                    return fail(p, "expected '>'");
                p += 2;
                self_closing = true;
                break;
            }
            if(p == before)
                return fail(p, "expected whitespace before an attribute");
            const char* key_end = name_end(p, m_end);
            if(key_end == p)
                return fail(p, "expected an attribute name");
            const auto key = view(p, key_end);
            p = skip_space(key_end, m_end);
            if(p == m_end || *p != '=')
                return fail(p, "expected '='");
            p = skip_space(p + 1, m_end);
            if(p == m_end || (*p != '"' && *p != '\''))
                return fail(p, "expected a quoted value");
            const char quote = *p++;
            const char* start = p;
            bool plain = true;
            for(;;) {
                while(p != m_end && !is_byte(*p, detail::value_stop_byte))
                    ++p;
                if(p == m_end)
                    return fail(start, "unterminated attribute value");
                if(*p == quote)
                    break;
                if(*p == '<')
                    return fail(p, "'<' in an attribute value");
                plain = plain && (*p == '"' || *p == '\'');
                ++p;
            }
            std::string_view content = view(start, p++);
            if(!plain && !decode(start, start + content.size(), true, content))
                return false;

            for(const char c : key)
                prefixed = prefixed || c == ':';
            declares = declares || (key.size() >= 5 && key[0] == 'x' && key.compare(0, 5, "xmlns") == 0);
            auto* a = ::new(m_doc.m_storage->allocate(sizeof(attribute_node))) attribute_node();
            a->m_name = key.data();
            a->m_name_size = static_cast<std::uint32_t>(key.size());
            a->m_value = content.data();
            a->m_value_size = static_cast<std::uint32_t>(content.size());
            *link = a;
            link = &a->m_next;
            ++count;
        }
        m_p = p;
        element.m_attributes = first;
        return count < 2 || unique(first, count);
    }

    bool unique(const attribute_node* first, std::size_t count)
    {
        if(count <= 16) {
            for(const auto* a = first->m_next; a; a = a->m_next)
                for(const auto* b = first; b != a; b = b->m_next)
                    if(a->name() == b->name())
                        return fail(m_p, "duplicate attribute");
            return true;
        }
        std::vector<std::string_view> names;
        for(const auto* a = first; a; a = a->m_next)
            names.push_back(a->name());
        std::sort(names.begin(), names.end());
        return std::adjacent_find(names.begin(), names.end()) == names.end() || fail(m_p, "duplicate attribute");
    }

    bool lookup(std::string_view prefix, const std::string_view*& uri)
    {
        for(auto it = m_bindings.rbegin(); it != m_bindings.rend(); ++it) {
            if(it->prefix == prefix) {
                uri = it->uri;
                return true;
            }
        }
        uri = prefix == "xml" ? m_doc.intern(detail::xml_uri) : nullptr;
        return prefix.empty() || uri;
    }

    bool declare(const node& element)
    {
        for(const auto* a = element.m_attributes; a; a = a->m_next) {
            const auto key = a->name();
            if(key == "xmlns:")
                return fail(m_p, "empty namespace prefix");
            if(key == "xmlns")
                m_bindings.push_back({{}, m_doc.intern(a->value()), m_depth});
            else if(key.compare(0, 6, "xmlns:") == 0)
                m_bindings.push_back({key.substr(6), m_doc.intern(a->value()), m_depth});
        }
        return true;
    }

    bool start_tag()
    {
        const char* begin = m_p;
        const char* stop = name_end(begin + 1, m_end);
        if(stop == begin + 1)
            return fail(begin, "expected an element name");
        if(!m_depth && m_has_root)
            return fail(begin, "a second root element");
        if(m_depth >= m_max_depth)
            return fail(begin, "nesting is too deep");
        const auto tag = view(begin + 1, stop);
        node& n = add(node_type::element);
        name(n, tag);
        n.m_extra = static_cast<std::uint32_t>(begin - m_input.data());
        m_p = stop;
        ++m_depth;
        m_has_root = true;

        bool self_closing = false, declares = false, prefixed = false;
        if(m_p != m_end && *m_p == '>')
            ++m_p;
        else if(!attributes(n, self_closing, declares, prefixed))
            return false;

        if(declares && !declare(n))
            return false;
        const auto colon = has(tag.data(), tag.data() + tag.size(), ':') ? tag.find(':') : std::string_view::npos;
        if(!declares && colon == std::string_view::npos && m_current->m_type == node_type::element) {
            n.m_space = m_current->m_space;  // nothing changes: the parent's default namespace
            n.m_uri = m_default;
        } else {
            const std::string_view* uri = nullptr;
            if(!lookup(colon == std::string_view::npos ? std::string_view() : tag.substr(0, colon), uri))
                return fail(begin, "undeclared namespace prefix");
            n.m_uri = uri;
            n.m_space = uri ? detail::classify(*uri) : ns::none;
        }
        if(prefixed) {
            for(const auto* a = n.m_attributes; a; a = a->m_next) {
                const auto key = a->name();
                const auto at = key.find(':');
                const std::string_view* ignored = nullptr;
                if(at != std::string_view::npos && key.compare(0, 6, "xmlns:") != 0 && !lookup(key.substr(0, at), ignored))
                    return fail(begin, "undeclared namespace prefix");
            }
        }

        const auto* outer = m_default;
        lookup({}, m_default);
        if(self_closing) {
            m_default = outer;
            close(n);
        } else {
            m_current = &n;
        }
        return true;
    }

    void close(node& n) noexcept
    {
        n.m_end = static_cast<std::uint32_t>(m_p - m_input.data());
        while(!m_bindings.empty() && m_bindings.back().depth == m_depth)
            m_bindings.pop_back();
        --m_depth;
    }

    bool end_tag()
    {
        const char* start = m_p;
        const auto expected = m_current->name();  // empty at the top level
        const char* p = start + 2;
        if(expected.empty() || static_cast<std::size_t>(m_end - p) <= expected.size()
           || std::memcmp(p, expected.data(), expected.size()) != 0)
            return fail(start, "unexpected end tag");
        p = skip_space(p + expected.size(), m_end);
        if(p == m_end || *p != '>')
            return fail(start, "malformed end tag");
        m_p = p + 1;
        const bool declared = !m_bindings.empty() && m_bindings.back().depth == m_depth;
        close(*m_current);
        m_current = m_current->m_parent;
        if(declared)
            lookup({}, m_default);
        return true;
    }

    document& m_doc;
    const std::string_view m_input;
    const char* m_p;
    const char* const m_end;
    const std::size_t m_max_depth;
    node* m_current;
    std::size_t m_depth = 0;
    bool m_has_root = false;
    const std::string_view* m_default = nullptr;  ///< the default namespace inside m_current
    std::vector<binding> m_bindings;
    std::string m_scratch;
    parse_result m_result;
};

parse_result document::load_strict_xml(std::string_view input, std::size_t max_depth)
{
    return xml_loader(*this, input, max_depth).run();
}

} // namespace htxml
