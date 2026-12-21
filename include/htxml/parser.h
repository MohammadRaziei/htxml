#pragma once

#include "handler.h"

namespace htxml {

struct xml_options {
    std::size_t max_depth = 512;  ///< deeper nesting is an error
};

/// Parses UTF-8 XML, resolving namespaces. A DOCTYPE is reported but never expanded.
/// On failure the handler has received the events up to the error.
parse_result parse_xml(std::string_view input, handler& out, const xml_options& options = {});

} // namespace htxml
