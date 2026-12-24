#include "doctest.h"

#include "htxml/htxml.h"

#include <memory>
#include <random>

using htxml::format;

TEST_CASE("document: tree and lookups")
{
    htxml::xml_document doc;
    REQUIRE(doc.load("<svg xmlns='http://www.w3.org/2000/svg'><!--c--><g id='a&amp;b'><rect/>t</g><g/></svg>"));
    htxml::node* svg = doc.document_element();
    REQUIRE(svg);
    CHECK(svg->space() == htxml::ns::svg);
    htxml::node* g = svg->child("g");
    REQUIRE(g);
    CHECK(g->namespace_uri() == "http://www.w3.org/2000/svg");
    CHECK(g->attribute("id")->value() == "a&b");
    CHECK(g->attribute("no") == nullptr);
    CHECK(g->parent() == svg);
    CHECK(g->previous_sibling()->type() == htxml::node_type::comment);
    CHECK(g->next_sibling()->name() == "g");
    int count = 0;
    for(htxml::node* n = svg; n; n = n->next_in(svg))
        ++count;
    CHECK(count == 6);  // svg, comment, g, rect, text, g
}

TEST_CASE("document: owns its strings and survives a move")
{
    htxml::xml_document doc;
    {
        auto input = std::make_unique<std::string>("<a k='v'>text</a>");
        REQUIRE(doc.load(*input));
        input->assign(input->size(), '#');
    }
    htxml::xml_document moved = std::move(doc);
    CHECK(moved.to_string(format::xml) == "<a k=\"v\">text</a>");
}

TEST_CASE("document: views into the caller's input")
{
    const std::string input = "<a><b>plain</b></a>";
    htxml::xml_document doc;
    REQUIRE(doc.load_view(input));
    htxml::node* b = doc.document_element()->child("b");
    CHECK(b->name().data() == input.data() + 4);
    CHECK(input.substr(b->source_begin(), b->source_end() - b->source_begin()) == "<b>plain</b>");
}

TEST_CASE("document: to_strings like the writer")
{
    const std::string xml = "<?pi d?><!DOCTYPE a><a xmlns:x='u'><![CDATA[<]]><x:b x:k='1'/><!--c--></a>";
    const std::string html = "<!DOCTYPE html><ul><li>a &amp; b<li><svg viewbox=x><foreignObject><p>y</svg></ul>";
    htxml::xml_writer from_xml;
    htxml::html_writer from_html;
    REQUIRE(htxml::xml_sax(xml).parse(from_xml));
    REQUIRE(htxml::html_sax(html).parse(from_html));
    htxml::xml_document doc;
    REQUIRE(doc.load(xml));
    CHECK(doc.to_string() == from_xml.str());
    REQUIRE(doc.lenient().load(xml));
    CHECK(doc.to_string() == from_xml.str());
    htxml::html_document page;
    REQUIRE(page.load(html));
    CHECK(page.to_string() == from_html.str());
}

TEST_CASE("document: attribute range and a common base")
{
    htxml::xml_document doc;
    REQUIRE(doc.load("<a x='1' y='2'/>"));
    const htxml::document& base = doc;
    std::string seen;
    for(const htxml::attribute_node& a : base.document_element()->attributes())
        seen += std::string(a.name()) + '=' + std::string(a.value()) + ';';
    CHECK(seen == "x=1;y=2;");
}

TEST_CASE("document: editing and errors")
{
    htxml::xml_document doc;
    htxml::node& a = doc.append_element(doc.root(), "a");
    htxml::node& b = doc.append_element(a, "b");
    doc.append_text(a, "t");
    doc.set_attribute(a, "k", "1");
    doc.set_attribute(a, "k", std::string(100000, 'x'));
    doc.set_attribute(a, "k", "2");
    CHECK(doc.to_string(format::xml) == "<a k=\"2\"><b/>t</a>");
    doc.remove(b);
    CHECK(doc.to_string(format::xml) == "<a k=\"2\">t</a>");

    const auto result = doc.load("<a><b>");
    CHECK(!result);
    CHECK(doc.document_element()->child("b") != nullptr);
    CHECK(!doc.load(""));
    CHECK(doc.document_element() == nullptr);
    CHECK(doc.to_string(format::html).empty());
}

