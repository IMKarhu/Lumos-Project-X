#pragma once
#include "types.h"
#include "memory/arena.h"
#include "entity.h"
#include "componentpool.h"
#include "components.h"
#include "view.h"
#include <array>
#include <span>
#include <cassert>

namespace Lumos::World
{
    class Ecs
    {
    public:
        static constexpr u32 MAXCOMPONENTTYPES = 64;
        
        explicit Ecs(u32 maxentities = 65'536)
            : m_arena(Allocators::GiB(1))
            , m_maxentities(maxentities)
            , m_generations(m_arena.array<u32>(maxentities))
            , m_free(m_arena.array<u32>(maxentities))
            , m_pending(m_arena.array<u32>(maxentities))
        {
            assert(maxentities < INDEXMASK);
        }

        ~Ecs()
        {
            m_arena.destroy();
        }

        Ecs(const Ecs&) = delete;
        Ecs& operator=(const Ecs&) = delete;
        Ecs(Ecs&&) = default;
        Ecs& operator=(Ecs&&) = default;

        Entity createEntity(std::string_view name = "Entity")
        {
            u32 idx;
            if (m_freecount > 0) {
                idx = m_free[--m_freecount];
            } else {
                assert(m_nextidx < m_maxentities && "Too many entities, raise maxentities");
                idx = m_nextidx++;
            }
            const Entity ent = makeEntity(idx, m_generations[idx]);
            ++m_alivecount;
            addComponent<Lumos::Id>(ent, { Name(name), ent });
            return ent;
        }

        size_t getNumOfAllEntities() const
        {
            return m_alivecount;
        }

        bool isAlive(Entity ent) const
        {
            const u32 idx = indexOfEntity(ent);
            return idx < m_nextidx && m_generations[idx] == generationOfEntity(ent);
        }

        // safe while iterating views; the entity is removed in flushDestroyed()
        void queueDestroy(Entity ent)
        {
            assert(m_pendingcount < m_pending.size());
            m_pending[m_pendingcount++] = ent;
        }

        void flushDestroyed()
        {
            for (u32 i = 0; i < m_pendingcount; ++i) {
                destroyEntity(m_pending[i]);
            }
            m_pendingcount = 0;
        }

        // not safe while iterating a view, use queueDestroy there
        void destroyEntity(Entity ent)
        {
            if (!isAlive(ent)) {
                return;
            }

            for (IComponentPool* pool : m_componentpools) {
                if (pool) {
                    pool->removeEntity(ent);
                }
            }
            const u32 idx = indexOfEntity(ent);
            m_generations[idx] = (m_generations[idx] + 1) & GENERATIONMASK;
            m_free[m_freecount++] = idx;
            --m_alivecount;
        }

        const Allocators::Arena& arena() const
        {
            return m_arena;
        }

        template<typename T>
        bool registerComponentPool();

        template<typename T>
        ComponentPool<T>* getComponentPool() const;

        template<typename... components>
        u32 entityCountFromSmallestPool() const;

        template<typename... components>
        auto view() const;

        template<typename... components>
        auto each() const;

        template<typename T>
        void addComponent(Entity ent, const T& component);

        template<typename T>
        bool hasComponent(Entity ent) const;

        template<typename T>
        T& getComponent(Entity ent) const;

        template<typename T>
        void removeComponent(Entity ent);

        private:
            Allocators::Arena m_arena;
            u32 m_maxentities;
            std::span<u32> m_generations;
            std::span<u32> m_free;        // stack of destroyed indices
            std::span<Entity> m_pending;  // queued for destructions
            std::array<IComponentPool*, MAXCOMPONENTTYPES> m_componentpools{};
            u32 m_nextidx = 0;
            u32 m_freecount = 0;
            u32 m_alivecount = 0;
            u32 m_pendingcount = 0;
    };

    template<typename T>
    bool Ecs::registerComponentPool()
    {
        const u32 id = componentId<T>();
        assert(id < MAXCOMPONENTTYPES);
        if (m_componentpools[id]) {
            return false;
        }

        m_componentpools[id] = m_arena.make<ComponentPool<T>>(m_arena, m_maxentities);
        if (!m_componentpools[id]) {
            throw std::bad_alloc();
        }
        return true;
    }

    template<typename T>
    ComponentPool<T>* Ecs::getComponentPool() const {
        return static_cast<ComponentPool<T>*>(m_componentpools[componentId<T>()]);
    };

    template<typename... components>
    u32 Ecs::entityCountFromSmallestPool() const {
        u32 smallest = m_alivecount;
        for (const IComponentPool* pool : {m_componentpools[componentId<components>()]...}) {
            if (!pool) {
                return 0;
            }
            smallest = std::min(smallest, pool->size());
        }
        return smallest;
    }

    template<typename... components>
    auto Ecs::view() const {
        return View<false, const Ecs, components...>(*this);
    }

    template<typename... components>
    auto Ecs::each() const {
        return View<true, const Ecs, components...>(*this);
    }

    template<typename T>
    void Ecs::addComponent(Entity ent, const T& component) {
        assert(isAlive(ent));
        registerComponentPool<T>();
        getComponentPool<T>()->add(ent, component);
    }

    template<typename T>
    bool Ecs::hasComponent(Entity ent) const {
        if (!getComponentPool<T>()) {
            return false;
        }
        return getComponentPool<T>()->has(ent);
    }

    template<typename T>
    T& Ecs::getComponent(Entity ent) const {
        auto* pool = getComponentPool<T>();
        assert(pool && "getComponent: no entity has this component type");
        return pool->get(ent);
    }

    template<typename T>
    void Ecs::removeComponent(Entity ent) {
        if (auto* pool = getComponentPool<T>()) {
            pool->remove(ent);
        }
    }
}





