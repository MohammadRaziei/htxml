# htxml

A small C++17 XML and HTML parser with **no dependencies**: a streaming reader, event handlers and a DOM.

Pick the class that fits the job. XML and HTML use the same names.

| Need | XML | HTML |
|---|---|---|
| A tree (DOM) | `xml_document` | `html_document` |
| Callbacks (SAX) | `xml_sax` | `html_sax` |
| Pull events, input in pieces | `xml_reader` | |
| Output | `xml_writer` | `html_writer` |

Errors are always a `parse_result` with a message, line and column.
`element`, `event` and `node` share their accessors: `name()`, `space()`, `namespace_uri()`, `attributes()`.
What a handler or a reader gives you are views: copy what must outlive the callback or the next event.

## Document

```cpp
#include <htxml/htxml.h>

htxml::xml_document doc;
if (auto result = doc.load("<g><rect id='a'/></g>"); !result)
    std::cerr << result.error.message << '\n';

htxml::node* rect = doc.document_element()->child("rect");
for (const auto& attribute : rect->attributes())
    std::cout << attribute.name() << '=' << attribute.value() << '\n';
std::cout << doc.to_string() << '\n';

htxml::html_document page;
page.load("<p>a<br>");
```

Both derive from `htxml::document`, so code that walks or edits a tree takes either.
`load_view()` does not copy the input, which must then outlive the document.
`lenient()`, `skip_blank_text()` and `max_depth()` are set before loading.

## SAX

```cpp
struct links : htxml::sax_handler {
    void on_start(const htxml::element& e) override {
        if (const auto* href = e.attribute("href"))
            std::cout << href->value() << '\n';
    }
};

links handler;
htxml::html_sax("<a href='x'>y</a>").parse(handler);
htxml::xml_sax(input).lenient().parse(handler);
```

A writer is a handler too: `htxml::xml_writer out; htxml::html_sax(markup).parse(out); out.str();`

## Streaming reader

`xml_reader` is a pull parser for XML. It takes `lenient()` like the others:

```cpp
htxml::xml_reader reader;
while (read_chunk(chunk)) {
    reader.feed(chunk);
    while (auto event = reader.next())
        use(event);  // the views in it are valid until the next call
}
reader.finish();
while (auto event = reader.next())
    use(event);
if (!reader.result())
    std::cerr << reader.result().error.message << '\n';
```

Benchmarks against pugixml:

```sh
cmake -S . -B build-bench -DCMAKE_BUILD_TYPE=Release -DHTXML_BUILD_BENCHMARKS=ON
cmake --build build-bench --target htxml_benchmark
```

## Python

```sh
pip install .
```

```python
import htxml

doc = htxml.XmlDocument("<g><rect id='a'/></g>")  # or HtmlDocument
print(doc.document_element.child("rect").attributes)

class Links:
    def on_start(self, element):
        if "href" in element.attributes:
            print(element.attributes["href"])

htxml.HtmlSax("<a href='x'>y</a>").parse(Links())  # or XmlSax(markup, lenient=True)
```

A Python document is loaded once, when it is created. `htxml.XmlReader` pulls events:
`for event in htxml.XmlReader(markup): ...`, or `feed()` it in pieces.
Source offsets count UTF-8 bytes. The wheel also holds the C++ SDK: `htxml.get_cmake_dir()`.

## Design

```
include/htxml/   document, sax, sax_handler, reader, writer
src/sources/
  common/        scanning, entities, namespaces
  xml/           lexical rules, reader (strict and lenient), sax
  html/          HTML tree rules and SVG/MathML content
  dom/           tree and the one-pass strict XML loader
  write/         XML and HTML output
```

## Limits

- Input is UTF-8. Other encodings must be converted first.
- `html_sax` is not a full HTML5 parser: it does not add `<html>`, `<head>` or `<body>`, move content
  out of tables (foster parenting) or rebuild misnested formatting elements (adoption agency).
- Strict XML mode does not check every well-formedness rule (for example `--` inside a comment).

## Build

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build
```

The CMake build also builds the Python package (needs `pip install -r requirements-dev.txt`).
For C++ only, configure with `-DHTXML_BUILD_PYTHON=OFF`.

```cmake
add_subdirectory(htxml)  # or find_package(htxml)
target_link_libraries(app PRIVATE htxml::htxml)
```
