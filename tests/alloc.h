// Counts every call of operator new in a test program that links alloc_count.cpp.  Read-only.
#pragma once
#include <atomic>
extern std::atomic<long long> g_allocations;
