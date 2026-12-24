// Parsing throughput against pugixml (which also builds its DOM). Best of 9 runs.
#include <htxml/htxml.h>
#include <pugixml.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>

template<class F>
void run(const char* name, std::size_t bytes, F parse)
{
    double best = 1e9;
    for(int i = 0; i < 9; ++i) {
        const auto start = std::chrono::steady_clock::now();
        parse();
        best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    }
    std::printf("  %-28s %7.0f MB/s\n", name, double(bytes) / best / 1e6);
}

static void measure(const char* title, const std::string& xml)
{
    std::printf("%s (%.1f MB)\n", title, double(xml.size()) / 1e6);
    htxml::event_type last{};
    run("htxml reader, whole input", xml.size(), [&] {
        htxml::xml_reader reader(xml);
        while(const auto e = reader.next())
            last = e.type();
        if(!reader.result())
            std::puts("error");
    });
    run("htxml reader, 64 KB chunks", xml.size(), [&] {
        htxml::xml_reader reader;
        for(std::size_t at = 0; at < xml.size(); at += 65536) {
            reader.feed(std::string_view(xml).substr(at, 65536));
            while(const auto e = reader.next())
                last = e.type();
        }
        reader.finish();
        while(const auto e = reader.next())
            last = e.type();
    });
    htxml::sax_handler ignore;
    run("htxml xml_sax", xml.size(), [&] { htxml::xml_sax(xml).parse(ignore); });
    std::puts("  -- DOM --");
    run("htxml load", xml.size(), [&] {
        htxml::xml_document doc;
        doc.load(xml);
    });
    run("htxml load_view", xml.size(), [&] {
        htxml::xml_document doc;
        doc.load_view(xml);
    });
    htxml::xml_document reused;
    reused.skip_blank_text();
    run("htxml view, reused, no blanks", xml.size(), [&] { reused.load_view(xml); });
    run("pugixml load_buffer", xml.size(), [&] {
        pugi::xml_document doc;
        doc.load_buffer(xml.data(), xml.size());
    });
    // In place modifies its input, so each run needs a fresh copy, made outside the timer.
    double best = 1e9;
    for(int i = 0; i < 9; ++i) {
        std::string copy = xml;
        const auto start = std::chrono::steady_clock::now();
        {
            pugi::xml_document doc;
            doc.load_buffer_inplace(copy.data(), copy.size());
        }
        best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    }
    std::printf("  %-28s %7.0f MB/s\n", "pugixml load_buffer_inplace", double(xml.size()) / best / 1e6);
}

int main()
{
    std::string svg = "<svg xmlns=\"http://www.w3.org/2000/svg\">";
    std::string prose = "<doc>";
    for(int i = 0; i < 60000; ++i) {
        svg += "<g id=\"n" + std::to_string(i) + "\" class=\"node\"><rect x=\"1\" y=\"2\" width=\"30\" height=\"40\""
               " fill=\"#336699\"/><text x=\"5\">label &amp; text</text></g>\n";
        prose += "<p>Lorem ipsum dolor sit amet, consectetur adipiscing elit, sed do eiusmod tempor incididunt ut labore "
                 "et dolore magna aliqua. Ut enim ad minim veniam, quis nostrud exercitation ullamco laboris.</p>\n";
    }
    measure("markup heavy (SVG)", svg + "</svg>");
    measure("text heavy", prose + "</doc>");
}
