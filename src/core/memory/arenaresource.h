#pragma once
#include <memory_resource>
#include <new>
#include "arena.h"

namespace Lumos::Allocators
{
    class ArenaResource final : public std::pmr::memory_resource
    {
    public:
        explicit ArenaResource(Arena& arena)
            : m_arena(&arena) {}

        ArenaResource(const ArenaResource& other) = delete;
        ArenaResource& operator=(const ArenaResource& other) = delete;
    private:
        void* do_allocate(size_t bytes, size_t align) override {
            void* p = m_arena->allocate(bytes == 0 ? 1 : bytes, align);
            if (!p) {
                throw std::bad_alloc();
            }
            return p;
        }
        
        void do_deallocate(void*, size_t, size_t) override {}

        bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
            return this == &other;
        }
        Arena* m_arena;
    };
} // namespace Lumos Allocators
