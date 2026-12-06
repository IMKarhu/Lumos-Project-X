#include "ecs/ecs.h"

#include <algorithm>
#include <print>
#include <set>
#include <vector>

/*
 * Correctness tests for the ECS, meant as a safety net while optimizing it.
 * They only use the public Ecs API, so they should keep passing after internal rewrites.
 * Run: ecs_tests (exit code 0 = all passed), or ctest in the build directory.
 */
namespace
{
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
