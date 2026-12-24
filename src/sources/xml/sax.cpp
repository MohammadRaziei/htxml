#include "htxml/reader.h"
#include "htxml/sax.h"

namespace htxml {

parse_result xml_sax::parse(sax_handler& out) const
{
    // Parsing is the reader's work: its views go straight to the handler.
    xml_reader reader(m_input);
    reader.lenient(m_lenient).max_depth(m_max_depth);
    while(const event e = reader.next()) {
        switch(e.type()) {
        case event_type::start_element:
            out.on_start({e.name(), e.space(), e.namespace_uri(), e.attributes()});
            break;
        case event_type::end_element: out.on_end({e.name(), e.space(), e.namespace_uri()}, e.range()); break;
        case event_type::text: out.on_text(e.value()); break;
        case event_type::cdata: out.on_cdata(e.value()); break;
        case event_type::comment: out.on_comment(e.value()); break;
        case event_type::doctype: out.on_doctype(e.value()); break;
        case event_type::processing_instruction: out.on_instruction(e.name(), e.value()); break;
        case event_type::none: break;
        }
    }
    return reader.result();
}

} // namespace htxml
