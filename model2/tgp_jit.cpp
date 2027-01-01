// tgp_jit.cpp: the geometry processor's program (Fujitsu MB86234, "TGP"), which the game hands to the board when it starts, turned into ARM code as a whole when it is first
// run: a program built with this holds none of it. Takes the place of what tools/m2tgprecomp writes beforehand. What an instruction does is src/runtime/tgp.h's text
// (alphanu1's daytona-arcade-recomp, after MAME's mb86233; BSD-3-Clause). General Model 2 board code: knows no game.
//
// r4 the Tgp, r5-r8 its b0, b1, x0, x1, r9 its data memory, r11 the same from word 0x200 on, r10 its status; s16-s19 its a, b, d, p. A value on its way is in s22 or r3.
#define private public
#include "runtime/m2_tgp_board.h"
#undef private
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <sys/mman.h>

namespace {
using u32 = uint32_t; using rt::Tgp;
constexpr u32 WORDS = 0x1000, ROOM = 1u << 20;
u32 *buf, *out, *tab[WORDS]; Tgp *T; std::exception_ptr err; bool made;
enum { AND, EOR, SUB, RSB, ADD, TST = 8, CMP = 10, ORR = 12, MOV, BIC, MVN };
enum { EQ, NE, CS, CC, MI, PL, HI = 8, LS, GE, LT, GT, LE, AL };
enum { LSL, LSR, ASR, ROR };
enum { A = 16, B, D, P, D2, P2, V, TP = 4, B0, B1, X0, X1, DAT, ST, DATH, IP, SP, LR };
u32 cond_ = AL;
void E(u32 x) { *out++ = cond_ << 28 | x; }
struct If { If(int c) { cond_ = u32(c); } ~If() { cond_ = AL; } };
int enc(u32 v) { for (int i = 0; i < 16; i++) { u32 x = i ? (v << (2 * i)) | (v >> (32 - 2 * i)) : v; if (x < 256) return i << 8 | int(x); } return -1; }
void R3(int op, int s, int d, int n, int m) { E(u32(op) << 21 | u32(s) << 20 | u32(n) << 16 | u32(d) << 12 | u32(m)); }
void RS(int op, int s, int d, int n, int m, int sh, int by) { E(u32(op) << 21 | u32(s) << 20 | u32(n) << 16 | u32(d) << 12 | u32(by) << 7 | u32(sh) << 5 | u32(m)); }
void RI(int op, int s, int d, int n, u32 v) { if (enc(v) < 0) { std::fprintf(stderr, "jit: %x does not fit\n", v); std::abort(); } E(0x02000000u | u32(op) << 21 | u32(s) << 20 | u32(n) << 16 | u32(d) << 12 | u32(enc(v))); }
void RR(int d, int m, int sh, int by) { E(0x01A00010u | u32(d) << 12 | u32(by) << 8 | u32(sh) << 5 | u32(m)); }
void movr(int d, int m) { if (d != m) R3(MOV, 0, d, 0, m); }
void movi(int d, u32 v) { if (enc(v) >= 0) RI(MOV, 0, d, 0, v); else if (enc(~v) >= 0) RI(MVN, 0, d, 0, ~v); else { E(0x03000000u | (v & 0xF000) << 4 | u32(d) << 12 | (v & 0xFFF)); if (v >> 16) E(0x03400000u | (v >> 12 & 0xF0000) | u32(d) << 12 | (v >> 16 & 0xFFF)); } }
void ldr(int d, int n, int o) { E(0x05900000u | u32(n) << 16 | u32(d) << 12 | u32(o)); }
void str(int d, int n, int o) { E(0x05800000u | u32(n) << 16 | u32(d) << 12 | u32(o)); }
void ldrb(int d, int n, int o) { E(0x05D00000u | u32(n) << 16 | u32(d) << 12 | u32(o)); }
void strb(int d, int n, int o) { E(0x05C00000u | u32(n) << 16 | u32(d) << 12 | u32(o)); }
void ldrh(int d, int n, int o) { E(0x01D000B0u | u32(n) << 16 | u32(d) << 12 | (u32(o) & 0xF0) << 4 | (u32(o) & 15)); }
void strh(int d, int n, int o) { E(0x01C000B0u | u32(n) << 16 | u32(d) << 12 | (u32(o) & 0xF0) << 4 | (u32(o) & 15)); }
void uxth(int d, int m) { E(0x06FF0070u | u32(d) << 12 | u32(m)); }
u32 VD(int s) { return u32(s & 1) << 22 | u32(s >> 1) << 12; }
u32 VN(int s) { return u32(s & 1) << 7 | u32(s >> 1) << 16; }
u32 VM(int s) { return u32(s & 1) << 5 | u32(s >> 1); }
void vldr(int s, int n, int o) { E(0x0D900A00u | VD(s) | u32(n) << 16 | u32(o) >> 2); }
void vstr(int s, int n, int o) { E(0x0D800A00u | VD(s) | u32(n) << 16 | u32(o) >> 2); }
void vsr(int s, int r) { E(0x0E000A10u | VN(s) | u32(r) << 12); }
void vrs(int r, int s) { E(0x0E100A10u | VN(s) | u32(r) << 12); }
void vmov(int d, int m) { if (d != m) E(0x0EB00A40u | VD(d) | VM(m)); }
void vadd(int d, int n, int m) { E(0x0E300A00u | VD(d) | VN(n) | VM(m)); }
void vsub(int d, int n, int m) { E(0x0E300A40u | VD(d) | VN(n) | VM(m)); }
void vmul(int d, int n, int m) { E(0x0E200A00u | VD(d) | VN(n) | VM(m)); }
void vdiv(int d, int n, int m) { E(0x0E800A00u | VD(d) | VN(n) | VM(m)); }
void b(const u32 *to) { E(0x0A000000u | (u32(to - out - 2) & 0xFFFFFF)); }
void aim(u32 *at, const u32 *to) { *at = (*at & 0xFF000000u) | (u32(to - at - 2) & 0xFFFFFF); }
int off(const void *p) { return int(static_cast<const char *>(p) - reinterpret_cast<const char *>(T)); }
#define F(f) off(&T->f)
template <class X> void call(X *f) { movi(IP, u32(uintptr_t(f))); E(0x012FFF30u | IP); }

extern "C" {
u32 tj_io_r(u32 ea) { try { return T->io_r(uint16_t(ea)); } catch (...) { err = std::current_exception(); return 0; } }
void tj_io_w(u32 ea, u32 v) { try { T->io_w(uint16_t(ea), v); } catch (...) { err = std::current_exception(); } }
void tj_push(u32 v) { T->out_fifo->push_back(v); }
u32 tj_int(u32 v) { const float f = Tgp::u2f(v); switch ((T->m >> 1) & 3) { case 0: return Tgp::to_s32(::roundf(f)); case 1: return Tgp::to_s32(::ceilf(f)); case 2: return Tgp::to_s32(::floorf(f)); default: return Tgp::to_s32(f); } }
void tj_bad(u32 pc) { try { T->fatal(uint16_t(pc), "no such instruction, or control outside the program"); } catch (...) { err = std::current_exception(); } }
}
u32 *t_enter, *t_exit, *t_disp;                             // exit: r0 the pc to go on from; disp: r0 the pc to go to now
struct Fix { u32 *at; u32 pc; }; Fix fix[8192]; int nfix;
struct Stall { u32 *at; u32 pc; }; Stall stalls[4096]; int nstall;
void jump(u32 pc, int cc = AL) { fix[nfix++] = {out, pc}; If c(cc); E(0x0A000000u); }

// --- addresses. Known: the index of the word; else -1 and it is in r0
int pre(u32 R, int which) {
    const int bb = which ? B1 : B0, x = which ? X1 : X0;
    if (!(R & 0x180)) return int(R & 0x7f);
    if ((R & 0x180) != 0x180) { R3(ADD, 0, 0, bb, x); if (R & 0x7f) RI(ADD, 0, 0, 0, R & 0x7f); uxth(0, 0); return -1; }
    switch (R & 0x60) { case 0x00: R3(ADD, 0, 0, bb, x); uxth(0, 0); break; case 0x20: movr(0, x); break;
    case 0x40: ldrh(0, TP, F(vsmr)); R3(AND, 0, 0, 0, x); R3(ADD, 0, 0, 0, bb); uxth(0, 0); break; default: ldrh(0, TP, F(vsmr)); R3(AND, 0, 0, 0, x); }
    return -1;
}
void post(u32 R, int which) {
    if (!(R & 0x100)) return; const int x = which ? X1 : X0;
    if (!(R & 0x80)) ldrh(0, TP, which ? F(i1) : F(i0)), R3(ADD, 0, x, x, 0); else { const int k = int32_t(R << 27) >> 27; if (!k) return; RI(k < 0 ? SUB : ADD, 0, x, x, u32(k < 0 ? -k : k)); }
    uxth(x, x);
}
// the word of data memory at R (+0x200 with high) into s register s, or r3 (s < 0). Outside 0-0xff and 0x200-0x3ff there is 0: so it is at 0x100, which nothing writes
void data_r(u32 R, int which, bool high, int s) {
    const int k = pre(R, which); if (k >= 0) { const int n = high ? DATH : DAT; if (s < 0) ldr(3, n, k * 4); else vldr(s, n, k * 4); return; }
    if (high) { RI(ADD, 0, 0, 0, 0x200); uxth(0, 0); } RI(CMP, 1, 0, 0, 0x400); { If c(CS); RI(MOV, 0, 0, 0, 0x100); }
    if (s < 0) E(0x07900100u | u32(DAT) << 16 | 3u << 12); else RS(ADD, 0, IP, DAT, 0, LSL, 2), vldr(s, IP, 0);
}
void data_w(u32 R, bool high, int s) {
    const int k = pre(R, 1); if (k >= 0) { const int n = high ? DATH : DAT; if (s < 0) str(3, n, k * 4); else vstr(s, n, k * 4); return; }
    if (high) { RI(ADD, 0, 0, 0, 0x200); uxth(0, 0); } RI(SUB, 0, 1, 0, 0x100); movi(IP, 0x3ff); RI(CMP, 1, 0, 1, 0x100); { If c(CS); R3(CMP, 1, 0, IP, 0); }
    RS(ADD, 0, IP, DAT, 0, LSL, 2); If c(CS); if (s < 0) str(3, IP, 0); else vstr(s, IP, 0);
}
void ea_r0(u32 R, int which) { const int k = pre(R, which); if (k >= 0) movi(0, u32(k)); }
void io_r(u32 R, int which, int s) { ea_r0(R, which); call(tj_io_r); if (s < 0) movr(3, 0); else vsr(s, 0); }
void io_w(u32 R, int s) { ea_r0(R, 1); if (s < 0) movr(1, 3); else vrs(1, s); call(tj_io_w); }
void prog_r(u32 R, int s) { ea_r0(R, 0); movi(1, u32(uintptr_t(T->prog))); RI(CMP, 1, 0, 0, 0x1000); { If c(CC); E(0x07900100u | 1u << 16 | 3u << 12); } { If c(CS); RI(MOV, 0, 3, 0, 0); } if (s >= 0) vsr(s, 3); }
bool freg(u32 R) { R &= 0x3f; return R == 0x10 || R == 0x13 || R == 0x19 || R == 0x1c; }
int fnum(u32 R) { R &= 0x3f; return R == 0x10 ? A : R == 0x13 ? B : R == 0x19 ? D : P; }
bool isfifo(u32 R) { return (R & 0x3f) == 0x21; }
// a register's value: gives back where it is: an s register, or -1 for r3
int reg_r(u32 R, u32 pc) {
    R &= 0x3f; if (freg(R)) return fnum(R);
    if (R == 0x21) {                                        // the input queue; empty: this instruction again, later
        auto *q = T->in_fifo; movi(IP, u32(uintptr_t(q))); const auto o = [&](const void *p) { return int(static_cast<const char *>(p) - reinterpret_cast<const char *>(q)); };
        ldr(1, IP, o(&q->head_)); ldr(2, IP, o(&q->tail_)); ldr(0, IP, o(&q->mask_)); R3(CMP, 1, 0, 1, 2); stalls[nstall++] = {out, pc}; { If c(EQ); E(0x0A000000u); }
        ldr(2, IP, 0); R3(AND, 0, 0, 0, 1); RI(ADD, 0, 1, 1, 1); str(1, IP, o(&q->head_)); E(0x07900100u | 2u << 16 | 3u << 12); return -1;
    }
    auto exp = [&](int s) { vrs(3, s); E(0x07E00050u | 7u << 16 | 3u << 12 | 23u << 7 | 3u); };                                   // ubfx r3, r3, #23, #8
    auto mant = [&](int s) { vrs(3, s); movi(0, 0x7f800000); RI(CMP, 1, 0, 3, 0); { If c(MI); R3(ORR, 0, 3, 3, 0); } If c(PL); R3(BIC, 0, 3, 3, 0); };
    switch (R) {
    case 0x00: movr(3, B0); break; case 0x01: movr(3, B1); break; case 0x02: movr(3, X0); break; case 0x03: movr(3, X1); break; case 0x0c: ldrb(3, TP, F(c0)); break; case 0x0d: ldrb(3, TP, F(c1)); break;
    case 0x11: exp(A); break; case 0x12: mant(A); break; case 0x14: exp(B); break; case 0x15: mant(B); break; case 0x1a: exp(D); break; case 0x1b: mant(D); break; case 0x1d: exp(P); break; case 0x1e: mant(P); break;
    case 0x1f: ldrb(3, TP, F(sft)); break; case 0x34: ldrb(3, TP, F(rpc)); break; default: movi(3, 0);
    }
    return -1;
}
void reg_w(u32 R, int s) {
    R &= 0x3f; if (freg(R)) { if (s < 0) vsr(fnum(R), 3); else vmov(fnum(R), s); return; }
    if (R >= 0x20 && R < 0x30 && R != 0x22 && R != 0x23) return; if (R == 0x0f || (R > 0x1f && R < 0x34 && R != 0x22 && R != 0x23) || (R > 0x34 && R != 0x3c)) return;
    if (s >= 0) vrs(3, s);
    auto exp = [&](int x) { vrs(0, x); E(0x07C00010u | 30u << 16 | 0u << 12 | 23u << 7 | 3u); vsr(x, 0); };                         // bfi r0, r3, #23, #8
    auto mant = [&](int x) { vrs(0, x); movi(1, 0x7f800000); R3(AND, 0, 0, 0, 1); RI(AND, 0, 1, 3, 0x800000); RS(ORR, 0, 0, 0, 1, LSL, 8); E(0x07E00050u | 22u << 16 | 1u << 12 | 0u << 7 | 3u); R3(ORR, 0, 0, 0, 1); vsr(x, 0); };
    auto count = [&](int f, u32 z) { strb(3, TP, f); E(0x06EF0070u | 1u << 12 | 3u); RI(CMP, 1, 0, 1, 1); { If c(EQ); RI(ORR, 0, ST, ST, z); } If c(NE); RI(BIC, 0, ST, ST, z); };
    switch (R) {
    case 0x00: uxth(B0, 3); break; case 0x01: uxth(B1, 3); break; case 0x02: uxth(X0, 3); break; case 0x03: uxth(X1, 3); break; case 0x05: strh(3, TP, F(i0)); break; case 0x06: strh(3, TP, F(i1)); break; case 0x08: strh(3, TP, F(sp)); break;
    case 0x0a: RI(AND, 0, 3, 3, 7); strb(3, TP, F(vsm)); RI(MOV, 0, 0, 0, 8); RR(0, 0, LSL, 3); RI(SUB, 0, 0, 0, 1); strh(0, TP, F(vsmr)); break;
    case 0x0c: count(F(c0), Tgp::F_ZC0); break; case 0x0d: count(F(c1), Tgp::F_ZC1); break;
    case 0x11: exp(A); break; case 0x12: mant(A); break; case 0x14: exp(B); break; case 0x15: mant(B); break; case 0x1a: exp(D); break; case 0x1b: mant(D); break; case 0x1d: exp(P); break; case 0x1e: mant(P); break;
    case 0x1f: strb(3, TP, F(sft)); break; case 0x34: strb(3, TP, F(rpc)); break; case 0x3c: strh(3, TP, F(mask)); break; case 0x23: str(3, TP, F(bank_reg)); break;
    case 0x22: { auto *q = T->out_fifo; movi(IP, u32(uintptr_t(q))); const auto o = [&](const void *p) { return int(static_cast<const char *>(p) - reinterpret_cast<const char *>(q)); };
        ldr(1, IP, o(&q->head_)); ldr(2, IP, o(&q->tail_)); ldr(0, IP, o(&q->mask_)); R3(SUB, 0, 1, 2, 1); R3(CMP, 1, 0, 1, 0); u32 *full = out; { If c(HI); E(0x0A000000u); }
        ldr(1, IP, 0); R3(AND, 0, 0, 0, 2); RI(ADD, 0, 2, 2, 1); str(2, IP, o(&q->tail_)); E(0x07800100u | 1u << 16 | 3u << 12); u32 *done = out; E(0x0A000000u); aim(full, out); movr(0, 3); call(tj_push); aim(done, out); break; }
    }
}
// --- the arithmetic part
bool whole(u32 alu) { return (alu >= 1 && alu <= 4) || alu == 0x0e || alu == 0x0f || (alu >= 0x16 && alu <= 0x1b); }        // its result lands before the transfer
bool sets(u32 w) {                                          // sets zero and sign anew
    const u32 t = w >> 26, alu = t == 0x0f ? (w >> 20) & 31 : (w >> 21) & 31; if (t == 0 || t == 7) return alu && alu != 8; return t == 0x0f && ((w >> 17) & 7) != 2 && whole(alu);
}
bool dead(u32 pc) {
#ifdef I960_JIT_TEST
    return false;
#endif
    for (int k = 0; k < 24 && ++pc < WORDS; k++) { const u32 w = T->prog[pc], t = w >> 26; if (sets(w)) return true; if (t == 0x2f || t == 0x3f || !(t == 0 || t == 7 || (t >= 0xd && t <= 0x1f))) return false; } return false;
}
void flags(int s, bool fp, bool live) {
    if (!live) return; vrs(0, s); RI(BIC, 0, ST, ST, Tgp::F_ZRD | Tgp::F_SGD); if (fp) RS(MOV, 1, 1, 0, 0, LSL, 1); else RI(CMP, 1, 0, 0, 0);
    { If c(EQ); RI(ORR, 0, ST, ST, Tgp::F_ZRD); } If c(fp ? HI : MI); RI(ORR, 0, ST, ST, Tgp::F_SGD);
}
// d and p anew into s registers dd, pp
void alu(u32 a, int dd, int pp) {
    auto two = [&] { vrs(0, D); vrs(1, A); };
    switch (a) {
    case 0x01: two(); R3(AND, 0, 0, 0, 1); vsr(dd, 0); break; case 0x02: two(); R3(ORR, 0, 0, 0, 1); vsr(dd, 0); break; case 0x03: two(); R3(EOR, 0, 0, 0, 1); vsr(dd, 0); break; case 0x04: vrs(0, D); R3(MVN, 0, 0, 0, 0); vsr(dd, 0); break;
    case 0x05: vsub(D2, D, A); break; case 0x06: vadd(dd, D, A); break; case 0x07: vsub(dd, D, A); break; case 0x08: vmul(pp, A, B); break;
    case 0x09: vadd(dd, D, P); vmul(pp, A, B); break; case 0x0a: vsub(dd, D, P); vmul(pp, A, B); break; case 0x0b: E(0x0EB00AC0u | VD(dd) | VM(D)); break; case 0x0c: vadd(dd, D, P); break; case 0x0d: vmov(dd, P); vmul(pp, A, B); break;
    case 0x0e: E(0x0EB80AC0u | VD(dd) | VM(D)); break; case 0x0f: vrs(0, D); call(tj_int); vsr(dd, 0); break; case 0x10: vdiv(dd, D, A); break;
    case 0x11: vrs(0, D); RI(CMP, 1, 0, 0, 0); { If c(NE); RI(EOR, 0, 0, 0, 0x80000000); } vsr(dd, 0); break;
    case 0x13: vadd(dd, B, A); break; case 0x14: vsub(dd, B, A); break;
    case 0x16: case 0x17: case 0x18: case 0x19: vrs(0, D); ldrb(1, TP, F(sft)); RI(AND, 0, 1, 1, 31); RR(0, 0, a == 0x16 ? LSR : a == 0x18 ? ASR : LSL, 1); vsr(dd, 0); break;
    case 0x1a: two(); R3(ADD, 0, 0, 0, 1); vsr(dd, 0); break; case 0x1b: two(); R3(SUB, 0, 0, 0, 1); vsr(dd, 0); break;
    }
}
void land(u32 a, bool live) { if (!a) return; if (a != 5 && a != 8) vmov(D, D2); if (a == 8 || a == 9 || a == 0xa || a == 0xd) vmov(P, P2); if (a != 8) flags(a == 5 ? int(D2) : int(D), !whole(a), live); }
bool dp(u32 R) { R &= 0x3f; return (R >= 0x19 && R <= 0x1e) && R != 0x18; }

bool bad(u32 pc) { movi(0, pc); call(tj_bad); movi(0, pc); b(t_exit); return true; }
// one word; true: nothing goes on behind it
bool one(u32 pc) {
    const u32 o = T->prog[pc], t = o >> 26;
    if (t == 0 || t == 7) {
        const u32 r1 = o & 0x1ff, r2 = (o >> 9) & 0x1ff, a = (o >> 21) & 31, op = (o >> 18) & 7; if (!Tgp::alu_known(a)) return bad(pc); const bool live = !dead(pc);
        if (t == 0) {
            if (op != 0 && op != 1 && op != 3 && op != 4) return bad(pc);
            // (both words are read before either pointer moves; io_r's call leaves s16-s31 alone)
            alu(a, D2, P2); if (whole(a)) {} data_r(r1, 0, op == 4, V); if (op <= 1) io_r(r2, 1, B); else data_r(r2, 1, op == 3, B); vmov(A, V); post(r1, 0); post(r2, 1); land(a, live); return false;
        }
        const u32 sub = r2 >> 6; const u32 src = op == 7 ? (sub <= 1 ? r2 : sub == 6 ? r1 : 0) : 0, dst = op == 7 && sub >= 2 ? r2 : 0; const bool rs = op == 7 && (sub <= 1 || sub == 6), rd = op == 7 && sub >= 2;
        if (op == 6 || (op == 7 && sub == 7)) return bad(pc);
        int v = V; const bool q = rs && isfifo(src); if (q) { v = reg_r(src, pc); if (a) vsr(V, 3), v = V; }          // (first: with nothing in the queue nothing is done)
        const bool clean = !a || !((rs && dp(src)) || (rd && dp(dst))); if (a) { if (clean) { alu(a, a == 5 ? int(D2) : int(D), P); if (a != 8) flags(a == 5 ? int(D2) : int(D), !whole(a), live); } else alu(a, D2, P2); }
        const int to = rd && freg(dst) && clean ? fnum(dst) : rd && !freg(dst) ? -1 : int(V);              // loaded straight to where it goes
        const u32 R1 = r1;
        if (op != 7) { switch (op) { case 0: case 1: data_r(R1, 0, false, V); break; case 2: io_r(R1, 0, V); break; case 3: data_r(R1, 0, false, V); break; case 4: data_r(R1, 0, true, V); break; case 5: prog_r(R1, V); break; } v = V; post(R1, 0); }
        else if (rs) { if (!q) v = reg_r(src, pc); if (!clean && v >= 0 && v != V) { vmov(V, v); v = V; } }
        else { v = to; switch (sub) { case 2: data_r(R1, 1, true, to); post(R1, 1); break; case 3: data_r(R1, 1, false, to); post(R1, 1); break; case 4: io_r(R1, 1, to); post(R1, 1); break; case 5: prog_r(R1, to); post(R1, 0); break; } }
        if (!clean && whole(a)) { if (v < 0) vsr(V, 3), v = V; land(a, live); }
        if (rd) reg_w(dst, v);
        else if (op == 7) { if (v == V || v >= 0 || true) { if (sub == 0) data_w(R1, false, v), post(R1, 1); else io_w(R1, v), post(R1, 1); } }
        else if (op <= 1) io_w(r2, v), post(r2, 1); else data_w(r2, op == 3, v), post(r2, 1);
        if (!clean && !whole(a)) land(a, live);
        return false;
    }
    if (t == 0x0d) { if (((o >> 17) & 7) != 5) return bad(pc); movi(0, o & 0xffff); strh(0, TP, F(m)); return false; }
    if (t == 0x0e) { const u32 s = Tgp::sext24(o); const int k = int((o >> 24) & 3); if (!k) { vrs(0, P); RI(AND, 0, 0, 0, 0xff000000); movi(1, o & 0xffffff); R3(ORR, 0, 0, 0, 1); vsr(P, 0); } else { movi(0, s); vsr(k == 1 ? A : k == 2 ? B : D, 0); } return false; }
    if (t == 0x0f) {
        const u32 a = (o >> 20) & 31, sub = (o >> 17) & 7; if (!Tgp::alu_known(a) || sub > 3) return bad(pc);
        if (sub == 2) { if (o & 0x8000) { const int v = reg_r(o, pc); if (v >= 0) vrs(3, v); } else movi(3, o & 0xff); strb(3, TP, F(r)); return false; }
        const bool w = whole(a); if (w) alu(a, D2, P2);
        if (sub == 0 && (o & 0x1c)) { movi(0, 0); if (o & 4) vsr(A, 0); if (o & 8) vsr(B, 0); if (o & 16) vsr(D, 0); }
        if (w) land(a, !dead(pc)); return false;
    }
    if (t >= 0x10 && t <= 0x1f) { movi(3, Tgp::sext24(o)); reg_w((o >> 24) & 0x3f, -1); return false; }
    if (t == 0x2f || t == 0x3f) {
        const u32 c = (o >> 20) & 31, sub = (o >> 17) & 7, to = o & 0xffff, ea = o & 0x1ff; const bool inv = o & 0x40000000; if (!Tgp::cond_known(c) || sub == 4 || sub == 7) return bad(pc);
        const bool never = c == 0x0b || c == 0x0c || c == 0x12, always = (c == 0x16) != inv && c == 0x16; const bool cnt = sub < 2 && (c == 0x10 || c == 0x11);
        u32 *skip = nullptr; int taken = AL;
        // the counter's own bit in the status says the same as "it is 1"
        const int cf = c == 0x10 ? F(c0) : F(c1); const u32 cz = c == 0x10 ? Tgp::F_ZC0 : Tgp::F_ZC1;
        auto down = [&] { ldrb(0, TP, cf); RI(SUB, 0, 0, 0, 1); strb(0, TP, cf); E(0x06EF0070u | 0u << 12 | 0u); RI(CMP, 1, 0, 0, 1); If k(EQ); RI(ORR, 0, ST, ST, cz); };
        if (c == 0x16 && inv) return false; if (never && !inv) return false;
        if (!always && !never) {
            if (c == 0x0a) { ldrb(0, TP, F(gpio0)); RI(CMP, 1, 0, 0, 0); taken = NE; } else { RI(TST, 1, 0, ST, c == 0 ? Tgp::F_ZRD : c == 1 ? Tgp::F_SGD : c == 2 ? Tgp::F_ZRD | Tgp::F_SGD : cz); taken = c == 0 || c == 2 ? NE : EQ; }
            if (inv) taken ^= 1;
        }
        if (sub == 0 && !cnt) { jump(to, taken); return taken == AL; }
        if (taken != AL) { skip = out; If k(taken ^ 1); E(0x0A000000u); }
        // what happens when it is taken
        auto stack = [&] { ldr(0, TP, F(pcs)); ldr(1, TP, F(pcs) + 4); RS(MOV, 0, 1, 0, 1, LSL, 16); RS(ORR, 0, 1, 1, 0, LSR, 16); movi(2, pc + 1); RS(ORR, 0, 0, 2, 0, LSL, 16); str(0, TP, F(pcs)); str(1, TP, F(pcs) + 4); };
        switch (sub) {
        case 0: if (!inv) down(); jump(to); break;
        case 2: stack(); jump(to); break;
        case 1: case 3: if (o & 0x4000) { const int v = reg_r(o, pc); if (v >= 0) vrs(3, v); } else { data_r(ea, 0, false, -1); post(ea, 0); }
            if (sub == 3) stack(); if (cnt && !inv) down(); uxth(0, 3); b(t_disp); break;
        case 5: ldr(1, TP, F(pcs)); ldr(2, TP, F(pcs) + 4); uxth(0, 1); RS(MOV, 0, 1, 0, 1, LSR, 16); RS(ORR, 0, 1, 1, 2, LSL, 16); str(1, TP, F(pcs)); RS(MOV, 0, 3, 0, 2, LSR, 16); RS(MOV, 0, 3, 0, 3, LSL, 16); RS(ORR, 0, 3, 3, 2, LSR, 16); str(3, TP, F(pcs) + 4); b(t_disp); break;
        case 6: { const u32 R = (o >> 9) & 0x3f; const int s = freg(R) ? fnum(R) : -1; data_r(ea, 0, false, s); post(ea, 0); reg_w(R, s); break; }
        }
        if (skip) aim(skip, out); if (cnt && inv) down();
        return taken == AL && sub != 6;
    }
    return bad(pc);
}
void make(Tgp &t) {
    T = &t; if (!buf) { void *m = mmap(nullptr, ROOM, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); if (m == MAP_FAILED) throw rt::TgpFatal("tgp_jit: no memory"); buf = static_cast<u32 *>(m); }
    out = buf; nfix = nstall = 0;
    t_enter = out; E(0x092D0FF0u | 1u << LR); RI(SUB, 0, SP, SP, 4); E(0x0D2D8B08u); movr(2, 0); movi(TP, u32(uintptr_t(T))); movi(DAT, u32(uintptr_t(T->data))); RI(ADD, 0, DATH, DAT, 0x800);
    ldrh(B0, TP, F(b0)); ldrh(B1, TP, F(b1)); ldrh(X0, TP, F(x0)); ldrh(X1, TP, F(x1)); ldr(ST, TP, F(st)); vldr(A, TP, F(a)); vldr(B, TP, F(b)); vldr(D, TP, F(d)); vldr(P, TP, F(p)); movr(0, 2);
    t_disp = out; RI(CMP, 1, 0, 0, WORDS); movi(1, u32(uintptr_t(tab))); { If c(CC); E(0x07900100u | 1u << 16 | u32(IP) << 12); } { If c(CC); E(0x012FFF10u | IP); }
    strh(0, TP, F(pc)); call(tj_bad); ldrh(0, TP, F(pc));
    t_exit = out; strh(0, TP, F(pc)); strh(B0, TP, F(b0)); strh(B1, TP, F(b1)); strh(X0, TP, F(x0)); strh(X1, TP, F(x1)); str(ST, TP, F(st)); vstr(A, TP, F(a)); vstr(B, TP, F(b)); vstr(D, TP, F(d)); vstr(P, TP, F(p));
    E(0x0CBD8B08u); RI(ADD, 0, SP, SP, 4); E(0x08BD0FF0u | 1u << 15);
    auto rep = [&](u32 pc) { const u32 w = T->prog[pc]; return w >> 26 == 0x0f && ((w >> 17) & 7) == 2 && Tgp::alu_known((w >> 20) & 31); };
    for (u32 pc = 0; pc < WORDS; pc++) {
        u32 *here = tab[pc] = out; const bool end = one(pc);
        if (pc && rep(pc - 1) && !end) { ldrb(0, TP, F(r)); RI(CMP, 1, 0, 0, 1); { If c(NE); RI(SUB, 0, 0, 0, 1); } { If c(NE); strb(0, TP, F(r)); } If c(NE); b(here); }
        if (size_t(out - buf) > ROOM / 4 - 16384) throw rt::TgpFatal("tgp_jit: no room");
    }
    movi(0, WORDS); b(t_disp);
    for (int k = 0; k < nstall; k++) { aim(stalls[k].at, out); movi(0, stalls[k].pc); b(t_exit); }
    for (int k = 0; k < nfix; k++) { if (fix[k].pc < WORDS) aim(fix[k].at, tab[fix[k].pc]); else { aim(fix[k].at, out); movi(0, fix[k].pc); b(t_disp); } }
    __builtin___clear_cache(reinterpret_cast<char *>(buf), reinterpret_cast<char *>(out)); made = true;
}
} // namespace

namespace rt::tgpgen {
void program_loaded(Tgp &) { made = false; }                // (the board: a new program is there)
void run(Tgp &t, uint64_t) {
    if (!made || T != &t) make(t);
    reinterpret_cast<void (*)(u32)>(t_enter)(t.pc);
    if (err) { auto x = err; err = nullptr; std::rethrow_exception(x); }
}
} // namespace rt::tgpgen
extern "C" unsigned long tgp_jit_size() { return size_t(out - buf) * 4; }
