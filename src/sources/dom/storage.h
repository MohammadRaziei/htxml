#pragma once

#include "htxml/document.h"

#include <algorithm>
#include <vector>

namespace htxml {

/// Page allocator: nodes are trivially destructible, so pages are only rewound or freed.
struct document::storage {
    static constexpr std::size_t first_page = 16 * 1024;
    static constexpr std::size_t last_page = 1024 * 1024;

    struct page {
        std::unique_ptr<char[]> data;
        std::size_t size;
    };
    std::vector<page> pages;
    std::vector<std::unique_ptr<char[]>> large;  ///< blocks of their own, freed on reuse
    std::vector<const std::string_view*> uris;
    std::size_t used_pages = 0;
    char* next = nullptr;
    std::size_t left = 0;
    const char* input_begin = nullptr;  ///< views into [input_begin, input_end) need no copy
    const char* input_end = nullptr;

    void rewind() noexcept
    {
        large.clear();
        uris.clear();
        used_pages = 0;
        next = nullptr;
        left = 0;
        input_begin = input_end = nullptr;
    }

    void* allocate(std::size_t size)
    {
        size = (size + 7u) & ~std::size_t{7};
        if(size > left) {
            if(size > first_page / 2) {
                large.emplace_back(new char[size]);
                return large.back().get();
            }
            if(used_pages == pages.size()) {
                const std::size_t capacity = pages.empty() ? first_page : std::min(pages.back().size * 2, last_page);
                pages.push_back({std::unique_ptr<char[]>(new char[capacity]), capacity});
            }
            next = pages[used_pages].data.get();
            left = pages[used_pages].size;
            ++used_pages;
        }
        void* out = next;
        next += size;
        left -= size;
        return out;
    }
};

} // namespace htxml
