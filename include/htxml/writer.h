#pragma once

#include "sax_handler.h"

#include <vector>

namespace htxml {

enum class format { xml, html };

/// A sax_handler that serializes events back to markup; use xml_writer or html_writer.
///
/// format::html writes names and values as they are. format::xml makes what HTML allows and XML does
/// not safe: a bad name character becomes _xHHHH_ ("@click" is "_x0040_click"), as does the ':' of an
/// undeclared prefix (xlink is declared instead), and control characters are dropped. A document without exactly one root element is wrapped in <root>.
class writer : public sax_handler {
public:

    /// The markup written so far.
    std::string str() const;

    void on_start(const element& e) override;
    void on_end(const element& e, const source_range& range) override;
    void on_text(std::string_view data) override;
    void on_cdata(std::string_view data) override;
    void on_comment(std::string_view data) override;
    void on_doctype(std::string_view data) override;
    void on_instruction(std::string_view target, std::string_view data) override;

protected:
    explicit writer(format target) : m_format(target) {}

private:
    struct open_element {
        std::string name;                   ///< as written
        std::string default_uri;            ///< the default namespace in scope inside it
        std::vector<std::string> prefixes;  ///< declared by it
        bool raw_text;
    };

    void finish_tag();  ///< writes the pending '>'
    void put_text(std::string_view data, bool raw);
    bool declared(std::string_view prefix, const open_element& self) const;
    std::string safe_name(std::string_view name, const open_element& self) const;

    format m_format;
    std::string m_prolog;  ///< XML only: what was written before the first element
    std::string m_out;
    std::size_t m_roots = 0;
    bool m_loose_text = false;  ///< text outside every element
    std::vector<open_element> m_open;
    bool m_pending = false;
};

/// Writes safe XML, whatever the events came from.
class xml_writer final : public writer {
public:
    xml_writer() : writer(format::xml) {}
};

/// Writes HTML: names and values as they are.
class html_writer final : public writer {
public:
    html_writer() : writer(format::html) {}
};

} // namespace htxml
