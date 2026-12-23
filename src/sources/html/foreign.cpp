#include "html/foreign.h"

#include "common/html_rules.h"
#include "common/scanner.h"

namespace htxml::detail {
namespace {

constexpr std::string_view svg_tags[] = {
    "altGlyph", "altGlyphDef", "altGlyphItem", "animateColor", "animateMotion", "animateTransform", "clipPath",
    "feBlend", "feColorMatrix", "feComponentTransfer", "feComposite", "feConvolveMatrix", "feDiffuseLighting",
    "feDisplacementMap", "feDistantLight", "feDropShadow", "feFlood", "feFuncA", "feFuncB", "feFuncG", "feFuncR",
    "feGaussianBlur", "feImage", "feMerge", "feMergeNode", "feMorphology", "feOffset", "fePointLight",
    "feSpecularLighting", "feSpotLight", "feTile", "feTurbulence", "foreignObject", "glyphRef", "linearGradient",
    "radialGradient", "textPath"};

constexpr std::string_view svg_attributes[] = {
    "attributeName", "attributeType", "baseFrequency", "baseProfile", "calcMode", "clipPathUnits", "diffuseConstant",
    "edgeMode", "filterUnits", "glyphRef", "gradientTransform", "gradientUnits", "kernelMatrix", "kernelUnitLength",
    "keyPoints", "keySplines", "keyTimes", "lengthAdjust", "limitingConeAngle", "markerHeight", "markerUnits",
    "markerWidth", "maskContentUnits", "maskUnits", "numOctaves", "pathLength", "patternContentUnits",
    "patternTransform", "patternUnits", "pointsAtX", "pointsAtY", "pointsAtZ", "preserveAlpha",
    "preserveAspectRatio", "primitiveUnits", "refX", "refY", "repeatCount", "repeatDur", "requiredExtensions",
    "requiredFeatures", "specularConstant", "specularExponent", "spreadMethod", "startOffset", "stdDeviation",
    "stitchTiles", "surfaceScale", "systemLanguage", "tableValues", "targetX", "targetY", "textLength", "viewBox",
    "viewTarget", "xChannelSelector", "yChannelSelector", "zoomAndPan"};

template<std::size_t N>
void restore(std::string& name, const std::string_view (&table)[N])
{
    for(auto item : table) {
        if(item.size() == name.size() && to_lower(item) == name) {
            name = item;
            return;
        }
    }
}

bool is_mathml_text(const element& e) noexcept
{
    return e.space == ns::mathml && one_of(e.name, {"mi", "mo", "mn", "ms", "mtext"});
}

} // namespace

bool is_integration_point(const element& e) noexcept
{
    if(e.space == ns::svg)
        return one_of(e.name, {"foreignObject", "desc", "title"});
    if(is_mathml_text(e))
        return true;
    if(e.space == ns::mathml && e.name == "annotation-xml") {
        const auto* encoding = e.find_attribute("encoding");
        if(!encoding)
            return false;
        const auto value = to_lower(*encoding);
        return value == "text/html" || value == "application/xhtml+xml";
    }
    return false;
}

ns child_namespace(const element* parent, std::string_view name) noexcept
{
    const bool in_html = !parent || parent->space == ns::html || is_integration_point(*parent)
        || (parent->space == ns::mathml && parent->name == "annotation-xml" && name == "svg");
    if(!in_html)
        return parent->space;
    if(parent && is_mathml_text(*parent) && (name == "mglyph" || name == "malignmark"))
        return ns::mathml;
    if(name == "svg")
        return ns::svg;
    if(name == "math")
        return ns::mathml;
    return ns::html;
}

bool breaks_out(std::string_view name, const std::vector<attribute>& attributes) noexcept
{
    if(name == "font") {
        for(const auto& a : attributes)
            if(a.name == "color" || a.name == "face" || a.name == "size")
                return true;
        return false;
    }
    return one_of(name, {"b", "big", "blockquote", "body", "br", "center", "code", "dd", "div", "dl", "dt", "em", "embed",
                         "h1", "h2", "h3", "h4", "h5", "h6", "head", "hr", "i", "img", "li", "listing", "menu", "meta",
                         "nobr", "ol", "p", "pre", "ruby", "s", "small", "span", "strong", "strike", "sub", "sup",
                         "table", "tt", "u", "ul", "var"});
}

void fix_foreign_case(element& node)
{
    if(node.space == ns::svg) {
        restore(node.name, svg_tags);
        for(auto& a : node.attributes)
            restore(a.name, svg_attributes);
    } else if(node.space == ns::mathml) {
        for(auto& a : node.attributes)
            if(a.name == "definitionurl")
                a.name = "definitionURL";
    }
}

} // namespace htxml::detail
