/* day_ai.c (Dreamcast Daytona USA, 2026-12-29): DAY_AI=N: from frame N on player 1 drives as the game is meant to be driven, for tests. The computer's cars show the way:
   where each piece of the track is passed, and how fast; the player follows that line, brakes where they are slower, and pulls out to pass. Works on every track, as nothing
   of it is written down here. Uses the controller only (the stick, R: accelerate, L: brake). Outside a race A and Start by turns.
   The cars' records, 780 bytes apart, from 8C344168 (the player's first): +0 the piece of the track, +4 x, +8 y, +C z, +10 the way it points (upper 16 bits: 0 is +z, 4000h +x) */
#include "port.h"
#ifdef PORT_DAYTONA
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
void state_ask(const char *file);
#define CAR0 0x8C344168u
#define STEP 780u
#define CARS 40
#define PIECES 2048
static uint32_t W(uint32_t a) { uint32_t v; memcpy(&v, (const void *)(uintptr_t)PORT_CANON(a), 4); return v; }
static float F(uint32_t a) { float f; memcpy(&f, (const void *)(uintptr_t)PORT_CANON(a), 4); return f; }
static struct { float x, z, v; int n; } way[PIECES];
static struct { float x, z, v; int s; } was[CARS];
/* DAY_AI_TRAIL=1: the line is the path one of the computer's cars has driven, a point every 3 metres, instead of the pieces by their numbers (which some courses do not have in order) */
#define TRAIL 6000
static struct { float x, z, v; } tr[TRAIL]; static int tn, tcar;
static void trail_add(void)
{
    if (!tcar) { float b = 0; for (int i = 1; i < CARS; i++) if (was[i].v > b && was[i].v < 8) b = was[i].v, tcar = i; if (!tcar) return; }
    const float x = was[tcar].x, z = was[tcar].z, v = was[tcar].v;
    if (tn >= TRAIL || !(v < 8)) return;
    if (tn) { const float d = hypotf(x - tr[tn - 1].x, z - tr[tn - 1].z); if (d < 3) return; if (d > 40) { tn = 0; return; } }
    tr[tn].x = x, tr[tn].z = z, tr[tn++].v = v;
    if (tn == 120) for (int i = 0; i < 119; i++) tr[i].v = v;       /* (the start from standing: no reason to be slow there in the next lap) */
}
int day_ai(unsigned long frame, uint32_t *on, int *x, int *y, int *l, int *r)
{
    static long from = -1;
    static unsigned long last, still, raced;
    static int sx, sl, sr, stuck, top; static uint32_t so; static float side, sign = -1; static int votes;      /* votes: which way the pieces count (reversed courses: down), by what the computer's cars do */
    if (from < 0) { from = getenv("DAY_AI") ? atol(getenv("DAY_AI")) : 0; if (getenv("DAY_AI_SIGN")) sign = (float)atof(getenv("DAY_AI_SIGN")); }
    if (!from || frame < (unsigned long)from) return 0;
    if (frame == last) { *on = so, *x = sx, *y = 0, *l = sl, *r = sr; return 1; }
    const float dt = (float)(frame - last); last = frame;
    int moving = 0, near = 0, ahead = 0;
    const uint32_t me = W(CAR0);
    const float px = F(CAR0 + 4), pz = F(CAR0 + 12);
    const float pv = hypotf(px - was[0].x, pz - was[0].z) / dt;
    for (int i = 1; i < CARS; i++) {
        const uint32_t a = CAR0 + STEP * (uint32_t)i, s = W(a);
        const float cx = F(a + 4), cz = F(a + 12), v = hypotf(cx - was[i].x, cz - was[i].z) / dt;
        was[i].x = cx, was[i].z = cz, was[i].v = v;
        if (s >= PIECES || !(v > 0.05f && v < 8)) continue;
        moving++;
        { const int step = (int)s - was[i].s; was[i].s = (int)s; if (step && step > -8 && step < 8) votes += step > 0 ? votes < 200 : -(votes > -200); }
        if ((int)s > top) top = (int)s;
        if (way[s].n < 8) way[s].n++;
        const float k = 1.0f / (float)way[s].n;
        way[s].x += (cx - way[s].x) * k, way[s].z += (cz - way[s].z) * k, way[s].v += (v - way[s].v) * k;
        if (hypotf(cx - px, cz - pz) < 60) near++;
    }
    was[0].x = px, was[0].z = pz;
    so = 0, sx = sl = sr = 0;
    if (moving < 3 || me >= PIECES) {
        still++;
        if (still > 60) { const unsigned long c = frame % 100; if (c < 4) so = 4; else if (c >= 50 && c < 54) so = 8; if (getenv("DAY_AI_DOWN")) { const unsigned long d = frame % 200; so = still < 3000 ? (d % 100 < 4 ? 4 : 0) : d < 4 ? 0x20 : d >= 100 && d < 104 ? 4 : 0; }      /* (a championship's car page between the rounds: a car, OK, down to START) */ memset(way, 0, sizeof way), top = 0, votes = 0, tn = 0, tcar = 0; }
        else sr = 255;
        *on = so, *x = 0, *y = 0, *l = 0, *r = sr;
        return 1;
    }
    /* DAY_AI_STATES=DIR:N: a save state at each race's start, DIR/raceN.st, the next N+1 ... */
    if (still > 60) { static int race = -1; const char *q = getenv("DAY_AI_STATES"), *c = q ? strrchr(q, ':') : 0;
        if (c) { if (race < 0) race = atoi(c + 1); char f[200]; snprintf(f, sizeof f, "%.*s/race%d.st", (int)(c - q), q, race++); fprintf(stderr, "day_ai: frame %lu: a race begins, %s\n", frame, f); state_ask(f); } }
    still = 0, raced++;
    /* the line some way ahead: further the faster; the pieces nobody has passed yet are skipped */
    const int n = top + 1;
    const float h = (float)(W(CAR0 + 16) >> 16) * (6.2831853f / 65536.0f), fx = sinf(h), fz = cosf(h);
    const float far = (raced < 420 ? 30.0f : 8.0f) + 14.0f * pv;
    float tx = px + 20 * fx, tz = pz + 20 * fz, vmax = 9;
    int found = 0;
    static int use = -1; if (use < 0) use = getenv("DAY_AI_TRAIL") != 0;
    if (use) {
        trail_add();
        int b = -1; float bd = 1e9f, arc = 0;
        for (int i = 0; i + 8 < tn; i++) { const float d = hypotf(tr[i].x - px, tr[i].z - pz); if (d < bd - 1) bd = d, b = i; }
        for (int i = b; i >= 0 && i + 1 < tn && arc < 260; i++) {
            arc += hypotf(tr[i + 1].x - tr[i].x, tr[i + 1].z - tr[i].z);
            if (!found && arc >= far) tx = tr[i + 1].x, tz = tr[i + 1].z, found = 1;
            /* no limit where the way is straight; in a bend its speed there, with room to brake */
            const int p0 = i > 8 ? i - 8 : 0, p1 = i + 9 < tn ? i + 9 : tn - 1;
            float turned = atan2f(tr[p1].x - tr[i].x, tr[p1].z - tr[i].z) - atan2f(tr[i].x - tr[p0].x, tr[i].z - tr[p0].z);
            while (turned > 3.14159f) turned -= 6.28319f;
            while (turned < -3.14159f) turned += 6.28319f;
            const float len = hypotf(tr[p1].x - tr[p0].x, tr[p1].z - tr[p0].z) * 0.5f + 0.1f;
            if (fabsf(turned) / len < 0.0016f) continue;
            const float v = sqrtf(tr[i + 1].v * tr[i + 1].v * 0.98f + 2 * 0.008f * arc);
            if (v < vmax) vmax = v;
        }
        if (!found) vmax = 0.5f;        /* in front of the car that shows the way: let it by */
    }
    for (int k = 1; !use && k < 60; k++) {
        const int s = (((int)me + (votes < 0 ? -k : k)) % n + n) % n;
        if (!way[s].n) continue;
        const float d = hypotf(way[s].x - px, way[s].z - pz);
        if (!found && d >= far) tx = way[s].x, tz = way[s].z, found = 1;
        /* what speed is right now, to be down to theirs there */
        const float v = sqrtf(way[s].v * way[s].v * 1.10f + 2 * 0.012f * d);
        if (v < vmax) vmax = v;
        if (d > 260) break;
    }
    /* DAY_AI_PIT=FROM:TO:M: between those pieces M metres beside the line, to its left (the pit road), no faster than V a picture; after piece 479 (the pit road itself) the stick N to the left */
    static int pit_a = -2, pit_b; static float pit_m, pit_v = 9, pit_n; static char pit_done;
    if (pit_a == -2) { pit_a = -1; const char *e = getenv("DAY_AI_PIT"); if (e) sscanf(e, "%d:%d:%f:%f:%f", &pit_a, &pit_b, &pit_m, &pit_v, &pit_n); }
    const int pit = pit_a >= 0 && ((int)me >= pit_a || (int)me <= pit_b) && raced > 900; if (pit && !pit_done) pit_done = 1, fprintf(stderr, "day_ai: frame %lu: to the pits at piece %u\n", frame, me);
    if (pit && vmax > pit_v) vmax = pit_v;
    /* a slower car in the way: past it on the side with more room */
    float want = 0;
    for (int i = 1; i < CARS; i++) {
        const float dx = was[i].x - px, dz = was[i].z - pz, f = dx * fx + dz * fz, q = dx * fz - dz * fx;
        if (f > 1 && f < 10 + 12 * pv && fabsf(q) < 2.6f && was[i].v < pv + 0.1f && was[i].v > 0.02f) { want = q > 0 ? -3.4f : 3.4f; ahead = 1; break; }
    }
    if (pit) want = pit_m;
    side += (want - side) * 0.06f;
    float dx = tx - px, dz = tz - pz; const float d = hypotf(dx, dz) + 0.01f;
    tx += side * dz / d, tz -= side * dx / d, dx = tx - px, dz = tz - pz;
    float e = atan2f(dx, dz) - h;
    while (e > 3.14159f) e -= 6.28319f;
    while (e < -3.14159f) e += 6.28319f;
    /* turned round (a spin, a crash): slowly, and keep to one side until it points along the track again; full throttle on full lock only goes in circles */
    static float turn; if (fabsf(e) < 0.7f) turn = 0; else if (fabsf(e) > 1.0f && !turn) turn = e > 0 ? 1.0f : -1.0f;
    if (turn) { if (e * turn < -1.6f) e += 6.28319f * turn; if (vmax > 0.38f) vmax = 0.38f; }
    if (raced < 300 && pv < 0.6f && fabsf(e) > 0.12f) e = e > 0 ? 0.12f : -0.12f;       /* (off the grid: straight on) */
    float st = sign * e * 420;
    sx = st > 127 ? 127 : st < -127 ? -127 : (int)st;
    if (pit && pit_n > 0 && ((int)me > 479 || (int)me <= pit_b)) sx = -(int)pit_n;
    if (pv > vmax + 0.03f) sl = pv > vmax + 0.12f ? 255 : 120; else sr = 255;
    stuck = pv < 0.05f ? stuck + 1 : 0;
    if (turn && !sl && pv > 0.25f) sr = 110;
    if (stuck > 90) { const int c = stuck % 240; sx = turn < 0 ? 127 : -127; if (c < 120) sx = -sx; sr = 255, sl = 0; }        /* against a wall: along it, one way and then the other */
    if (raced % (pit_a >= 0 ? 30 : 120) == 0) fprintf(stderr, "day_ai: frame %lu: piece %u of %d, %.2f a frame (%.2f right), off by %+.2f rad, stick %d, line %s, %d cars near, %d moving%s\n", frame, me, n, pv, vmax, e, sx, found ? "seen" : "none", near, moving, ahead ? ", passing" : "");
    *on = so, *x = sx, *y = 0, *l = sl, *r = sr;
    return 1;
}
#endif
