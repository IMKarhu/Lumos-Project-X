#pragma once
#include <cstddef>
#include <memory>
#include <span>
#include <limits>
#include <type_traits>

namespace Lumos::Allocators
{
    constexpr size_t KiB(size_t n) { return n << 10; }
    constexpr size_t MiB(size_t n) { return n << 20; }
    constexpr size_t GiB(size_t n) { return n << 30; }

    class Arena
    {
    public:
        static constexpr size_t COMMITCHUNK = 64 * 1024;

        Arena() = default;
        explicit Arena(size_t reservesize);
        Arena(const Arena& other) = delete;
        Arena& operator=(const Arena& other) = delete;
        Arena(Arena&& other) noexcept;
        Arena& operator=(Arena&& other) noexcept;

        void* allocate(size_t size, size_t align);
        void destroy();
        void reset();
        void resetTo(size_t m);

        size_t reserved() const;
        size_t committed() const;
        size_t used() const;

        template<typename T, typename... Args>
        T* make(Args&&... args) {
            static_assert(std::is_trivially_destructible_v<T>, "Arena never runs destructors");
            void* p = allocate(sizeof(T), alignof(T));
            if (!p) {
                return nullptr;
            }
            return std::construct_at(static_cast<T*>(p), std::forward<Args>(args)...);
        }

        template<typename T>
        std::span<T> array(size_t count = 1) {
            static_assert(std::is_trivially_destructible_v<T>, "Arena never runs destructors");
            if (count == 0 || count > std::numeric_limits<size_t>::max() / sizeof(T)) {
                return {};
            }
            void* p = allocate(sizeof(T) * count, alignof(T));
            if (!p) {
                return {};
            }
            T* first = static_cast<T*>(p);
            std::uninitialized_value_construct_n(first, count);
            return {first, count};
        }
    private:
        char* m_ptr = nullptr;
        size_t m_reserved = 0;
        size_t m_committed = 0;
        size_t m_offset = 0;
    };
} // namespace Lumos::Allocators
