#pragma once
#include <atomic>
#include "types.h"

namespace Lumos::Allocators
{
    inline std::atomic<u64> g_heapallocs{0};
    inline std::atomic<bool> g_breakonalloc{false};
} // namespace Lumos::Allocators
