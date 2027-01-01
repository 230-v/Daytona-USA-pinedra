// line_fit.cpp: the racing line's heights and tilt from the road itself: a race is run, and under each place of the line, seen ahead in many pictures, the road's polygons are measured (the middle value counts: cars come and go).
// The computer car's own height, which line.cpp writes down, lies under the road in banked bends. IMAGES NVRAM SCRIPT IN OUT PICTURES
#define private public
#include "runtime/game_loop.h"
#undef private
#include "racing_line.h"
#include "tools/common/input_script.h"
#include "tools/common/nvram.h"
#include <algorithm>
#include <memory>
int main(int c, char **v) {
    if (c < 7) return 2; struct Q { float x, h, z, s, t; }; std::vector<Q> p; { FILE *f = std::fopen(v[4], "r"); Q a; while (f && std::fscanf(f, "%f %f %f %f %f", &a.x, &a.h, &a.z, &a.s, &a.t) == 5) p.push_back(a); if (f) std::fclose(f); } const int N = int(p.size()); if (N < 20) return 3;
    auto g = std::make_unique<rt::GameLoop>(v[1]); tools::load_nvram(*g, v[2]); g->board().video().set_external_3d(true); tools::Script s; s.load(v[3]); uint32_t most = 0; std::vector<std::vector<float>> got(size_t(N) * 3);
    for (int f = 1, E = std::atoi(v[6]); f <= E; f++) { rt::geo_cameras_n = 0; g->run_frame(s.at(g->board().frame())); g->board().io().drive_commands.clear(); if (g->sound()) g->sound()->take_fm(), g->sound()->take_pcm(); if (daytona::hold(g->board(), most) != daytona::RACE || f % 5) continue;
        float car[3]; for (int i = 0; i < 3; i++) { const uint32_t w = g->board().read_dword(0x50519c + 4 * uint32_t(i)); std::memcpy(&car[i], &w, 4); } const rt::GeoCamera *k = daytona::RacingLine::camera(car); if (!k) continue; const float *m = k->m;
        int at = 0; float d = 1e9f; for (int i = 0; i < N; i++) { const float e = std::hypot(p[i].x - car[0], p[i].z - car[2]) + std::fabs(p[i].h - car[1]); if (e < d) d = e, at = i; } if (d > 40) continue;
        for (int n = 3; n < 16; n++) for (int side = 0; side < 3; side++) { const int i = (at + n) % N; const Q &a = p[i], &b = p[(i + N - 1) % N], &e = p[(i + 1) % N]; const float L = std::hypot(e.x - b.x, e.z - b.z) + 1e-6f, tx = (e.x - b.x) / L, tz = (e.z - b.z) / L, S = float(side - 1), x = a.x + tz * S, z = a.z - tx * S;
            float o[3], u[3]; for (int j = 0; j < 3; j++) o[j] = x * m[j] + a.h * m[3 + j] + z * m[6 + j] + m[9 + j], u[j] = m[3 + j]; if (o[2] < 3) continue; float best = -1e9f;
            for (const auto &q : g->board().video().gpu_polys()) { if (q.texheader[0] >> 15 & 1 || q.num_vertices < 3) continue; float w[8][3]; for (int j = 0; j < q.num_vertices; j++) w[j][0] = q.v[j].x / k->fx, w[j][1] = q.v[j].y / k->fy, w[j][2] = q.v[j].p[0];
                for (int j = 1; j + 1 < q.num_vertices; j++) { float A[3], B[3], C[3]; for (int i = 0; i < 3; i++) A[i] = w[j][i] - w[0][i], B[i] = w[j + 1][i] - w[0][i], C[i] = o[i] - w[0][i]; const float n[3] = {A[1] * B[2] - A[2] * B[1], A[2] * B[0] - A[0] * B[2], A[0] * B[1] - A[1] * B[0]}, l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]), D = n[0] * u[0] + n[1] * u[1] + n[2] * u[2]; if (l < 1e-5f || std::fabs(D) < 0.6f * l) continue;
                    const float t = -(n[0] * C[0] + n[1] * C[1] + n[2] * C[2]) / D; if (std::fabs(t) > 1.2f) continue; float R[3]; for (int i = 0; i < 3; i++) R[i] = C[i] + u[i] * t; auto dot = [](const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }; const float aa = dot(A, A), ab = dot(A, B), bb = dot(B, B), ra = dot(R, A), rb = dot(R, B), q = aa * bb - ab * ab, r = (ra * bb - rb * ab) / q, s = (rb * aa - ra * ab) / q; if (r >= 0 && s >= 0 && r + s <= 1) best = std::max(best, t); } }
            if (best > -10) got[size_t(i) * 3 + size_t(side)].push_back(a.h + best); } }
    std::vector<Q> o = p; int none = 0; float worst = 0, sum = 0; std::vector<char> ok(size_t(N), 0); auto mid = [](std::vector<float> &a) { std::nth_element(a.begin(), a.begin() + long(a.size() / 2), a.end()); return a[a.size() / 2]; };
    for (int i = 0; i < N; i++) { auto *q = &got[size_t(i) * 3]; if (q[0].size() < 5 || q[1].size() < 5 || q[2].size() < 5) { none++; continue; } const float l = mid(q[0]), h = mid(q[1]), r = mid(q[2]); if (std::fabs((r - l) / 2 - p[i].t) > 0.35f || std::fabs((l + r) / 2 - h) > 0.1f) { none++; continue; } o[i].h = h, o[i].t = (r - l) / 2, ok[i] = 1; worst = std::max(worst, std::fabs(h - p[i].h)), sum += h - p[i].h; }
    // places not seen: between their neighbours, by the difference to the car's height
    for (int i = 0; i < N; i++) if (!ok[i]) { int a = 1, b = 1; while (a < N && !ok[(i + N - a) % N]) a++; while (b < N && !ok[(i + b) % N]) b++; if (a >= N) break; const int A = (i + N - a) % N, B = (i + b) % N; const float t = float(a) / float(a + b); o[i].h = p[i].h + (o[A].h - p[A].h) * (1 - t) + (o[B].h - p[B].h) * t; o[i].t = o[A].t * (1 - t) + o[B].t * t; }
    FILE *f = std::fopen(v[5], "w"); for (auto &a : o) std::fprintf(f, "%.3f %.3f %.3f %.0f %.4f\n", a.x, a.h, a.z, a.s, a.t); std::fclose(f); std::printf("%d places, %d not seen, the road %.2f above the line on average, %.2f at most\n", N, none, sum / float(std::max(1, N - none)), worst);
}
