/* (Another game has the same library: 0C040360 is 8C01D6C0, 0C047368 8C01A644, 0C03FAC0 8C01A028, 0C03FC1C 8C01A1D4) */
/* day_kernel.c (Dreamcast Daytona USA, 2026-12-29): the 3D library's routines that take most of a race's frame, by hand after the SH-4's text.

     8C01D6C0  a part's strips, nothing cut: turned, lit, to the tile accelerator   (von_k_01d6c0)
     8C01A644  bytes set to a value (the library's memset)                          (von_k_01a644)
     8C01A028  the compiler's division, r1 by r0, and 8C01A1D4, what is left of it  (von_k_01a028, von_k_01a1d4)
     8C049890  the cars' reflections: waits for that model's strips, no more                 (von_k_049890)

   Asked at the translated function's entry as von_kernel.c's (von_tr.py, port/tr.json "hand"); 0, with nothing touched: the translation goes on. VON_NATIVE=0: never.

   8C01D6C0: r4 at a strip's third word (its count; the flags lie two words earlier, read by the caller), r5 the list's place, r6 the store queue's. A vertex: 32 bytes, x y z,
   normal, u v, in the strip itself (bit 0 of x set), or a zero bit and how far away it lies from the end of these two words. After a strip the next one's flags: above 0
   with bit 7, it goes on with the same header. r8: 0 lit; an odd number not lit; else lit and with a shine, r8 the shine's table.
   The strips' words are read here, for where the list goes on; the points are turned by the worker on the second core (von_worker.c), or here where there is none. */
#include "sh4_tr.h"
#define LAMP_AT 0x0C4C4818u
#define LAMP_MASK 0x0C04DAB0u
#define LAMP_AMB 0x0C04DAA4u
#define LAMP_BASE 0x0C04D860u
#define LAMP_SLOTS 0x0C04D8B8u
#if defined(SH4_TR)
#undef c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__arm__) && defined(__ARM_NEON)
#include <arm_neon.h>
#define NEON 1
#endif
#include "von_worker.h"
extern struct sh4_regs sh4c;
extern u32 hw_sq_kept[2][8];
void pvr_ta_write32(const u32 *w);
int pvr_ta_plain(void);
int pvr_ta_plain64(void);
int pvr_ta_raw_on(void);

int von_native = -1;
static int on(void)
{
    if (__builtin_expect(von_native < 0, 0)) { const char *e = getenv("VON_NATIVE"); von_native = !e || atoi(e) != 0; }
    return von_native && !sh4c.sz && !sh4c.prec;
}
#define P(a) ((void *)SH4_RAMP(a))
#define W(a) (*(const u32 *)P(a))
static inline u32 fbits(float f) { u32 u; memcpy(&u, &f, 4); return u; }
static inline float dot4(const float *a, const float *b) { return SH4_FAST_V ? pnd_fipr_fast(a, b) : sa_fipr(a, b); }
static inline s32 ftrc(float x) { return x >= 2147483648.0f ? 0x7FFFFFFF : x <= -2147483648.0f ? (s32)0x80000000 : (s32)x; }

#define HOLD 64
enum { LIT, PLAIN, SHINY };
struct strips { u32 kind; float m[16], light[4], half[4]; u32 at, table, q, n, ram, threes; const char *src; };   /* src: where the corners are read: the game's own memory, or a copy of them (hand_over). threes: single triangles, one count before all of them (0C040D60) */
_Static_assert(sizeof(struct strips) <= VON_JOB_MAX, "VON_JOB_MAX");

/* where the vertices go: the worker's place, the queue's words, or each the way a flush takes */
enum { TO_CORE, TO_QUEUE, TO_FLUSH, TO_RAM };      /* TO_RAM: a list the game gathers in memory and sends by DMA later (hw.c ch2_dma waits for von_ram_jobs) */
int von_ram_jobs;
/* (2026-12-30) Strips wholly past one side of the screen: more than half of the corners in another game's blade fight. The core cuts, sets up and then drops each of their
   triangles, 100 to 200 clocks each, and was late for it (20 ms a picture of which 8 drawing). Their places in the list are given out before, so they stay, but each corner
   gets the "last of its strip" bit: no triangle is made of them. A strip not whole in the hold is left alone. wide: a corner is two rows. *mid: the hold begins inside a strip.
   PND_ALL_STRIPS=1: off */
