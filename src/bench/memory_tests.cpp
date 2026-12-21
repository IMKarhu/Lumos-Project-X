#include "memory/arena.h"
#include "memory/arenaresource.h"
#include "memory/arenascope.h"
#include "memory/virtual.h"

#include <cstdint>
#include <cstring>
#include <limits>
#include <memory_resource>
#include <new>
#include <stdexcept>
#include <print>
#include <utility>
#include <vector>

/*
 * Correctness tests for the CPU allocators in src/core/memory.
 * Run: memory_tests (exit code 0 = all passed), or ctest in the build directory.
 *
 * The static_assert in make<T>() / array<T>() (trivially destructible types only) is a compile-time check
 * and cannot be tested here: make<std::string>() simply must not compile.
 */
namespace
{
    using namespace Lumos::Allocators;

    int g_failures = 0;
    int g_checks = 0;

#define CHECK(expr)                                                                      \
    do {                                                                                 \
        ++g_checks;                                                                      \
        if (!(expr)) {                                                                   \
            ++g_failures;                                                                \
            std::println(stderr, "  FAILED {}:{}: {}", __FILE__, __LINE__, #expr);       \
        }                                                                                \
    } while (0)

    constexpr size_t COMMITCHUNK = Arena::COMMITCHUNK;

    bool isAligned(const void* p, size_t align)
    {
        return reinterpret_cast<std::uintptr_t>(p) % align == 0;
    }

    // [p, p + size) lies inside [base, base + range)
    bool isInside(const void* p, size_t size, const void* base, size_t range)
    {
        const auto addr = reinterpret_cast<std::uintptr_t>(p);
        const auto lo = reinterpret_cast<std::uintptr_t>(base);
        return addr >= lo && addr + size <= lo + range;
    }

    // first byte of the reservation: on a fresh arena, the first 1-byte allocation is at offset 0
    char* baseOf(Arena& arena)
    {
        auto* base = static_cast<char*>(arena.allocate(1, 1));
        arena.reset();
        return base;
    }

    void testConstruction()
    {
        const VM_Info info = vminfo();

        Arena small{1};
        CHECK(small.reserved() == info.granularity); // rounded up to the allocation granularity
        CHECK(small.committed() == 0);               // reserving commits nothing
        CHECK(small.used() == 0);

        Arena exact{info.granularity * 3};
        CHECK(exact.reserved() == info.granularity * 3); // already a multiple: unchanged

        Arena large{GiB(1)};
        CHECK(large.reserved() == GiB(1));
        CHECK(large.committed() == 0); // a whole GiB of address space, no memory yet
    }

    void testAlignment()
    {
        Arena arena{MiB(1)};
        for (const size_t align : {1u, 2u, 4u, 8u, 16u, 64u, 256u, 4096u}) {
            arena.allocate(1, 1); // leave the offset odd before each aligned allocation
            void* p = arena.allocate(8, align);
            CHECK(p != nullptr);
            CHECK(isAligned(p, align));
        }
    }

    void testNoOverlapAndWritable()
    {
        Arena arena{MiB(1)};
        struct Block { unsigned char* p; size_t size; unsigned char pattern; };
        std::vector<Block> blocks;
        const size_t sizes[] = {1, 3, 16, 100, 4096, 7, 70000, 33};
        unsigned char pattern = 1;
        for (const size_t size : sizes) {
            auto* p = static_cast<unsigned char*>(arena.allocate(size, 8));
            CHECK(p != nullptr);
            if (!p) {
                return;
            }
            std::memset(p, pattern, size); // would crash if the memory were not committed
            blocks.push_back({p, size, pattern});
            ++pattern;
        }
        // each block still holds only its own pattern: nothing overlapped
        for (const auto& block : blocks) {
            bool intact = true;
            for (size_t i = 0; i < block.size; ++i) {
                intact = intact && block.p[i] == block.pattern;
            }
            CHECK(intact);
        }
        for (size_t i = 1; i < blocks.size(); ++i) {
            CHECK(blocks[i].p >= blocks[i - 1].p + blocks[i - 1].size); // handed out in increasing order
        }
    }

    void testZeroSize()
    {
        Arena arena{MiB(1)};
        arena.allocate(5, 1);
        const size_t before = arena.used();
        CHECK(arena.allocate(0, 16) == nullptr);
        CHECK(arena.used() == before); // a zero-size request does not move the offset (no alignment padding)
    }

    void testCommitGrowth()
    {
        Arena arena{MiB(1)};
        auto* first = static_cast<char*>(arena.allocate(1, 1));
        CHECK(arena.committed() == COMMITCHUNK); // one chunk, not one page

        // fill the first chunk exactly: no new commit
        auto* rest = static_cast<char*>(arena.allocate(COMMITCHUNK - 1, 1));
        CHECK(rest == first + 1);
        CHECK(arena.committed() == COMMITCHUNK);
        rest[COMMITCHUNK - 2] = 42; // last byte of the first chunk

        // one byte past the chunk: commits the next one
        auto* next = static_cast<char*>(arena.allocate(1, 1));
        CHECK(next == first + COMMITCHUNK);
        CHECK(arena.committed() == 2 * COMMITCHUNK);
        *next = 7;

        // one allocation spanning several chunks
        auto* big = static_cast<char*>(arena.allocate(3 * COMMITCHUNK, 1));
        CHECK(big != nullptr);
        CHECK(arena.committed() == 5 * COMMITCHUNK);
        if (big) {
            big[3 * COMMITCHUNK - 1] = 1; // last byte is writable
        }
        CHECK(rest[COMMITCHUNK - 2] == 42); // committing more does not disturb what is there
        CHECK(*next == 7);
    }

    void testReset()
    {
        Arena arena{MiB(1)};
        void* first = arena.allocate(100, 16);
        arena.allocate(3 * COMMITCHUNK, 16);
        const size_t committed = arena.committed();

        arena.reset();
        CHECK(arena.used() == 0);
        CHECK(arena.committed() == committed); // keeps its pages for the next frame
        CHECK(arena.allocate(100, 16) == first); // starts over at the same address
    }

    void testMarkers()
    {
        Arena arena{MiB(1)};
        arena.allocate(40, 8);
        const size_t marker = arena.used();

        void* scratch = arena.allocate(1000, 8);
        arena.allocate(5000, 8);
        CHECK(arena.used() > marker);

        arena.resetTo(marker);
        CHECK(arena.used() == marker);
        CHECK(arena.allocate(1000, 8) == scratch); // reuses exactly what was handed back

        arena.resetTo(arena.used()); // resetting to the current offset changes nothing
        CHECK(arena.allocate(1, 1) != nullptr);
    }

    void testExhaustion()
    {
        const VM_Info info = vminfo();
        Arena arena{info.granularity};
        const size_t reserved = arena.reserved();

        void* all = arena.allocate(reserved, 1); // exactly the whole reservation
        CHECK(all != nullptr);
        CHECK(arena.used() == reserved);
        CHECK(arena.committed() == reserved); // committing stops at the end of the reservation

        CHECK(arena.allocate(1, 1) == nullptr); // full
        CHECK(arena.used() == reserved);        // a failed allocation changes nothing

        arena.reset();
        CHECK(arena.allocate(reserved + 1, 1) == nullptr); // too big even when empty
        CHECK(arena.used() == 0);

        // sizes that would overflow start + size
        CHECK(arena.allocate(std::numeric_limits<size_t>::max(), 1) == nullptr);
        arena.allocate(16, 1);
        CHECK(arena.allocate(std::numeric_limits<size_t>::max() - 8, 1) == nullptr);
        CHECK(arena.used() == 16);

        // alignment padding pushes an allocation that would otherwise fit past the end
        arena.reset();
        arena.allocate(1, 1);
        CHECK(arena.allocate(reserved - 1, 16) == nullptr);
        CHECK(arena.allocate(reserved - 16, 16) != nullptr); // padded to offset 16, ends exactly at the end
    }

    void testMoveConstruct()
    {
        Arena a{MiB(1)};
        auto* value = static_cast<int*>(a.allocate(sizeof(int), alignof(int)));
        *value = 1234;
        const size_t used = a.used();
        const size_t committed = a.committed();

        Arena b{std::move(a)};
        CHECK(b.reserved() == MiB(1));
        CHECK(b.used() == used);
        CHECK(b.committed() == committed);
        CHECK(*value == 1234); // same memory, now owned by b

        // moved-from: empty, and its destructor must not release b's memory
        CHECK(a.reserved() == 0);
        CHECK(a.used() == 0);
        CHECK(a.committed() == 0);
        CHECK(a.allocate(1, 1) == nullptr); // nothing reserved, so nothing to hand out

        // b keeps allocating right after the moved data
        auto* next = static_cast<int*>(b.allocate(sizeof(int), alignof(int)));
        CHECK(next == value + 1);
    }

    void testMoveAssign()
    {
        Arena a{MiB(1)};
        auto* value = static_cast<int*>(a.allocate(sizeof(int), alignof(int)));
        *value = 99;

        Arena b{MiB(2)};
        b.allocate(4096, 16);

        b = std::move(a); // b releases its own 2 MiB reservation and takes a's
        CHECK(b.reserved() == MiB(1));
        CHECK(b.used() == sizeof(int));
        CHECK(*value == 99);
        CHECK(a.reserved() == 0);

        // self move-assignment leaves the arena as it was (through a reference, so the compiler does not warn)
        Arena& self = b;
        b = std::move(self);
        CHECK(b.reserved() == MiB(1));
        CHECK(*value == 99);

        // assigning into a moved-from arena works too
        a = Arena{MiB(1)};
        CHECK(a.reserved() == MiB(1));
        CHECK(a.allocate(16, 16) != nullptr);
    }

    void testManyArenas()
    {
        // create and destroy many reservations: if the destructor leaked them, address space would run out
        // (64 x 64 GiB at a time, 64 rounds = 256 TiB in total, more than the 128 TiB a 64-bit process has)
        for (int round = 0; round < 64; ++round) {
            std::vector<Arena> arenas;
            arenas.reserve(64);
            for (int i = 0; i < 64; ++i) {
                arenas.emplace_back(GiB(64));
                arenas.back().allocate(64, 8);
            }
        }
        CHECK(true); // reaching this line without std::runtime_error from the constructor is the test
    }

    void testScopeRewinds()
    {
        Arena arena{MiB(1)};
        auto* before = static_cast<int*>(arena.allocate(sizeof(int), alignof(int)));
        *before = 5;
        const size_t start = arena.used();

        void* inside = nullptr;
        {
            ArenaScope scope{arena};
            CHECK(arena.used() == start); // creating a scope allocates nothing
            inside = arena.allocate(3 * COMMITCHUNK, 16);
            CHECK(inside != nullptr);
            CHECK(arena.used() > start);
        }
        CHECK(arena.used() == start);                     // rewound to where the scope began
        CHECK(arena.committed() >= 3 * COMMITCHUNK);      // pages stay committed for the next user
        CHECK(*before == 5);                              // memory from before the scope is untouched
        CHECK(arena.allocate(3 * COMMITCHUNK, 16) == inside); // the same memory is handed out again
    }

    void testScopeEmpty()
    {
        Arena arena{MiB(1)};
        arena.allocate(100, 8);
        const size_t start = arena.used();
        {
            ArenaScope scope{arena};
        }
        CHECK(arena.used() == start);

        // a scope on a fresh arena
        Arena fresh{MiB(1)};
        {
            ArenaScope scope{fresh};
            fresh.allocate(64, 8);
        }
        CHECK(fresh.used() == 0);
    }

    void testScopeNested()
    {
        Arena arena{MiB(1)};
        const size_t start = arena.used();

        void* outerfirst = nullptr;
        void* innerfirst = nullptr;
        {
            ArenaScope outer{arena};
            outerfirst = arena.allocate(256, 16);
            const size_t afterouter = arena.used();
            {
                ArenaScope inner{arena};
                innerfirst = arena.allocate(1024, 16);
                arena.allocate(4096, 16);
            }
            CHECK(arena.used() == afterouter);             // inner rewinds only to its own start
            CHECK(arena.allocate(1024, 16) == innerfirst); // the inner memory is reused inside the outer scope
            {
                ArenaScope second{arena};                  // a second inner scope after the first one closed
                arena.allocate(8192, 16);
            }
            CHECK(arena.used() == afterouter + 1024);
        }
        CHECK(arena.used() == start);                      // outer rewinds everything, the inner reuse included
        CHECK(arena.allocate(256, 16) == outerfirst);
    }

    // returns early from inside the scope when `early` is set
    size_t useScratch(Arena& arena, bool early)
    {
        ArenaScope scope{arena};
        arena.allocate(500, 8);
        if (early) {
            return arena.used();
        }
        arena.allocate(500, 8);
        return arena.used();
    }

    void testScopeEarlyReturn()
    {
        Arena arena{MiB(1)};
        arena.allocate(32, 8);
        const size_t start = arena.used();

        CHECK(useScratch(arena, true) > start); // the function did use the arena
        CHECK(arena.used() == start);           // and gave it back on the early return
        CHECK(useScratch(arena, false) > start);
        CHECK(arena.used() == start);
    }

    void testScopeException()
    {
        Arena arena{MiB(1)};
        const size_t start = arena.used();
        bool caught = false;
        try {
            ArenaScope scope{arena};
            arena.allocate(1000, 8);
            throw std::runtime_error("boom");
        } catch (const std::runtime_error&) {
            caught = true;
        }
        CHECK(caught);
        CHECK(arena.used() == start); // stack unwinding ran the scope's destructor
    }

    struct Defaults
    {
        float x = 1.0f;
        float y = 2.0f;
        int tag = 7;
    };

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4324) // "structure was padded due to alignment specifier": the padding is the point
#endif
    struct alignas(64) Wide
    {
        int value = 3;
    };
#ifdef _MSC_VER
#pragma warning(pop)
#endif

