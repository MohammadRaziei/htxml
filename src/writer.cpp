#include "htxml/writer.h"

#include "html_rules.h"
#include "scanner.h"

namespace htxml {
namespace {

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

void writer::finish_tag()
{
    if(m_pending)
        m_out += '>';
    m_pending = false;
}

void writer::start_element(const element& e)
{
    finish_tag();
    m_out += '<';
    m_out += e.name;
    for(const auto& a : e.attributes) {
        m_out += ' ';
        m_out += a.name;
        m_out += "=\"";
        escape(m_out, a.value, true);
        m_out += '"';
    }

    std::string scope = m_open.empty() ? std::string() : m_open.back().default_uri;
    if(const auto* declared = e.find_attribute("xmlns")) {
        scope = *declared;
    } else if(m_format == format::xml && e.name.find(':') == std::string::npos && e.namespace_uri != scope) {
        // HTML input declares nothing: XML needs the namespace to be written out.
        scope = e.namespace_uri;
        m_out += " xmlns=\"";
        escape(m_out, scope, true);
        m_out += '"';
    }
    const bool raw = m_format == format::html && e.space == ns::html
        && detail::one_of(e.name, {"script", "style", "xmp", "iframe", "noembed", "noframes"});
    m_open.push_back({std::move(scope), raw});
    m_pending = true;
}

void writer::end_element(const element& e, const source_range&)
{
    const bool empty = m_pending;
    m_pending = false;
    m_open.pop_back();
    if(empty) {
        if(m_format == format::html && e.space == ns::html) {
            m_out += '>';
            if(detail::is_void_element(e.name))
                return;
        } else {
            m_out += "/>";
            return;
        }
    }
    m_out += "</" + e.name + ">";
}

void writer::text(std::string_view data)
{
    finish_tag();
    if(!m_open.empty() && m_open.back().raw_text)
        m_out += data;
    else
        escape(m_out, data, false);
}

void writer::cdata(std::string_view data)
{
    const bool allowed = m_format == format::xml && data.find("]]>") == std::string_view::npos;
    if(!allowed) {
        text(data);
        return;
    }
    finish_tag();
    m_out += "<![CDATA[";
    m_out += data;
    m_out += "]]>";
}

void writer::comment(std::string_view data)
{
    finish_tag();
    m_out += "<!--";
    for(char c : data) {
        if(c == '-' && m_out.back() == '-' && m_out[m_out.size() - 2] != '!')
            m_out += ' ';  // "--" is not allowed inside a comment
        m_out += c;
    }
    if(!data.empty() && data.back() == '-')
        m_out += ' ';
    m_out += "-->";
}

void writer::doctype(std::string_view data)
{
    finish_tag();
    while(!data.empty() && detail::is_space(data.front()))
        data.remove_prefix(1);
    m_out += "<!DOCTYPE ";
    m_out += data;
    m_out += '>';
}

void writer::processing_instruction(std::string_view target, std::string_view data)
{
    finish_tag();
    m_out += "<?";
    m_out += target;
    m_out += ' ';
    m_out += data;
    m_out += "?>";
}

} // namespace htxml
