#include "ecs/ecs.h"
#include "memory/heapcounter.h"

#include <algorithm>
#include <print>
#include <set>
#include <string>
#include <utility>
#include <vector>

/*
 * Correctness tests for the ECS, meant as a safety net while optimizing it.
 * They only use the public Ecs API, so they should keep passing after internal rewrites.
 * heapcount.cpp (the game's counting operator new) is linked in, to check that the ECS never uses the heap.
 * Run: ecs_tests (exit code 0 = all passed), or ctest in the build directory.
 */
namespace
{
    using Lumos::u32;
    using Lumos::u64;
    using namespace Lumos::World;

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

    struct Pos { float x = 0.0f; };
    struct Vel { float x = 0.0f; };
    struct Hp  { float value = 0.0f; };
    struct Unused { int value = 0; };

    template<typename... Components>
    std::set<Entity> eachSet(const Ecs& ecs)
    {
        std::set<Entity> result;
        for (auto&& tuple : ecs.each<Components...>()) {
            result.insert(std::get<0>(tuple));
        }
        return result;
    }

    template<typename... Components>
    std::set<Entity> viewSet(const Ecs& ecs)
    {
        std::set<Entity> result;
        for (Entity ent : ecs.view<Components...>()) {
            result.insert(ent);
        }
        return result;
    }

    // the sets above hide an entity that is visited twice, so count the visits as well
    template<typename... Components>
    size_t eachCount(const Ecs& ecs)
    {
        size_t count = 0;
        for ([[maybe_unused]] auto&& tuple : ecs.each<Components...>()) {
            ++count;
        }
        return count;
    }

    template<typename... Components>
    size_t viewCount(const Ecs& ecs)
    {
        size_t count = 0;
        for ([[maybe_unused]] Entity ent : ecs.view<Components...>()) {
            ++count;
        }
        return count;
    }

    void testCreateAndId()
    {
        Ecs ecs;
        const Entity a = ecs.createEntity("first");
        const Entity b = ecs.createEntity();
        CHECK(a != b);
        CHECK(ecs.isAlive(a) && ecs.isAlive(b));
        CHECK(ecs.getNumOfAllEntities() == 2);
        CHECK(ecs.hasComponent<Lumos::Id>(a));
        CHECK(ecs.getComponent<Lumos::Id>(a).name == "first");
        CHECK(ecs.getComponent<Lumos::Id>(a).id == a);
        CHECK(ecs.getComponent<Lumos::Id>(b).name == "Entity");
    }

    void testAddHasGet()
    {
        Ecs ecs;
        const Entity a = ecs.createEntity();
        const Entity b = ecs.createEntity();
        CHECK(!ecs.hasComponent<Unused>(a)); // pool never registered
        ecs.addComponent(a, Pos{1.0f});
        CHECK(ecs.hasComponent<Pos>(a));
        CHECK(!ecs.hasComponent<Pos>(b));
        CHECK(ecs.getComponent<Pos>(a).x == 1.0f);

        ecs.getComponent<Pos>(a).x = 5.0f; // reference into the pool
        CHECK(ecs.getComponent<Pos>(a).x == 5.0f);

        ecs.addComponent(a, Pos{9.0f}); // duplicate add keeps the original
        CHECK(ecs.getComponent<Pos>(a).x == 5.0f);
    }

    void testSwapRemoveKeepsOthers()
    {
        Ecs ecs;
        std::vector<Entity> ents;
        for (int i = 0; i < 5; ++i) {
            ents.push_back(ecs.createEntity());
            ecs.addComponent(ents.back(), Pos{static_cast<float>(i)});
        }
        ecs.removeComponent<Pos>(ents[1]); // middle: last element is swapped into its slot
        ecs.removeComponent<Pos>(ents[4]); // now the last element
        ecs.removeComponent<Pos>(ents[1]); // already removed: no-op
        ecs.removeComponent<Unused>(ents[0]); // pool never registered: no-op

        CHECK(!ecs.hasComponent<Pos>(ents[1]));
        CHECK(!ecs.hasComponent<Pos>(ents[4]));
        CHECK(ecs.getComponent<Pos>(ents[0]).x == 0.0f);
        CHECK(ecs.getComponent<Pos>(ents[2]).x == 2.0f);
        CHECK(ecs.getComponent<Pos>(ents[3]).x == 3.0f);
        CHECK((eachSet<Pos>(ecs) == std::set<Entity>{ents[0], ents[2], ents[3]}));

        ecs.addComponent(ents[1], Pos{11.0f}); // re-adding after removal works
        CHECK(ecs.getComponent<Pos>(ents[1]).x == 11.0f);
        CHECK(ecs.getComponent<Pos>(ents[3]).x == 3.0f);
    }

