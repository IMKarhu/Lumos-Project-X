# ECS performance and memory report

A baseline of the ECS in `src/core/ecs/` (`ecs.h`, `componentpool.h`, `view.h`): how fast the common operations are, how much memory it uses, and what to change first.

- **Date:** 2026-12-06
- **ECS version:** commit `3a29844` (the ECS headers have no uncommitted changes)
- **Machine:** Intel Core i7-9700K, Linux 7.3.7 (CachyOS), GCC 16.2.1, Release build (`-O3 -DNDEBUG`)

## Summary

- **Most of the time and memory goes into `std::unordered_map` bookkeeping, not component data.** Iterating a 64-byte component costs the same as iterating a 12-byte one. A 12-byte component costs about 52–59 bytes to store (4–5× its size).
- **Destroying entities is O(n) per entity.** `isAlive` and `destroyEntity` get about 10× slower when the world is 10× bigger.
- **Destroying entities gives back very little memory.** Destroying 50% of a world frees only about 13% of its memory.
- **The `Id` component is the most expensive part of an entity.** At 86–111 B per entity it costs more than any gameplay component.
- **For the game as it is today this doesn't matter.** About 650 entities is roughly 0.1 ms per frame and about 190 KB. It starts to matter at tens of thousands of entities: at 100k, the game-like frame alone takes about 17 ms, which is over a 60 fps budget, and the world uses about 27 MiB.

## How to reproduce

```
cmake -S . -B build-rel -G Ninja -DCMAKE_BUILD_TYPE=Release -DLUMOS_BENCH=ON
cmake --build build-rel --target ecs_bench ecs_memory ecs_tests

build-rel/src/bench/ecs_tests     # correctness, run after every ECS change (also: ctest --test-dir build-rel)
build-rel/src/bench/ecs_bench     # timing:  --csv, --filter <text>, --repeats <n>
build-rel/src/bench/ecs_memory    # memory:  --csv
```

`LUMOS_BENCH` is off by default, so the normal game build is unaffected. The sources are in `src/bench/`:

| file | what it does |
|---|---|
| `ecs_bench.cpp` | Timing. Each benchmark runs once to warm up, then 15 timed repeats (5 for 1M entities), and reports the median ns per operation. Runs agree within about 4%. |
| `ecs_memory.cpp` | Heap usage. Replaces the global `operator new`/`delete` with versions that count every allocation the ECS makes, and records live bytes, number of allocations and peak bytes. The results are exactly the same on every run. |
| `ecs_tests.cpp` | Correctness checks (93) that only use the public API, so they keep working when the internals change. |
| `benchharness.h` | Timing helper used by `ecs_bench`. |

Compare against these numbers after each change (`--csv` output is easy to diff).

## Speed results

Median ns per operation. A dash means the benchmark was skipped at that size because it is O(n) per call.

| benchmark | 1k | 10k | 100k | 1M |
|---|---:|---:|---:|---:|
| create entity | 82 | 81 | 89 | 87 |
| addComponent (per component) | 77 | 76 | 93 | 85 |
| `view<Pos>` + `getComponent` | 27 | 27 | 31 | 31 |
| `each<Pos>` | 13 | 13 | 17 | 17 |
| `each<Fat>` (64-byte component) | 13 | 13 | 17 | 17 |
| `each<Pos,Vel>` | 28 | 28 | 32 | 31 |
| `each<Pos,Vel,Hp>` | 40 | 40 | 43 | 43 |
| `each<Pos,Vel>`, 10% overlap | 8 | 8 | 9 | 10 |
| `getComponent`, random order | 23 | 35 | 95 | 138 |
| `hasComponent` hit, random order | 35 | 52 | 132 | 189 |
| `hasComponent` miss, in order | 30 | 30 | 33 | 36 |
| `isAlive` | 140 | 1353 | – | – |
| `removeComponent` | 50 | 52 | 61 | 64 |
| `destroyEntity` (10% of entities) | 525 | 3303 | – | – |
| `queueDestroy` + flush (10%) | 555 | 3498 | – | – |
| game-like frame (3 systems), per entity | 126 | 130 | 167 | 189 |

The 10% overlap row is cheaper per entity because the benchmark divides its time by all entities, but only about 55% of them are in the pool it walks.

What this shows:

