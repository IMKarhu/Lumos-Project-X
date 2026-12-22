#include "types.h"
#include <cstdlib>
#include <new>
#include <malloc.h>
#include "memory/heapcounter.h"

namespace
{
    void track(Lumos::i64 count, size_t bytes)
    {
        Lumos::Allocators::g_heapalive.fetch_add(count, std::memory_order_relaxed);
        Lumos::Allocators::g_heapbytes.fetch_add(count * static_cast<Lumos::i64>(bytes),
                                                 std::memory_order_relaxed);
    }

    void count()
    {
        Lumos::Allocators::g_heapallocs.fetch_add(1, std::memory_order_relaxed);
#ifndef NDEBUG
        if (Lumos::Allocators::g_breakonalloc.exchange(false)) {
            __debugbreak();
        }
#endif
    }

    void release(void* p)
    {
        if (!p) {
            return;
        }
        track(-1, _msize(p));
        std::free(p);
    }

    void releaseAligned(void* p, std::align_val_t align)
    {
        if (!p) {
            return;
        }
        track(-1, _aligned_msize(p, static_cast<size_t>(align), 0));
        _aligned_free(p);
    }
}

void* operator new(std::size_t size)
{
    count();
    if (void* p = std::malloc(size ? size : 1)) {
        track(1, _msize(p));
        return p;
    }
    throw std::bad_alloc();
}

void* operator new(std::size_t size, std::align_val_t align)
{
    count();
    if (void* p = _aligned_malloc(size ? size : 1, static_cast<std::size_t>(align))) {
        track(1, _aligned_msize(p, static_cast<size_t>(align), 0));
        return p;
    }
    throw std::bad_alloc();
}

void operator delete(void* p) noexcept
{
    release(p);
}

void operator delete(void* p, std::size_t) noexcept
{
    release(p);
}

void operator delete(void* p, std::align_val_t align) noexcept
{
    releaseAligned(p, align);
}

void operator delete(void* p, std::size_t, std::align_val_t align) noexcept
{
    releaseAligned(p, align);
}
