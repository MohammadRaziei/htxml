#pragma once

#include "htxml/htxml.h"

#include <string>

/// Records events as a compact string: svg:rect{x=1}[...] "text" <!--c-->
struct dump : htxml::handler {
    std::string out;

    void start_element(const htxml::element& e) override
    {
        static constexpr const char* spaces[] = {"", "h:", "s:", "m:", "o:"};
        out += spaces[static_cast<int>(e.space)];
        out += e.name;
        if(!e.attributes.empty()) {
            out += '{';
            for(const auto& a : e.attributes)
                out += a.name + '=' + a.value + ';';
            out += '}';
        }
        out += '[';
    }
    void end_element(const htxml::element&, const htxml::source_range&) override { out += ']'; }
    void text(std::string_view t) override { out += '"' + std::string(t) + '"'; }
    void comment(std::string_view t) override { out += "<!--" + std::string(t) + "-->"; }
};