- **Iteration cost comes from lookups.** `each<Fat>` costs the same as `each<Pos>` despite being 5× bigger, so memory traffic isn't the limit. Each extra component adds about 13 ns, roughly one hash lookup. Walking a packed array of 12-byte structs should cost about 1 ns per entity.
- **`view` + `getComponent` costs twice as much as `each`.** `getComponent` first finds the pool in a `type_index` hash map, then the component in a second hash map.
- **Random access slows down as the world grows** (23 → 138 ns). The map stores every entry as a separate heap allocation, so a large world misses the cache on almost every lookup.
- **`isAlive` and destroy are linear searches** (`std::find` and `std::erase` over `m_entities`). `queueDestroy` also scans the pending list to avoid duplicates.

## Memory results

All figures are live heap bytes, divided by the number of entities or by the number of components added. "× data" is that figure divided by the component's own size.

| scenario | 1k | 10k | 100k | 1M | allocations each | × data (100k) |
|---|---:|---:|---:|---:|---:|---:|
| `createEntity()`, short name (`Id` component) | 82 | 111 | 101 | 86 | 1 | – |
| `createEntity()`, 21-char name | 104 | 133 | 123 | 108 | 2 | – |
| one `Pos` (12 B) | 49 | 58 | 59 | 52 | 1 | 4.9× |
| one `Fat` (64 B) | 103 | 144 | 127 | 107 | 1 | 2.0× |
| one `Tag` (4 B), on 10% of entities | 46 | 41 | 45 | 48 | 1 | 11.3× |
| game-like world (`Pos`,`Vel`,`Hp`, 30% `Tag`), per entity | 238 | 288 | 280 | 249 | 4.3 | 9.7× |
| world (`Id`,`Pos`,`Fat`, 10% `Tag`), per entity | 239 | 317 | 291 | – | 3.1 | – |
| the same world after destroying 50% of the entities, per original entity | 202 | 280 | 254 | – | 1.55 | – |

Totals for the game-like world: 0.23 MiB at 1k entities, 2.7 MiB at 10k, 27 MiB at 100k and 237 MiB at 1M. The components themselves are only about 29 B per entity.

The numbers jump around between sizes because `std::vector` grows by doubling, and the hash map's bucket array grows to the next prime. How much unused capacity is left over depends on where N falls. While a vector grows it briefly holds both its old and new buffer, so peak usage can be up to 50 B per entity higher (`Fat` at 10k: 144 B live, 192 B peak). `ecs_memory` prints the peak column too.

### Where the bytes go (libstdc++, 64-bit)

For one 12-byte `Pos` stored in a `ComponentPool` (about 52–59 B in total):

| part | bytes |
|---|---:|
| the component itself, in `m_components` | 12 |
| entity id in `m_entities` (dense list) | 4 |
| hash map entry in `m_entityToIndex` (next pointer 8, key 4, padding 4, index 8; one heap allocation per component) | 24 |
| hash map bucket array (one 8-byte pointer per element, load factor ≤ 1) | ~8 |
| unused vector capacity from growth | 0–16 |

The table shows only about 16 of those bytes are needed: the component and its entity id. The other ~36 B is hash-map overhead and unused capacity.

Each entity also carries:
- an `Id` component: `std::string` (32 B) + `uint32_t` + padding = 40 B, stored with the same overhead as above;
- 4 B in `Ecs::m_entities`.

That adds up to 86–111 B per entity before any gameplay component. Names longer than 15 characters don't fit in `std::string`'s internal buffer, so they need a second heap allocation of about 22 B.

**After a destroy:** the hash map entries are freed, but the vectors and bucket arrays never shrink. Entity ids are also never reused, so that capacity is never refilled either.

## Suggested improvements

Ranked by expected gain. Each item says which rows above it should improve. Run `ecs_tests` after each step, then compare `ecs_bench` and `ecs_memory` against the tables above.

### 1. Replace `unordered_map` with a sparse array (a "sparse set") — `componentpool.h`

Replace `m_entityToIndex` with a `std::vector<uint32_t>` indexed directly by entity id. Each slot holds the entity's position in the dense arrays, or an "empty" marker (e.g. `UINT32_MAX`) if it has no component. Split it into fixed-size pages, for example 4096 entries, allocated only when first used, so a few large ids don't force one huge array.

