// Deterministic mutation test: no input may crash a parser or unbalance its events.
#include "check.h"
#include "htxml/htxml.h"

#include <random>

struct balance : htxml::handler {
    long depth = 0;
    void start_element(const htxml::element&) override { ++depth; }
    void end_element(const htxml::element&, const htxml::source_range& r) override
    {
        --depth;
        CHECK(r.begin <= r.inner_begin && r.inner_begin <= r.inner_end && r.inner_end <= r.end);
    }
};

int main()
{
    const std::string seeds[] = {
        "<svg xmlns='http://www.w3.org/2000/svg'><foreignObject><div>a<br>&nbsp;</div></foreignObject></svg>",
        "<!DOCTYPE html><p>x<svg><foreignObject><math><mtext><b>y</b></mtext></math></foreignObject></svg><table><tr><td>",
        "<?xml version='1.0'?><!--c--><a:r xmlns:a='u'><![CDATA[z]]><script></script></a:r>"};
    const std::string pieces[] = {"<", ">", "/", "\"", "'", "=", "&", ";", "!", "-", "[", "]", "?", " ", "</", "<svg>", "<p>", "x"};
    std::mt19937 rng(1);
    for(int i = 0; i < 20000; ++i) {
        std::string in = seeds[rng() % 3];
        for(int k = int(rng() % 6); k >= 0 && !in.empty(); --k) {
            const auto at = rng() % in.size();
            switch(rng() % 3) {
            case 0: in.erase(at, 1 + rng() % 8); break;
            case 1: in.insert(at, pieces[rng() % std::size(pieces)]); break;
            default: in.resize(at); break;
            }
        }
        for(int mode = 0; mode < 3; ++mode) {
            balance b;
            htxml::xml_options options;
            options.lenient = mode == 1;
            const auto r = mode == 2 ? htxml::parse_html(in, b) : htxml::parse_xml(in, b, options);
            if(r)
                CHECK_EQ(b.depth, 0L);
        }
    }
    return failures != 0;
}
