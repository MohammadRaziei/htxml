#include "check.h"
#include "htxml/htxml.h"

using htxml::format;

static std::string from_html(std::string_view in, format to)
{
    htxml::writer w(to);
    htxml::parse_html(in, w);
    return w.str();
}

int main()
{
    const std::string page = "<div a='\"&amp;'><br><p></p><svg><rect/></svg>1&lt;2<script>a<b</script></div>";
    CHECK_EQ(from_html(page, format::html),
             std::string("<div a=\"&quot;&amp;\"><br><p></p><svg><rect/></svg>1&lt;2<script>a<b</script></div>"));
    const std::string xml = from_html(page, format::xml);
    CHECK_EQ(xml, std::string("<div a=\"&quot;&amp;\" xmlns=\"http://www.w3.org/1999/xhtml\"><br/><p/>"
                              "<svg xmlns=\"http://www.w3.org/2000/svg\"><rect/></svg>1&lt;2<script>a&lt;b</script></div>"));

    // What we write as XML parses strictly and is written the same way again.
    htxml::writer again(format::xml);
    CHECK(static_cast<bool>(htxml::parse_xml(xml, again)));
    CHECK_EQ(again.str(), xml);
    CHECK_EQ(from_html("<!--a--b-->", format::xml), std::string("<!--a- -b-->"));
    return failures != 0;
}
