"""
htxml -- a small XML and HTML parser with no dependencies.

    import htxml

    doc = htxml.XmlDocument("<g><rect id='a'/></g>")     # a tree
    htxml.HtmlSax("<p>a<br>").parse(htxml.HtmlWriter())  # callbacks

A handler is any object with some of the methods on_start(element), on_end(element, range), on_text(data),
on_cdata(data), on_comment(data), on_doctype(data) and on_instruction(target, data).
"""

import os as _os

from .errors import ParseError
from .htxml_py import (
    Document,
    Element,
    Event,
    EventType,
    HtmlDocument,
    HtmlSax,
    HtmlWriter,
    Namespace,
    Node,
    NodeType,
    SourceRange,
    Writer,
    XmlDocument,
    XmlReader,
    XmlSax,
    XmlWriter,
)

__all__ = [
    "Document",
    "Element",
    "Event",
    "EventType",
    "HtmlDocument",
    "HtmlSax",
    "HtmlWriter",
    "Namespace",
    "Node",
    "NodeType",
    "ParseError",
    "SourceRange",
    "Writer",
    "XmlDocument",
    "XmlReader",
    "XmlSax",
    "XmlWriter",
    "get_cmake_dir",
    "get_include_dir",
    "get_lib_dir",
]

# The C++ SDK that a wheel carries: headers, the static library and its CMake package.
_SDK = _os.path.join(_os.path.dirname(__file__), "sdk")


def get_include_dir() -> str:
    """The directory of the C++ headers."""
    return _os.path.join(_SDK, "include")


def get_lib_dir() -> str:
    """The directory of the static library."""
    return _os.path.join(_SDK, "lib")


def get_cmake_dir() -> str:
    """For `find_package(htxml)`: pass as htxml_DIR."""
    return _os.path.join(get_lib_dir(), "cmake", "htxml")
