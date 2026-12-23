#include "doctest.h"
#include "dump.h"

static std::string xml(std::string_view in)
{
    dump d;
    const auto r = htxml::xml_sax(in).parse(d);
    return r ? d.out : "error: " + r.error.message;
}

static std::string lax(std::string_view in)
{
    dump d;
    const auto r = htxml::xml_sax(in).lenient().parse(d);
    return r ? d.out : "error: " + r.error.message;
}

struct ranges : htxml::sax_handler {
    std::string_view in;
    std::string inner;
    void on_end(const htxml::element& e, const htxml::source_range& r) override
    {
        if(e.local_name() == "foreignObject")
            inner = std::string(in.substr(r.inner_begin, r.inner_end - r.inner_begin));
    }
};

TEST_CASE("xml")
{
    CHECK(xml("<?xml version=\"1.0\"?><a x='1&amp;2'><b/>t&lt;<![CDATA[<c>]]><!--n--></a>") == std::string("a{x=1&2;}[b[]\"t<\"\"<c>\"<!--n-->]"));
    CHECK(xml("<svg xmlns='http://www.w3.org/2000/svg'><foreignObject>"
                 "<div xmlns='http://www.w3.org/1999/xhtml'><br/></div></foreignObject><g/></svg>") == std::string("s:svg{xmlns=http://www.w3.org/2000/svg;}[s:foreignObject[h:div{xmlns=http://www.w3.org/1999/xhtml;}"
                         "[h:br[]]]s:g[]]"));
    CHECK(xml("<a:r xmlns:a='urn:x' a:k='v'/>") == std::string("o:a:r{xmlns:a=urn:x;a:k=v;}[]"));

    for(const char* bad : {"", "<a>", "<a></b>", "<a/><b/>", "x<a/>", "<a x='1' x='2'/>", "<a x=1/>", "<a x='<'/>",
                           "<a>&nbsp;</a>", "<p:a/>", "<a p:k='1'/>", "<!-- ", "<a x='1'y='2'/>"})
        CHECK(xml(bad).compare(0, 6, "error:") == 0);

    CHECK(lax("<svg><foreignObject><div>a<br>b&nbsp;&zz;<img src=x.png></div></foreignObject><text>a < b</text></svg>") == std::string("s:svg[s:foreignObject[h:div[\"a\"h:br[]\"b\xc2\xa0&zz;\"h:img{src=x.png;}[]]]s:text[\"a \"\"< b\"]]"));
    CHECK(lax("<svg><g><rect a a='2'></g></x></svg>") == std::string("s:svg[s:g[s:rect{a=;}[]]]"));
    CHECK(lax("<rss><link>u</link></rss>") == std::string("rss[link[\"u\"]]"));
    CHECK(lax("<a><b>") == std::string("a[b[]]"));

    dump d;
    const auto r = htxml::xml_sax("<a>\n  </b>").parse(d);
    CHECK((!r && r.error.line == 2 && r.error.column == 3));
    CHECK(!htxml::xml_sax("<a><a><a/></a></a>").max_depth(2).parse(d));

    // Nested foreignObject: the content of the outer one must be complete.
    ranges rg;
    rg.in = "<svg><foreignObject><svg><foreignObject>x</foreignObject></svg></foreignObject></svg>";
    CHECK(static_cast<bool>(htxml::xml_sax(rg.in).parse(rg)));
    CHECK(rg.inner == std::string("<svg><foreignObject>x</foreignObject></svg>"));
}
