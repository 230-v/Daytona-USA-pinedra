// state.cpp: the engine's memory (see state.h); the states themselves are in parts.cpp
#include "state.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <sys/mman.h>
#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif
namespace rt::state {
static constexpr uintptr_t BASE = 0x60000000u; static constexpr size_t ROOM = 128u << 20; static constexpr uintptr_t KEPT = 0x70000000u; static uintptr_t kept_end;      // KEPT: the board's images, at the same place every time as well
static constexpr uint32_t MAGIC = 0x4d325354u;     // "M2ST"
struct Free { Free *next; };
struct Head { uint32_t magic; size_t end; Free *list[128]; };             // the block's own books, at its start
static bool open_; static std::atomic_flag busy = ATOMIC_FLAG_INIT; static thread_local bool inside, keeping;
static Head &head() { return *reinterpret_cast<Head *>(BASE); }
struct Lock { Lock() { while (busy.test_and_set(std::memory_order_acquire)) {} } ~Lock() { busy.clear(std::memory_order_release); } };
static void *map(uintptr_t at) { void *p = mmap(reinterpret_cast<void *>(at), ROOM, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE | MAP_NORESERVE, -1, 0); if (p != reinterpret_cast<void *>(at)) { std::fputs("state: the engine's block of memory is taken\n", stderr); std::abort(); } return p; }
void *keep(size_t n) { if (!kept_end) map(KEPT), kept_end = KEPT; void *p = reinterpret_cast<void *>(kept_end); kept_end += (n + 63) & ~size_t(63); return kept_end > KEPT + ROOM ? nullptr : p; }
static bool kept(const void *p) { return uintptr_t(p) - KEPT < ROOM; }
static bool ours(const void *p) { return uintptr_t(p) - BASE < ROOM; }
// sizes in steps of a quarter of their power of two; 16 bytes before each piece hold its step
static unsigned step_of(size_t n) { if (n <= 64) return unsigned((n + 15) / 16); const unsigned b = 8 * sizeof(size_t) - 1 - unsigned(__builtin_clzl(n - 1)); return 4 + (b - 6) * 4 + unsigned(((n - 1) >> (b - 2)) & 3) + 1; }
static size_t size_of(unsigned s) { if (s <= 4) return 16 * size_t(s ? s : 1); const unsigned k = s - 5, b = k / 4 + 6; return (size_t(1) << b) + (size_t(k % 4 + 1) << (b - 2)); }
static void *get(size_t n) {
    Lock l; if (!open_) { map(BASE); head().magic = MAGIC, head().end = (sizeof(Head) + 63) & ~size_t(63); open_ = true; }
    const unsigned s = step_of(n ? n : 1); Head &h = head(); if (Free *f = h.list[s]) { h.list[s] = f->next; return f; }
    const size_t z = size_of(s) + 16; if (h.end + z > ROOM) return nullptr; uint8_t *p = reinterpret_cast<uint8_t *>(BASE + h.end); h.end += z; *reinterpret_cast<uint32_t *>(p) = s; return p + 16;
}
static void give(void *p) { Lock l; const unsigned s = *reinterpret_cast<uint32_t *>(static_cast<uint8_t *>(p) - 16); static_cast<Free *>(p)->next = head().list[s]; head().list[s] = static_cast<Free *>(p); }
void keeping_on(bool on) { keeping = on; }
Inside::Inside() : was(inside) { inside = true; } Inside::~Inside() { inside = was; }
size_t used() { return head().end; }
}
static const bool big = std::getenv("BIG");      // (tests: says who asks for much)
void *operator new(size_t n) { void *p = rt::state::keeping ? rt::state::keep(n) : rt::state::inside ? rt::state::get(n) : std::malloc(n ? n : 1); if (!p || (n > (24u << 20) && big)) { std::fprintf(stderr, "%s: %zu bytes asked for from %p (here: %p)\n", p ? "much memory" : "no memory left", n, __builtin_return_address(0), reinterpret_cast<void *>(&rt::state::used)); if (!p) std::abort(); } return p; }
void *operator new[](size_t n) { return operator new(n); }
void operator delete(void *p) noexcept { if (!p) return; if (rt::state::ours(p)) rt::state::give(p); else if (!rt::state::kept(p)) std::free(p); }
void operator delete[](void *p) noexcept { operator delete(p); }
void operator delete(void *p, size_t) noexcept { operator delete(p); }
void operator delete[](void *p, size_t) noexcept { operator delete(p); }
