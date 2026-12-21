#pragma once

#include "htxml/types.h"

namespace htxml::detail {

inline constexpr std::string_view html_uri = "http://www.w3.org/1999/xhtml";
inline constexpr std::string_view svg_uri = "http://www.w3.org/2000/svg";
inline constexpr std::string_view mathml_uri = "http://www.w3.org/1998/Math/MathML";
inline constexpr std::string_view xml_uri = "http://www.w3.org/XML/1998/namespace";

inline ns classify(std::string_view uri) noexcept
{
    if(uri.empty()) return ns::none;
    if(uri == html_uri) return ns::html;
    if(uri == svg_uri) return ns::svg;
    if(uri == mathml_uri) return ns::mathml;
    return ns::other;
}

inline std::string_view uri_of(ns space) noexcept
{
    switch(space) {
    case ns::html: return html_uri;
    case ns::svg: return svg_uri;
    case ns::mathml: return mathml_uri;
    default: return {};
    }
}

} // namespace htxml::detail
