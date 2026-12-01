#pragma once
#include "componentpool.h"
#include "components.h"
#include <memory>
#include <typeindex>
#include <string>
#include <algorithm>
#include <cassert>

class Ecs
{
public:
    Ecs() = default;
    Ecs(const Ecs&) = delete;
    Ecs& operator=(const Ecs&) = delete;
    Ecs(Ecs&&) = default;
    Ecs& operator=(Ecs&&) = default;

    Entity createEntity(const std::string name = "Entity")
    {
        Entity ent = m_nextEntity++;
        addComponent<Lumos::Id>(ent, {name, ent});
        m_entities.emplace_back(ent);
        return ent;
    }
    size_t getNumOfAllEntities() const
    {
        return m_entities.size();
    }

    bool isAlive(Entity ent) const
    {
        return std::find(m_entities.begin(), m_entities.end(), ent) != m_entities.end();
    }

    // safe while iterating views; the entity is removed in flushDestroyed()
    void queueDestroy(Entity ent)
    {
        if (std::find(m_pendingdestroy.begin(), m_pendingdestroy.end(), ent) == m_pendingdestroy.end()) {
            m_pendingdestroy.push_back(ent);
        }
    }

    void flushDestroyed()
    {
        for (Entity ent : m_pendingdestroy) {
            destroyEntity(ent);
        }
        m_pendingdestroy.clear();
    }

    // not safe while iterating a view, use queueDestroy there
    void destroyEntity(Entity ent)
    {
        for (auto& [type, pool] : m_componentPoolMap) {
            pool->removeEntity(ent);
        }
        std::erase(m_entities, ent);
    }

    template<typename T>
    bool registerComponentPool();

    template<typename T>
    ECS::ComponentPool<T>* getComponentPool() const;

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
    std::unordered_map<std::type_index, std::unique_ptr<ECS::IComponentPool>> m_componentPoolMap;
    uint32_t m_nextEntity = 0;
    std::vector<Entity> m_entities;
    std::vector<Entity> m_pendingdestroy;
};

template<typename T>
bool Ecs::registerComponentPool()
{
    std::type_index key = std::type_index(typeid(T));
    if (m_componentPoolMap.contains(key)) {
        return false;
    }
    m_componentPoolMap.insert({
            key,
            std::make_unique<ECS::ComponentPool<T>>()
            });
    return true;
}

template<typename T>
ECS::ComponentPool<T>* Ecs::getComponentPool() const {
    auto it = m_componentPoolMap.find(std::type_index(typeid(T)));
    if(it == m_componentPoolMap.end()) {
        return nullptr;
    }
    return static_cast<ECS::ComponentPool<T>*>(it->second.get());
};

#include "view.h"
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

