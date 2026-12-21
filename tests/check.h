#pragma once

#include <iostream>

inline int failures = 0;

#define CHECK(cond) \
    do { if(!(cond)) { ++failures; std::cerr << __FILE__ << ':' << __LINE__ << ": CHECK(" #cond ")\n"; } } while(0)
#define CHECK_EQ(a, b) \
    do { const auto& a_ = (a); const auto& b_ = (b); \
         if(!(a_ == b_)) { ++failures; std::cerr << __FILE__ << ':' << __LINE__ << ":\n  got:  " << a_ << "\n  want: " << b_ << '\n'; } } while(0)
