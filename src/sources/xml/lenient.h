#pragma once

#include "htxml/sax_handler.h"

namespace htxml::detail {

/// The forgiving XML parser behind xml_sax::lenient() and xml_document::lenient().
parse_result parse_lenient_xml(std::string_view input, sax_handler& out, std::size_t max_depth);

} // namespace htxml::detail
