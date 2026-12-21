#include "check.h"
#include "dump.h"

static std::string html(std::string_view in)
{
    dump d;
    const auto r = htxml::parse_html(in, d);
    return r ? d.out : "error: " + r.error.message;
}

int main()
{
    CHECK_EQ(html("<!DOCTYPE html><DIV Class=a disabled>x<br>y</div>"),
             std::string("h:div{class=a;disabled=;}[\"x\"h:br[]\"y\"]"));
    CHECK_EQ(html("<p>a<p>b<div>c</div>"), std::string("h:p[\"a\"]h:p[\"b\"]h:div[\"c\"]"));
    CHECK_EQ(html("<ul><li>1<ul><li>2</ul><li>3</ul>"), std::string("h:ul[h:li[\"1\"h:ul[h:li[\"2\"]]]h:li[\"3\"]]"));
    CHECK_EQ(html("<table><tr><td>1<td>2<tr><td>3</table>"),
             std::string("h:table[h:tr[h:td[\"1\"]h:td[\"2\"]]h:tr[h:td[\"3\"]]]"));
    CHECK_EQ(html("<script>a<b></scripts></SCRIPT><title>&amp;<i></title>"),
             std::string("h:script[\"a<b></scripts>\"]h:title[\"&<i>\"]"));
    CHECK_EQ(html("a < b </x> &nbsp;"), std::string("\"a < b \"\" \xc2\xa0\""));
    CHECK_EQ(html("<a href='x"), std::string(""));
    htxml::html_options shallow;
    shallow.max_depth = 1;
    dump d;
    CHECK(!htxml::parse_html("<div><div>", d, shallow));
    return failures != 0;
}
