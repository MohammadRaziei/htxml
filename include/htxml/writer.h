#pragma once

#include "handler.h"

namespace htxml {

enum class format { xml, html };

/// A handler that serializes events back to markup, so parsers can feed it directly.
class writer : public handler {
public:
    explicit writer(format target) : m_format(target) {}

    /// The markup written so far.
    const std::string& str() const noexcept { return m_out; }

    void start_element(const element& e) override;
    void end_element(const element& e, const source_range& range) override;
    void text(std::string_view data) override;
    void cdata(std::string_view data) override;
    void comment(std::string_view data) override;
    void doctype(std::string_view data) override;
    void processing_instruction(std::string_view target, std::string_view data) override;

private:
    struct open_element {
        std::string default_uri;  ///< the default namespace in scope inside it
        bool raw_text;
    };

    void finish_tag();  ///< writes the pending '>'

    format m_format;
    std::string m_out;
    std::vector<open_element> m_open;
    bool m_pending = false;
};

} // namespace htxml
