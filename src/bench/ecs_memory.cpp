#include "ecs/ecs.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <new>
#include <print>
#include <random>
#include <string>
#include <string_view>
#include <vector>

/*
 * ECS memory footprint.
 * Replaces the global operator new/delete with a counting version, so every heap
 * allocation the ECS makes (pools, unordered_maps, vectors, name strings) is tracked.
 * Lives in its own executable so the counting doesn't affect ecs_bench timings.
 * Run: ecs_memory [--csv]
 */

namespace
{
    // a 16 byte header in front of every allocation stores its size, which keeps
    // the returned pointer aligned to alignof(std::max_align_t)
    constexpr size_t headersize = 16;
    static_assert(headersize >= alignof(std::max_align_t));

    size_t g_livebytes = 0;
    size_t g_peakbytes = 0;
    size_t g_liveallocs = 0;
    size_t g_totalallocs = 0;

    void* countedAlloc(size_t size)
    {
        auto* raw = static_cast<unsigned char*>(std::malloc(size + headersize));
        if (!raw) {
            return nullptr;
        }
        *reinterpret_cast<size_t*>(raw) = size;
        g_livebytes += size;
        g_peakbytes = std::max(g_peakbytes, g_livebytes);
        ++g_liveallocs;
        ++g_totalallocs;
        return raw + headersize;
    }

    void countedFree(void* ptr)
    {
        if (!ptr) {
            return;
        }
        auto* raw = static_cast<unsigned char*>(ptr) - headersize;
        g_livebytes -= *reinterpret_cast<size_t*>(raw);
        --g_liveallocs;
        std::free(raw);
    }
}

void* operator new(size_t size)
{
    if (void* ptr = countedAlloc(size)) {
        return ptr;
    }
    throw std::bad_alloc{};
}
void* operator new[](size_t size) { return operator new(size); }
void* operator new(size_t size, const std::nothrow_t&) noexcept { return countedAlloc(size); }
void* operator new[](size_t size, const std::nothrow_t&) noexcept { return countedAlloc(size); }
void operator delete(void* ptr) noexcept { countedFree(ptr); }
void operator delete[](void* ptr) noexcept { countedFree(ptr); }
void operator delete(void* ptr, size_t) noexcept { countedFree(ptr); }
void operator delete[](void* ptr, size_t) noexcept { countedFree(ptr); }
void operator delete(void* ptr, const std::nothrow_t&) noexcept { countedFree(ptr); }
void operator delete[](void* ptr, const std::nothrow_t&) noexcept { countedFree(ptr); }

namespace
{
    struct Pos { glm::vec3 value{0.0f}; };
    struct Vel { glm::vec3 value{1.0f}; };
    struct Hp  { float value = 100.0f; };
    struct Tag { float value = 0.5f; };
    struct Fat { glm::vec4 a{1.0f}; glm::vec4 b{0.0f}; glm::vec4 c{0.0f}; glm::vec4 d{0.0f}; };

