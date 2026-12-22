// The reader must agree with parse_xml(), however the input is cut into pieces.
#include "doctest.h"

#include "htxml/htxml.h"

#include <random>

namespace {

struct record : htxml::handler {
    std::string out;
    void start_element(const htxml::element& e) override
    {
        out += '<' + e.name + '|' + e.namespace_uri;
        for(const auto& a : e.attributes)
            out += ' ' + a.name + '=' + a.value;
        out += '>';
    }
    void end_element(const htxml::element& e, const htxml::source_range& r) override
    {
        out += "</" + e.name + ' ' + std::to_string(r.begin) + ':' + std::to_string(r.inner_begin) + ':'
            + std::to_string(r.inner_end) + ':' + std::to_string(r.end) + '>';
    }
    void text(std::string_view t) override { out += 't' + std::string(t); }
    void cdata(std::string_view t) override { out += 'c' + std::string(t); }
    void comment(std::string_view t) override { out += '!' + std::string(t); }
    void doctype(std::string_view t) override { out += 'd' + std::string(t); }
    void processing_instruction(std::string_view a, std::string_view b) override
    {
        out += '?' + std::string(a) + ' ' + std::string(b);
    }
};

void forward(const htxml::event& e, record& to)
{
    using htxml::event_type;
    htxml::element node;
    node.name = e.name;
    node.namespace_uri = e.namespace_uri;
    for(auto a = e.begin_attributes(); a != e.end_attributes(); ++a)
        node.attributes.push_back({std::string(a->name), std::string(a->value)});
    switch(e.type) {
    case event_type::start_element: to.start_element(node); break;
    case event_type::end_element: to.end_element(node, e.range); break;
    case event_type::text: to.text(e.data); break;
    case event_type::cdata: to.cdata(e.data); break;
    case event_type::comment: to.comment(e.data); break;
    case event_type::doctype: to.doctype(e.data); break;
    case event_type::processing_instruction: to.processing_instruction(e.name, e.data); break;
    case event_type::none: break;
    }
}

/// `piece` 0 reads the whole input in place.
std::string read(const std::string& in, std::size_t piece)
{
    record out;
    htxml::xml_reader whole(in);
    htxml::xml_reader fed;
    htxml::xml_reader& reader = piece ? fed : whole;
    for(std::size_t at = 0; piece && at < in.size(); at += piece) {
        fed.feed(in.substr(at, piece));
        while(const auto e = fed.next())
            forward(e, out);
    }
    fed.finish();
    while(const auto e = reader.next())
        forward(e, out);
    return reader.result() ? out.out : "error";
}

std::string reference(const std::string& in)
{
    record out;
    return htxml::parse_xml(in, out) ? out.out : "error";
}

} // namespace

TEST_CASE("reader agrees with parse_xml")
{
    const std::string seeds[] = {
        "\xEF\xBB\xBF<?xml version='1.0'?><!DOCTYPE r [<!ENTITY x '>'>]><!--c--><r a='1&amp;2\r\n' b=\"x>y\">t&lt;\r\n"
        "<![CDATA[<k>]]><?pi d ?></r>\n",
        "<svg xmlns='http://www.w3.org/2000/svg' xmlns:x='urn:x'><x:g x:k='v' xml:lang='en'><a/></x:g><g >z</g ></svg>",
        "<a><b xmlns='u'><c/></b><d/></a>"};
    const char* pieces[] = {"<", ">", "/", "\"", "'", "=", "&", ";", "!", "-", "[", "]", "?", " ", "</", "<a>", "x", ":",
                            "xmlns:", "\r"};
    std::mt19937 rng(7);
    for(int i = 0; i < 6000; ++i) {
        std::string in = seeds[i % 3];
        for(int k = i < 3 ? -1 : int(rng() % 4); k >= 0 && !in.empty(); --k) {
            const auto at = rng() % in.size();
            switch(rng() % 3) {
            case 0: in.erase(at, 1 + rng() % 6); break;
            case 1: in.insert(at, pieces[rng() % std::size(pieces)]); break;
            default: in.resize(at); break;
            }
        }
        const std::string want = reference(in);
        for(std::size_t piece : {0u, 1u, 7u}) {
            CAPTURE(in);
            CAPTURE(piece);
            REQUIRE(read(in, piece) == want);
        }
    }
}

TEST_CASE("long text arrives in pieces without breaking references")
{
    htxml::xml_reader reader;
    std::string text;
    std::size_t events = 0;
    const auto drain = [&] {
        while(const auto e = reader.next())
            if(e.type == htxml::event_type::text) {
                text += e.data;
                ++events;
            }
    };
    reader.feed("<a>");
    for(int i = 0; i < 40000; ++i) {
        reader.feed("ab&am");
        drain();
        reader.feed("p;\r");
        drain();
        reader.feed("\n");
        drain();
    }
    reader.feed("</a>");
    reader.finish();
    drain();
    REQUIRE(reader.result());
    CHECK(events > 1);
    CHECK((text.size() == 40000u * 4));
}

TEST_CASE("error position survives discarded input")
{
    htxml::xml_reader reader;
    for(const char* piece : {"<a>\n", "<b/>\n", "  </c>"}) {
        reader.feed(piece);
        while(reader.next()) {
        }
    }
    REQUIRE((!reader.result()));
    CHECK(reader.result().error.line == 3);
    CHECK(reader.result().error.column == 3);
}
