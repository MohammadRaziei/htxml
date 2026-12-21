#include "check.h"
#include "entities.h"

using namespace htxml::detail;

static std::string decode(std::string_view in, entity_set set, bool strict = false)
{
    std::string out;
    std::size_t at = 0;
    return decode_entities(in, set, strict, out, at) ? out : "<error>";
}

int main()
{
    CHECK_EQ(decode("a&amp;b&#65;&#x42;", entity_set::xml, true), std::string("a&bAB"));
    CHECK_EQ(decode("a&nbsp;b", entity_set::html), std::string("a\xc2\xa0" "b"));
    CHECK_EQ(decode("a&nbsp;b", entity_set::xml, true), std::string("<error>"));
    CHECK_EQ(decode("a&nbsp;b & c &zz; &", entity_set::xml), std::string("a&nbsp;b & c &zz; &"));
    CHECK_EQ(decode("&#x80;", entity_set::html), std::string("\xe2\x82\xac"));
    CHECK_EQ(decode("&#0;", entity_set::xml, true), std::string("<error>"));
    CHECK_EQ(decode("&#99999999999;", entity_set::xml, true), std::string("<error>"));
    return failures != 0;
}
