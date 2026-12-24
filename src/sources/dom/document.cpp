#include "htxml/document.h"

#include "common/scanner.h"
#include "htxml/reader.h"
#include "dom/storage.h"

#include <algorithm>
#include <cstring>
#include <functional>
#include <limits>
#include <new>

namespace htxml {

node* node::child(std::string_view name) const noexcept
{
    for(node* c = m_first_child; c; c = c->m_next)
        if(c->m_type == node_type::element && c->name() == name)
            return c;
    return nullptr;
}

const attribute_node* node::attribute(std::string_view name) const noexcept
{
    for(const attribute_node* a = m_attributes; a; a = a->next())
        if(a->name() == name)
            return a;
    return nullptr;
}

node* node::next_in(const node* top) const noexcept
{
    if(m_first_child)
        return m_first_child;
    for(const node* n = this; n && n != top; n = n->m_parent)
        if(n->m_next)
            return n->m_next;
    return nullptr;
}

document::document() { reset(); }
document::~document() = default;
document::document(document&&) noexcept = default;
document& document::operator=(document&&) noexcept = default;

void document::reset()
{
    if(m_storage)
        m_storage->rewind();
    else
        m_storage = std::make_unique<storage>();
    m_root = ::new(m_storage->allocate(sizeof(node))) node();
}

node* document::document_element() const noexcept
{
    for(node* c = m_root->m_first_child; c; c = c->m_next)
        if(c->m_type == node_type::element)
            return c;
    return nullptr;
}

std::string_view document::store(std::string_view text)
{
    if(text.empty())
        return {};
    const std::less<const char*> before;
    if(!before(text.data(), m_storage->input_begin) && before(text.data(), m_storage->input_end))
        return text;
    char* copy = static_cast<char*>(m_storage->allocate(text.size()));
    std::memcpy(copy, text.data(), text.size());
    return {copy, text.size()};
}

const std::string_view* document::intern(std::string_view uri)
{
    if(uri.empty())
        return nullptr;
    for(const auto* known : m_storage->uris)
        if(*known == uri)
            return known;
    char* copy = static_cast<char*>(m_storage->allocate(uri.size()));
    std::memcpy(copy, uri.data(), uri.size());
    const auto* view = ::new(m_storage->allocate(sizeof(std::string_view))) std::string_view(copy, uri.size());
    m_storage->uris.push_back(view);
    return view;
}

node& document::append(node& parent, node_type type)
{
    node* n = ::new(m_storage->allocate(sizeof(node))) node();
    n->m_type = type;
    n->m_parent = &parent;
    if(node* first = parent.m_first_child) {
        n->m_previous = first->m_previous;
        first->m_previous->m_next = n;
        first->m_previous = n;
    } else {
        parent.m_first_child = n;
        n->m_previous = n;
    }
    return *n;
}

void document::set_name(node& n, std::string_view name)
{
    const auto kept = store(name);
    n.m_name = kept.data();
    n.m_name_size = static_cast<std::uint32_t>(kept.size());
}

void document::set_value(node& n, std::string_view value)
{
    const auto kept = store(value);
    n.m_value = kept.data();
    n.m_extra = static_cast<std::uint32_t>(kept.size());
}

attribute_node& document::new_attribute(std::string_view name, std::string_view value)
{
    auto* a = ::new(m_storage->allocate(sizeof(attribute_node))) attribute_node();
    const auto key = store(name);
    const auto kept = store(value);
    a->m_name = key.data();
    a->m_name_size = static_cast<std::uint32_t>(key.size());
    a->m_value = kept.data();
    a->m_value_size = static_cast<std::uint32_t>(kept.size());
    return *a;
}

node& document::append_element(node& parent, std::string_view name)
{
    node& n = append(parent, node_type::element);
    set_name(n, name);
    n.m_space = parent.m_space;
    n.m_uri = parent.m_type == node_type::element ? parent.m_uri : nullptr;
    return n;
}

node& document::append_text(node& parent, std::string_view text)
{
    node& n = append(parent, node_type::text);
    set_value(n, text);
    return n;
}

void document::set_attribute(node& element, std::string_view name, std::string_view value)
{
    attribute_node** link = &element.m_attributes;
    for(; *link; link = &(*link)->m_next) {
        if((*link)->name() == name) {
            const auto kept = store(value);
            (*link)->m_value = kept.data();
            (*link)->m_value_size = static_cast<std::uint32_t>(kept.size());
            return;
        }
    }
    *link = &new_attribute(name, value);
}

void document::remove(node& child) noexcept
{
    node* parent = child.m_parent;
    if(!parent)
        return;
    if(parent->m_first_child == &child) {
        parent->m_first_child = child.m_next;
        if(child.m_next)
            child.m_next->m_previous = child.m_previous;
    } else {
        child.m_previous->m_next = child.m_next;
        (child.m_next ? child.m_next : parent->m_first_child)->m_previous = child.m_previous;
    }
    child.m_parent = child.m_previous = child.m_next = nullptr;
}

namespace {

bool is_blank(std::string_view text) noexcept
{
    for(const char c : text)
        if(!detail::is_space(c))
            return false;
    return true;
}

} // namespace

/// Builds the tree from parser events: the path of HTML and of lenient XML.
class document::builder : public sax_handler {
public:
    explicit builder(document& doc) : m_doc(doc), m_current(doc.m_root) {}