    struct Pair
    {
        Pair(int a, float b) : first(a), second(b) {}
        int first;
        float second;
    };

    // leaves the arena's first `bytes` filled with 0xAB, then rewinds, so later allocations start on garbage
    void dirty(Arena& arena, size_t bytes)
    {
        std::memset(arena.allocate(bytes, 1), 0xAB, bytes);
        arena.reset();
    }

    void testMake()
    {
        Arena arena{MiB(1)};
        dirty(arena, 4096);

        int* zero = arena.make<int>();
        CHECK(zero != nullptr && *zero == 0); // value-initialized, not left as garbage

        int* fortytwo = arena.make<int>(42);
        CHECK(fortytwo != nullptr && *fortytwo == 42);

        Defaults* d = arena.make<Defaults>();
        CHECK(d != nullptr);
        CHECK(d && d->x == 1.0f && d->y == 2.0f && d->tag == 7); // default member initializers ran
        CHECK(isAligned(d, alignof(Defaults)));

        Pair* pair = arena.make<Pair>(5, 0.5f); // arguments forwarded to the constructor
        CHECK(pair && pair->first == 5 && pair->second == 0.5f);

        arena.allocate(1, 1); // odd offset before an over-aligned type
        Wide* wide = arena.make<Wide>();
        CHECK(wide != nullptr);
        CHECK(isAligned(wide, 64));
        CHECK(wide && wide->value == 3);

        // objects do not overlap: writing one leaves the others alone
        *fortytwo = 1;
        CHECK(*zero == 0 && d->tag == 7 && pair->first == 5);
    }

