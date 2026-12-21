#pragma once

#include "types.h"

namespace htxml {

/// Receives a document as a stream of events. A DOM is one implementation of it.
/// Every start_element() is matched by one end_element(), unless parsing fails.
class handler {
public:
    virtual ~handler() = default;

    virtual void start_element(const element&) {}
    virtual void end_element(const element&, const source_range&) {}
    virtual void text(std::string_view) {}
    virtual void cdata(std::string_view data) { text(data); }
    virtual void comment(std::string_view) {}
    virtual void doctype(std::string_view) {}
    virtual void processing_instruction(std::string_view /*target*/, std::string_view /*data*/) {}
};

} // namespace htxml
