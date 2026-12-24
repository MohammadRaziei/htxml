#include <nanobind/nanobind.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/string_view.h>

#include <memory>
#include <utility>
#include <vector>

#include "htxml/htxml.h"

namespace nb = nanobind;
using namespace nb::literals;

namespace {

using pairs = std::vector<std::pair<std::string, std::string>>;

pairs copy_of(htxml::attribute_list attributes)
{
    pairs out;
    for(const auto& a : attributes)
        out.emplace_back(a.name(), a.value());
    return out;
}

nb::dict dict_of(const pairs& attributes)
{
    nb::dict out;
    for(const auto& [name, value] : attributes)
        out[nb::str(name.data(), name.size())] = nb::str(value.data(), value.size());
    return out;
}

/// A copy of htxml::element, which Python may keep.
struct py_element {
    std::string name, namespace_uri;
    htxml::ns space;
    pairs attributes;
};

py_element copy_of(const htxml::element& e)
{
    return {std::string(e.name()), std::string(e.namespace_uri()), e.space(), copy_of(e.attributes())};
}

/// Calls `use` with `e` as an htxml::element.
template<class Use>
void as_element(const py_element& e, Use&& use)
{
    std::vector<htxml::attribute> views;
    for(const auto& [name, value] : e.attributes)
        views.emplace_back(name, value);
    use(htxml::element(e.name, e.space, e.namespace_uri, {views.data(), views.size()}));
}

/// Forwards events to the methods a Python object has; a missing method means "not interested".
class python_handler final : public htxml::sax_handler {
public:
    explicit python_handler(nb::handle target)
        : m_start(method(target, "on_start")), m_end(method(target, "on_end")), m_text(method(target, "on_text")),
          m_cdata(method(target, "on_cdata")), m_comment(method(target, "on_comment")), m_doctype(method(target, "on_doctype")),
          m_instruction(method(target, "on_instruction"))
    {
    }