    void testMakeExhausted()
    {
        const VM_Info info = vminfo();
        Arena arena{info.granularity};
        arena.allocate(arena.reserved() - 2, 1); // leave 2 bytes
        const size_t used = arena.used();
        CHECK(arena.make<double>() == nullptr); // does not fit (8 bytes, aligned to 8)
        CHECK(arena.used() == used);            // a failed make changes nothing
    }

    void testArray()
    {
        Arena arena{MiB(1)};
        dirty(arena, 64 * 1024);

        std::span<int> ints = arena.array<int>(1000);
        CHECK(ints.size() == 1000);
        CHECK(isAligned(ints.data(), alignof(int)));
        bool allzero = true;
        for (int v : ints) {
            allzero = allzero && v == 0;
        }
        CHECK(allzero); // value-initialized over the 0xAB garbage

        std::span<Defaults> defaults = arena.array<Defaults>(50);
        CHECK(defaults.size() == 50);
        bool alldefault = true;
        for (const auto& d : defaults) {
            alldefault = alldefault && d.x == 1.0f && d.y == 2.0f && d.tag == 7;
        }
        CHECK(alldefault); // every element got its default member initializers

        arena.allocate(1, 1);
        std::span<Wide> wides = arena.array<Wide>(4);
        CHECK(wides.size() == 4);
        CHECK(isAligned(wides.data(), 64));
        CHECK(isAligned(&wides[3], 64)); // every element, since sizeof(Wide) is a multiple of 64

        // arrays do not overlap
        CHECK(reinterpret_cast<char*>(defaults.data()) >= reinterpret_cast<char*>(ints.data() + ints.size()));
        CHECK(reinterpret_cast<char*>(wides.data()) >= reinterpret_cast<char*>(defaults.data() + defaults.size()));

        std::span<float> one = arena.array<float>(); // count defaults to 1
        CHECK(one.size() == 1 && one[0] == 0.0f);
    }

