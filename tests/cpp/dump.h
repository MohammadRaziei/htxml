#pragma once

#include "htxml/htxml.h"

#include <string>

/// Records events as a compact string: svg:rect{x=1}[...] "text" <!--c-->
struct dump : htxml::sax_handler {
    std::string out;

    void on_start(const htxml::element& e) override
    {
        static constexpr const char* spaces[] = {"", "h:", "s:", "m:", "o:"};
        out += spaces[static_cast<int>(e.space())];
        out += e.name();
        if(!e.attributes().empty()) {
            out += '{';
            for(const auto& a : e.attributes())
                out += std::string(a.name()) + '=' + std::string(a.value()) + ';';
            out += '}';
        }
        out += '[';
    }
    void on_end(const htxml::element&, const htxml::source_range&) override { out += ']'; }
    void on_text(std::string_view t) override { out += '"' + std::string(t) + '"'; }
    void on_comment(std::string_view t) override { out += "<!--" + std::string(t) + "-->"; }
};
