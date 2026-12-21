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

```cmake
add_subdirectory(htxml)  # or find_package(htxml)
target_link_libraries(app PRIVATE htxml::htxml)
```
