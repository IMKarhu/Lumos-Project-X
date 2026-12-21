#include <cstdlib>
#include <new>
#include "memory/heapcounter.h"

namespace
{
    void count()
    {
        Lumos::Allocators::g_heapallocs.fetch_add(1, std::memory_order_relaxed);
#ifndef NDEBUG
        if (Lumos::Allocators::g_breakonalloc.exchange(false)) {
            __debugbreak();
        }
#endif
    }
}

void* operator new(std::size_t size)
{
    count();
    if (void* p = std::malloc(size ? size : 1)) {
        return p;
    }
    throw std::bad_alloc();
}

void* operator new(std::size_t size, std::align_val_t align)
{
    count();
    if (void* p = _aligned_malloc(size ? size : 1, static_cast<std::size_t>(align))) {
        return p;
    }
    throw std::bad_alloc();
}

void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete(void* p, std::align_val_t) noexcept { _aligned_free(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { _aligned_free(p); }
