#pragma once
#include "types.h"

using Entity = Lumos::u32;

/*
 * 22.12.2026
 * Changing from hash maps to plain arrays will break how entity ids are handled
 * Because with hash maps reusing id was not needed and we could just give new id for every entity
 * But changing to plain array that is indexed by entity ids we cant keep generating new ids and growing array willy nilly.
 * thus 20 first bits are index bits. rest 12 are "generation" bits that will allow us to reuse ids whenever they go stale.
 */
namespace Lumos::World
{
    constexpr u32 INDEXBITS = 20; // 2 to the power of 20 == around 1m 'live' entities
    constexpr u32 INDEXMASK = (1u << INDEXBITS) - 1;
    constexpr u32 GENERATIONMASK = (1u << (32 - INDEXBITS)) - 1;
    constexpr Entity NULLENTITY = ~0u;

    constexpr u32 indexOfEntity(Entity ent)
    {
        return ent & INDEXMASK;
    }

    constexpr u32 generationOfEntity(Entity ent)
    {
        return ent >> INDEXBITS;
    }

    constexpr Entity makeEntity(u32 index, u32 generation)
    {
        return (generation << INDEXBITS) | index;
    }
} // namespace Lumos::Ecs
