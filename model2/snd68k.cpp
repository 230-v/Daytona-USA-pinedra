// snd68k.cpp: the sound board's program (Motorola 68000) run from the player's own ROM: each instruction is read and worked out once, when it is first come to, and kept as a routine
// with its operands. A program built with this holds no code of the game's. Takes the place of what tools/m2sndrecomp writes beforehand; what an instruction does is that tool's text
// (alphanu1's daytona-arcade-recomp, BSD-3-Clause), one count and one look for events per instruction as there. General Model 2 board code: knows no game.
#include "runtime/snd_gen_support.h"
#include "m68k/decode.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <sys/mman.h>
#include <utility>

namespace {
using u32 = uint32_t; using m68k::Ea; using m68k::Insn; using m68k::Mode; using m68k::Op; using C = snd::Cpu68k; using Sc = snd::Sched;
struct I; using Fn = I *(*)(I &, C &, Sc &);                // gives back the next instruction; none: look for the one at c.pc
struct I { Fn f; I *nx, *br; u32 pc, next, target, imm; Ea src, dst; uint16_t mask; uint8_t size, cond, reg, preg; bool to_mem; u32 disp, bit, step; };
constexpr u32 TOP = 0xA0000, MOST = 48000;
I **tab, *pool; u32 used; const uint8_t *rom;
I *at(C &c, u32 pc);
inline I *fall(I &i, C &c) { return i.nx ? i.nx : i.nx = at(c, i.next); }
inline I *take(I &i, C &c) { return i.br ? i.br : i.br = at(c, i.target); }

inline u32 xr(C &c, const Ea &e) { const u32 r = e.xreg >= 8 ? c.a[e.xreg & 7] : c.d[e.xreg & 7]; return e.xlong ? r : u32(int32_t(int16_t(r))); }
// a memory operand's address; the register's own change happens now
template <unsigned S> inline u32 adr(C &c, const Ea &e) {
    u32 &A = c.a[e.reg]; const u32 step = S == 1 && e.reg == 7 ? 2 : S;
    switch (e.mode) {
    case Mode::Ind: return A; case Mode::PostInc: { const u32 t = A; A += step; return t; } case Mode::PreDec: return A -= step;
    case Mode::Disp: return A + u32(e.disp); case Mode::Index: return A + u32(e.disp) + xr(c, e);
    case Mode::PcIndex: return e.addr + xr(c, e); default: return e.addr;
    }
}
template <unsigned S> inline u32 rd(C &c, u32 a) { if constexpr (S == 1) return c.r8(a); else if constexpr (S == 2) return c.r16(a); else return c.r32(a); }
template <unsigned S> inline void wr(C &c, u32 a, u32 v) { if constexpr (S == 1) c.w8(a, v); else if constexpr (S == 2) c.w16(a, v); else c.w32(a, v); }
template <unsigned S> struct Opd {
    const Ea &e; u32 a = 0; Opd(C &c, const Ea &x) : e(x) { if (x.is_mem()) a = adr<S>(c, x); }
    u32 get(C &c) const { switch (e.mode) { case Mode::Dn: return c.d[e.reg] & snd::kMask<S>; case Mode::An: return c.a[e.reg] & snd::kMask<S>; case Mode::Imm: return e.imm; default: return rd<S>(c, a); } }
    void put(C &c, u32 v) const { if (e.mode == Mode::Dn) { u32 &r = c.d[e.reg]; r = (r & ~snd::kMask<S>) | (v & snd::kMask<S>); } else if (e.mode == Mode::An) c.a[e.reg] = v; else wr<S>(c, a, v); }
};
void super(C &c) { if (!(c.sys & 0x2000)) c.fatal("privilege violation"); }

template <Op O, unsigned S> I *ex(I &i, C &c, Sc &s) {
    u32 *const D = c.d, *const A = c.a; const unsigned dr = i.dst.reg;
    if constexpr (O == Op::Move) { const u32 v = snd::logic<S>(c, Opd<S>(c, i.src).get(c)); Opd<S>(c, i.dst).put(c, v); }
    else if constexpr (O == Op::Movea) { const u32 v = Opd<S>(c, i.src).get(c); A[dr] = snd::sext<S>(v); }
    else if constexpr (O == Op::Moveq) D[dr] = snd::logic<4>(c, i.src.imm);
    else if constexpr (O == Op::Lea) { const u32 a = adr<4>(c, i.src); A[dr] = a; }
    else if constexpr (O == Op::Pea) { const u32 a = adr<4>(c, i.src); c.push32(a); }
    else if constexpr (O == Op::Clr) { Opd<S> d(c, i.dst); d.put(c, snd::logic<S>(c, 0)); }
    else if constexpr (O == Op::Tst) snd::logic<S>(c, Opd<S>(c, i.src).get(c));
    else if constexpr (O == Op::Not || O == Op::Neg || O == Op::Negx) { Opd<S> d(c, i.dst); const u32 v = d.get(c); d.put(c, O == Op::Not ? snd::logic<S>(c, ~v) : O == Op::Neg ? snd::neg<S>(c, v) : snd::negx<S>(c, v)); }
    else if constexpr (O == Op::Ext) { if constexpr (S == 2) D[dr] = (D[dr] & 0xffff0000u) | snd::logic<2>(c, snd::sext<1>(D[dr])); else D[dr] = snd::logic<4>(c, snd::sext<2>(D[dr])); }
    else if constexpr (O == Op::Swap) D[dr] = snd::logic<4>(c, (D[dr] << 16) | (D[dr] >> 16));
    else if constexpr (O == Op::And || O == Op::Or || O == Op::Eor || O == Op::Add || O == Op::Sub || O == Op::Addx || O == Op::Subx) {
        const u32 v = Opd<S>(c, i.src).get(c); Opd<S> d(c, i.dst); const u32 w = d.get(c); u32 r;
        if constexpr (O == Op::And) r = snd::logic<S>(c, v & w); else if constexpr (O == Op::Or) r = snd::logic<S>(c, v | w); else if constexpr (O == Op::Eor) r = snd::logic<S>(c, v ^ w);
        else if constexpr (O == Op::Add) r = snd::add<S>(c, v, w); else if constexpr (O == Op::Sub) r = snd::sub<S>(c, v, w); else if constexpr (O == Op::Addx) r = snd::addx<S>(c, v, w); else r = snd::subx<S>(c, v, w);
        d.put(c, r);
    }
    else if constexpr (O == Op::Addq) A[dr] += i.src.imm;   // (to an address register: all of it, no flags; else it is Add)
    else if constexpr (O == Op::Subq) A[dr] -= i.src.imm;
    else if constexpr (O == Op::Adda) { const u32 v = snd::sext<S>(Opd<S>(c, i.src).get(c)); A[dr] += v; }
    else if constexpr (O == Op::Suba) { const u32 v = snd::sext<S>(Opd<S>(c, i.src).get(c)); A[dr] -= v; }
    else if constexpr (O == Op::Cmp) { const u32 v = Opd<S>(c, i.src).get(c); snd::cmp<S>(c, v, Opd<S>(c, i.dst).get(c)); }
    else if constexpr (O == Op::Cmpa) { const u32 v = snd::sext<S>(Opd<S>(c, i.src).get(c)); snd::cmp<4>(c, v, A[dr]); }
    else if constexpr (O == Op::Mulu) { const u32 v = Opd<2>(c, i.src).get(c); D[dr] = snd::logic<4>(c, (D[dr] & 0xffffu) * v); }
    else if constexpr (O == Op::Muls) { const u32 v = Opd<2>(c, i.src).get(c); D[dr] = snd::logic<4>(c, u32(int32_t(int16_t(D[dr])) * int32_t(int16_t(v)))); }
    else if constexpr (O == Op::Divu) { const u32 v = Opd<2>(c, i.src).get(c); if (!v) c.fatal("divide by zero"); const u32 q = D[dr] / v, m = D[dr] - q * v; c.c = 0; if (q > 0xffffu) c.v = c.n = 1; else D[dr] = m << 16 | q, snd::logic<2>(c, q); }
    else if constexpr (O == Op::Divs) { const u32 v = Opd<2>(c, i.src).get(c); if (!v) c.fatal("divide by zero"); const int32_t n = int32_t(D[dr]), d = int16_t(v); const int64_t q = int64_t(n) / d, m = int64_t(n) % d; c.c = 0;
        if (q > 32767 || q < -32768) c.v = c.n = 1; else D[dr] = u32(m) << 16 | (u32(q) & 0xffffu), snd::logic<2>(c, u32(q)); }
    else if constexpr (O == Op::Exg) std::swap(i.src.mode == Mode::Dn ? D[i.src.reg] : A[i.src.reg], i.dst.mode == Mode::Dn ? D[dr] : A[dr]);
    else if constexpr (O == Op::Btst || O == Op::Bchg || O == Op::Bclr || O == Op::Bset) {     // S 4: a register, 1: memory
        const u32 n = (i.src.mode == Mode::Imm ? i.src.imm : D[i.src.reg]) & (S == 4 ? 31u : 7u); Opd<S> d(c, i.dst); const u32 v = d.get(c); c.z = (v >> n & 1) ? 0 : 1;
        if constexpr (O == Op::Bchg) d.put(c, v ^ 1u << n); if constexpr (O == Op::Bclr) d.put(c, v & ~(1u << n)); if constexpr (O == Op::Bset) d.put(c, v | 1u << n);
    }
    else if constexpr (O >= Op::Asl && O <= Op::Ror) {
        const u32 n = i.src.mode == Mode::None ? 1 : i.src.mode == Mode::Imm ? i.src.imm : D[i.src.reg] & 63u; Opd<S> d(c, i.dst); const u32 v = d.get(c); u32 r;
        if constexpr (O == Op::Asl) r = snd::asl<S>(c, v, n); else if constexpr (O == Op::Asr) r = snd::asr<S>(c, v, n); else if constexpr (O == Op::Lsl) r = snd::lsl<S>(c, v, n); else if constexpr (O == Op::Lsr) r = snd::lsr<S>(c, v, n);
        else if constexpr (O == Op::Roxl) r = snd::roxl<S>(c, v, n); else if constexpr (O == Op::Roxr) r = snd::roxr<S>(c, v, n); else if constexpr (O == Op::Rol) r = snd::rol<S>(c, v, n); else r = snd::ror<S>(c, v, n);
        d.put(c, r);
    }
    else if constexpr (O == Op::Scc) Opd<1>(c, i.dst).put(c, snd::cond(c, i.cond) ? 0xffu : 0u);
    else if constexpr (O == Op::Dbcc) { bool br = false; if (!snd::cond(c, i.cond)) { const u32 w = (D[dr] - 1) & 0xffffu; D[dr] = (D[dr] & 0xffff0000u) | w; br = w != 0xffffu; } ++s.count; return br ? take(i, c) : fall(i, c); }
    else if constexpr (O == Op::Bcc) { ++s.count; return snd::cond(c, i.cond) ? take(i, c) : fall(i, c); }
    else if constexpr (O == Op::Bra) { ++s.count; return take(i, c); }
    else if constexpr (O == Op::Bsr) { c.push32(i.next); ++s.count; return take(i, c); }                       // (and a direct jsr)
    else if constexpr (O == Op::Jmp) { c.pc = adr<4>(c, i.src); ++s.count; return nullptr; }
    else if constexpr (O == Op::Jsr) { const u32 a = adr<4>(c, i.src); c.push32(i.next); c.pc = a; ++s.count; return nullptr; }
    else if constexpr (O == Op::Rts) { c.pc = c.pop32(); ++s.count; return nullptr; }
    else if constexpr (O == Op::Rtr) { const u32 cc = c.pop16(); c.pc = c.pop32(); c.set_ccr(cc); ++s.count; return nullptr; }
    else if constexpr (O == Op::Rte) { super(c); const u32 sr = c.pop16(); c.pc = c.pop32(); c.set_sr(sr); s.poke(); ++s.count; return nullptr; }
    else if constexpr (O == Op::MoveToSr) { super(c); const u32 v = Opd<2>(c, i.src).get(c); c.set_sr(v); s.poke(); }
    else if constexpr (O == Op::MoveFromSr) { Opd<2> d(c, i.dst); d.put(c, c.sr()); }
    else if constexpr (O == Op::MoveToCcr) c.set_ccr(Opd<2>(c, i.src).get(c) & 0xffu);
    else if constexpr (O == Op::AndiSr || O == Op::OriSr || O == Op::EoriSr) { super(c); c.set_sr(O == Op::AndiSr ? c.sr() & i.src.imm : O == Op::OriSr ? c.sr() | i.src.imm : c.sr() ^ i.src.imm); s.poke(); }
    else if constexpr (O == Op::AndiCcr || O == Op::OriCcr || O == Op::EoriCcr) c.set_ccr((O == Op::AndiCcr ? c.sr() & i.src.imm : O == Op::OriCcr ? c.sr() | i.src.imm : c.sr() ^ i.src.imm) & 0xffu);
    else if constexpr (O == Op::Movem) {
        auto reg = [&](int k) -> u32 & { return k < 8 ? D[k] : A[k & 7]; };
        if (i.to_mem) {
            if (i.dst.mode == Mode::PreDec) { u32 a = A[dr]; for (int b = 0; b < 16; b++) if (i.mask >> b & 1) a -= S, wr<S>(c, a, reg(15 - b)); A[dr] = a; }
            else { u32 a = adr<S>(c, i.dst); for (int k = 0; k < 16; k++) if (i.mask >> k & 1) wr<S>(c, a, reg(k)), a += S; }
        } else {
            const bool post = i.src.mode == Mode::PostInc; u32 a = post ? A[i.src.reg] : adr<S>(c, i.src);
            for (int k = 0; k < 16; k++) if (i.mask >> k & 1) { reg(k) = S == 2 ? snd::sext<2>(rd<2>(c, a)) : rd<4>(c, a); a += S; } if (post) A[i.src.reg] = a;
        }
    }
    else if constexpr (O == Op::Link) { c.push32(A[dr]); A[dr] = A[7]; A[7] += i.imm; }
    else if constexpr (O == Op::Unlk) { A[7] = A[dr]; const u32 v = c.pop32(); A[dr] = v; }
    else if constexpr (O == Op::Nop) {}
    else c.fatal("no routine for an instruction");
    ++s.count; return fall(i, c);
}
// a list's search: a: btst #bit,(disp,An) / beq b ... b: adda.l #step,An / dbra Dn,a: the entries not in use are passed at once, as far as no event falls among them (sound_loops.py)
I *search(I &i, C &c, Sc &s) {
    const uint64_t end = std::min(s.next_count, s.end_count);
    if (s.count + 4 <= end) {
        u32 &a = c.a[i.dst.reg], &d = c.d[i.reg]; const u32 n = u32(std::min<uint64_t>((end - s.count) / 4, d & 0xffffu)); u32 at_ = a + i.disp - 0xf00000u, k = 0; const uint8_t *const ram = c.ram.data();
        while (k < n && at_ < 0x10000u && !(ram[at_] >> i.bit & 1)) k++, at_ += i.step;
        if (k) { a += k * i.step; d -= k; s.count += 4 * k; c.z = 1; if (s.count >= end) return &i; }
    }
    return ex<Op::Btst, 1>(i, c, s);
}
I *bad(I &, C &c, Sc &) { c.fatal("no such instruction"); }

template <Op O> Fn by(unsigned size) { return size == 1 ? ex<O, 1> : size == 2 ? ex<O, 2> : ex<O, 4>; }
Fn routine(const Insn &n) {
    const unsigned z = n.size;
    switch (n.op) {
#define K(o) case Op::o: return by<Op::o>(z);
#define ONE(o) case Op::o: return ex<Op::o, 4>;
    K(Move) K(Movea) K(Clr) K(Tst) K(Not) K(Neg) K(Negx) K(Ext) K(Addx) K(Subx) K(Adda) K(Suba) K(Cmpa) K(Movem)
    ONE(Moveq) ONE(Lea) ONE(Pea) ONE(Swap) ONE(Mulu) ONE(Muls) ONE(Divu) ONE(Divs) ONE(Exg) ONE(Scc) ONE(Dbcc) ONE(Bcc) ONE(Bra) ONE(Bsr) ONE(Rts) ONE(Rtr) ONE(Rte) ONE(MoveToSr) ONE(MoveFromSr) ONE(MoveToCcr)
    ONE(AndiSr) ONE(OriSr) ONE(EoriSr) ONE(AndiCcr) ONE(OriCcr) ONE(EoriCcr) ONE(Link) ONE(Unlk) ONE(Nop)
    case Op::And: case Op::Andi: return by<Op::And>(z); case Op::Or: case Op::Ori: return by<Op::Or>(z); case Op::Eor: case Op::Eori: return by<Op::Eor>(z);
    case Op::Add: case Op::Addi: return by<Op::Add>(z); case Op::Sub: case Op::Subi: return by<Op::Sub>(z); case Op::Cmp: case Op::Cmpi: case Op::Cmpm: return by<Op::Cmp>(z);
    case Op::Addq: return n.dst.mode == Mode::An ? ex<Op::Addq, 4> : by<Op::Add>(z); case Op::Subq: return n.dst.mode == Mode::An ? ex<Op::Subq, 4> : by<Op::Sub>(z);
#define BIT(o) case Op::o: return n.dst.mode == Mode::Dn ? ex<Op::o, 4> : ex<Op::o, 1>;
    BIT(Btst) BIT(Bchg) BIT(Bclr) BIT(Bset)
#define SH(o) case Op::o: return n.src.mode == Mode::None ? ex<Op::o, 2> : by<Op::o>(z);
    SH(Asl) SH(Asr) SH(Lsl) SH(Lsr) SH(Roxl) SH(Roxr) SH(Rol) SH(Ror)
    case Op::Jmp: return m68k::is_indirect(n) ? ex<Op::Jmp, 4> : ex<Op::Bra, 4>; case Op::Jsr: return m68k::is_indirect(n) ? ex<Op::Jsr, 4> : ex<Op::Bsr, 4>;
    default: return bad;
    }
}
bool work_out(u32 pc, Insn &n) {
    static const m68k::ReadWord read = [](u32 a) -> std::optional<uint16_t> { a &= 0xffffff; if (a >= 0x80000 && a < 0xa0000) a -= 0x60000; if (a >= 0x3ffff) return std::nullopt; return uint16_t(rom[a] << 8 | rom[a + 1]); };
    n = Insn{}; return m68k::decode(pc, read, n);
}
bool covered(u32 pc) { return !(pc & 1) && (pc < 0x40000 || (pc >= 0x80000 && pc < TOP)); }
I *at(C &c, u32 pc) {
    if (!covered(pc)) { c.pc = pc; char b[64]; std::snprintf(b, sizeof b, "jump to %06x, where no program is", pc); c.fatal(b); }
    if (!tab) {
        auto room = [](size_t n) { void *p = mmap(nullptr, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); if (p == MAP_FAILED) throw rt::Fatal("snd68k: no memory"); return p; };
        tab = static_cast<I **>(room(TOP / 2 * sizeof(I *))); pool = static_cast<I *>(room(MOST * sizeof(I))); rom = c.rom;
    }
    I *&e = tab[pc >> 1]; if (e) return e; if (used == MOST) c.fatal("snd68k: no room");
    Insn n; I &i = pool[used++]; if (!work_out(pc, n)) { i.f = bad; i.pc = pc; return e = &i; }
    i.f = routine(n); i.nx = i.br = nullptr; i.pc = pc; i.next = pc + n.length; i.target = n.op == Op::Jmp || n.op == Op::Jsr ? n.src.addr : n.target; i.imm = n.data; i.src = n.src; i.dst = n.dst; i.mask = n.mask; i.size = n.size; i.cond = n.cond; i.to_mem = n.to_mem;
    if (n.op == Op::Btst && n.src.mode == Mode::Imm && n.dst.mode == Mode::Disp) {
        Insn q, a, d; if (work_out(i.next, q) && q.op == Op::Bcc && q.cond == 7 && work_out(q.target, a) && a.op == Op::Adda && a.size == 4 && a.src.mode == Mode::Imm && a.dst.reg == n.dst.reg && a.src.imm < 0x8000 && n.dst.disp >= 0 && n.dst.disp < 0x80 &&
            work_out(q.target + a.length, d) && d.op == Op::Dbcc && d.cond == 1 && d.target == pc) i.f = search, i.reg = d.dst.reg, i.disp = u32(n.dst.disp), i.bit = n.src.imm & 7, i.step = a.src.imm;
    }
    return e = &i;
}
} // namespace

namespace sndgen {
bool has_code(u32 a) { return covered(a); }
uint64_t native_instructions() { return used; }
void run(Env &e) {
    C &c = e.c; Sc &s = e.s; I *i = nullptr;
    for (;;) {
        if (!i) { if (s.finished()) return; i = at(c, c.pc); }
        c.pc = i->pc;
        if ((s.count >= s.next_count || s.count >= s.end_count) && s.boundary()) { i = nullptr; continue; }
        i = i->f(*i, c, s);
    }
}
} // namespace sndgen
