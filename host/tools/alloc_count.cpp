// SPDX-License-Identifier: GPL-3.0-only
#include "alloc_count.h"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <new>

namespace {

constexpr size_t kHeader = 16;   // keeps the user block 16-byte aligned (what operator new promises)
std::atomic<size_t> g_live{0};
std::atomic<size_t> g_peak{0};

void* counted_alloc(size_t n) {
    void* p = std::malloc(n + kHeader);
    if (!p) return nullptr;
    *static_cast<size_t*>(p) = n;
    size_t live = g_live.fetch_add(n, std::memory_order_relaxed) + n;
    size_t pk = g_peak.load(std::memory_order_relaxed);
    while (live > pk && !g_peak.compare_exchange_weak(pk, live, std::memory_order_relaxed)) {}
    return static_cast<char*>(p) + kHeader;
}

void counted_free(void* user) noexcept {
    if (!user) return;
    void* p = static_cast<char*>(user) - kHeader;
    g_live.fetch_sub(*static_cast<size_t*>(p), std::memory_order_relaxed);
    std::free(p);
}

}  // namespace

size_t ac_live() { return g_live.load(std::memory_order_relaxed); }
size_t ac_peak() { return g_peak.load(std::memory_order_relaxed); }
void ac_reset_peak() { g_peak.store(g_live.load(std::memory_order_relaxed), std::memory_order_relaxed); }

void* operator new(size_t n) {
    void* p = counted_alloc(n);
    if (!p) throw std::bad_alloc();
    return p;
}
void* operator new[](size_t n) {
    void* p = counted_alloc(n);
    if (!p) throw std::bad_alloc();
    return p;
}
void* operator new(size_t n, const std::nothrow_t&) noexcept { return counted_alloc(n); }
void* operator new[](size_t n, const std::nothrow_t&) noexcept { return counted_alloc(n); }
void operator delete(void* p) noexcept { counted_free(p); }
void operator delete[](void* p) noexcept { counted_free(p); }
void operator delete(void* p, size_t) noexcept { counted_free(p); }
void operator delete[](void* p, size_t) noexcept { counted_free(p); }
void operator delete(void* p, const std::nothrow_t&) noexcept { counted_free(p); }
void operator delete[](void* p, const std::nothrow_t&) noexcept { counted_free(p); }
