#include "doctest.h"
#include "common/entities.h"

using namespace htxml::detail;

static std::string decode(std::string_view in, entity_set set, bool strict = false)
{
    std::string out;
    std::size_t at = 0;
    return decode_entities(in, set, strict, out, at) ? out : "<error>";
}

TEST_CASE("entities")
{
    CHECK(decode("a&amp;b&#65;&#x42;", entity_set::xml, true) == std::string("a&bAB"));
    CHECK(decode("a&nbsp;b", entity_set::html) == std::string("a\xc2\xa0" "b"));
    CHECK(decode("a&nbsp;b", entity_set::xml, true) == std::string("<error>"));
    CHECK(decode("a&nbsp;b & c &zz; &", entity_set::xml) == std::string("a&nbsp;b & c &zz; &"));
    CHECK(decode("&nbsp&copy2 &notit; &#65 &#x41z &zz", entity_set::html_text) == std::string("\xc2\xa0\xc2\xa9" "2 \xc2\xac" "it; A Az &zz"));
    CHECK(decode("?a=1&copy=2&amp x&ltd", entity_set::html_attribute) == std::string("?a=1&copy=2& x&ltd"));
    CHECK(decode("&nbsp", entity_set::html) == std::string("&nbsp"));
    CHECK(decode("&#x80;", entity_set::html) == std::string("\xe2\x82\xac"));
    CHECK(decode("&#0;", entity_set::xml, true) == std::string("<error>"));
    CHECK(decode("&#99999999999;", entity_set::xml, true) == std::string("<error>"));
}
