#pragma once
#include "types.h"
#include "entity.h"
#include "memory/arena.h"
#include <algorithm>
#include <span>
#include <atomic>
#include <cassert>

namespace Lumos::World
{
    class IComponentPool
    {
    public:
        virtual u32 size() const = 0;
        virtual void removeEntity(Entity ent) = 0;
        virtual std::span<const Entity> entities() const = 0;
    protected:
        ~IComponentPool() = default;
    };

    template<typename T>
    class ComponentPool final : public IComponentPool
    {
        static_assert(std::is_trivially_copyable_v<T>, "Components live in an arena and are copied on remove");
    public:
        ComponentPool(Allocators::Arena& arena, u32 maxentities)
            : m_entityindex(arena.array<u32>(maxentities))
            , m_entities(arena.array<u32>(maxentities))
            , m_components(arena.array<T>(maxentities))
        {
            if (m_entityindex.empty() || m_entities.empty() || m_components.empty()) {
                throw std::bad_alloc();
            }
            std::ranges::fill(m_entityindex, NONE);
        }

        u32 size() const override {
            return m_count;
        }

        std::span<const Entity> entities() const override {
            return m_entities.first(m_count);
        }

        bool has(Entity ent) const {
            if (indexOfEntity(ent) >= m_entityindex.size()) {
                return false;
            }

            u32 idx = m_entityindex[indexOfEntity(ent)];
            return idx != NONE && m_entities[idx] == ent;
        }

        T& get(Entity ent) {
            assert(has(ent));
            return m_components[m_entityindex[indexOfEntity(ent)]];
        }

        void add(Entity ent, const T& component) {
            if (has(ent)) {
                return;
            }

            m_entityindex[indexOfEntity(ent)] = m_count;
            m_entities[m_count] = ent;
            m_components[m_count] = component;
            ++m_count;
        }

        void remove(Entity ent) {
            if (!has(ent)) {
                return;
            }
            const u32 idx = m_entityindex[indexOfEntity(ent)];
            const u32 last = --m_count;
            m_entities[idx] = m_entities[last];
            m_components[idx] = m_components[last];
            m_entityindex[indexOfEntity(m_entities[idx])] = idx;
            m_entityindex[indexOfEntity(ent)] = NONE;
        }

        void removeEntity(Entity ent) override {
            remove(ent);
        }

    private:
        static constexpr u32 NONE = ~0u;
        std::span<u32> m_entityindex;
        std::span<Entity> m_entities;
        std::span<T> m_components;
        u32 m_count = 0;
    };

    inline std::atomic<u32> g_componenttypecount{0};

    template<typename T>
    u32 componentId() {
        static const u32 id = g_componenttypecount.fetch_add(1);
        return id;
    }
}