    void testViewMatchesExactly()
    {
        Ecs ecs;
        std::set<Entity> withpos, withposvel, withall;
        for (int i = 0; i < 100; ++i) {
            const Entity ent = ecs.createEntity();
            const bool pos = i % 2 == 0;
            const bool vel = i % 3 == 0;
            const bool hp = i % 5 == 0;
            if (pos) { ecs.addComponent(ent, Pos{}); withpos.insert(ent); }
            if (vel) { ecs.addComponent(ent, Vel{}); }
            if (hp)  { ecs.addComponent(ent, Hp{}); }
            if (pos && vel) { withposvel.insert(ent); }
            if (pos && vel && hp) { withall.insert(ent); }
        }
        CHECK(viewSet<Pos>(ecs) == withpos);
        CHECK(eachSet<Pos>(ecs) == withpos);
        CHECK((viewSet<Pos, Vel>(ecs) == withposvel));
        CHECK((eachSet<Pos, Vel>(ecs) == withposvel));
        CHECK((eachSet<Vel, Pos>(ecs) == withposvel)); // order of components doesn't matter
        CHECK((eachSet<Pos, Vel, Hp>(ecs) == withall));
        CHECK((eachSet<Pos, Unused>(ecs).empty())); // one pool missing entirely
    }

    void testEachMutatesInPlace()
    {
        Ecs ecs;
        std::vector<Entity> ents;
        for (int i = 0; i < 10; ++i) {
            ents.push_back(ecs.createEntity());
            ecs.addComponent(ents.back(), Pos{static_cast<float>(i)});
            ecs.addComponent(ents.back(), Vel{1.0f});
        }
        for (auto [ent, pos, vel] : ecs.each<Pos, Vel>()) {
            pos.x += vel.x;
        }
        for (int i = 0; i < 10; ++i) {
            CHECK(ecs.getComponent<Pos>(ents[i]).x == static_cast<float>(i) + 1.0f);
        }
    }

    void testDestroyEntity()
    {
        Ecs ecs;
        const Entity a = ecs.createEntity();
        const Entity b = ecs.createEntity();
        ecs.addComponent(a, Pos{1.0f});
        ecs.addComponent(a, Vel{2.0f});
        ecs.addComponent(b, Pos{3.0f});

        ecs.destroyEntity(a);
        CHECK(!ecs.isAlive(a));
        CHECK(ecs.isAlive(b));
        CHECK(ecs.getNumOfAllEntities() == 1);
        CHECK(!ecs.hasComponent<Pos>(a));
        CHECK(!ecs.hasComponent<Vel>(a));
        CHECK(!ecs.hasComponent<Lumos::Id>(a));
        CHECK(ecs.getComponent<Pos>(b).x == 3.0f);
        CHECK(eachSet<Vel>(ecs).empty());
    }

    void testQueueDestroyDuringIteration()
    {
        Ecs ecs;
        std::vector<Entity> ents;
        for (int i = 0; i < 20; ++i) {
            ents.push_back(ecs.createEntity());
            ecs.addComponent(ents.back(), Pos{static_cast<float>(i)});
        }
        int visited = 0;
        for (auto [ent, pos] : ecs.each<Pos>()) {
            ++visited;
            if (static_cast<int>(pos.x) % 2 == 0) {
                ecs.queueDestroy(ent);
                ecs.queueDestroy(ent); // queuing twice is fine
            }
        }
        CHECK(visited == 20); // queueing must not disturb the iteration
        CHECK(ecs.getNumOfAllEntities() == 20); // nothing destroyed before the flush

        ecs.flushDestroyed();
        CHECK(ecs.getNumOfAllEntities() == 10);
        for (int i = 0; i < 20; ++i) {
            const bool shouldlive = i % 2 != 0;
            CHECK(ecs.isAlive(ents[i]) == shouldlive);
            CHECK(ecs.hasComponent<Pos>(ents[i]) == shouldlive);
        }
        ecs.flushDestroyed(); // flushing again with nothing queued is a no-op
        CHECK(ecs.getNumOfAllEntities() == 10);
    }

    void testNameIsTruncated()
    {
        Ecs ecs;
        const std::string longname(100, 'x');
        const Entity ent = ecs.createEntity(longname);
        const Lumos::Name& name = ecs.getComponent<Lumos::Id>(ent).name;
        CHECK(name == std::string_view(longname).substr(0, Lumos::Name::CAPACITY));
        CHECK(name.c_str()[Lumos::Name::CAPACITY] == '\0');
    }

