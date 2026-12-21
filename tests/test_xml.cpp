#include "check.h"
#include "dump.h"

static std::string xml(std::string_view in)
{
    dump d;
    const auto r = htxml::parse_xml(in, d);
    return r ? d.out : "error: " + r.error.message;
}

static std::string lax(std::string_view in)
{
    dump d;
    htxml::xml_options o;
    o.lenient = true;
    const auto r = htxml::parse_xml(in, d, o);
    return r ? d.out : "error: " + r.error.message;
}

struct ranges : htxml::handler {
    std::string_view in;
    std::string inner;
    void end_element(const htxml::element& e, const htxml::source_range& r) override
    {
        if(e.local_name() == "foreignObject")
            inner = std::string(in.substr(r.inner_begin, r.inner_end - r.inner_begin));
    }
};

int main()
{
    CHECK_EQ(xml("<?xml version=\"1.0\"?><a x='1&amp;2'><b/>t&lt;<![CDATA[<c>]]><!--n--></a>"),
             std::string("a{x=1&2;}[b[]\"t<\"\"<c>\"<!--n-->]"));
    CHECK_EQ(xml("<svg xmlns='http://www.w3.org/2000/svg'><foreignObject>"
                 "<div xmlns='http://www.w3.org/1999/xhtml'><br/></div></foreignObject><g/></svg>"),
             std::string("s:svg{xmlns=http://www.w3.org/2000/svg;}[s:foreignObject[h:div{xmlns=http://www.w3.org/1999/xhtml;}"
                         "[h:br[]]]s:g[]]"));
    CHECK_EQ(xml("<a:r xmlns:a='urn:x' a:k='v'/>"), std::string("o:a:r{xmlns:a=urn:x;a:k=v;}[]"));

    for(const char* bad : {"", "<a>", "<a></b>", "<a/><b/>", "x<a/>", "<a x='1' x='2'/>", "<a x=1/>", "<a x='<'/>",
                           "<a>&nbsp;</a>", "<p:a/>", "<a p:k='1'/>", "<!-- ", "<a x='1'y='2'/>"})
        CHECK(xml(bad).compare(0, 6, "error:") == 0);

    CHECK_EQ(lax("<svg><foreignObject><div>a<br>b&nbsp;&zz;<img src=x.png></div></foreignObject><text>a < b</text></svg>"),
             std::string("s:svg[s:foreignObject[h:div[\"a\"h:br[]\"b\xc2\xa0&zz;\"h:img{src=x.png;}[]]]s:text[\"a \"\"< b\"]]"));
    CHECK_EQ(lax("<svg><g><rect a a='2'></g></x></svg>"), std::string("s:svg[s:g[s:rect{a=;}[]]]"));
    CHECK_EQ(lax("<rss><link>u</link></rss>"), std::string("rss[link[\"u\"]]"));
    CHECK_EQ(lax("<a><b>"), std::string("a[b[]]"));

    dump d;
    const auto r = htxml::parse_xml("<a>\n  </b>", d);
    CHECK(!r && r.error.line == 2 && r.error.column == 3);
    htxml::xml_options shallow;
    shallow.max_depth = 2;
    CHECK(!htxml::parse_xml("<a><a><a/></a></a>", d, shallow));

    // Nested foreignObject: the content of the outer one must be complete.
    ranges rg;
    rg.in = "<svg><foreignObject><svg><foreignObject>x</foreignObject></svg></foreignObject></svg>";
    CHECK(static_cast<bool>(htxml::parse_xml(rg.in, rg)));
    CHECK_EQ(rg.inner, std::string("<svg><foreignObject>x</foreignObject></svg>"));
    return failures != 0;
}
