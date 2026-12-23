#pragma once

#include "sax.h"
#include "writer.h"

#include <cstdint>
#include <memory>

namespace htxml {

enum class node_type : std::uint8_t { document, element, text, cdata, comment, doctype, processing_instruction };

class document;

class attribute_node {
public:
    std::string_view name() const noexcept { return {m_name, m_name_size}; }
    std::string_view value() const noexcept { return {m_value, m_value_size}; }
    const attribute_node* next() const noexcept { return m_next; }

private:
    friend class document;
    const char* m_name = nullptr;
    const char* m_value = nullptr;
    std::uint32_t m_name_size = 0, m_value_size = 0;
    attribute_node* m_next = nullptr;
};

/// for(const attribute_node& a : node.attributes())
struct attribute_range {
    struct iterator {
        const attribute_node* at;
        const attribute_node& operator*() const noexcept { return *at; }
        const attribute_node* operator->() const noexcept { return at; }
        iterator& operator++() noexcept { at = at->next(); return *this; }
        bool operator!=(const iterator& other) const noexcept { return at != other.at; }
        bool operator==(const iterator& other) const noexcept { return at == other.at; }
    };
    const attribute_node* first;
    iterator begin() const noexcept { return {first}; }
    iterator end() const noexcept { return {nullptr}; }
};

/// A node of a document. Nodes belong to their document and live as long as it does.
class node {
public:
    node_type type() const noexcept { return m_type; }
    ns space() const noexcept { return m_space; }
    /// Element name or processing instruction target.
    std::string_view name() const noexcept { return {m_name, m_name_size}; }
    /// Content of text, CDATA, comment, DOCTYPE and instruction nodes.
    std::string_view value() const noexcept
    {
        return m_type == node_type::element ? std::string_view() : std::string_view(m_value, m_extra);
    }
    std::string_view namespace_uri() const noexcept
    {
        return m_type == node_type::element && m_uri ? *m_uri : std::string_view();
    }

    node* parent() const noexcept { return m_parent; }
    node* first_child() const noexcept { return m_first_child; }
    node* last_child() const noexcept { return m_first_child ? m_first_child->m_previous : nullptr; }
    node* next_sibling() const noexcept { return m_next; }
    node* previous_sibling() const noexcept
    {
        return m_parent && m_parent->m_first_child != this ? m_previous : nullptr;
    }
    const attribute_node* first_attribute() const noexcept { return m_attributes; }
    attribute_range attributes() const noexcept { return attribute_range{m_attributes}; }

    /// The first child element called `name`, or null.
    node* child(std::string_view name) const noexcept;
    /// The attribute called `name`, or null.
    const attribute_node* attribute(std::string_view name) const noexcept;
    /// The node after this one in document order, staying inside `top`; null at the end.
    node* next_in(const node* top) const noexcept;

    /// Byte offsets of a parsed element in its input; both 0 for other nodes.
    std::size_t source_begin() const noexcept { return m_type == node_type::element ? m_extra : 0; }
    std::size_t source_end() const noexcept { return m_type == node_type::element ? m_end : 0; }

    /// Free for the layer above, for example a computed style.
    void* user_data = nullptr;

private:
    friend class document;
    node_type m_type = node_type::document;
    ns m_space = ns::none;
    std::uint32_t m_name_size = 0;
    std::uint32_t m_extra = 0;  ///< element: source begin; otherwise the size of the value
    std::uint32_t m_end = 0;    ///< element: source end
    const char* m_name = nullptr;
    union {
        const char* m_value = nullptr;  ///< all but elements
        const std::string_view* m_uri;  ///< elements
    };
    node* m_parent = nullptr;
    node* m_first_child = nullptr;
    node* m_next = nullptr;
    node* m_previous = nullptr;  ///< of the first child: the last one
    attribute_node* m_attributes = nullptr;
};

/// A tree of nodes: the part that XML and HTML documents share. Create an xml_document or an html_document.
/// Loading replaces the content and reuses its memory; after a failure the tree holds what was read.
class document {
public:
    node& root() const noexcept { return *m_root; }
    /// The first top-level element, or null.
    node* document_element() const noexcept;

    /// New names and values are copied into the document.
    node& append_element(node& parent, std::string_view name);
    node& append_text(node& parent, std::string_view text);
    void set_attribute(node& element, std::string_view name, std::string_view value);
    /// Detaches `child` and its subtree. Its memory is released with the document.
    void remove(node& child) noexcept;

    std::string to_string(format target) const;

protected:
    document();
    ~document();
    document(document&&) noexcept;
    document& operator=(document&&) noexcept;

    parse_result load_xml(std::string_view input, bool copy, bool lenient, std::size_t max_depth);
    parse_result load_html(std::string_view input, std::size_t max_depth);

private:
    parse_result load_strict_xml(std::string_view input, std::size_t max_depth);

protected:

    bool m_skip_blank = false;

private:
    class builder;
    class xml_loader;
    struct storage;

    void reset();
    node& append(node& parent, node_type type);
    std::string_view store(std::string_view text);
    void set_name(node& n, std::string_view name);
    void set_value(node& n, std::string_view value);
    attribute_node& new_attribute(std::string_view name, std::string_view value);
    const std::string_view* intern(std::string_view uri);

    std::unique_ptr<storage> m_storage;
    node* m_root = nullptr;
};

class xml_document final : public document {
public:
    /// See xml_sax::lenient().
    xml_document& lenient(bool on = true) noexcept { m_lenient = on; return *this; }
    xml_document& max_depth(std::size_t depth) noexcept { m_max_depth = depth; return *this; }
    /// Do not keep text that is only white space, as pugixml does by default. It can matter in mixed content.
    xml_document& skip_blank_text(bool on = true) noexcept { m_skip_blank = on; return *this; }

    parse_result load(std::string_view input) { return load_xml(input, true, m_lenient, m_max_depth); }
    /// Like load(), but keeps views into `input` instead of copying it: `input` must outlive the document.
    parse_result load_view(std::string_view input) { return load_xml(input, false, m_lenient, m_max_depth); }

    using document::to_string;
    std::string to_string() const { return to_string(format::xml); }

private:
    std::size_t m_max_depth = 512;
    bool m_lenient = false;
};

class html_document final : public document {
public:
    html_document& max_depth(std::size_t depth) noexcept { m_max_depth = depth; return *this; }
    html_document& skip_blank_text(bool on = true) noexcept { m_skip_blank = on; return *this; }

    parse_result load(std::string_view input) { return load_html(input, m_max_depth); }

    using document::to_string;
    std::string to_string() const { return to_string(format::html); }

private:
    std::size_t m_max_depth = 512;
};

} // namespace htxml
