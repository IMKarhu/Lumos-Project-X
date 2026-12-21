#pragma once
#include <cstdint>
#include <memory_resource>
#include <string>
#include <unordered_map>
#include <vector>

namespace Lumos
{
    using u8 = std::uint8_t;
    using u16 = std::uint16_t;
    using u32 = std::uint32_t;
    using u64 = std::uint64_t;
    using i32 = std::int32_t;
    using i64 = std::int64_t;
    using f32 = float;
    using f64 = double;

    namespace pmr
    {
        template<typename T>
        using vector = std::pmr::vector<T>;

        template<typename K, typename V>
        using unordered_map = std::pmr::unordered_map<K, V>;

        using string = std::pmr::string;
    }
} // namespace Lumos
