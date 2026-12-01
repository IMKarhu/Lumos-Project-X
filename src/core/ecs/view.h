#pragma once
#include <algorithm>
#include <span>
#include <array>
#include <tuple>
#include "componentpool.h"

class Ecs;

template<bool WithComponents, typename EcsType, typename... Components>
class View
{
public:
    explicit View(EcsType& ecs);

    class Iterator
    {
    public:
        Iterator(const View* view, size_t index)
            : m_view(view)
            , m_index(index)
        {
            skipInvalid();
        }

        auto operator*() const {
            const Entity ent = m_view->m_spanoverentities[m_index];
            if constexpr (WithComponents) {
                return std::tuple<Entity, Components&...>{
                    ent, std::get<ECS::ComponentPool<Components>*>(m_view->m_pools)->get(ent)...
                };
            } else {
                return ent;
            }
        }

        Iterator& operator++() {
            ++m_index;
            skipInvalid();
            return *this;
        }

        bool operator==(const Iterator& other) const = default;
    private:
        const View* m_view;
        size_t m_index;

        void skipInvalid()
        {
            while (m_index < m_view->m_spanoverentities.size() && !m_view->matches(m_view->m_spanoverentities[m_index]))
            {
                ++m_index;
            }
        }
    };

    Iterator begin() const {
        return Iterator(this, 0);
    }

    Iterator end() const {
        return Iterator(this, m_spanoverentities.size());
    }

private:
    std::tuple<ECS::ComponentPool<Components>*...> m_pools;
    std::span<const Entity> m_spanoverentities;

    bool matches(Entity ent) const {
        return (std::get<ECS::ComponentPool<Components>*>(m_pools)->has(ent) &&...);
    }
};

template<bool WithComponents, typename EcsType, typename... Components>
View<WithComponents, EcsType, Components...>::View(EcsType& ecs) : m_pools(ecs.template getComponentPool<Components>()...) {
    const bool allexist = (std::get<ECS::ComponentPool<Components>*>(m_pools) &&...);
    if (!allexist) {
        return;
    }

    const std::array<const ECS::IComponentPool*, sizeof...(Components)> pools {
        std::get<ECS::ComponentPool<Components>*>(m_pools)...
    };
    const ECS::IComponentPool* smallest = *std::ranges::min_element(pools, {}, &ECS::IComponentPool::size);
    m_spanoverentities = smallest->entities();
}