- `has(e)`: the slot for `e` exists and isn't empty. `get(e)`: `m_components[slot]`. Both are one array read instead of a hash lookup.
- `remove` keeps its swap-with-last behaviour; it just updates two slots instead of two map entries.
- **Speed:** affects every row except `isAlive` and destroy. Iteration and random access should drop substantially.
- **Memory:** a 12-byte component goes from about 52–59 B to about 20 B: 12 data, 4 entity id, 4 sparse slot, plus unused capacity. Allocations go from one per component to one per page. *This is an estimate, not a measurement.*

### 2. Use the walked pool's position directly in views — `view.h`

The iterator already knows its position in the smallest pool. Read that pool's component directly at that position instead of `pool->get(ent)`, and leave that pool out of `matches()`.

- `each<T>` becomes a plain array walk with no lookups. `each<A,B>` does one lookup per entity instead of four.
- **Affects:** all the `each<...>` rows and the game-like frame.

### 3. Small integer ids for component types — `ecs.h`

Swap the `unordered_map<std::type_index, …>` for a `std::vector<std::unique_ptr<IComponentPool>>` indexed by a per-type id. For example, a function template with a `static const size_t id = counter++;` inside, so each type gets its number on first use.

- Every `getComponent`, `hasComponent`, `addComponent` and `removeComponent` currently pays for a hash lookup just to find the pool. `hasComponent` does it twice and `addComponent` does it twice (register, then get).
- **Affects:** the `view` + `getComponent` row and `hasComponent` miss (about 30 ns, almost all of it this lookup). It also matters for gameplay code that calls these inside loops (`radiusOf`, `isInvulnerable`, `setTelegraph`).

### 4. Entity records with generations, plus id reuse — `ecs.h`

Replace the `m_entities` list with:
- one record per entity id: a generation counter, and whether it's alive;
- a free list of destroyed ids, which `createEntity` reuses.

Pack the generation into `Entity` (e.g. 20 bits of index, 12 bits of generation) so an old handle can't silently refer to a newer entity that reused its id. The game keeps `Entity` values around (e.g. `PlayerInfo::entity`), so this matters.

- `isAlive` becomes an O(1) generation check. `destroyEntity` becomes O(number of pools) instead of O(entities).
- Reusing ids keeps the sparse arrays from #1 small, and lets memory freed by destroys be used again instead of sitting idle.
- **Affects:** the `isAlive` row (140 → 1353 ns, growing with size), both destroy rows (525 → 3303 ns), and the 50%-destroy memory row.

### 5. A pending-destroy flag instead of a duplicate scan — `ecs.h`

`queueDestroy` scans `m_pendingdestroy` with `std::find` to skip duplicates, which is O(k²) for k entities queued in one step. A per-entity flag in the records from #4 makes it O(1).

- **Affects:** the `queueDestroy` + flush row. It matters when many projectiles or enemies die in the same step.

### 6. Make the `Id` component optional or editor-only — `ecs.h`, `components.h`

Every entity pays 86–111 B for its name, more than any gameplay component, and 2 heap allocations for names over 15 characters. Options:
- only add `Id` when a name is passed;
- keep names in a separate table that only the editor uses;
- compile it in only under `LUMOS_EDITOR`.

- **Affects:** the `createEntity` memory rows (about 80+ B per entity saved) and the create entity timing row.

### 7. Smaller items

- `ComponentPool::add` hashes twice (`has()`, then `operator[]`). #1 removes this.
- Optionally add a `shrink()`/compact step after large batches of destruction. With id reuse from #4 this is rarely needed, because freed space gets reused.
- `View` holds a span into the pool's entity list, so adding a component of a type you're iterating can leave the view pointing at freed memory (the gameplay code already collects spawns and adds them after the loop). This isn't a performance issue, but worth keeping in mind during the rewrite.

### Expected combined effect (estimate, not measured)

With #1–#4 and #6, the game-like world (`Pos`, `Vel`, `Hp`, 30% `Tag`) should go from about 250–290 B per entity to about 60–90 B. That's 29 B of components, about 4 B of entity ids per pool, 4 B of sparse slots per pool, plus unused capacity. Iteration-heavy systems should get several times faster. Re-run the three executables after each step to confirm.
