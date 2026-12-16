# nacar::base memory

Module `base-memory`: private headers in `src/base/memory/` (`arena.hxx`, `slot-map.hxx`, `spsc-channel.hxx`,
`frame-arenas.hxx`, `memory-errors.hxx`) and the sources `arena.cc` and `frame-arenas.cc`. There is no header under
`include/nacar/`: these types are internal to the framework (the layers and the renderer use them), and an app does
not include them. All functions that can fail return `nacar::Result<T>`; the codes are in the catalog at the end.

## Arena

`nacar::memory::Arena` hands out memory from chunks and frees nothing one allocation at a time. Its chunks are
`std::vector<std::byte>`.

- `allocate<Value>(count)` returns `Result<std::span<Value>>`. The elements are value-initialized. `Value` must be
  trivially destructible and default-initializable (the `ArenaValue` concept), because the arena never runs
  destructors.
- `allocateBytes(size, alignment)` returns `Result<std::span<std::byte>>` for raw storage. `alignment` must be a
  power of two.
- `reset()` makes every chunk available again and keeps the chunks. A reset arena serves a sequence that fitted
  before from the same chunks, so it does not allocate new ones.
- `capacity()` is the total size of the chunks, and `chunkCount()` is their number.

Growth. `ArenaOptions{chunkBytes, maxBytes}` controls it. `chunkBytes` defaults to `DEFAULT_CHUNK_BYTES` (64 KiB).
When a request does not fit in the chunks that exist, the arena adds one chunk of `max(chunkBytes, needed)` bytes,
where `needed` includes the padding for the alignment. A chunk is cut down to `needed` when the budget left under
`maxBytes` is smaller. `maxBytes` limits the sum of the chunk sizes, not the sum of the requests, so a request that
would need more than the remaining budget fails with `ARENA_CAPACITY` and nothing is allocated. The failed request
also restores the search position, so a later request that fits the arena still succeeds. After a reset the arena
searches the chunks in order from the first one, so a request that fits an earlier chunk reuses it.

Errors: `ZERO_SIZE` for a zero count or size, `SIZE_OVERFLOW` when the byte count does not fit in `size_t`,
`ALIGNMENT_NOT_POWER_OF_TWO`, and `ARENA_CAPACITY`.

## Slot map

`nacar::memory::SlotMap<Value, GENERATION_LIMIT>` stores values in slots and gives each value a `SlotHandle`.

`SlotHandle` is `{std::uint32_t index, std::uint32_t generation}`, 8 bytes (checked by a `static_assert`). A
default-constructed handle has `index == NULL_INDEX` and `generation == 0`, and no slot uses either value.

- `insert(value)` returns `Result<SlotHandle>`. It reuses the most recently erased slot when one exists, and
  otherwise appends a slot. The constructor's `maxSlots` caps the number of slots; when it is reached and no slot
  is free, `insert` fails with `SLOT_MAP_FULL`.
- `erase(handle)` returns `true` when the handle named a live value. It destroys the value, increments the slot's
  generation, and puts the slot on the free list. Any handle that still carries the old generation is stale.
- `find(handle)` returns a pointer to the value, or `nullptr` for a stale, erased, or out-of-range handle. There is
  a `const` overload.
- `forEach(visit)` calls `visit(SlotHandle, Value&)` for each live value, in slot-index order. The `const` overload
  passes `const Value&`. Do not insert or erase inside the visitor.
- `size()` is the number of live values.

Generations start at 1. `GENERATION_LIMIT` is the highest generation a slot may reach, and it defaults to
`UNLIMITED_GENERATION` (`UINT32_MAX`). When `erase` finds a slot at the limit, the slot is retired: its value is
destroyed, but the slot is not put on the free list, so its index is never reused. Retirement stops a generation
from wrapping, so a stale handle can never match a new value. With the default limit, retirement needs about 2^32
erasures of one slot. The tests use a small limit to reach it.

Overhead. `SlotMap<Value>::overheadPerSlot()` is `sizeof(Slot) - sizeof(Value)`, the bytes a slot adds around the
value. On the 64-bit toolchains this repository builds for it is 12 bytes for `int` and 16 bytes for `std::uint64_t`,
and the tests check those figures.

## SPSC channel

`nacar::memory::SpscChannel<Element>` is a bounded single-producer, single-consumer queue. Only one thread may call
`tryPush` and only one thread may call `tryPop`. The two threads may run at the same time.

- `SpscChannel<Element>::create(capacity)` returns `Result<std::unique_ptr<SpscChannel>>`. The capacity must be a
  power of two (`CHANNEL_CAPACITY` otherwise), and it is the number of elements the channel holds.
- `tryPush(element)` returns `false` and leaves `element` untouched when the channel is full. It forwards the argument,
  so a move-only element (for example `std::unique_ptr`) is moved in only when the push succeeds.
