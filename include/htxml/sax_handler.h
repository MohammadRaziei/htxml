#pragma once

#include "types.h"

namespace htxml {

/// Receives a document as callbacks from xml_sax or html_sax; override the ones you need.
/// Every on_start() is matched by one on_end(), unless parsing fails.
class sax_handler {
public:
    virtual ~sax_handler() = default;

    virtual void on_start(const element&) {}
    virtual void on_end(const element&, const source_range&) {}
    virtual void on_text(std::string_view) {}
    virtual void on_cdata(std::string_view data) { on_text(data); }
    virtual void on_comment(std::string_view) {}
    virtual void on_doctype(std::string_view) {}
    virtual void on_instruction(std::string_view /*target*/, std::string_view /*data*/) {}
};

} // namespace htxml
