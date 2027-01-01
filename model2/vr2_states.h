// vr2_states.h: a picture with too many states. The SPEC VR2 core keeps 2,048 a picture (its SPEC_VR2.md, "Limits"); beyond that it draws polygons with another's texture and colour: lettering gone, black parts, pieces of other textures.
// A state is counted whenever a polygon's words differ from the one's before, and a busy Model 2 picture has 2,800 polygons but only some 240 different states. The opaque ones keep the board's order, one over the other;
// so one moves forward to the last with its own state only if it touches none of those between. Knows no game. Nothing is done to a picture below the limit
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>
namespace rt {
class FewerStates {
    struct P { float x0, y0, x1, y1; uint32_t s[4]; uint32_t at, n; int32_t next, prev; }; std::vector<P> p_; std::vector<uint32_t> o_;
public:
    static constexpr uint32_t MOST = 2048, AIM = 2000; uint32_t before = 0, after = 0, read = 0;      // of the last picture: its states, those left, and how many polygons were looked at
    // counted: the picture's states as vr2_scene counted them (vr2_states), plus some for what is not in it; ta: the picture's words. The first list (the opaque one) is read from its beginning on only until
    // enough is saved, and only that part is written again, at the same length (the whole list read and written cost 7 ms on the MiSTer: it does not stay in the processor's cache)
    void look(std::vector<uint32_t> &ta, uint32_t counted) {
        before = after = counted; read = 0; if (counted <= AIM) return; const uint32_t need = counted - AIM + 10; uint32_t saved = 0; if (p_.size() < 4096) p_.resize(4096);
        size_t i = 0; int32_t n = 0, tail = -1; const size_t size = ta.size();
        while (i + 8 <= size && saved < need && n < 4096) { const uint32_t *w = &ta[i]; if (w[0] >> 29 != 4) break;
            P &q = p_[size_t(n)]; q.at = uint32_t(i); q.s[0] = w[0], q.s[1] = w[1], q.s[2] = w[2], q.s[3] = w[3]; i += 8; float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
            while (i + 8 <= size && ta[i] >> 29 == 7) { float x, y; std::memcpy(&x, &ta[i + 1], 4), std::memcpy(&y, &ta[i + 2], 4); x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y); i += 8; }
            q.x0 = x0, q.y0 = y0, q.x1 = x1, q.y1 = y1, q.n = uint32_t(i - q.at);
            int32_t to = tail; for (int32_t c = 0, b = tail; c < 64 && b >= 0; c++, b = p_[size_t(b)].prev) { const P &a = p_[size_t(b)]; if (a.s[2] == q.s[2] && a.s[3] == q.s[3] && a.s[0] == q.s[0] && a.s[1] == q.s[1]) { to = b; break; } if (x1 + 1 >= a.x0 && a.x1 + 1 >= x0 && y1 + 1 >= a.y0 && a.y1 + 1 >= y0) break; }
            q.prev = to, q.next = to >= 0 ? p_[size_t(to)].next : -1; if (to >= 0) p_[size_t(to)].next = n; if (q.next >= 0) p_[size_t(q.next)].prev = n; else tail = n; saved += to != n - 1 && q.next >= 0; n++; }
        read = uint32_t(n); after = counted - saved; if (!saved) return;
        // from the first one that is not in its old place on
        int32_t k = 0, t = 0; while (k >= 0 && k == t) k = p_[size_t(k)].next, t++; if (k < 0) return; const size_t from = p_[size_t(t)].at; if (o_.size() < i - from) o_.resize(i - from); uint32_t *o = o_.data();
        for (; k >= 0; k = p_[size_t(k)].next) { const P &q = p_[size_t(k)]; std::memcpy(o, &ta[q.at], q.n * 4); o += q.n; } std::memcpy(&ta[from], o_.data(), size_t(o - o_.data()) * 4);
    }
    // all states of a picture, for tests
    static uint32_t count(const std::vector<uint32_t> &ta) { uint32_t n = 0, last[4] = {}, kind = 4; for (size_t i = 0; i + 8 <= ta.size();) { const uint32_t t = ta[i] >> 29; if (t == 4 || t == 5) kind = t, n += std::memcmp(last, &ta[i], 16) != 0, std::memcpy(last, &ta[i], 16); i += t == 7 && kind == 5 ? 16 : 8; } return n; }
};
// The same before the list is written (raster_vr2.cpp): only the order of the opaque polygons' numbers changes, nothing is read back from memory. How many states there will be is not known yet: taken from the picture before,
// with one more for each polygon more. Two polygons with the same header words and light have the same state. look() above stays for what this does not catch
struct Regroup { uint32_t polys = 0, states = 0, saved = 0; };
inline Regroup regroup;
template <class Polys, class Order> [[gnu::noinline]] void fewer_states(const Polys &polys, Order &order, uint32_t last) noexcept {
    constexpr uint32_t AIM = 1940, N = 4096; struct P { float x0, y0, x1, y1; uint64_t a; uint32_t b, i; int32_t next, prev; }; static P p[N]; const uint32_t all = uint32_t(polys.size()), would = last + regroup.saved + (all > regroup.polys ? all - regroup.polys : 0); regroup.polys = all, regroup.saved = 0;
    if (would <= AIM || order.size() > N) return; const uint32_t need = would - AIM; uint32_t n = 0, saved = 0; int32_t tail = -1; const uint32_t end = uint32_t(order.size());
    for (; n < end && saved < need; n++) { const auto &g = polys[order[n]]; P &q = p[n]; q.i = order[n]; q.a = uint64_t(g.texheader[0]) | uint64_t(g.texheader[1]) << 16 | uint64_t(g.texheader[2]) << 32 | uint64_t(g.texheader[3]) << 48, q.b = g.luma;
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; for (int k = 0; k < g.num_vertices; k++) { const float r = 1 / (g.v[k].p[0] + 1e-30f), x = float(g.center[0]) + g.v[k].x * r, y = g.v[k].y * r - float(g.center[1]); x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y); } q.x0 = x0, q.y0 = y0, q.x1 = x1, q.y1 = y1;
        int32_t to = tail; for (int32_t c = 0, b = tail; c < 64 && b >= 0; c++, b = p[b].prev) { const P &a = p[b]; if (a.a == q.a && a.b == q.b) { to = b; break; } if (x1 + 1 >= a.x0 && a.x1 + 1 >= x0 && y1 + 1 >= a.y0 && a.y1 + 1 >= y0) break; }
        q.prev = to, q.next = to >= 0 ? p[to].next : -1; if (to >= 0) p[to].next = int32_t(n); if (q.next >= 0) p[q.next].prev = int32_t(n); else tail = int32_t(n); saved += q.next >= 0; }
    uint32_t o = 0; for (int32_t k = n ? 0 : -1; k >= 0; k = p[k].next) order[o++] = p[k].i; regroup.saved = saved;
}
}
