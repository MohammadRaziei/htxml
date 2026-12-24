#include "htxml/writer.h"

#include "common/html_rules.h"
#include "common/scanner.h"

#include <algorithm>
#include <set>

namespace htxml {
namespace {

/// `in` without the characters XML 1.0 cannot hold.
std::string xml_chars(std::string_view in)
{
    std::string out;
    out.reserve(in.size());
    for(std::size_t i = 0; i < in.size(); ++i) {
        const auto c = static_cast<unsigned char>(in[i]);
        if(c < 0x20 && c != '\t' && c != '\n' && c != '\r')
            continue;
        if(c == 0xEF && i + 2 < in.size() && static_cast<unsigned char>(in[i + 1]) == 0xBF
           && static_cast<unsigned char>(in[i + 2]) >= 0xBE) {  // U+FFFE, U+FFFF
            i += 2;
            continue;
        }
        out += in[i];
    }
    return out;
}

std::string encoded(char c)
{
    static constexpr char hex[] = "0123456789ABCDEF";
    const auto u = static_cast<unsigned char>(c);
    return std::string("_x00") + hex[u >> 4] + hex[u & 15] + '_';
}

/// A name with no ':' that XML accepts.
std::string ncname(std::string_view name)
{
    std::string out;
    for(std::size_t i = 0; i < name.size(); ++i) {
        const char c = name[i];
        const bool ok = c != ':' && (i == 0 ? detail::is_name_start(c) : detail::is_name_char(c));
        out += ok ? std::string(1, c) : encoded(c);
    }
    return out.empty() ? std::string("_") : out;
}

constexpr std::string_view xlink_uri = "http://www.w3.org/1999/xlink";

void escape(std::string& out, std::string_view in, bool in_attribute)
{
    for(char c : in) {
        if(c == '&') out += "&amp;";
        else if(c == '<') out += "&lt;";
        else if(c == '>' && !in_attribute) out += "&gt;";
        else if(c == '"' && in_attribute) out += "&quot;";
        else if(c == '\n' && in_attribute) out += "&#10;";
        else if(c == '\t' && in_attribute) out += "&#9;";
        else if(c == '\r') out += "&#13;";
        else out += c;
    }
}

} // namespace

std::string writer::str() const
{
    if(m_format == format::html)
        return m_out;
    if(m_roots == 1 && !m_loose_text)
        return m_prolog + m_out;
    return m_prolog + (m_out.empty() ? std::string("<root/>") : "<root>" + m_out + "</root>");
}

namespace {

/// ` SYSTEM "uri"` or ` PUBLIC "id" "uri"`, and nothing else.
bool is_external_id(std::string_view in) noexcept
{
    detail::scanner s{in};
    if(!s.skip_space())
        return false;
    int literals = 0;
    if(s.consume("SYSTEM"))
        literals = 1;
    else if(s.consume("PUBLIC"))
        literals = 2;
    for(int i = 0; i < literals; ++i) {
        if(!s.skip_space())
            return false;
        const char quote = s.peek();
        if(quote != '"' && quote != '\'')
            return false;
        ++s.pos;
        std::string_view body;
        if(!s.read_until(std::string_view(&quote, 1), body))
            return false;
        // The public identifier has a restricted alphabet.
        if(literals == 2 && i == 0)
            for(char c : body)
                if(!detail::is_alpha(c) && !detail::is_digit(c)
                   && std::string_view(" \r\n-'()+,./:=?;!*#@$_%").find(c) == std::string_view::npos)
                    return false;
    }
    s.skip_space();
    return literals != 0 && s.done();
}

} // namespace

void writer::finish_tag()
{
    if(m_pending)
        m_out += '>';
    m_pending = false;
}

bool writer::declared(std::string_view prefix, const open_element& self) const
{
    const auto in = [&](const open_element& o) {
        return std::find(o.prefixes.begin(), o.prefixes.end(), prefix) != o.prefixes.end();
    };
    return prefix == "xml" || in(self) || std::any_of(m_open.begin(), m_open.end(), in);
}

std::string writer::safe_name(std::string_view name, const open_element& self) const
{
    const auto colon = name.find(':');
    if(colon != std::string_view::npos) {
        const auto prefix = name.substr(0, colon);
        const auto local = name.substr(colon + 1);
        if(!local.empty() && declared(prefix, self))
            return std::string(prefix) + ':' + ncname(local);
    }
    return ncname(name);
}

void writer::put_text(std::string_view data, bool raw)
{
    finish_tag();
    if(raw)
        m_out += data;
    else if(m_format == format::xml)
        escape(m_out, xml_chars(data), false);
    else
        escape(m_out, data, false);
}

void writer::on_start(const element& e)
{
    finish_tag();
    const bool xml = m_format == format::xml;
    if(m_open.empty())
        ++m_roots;
    open_element self;
    self.default_uri = m_open.empty() ? std::string() : m_open.back().default_uri;

    bool needs_xlink = false;
    if(xml) {
        for(const auto& a : e.attributes())
            if(a.name().size() > 6 && a.name().compare(0, 6, "xmlns:") == 0 && !a.value().empty())
                self.prefixes.emplace_back(a.name().substr(6));
        for(const auto& a : e.attributes())
            needs_xlink = needs_xlink || (a.name().compare(0, 6, "xlink:") == 0 && !declared("xlink", self));
        if(needs_xlink)
            self.prefixes.push_back("xlink");
    }
    self.name = xml ? safe_name(e.name(), self) : std::string(e.name());

    m_out += '<';
    m_out += self.name;
    std::set<std::string> written;
    const auto put = [&](std::string_view name, std::string_view value) {
        if(xml && !written.insert(std::string(name)).second)
            return;  // two names became one
        m_out += ' ';
        m_out += name;
        m_out += "=\"";
        escape(m_out, value, true);
        m_out += '"';
    };
    for(const auto& a : e.attributes()) {
        if(!xml) {
            put(a.name(), a.value());
            continue;
        }
        const auto value = xml_chars(a.value());
        if(a.name() == "xmlns") {
            self.default_uri = value;
            put(a.name(), value);
        } else if(a.name().size() > 6 && a.name().compare(0, 6, "xmlns:") == 0 && !value.empty()) {
            put("xmlns:" + ncname(std::string_view(a.name()).substr(6)), value);
        } else {
            put(safe_name(a.name(), self), value);
        }
    }
    if(needs_xlink)
        put("xmlns:xlink", xlink_uri);
    // HTML input declares nothing: XML needs the namespace to be written out.
    if(xml && !e.attribute("xmlns") && self.name.find(':') == std::string::npos && e.namespace_uri() != self.default_uri) {
        self.default_uri = e.namespace_uri();
        put("xmlns", self.default_uri);
    }

    self.raw_text = !xml && e.space() == ns::html
        && detail::one_of(e.name(), {"script", "style", "xmp", "iframe", "noembed", "noframes"});
    m_open.push_back(std::move(self));
    m_pending = true;
}

void writer::on_end(const element& e, const source_range&)
{
    const bool empty = m_pending;
    m_pending = false;
    const std::string name = std::move(m_open.back().name);
    m_open.pop_back();
    if(empty) {
        if(m_format == format::html && e.space() == ns::html) {
            m_out += '>';
            if(detail::is_void_element(e.name()))
                return;
        } else {
            m_out += "/>";
            return;
        }
    }
    m_out += "</" + name + ">";
}

void writer::on_text(std::string_view data)
{
    if(m_open.empty() && data.find_first_not_of(" \t\r\n") != std::string_view::npos)
        m_loose_text = true;
    put_text(data, !m_open.empty() && m_open.back().raw_text);
}

void writer::on_cdata(std::string_view data)
{
    const bool allowed = m_format == format::xml && data.find("]]>") == std::string_view::npos;
    if(!allowed) {
        on_text(data);
        return;
    }
    finish_tag();
    m_loose_text = m_loose_text || m_open.empty();
    m_out += "<![CDATA[";
    m_out += xml_chars(data);
    m_out += "]]>";
}

void writer::on_comment(std::string_view data)
{
    finish_tag();
    m_out += "<!--";
    const std::string body = m_format == format::xml ? xml_chars(data) : std::string(data);
    const std::size_t start = m_out.size();
    if(!data.empty() && data.front() == '-')
        m_out += ' ';
    for(char c : body) {
        if(c == '-' && m_out.size() > start && m_out.back() == '-')
            m_out += ' ';  // "--" is not allowed inside a comment
        m_out += c;
    }
    if(!body.empty() && body.back() == '-')
        m_out += ' ';
    m_out += "-->";
}

void writer::on_doctype(std::string_view data)
{
    finish_tag();
    while(!data.empty() && detail::is_space(data.front()))
        data.remove_prefix(1);
    if(m_format == format::xml) {
        if(data.empty() || data.front() == ':' || !detail::is_name_start(data.front()))
            return;  // XML needs a root name
        // A name, at most "prefix:local".
        std::size_t end = 0;
        bool colon = false;
        for(; end < data.size() && detail::is_name_char(data[end]); ++end) {
            if(data[end] != ':')
                continue;
            if(colon || end + 1 >= data.size() || data[end + 1] == ':' || !detail::is_name_start(data[end + 1]))
                break;
            colon = true;
        }
        if(end < data.size() && data[end] == ':')
            data = data.substr(0, end);
        if(!is_external_id(data.substr(end)))
            data = data.substr(0, end);  // the name alone is always well-formed
    }
    const bool prolog = m_format == format::xml && m_roots == 0 && !m_loose_text;
    // XML allows one DOCTYPE, before the first element and any text.
    if(m_format == format::xml && (!prolog || m_prolog.find("<!DOCTYPE ") != std::string::npos))
        return;
    std::string& out = prolog ? m_prolog : m_out;
    out += "<!DOCTYPE ";
    out += data;
    out += '>';
}

void writer::on_instruction(std::string_view target, std::string_view data)
{
    finish_tag();
    std::string& out = m_format == format::xml && m_roots == 0 && !m_loose_text ? m_prolog : m_out;
    out += "<?";
    out += target;
    out += ' ';
    out += data;
    out += "?>";
}

} // namespace htxml