    void testEachVisitsOnce()
    {
        Ecs ecs;
        std::vector<Entity> ents;
        for (int i = 0; i < 10; ++i) {
            ents.push_back(ecs.createEntity());
            ecs.addComponent(ents.back(), Pos{});
            if (i < 4) {
                ecs.addComponent(ents.back(), Vel{});
            }
        }
        CHECK(viewCount<Pos>(ecs) == 10);
        CHECK(eachCount<Pos>(ecs) == 10);
        CHECK((eachCount<Pos, Vel>(ecs) == 4));

        ecs.removeComponent<Pos>(ents[0]);
        ecs.destroyEntity(ents[1]);
        CHECK(viewCount<Pos>(ecs) == 8);
        CHECK(eachCount<Pos>(ecs) == 8);
        CHECK((eachCount<Pos, Vel>(ecs) == 2));

        for (Entity ent : ents) {
            ecs.destroyEntity(ent);
        }
        CHECK(eachCount<Pos>(ecs) == 0); // the pool exists but is empty
    }

    void testEntityPacking()
    {
        const Entity ent = makeEntity(5, 3);
        CHECK(indexOfEntity(ent) == 5);
        CHECK(generationOfEntity(ent) == 3);
        const Entity largest = makeEntity(INDEXMASK - 1, GENERATIONMASK);
        CHECK(indexOfEntity(largest) == INDEXMASK - 1);
        CHECK(generationOfEntity(largest) == GENERATIONMASK);
        CHECK(largest != NULLENTITY);
        CHECK(makeEntity(7, 0) == 7); // a fresh Ecs hands out 0, 1, 2...
    }

    void testStaleHandle()
    {
        Ecs ecs;
        const Entity old = ecs.createEntity("old");
        ecs.addComponent(old, Pos{1.0f});
        ecs.addComponent(old, Vel{1.0f});
        ecs.destroyEntity(old);

        const Entity reused = ecs.createEntity("new");
        CHECK(indexOfEntity(reused) == indexOfEntity(old)); // same slot
        CHECK(reused != old);                               // different handle
        CHECK(ecs.isAlive(reused));
        CHECK(!ecs.isAlive(old));
        CHECK(!ecs.isAlive(NULLENTITY));

        CHECK(!ecs.hasComponent<Pos>(reused)); // nothing carried over from the old entity
        ecs.addComponent(reused, Pos{2.0f});
        CHECK(!ecs.hasComponent<Pos>(old));
        CHECK(!ecs.hasComponent<Lumos::Id>(old));

        // using the old handle must not touch the entity that now owns the slot
        ecs.removeComponent<Pos>(old);
        ecs.destroyEntity(old);
        ecs.queueDestroy(old);
        ecs.flushDestroyed();
        CHECK(ecs.isAlive(reused));
        CHECK(ecs.getNumOfAllEntities() == 1);
        CHECK(ecs.hasComponent<Pos>(reused) && ecs.getComponent<Pos>(reused).x == 2.0f);
        CHECK(ecs.getComponent<Lumos::Id>(reused).name == "new");
    }

    void testGenerationWraps()
    {
        Ecs ecs{1};
        const Entity first = ecs.createEntity();
        std::set<Entity> seen{first};
        Entity current = first;
        for (u32 i = 0; i < GENERATIONMASK; ++i) {
            ecs.destroyEntity(current);
            current = ecs.createEntity();
            seen.insert(current);
        }
        CHECK(seen.size() == GENERATIONMASK + 1); // every reuse got a new handle
        ecs.destroyEntity(current);
        CHECK(ecs.createEntity() == first);       // known limit: then the generation starts over
    }

    void testFullCapacity()
    {
        constexpr u32 capacity = 100;
        Ecs ecs{capacity};
        for (int round = 0; round < 3; ++round) {
            std::set<u32> indices;
            std::vector<Entity> ents;
            for (u32 i = 0; i < capacity; ++i) {
                ents.push_back(ecs.createEntity());
                ecs.addComponent(ents.back(), Pos{static_cast<float>(i)});
                indices.insert(indexOfEntity(ents.back()));
            }
            CHECK(indices.size() == capacity); // no slot handed out twice
            CHECK(ecs.getNumOfAllEntities() == capacity);
            CHECK(eachCount<Pos>(ecs) == capacity);
            bool valuesok = true;
            for (u32 i = 0; i < capacity; ++i) {
                valuesok = valuesok && ecs.getComponent<Pos>(ents[i]).x == static_cast<float>(i);
            }
            CHECK(valuesok);
            for (Entity ent : ents) {
                ecs.queueDestroy(ent);
            }
            ecs.flushDestroyed();
            CHECK(ecs.getNumOfAllEntities() == 0);
        }
    }