- `tryPop()` returns `std::optional<Element>`, empty when the channel is empty.
- `capacity()` returns the capacity.

Memory order. The producer stores the tail with `release` after it writes the cell, and the consumer loads it with
`acquire` before it reads the cell. The consumer stores the head with `release` after it takes the element, and the
producer loads it with `acquire` before it reuses the cell. Each side caches the opposite index and reloads it only
when its cache says the channel is full or empty, so the common path does not read the other thread's cache line.

Layout. The channel state sits in three groups, each on its own 128-byte block (`CACHE_PADDING_BYTES`). The first
group is read by both threads and written by neither after construction: `mask_` and the cell vector. The second is
written only by the consumer: `head_` with its cached `cachedTail_`. The third is written only by the producer: `tail_`
with its cached `cachedHead_`. A write to one written group therefore never invalidates the block the other side
writes. The size is 128 bytes, not 64, following the crossbeam-utils documentation of `CachePadded`
(https://docs.rs/crossbeam-utils/latest/crossbeam_utils/struct.CachePadded.html): on modern Intel architectures the
spatial prefetcher pulls pairs of 64-byte cache lines at a time, so the crate "pessimistically assume[s] that cache
lines are 128 bytes long" on x86-64, aarch64 and powerpc64. The same page says that the value is "just a reasonable
guess" and "is not guaranteed to match the actual cache line length", so it is a choice for these targets, not a
property of every CPU. The repository's presets are x86-64; a test checks `alignof` and the size of the channel.

The channel never blocks and does not wake a waiting thread. A caller that needs to wait spins or yields around
`tryPush` or `tryPop`. Wake-up is out of scope for this module.

## Frame arenas

`nacar::memory::FrameArenas` keeps two arenas (`FRAME_ARENA_COUNT`) and passes them between a producer and a consumer
with two SPSC channels of capacity 2. A frame is one arena's content.

1. The producer calls `beginFrame()`. It takes a free arena index from the free channel, resets that arena, and
   returns the index. It then fills the arena through `arena(index)`.
2. The producer calls `publishFrame()`. The open frame goes to the consumer's channel.
3. The consumer calls `takeFrame()`. It returns the next published index, or an empty `optional`, and it reads the
   arena through `arena(index)`.
4. The consumer calls `releaseFrame(index)` when it no longer reads the arena. The index returns to the free channel.

While the consumer holds an arena, the producer cannot take it, so the producer never resets memory the consumer
reads. With two arenas, the producer can fill one frame while the consumer reads the other.

Errors: `FRAME_OPEN` when `beginFrame` is called before `publishFrame`, `FRAME_NOT_OPEN` when `publishFrame` has no
open frame, `FRAME_BUSY` when no arena is free (the consumer holds both, or has not released one yet), and
`FRAME_NOT_HELD` when `releaseFrame` gets an index the consumer does not hold. `FRAME_QUEUE_FULL` is defensive: a
correct sequence of calls cannot fill a channel of capacity 2.

Holding. The consumer records the indices that `takeFrame` returns (`held_`, state that only the consumer touches, so
it needs no atomics). `releaseFrame(index)` fails with `FRAME_NOT_HELD` for an index it does not hold: one it never
took, one it already released, or one outside `[0, FRAME_ARENA_COUNT)`. A failed release pushes nothing to the
producer, so the producer cannot reset an arena the consumer still reads. An index outside `[0, FRAME_ARENA_COUNT)`
passed to `arena()` aborts: the accessor uses `std::array::at`, and with `-fno-exceptions` the standard library
reports the error by aborting, not by throwing.

## Error catalog

| Code | Raised by |
| --- | --- |
| `memory.zero-size` | `Arena::allocate`, `Arena::allocateBytes` |
| `memory.size-overflow` | `Arena::allocate`, `Arena::allocateBytes` |
| `memory.alignment-not-power-of-two` | `Arena::allocateBytes` (`allocate` uses `alignof(Value)`, always a power of two) |
| `memory.arena-capacity` | `Arena::allocate`, `Arena::allocateBytes` (the `maxBytes` budget is exhausted) |
| `memory.slot-map-full` | `SlotMap::insert` |
| `memory.channel-capacity` | `SpscChannel::create` |
| `memory.frame-open` | `FrameArenas::beginFrame` |
| `memory.frame-not-open` | `FrameArenas::publishFrame` |
| `memory.frame-busy` | `FrameArenas::beginFrame` |
| `memory.frame-not-held` | `FrameArenas::releaseFrame` |
| `memory.frame-queue-full` | `FrameArenas::publishFrame`, `FrameArenas::releaseFrame`, `FrameArenas::create` (defensive) |

## Not in this module

Blocking or waiting on a channel, multi-producer or multi-consumer queues, returning memory from an arena before a
reset, running destructors of arena values, and a public header under `include/nacar/`.