    void on_start(const htxml::element& e) override
    {
        if(!m_start.is_none())
            m_start(nb::cast(copy_of(e)));
    }
    void on_end(const htxml::element& e, const htxml::source_range& r) override
    {
        if(!m_end.is_none())
            m_end(nb::cast(copy_of(e)), nb::cast(r, nb::rv_policy::copy));
    }
    void on_text(std::string_view data) override { call(m_text, data); }
    void on_cdata(std::string_view data) override { call(m_cdata.is_none() ? m_text : m_cdata, data); }
    void on_comment(std::string_view data) override { call(m_comment, data); }
    void on_doctype(std::string_view data) override { call(m_doctype, data); }
    void on_instruction(std::string_view target, std::string_view data) override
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

/// bytes are UTF-8: decoding first reports invalid input as UnicodeDecodeError and keeps the offsets.
nb::str as_text(nb::handle markup)
{
    if(nb::isinstance<nb::bytes>(markup))
        return nb::str(markup.attr("decode")("utf-8"));
    if(!nb::isinstance<nb::str>(markup))
        throw nb::type_error("markup must be str or bytes");
    return nb::borrow<nb::str>(markup);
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

// The parsers keep the Python string, so its bytes outlive them.
struct py_xml_sax {
    nb::str markup;
    bool lenient;
    std::size_t max_depth;
};

struct py_html_sax {
    nb::str markup;
    std::size_t max_depth;
};

struct py_reader {
    nb::str markup;  ///< what an in-place reader reads
    std::unique_ptr<htxml::xml_reader> reader;
    bool finished;
};

/// A copy of htxml::event, whose views last only until the next one.
struct py_event {
    htxml::event_type type;
    std::string name, value, namespace_uri;
    htxml::ns space;
    pairs attributes;
    std::size_t begin, end;
};

py_event next_event(py_reader& self)
{
    const htxml::event e = self.reader->next();
    if(!e) {
        raise_on_error(self.reader->result());
        throw nb::stop_iteration();
    }
    py_event out{e.type(), std::string(e.name()), std::string(e.value()), std::string(e.namespace_uri()), e.space(),
                 copy_of(e.attributes()), e.range().begin, e.range().end};
    return out;
}

/// Only nodes of `doc` that are still attached may be edited through it.
htxml::node& attached(const htxml::document& doc, htxml::node& n)
{
    for(const htxml::node* at = &n; at; at = at->parent())
        if(at == &doc.root())
            return n;
    throw nb::value_error("the node is not part of this document");
}

nb::dict attributes_of(const htxml::node& n)
{
    nb::dict out;
    for(const auto& a : n.attributes())
        out[nb::str(a.name().data(), a.name().size())] = nb::str(a.value().data(), a.value().size());
    return out;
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

    nb::class_<py_element>(m, "Element")
        .def_ro("name", &py_element::name)
        .def_ro("namespace", &py_element::space)
        .def_ro("namespace_uri", &py_element::namespace_uri)
        .def_prop_ro("local_name", [](const py_element& e) {
            return std::string(htxml::element(e.name, e.space, e.namespace_uri).local_name());
        })
        .def_prop_ro("attributes", [](const py_element& e) { return dict_of(e.attributes); },
                     "A new dict of the attributes, in document order.")
        .def("__repr__", [](const py_element& e) { return "<htxml.Element " + e.name + ">"; });

    nb::class_<htxml::source_range>(m, "SourceRange", "UTF-8 byte offsets of an element in the input.")
        .def_ro("begin", &htxml::source_range::begin)
        .def_ro("inner_begin", &htxml::source_range::inner_begin)
        .def_ro("inner_end", &htxml::source_range::inner_end)
        .def_ro("end", &htxml::source_range::end);

    nb::class_<htxml::writer>(m, "Writer", "Serializes events back to markup.")
        .def("getvalue", [](const htxml::writer& w) { return w.str(); })
        .def("__str__", [](const htxml::writer& w) { return w.str(); })
        .def("on_start", [](htxml::writer& w, const py_element& e) {
            as_element(e, [&](const htxml::element& view) { w.on_start(view); });
        }, "element"_a)
        .def("on_end", [](htxml::writer& w, const py_element& e, const htxml::source_range& r) {
            as_element(e, [&](const htxml::element& view) { w.on_end(view, r); });
        }, "element"_a, "range"_a)
        .def("on_text", &htxml::writer::on_text, "data"_a)
        .def("on_cdata", &htxml::writer::on_cdata, "data"_a)
        .def("on_comment", &htxml::writer::on_comment, "data"_a)
        .def("on_doctype", &htxml::writer::on_doctype, "data"_a)
        .def("on_instruction", &htxml::writer::on_instruction, "target"_a, "data"_a);

    nb::class_<htxml::xml_writer, htxml::writer>(m, "XmlWriter", nb::is_final()).def(nb::init<>());
    nb::class_<htxml::html_writer, htxml::writer>(m, "HtmlWriter", nb::is_final()).def(nb::init<>());

    nb::class_<py_xml_sax>(m, "XmlSax", "Parses XML, calling the on_* methods of a handler.")
        .def("__init__", [](py_xml_sax* self, nb::handle markup, bool lenient, std::size_t max_depth) {
            new(self) py_xml_sax{as_text(markup), lenient, max_depth};
        }, "markup"_a, nb::kw_only(), "lenient"_a = false, "max_depth"_a = 512)
        .def("parse", [](const py_xml_sax& self, nb::handle handler) {
            const auto view = nb::cast<std::string_view>(self.markup);
            run(handler, [&](htxml::sax_handler& h) {
                return htxml::xml_sax(view).lenient(self.lenient).max_depth(self.max_depth).parse(h);
            });
        }, "handler"_a, "Raises ParseError.");

    nb::class_<py_html_sax>(m, "HtmlSax", "Parses HTML, calling the on_* methods of a handler.")
        .def("__init__", [](py_html_sax* self, nb::handle markup, std::size_t max_depth) {
            new(self) py_html_sax{as_text(markup), max_depth};
        }, "markup"_a, nb::kw_only(), "max_depth"_a = 512)
        .def("parse", [](const py_html_sax& self, nb::handle handler) {
            const auto view = nb::cast<std::string_view>(self.markup);
            run(handler, [&](htxml::sax_handler& h) { return htxml::html_sax(view).max_depth(self.max_depth).parse(h); });
        }, "handler"_a, "Raises ParseError.");

    nb::enum_<htxml::event_type>(m, "EventType")
        .value("START_ELEMENT", htxml::event_type::start_element)
        .value("END_ELEMENT", htxml::event_type::end_element)
        .value("TEXT", htxml::event_type::text)
        .value("CDATA", htxml::event_type::cdata)
        .value("COMMENT", htxml::event_type::comment)
        .value("DOCTYPE", htxml::event_type::doctype)
        .value("PROCESSING_INSTRUCTION", htxml::event_type::processing_instruction);

    nb::class_<py_event>(m, "Event")
        .def_ro("type", &py_event::type)
        .def_ro("name", &py_event::name)
        .def_ro("value", &py_event::value)
        .def_ro("namespace", &py_event::space)
        .def_ro("namespace_uri", &py_event::namespace_uri)
        .def_ro("begin", &py_event::begin)
        .def_ro("end", &py_event::end, "Set on END_ELEMENT.")
        .def_prop_ro("attributes", [](const py_event& e) { return dict_of(e.attributes); });

    nb::class_<py_reader>(m, "XmlReader",
                          "Pull events from XML. Give the whole markup, or feed() it in pieces and call finish().")
        .def("__init__", [](py_reader* self, nb::handle markup, bool lenient, std::size_t max_depth) {
            const bool whole = !markup.is_none();
            nb::str text = whole ? as_text(markup) : nb::str("");
            auto reader = whole ? std::make_unique<htxml::xml_reader>(nb::cast<std::string_view>(text))
                                : std::make_unique<htxml::xml_reader>();
            reader->lenient(lenient).max_depth(max_depth);
            new(self) py_reader{std::move(text), std::move(reader), whole};
        }, "markup"_a = nb::none(), nb::kw_only(), "lenient"_a = false, "max_depth"_a = 512)
        .def("feed", [](py_reader& self, nb::handle chunk) {
            if(self.finished)
                throw nb::value_error("the reader already has all of its input");
            if(nb::isinstance<nb::bytes>(chunk)) {  // may split a character: passed on as it is
                const auto data = nb::cast<nb::bytes>(chunk);
                self.reader->feed({data.c_str(), data.size()});
            } else {
                const nb::str text = as_text(chunk);
                self.reader->feed(nb::cast<std::string_view>(text));
            }
        }, "chunk"_a)
        .def("finish", [](py_reader& self) {
            self.finished = true;
            self.reader->finish();
        })
        .def("__iter__", [](nb::handle self) { return nb::borrow(self); })
        .def("__next__", &next_event, "Stops when more input is needed, too. Raises ParseError.");

    nb::enum_<htxml::node_type>(m, "NodeType")
        .value("DOCUMENT", htxml::node_type::document)
        .value("ELEMENT", htxml::node_type::element)
        .value("TEXT", htxml::node_type::text)
        .value("CDATA", htxml::node_type::cdata)
        .value("COMMENT", htxml::node_type::comment)
        .value("DOCTYPE", htxml::node_type::doctype)
        .value("PROCESSING_INSTRUCTION", htxml::node_type::processing_instruction);

    constexpr auto inside = nb::rv_policy::reference_internal;  // a node keeps its document alive
    nb::class_<htxml::node>(m, "Node")
        .def_prop_ro("type", &htxml::node::type)
        .def_prop_ro("namespace", &htxml::node::space)
        .def_prop_ro("namespace_uri", [](const htxml::node& n) { return std::string(n.namespace_uri()); })
        .def_prop_ro("name", [](const htxml::node& n) { return std::string(n.name()); })
        .def_prop_ro("value", [](const htxml::node& n) { return std::string(n.value()); })
        .def_prop_ro("attributes", &attributes_of, "A new dict of the attributes, in document order.")
        .def_prop_ro("parent", &htxml::node::parent, inside)
        .def_prop_ro("children", [inside](nb::handle self) {
            nb::list out;
            for(htxml::node* c = nb::cast<htxml::node&>(self).first_child(); c; c = c->next_sibling())
                out.append(nb::cast(c, inside, self));
            return out;
        })
        .def("child", &htxml::node::child, "name"_a, inside)
        .def("__repr__", [](const htxml::node& n) { return "<htxml.Node " + std::string(n.name()) + ">"; });

    nb::class_<htxml::document>(m, "Document", "What XmlDocument and HtmlDocument share.")
        .def_prop_ro("root", &htxml::document::root, inside)
        .def_prop_ro("document_element", &htxml::document::document_element, inside)
        .def("append_element", [](htxml::document& d, htxml::node& parent, std::string_view name) -> htxml::node& {
            return d.append_element(attached(d, parent), name);
        }, "parent"_a, "name"_a, inside)
        .def("append_text", [](htxml::document& d, htxml::node& parent, std::string_view text) -> htxml::node& {
            return d.append_text(attached(d, parent), text);
        }, "parent"_a, "text"_a, inside)
        .def("set_attribute", [](htxml::document& d, htxml::node& element, std::string_view name, std::string_view value) {
            if(element.type() != htxml::node_type::element)
                throw nb::value_error("only elements have attributes");
            d.set_attribute(attached(d, element), name, value);
        }, "element"_a, "name"_a, "value"_a)
        .def("remove", [](htxml::document& d, htxml::node& child) { d.remove(attached(d, child)); }, "child"_a);

    // Loaded once, in the constructor: loading again would invalidate the nodes Python still holds.
    nb::class_<htxml::xml_document, htxml::document>(m, "XmlDocument", nb::is_final())
        .def("__init__", [](htxml::xml_document* self, nb::handle markup, bool lenient, std::size_t max_depth,
                            bool skip_blank_text) {
            const nb::str text = as_text(markup);
            htxml::xml_document doc;
            doc.lenient(lenient).max_depth(max_depth).skip_blank_text(skip_blank_text);
            raise_on_error(doc.load(nb::cast<std::string_view>(text)));
            new(self) htxml::xml_document(std::move(doc));
        }, "markup"_a, nb::kw_only(), "lenient"_a = false, "max_depth"_a = 512, "skip_blank_text"_a = false)
        .def("to_string", [](const htxml::xml_document& d) { return d.to_string(); })
        .def("__str__", [](const htxml::xml_document& d) { return d.to_string(); });

    nb::class_<htxml::html_document, htxml::document>(m, "HtmlDocument", nb::is_final())
        .def("__init__", [](htxml::html_document* self, nb::handle markup, std::size_t max_depth, bool skip_blank_text) {
            const nb::str text = as_text(markup);
            htxml::html_document doc;
            doc.max_depth(max_depth).skip_blank_text(skip_blank_text);
            raise_on_error(doc.load(nb::cast<std::string_view>(text)));
            new(self) htxml::html_document(std::move(doc));
        }, "markup"_a, nb::kw_only(), "max_depth"_a = 512, "skip_blank_text"_a = false)
        .def("to_string", [](const htxml::html_document& d) { return d.to_string(); })
        .def("__str__", [](const htxml::html_document& d) { return d.to_string(); });
}
