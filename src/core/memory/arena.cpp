#include "arena.h"
#include <stdlib.h>
#include <cassert>
#include <utility>
#include <algorithm>
#include <stdexcept>

#include "virtual.h"
#include "memhelpers.h"

namespace Lumos::Allocators
{
    const VM_Info& sysinfo() {
        static const VM_Info info = vminfo();
        return info;
    }

    Arena::Arena(size_t reservesize)
    {
        const VM_Info& info = sysinfo();
        m_reserved = alignup(reservesize, info.granularity);
        m_ptr = static_cast<char*>(vmreserve(m_reserved));
        if (!m_ptr) {
            throw std::runtime_error("Arena failed to reserve address space");
        }

        m_committed = 0;
        m_offset = 0;
    }

    Arena::Arena(Arena&& other) noexcept
        : m_ptr(std::exchange(other.m_ptr, nullptr))
        , m_reserved(std::exchange(other.m_reserved, 0))
        , m_committed(std::exchange(other.m_committed, 0))
        , m_offset(std::exchange(other.m_offset, 0)) {}

    Arena& Arena::operator=(Arena&& other) noexcept
    {
        if (this != &other) {
            if (m_ptr) {
                vmrelease(m_ptr, m_reserved);
            }
            m_ptr = std::exchange(other.m_ptr, nullptr);
            m_reserved = std::exchange(other.m_reserved, 0);
            m_committed = std::exchange(other.m_committed, 0);
            m_offset = std::exchange(other.m_offset, 0);
        }
        return *this;
    }
    
    void* Arena::allocate(size_t size, size_t align)
    {
        assert(ispow2(align) && "Alignment must be power of two");
        if (size == 0) {
            return nullptr;
        }

        const size_t start = alignup(m_offset, align);

        /*
         * prevents overflow. Should this be asserted instead? maybe.
         * this would probably be THE place to edit if Arena
         * supported growing instead of being fixed size
        */
        if (start > m_reserved || size > m_reserved - start) {
            return nullptr;
        }
        const size_t end = start + size;

        if (end > m_committed) {
            const size_t target = std::min(alignup(end, COMMITCHUNK), m_reserved);
            if (!vmcommit(m_ptr + m_committed, target - m_committed)) {
                return nullptr;
            }
            m_committed = target;
        }

        m_offset = end;
        return m_ptr + start;
    }

    void Arena::destroy()
    {
        if (m_ptr) {
            vmrelease(m_ptr, m_reserved);
        }
        m_ptr = nullptr;
        m_reserved = 0;
        m_committed = 0;
        m_offset = 0;

    }

    void Arena::reset()
    {
        m_offset = 0;
    }

    void Arena::resetTo(size_t m)
    {
        assert(m <= m_offset);
        m_offset = m;
    }

    size_t Arena::reserved() const
    {
        return m_reserved;
    }

    size_t Arena::committed() const
    {
        return m_committed;
    }

    size_t Arena::used() const
    {
        return m_offset;
    }

} // namespace Lumos::Allocators
