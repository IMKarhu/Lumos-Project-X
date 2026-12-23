#include "ecs/ecs.h"
#include "memory/heapcounter.h"

#include <array>
#include <print>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>

/*
 * ECS memory footprint.
 * The ECS allocates from its own arena, not from the heap, so this measures the memory the
 * process has committed (Windows only). Every array has room for maxentities from the start:
 * memory is taken when the Ecs is created and when a component type is first added, and
 * the number of entities alive doesn't change it.
 * heapcount.cpp (the game's counting operator new) is linked in; "heap allocs" should be 0.
 * Run: ecs_memory [--csv]
 */

namespace
{
    using Lumos::u64;
    using Lumos::World::Ecs;

    struct Pos { glm::vec3 value{0.0f}; };
    struct Vel { glm::vec3 value{1.0f}; };
    struct Hp  { float value = 100.0f; };
    struct Tag { float value = 0.5f; };
    struct Fat { glm::vec4 a{1.0f}; glm::vec4 b{0.0f}; glm::vec4 c{0.0f}; glm::vec4 d{0.0f}; };

    constexpr std::array sizes{size_t{1'000}, size_t{10'000}, size_t{65'536}, size_t{1'000'000}};
    bool g_csv = false;

    struct Snapshot
    {
        size_t bytes;    // committed by the process
        u64 heapallocs;  // made so far through operator new
    };

    Snapshot snapshot()
    {
        PROCESS_MEMORY_COUNTERS_EX counters{};
        counters.cb = sizeof(counters);
        if (!GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof(counters))) {
            std::println(stderr, "GetProcessMemoryInfo failed");
            std::exit(1);
        }
        return {counters.PrivateUsage, Lumos::Allocators::g_heapallocs.load()};
    }

    // payload = bytes the data itself needs per entity, the rest is the sparse set's arrays
    void row(std::string_view name, size_t maxentities, Snapshot before, Snapshot after, size_t payload)
    {
        const double bytes = static_cast<double>(after.bytes) - static_cast<double>(before.bytes);
        const double perentity = bytes / static_cast<double>(maxentities);
        const u64 heapallocs = after.heapallocs - before.heapallocs;
        if (g_csv) {
            std::println("\"{}\",{},{:.0f},{:.2f},{},{}", name, maxentities, bytes, perentity, payload, heapallocs);
            return;
        }
        std::println("{:<40} {:>12} {:>14.2f} {:>10.1f} {:>8} {:>12}",
                     name, maxentities, bytes / (1024.0 * 1024.0), perentity, payload, heapallocs);
    }

    void header()
    {
        if (g_csv) {
            std::println("scenario,maxentities,bytes,bytes_per_entity,payload_bytes_per_entity,heap_allocs");
            return;
        }
        std::println("{:<40} {:>12} {:>14} {:>10} {:>8} {:>12}",
                     "scenario", "maxentities", "committed MiB", "B/entity", "payload", "heap allocs");
        std::println("{}", std::string(101, '-'));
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
        std::vector<Entity> entities(n); // allocated before the snapshots, not counted below
        {
            const Snapshot start = snapshot();
            Ecs ecs{static_cast<Lumos::u32>(n)};
            const Snapshot constructed = snapshot();
            row("empty Ecs", n, start, constructed, 0);

            for (Entity& ent : entities) {
                ent = ecs.createEntity("a name longer than the small string buffer");
            }
            const Snapshot created = snapshot();
            row("+ createEntity (Id pool)", n, constructed, created, sizeof(Lumos::Id));

            addToAll<Pos>(ecs, entities);
            const Snapshot withpos = snapshot();
            row("+ Pos on all", n, created, withpos, sizeof(Pos));

            addToAll<Fat>(ecs, entities);
            const Snapshot withfat = snapshot();
            row("+ Fat on all", n, withpos, withfat, sizeof(Fat));

            for (size_t i = 0; i < n; i += 10) {
                ecs.addComponent(entities[i], Tag{});
            }
            const Snapshot withtag = snapshot();
            row("+ Tag on 10% (costs the same as on all)", n, withfat, withtag, sizeof(Tag));
            row("world total (Id,Pos,Fat,Tag)", n, start, withtag,
                sizeof(Lumos::Id) + sizeof(Pos) + sizeof(Fat) + sizeof(Tag));

            for (size_t i = 0; i < n; i += 2) {
                ecs.destroyEntity(entities[i]);
            }
            for (size_t i = 0; i < n; i += 2) {
                const Entity ent = ecs.createEntity();
                ecs.addComponent(ent, Pos{});
                ecs.addComponent(ent, Fat{});
            }
            row("  change after replacing 50%", n, withtag, snapshot(), 0);
        }
        {
            // game-like world: Pos, Vel, Hp on everything, Tag on 30%
            const Snapshot start = snapshot();
            Ecs ecs{static_cast<Lumos::u32>(n)};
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
            row("game-like world (Id,Pos,Vel,Hp,30% Tag)", n, start, snapshot(),
                sizeof(Lumos::Id) + sizeof(Pos) + sizeof(Vel) + sizeof(Hp) + sizeof(Tag));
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
        std::println("sizeof(Ecs) = {} B, sizeof(Lumos::Id) = {} B", sizeof(Ecs), sizeof(Lumos::Id));
        std::println("B/entity = committed bytes divided by maxentities, payload = sizeof the components\n");
    }
    header();
    for (size_t n : sizes) {
        measure(n);
    }
}