#define ROOM 32.0f                              /* (pixels to spare: von_emit may move the picture 16 lines) */
static void unseen(u32 (*w)[8], u32 k, u32 wide, int *mid)
{
    static int off = -1;
    if (off < 0) off = getenv("PND_ALL_STRIPS") != 0;
    if (off) return;
    const u32 step = wide ? 2 : 1;
    u32 first = 0, l = 1, r = 1, u = 1, d = 1;
    for (u32 i = 0; i < k; i += step) {
        const float *p = (const float *)(const void *)w[i];
        l &= p[1] < -ROOM; r &= p[1] > 640.0f + ROOM; u &= p[2] < -ROOM; d &= p[2] > 480.0f + ROOM;
        if (!(w[i][0] >> 28 & 1)) continue;
        if (!*mid && (l | r | u | d)) for (u32 e = first; e < i; e += step) w[e][0] |= 0x10000000u;
        *mid = 0; first = i + step; l = r = u = d = 1;
    }
    if (first < k) *mid = 1;
}
static void give(const u32 *w, u32 k, int way, u32 q, u32 kind)
{
    (void)q; (void)kind;
#ifdef SH4_TR_CHECK
    /* (words 6 and 7 of plain strips are stored once, at the start: von_k_01d6c0) */
    if (sh4_wlog_on) for (u32 i = 0; i < k; i++) for (u32 e = 0; e < (kind == PLAIN ? 6 : 8); e++) sh4_wlog(q + 32 * i + 4 * e, 4, w[8 * i + e]);
#endif
    if (way == TO_RAM) memcpy(P(0x0C000000u | (q & 0x03FFFFFFu)), w, 32 * k);
    else if (way == TO_CORE) von_emit(w, k);
    else if (way != TO_QUEUE || !von_put(w, 32 * k)) for (u32 i = 0; i < k; i++) pvr_ta_write32(w + 8 * i);
}
static void turn_all(const struct strips *j, int way, int worker)
{
    static __attribute__((aligned(32))) u32 hold[2][HOLD][8];        /* (two threads at most: the worker's, the game's) */
    u32 (*w)[8] = hold[worker];
    const char *s = j->src;
    const u32 shiny = j->kind == SHINY;
    const float *const table = shiny ? P(j->table) : 0;
    int mid = 0;
    u32 k = 0, q = j->q, pcw = j->kind == LIT ? q + 32 : q - 32;
#ifdef NEON
    const float32x4_t m0 = vld1q_f32(j->m), m1 = vld1q_f32(j->m + 4), m2 = vld1q_f32(j->m + 8), m3 = vld1q_f32(j->m + 12);
#endif
    if (j->threes) s += 4;
    for (u32 left = j->n; left;) {
        s32 n = 3;
        if (!j->threes) n = *(const s32 *)s, s += 4;
        do {
            const float *v;
            if (*(const u32 *)s & 1) { v = (const float *)s; s += 32; }
            else { v = (const float *)(s + 8 + *(const s32 *)(s + 4)); s += 8; }
            __builtin_prefetch(s + 32);
            if (!(*(const u32 *)s & 1) && n > 1) __builtin_prefetch(s + 8 + *(const s32 *)(s + 4));
            if (k == HOLD) { if (way != TO_RAM) unseen(w, k, 0, &mid); give(w[0], k, way, q - 32 * k, j->kind); k = 0; }
            u32 *o = w[k++];
            float t[4];
#ifdef NEON
            const float32x4_t p = vld1q_f32(v);
            float32x4_t r = vmulq_lane_f32(m0, vget_low_f32(p), 0);
            r = vmlaq_lane_f32(r, m1, vget_low_f32(p), 1);
            r = vmlaq_lane_f32(r, m2, vget_high_f32(p), 0);
            r = vaddq_f32(r, m3);
            t[0] = vgetq_lane_f32(r, 0); t[1] = vgetq_lane_f32(r, 1); t[2] = vgetq_lane_f32(r, 2);
#else
            { const float p[4] = { v[0], v[1], v[2], 1.0f }; if (SH4_FAST_V) pnd_ftrv_fast(j->m, p, t); else sa_ftrv(j->m, p, t); }
#endif
            const float d = 1.0f / t[0];
            left--;
            /* (the parameter's word is the queue's own address, halved for the strip's last: its top bits are a vertex's, and nothing reads the others) */
            if (n == 1) o[0] = (u32)((s32)(j->kind == PLAIN ? q + 24 : q + 32) >> 1);
            else o[0] = j->kind == PLAIN ? q + 24 : pcw;
            pcw = q;
            o[1] = fbits(t[1] * d); o[2] = fbits(t[2] * d); o[3] = fbits(d);
            memcpy(o + 4, v + 6, 8);
            if (j->kind == PLAIN) o[6] = 0x3F800000u, o[7] = 0;
            else {
                const float nl[4] = { v[4], v[5], v[3], 0.0f };
                float a = dot4(nl, j->light), shine = 0.0f, l = j->light[3];
                if (a > 0.0f) {
                    if (shiny) {
                        const float nh[4] = { v[4], v[5], v[3], a }, h[4] = { j->half[0], j->half[1], j->half[2], 0.0f };
                        const s32 i = ftrc(dot4(nh, h));
                        if (i > 309) memcpy(&shine, (const char *)table + (u32)i * 4, 4);
                    }
                    l += a;
                }
                o[6] = fbits(l); o[7] = fbits(shine);
            }
            q += 32;
        } while (--n);
        if (!j->threes) s += 4;                  /* the next strip's flags */
    }
    if (k && way != TO_RAM) unseen(w, k, 0, &mid);
    if (k) give(w[0], k, way, q - 32 * k, j->kind);
    if (!worker) for (u32 i = k > 2 ? k - 2 : 0; i < k; i++) memcpy(hw_sq_kept[((q >> 5) - (k - i)) & 1], w[i], 32);
}
uint32_t von_model_run(const void *job)
{
    const struct strips *j = job;
    turn_all(j, j->ram ? TO_RAM : TO_CORE, 1);
    return j->ram ? 0 : j->n;
}
/* 8C01D6C0 */
uint32_t von_place(void);
void von_wait_for(uint32_t place);
#define SENT 1024u                               /* as many as the queue holds */
static struct { u32 at, place, lo, hi; } sent[SENT];     /* lo to hi: all the corners the job reads, also those its strips take from elsewhere */
static inline void reach(const u32 *s, u32 at, const u32 *first, u32 *lo, u32 *hi)      /* a corner told by where it is */
{
    const u32 v = at + 4 + (u32)(s - first) * 4 + 8 + s[1];
    if (v < *lo) *lo = v;
    if (v + 32 > *hi) *hi = v + 32;
}
static u32 n_sent;
/* 2026-12-31: a model bent and drawn several times a picture (each zombie's parts, chapter 3's street of the arcade another game: 9 waits and 3.2 of 16 ms a picture): the game had to wait
   until the worker had read it before it could bend it again. A model that was waited for once is from then on handed over as a copy: the job reads that, and nobody waits. The ring's sixteen
   parts: before one is used again the last job that reads it is done. PND_HAND=0: off, 2: every model (a test) */