    void testArrayEdgeCases()
    {
        Arena arena{MiB(1)};
        arena.allocate(10, 1);
        const size_t used = arena.used();

        CHECK(arena.array<int>(0).empty()); // zero elements: empty span
        CHECK(arena.used() == used);

        // sizeof(T) * count would overflow: must not wrap around to a small allocation
        const size_t huge = std::numeric_limits<size_t>::max() / sizeof(Defaults) + 1;
        CHECK(arena.array<Defaults>(huge).empty());
        CHECK(arena.array<int>(std::numeric_limits<size_t>::max()).empty());
        CHECK(arena.used() == used);

        // larger than the reservation: empty, nothing changed
        CHECK(arena.array<int>(MiB(1)).empty()); // 4 MiB of ints
        CHECK(arena.used() == used);

        // an exact fit still works
        const VM_Info info = vminfo();
        Arena small{info.granularity};
        std::span<std::uint32_t> all = small.array<std::uint32_t>(small.reserved() / sizeof(std::uint32_t));
        CHECK(all.size() == small.reserved() / sizeof(std::uint32_t));
        CHECK(small.used() == small.reserved());
    }

    void testTypedInScope()
    {
        // the intended pattern: typed scratch arrays that disappear with the scope
        Arena arena{MiB(1)};
        const size_t start = arena.used();
        {
            ArenaScope scope{arena};
            std::span<int> temp = arena.array<int>(256);
            for (size_t i = 0; i < temp.size(); ++i) {
                temp[i] = static_cast<int>(i);
            }
            CHECK(temp[255] == 255);
        }
        CHECK(arena.used() == start);
        std::span<int> again = arena.array<int>(256);
        CHECK(again[255] == 0); // reused memory is zeroed again by array<T>, not left with old values
    }

