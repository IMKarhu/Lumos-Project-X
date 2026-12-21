#pragma once
#include <cstddef>
#include <cassert>

namespace Lumos::Allocators
{
    constexpr bool ispow2(size_t x) {
        return x != 0 && (x & (x - 1)) == 0;
    }

    constexpr size_t alignup(size_t size, size_t align) {
        assert(ispow2(align));
        return (size + align - 1) & ~(align - 1);
    }
} // namespace Lumos::Allocators