    constexpr std::array sizes{size_t{1'000}, size_t{10'000}, size_t{100'000}, size_t{1'000'000}};
    bool g_csv = false;

    struct Snapshot
    {
        size_t bytes;
        size_t allocs;
    };

    Snapshot snapshot()
    {
        return {g_livebytes, g_liveallocs};
    }

    void resetPeak()
    {
        g_peakbytes = g_livebytes;
    }

    /*
     * One result row. "count" is what the bytes are divided by: entities, or components added.
     * payload = bytes the component data itself needs (sizeof * count), the rest is overhead.
     */
    void row(std::string_view name, size_t entities, size_t count, Snapshot before, Snapshot after,
             size_t payloadpercount, size_t peakbytes)
    {
        const double bytes = static_cast<double>(after.bytes) - static_cast<double>(before.bytes);
        const double allocs = static_cast<double>(after.allocs) - static_cast<double>(before.allocs);
        const double perunit = bytes / static_cast<double>(count);
        const double overhead = payloadpercount > 0 ? perunit / static_cast<double>(payloadpercount) : 0.0;
        const double peakperunit = (static_cast<double>(peakbytes) - static_cast<double>(before.bytes)) / static_cast<double>(count);
        if (g_csv) {
            std::println("\"{}\",{},{},{:.0f},{:.2f},{:.2f},{},{:.2f}",
                         name, entities, count, bytes, perunit, allocs / static_cast<double>(count),
                         payloadpercount, peakperunit);
            return;
        }
        std::string ratio = payloadpercount > 0 ? std::format("{:.1f}x", overhead) : "-";
        std::println("{:<40} {:>9} {:>12.2f} {:>10.1f} {:>10.2f} {:>8} {:>8} {:>10.1f}",
                     name, entities, bytes / (1024.0 * 1024.0), perunit,
                     allocs / static_cast<double>(count),
                     payloadpercount > 0 ? std::to_string(payloadpercount) : "-", ratio, peakperunit);
    }

    void header()
    {
        if (g_csv) {
            std::println("scenario,entities,count,bytes,bytes_per_unit,allocs_per_unit,payload_bytes_per_unit,peak_bytes_per_unit");
            return;
        }
        std::println("{:<40} {:>9} {:>12} {:>10} {:>10} {:>8} {:>8} {:>10}",
                     "scenario (bytes per unit)", "entities", "live MiB", "B/unit", "allocs/u",
                     "payload", "vs data", "peak B/u");
        std::println("{}", std::string(114, '-'));
    }

    template<typename T>
    void addToAll(Ecs& ecs, const std::vector<Entity>& entities)
    {
        for (Entity ent : entities) {
            ecs.addComponent(ent, T{});
        }
    }

    void measure(size_t n)
    {
        std::vector<Entity> entities;
        entities.reserve(n); // allocated before the snapshots, not counted below
        std::vector<Entity> victims(n);

        {
            // entity creation with the default name (fits in the std::string small buffer)
            Ecs ecs;
            resetPeak();
            const Snapshot empty = snapshot();
            for (size_t i = 0; i < n; ++i) {
                entities.push_back(ecs.createEntity());
            }
            const Snapshot created = snapshot();
            row("createEntity (short name)", n, n, empty, created, 0, g_peakbytes);

            // one component pool each, measured as the change in live bytes
            resetPeak();
            addToAll<Pos>(ecs, entities);
            const Snapshot withpos = snapshot();
            row("+ Pos on all (12 B)", n, n, created, withpos, sizeof(Pos), g_peakbytes);

            resetPeak();
            addToAll<Fat>(ecs, entities);
            const Snapshot withfat = snapshot();
            row("+ Fat on all (64 B)", n, n, withpos, withfat, sizeof(Fat), g_peakbytes);

            resetPeak();
            const size_t tagged = n / 10;
            for (size_t i = 0; i < tagged; ++i) {
                ecs.addComponent(entities[i * 10], Tag{});
            }
            const Snapshot withtag = snapshot();
            row("+ Tag on 10% (4 B)", n, tagged, withfat, withtag, sizeof(Tag), g_peakbytes);

            // destroy half: how much of the memory is given back?
            std::ranges::copy(entities, victims.begin());
            std::mt19937 rng{42};
            std::ranges::shuffle(victims, rng);
            const size_t half = n / 2;
            resetPeak();
            if (n <= 100'000) { // destroyEntity is O(n) per call, 1M would take minutes
                for (size_t i = 0; i < half; ++i) {
                    ecs.destroyEntity(victims[i]);
                }
                const Snapshot afterdestroy = snapshot();
                // both rows per original entity, so they can be compared directly
                row("world total (Id,Pos,Fat,10% Tag)", n, n, empty, withtag, 0, g_peakbytes);
                row("  same world after destroying 50%", n, n, empty, afterdestroy, 0, g_peakbytes);
            }
            entities.clear();
        }
        {
            // names longer than the small string buffer allocate on the heap
            Ecs ecs;
            resetPeak();
            const Snapshot empty = snapshot();
            for (size_t i = 0; i < n; ++i) {
                ecs.createEntity("melee_enemy_long_name");
            }
            row("createEntity (21 char name)", n, n, empty, snapshot(), 0, g_peakbytes);
        }
        {
            // game-like world: Pos, Vel, Hp on everything, Tag on 30%
            Ecs ecs;
            resetPeak();
            const Snapshot empty = snapshot();
            std::mt19937 rng{7};
            std::bernoulli_distribution hastag{0.3};
            for (size_t i = 0; i < n; ++i) {
                const Entity ent = ecs.createEntity();
                ecs.addComponent(ent, Pos{});
                ecs.addComponent(ent, Vel{});
                ecs.addComponent(ent, Hp{});
                if (hastag(rng)) {
                    ecs.addComponent(ent, Tag{});
                }
            }
            // component data: 12 + 12 + 4 + 0.3 * 4 = ~29.2 B per entity
            row("game-like world (Pos,Vel,Hp,30% Tag)", n, n, empty, snapshot(), 29, g_peakbytes);
        }
    }
}

int main(int argc, char** argv)
{
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--csv") {
            g_csv = true;
        } else {
            std::println("usage: {} [--csv]", argv[0]);
            return std::string_view(argv[i]) == "--help" ? 0 : 1;
        }
    }
    if (!g_csv) {
        std::println("sizeof(Ecs) = {} B, sizeof(Lumos::Id) = {} B, sizeof(std::string) = {} B",
                     sizeof(Ecs), sizeof(Lumos::Id), sizeof(std::string));
        std::println("B/unit = live heap bytes per entity (or per component added); "
                     "'vs data' = B/unit divided by the component's own size;\n"
                     "peak = highest live heap during the step (vector growth), per unit\n");
    }
    header();
    for (size_t n : sizes) {
        measure(n);
    }
}
