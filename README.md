# htxml

A small C++17 XML and HTML parser with **no dependencies**. It streams events to a `handler`;
it does not build a DOM.

```cpp
#include <htxml/htxml.h>
#include <iostream>

int main() {
    htxml::writer out(htxml::format::xml);
    const auto result = htxml::parse_html("<p>a<br><svg viewbox='0 0 1 1'/>", out);
    if (!result)
        std::cerr << result.error.line << ':' << result.error.column << ' ' << result.error.message << '\n';
    std::cout << out.str() << '\n';
}
```

| Function | Behaviour |
|---|---|
| `parse_xml` | Strict XML with namespaces |
| `parse_xml` with `lenient = true` | Accepts common mistakes in real SVG and XML files |
| `parse_html` | HTML with nested SVG and MathML |

## Python

```sh
pip install .
```

```python
import htxml

class Links:
    def start_element(self, element):
        if element.name == "a":
            print(element.attributes.get("href"))

htxml.parse_html("<a href='x'>y</a>", Links())
```

A handler is any object with some of `start_element`, `end_element`, `text`, `cdata`, `comment`,
`doctype` and `processing_instruction`. `htxml.Writer` is one. Errors raise `htxml.ParseError`.
Source offsets count UTF-8 bytes, not `str` characters.

The wheel also holds the C++ SDK: `htxml.get_include_dir()`, `get_lib_dir()`, `get_cmake_dir()`.

## Streaming reader

`xml_reader` is a pull parser for strict XML. It reads a whole document in place, or is fed piece by piece:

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

Long text may arrive in several events. Benchmarks against pugixml:

```sh
cmake -S . -B build-bench -DCMAKE_BUILD_TYPE=Release -DHTXML_BUILD_BENCHMARKS=ON
cmake --build build-bench --target htxml_benchmark
```

## Design

```
input -> scanner -> xml_parser / html_parser -> handler (your DOM, or writer)
                        |            |
                     entities   html_rules, foreign
```

- Every element carries its namespace, so HTML, SVG and MathML nest to any depth in one stream.
- `end_element` gives byte offsets, so the source markup of any element can be sliced from the input.
- Nesting is limited (`max_depth`), and a DTD is never expanded.

## Limits

- Input is UTF-8. Other encodings must be converted first.
- `parse_html` is not a full HTML5 parser: it does not add `<html>`, `<head>` or `<body>`, move content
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
