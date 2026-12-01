#pragma once
#include <algorithm>
#include <span>
#include <array>
#include <tuple>
#include "componentpool.h"

class Ecs;

template<typename EcsType = Ecs, typename... Components>
class View
{
public:
    explicit View(EcsType& ecs);

    class Iterator
    {
    public:
        Iterator(View* view, size_t index)
            : m_view(view)
            , m_index(index)
        {
            skipInvalid();
        }

        Entity operator*() const {
            return m_view->m_spanoverentities[m_index];
        }

        Iterator& operator++() {
            ++m_index;
            skipInvalid();
            return *this;
        }

        bool operator==(const Iterator& other) const = default;
    private:
        View* m_view;
        size_t m_index;

        void skipInvalid()
        {
            while (m_index < m_view->m_spanoverentities.size() && !m_view->matches(m_view->m_spanoverentities[m_index]))
            {
                ++m_index;
            }
        }
    };

    Iterator begin() {
        return Iterator(this, 0);
    }

    Iterator end() {
        return Iterator(this, m_spanoverentities.size());
    }

private:
    std::tuple<ECS::ComponentPool<Components>*...> m_pools;
    std::span<const Entity> m_spanoverentities;

    bool matches(Entity ent) const {
        return (std::get<ECS::ComponentPool<Components>*>(m_pools)->has(ent) &&...);
    }
};

template<typename EcsType, typename... Components>
View<EcsType, Components...>::View(EcsType& ecs) : m_pools(ecs.template getComponentPool<Components>()...) {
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