extern unsigned long port_frames;
#define HAND_PART 0x20000u
static __attribute__((aligned(64))) char hand_ring[16][HAND_PART];
static u32 hand_place[16], hand_used[16], hand_now, hand_at, again[1024]; static unsigned long hand_n, hand_bytes;
static void again_wait(u32 i) { const u32 a = sent[i].at; if (a) again[a >> 5 & 1023] = a; von_wait_for(sent[i].place); }
static const char *hand_over(u32 start, u32 *lo, u32 *hi)       /* lo to hi: all it reads; both 0 when copied */
{
    static int mode = -1;
    if (mode < 0) { const char *e = getenv("PND_HAND"); mode = e ? atoi(e) : 1; }
    const u32 from = *lo & ~31u, n = *hi - from;
    if (!mode || (mode < 2 && again[start >> 5 & 1023] != start) || n > 0x10000u) return P(start);
    if (hand_at + n > HAND_PART) {
        hand_now = (hand_now + 1) & 15; hand_at = 0;
        if (hand_used[hand_now]) von_wait_for(hand_place[hand_now]);
        hand_used[hand_now] = 0;
    }
    if (hand_n == 0 || hand_n == 9999) fprintf(stderr, "day_kernel: %lu models handed to the worker as copies, %lu KB, picture %lu\n", hand_n + 1, hand_bytes >> 10, port_frames);
    char *const to = hand_ring[hand_now] + hand_at;
    memcpy(to, P(from), n);
    hand_at += (n + 63) & ~63u; hand_n++; hand_bytes += n;
    *lo = *hi = 0;
    return to + (start - from);
}
static void note_sent(u32 start, u32 lo, u32 hi)
{
    const u32 i = n_sent++ % SENT, place = von_place();
    if (!hi) hand_place[hand_now] = place, hand_used[hand_now] = 1;
    sent[i].at = hi ? start : 0; sent[i].place = place; sent[i].lo = lo & 0x1FFFFFFFu; sent[i].hi = hi & 0x1FFFFFFFu;
}
static unsigned long declined[8], shiny_calls;
__attribute__((destructor)) static void told(void)
{
    if (getenv("VON_WORKER_STATS")) fprintf(stderr, "8C01D6C0 left to the translation: %lu state, %lu address, %lu the queue's, %lu count, %lu list; %lu shiny calls\n", declined[0], declined[1], declined[2], declined[3], declined[4], shiny_calls);
}
#define NO(i) do { declined[i]++; return 0; } while (0)
#define SHINY_R14 (at - 32)
static int strips_go(const u32 threes)
{
    if (!on()) NO(0);
    const u32 start = sh4c.r[4], q = sh4c.r[6], r8 = sh4c.r[8];
    const u32 kind = !r8 ? LIT : (r8 & 1) ? PLAIN : SHINY;
    if (kind == SHINY && ++shiny_calls % 5000 == 1 && getenv("VON_WORKER_STATS")) fprintf(stderr, "shiny calls by hand: %lu\n", shiny_calls);
#define SHINE_OK(r8) (!((r8) & 3) && SH4_RAM1(r8))
    if (!SH4_RAM1(start) || q >> 26 != 0xE0000000u >> 26 || (q & 31) || (kind == SHINY && !SHINE_OK(r8))) { static int n; if (n++ < 12) fprintf(stderr, "8C01D6C0: r4 %08X r6 %08X r8 %08X\n", start, q, r8); NO(1); }
    const u32 qacr = *(const u32 *)GA(0xFF000038u) & 0x1C, ram = qacr == 0x0C;
    if (qacr != (*(const u32 *)GA(0xFF00003Cu) & 0x1C) || !(ram || (qacr == 0x10 && !(q & 0x01800000u)))) NO(2);
    /* where the list goes on, and how many vertices there are */
    u32 at = start, total = 0, flags, last = 0, lo = start, hi = start;
    for (;;) {
        const u32 n = threes ? 3 * W(at) : W(at);
        if (n - 1 >= 4096) NO(3);
        const u32 *s = P(at + 4);
        const u32 *const first = s;
        for (u32 i = n; i; i--) {
            __builtin_prefetch(s + 32);          /* (nothing here but waiting for each corner's memory: 7 of 16 ms in the arcade's chapter 3; the A9 fetches four lines at once) */
            const u32 *next = s + ((s[0] & 1) ? 8 : 2);
            if (!(s[0] & 1)) reach(s, at, first, &lo, &hi);
            if (i == 1) last = (s[0] & 1) ? (u32)(s - first) * 4 + at + 4 : (u32)(next - first) * 4 + at + 4 + s[1];
            s = next;
        }
        total += n;
        at += 4 + (u32)(s - first) * 4;
        if (total > 16384 || !SH4_RAM1(at)) NO(4);
        flags = W(at);
        if (threes || (s32)flags <= 0 || !(flags & 128)) break;
        at += 4;
    }
    struct strips here, *j = &here;
    const int plain = pvr_ta_plain() && !pvr_ta_raw_on(), later = (ram || plain || von_check) && von_worker_on();
    if (at > hi) hi = at;
    const char *const src = later ? hand_over(start, &lo, &hi) : P(start);
    if (later) j = von_job();
    j->src = src;
    memcpy(j->m, sh4c.xf, 64);
    memcpy(j->light, sh4c.fr + 12, 16); memcpy(j->half, sh4c.fr + 8, 16);
    j->at = start; j->table = r8; j->kind = kind; j->q = q; j->n = total; j->ram = ram; j->threes = threes;
    if (kind == PLAIN) for (u32 i = 0; i < 2; i++) {
        SH4_WLOG(q - 8 + 32 * i, 4, 0x3F800000u); SH4_WLOG(q - 4 + 32 * i, 4, 0);
        hw_sq_kept[i][6] = 0x3F800000u; hw_sq_kept[i][7] = 0;
    }
    if (later) {
        if (von_check) here = *j;
        von_job_send();
        note_sent(start, lo, hi);
        if (ram) von_ram_jobs = 1;
        else if (von_check) { von_muted = 1; turn_all(&here, TO_QUEUE, 0); von_muted = 0; }
    } else turn_all(j, ram ? TO_RAM : plain ? TO_QUEUE : TO_FLUSH, 0);
    sh4c.r[4] = at; sh4c.r[5] += 32 * total; sh4c.r[6] = q + 32 * total;
    sh4c.r[0] = flags; if (threes) sh4c.r[9] = 0;
    sh4c.r[14] = kind == PLAIN ? W(at + 4) : kind == SHINY ? (threes ? at : SHINY_R14) : (total & 1) ? last + 24 : W(at + 4);
    sh4_budget -= 20 + 30 * (int)total;
    sh4c.pc = sh4c.pr;
    return 1;
}
int von_k_01d6c0(void) { return strips_go(0); }
/* 8C01A644(to, value, how many) */
int von_k_01a644(void)
{
    const u32 to = sh4c.r[4], n = sh4c.r[6];
    if (!on() || !SH4_RAM1(to) || n > 0x01000000u || !SH4_RAM1(to + n)) return 0;
#ifdef SH4_TR_CHECK
    for (u32 i = 0; i < n; i++) SH4_WLOG(to + i, 1, sh4c.r[5]);
#endif
    memset(P(to), (int)(sh4c.r[5] & 255), n);
    sh4c.r[0] = to;
    sh4_budget -= 8 + (int)(n < 100000 ? n * 2 : 200000);
    sh4c.pc = sh4c.pr;
    return 1;
}
/* the compiler's own calls: r1 by r0, both signed; every other register kept. By 0: the original's (an error number) */
int von_k_01a028(void)
{
    const s32 a = (s32)sh4c.r[1], b = (s32)sh4c.r[0];
    if (!b || b == -1 || !on()) return 0;
    sh4c.r[0] = sh4c.r[1] = (u32)(a / b);
    sh4_budget -= 78;
    sh4c.pc = sh4c.pr;
    return 1;
}
int von_k_01a1d4(void)
{
    const s32 a = (s32)sh4c.r[1], b = (s32)sh4c.r[0];
    if (!b || b == -1 || !on()) return 0;
    sh4c.r[0] = (u32)(a % b);
    sh4_budget -= 88;
    sh4c.pc = sh4c.pr;
    return 1;
}
/* it writes the reflections' place on the texture into the model's own points: a car drawn before from the same model has to be out first */
int von_k_049890(void)
{
    const u32 lo = sh4c.r[4];
    u32 hi = lo + 24;
    if (!n_sent || !SH4_RAM1(lo)) return 0;
    for (int i = 0; i < 4096 && SH4_RAM1(hi) && W(hi); i++) hi += 80 + W(hi + 76);
    for (u32 k = 0; k < SENT && k < n_sent; k++) {       /* the last sent first */
        const u32 i = (n_sent - 1 - k) % SENT;
        if (sent[i].at - lo < hi - lo) { again_wait(i); break; }
    }
    return 0;
}
/* the music's feeder (8C0439B6 -> 8C1C61F6, the ADX library's server): the game calls it once a picture, before its wait for the V-blank. With pictures of two or more
   V-blanks it decodes too little and the tune runs dry: slow and choppy. So once for each V-blank since the last picture: it comes back here by the return address.
   PND_MUSIC_ONCE=1: the game's own way. PND_TEST_SLOW=us: every picture that much later (tests) */
