"""Whatever the HTML, the XML output has to satisfy a strict parser. Inputs follow pygixml's HTML tests."""
import random
import xml.etree.ElementTree as ET

import htxml
import pytest

MESSY = [
    "<ul><li>a<li>b<br></ul>",
    "<p>one<p>two",
    "<div class=a class=b disabled @click='x' [p]=1>x &nbsp; &amp; &lt;<img src=a.png></div>",
    "<!DOCTYPE html><html><head><title>t</title><script>if(a<b&&c){}</script></head><body></body></html>",
    "text only",
    "",
    "<!-- a -- b - --><p>x</p></div></p>",
    "<a href='x?a=1&b=2'>link</a><b>bold<i>both</b>italic</i>",
    "<p>\x00ctrl\x0b chars</p>",
    "<x:y z:w='1'>ns-ish</x:y>",
    "<1bad 2attr=x>t</1bad>",
    "<div @click=a x-data:foo=1 :class=c 1x=2 a.b=3>t</div>",
    "<o:p>x</o:p><svg:rect/>",
    "<svg xmlns:xlink=''><use xlink:href=#a /></svg>",
    "<!DOCTYPE",
    "<!DOCTYPE html>x",
    "<!DOCTYPE html PUBLIC '-//W3C//DTD HTML 4.01//EN'><p>",
    "<p xmlns=1 xmlns:a=2 a:b=3 xmlns:=4 a:=5 :=6>",
]


def to_xml(markup):
    writer = htxml.Writer(htxml.Format.XML)
    htxml.parse_html(markup, writer)
    return writer.getvalue()


@pytest.mark.parametrize("markup", MESSY)
def test_output_is_well_formed(markup):
    ET.fromstring(to_xml(markup))


def test_random_input_is_well_formed():
    pieces = ["<", ">", "</", "/", "=", "'", '"', " ", "a", "p", "svg", ":", "xmlns", "xlink:", "@", "&", "&amp",
              ";", "#", "-", "!", "?", "[", "]", "\x01", "é", "<!--", "<!DOCTYPE ", "<![CDATA["]
    rng = random.Random(1)
    for _ in range(20000):
        markup = "".join(rng.choice(pieces) for _ in range(rng.randint(1, 14)))
        xml = to_xml(markup)
        try:
            ET.fromstring(xml)
        except ET.ParseError as error:
            pytest.fail(f"{markup!r} -> {xml!r}: {error}")
