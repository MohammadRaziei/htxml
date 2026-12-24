import os

import htxml
import pytest

SVG = "http://www.w3.org/2000/svg"


class Recorder:
    def __init__(self):
        self.events = []
        self.ranges = {}

    def on_start(self, element):
        self.events.append(("start", element.name, element.namespace))

    def on_end(self, element, source_range):
        self.events.append(("end", element.name))
        self.ranges[element.name] = source_range

    def on_text(self, data):
        self.events.append(("text", data))


def test_events_and_namespaces():
    rec = Recorder()
    htxml.HtmlSax("<svg><foreignObject><p>é</p></foreignObject></svg>").parse(rec)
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
    htxml.XmlSax(markup).parse(rec)
    r = rec.ranges["a"]
    assert markup.encode()[r.inner_begin : r.inner_end].decode() == "é<b>x</b>"


def test_element_outlives_the_parse():
    class Keep:
        def on_start(self, element):
            self.element = element

    keep = Keep()
    htxml.XmlSax(f'<svg xmlns="{SVG}" width="1"/>').parse(keep)
    assert keep.element.local_name == "svg"
    assert keep.element.namespace_uri == SVG
    assert keep.element.attributes == {"xmlns": SVG, "width": "1"}


def test_cdata_falls_back_to_text():
    rec = Recorder()
    htxml.XmlSax("<a><![CDATA[<b>]]></a>").parse(rec)
    assert ("text", "<b>") in rec.events


@pytest.mark.parametrize("markup", ["<p>a<br>", b"<p>a<br>"])
def test_writer(markup):
    writer = htxml.HtmlWriter()
    htxml.HtmlSax(markup).parse(writer)
    assert writer.getvalue() == str(writer) == "<p>a<br></p>"


def test_writer_behind_a_python_handler():
    writer = htxml.XmlWriter()

    class SkipComments:
        on_start = writer.on_start
        on_end = writer.on_end
        on_text = writer.on_text

    htxml.XmlSax("<a><!--no--><b>t</b></a>").parse(SkipComments())
    assert writer.getvalue() == "<a><b>t</b></a>"


def test_parse_error():
    with pytest.raises(htxml.ParseError) as info:
        htxml.XmlSax("<a>\n  </b>").parse(object())
    assert (info.value.line, info.value.column) == (2, 3)
    assert isinstance(info.value, ValueError)


def test_lenient():
    with pytest.raises(htxml.ParseError):
        htxml.XmlSax("<a>&nbsp;</a>").parse(object())
    htxml.XmlSax("<a>&nbsp;</a>", lenient=True).parse(object())


def test_max_depth():
    with pytest.raises(htxml.ParseError):
        htxml.HtmlSax("<div><div>", max_depth=1).parse(object())


def test_handler_exception_propagates():
    class Boom:
        def on_start(self, element):
            raise KeyError(element.name)

    with pytest.raises(KeyError):
        htxml.XmlSax("<a/>").parse(Boom())


def test_invalid_utf8_bytes():
    with pytest.raises(UnicodeDecodeError):
        htxml.HtmlSax(b"<p>\xff</p>").parse(Recorder())


def test_sdk_is_shipped():
    assert os.path.isfile(os.path.join(htxml.get_include_dir(), "htxml", "htxml.h"))
    assert os.path.isfile(os.path.join(htxml.get_cmake_dir(), "htxmlConfig.cmake"))


def test_xml_document():
    doc = htxml.XmlDocument(f'<svg xmlns="{SVG}"><g id="a&amp;b"><rect/>t</g></svg>')
    g = doc.document_element.child("g")
    assert g.namespace == htxml.Namespace.SVG
    assert g.attributes == {"id": "a&b"}
    assert [c.type for c in g.children] == [htxml.NodeType.ELEMENT, htxml.NodeType.TEXT]
    assert g.parent.name == "svg"
    assert isinstance(doc, htxml.Document)


def test_node_keeps_its_document_alive():
    def rect():
        return htxml.XmlDocument(b"<g><rect id='r'/></g>").document_element.children[0]

    node = rect()
    assert node.attributes == {"id": "r"}
    assert node.parent.name == "g"


def test_editing():
    doc = htxml.XmlDocument("<a/>")
    b = doc.append_element(doc.document_element, "b")
    doc.set_attribute(b, "k", "1")
    doc.append_text(b, "t")
    assert str(doc) == '<a><b k="1">t</b></a>'
    doc.remove(b)
    assert str(doc) == "<a/>"
    with pytest.raises(ValueError):
        doc.append_text(b, "detached")
    with pytest.raises(ValueError):
        htxml.XmlDocument("<a/>").remove(doc.document_element)


def test_html_document():
    doc = htxml.HtmlDocument("<p>a<br><svg viewbox=x></svg>")
    assert doc.to_string() == '<p>a<br><svg viewBox="x"/></p>'


def test_reader_whole_and_fed():
    markup = "<a k='v'>é<br></a>"
    T = htxml.EventType
    whole = [(e.type, e.name, e.value) for e in htxml.XmlReader(markup, lenient=True)]
    assert whole == [
        (T.START_ELEMENT, "a", ""),
        (T.TEXT, "", "é"),
        (T.START_ELEMENT, "br", ""),
        (T.END_ELEMENT, "br", ""),
        (T.END_ELEMENT, "a", ""),
    ]
    reader = htxml.XmlReader(lenient=True)
    fed = []
    for byte in markup.encode():  # splits the two bytes of the accented letter
        reader.feed(bytes([byte]))
        fed += [(e.type, e.name, e.value) for e in reader]
    reader.finish()
    fed += [(e.type, e.name, e.value) for e in reader]
    assert fed == whole


def test_reader_errors():
    reader = htxml.XmlReader("<a></b>")
    assert next(reader).attributes == {}
    with pytest.raises(htxml.ParseError):
        next(reader)
    with pytest.raises(ValueError):
        reader.feed("x")
