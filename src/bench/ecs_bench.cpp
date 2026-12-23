#include "benchharness.h"
#include "ecs/ecs.h"

#include <algorithm>
#include <array>
#include <random>
#include <vector>

/*
 * ECS benchmarks. Only the public Ecs API is used, the same way the game uses it.
 * Run: ecs_bench [--csv] [--filter <substring>] [--repeats <n>]
 */
namespace
{
    using Lumos::World::Ecs;

    struct Pos { glm::vec3 value{0.0f}; };
    struct Vel { glm::vec3 value{1.0f, 0.5f, 0.25f}; };
    struct Hp  { float value = 100.0f; };
    struct Tag { float value = 0.5f; };
    // 64 bytes, to compare iteration cost against a 12 byte component
    struct Fat { glm::vec4 a{1.0f}; glm::vec4 b{0.0f}; glm::vec4 c{0.0f}; glm::vec4 d{0.0f}; };

    constexpr float dt = 1.0f / 60.0f;
    constexpr std::array sizes{size_t{1'000}, size_t{10'000}, size_t{100'000}, size_t{1'000'000}};

    // An Ecs allocates its arrays for maxentities up front, and a pool's when it is registered.
    // Both happen in setup, so the timings are the cost per call.
    Ecs makeEcs(size_t maxentities)
    {
        Ecs ecs{static_cast<Lumos::u32>(maxentities)};
        ecs.registerComponentPool<Lumos::Id>();
        return ecs;
    }

    struct World
    {
        explicit World(size_t maxentities) : ecs(makeEcs(maxentities)) {}

        Ecs ecs;
        std::vector<Entity> entities;
    };

    std::vector<Entity> shuffled(std::vector<Entity> entities)
    {
        std::mt19937 rng{42};
        std::ranges::shuffle(entities, rng);
        return entities;
    }

    World createEntities(size_t n)
    {
        World world{n};
        world.entities.reserve(n);
        for (size_t i = 0; i < n; ++i) {
            world.entities.push_back(world.ecs.createEntity());
        }
        return world;
    }

    // every entity has Pos, Vel, Hp and Fat
    World fullWorld(size_t n)
    {
        World world = createEntities(n);
        for (Entity ent : world.entities) {
            world.ecs.addComponent(ent, Pos{});
            world.ecs.addComponent(ent, Vel{});
            world.ecs.addComponent(ent, Hp{});
            world.ecs.addComponent(ent, Fat{});
        }
        return world;
    }

    // Pos on the first 55% of entities, Vel on the last 55%: 10% have both.
    // Iterating each<Pos, Vel> has to reject 45% of the driving pool in matches().
    World partialOverlapWorld(size_t n)
    {
        World world = createEntities(n);
        const size_t posend = n * 55 / 100;
        const size_t velbegin = n * 45 / 100;
        for (size_t i = 0; i < n; ++i) {
            if (i < posend) {
                world.ecs.addComponent(world.entities[i], Pos{});
            }
            if (i >= velbegin) {
                world.ecs.addComponent(world.entities[i], Vel{});
            }
        }
        return world;
    }

    // game-like: everything moves and has health, 30% have an optional Tag
    World gameWorld(size_t n)
    {
        World world = createEntities(n);
        std::mt19937 rng{7};
        std::bernoulli_distribution hastag{0.3};
        for (Entity ent : world.entities) {
            world.ecs.addComponent(ent, Pos{});
            world.ecs.addComponent(ent, Vel{});
            world.ecs.addComponent(ent, Hp{});
            if (hastag(rng)) {
                world.ecs.addComponent(ent, Tag{});
            }
        }
        return world;
    }

    void benchCreation(size_t n)
    {
        bench::run("create entity", n, n,
            [n] { return makeEcs(n); },
            [n](Ecs& ecs) {
                for (size_t i = 0; i < n; ++i) {
                    ecs.createEntity();
                }
            });

        bench::run("addComponent x3", n, n * 3,
            [n] {
                World world = createEntities(n);
                world.ecs.registerComponentPool<Pos>();
                world.ecs.registerComponentPool<Vel>();
                world.ecs.registerComponentPool<Hp>();
                return world;
            },
            [](World& world) {
                for (Entity ent : world.entities) {
                    world.ecs.addComponent(ent, Pos{});
                    world.ecs.addComponent(ent, Vel{});
                    world.ecs.addComponent(ent, Hp{});
                }
            });
    }

    void benchIteration(size_t n)
    {
        World world = fullWorld(n);
        const std::vector<Entity> randomorder = shuffled(world.entities);

        bench::runShared("view<Pos> + getComponent", n, n, world, [](World& w) {
            float sum = 0.0f;
            for (Entity ent : w.ecs.view<Pos>()) {
                sum += w.ecs.getComponent<Pos>(ent).value.x;
            }
            bench::doNotOptimize(sum);
        });

        bench::runShared("each<Pos>", n, n, world, [](World& w) {
            float sum = 0.0f;
            for (auto [ent, pos] : w.ecs.each<Pos>()) {
                sum += pos.value.x;
            }
            bench::doNotOptimize(sum);
        });

        bench::runShared("each<Fat> (64 byte component)", n, n, world, [](World& w) {
            float sum = 0.0f;
            for (auto [ent, fat] : w.ecs.each<Fat>()) {
                sum += fat.a.x;
            }
            bench::doNotOptimize(sum);
        });

        bench::runShared("each<Pos,Vel> full overlap", n, n, world, [](World& w) {
            for (auto [ent, pos, vel] : w.ecs.each<Pos, Vel>()) {
                pos.value += vel.value * dt;
            }
        });

        bench::runShared("each<Pos,Vel,Hp>", n, n, world, [](World& w) {
            for (auto [ent, pos, vel, hp] : w.ecs.each<Pos, Vel, Hp>()) {
                pos.value += vel.value * dt;
                hp.value -= dt;
            }
        });

        bench::runShared("getComponent<Pos> random", n, n, world, [&randomorder](World& w) {
            float sum = 0.0f;
            for (Entity ent : randomorder) {
                sum += w.ecs.getComponent<Pos>(ent).value.x;
            }
            bench::doNotOptimize(sum);
        });

        bench::runShared("hasComponent<Vel> hit", n, n, world, [&randomorder](World& w) {
            size_t count = 0;
            for (Entity ent : randomorder) {
                count += w.ecs.hasComponent<Vel>(ent);
            }
            bench::doNotOptimize(count);
        });

        bench::runShared("isAlive random", n, n, world, [&randomorder](World& w) {
            size_t count = 0;
            for (Entity ent : randomorder) {
                count += w.ecs.isAlive(ent);
            }
            bench::doNotOptimize(count);
        });
    }

    void benchPartialOverlap(size_t n)
    {
        World world = partialOverlapWorld(n);
        bench::runShared("each<Pos,Vel> 10% overlap", n, n, world, [](World& w) {
            for (auto [ent, pos, vel] : w.ecs.each<Pos, Vel>()) {
                pos.value += vel.value * dt;
            }
        });

        // the first 45% have Pos but no Vel: the pool exists but the lookup misses
        const size_t misses = n * 45 / 100;
        bench::runShared("hasComponent<Vel> miss", n, misses, world, [misses](World& w) {
            size_t count = 0;
            for (size_t i = 0; i < misses; ++i) {
                count += w.ecs.hasComponent<Vel>(w.entities[i]);
            }
            bench::doNotOptimize(count);
        });
    }

    void benchRemoval(size_t n)
    {
        bench::run("removeComponent<Pos> half", n, n / 2,
            [n] { return fullWorld(n); },
            [](World& world) {
                for (size_t i = 0; i < world.entities.size(); i += 2) {
                    world.ecs.removeComponent<Pos>(world.entities[i]);
                }
            });

        const size_t count = n / 10;
        // a fresh Ecs hands out ids 0..n-1, so the victims can be picked outside the timed region
        std::vector<Entity> ids(n);
        for (size_t i = 0; i < n; ++i) {
            ids[i] = static_cast<Entity>(i);
        }
        const std::vector<Entity> victims = shuffled(std::move(ids));

        bench::run("destroyEntity 10% random", n, count,
            [n] { return fullWorld(n); },
            [count, &victims](World& world) {
                for (size_t i = 0; i < count; ++i) {
                    world.ecs.destroyEntity(victims[i]);
                }
            });

        bench::run("queueDestroy+flush 10% random", n, count,
            [n] { return fullWorld(n); },
            [count, &victims](World& world) {
                for (size_t i = 0; i < count; ++i) {
                    world.ecs.queueDestroy(victims[i]);
                }
                world.ecs.flushDestroyed();
            });
    }

    // three systems shaped like gameplaysystems.cpp, including the
    // "hasComponent ? getComponent : fallback" pattern used by radiusOf()
    void benchGameFrame(size_t n)
    {
        World world = gameWorld(n);
        bench::runShared("game-like frame (3 systems)", n, n, world, [](World& w) {
            for (auto [ent, pos, vel] : w.ecs.each<Pos, Vel>()) {
                pos.value += vel.value * dt;
            }
            for (auto [ent, hp] : w.ecs.each<Hp>()) {
                hp.value = std::max(0.0f, hp.value - dt);
            }
            float sum = 0.0f;
            for (auto [ent, pos, hp] : w.ecs.each<Pos, Hp>()) {
                const float radius = w.ecs.hasComponent<Tag>(ent) ? w.ecs.getComponent<Tag>(ent).value : 0.3f;
                sum += pos.value.x * radius + hp.value;
            }
            bench::doNotOptimize(sum);
        });
    }
}

int main(int argc, char** argv)
{
    bench::parseArgs(argc, argv);
    bench::printHeader();
    for (size_t n : sizes) {
        benchCreation(n);
        benchIteration(n);
        benchPartialOverlap(n);
        benchRemoval(n);
        benchGameFrame(n);
    }
}