#include <unistd.h>
/* PND_MUSIC_STATS=1: how many V-blanks lay between two calls, at the end */
static unsigned long gaps[8];
static void gaps_say(void) { fprintf(stderr, "day_music: V-blanks between calls 0:%lu 1:%lu 2:%lu 3:%lu 4:%lu 5:%lu 6:%lu more:%lu\n", gaps[0], gaps[1], gaps[2], gaps[3], gaps[4], gaps[5], gaps[6], gaps[7]); }
int von_k_0439b6(void)
{
    extern unsigned long port_vsyncs;
    static unsigned long last; static int more = -1, once, slow, count; static u32 back;
    if (more < 0) { const char *e = getenv("PND_MUSIC_ONCE"), *t = getenv("PND_TEST_SLOW"); once = e && atoi(e); slow = t ? atoi(t) : 0; more = 0; if (getenv("PND_MUSIC_STATS")) count = 1, atexit(gaps_say); }
    if (more > 0 && sh4c.pr == 0x8C0439B6u) { if (!--more) sh4c.pr = back; return 0; }
    more = 0;                                        /* (a new picture, whatever became of the last) */
    if (slow) usleep((useconds_t)slow);
    const unsigned long now = port_vsyncs, n = now - last; last = now;
    if (count) gaps[n > 7 ? 7 : n]++;
    if (!once && n > 1) { more = n > 4 ? 3 : (int)n - 1; back = sh4c.pr; sh4c.pr = 0x8C0439B6u; }
    return 0;
}
#endif
#ifdef PORT_DAYTONA
int aim_osd(const char *name) __attribute__((weak));
/* the OSD's page Cheats (osd.txt), for tests DAY_CHEATS=1 all cars, 2 infinite time, 3 both; both may change while the game runs */
static int cheat(const char *name, int bit)
{
    static int asked = -1;
    if (asked < 0) asked = getenv("DAY_CHEATS") ? atoi(getenv("DAY_CHEATS")) : 0;
    return (asked & bit) || (aim_osd && aim_osd(name) > 0);
}
/* 8C06D0CA(car, step): the next of the ten cars that the player has (8C2903C0, a bit a car, 0F at first; it goes into the save). All cars: simply the next one.
   The save's own word is not touched: switched off, only the earned ones are there again */
