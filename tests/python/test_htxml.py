import os

import htxml
import pytest

SVG = "http://www.w3.org/2000/svg"


class Recorder:
    def __init__(self):
        self.events = []
        self.ranges = {}

    def start_element(self, element):
        self.events.append(("start", element.name, element.namespace))

    def end_element(self, element, source_range):
        self.events.append(("end", element.name))
        self.ranges[element.name] = source_range

    def text(self, data):
        self.events.append(("text", data))


def test_events_and_namespaces():
    rec = Recorder()
    htxml.parse_html("<svg><foreignObject><p>é</p></foreignObject></svg>", rec)
    ns = htxml.Namespace
    assert rec.events == [
        ("start", "svg", ns.SVG),
        ("start", "foreignObject", ns.SVG),
        ("start", "p", ns.HTML),
        ("text", "é"),
        ("end", "p"),
        ("end", "foreignObject"),
        ("end", "svg"),
    ]


def test_ranges_are_utf8_byte_offsets():
    markup = "<a>é<b>x</b></a>"
    rec = Recorder()
    htxml.parse_xml(markup, rec)
    r = rec.ranges["a"]
    assert markup.encode()[r.inner_begin : r.inner_end].decode() == "é<b>x</b>"


def test_element_outlives_the_parse():
    class Keep:
        def start_element(self, element):
            self.element = element

    keep = Keep()
    htxml.parse_xml(f'<svg xmlns="{SVG}" width="1"/>', keep)
    assert keep.element.local_name == "svg"
    assert keep.element.namespace_uri == SVG
    assert keep.element.attributes == {"xmlns": SVG, "width": "1"}


def test_cdata_falls_back_to_text():
    rec = Recorder()
    htxml.parse_xml("<a><![CDATA[<b>]]></a>", rec)
    assert ("text", "<b>") in rec.events


@pytest.mark.parametrize("markup", ["<p>a<br>", b"<p>a<br>"])
def test_writer(markup):
    writer = htxml.Writer(htxml.Format.HTML)
    htxml.parse_html(markup, writer)
    assert writer.getvalue() == str(writer) == "<p>a<br></p>"


def test_writer_behind_a_python_handler():
    writer = htxml.Writer(htxml.Format.XML)

    class SkipComments:
        start_element = writer.start_element
        end_element = writer.end_element
        text = writer.text

    htxml.parse_xml("<a><!--no--><b>t</b></a>", SkipComments())
    assert writer.getvalue() == "<a><b>t</b></a>"


def test_parse_error():
    with pytest.raises(htxml.ParseError) as info:
        htxml.parse_xml("<a>\n  </b>", object())
    assert (info.value.line, info.value.column) == (2, 3)
    assert isinstance(info.value, ValueError)


def test_lenient():
    with pytest.raises(htxml.ParseError):
        htxml.parse_xml("<a>&nbsp;</a>", object())
    htxml.parse_xml("<a>&nbsp;</a>", object(), lenient=True)


def test_max_depth():
    with pytest.raises(htxml.ParseError):
        htxml.parse_html("<div><div>", object(), max_depth=1)


def test_handler_exception_propagates():
    class Boom:
        def start_element(self, element):
            raise KeyError(element.name)

    with pytest.raises(KeyError):
        htxml.parse_xml("<a/>", Boom())


def test_invalid_utf8_bytes():
    with pytest.raises(UnicodeDecodeError):
        htxml.parse_html(b"<p>\xff</p>", Recorder())


def test_sdk_is_shipped():
    assert os.path.isfile(os.path.join(htxml.get_include_dir(), "htxml", "htxml.h"))
    assert os.path.isfile(os.path.join(htxml.get_cmake_dir(), "htxmlConfig.cmake"))
