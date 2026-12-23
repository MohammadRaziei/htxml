#include "doctest.h"
#include "common/scanner.h"

using namespace htxml::detail;

TEST_CASE("scanner")
{
    scanner s{"svg:rect  x-->tail"};
    CHECK(s.read_name() == std::string_view("svg:rect"));
    CHECK(s.skip_space());
    std::string_view body;
    CHECK(s.read_until("-->", body));
    CHECK(body == std::string_view("x"));
    CHECK(!s.read_until("?>", body));
    CHECK(normalize_newlines("a\r\nb\rc") == std::string("a\nb\nc"));
    const auto e = make_error("a\nbc", 3, "x");
    CHECK((!e && e.error.line == 2 && e.error.column == 2));
}