    void testAddDuringIteration()
    {
        Ecs ecs;
        const Entity first = ecs.createEntity();
        ecs.addComponent(first, Pos{1.0f});
        const Pos* address = &ecs.getComponent<Pos>(first);
        for (int i = 0; i < 9; ++i) {
            ecs.addComponent(ecs.createEntity(), Pos{1.0f});
        }
        int visited = 0;
        for (auto [ent, pos] : ecs.each<Pos>()) {
            if (++visited > 10) {
                break; // would keep finding the entities it adds
            }
            ecs.addComponent(ecs.createEntity(), Pos{2.0f});
            pos.x += 1.0f; // still valid after the add, the arrays never move
        }
        CHECK(visited == 10); // entities added in the loop are not visited by it
        CHECK(ecs.getNumOfAllEntities() == 20);
        CHECK(&ecs.getComponent<Pos>(first) == address);
        CHECK(ecs.getComponent<Pos>(first).x == 2.0f);
    }

    void testMove()
    {
        Ecs source;
        const Entity a = source.createEntity("a");
        source.addComponent(a, Pos{4.0f});

        Ecs moved = std::move(source);
        CHECK(moved.isAlive(a));
        CHECK(moved.getComponent<Pos>(a).x == 4.0f);
        const Entity b = moved.createEntity("b");
        moved.addComponent(b, Vel{5.0f}); // registers a new pool in the moved arena
        CHECK(moved.getComponent<Vel>(b).x == 5.0f);

        Ecs target;
        target.createEntity("replaced");
        target = std::move(moved);
        CHECK(target.getNumOfAllEntities() == 2);
        CHECK(target.getComponent<Lumos::Id>(a).name == "a");
        CHECK(target.getComponent<Vel>(b).x == 5.0f);
    }

    void testNoHeapAllocations()
    {
        const auto heapallocs = [] { return Lumos::Allocators::g_heapallocs.load(); };
        const u64 start = heapallocs();
        delete new int;
        CHECK(heapallocs() == start + 1); // the counter itself works

        const u64 before = heapallocs();
        float sum = 0.0f;
        {
            Ecs ecs;
            for (int round = 0; round < 3; ++round) {
                for (int i = 0; i < 100; ++i) {
                    const Entity ent = ecs.createEntity("a name longer than the small string buffer");
                    ecs.addComponent(ent, Pos{1.0f});
                    ecs.addComponent(ent, Vel{1.0f});
                }
                for (auto [ent, pos, vel] : ecs.each<Pos, Vel>()) {
                    sum += pos.x * vel.x;
                    ecs.queueDestroy(ent);
                }
                ecs.flushDestroyed();
            }
        }
        const u64 after = heapallocs();
        CHECK(after == before);
        CHECK(sum == 300.0f);
    }

    void testEmptyWorld()
    {
        Ecs ecs;
        CHECK(eachSet<Pos>(ecs).empty());
        CHECK((viewSet<Pos, Vel>(ecs).empty()));
        ecs.flushDestroyed();
        CHECK(ecs.getNumOfAllEntities() == 0);
    }
}

int main()
{
    struct Test { const char* name; void (*fn)(); };
    const Test tests[] = {
        {"create and Id", testCreateAndId},
        {"add/has/get", testAddHasGet},
        {"swap-remove keeps others", testSwapRemoveKeepsOthers},
        {"view/each match exactly", testViewMatchesExactly},
        {"each mutates in place", testEachMutatesInPlace},
        {"destroyEntity", testDestroyEntity},
        {"queueDestroy during iteration", testQueueDestroyDuringIteration},
        {"name is truncated", testNameIsTruncated},
        {"each visits every entity once", testEachVisitsOnce},
        {"entity index and generation", testEntityPacking},
        {"stale handle", testStaleHandle},
        {"generation wraps", testGenerationWraps},
        {"full capacity, three rounds", testFullCapacity},
        {"add during iteration", testAddDuringIteration},
        {"move", testMove},
        {"no heap allocations", testNoHeapAllocations},
        {"empty world", testEmptyWorld},
    };
    for (const auto& test : tests) {
        const int before = g_failures;
        test.fn();
        std::println("[{}] {}", g_failures == before ? "PASS" : "FAIL", test.name);
    }
    std::println("{} checks, {} failed", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
