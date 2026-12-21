#include "check.h"
#include "scanner.h"

using namespace htxml::detail;

int main()
{
    scanner s{"svg:rect  x-->tail"};
    CHECK_EQ(s.read_name(), std::string_view("svg:rect"));
    CHECK(s.skip_space());
    std::string_view body;
    CHECK(s.read_until("-->", body));
    CHECK_EQ(body, std::string_view("x"));
    CHECK(!s.read_until("?>", body));
    CHECK_EQ(normalize_newlines("a\r\nb\rc"), std::string("a\nb\nc"));
    const auto e = make_error("a\nbc", 3, "x");
    CHECK(!e && e.error.line == 2 && e.error.column == 2);
    return failures != 0;
}
