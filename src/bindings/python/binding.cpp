#include <nanobind/nanobind.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/string_view.h>

#include "htxml/htxml.h"

namespace nb = nanobind;
using namespace nb::literals;

namespace {

/// Forwards events to the methods a Python object has; a missing method means "not interested".
class python_handler final : public htxml::handler {
public:
    explicit python_handler(nb::handle target)
        : m_start(method(target, "start_element")), m_end(method(target, "end_element")), m_text(method(target, "text")),
          m_cdata(method(target, "cdata")), m_comment(method(target, "comment")), m_doctype(method(target, "doctype")),
          m_instruction(method(target, "processing_instruction"))
    {
    }

    void start_element(const htxml::element& e) override
    {
        if(!m_start.is_none())
            m_start(nb::cast(e, nb::rv_policy::copy));
    }
    void end_element(const htxml::element& e, const htxml::source_range& r) override
    {
        if(!m_end.is_none())
            m_end(nb::cast(e, nb::rv_policy::copy), nb::cast(r, nb::rv_policy::copy));
    }
    void text(std::string_view data) override { call(m_text, data); }
    void cdata(std::string_view data) override { call(m_cdata.is_none() ? m_text : m_cdata, data); }
    void comment(std::string_view data) override { call(m_comment, data); }
    void doctype(std::string_view data) override { call(m_doctype, data); }
    void processing_instruction(std::string_view target, std::string_view data) override
    {
        if(!m_instruction.is_none())
            m_instruction(nb::str(target.data(), target.size()), nb::str(data.data(), data.size()));
    }

private:
    static nb::object method(nb::handle target, const char* name)
    {
        return nb::hasattr(target, name) ? nb::object(target.attr(name)) : nb::none();
    }
    static void call(const nb::object& f, std::string_view data)
    {
        if(!f.is_none())
            f(nb::str(data.data(), data.size()));
    }

    nb::object m_start, m_end, m_text, m_cdata, m_comment, m_doctype, m_instruction;
};

void raise_on_error(const htxml::parse_result& result)
{
    if(result)
        return;
    const auto& e = result.error;
    nb::object type = nb::module_::import_("htxml.errors").attr("ParseError");
    nb::object value = type(e.message.c_str(), e.line, e.column, e.offset);
    PyErr_SetObject(type.ptr(), value.ptr());
    throw nb::python_error();
}

/// Runs `parse` with a C++ writer directly, or with an adapter around any other object.
template<class Parse>
void run(nb::handle target, Parse&& parse)
{
    if(nb::isinstance<htxml::writer>(target)) {
        raise_on_error(parse(nb::cast<htxml::writer&>(target)));
    } else {
        python_handler adapter(target);
        raise_on_error(parse(adapter));
    }
}

void parse_xml(std::string_view markup, nb::handle target, bool lenient, std::size_t max_depth)
{
    htxml::xml_options options;
    options.lenient = lenient;
    options.max_depth = max_depth;
    run(target, [&](htxml::handler& h) { return htxml::parse_xml(markup, h, options); });
}

void parse_html(std::string_view markup, nb::handle target, std::size_t max_depth)
{
    htxml::html_options options;
    options.max_depth = max_depth;
    run(target, [&](htxml::handler& h) { return htxml::parse_html(markup, h, options); });
}

// bytes are UTF-8: decoding first reports invalid input as UnicodeDecodeError and keeps the offsets.
nb::str decode(const nb::bytes& markup)
{
    return nb::str(markup.attr("decode")("utf-8"));
}

void parse_xml_bytes(const nb::bytes& markup, nb::handle target, bool lenient, std::size_t max_depth)
{
    const nb::str text = decode(markup);
    parse_xml(nb::cast<std::string_view>(text), target, lenient, max_depth);
}

void parse_html_bytes(const nb::bytes& markup, nb::handle target, std::size_t max_depth)
{
    const nb::str text = decode(markup);
    parse_html(nb::cast<std::string_view>(text), target, max_depth);
}

} // namespace

NB_MODULE(htxml_py, m)
{
    nb::enum_<htxml::ns>(m, "Namespace")
        .value("NONE", htxml::ns::none)
        .value("HTML", htxml::ns::html)
        .value("SVG", htxml::ns::svg)
        .value("MATHML", htxml::ns::mathml)
        .value("OTHER", htxml::ns::other);

    nb::enum_<htxml::format>(m, "Format").value("XML", htxml::format::xml).value("HTML", htxml::format::html);

    nb::class_<htxml::element>(m, "Element")
        .def_ro("name", &htxml::element::name)
        .def_ro("namespace", &htxml::element::space)
        .def_ro("namespace_uri", &htxml::element::namespace_uri)
        .def_prop_ro("local_name", [](const htxml::element& e) { return std::string(e.local_name()); })
        .def_prop_ro("attributes", [](const htxml::element& e) {
            nb::dict out;
            for(const auto& a : e.attributes)
                out[nb::str(a.name.c_str(), a.name.size())] = nb::str(a.value.c_str(), a.value.size());
            return out;
        }, "A new dict of the attributes, in document order.")
        .def("__repr__", [](const htxml::element& e) { return "<htxml.Element " + e.name + ">"; });

    nb::class_<htxml::source_range>(m, "SourceRange", "UTF-8 byte offsets of an element in the input.")
        .def_ro("begin", &htxml::source_range::begin)
        .def_ro("inner_begin", &htxml::source_range::inner_begin)
        .def_ro("inner_end", &htxml::source_range::inner_end)
        .def_ro("end", &htxml::source_range::end);

    nb::class_<htxml::writer>(m, "Writer", nb::is_final(), "Serializes events back to XML or HTML.")
        .def(nb::init<htxml::format>(), "format"_a)
        .def("getvalue", [](const htxml::writer& w) { return w.str(); })
        .def("__str__", [](const htxml::writer& w) { return w.str(); })
        .def("start_element", &htxml::writer::start_element, "element"_a)
        .def("end_element", &htxml::writer::end_element, "element"_a, "range"_a)
        .def("text", &htxml::writer::text, "data"_a)
        .def("cdata", &htxml::writer::cdata, "data"_a)
        .def("comment", &htxml::writer::comment, "data"_a)
        .def("doctype", &htxml::writer::doctype, "data"_a)
        .def("processing_instruction", &htxml::writer::processing_instruction, "target"_a, "data"_a);

    m.def("parse_xml", &parse_xml, "markup"_a, "handler"_a, nb::kw_only(), "lenient"_a = false, "max_depth"_a = 512,
          "Parse XML, calling the methods of `handler`. Raises ParseError.");
    m.def("parse_html", &parse_html, "markup"_a, "handler"_a, nb::kw_only(), "max_depth"_a = 512,
          "Parse HTML, calling the methods of `handler`. Raises ParseError.");
    m.def("parse_xml", &parse_xml_bytes, "markup"_a, "handler"_a, nb::kw_only(), "lenient"_a = false, "max_depth"_a = 512);
    m.def("parse_html", &parse_html_bytes, "markup"_a, "handler"_a, nb::kw_only(), "max_depth"_a = 512);
}
