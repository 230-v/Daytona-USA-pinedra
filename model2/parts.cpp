// parts.cpp: the Model 2 engine's save states, part by part (see state.h). Knows no game. The engine's classes are alphanu1's (BSD-3); its caches and pointers are not kept but made again
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <typeinfo>
#include <vector>
#define private public
#define protected public
#include "runtime/game_loop.h"
#undef private
#undef protected
#include "state.h"
extern std::deque<std::pair<uint64_t, uint8_t>> snd_line;       // the bytes on their way to the sound board (sound_fast.py)
namespace rt::state {
static constexpr uint32_t MAGIC = 0x5332324du;     // "M22S": the second form, by names
struct File { uint32_t magic, board, bytes, sum; };
static uint32_t hash(const char *s) { uint32_t h = 2166136261u; while (*s) h = (h ^ uint8_t(*s++)) * 16777619u; return h; }
static uint32_t sum(const uint8_t *p, size_t n) { uint32_t a = 0x9e3779b9u, b = 0x85ebca6bu, w[2]; for (; n >= 8; p += 8, n -= 8) std::memcpy(w, p, 8), a = (a ^ w[0]) * 0x01000193u, b = (b + w[1]) * 0xcc9e2d51u ^ b >> 15; for (; n; n--) a = (a ^ *p++) * 0x01000193u; return a ^ (b << 7 | b >> 25); }
// the game a state belongs to: its program's words
static uint32_t board(GameLoop &g) { const auto &p = g.board_->img_.program; return sum(p.data(), std::min<size_t>(p.size(), 0x40000)); }
struct Bad : std::runtime_error { using std::runtime_error::runtime_error; };
class Parts {
public:
    enum How { Save, Check, Load } how; std::vector<uint8_t> out;
    explicit Parts(How h) : how(h) {}
    void read(const uint8_t *p, size_t n) { for (size_t at = 0; at < n;) { uint32_t h[2]; if (n - at < 8) throw Bad("a damaged state"); std::memcpy(h, p + at, 8); at += 8; if (h[1] > n - at) throw Bad("a damaged state"); in[h[0]] = {p + at, h[1]}; at += h[1]; } }
    bool has(const char *name) const { return in.count(hash(name)); }
    // plain memory
    void raw(const char *name, void *p, size_t n) {
        if (how == Save) { add(name, p, n); return; } const auto i = in.find(hash(name)); if (i == in.end()) return;
        if (i->second.second != n) throw Bad(std::string("a state of another version (") + name + ")"); if (how == Load) std::memcpy(p, i->second.first, n);
    }
    template <class T> void value(const char *name, T &v) { static_assert(std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>); raw(name, &v, sizeof v); }
    // a memory of fixed size
    template <class T> void memory(const char *name, std::vector<T> &v) { static_assert(std::is_trivially_copyable_v<T>); raw(name, v.data(), v.size() * sizeof(T)); }
    // a list whose length changes
    template <class T> void list(const char *name, std::vector<T> &v) {
        static_assert(std::is_trivially_copyable_v<T>); if (how == Save) { add(name, v.data(), v.size() * sizeof(T)); return; } const auto i = in.find(hash(name)); if (i == in.end()) return;
        if (i->second.second % sizeof(T)) throw Bad(std::string("a state of another version (") + name + ")"); if (how == Load) { v.resize(i->second.second / sizeof(T)); if (!v.empty()) std::memcpy(v.data(), i->second.first, i->second.second); }
    }
private:
    std::map<uint32_t, std::pair<const uint8_t *, uint32_t>> in; std::map<uint32_t, bool> had;
    void add(const char *name, const void *p, size_t n) { const uint32_t h[2] = {hash(name), uint32_t(n)}; if (had[h[0]]) { std::fprintf(stderr, "state: two parts named %s\n", name); std::abort(); } had[h[0]] = true; const size_t at = out.size(); out.resize(at + 8 + n); std::memcpy(out.data() + at, h, 8); if (n) std::memcpy(out.data() + at + 8, p, n); }
};
#define V(x) a.value(W #x, o.x)
#define M(x) a.memory(W #x, o.x)
#define L(x) a.list(W #x, o.x)
#define EACH2(F, a1, a2) F(a1); F(a2)
#define W "main."
static void cpu(Parts &a, Cpu &o) { V(m_r); V(m_rcache); V(m_rcache_frame_addr); V(m_rcache_pos); V(m_fp); V(m_SAT); V(m_PRCB); V(m_PC); V(m_AC); V(m_IP); V(m_PIP); V(m_ICR); V(m_immediate_irq); V(m_immediate_vector); V(m_immediate_pri); V(m_irq_line_state); }
#undef W
#define W "loop."
static void loop(Parts &a, GameLoop &o) { V(inputs_); V(in_vblank_); V(frame_done_); V(frame_start_); V(vblank_start_); V(frames_); }
#undef W
#define W "board."
static void memories(Parts &a, M2Board &o) {
    M(ram_); M(work_); M(cpuctl_); M(backup_); M(tile_); M(chr_); M(palette_); M(xlat_); M(tex0_); M(tex1_); M(luma_); M(fb_a_); M(fb_b_); M(comm_); V(tex_generation_); V(intreq_); V(intena_); V(lines_); V(timervals_); V(videocontrol_); V(zclip_); V(render_mode_); V(render_test_); V(render_unk_); V(comm_cn_); V(comm_fg_); V(frame_);
    V(uart_txrdy_); V(uart_shift_busy_); V(uart_have_hold_); V(uart_hold_); L(uart_out_); V(sound_total_); V(scenery_.car_cells); V(io_.eeprom); V(io_.eeprom_dirty); V(io_.ram_);
}
#undef W
#define W "tgp."
static void fifo(Parts &a, const char *name, WordFifo &f) { std::vector<uint32_t> v; if (a.how == Parts::Save) for (uint32_t i = f.head_; i != f.tail_; ++i) v.push_back(f.buf_[i & f.mask_]); const bool has = a.how == Parts::Load && a.has(name); a.list(name, v); if (has) { f.head_ = f.tail_ = 0; for (uint32_t w : v) f.push_back(w); } }
static void tgp(Parts &a, TgpBoard &b) {
    { Tgp &o = b.tgp_; V(st); V(a); V(b); V(d); V(p); V(alu_stmask); V(alu_stset); V(alu_r1); V(alu_r2); V(pc); V(sp); V(b0); V(b1); V(x0); V(x1); V(i0); V(i1); V(vsmr); V(pcs); V(mask); V(m); V(r); V(rpc); V(c0); V(c1); V(sft); V(vsm); V(gpio0); V(stall); V(count); V(bank_reg); V(sincos_base); V(inv_base); V(isqrt_base); V(atan_base); V(data); V(prog); }
    TgpBoard &o = b; fifo(a, "tgp.in", b.in_); fifo(a, "tgp.out", b.out_); L(upload_); V(coproctl_); V(geoctl_); V(geo_write_start_); V(geo_read_start_); V(booted_); V(buffer_);
}
#undef W
#define W "geo."
static void geo(Parts &a, Geo &g) {
    { Geo &o = g; L(polys); }
    { auto &o = g.raster_; V(viewport); V(center); V(center_sel); V(reverse); V(z_adjust); V(polygon_z); V(master_z_clip); V(cur_command); V(command_buffer); V(command_index); V(poly_list_index); V(min_z); V(max_z); V(texture_ram); V(log_ram); V(cur_window); V(clip_plane); }
    { auto &o = g.geo_; V(mode); V(matrix); V(focus); V(light); V(lod); V(coef_table); V(texture_parameters); V(polygon_ram0); V(polygon_ram1); }
}
#undef W
#define W "video."
static void video(Parts &a, Video &o) {
    V(pens_); V(gamma_); V(crtc_x_); V(crtc_y_); V(render_x_); V(render_y_);
    if (a.how == Parts::Load) { o.dec_valid_ = false; o.palette_dirty_ = true; o.tile_memory_touched_ = o.character_memory_touched_ = true; o.render_done_ = false; o.gpu_front_margin_ = -1; o.system24_source_dirty_ = true; }        // all that is worked out from the memories: anew
}
#undef W
// what waits for its time on the main board: the loop's own look at the game, and a byte leaving for the sound board
struct Due { uint64_t at; uint32_t what, zero; };
static void waiting(Parts &a, GameLoop &g) {
    Lockstep &o = *g.ls_; std::vector<Due> v;
    if (a.how == Parts::Save) for (size_t i = o.next_; i < o.log_.size(); i++) { const auto &e = o.log_[i]; if (e.kind == Lockstep::Event::Call) v.push_back({e.count, std::strstr(o.calls_[e.fn].target_type().name(), "M2Board") ? 1u : 0u, 0}); }
    const bool has = a.how == Parts::Load && a.has("main.waiting"); a.list("main.waiting", v);
#define W "main."
    V(count); V(end_count); V(pending); V(taken_); uint64_t next = o.next_count; bool poked = o.poked_; a.value("main.next_count", next); a.value("main.poked", poked); if (!has) return;
#undef W
    o.log_.clear(); o.next_ = 0; o.calls_.clear(); o.free_calls_.clear(); M2Board *b = g.board_.get(); GameLoop *l = &g;
    for (size_t i = v.size(); i--;) if (v[i].what == 1) o.add_callback(v[i].at, [b] { b->uart_shift_done(); }); else o.add_callback(v[i].at, [l] { l->probe(); });      // (one more at the same time goes before those there: the last first)
    o.next_count = std::min(next, o.next_count); o.poked_ = poked; ++o.epoch;
}
#define W "sound."
static void pcm(Parts &a, const std::string &n, snd::MultiPcm &o) {
    // a voice without its two pointers, which say one of the chip's eight tables of a kind
    struct Voice { snd::MultiPcm::Slot s; int32_t pitch, pitch_by, amplitude, amplitude_by; };
    auto number = [](const int32_t *p, const int32_t (*t)[256]) { return p ? int32_t((p - t[0]) / 256) : -1; };
    a.value((n + "bank").c_str(), o.bank_); a.value((n + "slot").c_str(), o.cur_slot_); a.value((n + "address").c_str(), o.address_);
    for (int k = 0; k < snd::MultiPcm::kVoices; k++) {
        auto &s = o.slots_[k]; const std::string w = n + std::to_string(k) + "."; int32_t t[3] = {s.pitch_lfo.table ? 1 : 0, number(s.pitch_lfo.scale, o.pitch_scale_tables_), number(s.amplitude_lfo.scale, o.amplitude_scale_tables_)}; if (s.amplitude_lfo.table) t[0] |= 2;
        auto v = [&](const char *q, auto &x) { a.value((w + q).c_str(), x); };
        v("regs", s.regs); v("playing", s.playing); v("start", s.sample.start); v("loop", s.sample.loop); v("end", s.sample.end); v("attack", s.sample.attack_reg); v("decay1", s.sample.decay1_reg); v("decay2", s.sample.decay2_reg); v("level", s.sample.decay_level); v("release", s.sample.release_reg); v("scale", s.sample.key_rate_scale); v("vibrato", s.sample.lfo_vibrato_reg); v("tremolo", s.sample.lfo_amplitude_reg); v("format", s.sample.format);
        v("offset", s.offset); v("octave", s.octave); v("pitch", s.pitch); v("step", s.step); v("reverse", s.reverse); v("pan", s.pan); v("send", s.dsp_send); v("total", s.total_level); v("total_to", s.dest_total_level); v("total_step", s.total_level_step); v("before", s.prev_sample);
        v("e.volume", s.env.volume); v("e.state", s.env.state); v("e.reverb", s.env.reverb); v("e.attack", s.env.attack_rate); v("e.decay1", s.env.decay1_rate); v("e.decay2", s.env.decay2_rate); v("e.release", s.env.release_rate); v("e.level", s.env.decay_level);
        v("lfo", s.lfo_frequency); v("p.phase", s.pitch_lfo.phase); v("p.step", s.pitch_lfo.phase_step); v("p.on", s.vibrato); v("a.phase", s.amplitude_lfo.phase); v("a.step", s.amplitude_lfo.phase_step); v("a.on", s.tremolo); v("effect", s.effect); v("tables", t);
        if (a.how == Parts::Load) { for (int i = 1; i < 3; i++) if (t[i] > 7) t[i] = 7; s.pitch_lfo.table = t[0] & 1 ? o.pitch_table_ : nullptr; s.amplitude_lfo.table = t[0] & 2 ? o.amplitude_table_ : nullptr; s.pitch_lfo.scale = t[1] >= 0 ? o.pitch_scale_tables_[t[1]] : nullptr; s.amplitude_lfo.scale = t[2] >= 0 ? o.amplitude_scale_tables_[t[2]] : nullptr; }
    }
}
static void sound(Parts &a, snd::SoundBoard &o) {
    { auto &c = o.cpu_; a.value("sound.d", c.d); a.value("sound.a", c.a); a.value("sound.other_sp", c.other_sp); a.value("sound.pc", c.pc); a.value("sound.x", c.x); a.value("sound.n", c.n); a.value("sound.z", c.z); a.value("sound.v", c.v); a.value("sound.c", c.c); a.value("sound.sys", c.sys); a.value("sound.irq_line", c.irq_line); a.memory("sound.ram", c.ram); }
    V(carry_); V(expect_mode_); V(rx_enable_); V(rxrdy_); V(rx_hold_); V(errors_); V(line_free_); V(received_); V(fm_done_); V(timer_gen_); V(timer_due_clk_); V(pcm_slot_); V(pcm_register_); V(pcm_done_);
    uint64_t next = o.sched_.next_count; a.value("sound.count", o.sched_.count); a.value("sound.end_count", o.sched_.end_count); a.value("sound.next_count", next);
    // the FM chip: by ymfm's own list, and the three numbers it leaves out
    auto &f = o.ym_.m_fm; uint32_t left[3] = {f.m_active_channels, f.m_modified_channels, f.m_prepare_count}; std::vector<uint8_t> y; if (a.how == Parts::Save) { ymfm::ymfm_saved_state s(y, true); o.ym_.save_restore(s); f.m_modified_channels = left[1]; } const bool fm = a.how == Parts::Load && a.has("sound.ym3438"); a.list("sound.ym3438", y); a.value("sound.ym3438.more", left);
    if (fm) { ymfm::ymfm_saved_state s(y, false); o.ym_.save_restore(s); for (auto &p : f.m_operator) f.m_regs.cache_operator_data(p->m_choffs, p->m_opoffs, p->m_cache); f.m_active_channels = left[0], f.m_modified_channels = left[1], f.m_prepare_count = left[2]; }
    pcm(a, "sound.pcm1.", o.pcm1_); pcm(a, "sound.pcm2.", o.pcm2_);
    struct Byte { uint64_t at; uint32_t byte, zero; }; std::vector<Byte> line; if (a.how == Parts::Save) for (auto &b : snd_line) line.push_back({b.first, b.second, 0}); const bool has = a.how == Parts::Load && a.has("sound.line"); a.list("sound.line", line); if (!has) return;
    // what waits for its time: the bytes on the line, the FM chip's two clocks
    o.sched_.events_.clear(); o.sched_.next_count = next; snd_line.clear(); snd::SoundBoard *b = &o;
    for (auto &l : line) { const uint8_t q = uint8_t(l.byte); snd_line.push_back({l.at, q}); o.sched_.at(l.at, [b, q] { snd_line.pop_front(); b->rx_arrive(q); }); }
    for (uint32_t t = 0; t < 2; t++) if (f.m_timer_running[t]) { const uint64_t gen = o.timer_gen_[t]; o.sched_.at((o.timer_due_clk_[t] * b->kIps + b->kYmClock - 1) / b->kYmClock, [b, t, gen] { if (b->timer_gen_[t] != gen) return; b->render_fm_to(b->sched_.count); b->in_timer_ = int(t); b->m_engine->engine_timer_expired(t); b->in_timer_ = -1; }); }
}
#undef W
static void all(Parts &a, GameLoop &g, void *extra, size_t n) { a.raw("program", extra, n); cpu(a, *g.cpu_); loop(a, g); memories(a, *g.board_); tgp(a, g.board_->tgp_); geo(a, *g.board_->geo_); video(a, *g.board_->video_); waiting(a, g); if (g.sound_) sound(a, *g.sound_); }
std::vector<uint8_t> take(GameLoop &g, const void *extra, size_t n) {
    Parts a(Parts::Save); a.out.reserve(16u << 20); a.out.resize(sizeof(File)); all(a, g, const_cast<void *>(extra), n); const uint8_t *p = a.out.data() + sizeof(File); const uint32_t k = uint32_t(a.out.size() - sizeof(File)); const File f{MAGIC, board(g), k, sum(p, k)}; std::memcpy(a.out.data(), &f, sizeof f); return std::move(a.out);
}
static void look(GameLoop &g, const std::vector<uint8_t> &b, void *extra, size_t n, bool load) {
    File f; if (b.size() < sizeof f) throw Bad("no state"); std::memcpy(&f, b.data(), sizeof f); const uint8_t *p = b.data() + sizeof f;
    if (f.magic != MAGIC) throw Bad("not a state of this program's"); if (f.bytes != b.size() - sizeof f || sum(p, f.bytes) != f.sum) throw Bad("a damaged state"); if (f.board != board(g)) throw Bad("another game's state");
    { Parts a(Parts::Check); a.read(p, f.bytes); for (const char *q : {"program", "main.m_r", "main.waiting", "board.ram_", "board.work_", "tgp.data"}) if (!a.has(q)) throw Bad("a damaged state"); all(a, g, extra, n); }
    if (load) { Parts a(Parts::Load); a.read(p, f.bytes); all(a, g, extra, n); }
}
bool fits(GameLoop &g, const char *file, size_t n) {
    std::vector<uint8_t> b, x(n); if (FILE *i = std::fopen(file, "rb")) { std::fseek(i, 0, SEEK_END); b.resize(size_t(std::max(0L, std::ftell(i)))); std::rewind(i); if (std::fread(b.data(), 1, b.size(), i) != b.size()) b.clear(); std::fclose(i); }
    try { look(g, b, x.data(), n, false); return true; } catch (const Bad &e) { std::fprintf(stderr, "state: %s: %s\n", file, e.what()); return false; }
}
bool put(GameLoop &g, const std::vector<uint8_t> &b, void *extra, size_t n, std::string &why) { try { look(g, b, extra, n, true); return true; } catch (const Bad &e) { why = e.what(); return false; } }
}
