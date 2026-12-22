#pragma once
#include <atomic>
#include "types.h"

namespace Lumos::Allocators
{
    inline std::atomic<u64> g_heapallocs{0};
    inline std::atomic<bool> g_breakonalloc{false};
    inline std::atomic<i64> g_heapalive{0};
    inline std::atomic<i64> g_heapbytes{0};
} // namespace Lumos::Allocators