    void on_start(const element& e) override
    {
        node& n = m_doc.append(*m_current, node_type::element);
        m_doc.set_name(n, e.name);
        n.m_space = e.space;
        n.m_uri = m_doc.intern(e.namespace_uri);
        attribute_node** link = &n.m_attributes;
        for(const auto& a : e.attributes) {
            attribute_node* out = &m_doc.new_attribute(a.name, a.value);
            *link = out;
            link = &out->m_next;
        }
        m_current = &n;
    }
    void on_end(const element&, const source_range& range) override
    {
        m_current->m_extra = static_cast<std::uint32_t>(range.begin);
        m_current->m_end = static_cast<std::uint32_t>(range.end);
        m_current = m_current->m_parent;
    }
    void on_text(std::string_view data) override
    {
        if(m_doc.m_skip_blank && is_blank(data))
            return;
        node* last = m_current->last_child();
        if(last && last->m_type == node_type::text) {  // one run of text is one node
            std::string joined(last->value());
            joined += data;
            m_doc.set_value(*last, joined);
        } else {
            add(node_type::text, data);
        }
    }
    void on_cdata(std::string_view data) override { add(node_type::cdata, data); }
    void on_comment(std::string_view data) override { add(node_type::comment, data); }
    void on_doctype(std::string_view data) override { add(node_type::doctype, data); }
    void on_instruction(std::string_view target, std::string_view data) override
    {
        m_doc.set_name(add(node_type::processing_instruction, data), target);
    }

private:
    node& add(node_type type, std::string_view value)
    {
        node& n = m_doc.append(*m_current, type);
        m_doc.set_value(n, value);
        return n;
    }

    document& m_doc;
    node* m_current;
};

namespace {

parse_result too_large()
{
    parse_result r;
    r.ok = false;
    r.error.message = "a document is limited to 4 GiB";
    return r;
}

} // namespace

parse_result document::load_xml(std::string_view input, bool copy, bool lenient, std::size_t max_depth)
{
    reset();
    if(input.size() > std::numeric_limits<std::uint32_t>::max())
        return too_large();
    if(copy && !input.empty()) {
        // One copy up front; names, values and text then point into it.
        char* kept = static_cast<char*>(m_storage->allocate(input.size()));
        std::memcpy(kept, input.data(), input.size());
        input = {kept, input.size()};
    }
    m_storage->input_begin = input.data();
    m_storage->input_end = input.data() + input.size();
    if(!lenient)
        return load_strict_xml(input, max_depth);
    // The reader forgives; the builder makes nodes of what it reports.
    builder build(*this);
    xml_reader reader(input);
    reader.lenient().max_depth(max_depth);
    element scratch;
    while(const event e = reader.next()) {
        switch(e.type) {
        case event_type::start_element:
            scratch.name = e.name;
            scratch.space = e.space;
            scratch.namespace_uri = e.namespace_uri;
            scratch.attributes.clear();
            for(auto a = e.begin_attributes(); a != e.end_attributes(); ++a)
                scratch.attributes.push_back({std::string(a->name), std::string(a->value)});
            build.on_start(scratch);
            break;
        case event_type::end_element: build.on_end(scratch, e.range); break;
        case event_type::text: build.on_text(e.value); break;
        case event_type::cdata: build.on_cdata(e.value); break;
        case event_type::comment: build.on_comment(e.value); break;
        case event_type::doctype: build.on_doctype(e.value); break;
        case event_type::processing_instruction: build.on_instruction(e.name, e.value); break;
        case event_type::none: break;
        }
    }
    return reader.result();
}

parse_result document::load_html(std::string_view input, std::size_t max_depth)
{
    reset();
    if(input.size() > std::numeric_limits<std::uint32_t>::max())
        return too_large();
    builder build(*this);
    return html_sax(input).max_depth(max_depth).parse(build);
}

std::string document::to_string(format target) const
{
    xml_writer as_xml;
    html_writer as_html;
    writer& out = target == format::xml ? static_cast<writer&>(as_xml) : as_html;
    element scratch;
    const auto fill = [&scratch](const node& n) {
        scratch.name = n.name();
        scratch.space = n.space();
        scratch.namespace_uri = n.namespace_uri();
        scratch.attributes.clear();
        for(auto a = n.first_attribute(); a; a = a->next())
            scratch.attributes.push_back({std::string(a->name()), std::string(a->value())});
    };
    // Iterative, so that a deep tree built by hand cannot overflow the stack.
    for(const node* n = m_root->m_first_child; n;) {
        switch(n->m_type) {
        case node_type::element: fill(*n); out.on_start(scratch); break;
        case node_type::text: out.on_text(n->value()); break;
        case node_type::cdata: out.on_cdata(n->value()); break;
        case node_type::comment: out.on_comment(n->value()); break;
        case node_type::doctype: out.on_doctype(n->value()); break;
        case node_type::processing_instruction: out.on_instruction(n->name(), n->value()); break;
        case node_type::document: break;
        }
        if(n->m_first_child) {
            n = n->m_first_child;
            continue;
        }
        for(;;) {
            if(n->m_type == node_type::element) {
                fill(*n);
                out.on_end(scratch, {});
            }
            if(n->m_next) {
                n = n->m_next;
                break;
            }
            n = n->m_parent;
            if(!n || n == m_root) {
                n = nullptr;
                break;
            }
        }
    }
    return out.str();
}

} // namespace htxml
