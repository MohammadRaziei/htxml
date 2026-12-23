#include "doctest.h"
#include "htxml/htxml.h"

using htxml::format;

static std::string from_html(std::string_view in, format to)
{
    htxml::xml_writer as_xml;
    htxml::html_writer as_html;
    htxml::writer& w = to == format::xml ? static_cast<htxml::writer&>(as_xml) : as_html;
    htxml::html_sax(in).parse(w);
    return w.str();
}

TEST_CASE("writer")
{
    const std::string page = "<div a='\"&amp;'><br><p></p><svg><rect/></svg>1&lt;2<script>a<b</script></div>";
    CHECK(from_html(page, format::html) == std::string("<div a=\"&quot;&amp;\"><br><p></p><svg><rect/></svg>1&lt;2<script>a<b</script></div>"));
    const std::string xml = from_html(page, format::xml);
    CHECK(xml == std::string("<div a=\"&quot;&amp;\" xmlns=\"http://www.w3.org/1999/xhtml\"><br/><p/>"
                              "<svg xmlns=\"http://www.w3.org/2000/svg\"><rect/></svg>1&lt;2<script>a&lt;b</script></div>"));

    // What we write as XML parses strictly and is written the same way again.
    htxml::xml_writer again;
    CHECK(static_cast<bool>(htxml::xml_sax(xml).parse(again)));
    CHECK(again.str() == xml);
    CHECK(from_html("<p @click=go [x]=1 1a=2 o:k=3>\x01t</p>", format::xml)
          == std::string("<p _x0040_click=\"go\" _x005B_x_x005D_=\"1\" _x0031_a=\"2\" o_x003A_k=\"3\""
                         " xmlns=\"http://www.w3.org/1999/xhtml\">t</p>"));
    CHECK(from_html("<p @click=go>", format::html) == std::string("<p @click=\"go\"></p>"));
    CHECK(from_html("<o:p>x</o:p>", format::xml)
          == std::string("<o_x003A_p xmlns=\"http://www.w3.org/1999/xhtml\">x</o_x003A_p>"));
    CHECK(from_html("<svg><a xlink:href=u /></svg>", format::xml)
          == std::string("<svg xmlns=\"http://www.w3.org/2000/svg\"><a xlink:href=\"u\" xmlns:xlink=\"http://www.w3.org/1999/xlink\"/></svg>"));
    CHECK(from_html("<!DOCTYPE><p>", format::xml) == std::string("<p xmlns=\"http://www.w3.org/1999/xhtml\"/>"));
    CHECK(from_html("", format::xml) == std::string("<root/>"));
    CHECK(from_html("<!DOCTYPE html><br><br>", format::xml)
          == std::string("<!DOCTYPE html><root><br xmlns=\"http://www.w3.org/1999/xhtml\"/><br xmlns=\"http://www.w3.org/1999/xhtml\"/></root>"));
    CHECK(from_html("a < b", format::xml) == std::string("<root>a &lt; b</root>"));
    CHECK(from_html("a", format::html) == std::string("a"));
    CHECK(from_html("<!--a--b-->", format::xml) == std::string("<root><!--a- -b--></root>"));
}
