// i960_jit.cpp: the main processor's program (Intel i960KB) turned into ARM code while the game runs, piece by piece, as it is first come to: a program built with
// this holds no code of the game's. Takes the place of what tools/m2recomp writes beforehand (gen::run, gen::has_code). What an instruction does is that tool's text
// (alphanu1's daytona-arcade-recomp, after MAME's i960; BSD-3-Clause). General Model 2 board code: knows no game.
//
// A piece starts where something jumps to and goes on past conditional branches to the first place that cannot be passed. In a piece r4 is the i960's register file,
// r5 the table of plain memory, r6 how many instructions there are until the next event (Lockstep), r8 the condition code (AC's bits 0-2), and r7, r9-r11 hold the
// i960 registers in use, written back before anything leaves the piece. r0-r3, ip and lr hold nothing from one instruction to the next.
#include <algorithm>
#include <array>
#include <deque>
#include <exception>
#include <fstream>
#include <functional>
#include <memory>
#include <set>
#include <sstream>
#include <vector>
#define private public
#include "runtime/m2_board.h"
#include "runtime/lockstep.h"
#undef private
#include "runtime/gen_support.h"
#include "i960/decode.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/mman.h>

namespace {
using u32 = uint32_t; using u64 = uint64_t; using i960::Insn; using i960::Format; using i960::EaMode;
constexpr u32 TOP = 0x240000, ROOM = 12u << 20;             // where code can be: the program ROM and its mirror at 0x220000
constexpr int LONGEST = 96;                                 // instructions in a piece

struct { int32_t left; u32 cc; u64 base; rt::Cpu *c; rt::Lockstep *ls; rt::M2Board *m; std::exception_ptr err; } J;
u32 *buf, *out, *lim, **tab, *pg;
#ifdef I960_JIT_TEST
std::set<u32> leaders;                                      // the blocks of the code written beforehand: with the same blocks every event falls on the same instruction
bool exact;
#endif

// --- the ARM's instructions
enum { AND, EOR, SUB, RSB, ADD, ADC, SBC, RSC, TST, TEQ, CMP, CMN, ORR, MOV, BIC, MVN };
enum { EQ, NE, CS, CC, MI, PL, VS, VC, HI, LS, GE, LT, GT, LE, AL };
enum { LSL, LSR, ASR, ROR };
constexpr int CP = 4, PG = 5, LEFT = 6, CCR = 8, IP = 12, SP = 13, LR = 14;
u32 cond_ = AL;
void E(u32 x) { *out++ = cond_ << 28 | x; }
struct If { If(int cc) { cond_ = u32(cc); } ~If() { cond_ = AL; } };
int enc(u32 v) { for (int i = 0; i < 16; i++) { u32 x = i ? (v << (2 * i)) | (v >> (32 - 2 * i)) : v; if (x < 256) return i << 8 | int(x); } return -1; }
void R3(int op, int s, int d, int n, int m) { E(u32(op) << 21 | u32(s) << 20 | u32(n) << 16 | u32(d) << 12 | u32(m)); }
void RS(int op, int s, int d, int n, int m, int sh, int by) { E(u32(op) << 21 | u32(s) << 20 | u32(n) << 16 | u32(d) << 12 | u32(by) << 7 | u32(sh) << 5 | u32(m)); }
void RI(int op, int s, int d, int n, u32 v) { if (enc(v) < 0) { std::fprintf(stderr, "jit: %x does not fit\n", v); std::abort(); } E(0x02000000u | u32(op) << 21 | u32(s) << 20 | u32(n) << 16 | u32(d) << 12 | u32(enc(v))); }
void RR(int d, int m, int sh, int by) { E(0x01A00010u | u32(d) << 12 | u32(by) << 8 | u32(sh) << 5 | u32(m)); }
void movr(int d, int m) { if (d != m) R3(MOV, 0, d, 0, m); }
void movi(int d, u32 v) {
    if (enc(v) >= 0) RI(MOV, 0, d, 0, v);
    else if (enc(~v) >= 0) RI(MVN, 0, d, 0, ~v);
    else { E(0x03000000u | (v & 0xF000) << 4 | u32(d) << 12 | (v & 0xFFF)); if (v >> 16) E(0x03400000u | (v >> 12 & 0xF0000) | u32(d) << 12 | (v >> 16 & 0xFFF)); }
}
void addi(int d, int n, u32 v) {                            // d = n + v (d may be n; not ip)
    if (!v) movr(d, n); else if (enc(v) >= 0) RI(ADD, 0, d, n, v); else if (enc(0u - v) >= 0) RI(SUB, 0, d, n, 0u - v); else { movi(IP, v); R3(ADD, 0, d, n, IP); }
}
void ldst(u32 op, int d, int n, int off) { E(op | (off >= 0 ? 1u << 23 : 0) | u32(n) << 16 | u32(d) << 12 | u32(off < 0 ? -off : off)); }
void ldr(int d, int n, int off) { ldst(0x05100000u, d, n, off); }
void str(int d, int n, int off) { ldst(0x05000000u, d, n, off); }
u32 rel(const u32 *at, const u32 *to) { return u32(to - at - 2) & 0xFFFFFF; }
void b(const u32 *to) { E(0x0A000000u | rel(out, to)); }
void bl(const u32 *to) { E(0x0B000000u | rel(out, to)); }
void aim(u32 *at, const u32 *to) { *at = (*at & 0xFF000000u) | rel(at, to); }
void push(u32 l) { E(0x092D0000u | l); }
void pop(u32 l) { E(0x08BD0000u | l); }
void bx(int r) { E(0x012FFF10u | u32(r)); }
void blx(int r) { E(0x012FFF30u | u32(r)); }
// a value of size (1, 2, 4; -1, -2 with its sign) at [n + m]
void ldx(int size, int d, int n, int m) {
    const u32 o = u32(n) << 16 | u32(d) << 12 | u32(m);
    E(size == 4 ? 0x07900000u | o : size == 1 ? 0x07D00000u | o : size == 2 ? 0x019000B0u | o : size == -1 ? 0x019000D0u | o : 0x019000F0u | o);
}
void stx(int size, int d, int n, int m) { const u32 o = u32(n) << 16 | u32(d) << 12 | u32(m); E(size == 4 ? 0x07800000u | o : size == 1 ? 0x07C00000u | o : 0x018000B0u | o); }
void vmov_sr(int s, int r) { E(0x0E000A10u | u32(s & 1) << 7 | u32(s >> 1) << 16 | u32(r) << 12); }
void vmov_rs(int r, int s) { E(0x0E100A10u | u32(s & 1) << 7 | u32(s >> 1) << 16 | u32(r) << 12); }

// --- back into C++: the instructions run so far are counted before, the next event is asked for after
void in() { J.ls->count = J.base - int64_t(J.left); }
void back() {
    const u64 n = std::min(J.ls->next_count, J.ls->end_count), c = J.ls->count;
    int64_t d = int64_t(n - c); if (n > c && d > (1 << 30)) d = 1 << 30; if (n <= c) d = n == c ? 0 : std::max<int64_t>(-int64_t(c - n), -(1 << 30));
    if (J.err) d = 0;
    J.left = int32_t(d); J.base = c + u64(d);
}
void failed() { if (!J.err) J.err = std::current_exception(); }
template <class F> auto safe(F f) -> decltype(f()) { try { return f(); } catch (...) { failed(); return decltype(f())(); } }
void ac_in() { J.c->m_AC = (J.c->m_AC & ~7u) | J.cc; }
void ac_out() { J.cc = J.c->m_AC & 7; }
u32 *t_enter, *t_exit, *t_disp, *t_miss, *t_link, *t_ev, *t_call, *t_ret, *t_rd[5], *t_wr[5], *t_ldm, *t_stm, *t_op, *t_bad;
u32 *get(u32 pc);
u32 *go(u32 pc) { if (J.err) return t_exit; if (pc >= TOP) { J.c->m_IP = pc; J.err = std::make_exception_ptr(rt::Fatal("i960: jump out of the program")); return t_exit; } return tab[pc >> 2] != t_miss ? tab[pc >> 2] : get(pc); }

extern "C" {
u32 i9_rd1(u32 a) { in(); u32 v = safe([&] { return u32(J.c->bus->read_byte(a)); }); back(); return v; }
u32 i9_rd2(u32 a) { in(); u32 v = safe([&] { return u32(J.c->i960_read_word_unaligned(a)); }); back(); return v; }
u32 i9_rd4(u32 a) { in(); u32 v = safe([&] { return J.c->i960_read_dword_unaligned(a); }); back(); return v; }
void i9_wr1(u32 a, u32 v) { in(); safe([&] { J.c->bus->write_byte(a, uint8_t(v)); }); back(); }
void i9_wr2(u32 a, u32 v) { in(); safe([&] { J.c->i960_write_word_unaligned(a, uint16_t(v)); }); back(); }
void i9_wr4(u32 a, u32 v) { in(); safe([&] { J.c->i960_write_dword_unaligned(a, v); }); back(); }
// (MAME goes on to the next address only where the memory takes bursts)
void i9_ldm(u32 a, u32 r, u32 n) { in(); safe([&] { for (u32 i = 0; i < n; i++) { J.c->m_r[r + i] = J.c->i960_read_dword_unaligned(a); if (i + 1 < n && (J.c->bus->flags(a) & rt::Cpu::BURST)) a += 4; } }); back(); }
void i9_stm(u32 a, u32 r, u32 n) { in(); safe([&] { for (u32 i = 0; i < n; i++) { J.c->i960_write_dword_unaligned(a, J.c->m_r[r + i]); if (i + 1 < n && (J.c->bus->flags(a) & rt::Cpu::BURST)) a += 4; } }); back(); }
// an event is due before the instruction at pc: applied each at its own count, as the code written beforehand does it
u32 *i9_ev(u32 pc) {
    in(); J.c->m_IP = pc; ac_in(); rt::Lockstep &ls = *J.ls;
    bool taken = false;
    if (!J.err) safe([&] {
        const u64 now = ls.count;
        while (ls.next_count < now && ls.next_count < ls.end_count) {
            const u64 at = ls.next_count; ls.count = at; taken = ls.boundary(); ls.count = now;
            if (taken) return; if (ls.next_count == at) break;
        }
        taken = ls.boundary();
    });
    ac_out(); back();
#ifdef I960_JIT_TEST
    if (exact && !J.err && !taken && ls.finished()) { J.left = 1; J.base = ls.count + 1; return go(pc); }      // (the code written beforehand runs one block more at a picture's end)
#endif
    return J.err || ls.finished() ? t_exit : go(J.c->m_IP);
}
u32 *i9_miss(u32 pc) { return go(pc); }
u32 *i9_link(u32 *w) {                                      // w: the address jumped to, then the branch that is to go there from now on
    u32 *p = go(w[0]); u32 *site = reinterpret_cast<u32 *>(uintptr_t(w[1]));
    if (p != t_exit) { if (*site >> 24 == 0xEB) *site = 0xEA000000u; aim(site, p); __builtin___clear_cache(reinterpret_cast<char *>(site), reinterpret_cast<char *>(site + 1)); }
    return p;
}
void i9_call(u32 next, u32 to) { in(); safe([&] { J.c->m_IP = next; J.c->do_call(to, 0, J.c->m_r[1]); }); back(); }
u32 *i9_ret() { in(); ac_in(); safe([&] { J.c->do_ret(); }); ac_out(); back(); return go(J.c->m_IP); }
u32 *i9_op(u32 pc);                                         // a rare instruction, in C++: 0, or where to go on
}

u32 word(u32 a) { u32 v; if (a >= 0x220000) a -= 0x200000; const auto &p = J.m->img_.program; if (size_t(a) + 4 > p.size()) return 0; std::memcpy(&v, &p[a], 4); return v; }
Insn at(u32 pc) { return i960::decode(pc, word(pc), word(pc + 4)); }
u32 code_of(const Insn &i) { return i.fmt == Format::Reg ? i.op->code : i.word >> 24; }

u32 *i9_op(u32 pc) {
    in(); ac_in(); const Insn i = at(pc); const u32 next = pc + i.length; rt::Cpu &c = *J.c; u32 *const R = c.m_r, &AC = c.m_AC; bool jump = false;
    safe([&] {
        if (!i.op || i.fmt != Format::Reg) throw rt::Fatal("i960: no such instruction: " + i960::format_mame(i));
        const u32 t1 = i.m1 ? i.src1 : R[i.src1], t2 = i.m2 ? i.src2 : R[i.src2]; u32 &d = R[i.dst];
        auto u2f = [](u32 v) { return gen::u2f(v); };
        switch (code_of(i)) {
        case 0x59a: d = t1 >= 32 ? 0u : (int32_t(t2) < 0 ? ((t2 & ((1u << t1) - 1)) ? u32((int32_t(t2) >> t1) + 1) : u32(int32_t(t2) >> t1)) : t2 >> t1); break;
        case 0x5a2: if (!(AC & 4)) AC = (AC & ~7u) | (t1 <= t2 ? 2u : 1u); break;
        case 0x5a3: if (!(AC & 4)) AC = (AC & ~7u) | (int32_t(t1) <= int32_t(t2) ? 2u : 1u); break;
        case 0x5ac: AC &= ~7u; if ((t1 & 0xff000000) == (t2 & 0xff000000) || (t1 & 0xff0000) == (t2 & 0xff0000) || (t1 & 0xff00) == (t2 & 0xff00) || (t1 & 0xff) == (t2 & 0xff)) AC |= 2; break;
        case 0x600: if (t1 == 0xff000004u) c.m_ICR = c.bus->read_dword(t2); else c.bus->write_dword(t1, c.bus->read_dword(t2)); AC = (AC & ~7u) | 2u; break;
        case 0x602: if (t1 == 0xff000010u) { c.m_IP = next; c.send_iac(t2); jump = c.m_IP != next; } else for (u32 k = 0; k < 16; k += 4) c.bus->write_dword(t1 + k, c.bus->read_dword(t2 + k));
            AC = (AC & ~7u) | 2u; break;
        case 0x645: d = AC; AC = (AC & ~t1) | (t2 & t1); break;
        case 0x655: { const u32 was = c.m_PC; c.m_PC = (c.m_PC & ~t2) | (d & t2); d = was; c.m_IP = next; if ((was >> 16 & 31) > (c.m_PC >> 16 & 31)) c.check_pending_irqs(); jump = c.m_IP != next; break; }
        case 0x671: { const u64 b = i.m2 ? u64(i.src2) : u64(R[i.src2]) | u64(R[i.src2 + 1]) << 32; if (!t1) throw rt::Fatal("i960: ediv by 0"); d = u32(b % t1); R[i.dst + 1] = u32(b / t1); break; }
        case 0x677: d = gen::f2u(float(double(u2f(R[i.src2])) * std::pow(2.0, double(int32_t(t1))))); break;
        case 0x6c0: d = u32(int32_t(gen::round_to_int(double(u2f(R[i.src1])), AC))); break;
        case 0x708: d = t1 ? t2 % t1 : 0; break;            // (by 0: what the ARM's own library gives, never the machine's end)
        case 0x70b: d = t1 ? t2 / t1 : 0; break;
        case 0x748: d = t1 ? t1 == ~0u ? 0 : u32(int32_t(t2) % int32_t(t1)) : 0; break;
        case 0x749: { const int32_t a = int32_t(t2), n = int32_t(t1); int32_t r = !n || n == -1 ? 0 : a % n; if ((n ^ a) < 0 && r) r += n; d = u32(r); break; }
        case 0x74b: d = t1 ? t1 == ~0u ? 0u - t2 : u32(int32_t(t2) / int32_t(t1)) : 0; break;
        default: throw rt::Fatal("i960: no translation for " + i960::format_mame(i));
        }
    });
    ac_out(); back();
    if (J.err) { c.m_IP = pc; return t_exit; }
    return jump ? go(c.m_IP) : nullptr;
}

// --- the parts every piece uses
int off(const void *p) { return int(static_cast<const char *>(p) - reinterpret_cast<const char *>(J.c->m_r)); }
template <class F> u32 *thunk(F *f, int then = 0) {         // then 1: go where it says; 2: the same if it says anything
    u32 *p = out; push(1u << 3 | 1u << LR); movi(IP, u32(uintptr_t(&J))); str(LEFT, IP, 0); str(CCR, IP, 4); movi(IP, u32(uintptr_t(f))); blx(IP);
    movi(IP, u32(uintptr_t(&J))); ldr(LEFT, IP, 0); ldr(CCR, IP, 4);
    if (!then) pop(1u << 3 | 1u << 15);
    else { pop(1u << 3 | 1u << LR); if (then == 2) { RI(CMP, 1, 0, 0, 0); If c(EQ); bx(LR); } bx(0); }
    return p;
}
void begin() {
    void *m = mmap(nullptr, ROOM, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); if (m == MAP_FAILED) throw rt::Fatal("i960_jit: no memory");
    buf = out = static_cast<u32 *>(m); lim = buf + ROOM / 4 - 8192;
    tab = static_cast<u32 **>(mmap(nullptr, TOP, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0)); pg = static_cast<u32 *>(mmap(nullptr, 0x80000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    // plain memory by 64 KB: where [address + entry] is it. First half for reading, second for writing (not where the video part watches)
    auto &P = J.m->pages_;
    for (u32 g = 0; g < 0x10000; g++) {
        const auto *q = &P[size_t(g) << 4]; bool r = q[0].base && q[0].burst, w = r;
        for (int k = 0; k < 16 && r; k++) { using K = rt::M2Board::Kind; r = q[k].burst && q[k].base == q[0].base + k * 4096 && (q[k].kind == K::Rom || q[k].kind == K::Ram || q[k].kind == K::Tex); w = w && r && q[k].kind == K::Ram && rt::M2Board::plain_ram((g << 16) + u32(k) * 4096); }
        const u32 e = u32(uintptr_t(q[0].base)) - (g << 16); if (r) pg[g] = e; if (r && w) pg[0x10000 + g] = e;
    }
    t_enter = out; push(0x0FF0u | 1u << LR); RI(SUB, 0, SP, SP, 4); movi(CP, u32(uintptr_t(J.c->m_r))); movi(PG, u32(uintptr_t(pg))); movi(IP, u32(uintptr_t(&J))); ldr(LEFT, IP, 0); ldr(CCR, IP, 4); bx(0);
    t_exit = out; RI(ADD, 0, SP, SP, 4); pop(0x0FF0u | 1u << 15);
    t_rd[1] = thunk(i9_rd1); t_rd[2] = thunk(i9_rd2); t_rd[4] = thunk(i9_rd4); t_wr[1] = thunk(i9_wr1); t_wr[2] = thunk(i9_wr2); t_wr[4] = thunk(i9_wr4); t_ldm = thunk(i9_ldm); t_stm = thunk(i9_stm);
    t_ev = thunk(i9_ev, 1); t_miss = thunk(i9_miss, 1); t_op = thunk(i9_op, 2);
    t_link = out; movr(0, LR); u32 *l = thunk(i9_link, 1); (void)l;
    t_disp = out; RI(CMP, 1, 0, 0, TOP); { If c(CS); b(t_miss); } movi(IP, u32(uintptr_t(tab))); ldx(4, IP, IP, 0); bx(IP);
    // a call: r0 where it comes back to, r1 where it goes: the 16 local registers into the register cache
    { rt::Cpu &c = *J.c; const int pos = off(&c.m_rcache_pos), fr = off(c.m_rcache_frame_addr), rc = off(c.m_rcache); u32 *slow = thunk(i9_call);
      t_call = out; ldr(2, CP, pos); RI(CMP, 1, 0, 2, rt::Cpu::I960_RCACHE_SIZE); { If k(CS); b(slow); }
      push(1u << 3 | 1u << LR); str(0, CP, 8); addi(3, CP, u32(rc)); RS(ADD, 0, 3, 3, 2, LSL, 6); movr(IP, CP);
      const u32 eight = 1u << 0 | 1u << 1 | 1u << 7 | 1u << 9 | 1u << 10 | 1u << 11 | 1u << LR;                      // (seven, seven, two: r2, r3 and ip are in use)
      E(0x08B00000u | u32(IP) << 16 | eight); E(0x08A00000u | 3u << 16 | eight); E(0x08B00000u | u32(IP) << 16 | eight); E(0x08A00000u | 3u << 16 | eight);
      E(0x08900000u | u32(IP) << 16 | 3u); E(0x08800000u | 3u << 16 | 3u);
      ldr(0, CP, 31 * 4); addi(3, CP, u32(fr)); RI(BIC, 0, 1, 0, 63); E(0x07800100u | 3u << 16 | 1u << 12 | 2u); RI(ADD, 0, 2, 2, 1); str(2, CP, pos);
      RI(BIC, 0, 0, 0, 7); str(0, CP, 0); ldr(1, CP, 4); RI(ADD, 0, 1, 1, 63); RI(BIC, 0, 1, 1, 63); str(1, CP, 31 * 4); RI(ADD, 0, 1, 1, 64); str(1, CP, 4); pop(1u << 3 | 1u << 15);
      u32 *rslow = thunk(i9_ret, 1);
      t_ret = out; ldr(0, CP, 0); ldr(2, CP, pos); RI(TST, 1, 0, 0, 7); { If k(NE); b(rslow); } RI(SUB, 1, 2, 2, 1); { If k(MI); b(rslow); } RI(CMP, 1, 0, 2, rt::Cpu::I960_RCACHE_SIZE); { If k(CS); b(rslow); }
      RI(BIC, 0, 0, 0, 63); str(0, CP, 31 * 4); str(2, CP, pos); addi(3, CP, u32(rc)); RS(ADD, 0, 3, 3, 2, LSL, 6); movr(IP, CP);
      E(0x08B00000u | 3u << 16 | eight); E(0x08A00000u | u32(IP) << 16 | eight); E(0x08B00000u | 3u << 16 | eight); E(0x08A00000u | u32(IP) << 16 | eight); E(0x08900000u | 3u << 16 | 3u); E(0x08800000u | u32(IP) << 16 | 3u);
      ldr(0, CP, 8); b(t_disp); }
    for (u32 i = 0; i < TOP / 4; i++) tab[i] = t_miss;
    __builtin___clear_cache(reinterpret_cast<char *>(buf), reinterpret_cast<char *>(out));
}

// --- a piece
struct Slot { int g = -1; bool dirty = false; u32 age = 0; };
constexpr int HOST[4] = {7, 9, 10, 11};
enum Fl { NONE, UNS, SGN, BIT };                            // what the ARM's flags say that r8 does not hold yet
struct Piece {
    Slot s[4]; u32 age = 0; int pend = 0; Fl fl = NONE; int bitcc = NE; bool dead = false; u32 head = 0; u32 *start = nullptr;
    struct Late { u32 *from, *to; int kind, size, d, a, v; u32 x, n; }; std::vector<Late> late;
    int host(const Slot &q) const { return HOST[&q - s]; }
    void put(Slot &q) { if (q.dirty) str(host(q), CP, q.g * 4), q.dirty = false; }
    Slot &slot(int g) { Slot *o = s; for (auto &q : s) { if (q.g == g) return q.age = ++age, q; if (q.age < o->age) o = &q; } put(*o); o->g = -1; o->age = ++age; return *o; }
    int use(int g) { g &= 31; Slot &q = slot(g); if (q.g != g) ldr(host(q), CP, g * 4), q.g = g; return host(q); }
    int def(int g) { g &= 31; Slot &q = slot(g); q.g = g; q.dirty = true; return host(q); }
    void flush() { for (auto &q : s) put(q); }
    void drop() { flush(); for (auto &q : s) q.g = -1, q.age = 0; }
    void drop(int g, int n) { for (auto &q : s) if (q.g >= g && q.g < g + n) q.g = -1, q.dirty = false, q.age = 0; }
    void settle() { for (; pend > 0; pend -= 255) RI(SUB, 0, LEFT, LEFT, u32(std::min(pend, 255))); pend = 0; }
    static bool sets_cc(const Insn &i) { if (!i.op) return false; const u32 c = code_of(i); if (i.fmt == Format::Cobr) return c >= 0x30; return i.fmt == Format::Reg && (c == 0x5a0 || c == 0x5a1 || (c >= 0x5a4 && c <= 0x5a7) || c == 0x5ae || c == 0x685); }
    static bool leaves_cc(const Insn &i) {                  // neither reads nor sets it, and goes on behind it
        if (!i.op) return false; const u32 c = code_of(i); if (i.fmt == Format::Mem) return !(c >= 0x84 && c <= 0x86);
        return i.fmt == Format::Reg && ((c >= 0x580 && c <= 0x59e && c != 0x58f) || c == 0x5cc || c == 0x5dc || c == 0x5ec || c == 0x5fc || c == 0x670 || c == 0x674 || c == 0x6c2 || (c >= 0x701 && c != 0x78e));
    }
    static bool cc_dead(u32 pc) {                           // set again before anything looks at it?
#ifdef I960_JIT_TEST
        if (exact) return false;
#endif
        for (int k = 0; k < 12; k++) { const Insn i = at(pc); if (sets_cc(i)) return true; if (!leaves_cc(i)) return false; pc += i.length; } return false;
    }
    void hold() {                                           // the condition code from the flags into r8 (the flags stay)
        if (fl == NONE) return;
        if (!dead) { if (fl == BIT) { RI(MOV, 0, CCR, 0, 0); If c(bitcc); RI(MOV, 0, CCR, 0, 2); }
        else { RI(MOV, 0, CCR, 0, 1); { If c(EQ); RI(MOV, 0, CCR, 0, 2); } If c(fl == UNS ? CC : LT); RI(MOV, 0, CCR, 0, 4); } }
        fl = NONE;
    }
    void leave(u32 to) { u32 *site = out; bl(t_link); *out++ = to; *out++ = u32(uintptr_t(site)); aim_or(site, to, AL); }
    // the branch at site goes to a piece that is there already, or first to the words behind it
    void aim_or(u32 *site, u32 to, int cc) { if (to < TOP && tab[to >> 2] != t_miss) *site = u32(cc) << 28 | 0x0A000000u | rel(site, tab[to >> 2]); }
    void branch(int cc, u32 to, bool spin, int n) {         // flags as they are; everything is written back
        if (cc == AL) { leave(to); return; }
        late.push_back({out, nullptr, spin ? 4 : 3, 0, 0, 0, 0, to, u32(n)}); If c(cc); E(0x0A000000u);
    }
    // the address into r0, or the register that holds it; known: its value is known now
    bool ea(const Insn &i, u32 &k) const { if (i.ea == EaMode::Offset) k = i.offset; else if (i.ea == EaMode::Disp) k = i.disp; else if (i.ea == EaMode::IpDisp) k = i.addr + 8 + i.disp; else return false; return true; }
    int address(const Insn &i) {
        u32 k; if (ea(i, k)) { movi(0, k); return 0; }
        auto scaled = [&](int d, int n) { const int x = use(i.index); if (n < 0) RS(MOV, 0, d, 0, x, LSL, i.scale); else RS(ADD, 0, d, n, x, LSL, i.scale); };
        switch (i.ea) {
        case EaMode::Abase: return use(i.src2);
        case EaMode::AbaseOffset: if (!i.offset) return use(i.src2); addi(0, use(i.src2), i.offset); return 0;
        case EaMode::AbaseDisp: addi(0, use(i.src2), i.disp); return 0;
        case EaMode::AbaseIndex: { const int a = use(i.src2); scaled(0, a); return 0; }
        case EaMode::IndexDisp: scaled(0, -1); addi(0, 0, i.disp); return 0;
        case EaMode::AbaseIndexDisp: { const int a = use(i.src2); scaled(0, a); addi(0, 0, i.disp); return 0; }
        default: throw rt::Fatal("i960: address of a kind there is not");
        }
    }
    static u32 plain(u32 a, bool wr, int bytes) { const u32 e = pg[(a >> 16) + (wr ? 0x10000 : 0)]; return e && ((a + u32(bytes) - 1) >> 16) == a >> 16 ? e + a : 0; }
    void look(int a, bool wr) { RS(MOV, 0, 1, 0, a, LSR, 16); if (wr) RI(ORR, 0, 1, 1, 0x10000); E(0x07900100u | u32(PG) << 16 | 1u << 12 | 1u); RI(CMP, 1, 0, 1, 0); }
    void load(const Insn &i, int size) {
        u32 k, h; if (ea(i, k) && (h = plain(k, false, 4))) { const int d = def(i.src1); movi(1, h); if (size == 4) ldr(d, 1, 0); else movi(2, 0), ldx(size, d, 1, 2); return; }
        const int a = address(i), d = def(i.src1); look(a, false); late.push_back({out, nullptr, 0, size, d, a, 0, 0, 0}); { If c(EQ); E(0x0A000000u); } ldx(size, d, 1, a); late.back().to = out;
    }
    void store(const Insn &i, int size) {
        const int v = use(i.src1); u32 k, h; if (ea(i, k) && (h = plain(k, true, 4))) { movi(1, h); if (size == 4) str(v, 1, 0); else movi(2, 0), stx(size, v, 1, 2); return; }
        const int a = address(i); look(a, true); late.push_back({out, nullptr, 1, size, 0, a, v, 0, 0}); { If c(EQ); E(0x0A000000u); } stx(size, v, 1, a); late.back().to = out;
    }
    void many(const Insn &i, int n, bool wr) {              // 2 to 4 words: by way of the register file
        const int base = i.src1 & (n == 2 ? 0x1e : 0x1c), a = address(i); if (wr) { for (auto &q : s) if (q.g >= base && q.g < base + n) put(q); }
        look(a, wr); late.push_back({out, nullptr, 2, wr, 0, a, 0, u32(base), u32(n)}); { If c(EQ); E(0x0A000000u); } R3(ADD, 0, 1, 1, a);
        static const int T[4] = {0, 2, 3, IP};
        for (int k = 0; k < n; k++) if (wr) ldr(T[k], CP, (base + k) * 4); else ldr(T[k], 1, k * 4);
        for (int k = 0; k < n; k++) if (wr) str(T[k], 1, k * 4); else str(T[k], CP, (base + k) * 4);
        late.back().to = out; if (!wr) drop(base, n);
    }
    int s1(const Insn &i, int tmp) { if (!i.m1) return use(i.src1); movi(tmp, i.src1); return tmp; }
    int s2(const Insn &i, int tmp) { if (!i.m2) return use(i.src2); movi(tmp, i.src2); return tmp; }
    void alu(int op, const Insn &i) {                       // d = t2 op t1
        const int n = s2(i, 0); if (i.m1) { const int d = def(i.dst); RI(op, 0, d, n, i.src1); } else { const int m = use(i.src1), d = def(i.dst); R3(op, 0, d, n, m); }
    }
    int bit(const Insn &i) { const int x = use(i.src1); RI(AND, 0, 1, x, 31); RI(MOV, 0, 2, 0, 1); RR(1, 2, LSL, 1); return 1; }
    void bitop(int op, const Insn &i) { const int n = s2(i, 0); if (i.m1) { const int d = def(i.dst); RI(op, 0, d, n, 1u << (i.src1 & 31)); } else { const int m = bit(i), d = def(i.dst); R3(op, 0, d, n, m); } }
    void compare(bool m1, int r1, int r2lit, int r2, bool sgn) { int a; if (m1) movi(1, u32(r1)), a = 1; else a = use(r1); if (r2lit >= 0) RI(CMP, 1, 0, a, u32(r2lit)); else R3(CMP, 1, 0, a, use(r2)); fl = sgn ? SGN : UNS; }
    void testbit(const Insn &i, int cc) { const int n = i.fmt == Format::Reg ? s2(i, 0) : use(i.src2); if (i.m1) RI(TST, 1, 0, n, 1u << (i.src1 & 31)); else { const int m = bit(i); R3(TST, 1, 0, n, m); } fl = BIT; bitcc = cc; }
    static int cc_for(Fl f, u32 mask) { static const int U[8] = {AL, HI, EQ, CS, CC, NE, LS, AL}, S[8] = {AL, GT, EQ, GE, LT, NE, LE, AL}; return f == SGN ? S[mask] : U[mask]; }
    void op(u32 pc) { drop(); movi(0, pc); bl(t_op); }      // (settle: not needed, the count is a block's start as before)
    bool one(const Insn &i, bool spin);
    void rest();
};

// true: the piece goes on behind it
bool Piece::one(const Insn &i, bool spin) {
    const u32 pc = i.addr, next = pc + i.length; if (!i.op) { settle(); op(pc); leave(next); return false; }
    const u32 c = code_of(i), to = i.target; ++pend;
    switch (i.fmt) {
    case Format::Ctrl:
        if (c == 0x08) { hold(); flush(); settle(); leave(to); return false; }
        if (c == 0x09) { hold(); drop(); settle(); movi(0, next); movi(1, to); bl(t_call); leave(to); return false; }
        if (c == 0x0a) { hold(); drop(); settle(); b(t_ret); return false; }
        if (c == 0x0b) { hold(); movi(def(30), next); flush(); settle(); leave(to); return false; }
        if (c >= 0x10 && c <= 0x17) {
            const u32 m = c & 7, t = m ? to & ~3u : to; const int n = pend; flush(); settle();
            if (fl == UNS || fl == SGN) { const Fl f = fl; const bool d = cc_dead(next) && cc_dead(t); dead = d; hold(); dead = false; if (m == 7) { leave(t); return false; } if (m) branch(cc_for(f, m), t, spin && t == head, n); }
            else { hold(); RI(TST, 1, 0, CCR, m ? m : 7); branch(m ? NE : EQ, t, spin && t == head, n); }
            return true;
        }
        break;
    case Format::Cobr: {
        if (c >= 0x20 && c <= 0x27) { hold(); const u32 m = c & 7; const int d = def(i.src1); RI(TST, 1, 0, CCR, m ? m : 7); RI(MOV, 0, d, 0, 0); If k(m ? NE : EQ); RI(MOV, 0, d, 0, 1); return true; }
        const int n = pend; u32 t = to; int cc;
        if (c == 0x30 || c == 0x37) { fl = NONE; testbit(i, c == 0x37 ? NE : EQ); cc = bitcc; }
        else if ((c >= 0x31 && c <= 0x36) || (c >= 0x39 && c <= 0x3e)) { fl = NONE; compare(i.m1, i.src1, -1, i.src2, c >= 0x39); t = to & ~3u; cc = cc_for(fl, c & 7); }
        else break;
        flush(); settle(); dead = cc_dead(next) && cc_dead(t); hold(); dead = false; branch(cc, t, spin && t == head, n); return true;
    }
    case Format::Mem:
        if (c != 0x8c) hold();                              // (a look into memory uses the flags)
        switch (c) {
        case 0x80: load(i, 1); return true; case 0x88: load(i, 2); return true; case 0x90: load(i, 4); return true; case 0xc0: load(i, -1); return true; case 0xc8: load(i, -2); return true;
        case 0x82: case 0xc2: store(i, 1); return true; case 0x8a: case 0xca: store(i, 2); return true; case 0x92: store(i, 4); return true;
        case 0x98: many(i, 2, false); return true; case 0xa0: many(i, 3, false); return true; case 0xb0: many(i, 4, false); return true;
        case 0x9a: many(i, 2, true); return true; case 0xa2: many(i, 3, true); return true; case 0xb2: many(i, 4, true); return true;
        case 0x8c: { u32 k; if (ea(i, k)) movi(def(i.src1), k); else { const int a = address(i); movr(def(i.src1), a); } return true; }
        case 0x84: { movr(0, address(i)); flush(); settle(); b(t_disp); return false; }
        case 0x85: { movr(0, address(i)); movi(def(i.src1), next); flush(); settle(); b(t_disp); return false; }
        case 0x86: { const int a = address(i); movr(1, a); push(1u << 1 | 1u << 3); drop(); settle(); movi(0, next); bl(t_call); pop(1u << 0 | 1u << 3); b(t_disp); return false; }
        }
        break;
    case Format::Reg:
        switch (c) {
        case 0x580: bitop(EOR, i); return true; case 0x583: bitop(ORR, i); return true; case 0x58c: bitop(BIC, i); return true;
        case 0x581: alu(AND, i); return true; case 0x582: alu(BIC, i); return true; case 0x586: alu(EOR, i); return true; case 0x587: alu(ORR, i); return true;
        case 0x590: case 0x591: alu(ADD, i); return true; case 0x592: case 0x593: alu(SUB, i); return true;
        case 0x584: { const int n = s1(i, 1), m = s2(i, 0); R3(BIC, 0, def(i.dst), n, m); return true; }
        case 0x588: case 0x589: case 0x58e: { const int n = s2(i, 0), m = s1(i, 1), d = def(i.dst); R3(c == 0x588 ? ORR : c == 0x589 ? EOR : AND, 0, d, n, m); R3(MVN, 0, d, 0, d); return true; }
        case 0x58a: { const int m = s1(i, 1); R3(MVN, 0, def(i.dst), 0, m); return true; }
        case 0x58b: { const int n = s2(i, 0), m = s1(i, 1); R3(MVN, 0, 1, 0, m); R3(ORR, 0, def(i.dst), n, 1); return true; }
        case 0x58d: { const int n = s1(i, 1), m = s2(i, 0); R3(MVN, 0, 0, 0, m); R3(ORR, 0, def(i.dst), n, 0); return true; }
        case 0x58f: { hold(); const int n = s2(i, 0); int m; if (i.m1) movi(1, 1u << (i.src1 & 31)), m = 1; else m = bit(i); const int d = def(i.dst); RI(TST, 1, 0, CCR, 2); { If k(NE); R3(ORR, 0, d, n, m); } If k(EQ); R3(BIC, 0, d, n, m); return true; }
        case 0x598: case 0x59c: case 0x59e: case 0x59b: case 0x59a: {
            const int sh = c == 0x598 ? LSR : c == 0x59b || c == 0x59a ? ASR : LSL;
            if (i.m1) { const int by = i.src1, m = s2(i, 0);
                if (c == 0x59a && by) { RS(MOV, 0, 1, 0, m, ASR, 31); RS(ADD, 0, 1, m, 1, LSR, 32 - by); RS(MOV, 0, def(i.dst), 0, 1, ASR, by); }
                else { const int d = def(i.dst); if (by) RS(MOV, 0, d, 0, m, sh, by); else movr(d, m); } return true; }
            if (c == 0x59a) break;
            hold(); const int x = use(i.src1), m = s2(i, 0); RI(CMP, 1, 0, x, 32);
            if (sh == ASR) { movr(1, x); { If k(CS); RI(MOV, 0, 1, 0, 31); } RR(def(i.dst), m, ASR, 1); } else { RR(1, m, sh, x); { If k(CS); RI(MOV, 0, 1, 0, 0); } movr(def(i.dst), 1); }
            return true; }
        case 0x59d: { if (i.m1) { const int m = s2(i, 0), by = (32 - i.src1) & 31, d = def(i.dst); if (by) RS(MOV, 0, d, 0, m, ROR, by); else movr(d, m); }
            else { const int x = use(i.src1), m = s2(i, 0); RI(RSB, 0, 1, x, 32); RI(AND, 0, 1, 1, 31); RR(def(i.dst), m, ROR, 1); } return true; }
        case 0x5a0: case 0x5a1: fl = NONE; compare(i.m1, i.src1, i.m2 ? i.src2 : -1, i.src2, c & 1); dead = cc_dead(next); if (dead) fl = NONE, dead = false; return true;
        case 0x5a4: case 0x5a5: case 0x5a6: case 0x5a7: { fl = NONE; compare(i.m1, i.src1, i.m2 ? i.src2 : -1, i.src2, c & 1); hold(); const int n = s2(i, 0); RI(c < 0x5a6 ? ADD : SUB, 0, def(i.dst), n, 1); return true; }
        case 0x5ae: fl = NONE; testbit(i, NE); return true;
        case 0x5cc: { if (i.m1) movi(def(i.dst), i.src1); else { const int m = use(i.src1); movr(def(i.dst), m); } return true; }
        case 0x5dc: case 0x5ec: case 0x5fc: { const int n = c == 0x5dc ? 2 : c == 0x5ec ? 3 : 4, d = i.dst & (n == 2 ? 0x1e : 0x1c);
            if (i.m1) for (int k = 0; k < n; k++) movi(def(d + k), i.src1); else { for (int k = 0; k < n; k++) movr(k, use(i.src1 + k)); for (int k = 0; k < n; k++) movr(def(d + k), k); } return true; }
        case 0x670: { const int n = s1(i, 1), m = s2(i, 0); E(0x00800090u | 3u << 16 | 2u << 12 | u32(m) << 8 | u32(n)); movr(def(i.dst), 2); movr(def(i.dst + 1), 3); return true; }
        case 0x701: case 0x741: { const int n = s1(i, 1), m = s2(i, 0); E(0x00000090u | u32(def(i.dst)) << 16 | u32(m) << 8 | u32(n)); return true; }
        case 0x674: { const int n = s1(i, 1); vmov_sr(0, n); E(0x0EB80AC0u); vmov_rs(def(i.dst), 0); return true; }                                      // vcvt.f32.s32 s0, s0
        case 0x6c2: { const int n = use(i.src1); vmov_sr(0, n); E(0x0EBD0AC0u); vmov_rs(def(i.dst), 0); return true; }                                  // vcvt.s32.f32 s0, s0
        case 0x78d: case 0x78f: { vmov_sr(0, use(i.src2)); vmov_sr(1, use(i.src1)); E(c == 0x78f ? 0x0E300A20u : 0x0E300A60u); vmov_rs(def(i.dst), 0); return true; }   // s0 = s0 +- s1
        case 0x685: { fl = NONE; vmov_sr(0, use(i.src1)); vmov_sr(1, use(i.src2)); E(0x0EB40A60u); E(0x0EF1FA10u); RI(MOV, 0, CCR, 0, 0);
            { If k(MI); RI(MOV, 0, CCR, 0, 4); } { If k(EQ); RI(MOV, 0, CCR, 0, 2); } If k(GT); RI(MOV, 0, CCR, 0, 1); return true; }
        }
        break;
    default: break;
    }
    hold(); if (c == 0x602 || c == 0x655) settle();         // (these can lead elsewhere)
    op(pc); return true;
}
void Piece::rest() {                                        // what is seldom gone through, behind the piece
    for (size_t k = 0; k < late.size(); k++) {
        const Late q = late[k]; aim(q.from, out);
        if (q.kind == 0) { movr(0, q.a); bl(t_rd[q.size < 0 ? -q.size : q.size]); if (q.size < 0) E((q.size == -1 ? 0x06AF0070u : 0x06BF0070u) | u32(q.d) << 12); else movr(q.d, 0); b(q.to); }
        else if (q.kind == 1) { if (q.a) movr(0, q.a); movr(1, q.v); bl(t_wr[q.size]); b(q.to); }
        else if (q.kind == 2) { movr(0, q.a); movi(1, q.x); movi(2, q.n); bl(q.size ? t_stm : t_ldm); b(q.to); }
        else if (q.kind == 4) {                             // a loop that only waits: nothing can change before the next event, so its passes are only counted
            u32 *l = out; RI(CMP, 1, 0, LEFT, 0); { If c(GT); RI(SUB, 0, LEFT, LEFT, q.n); } { If c(GT); b(l); } b(start); }
        else { if (q.x < TOP && tab[q.x >> 2] != t_miss) { aim(q.from, tab[q.x >> 2]); continue; }
            bl(t_link); *out++ = q.x; *out++ = u32(uintptr_t(q.from)); }
    }
}
// does the piece at pc come back to itself with nothing done but looking at memory that only an event changes?
bool waits(u32 pc) {
    u32 wrote = 0, had = 0; const u32 h = pc;
    for (int k = 0; k < 8; k++) {
        const Insn i = at(pc); if (!i.op) return false; const u32 c = code_of(i); auto rd = [&](int r) { if (!(wrote >> r & 1)) had |= 1u << r; };
        if (i.fmt == Format::Cobr && c >= 0x30) { if (!i.m1) rd(i.src1); rd(i.src2); return (i.target & ~3u) == h && !(wrote & had); }
        if (i.fmt == Format::Ctrl && c >= 0x11 && c <= 0x16) return (i.target & ~3u) == h && !(wrote & had);
        if (i.fmt == Format::Mem && (c == 0x80 || c == 0x88 || c == 0x90 || c == 0xc0 || c == 0xc8)) { u32 a; Piece p; if (!p.ea(i, a) || !Piece::plain(a, true, 4)) return false; wrote |= 1u << i.src1; }
        else if (i.fmt == Format::Reg && (c == 0x5a0 || c == 0x5a1 || c == 0x5ae)) { if (!i.m1) rd(i.src1); if (!i.m2) rd(i.src2); }
        else if (i.fmt == Format::Reg && c >= 0x580 && c <= 0x593 && c != 0x58f) { if (!i.m1) rd(i.src1); if (!i.m2) rd(i.src2); wrote |= 1u << i.dst; }
        else return false;
        pc += i.length;
    }
    return false;
}
unsigned long n_pieces, n_insns;
u32 *get(u32 pc) {
    if (tab[pc >> 2] != t_miss) return tab[pc >> 2];
    if (out > lim) { std::fprintf(stderr, "i960_jit: the room is full, everything is made anew\n"); std::abort(); }
    u32 *const p = out; Piece P; P.head = pc; P.start = p; tab[pc >> 2] = p; ++n_pieces;
    RI(CMP, 1, 0, LEFT, 0); u32 *due = out; { If c(LE); E(0x0A000000u); }
    const bool spin = waits(pc); u32 a = pc; bool on = true;
    for (int k = 0; on; k++) {
        const Insn i = at(a); 
        if (k && (k >= LONGEST
#ifdef I960_JIT_TEST
            || (exact && leaders.count(a))
#endif
            )) { P.hold(); P.flush(); P.settle(); P.leave(a); break; }
        on = P.one(i, spin); a += i.length; ++n_insns;
    }
    aim(due, out); movi(0, pc); b(t_ev); P.rest();
    __builtin___clear_cache(reinterpret_cast<char *>(p), reinterpret_cast<char *>(out));
    return p;
}
} // namespace

namespace gen {
bool has_code(u32 a) { return a < TOP && !(a & 3); }
u64 native_instructions() { return n_insns; }
void run(Env &e) {
    J.c = &e.c; J.ls = &e.ls; J.m = static_cast<rt::M2Board *>(e.c.bus);
    if (!buf) {
#ifdef I960_JIT_TEST
        if (const char *f = std::getenv("I960_LEADERS")) { std::ifstream s(f); u32 a; while (s >> std::hex >> a) leaders.insert(a); exact = !leaders.empty(); }
#endif
        begin();
    }
    if (e.ls.finished()) return;
    ac_out(); back(); u32 *p = go(e.c.m_IP); if (p != t_exit) reinterpret_cast<void (*)(u32 *)>(t_enter)(p);
    if (J.err) { auto x = J.err; J.err = nullptr; std::rethrow_exception(x); }
}
} // namespace gen
extern "C" void i960_jit_stats(unsigned long *p) { p[0] = n_pieces; p[1] = n_insns; p[2] = size_t(out - buf) * 4; }
