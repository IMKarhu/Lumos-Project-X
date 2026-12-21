#pragma once
#include "arena.h"

namespace Lumos::Allocators
{
    class ArenaScope
    {
    public:
        explicit ArenaScope(Arena& arena)
            : m_arena(arena)
            , m_marker(arena.used()) {}

        ~ArenaScope() {
            m_arena.resetTo(m_marker);
        }
        ArenaScope(const ArenaScope& other) = delete;
        ArenaScope& operator=(const ArenaScope& other) = delete;
    private:
        Arena& m_arena;
        size_t m_marker;
    };
} // namespace Lumos::Allocators