int von_k_06d0ca(void)
{
    if (!cheat("allcars", 1)) return 0;
    const int car = (int8_t)sh4c.r[4], n = (car + (int)sh4c.r[5] + 10) % 10;
    if (n < 0) return 0;
    sh4c.r[0] = (u32)n;
    sh4c.pc = sh4c.pr;
    return 1;
}
/* always first: 8C0553C6 sorts the cars (their records' addresses from 8C265084 on, the player's record 8C344150) by how far they are (+60h),
   the highest first, and writes each one's place (+70h). For the sort the player has the most; the true number comes back after it, so that laps and the finish stay as they are */
static s32 first_was, first_set; static int first_on;
static void first_back(void)
{
    s32 *const left = (s32 *)P(0x0C3441B0u);
    if (first_on && *left == first_set) *left = first_was;
    first_on = 0;
}
int von_k_0553c6(void)
{
    s32 *const left = (s32 *)P(0x0C3441B0u);
    first_back();
    if (!cheat("first", 4)) return 0;
    first_was = *left; first_set = 100000; *left = first_set; first_on = 1;
    return 0;                                   /* (the game's own sort follows) */
}
/* infinite time, at every picture's start (pvr.c): the race's clock, 8C264094, 64 to the second it shows, one down a picture; what a checkpoint adds stays */
void day_cheats(void)
{
    static s32 was;
    s32 *const left = (s32 *)P(0x0C264094u);
    if (cheat("inftime", 2) && was > 0 && *left < was && was - *left <= 8) *left = was;
    was = *left;
    first_back();
}
#endif
