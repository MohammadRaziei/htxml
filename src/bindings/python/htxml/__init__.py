"""
htxml -- a small XML and HTML parser with no dependencies.

    import htxml

    writer = htxml.Writer(htxml.Format.XML)
    htxml.parse_html("<p>a<br>", writer)
    print(writer)

A handler is any object with some of the methods start_element(element), end_element(element, range),
text(data), cdata(data), comment(data), doctype(data) and processing_instruction(target, data).
"""

import os as _os

from .errors import ParseError
from .htxml_py import Element, Format, Namespace, SourceRange, Writer, parse_html, parse_xml

__all__ = [
    "Element",
    "Format",
    "Namespace",
    "ParseError",
    "SourceRange",
    "Writer",
    "get_cmake_dir",
    "get_include_dir",
    "get_lib_dir",
    "parse_html",
    "parse_xml",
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