    void testPmrVector()
    {
        Arena arena{MiB(4)};
        char* base = baseOf(arena);
        ArenaResource resource{arena};

        std::pmr::vector<int> values{&resource};
        values.reserve(1000);
        CHECK(arena.used() >= 1000 * sizeof(int)); // the buffer came from the arena
        for (int i = 0; i < 1000; ++i) {
            values.push_back(i);
        }
        CHECK(isInside(values.data(), values.size() * sizeof(int), base, arena.reserved()));
        CHECK(values[999] == 999);

        // growing past the reserve allocates a new buffer from the arena; the old one stays as dead space
        const size_t before = arena.used();
        values.push_back(1000);
        CHECK(arena.used() > before);
        CHECK(isInside(values.data(), values.size() * sizeof(int), base, arena.reserved()));
        CHECK(values[1000] == 1000 && values[0] == 0);

        // nested pmr containers pick up the same resource
        std::pmr::vector<std::pmr::vector<int>> nested{&resource};
        nested.emplace_back(3, 5);
        CHECK(nested[0].get_allocator().resource() == &resource);
        CHECK(isInside(nested[0].data(), 3 * sizeof(int), base, arena.reserved()));
    }

    void testPmrContract()
    {
        Arena arena{KiB(64)};
        ArenaResource resource{arena};
        std::pmr::memory_resource& mr = resource;

        // size 0 must still give a valid pointer
        void* zero = mr.allocate(0, 1);
        CHECK(zero != nullptr);

        void* aligned = mr.allocate(24, 64);
        CHECK(isAligned(aligned, 64));
        mr.deallocate(aligned, 24, 64); // does nothing, must not crash

        CHECK(mr.is_equal(resource));
        ArenaResource other{arena};
        CHECK(!mr.is_equal(other)); // equal only to itself, even with the same arena behind it

        // exhaustion throws instead of returning nullptr
        bool threw = false;
        try {
            void* toobig = mr.allocate(arena.reserved() * 2, 8);
            CHECK(toobig == nullptr); // not reached: allocate must throw
        } catch (const std::bad_alloc&) {
            threw = true;
        }
        CHECK(threw);
    }
}

int main()
{
    struct Test { const char* name; void (*fn)(); };
    const Test tests[] = {
        {"construction", testConstruction},
        {"alignment", testAlignment},
        {"no overlap, writable", testNoOverlapAndWritable},
        {"zero size", testZeroSize},
        {"commit growth", testCommitGrowth},
        {"reset", testReset},
        {"markers", testMarkers},
        {"scope rewinds", testScopeRewinds},
        {"scope empty", testScopeEmpty},
        {"scope nested", testScopeNested},
        {"scope early return", testScopeEarlyReturn},
        {"scope exception", testScopeException},
        {"make", testMake},
        {"make exhausted", testMakeExhausted},
        {"array", testArray},
        {"array edge cases", testArrayEdgeCases},
        {"typed in scope", testTypedInScope},
        {"exhaustion", testExhaustion},
        {"move construct", testMoveConstruct},
        {"move assign", testMoveAssign},
        {"many arenas", testManyArenas},
        {"pmr vector", testPmrVector},
        {"pmr contract", testPmrContract},
    };
    for (const auto& test : tests) {
        const int before = g_failures;
        test.fn();
        std::println("[{}] {}", g_failures == before ? "PASS" : "FAIL", test.name);
    }
    std::println("{} checks, {} failed", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
