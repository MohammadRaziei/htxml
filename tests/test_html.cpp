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
    // html > svg > foreignObject > html > math > mtext > html, and back out again
    CHECK_EQ(html("<div><svg viewbox=x><foreignobject><p><math><mtext><b>1</b></mtext><mi/></math></p>"
                  "</foreignobject><rect/></svg>after</div>"),
             std::string("h:div[s:svg{viewBox=x;}[s:foreignObject[h:p[m:math[m:mtext[h:b[\"1\"]]m:mi[]]]]s:rect[]]\"after\"]"));
    CHECK_EQ(html("<svg><g><p>out</p></svg>"), std::string("s:svg[s:g[]]h:p[\"out\"]"));
    CHECK_EQ(html("<svg><foreignObject><div></span></svg></div>t</foreignObject></svg>"),
             std::string("s:svg[s:foreignObject[h:div[]\"t\"]]"));
    CHECK_EQ(html("<svg><style><![CDATA[a<b]]></style><a/></svg><div/>x"),
             std::string("s:svg[s:style[\"a<b\"]s:a[]]h:div[\"x\"]"));
    CHECK_EQ(html("<math><annotation-xml encoding='text/HTML'><div></div></annotation-xml></math>"),
             std::string("m:math[m:annotation-xml{encoding=text/HTML;}[h:div[]]]"));

    htxml::html_options shallow;
    shallow.max_depth = 1;
    dump d;
    CHECK(!htxml::parse_html("<div><div>", d, shallow));
    return failures != 0;
}