TEST_CASE("document: sibling links, blank text and reuse")
{
    htxml::xml_document doc;
    doc.skip_blank_text();
    for(int round = 0; round < 3; ++round) {
        REQUIRE(doc.load("<a>\n <b/> <c/> <d/>\n</a>"));
        htxml::node* a = doc.document_element();
        CHECK(a->first_child()->name() == "b");
        CHECK(a->first_child()->previous_sibling() == nullptr);
        CHECK(a->last_child()->name() == "d");
        CHECK(a->last_child()->previous_sibling()->name() == "c");
        doc.remove(*a->last_child());
        CHECK(a->last_child()->name() == "c");
        doc.remove(*a->first_child());
        CHECK(a->first_child() == a->last_child());
        doc.append_element(*a, "e");
        CHECK(doc.to_string(format::xml) == "<a><c/><e/></a>");
    }
    CHECK(sizeof(htxml::node) <= 80u);
}

TEST_CASE("document: deep and wide")
{
    htxml::xml_document doc;
    htxml::node* at = &doc.root();
    for(int i = 0; i < 100000; ++i)
        at = &doc.append_element(*at, "d");
    CHECK(doc.to_string(format::html).size() > 600000u);
}

TEST_CASE("document: the one-pass loader agrees with xml_sax")
{
    const std::string seeds[] = {
        "\xEF\xBB\xBF<?xml version='1.0'?><!DOCTYPE r [<!ENTITY x '>'>]><!--c--><r a='1&amp;2\r\n' b=\"x>y'\">t&lt;\r\n"
        "<![CDATA[<k>\r\n]]><?pi d ?></r >\n",
        "<svg xmlns='http://www.w3.org/2000/svg' xmlns:x='urn:x'><x:g x:k='v' xml:lang='en'><a/></x:g><g xmlns='u'><h/></g>"
        "<g >z</g ><xml:e/></svg>",
        "<a><b xmlns='u'/><c xmlns=''><d/></c><e/></a>"};
    const char* pieces[] = {"<", ">", "/", "\"", "'", "=", "&", ";", "!", "-", "[", "]", "?", " ", "</", "<a>", "x", ":",
                            "xmlns:", "xmlns='v' ", "\r"};
    std::mt19937 rng(11);
    htxml::xml_document doc;
    for(int i = 0; i < 40000; ++i) {
        std::string in = seeds[i % 3];
        for(int k = i < 3 ? -1 : int(rng() % 4); k >= 0 && !in.empty(); --k) {
            const auto at = rng() % in.size();
            switch(rng() % 3) {
            case 0: in.erase(at, 1 + rng() % 6); break;
            case 1: in.insert(at, pieces[rng() % std::size(pieces)]); break;
            default: in.resize(at); break;
            }
        }
        htxml::xml_writer want;
        const bool ok = static_cast<bool>(htxml::xml_sax(in).parse(want));
        CAPTURE(in);
        REQUIRE(static_cast<bool>(doc.load(in)) == ok);
        if(ok)
            REQUIRE(doc.to_string(format::xml) == want.str());
    }
}

TEST_CASE("document: HTML, SVG and MathML nest the same way on every path")
{
    using htxml::ns;
    const std::string markup =
        "<svg><foreignObject><div><svg><foreignObject><div>x<br/></div></foreignObject></svg>"
        "<math><mtext><b>y</b></mtext><annotation-xml encoding='text/html'><p>z</p></annotation-xml></math>"
        "</div></foreignObject></svg>";
    const auto spaces = [](const htxml::document& doc) {
        std::string out;
        for(const htxml::node* n = &doc.root(); n; n = n->next_in(&doc.root()))
            if(n->type() == htxml::node_type::element)
                out += std::string(n->name()) + ':' + std::to_string(static_cast<int>(n->space())) + ' ';
        return out;
    };
    htxml::html_document page;
    REQUIRE(page.load(markup));
    htxml::xml_document doc;
    REQUIRE(doc.lenient().load(markup));
    CHECK(spaces(doc) == spaces(page));
    CHECK(spaces(doc).find("b:1 ") != std::string::npos);
    CHECK(spaces(doc).find("p:1 ") != std::string::npos);
}
