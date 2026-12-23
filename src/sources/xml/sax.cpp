#include "htxml/reader.h"
#include "htxml/sax.h"

#include "xml/lenient.h"

#include <vector>

namespace htxml {

parse_result xml_sax::parse(sax_handler& out) const
{
    if(m_lenient)
        return detail::parse_lenient_xml(m_input, out, m_max_depth);

    // Strict XML is the reader's work; only the elements have to be kept until they close.
    xml_reader reader(m_input);
    reader.max_depth(m_max_depth);
    std::vector<element> open;  // slots are reused, so their strings keep their memory
    std::size_t depth = 0;
    while(const event e = reader.next()) {
        switch(e.type) {
        case event_type::start_element: {
            if(depth == open.size())
                open.emplace_back();
            element& node = open[depth++];
            node.name = e.name;
            node.space = e.space;
            node.namespace_uri = e.namespace_uri;
            node.attributes.clear();
            for(auto a = e.begin_attributes(); a != e.end_attributes(); ++a)
                node.attributes.push_back({std::string(a->name), std::string(a->value)});
            out.on_start(node);
            break;
        }
        case event_type::end_element: out.on_end(open[--depth], e.range); break;
        case event_type::text: out.on_text(e.value); break;
        case event_type::cdata: out.on_cdata(e.value); break;
        case event_type::comment: out.on_comment(e.value); break;
        case event_type::doctype: out.on_doctype(e.value); break;
        case event_type::processing_instruction: out.on_instruction(e.name, e.value); break;
        case event_type::none: break;
        }
    }
    return reader.result();
}

} // namespace htxml
