"""sound_fast.py OUT: the Model 1/2 sound board's chips made faster for the MiSTer's processor, from alphanu1's engine (BSD-3) and ymfm (BSD-3): changed copies in OUT. Knows no game. (1) MultiPCM: each voice's
whole run of samples at once, not all voices for every sample, and a write brings only its own voice up to date; the sums are the same whole numbers (arcday/build/sndc.sh compares the streams' check sums). (2) YM3438: channels that are silent are not clocked.
(3) timers: snd_ms[0] FM, [1] PCM"""
import os,re,shutil,sys
O=sys.argv[1]; R=os.environ.get('ENGINE','ref/daytona-arcade-recomp'); os.makedirs(O+'/ymfm',exist_ok=True)
for f in os.listdir(R+'/extern/ymfm/src'): shutil.copy(R+'/extern/ymfm/src/'+f,O+'/ymfm/'+f)
def ed(src,dst,*r):
    s=open(src).read()
    for a,b in r: assert s.count(a)==1,(src,s.count(a),a); s=s.replace(a,b)
    if not os.path.exists(dst) or open(dst).read()!=s: open(dst,'w').write(s)
s=open(R+'/src/runtime/multipcm.cpp').read(); i=s.index('void MultiPcm::generate(float'); j=s.index('} // namespace snd',i)
old=s[i:j].replace('MultiPcm::generate(','MultiPcm::generate_ref(')
new=r'''
template <bool PLAIN> void MultiPcm::voice(Slot &slot, int32_t *sum, int n) {
    // the slot's values in registers for the run; the envelope in pieces where its state does not change
    const uint32_t end = slot.sample.end << TL_SHIFT, back = (slot.sample.end - slot.sample.loop) << TL_SHIFT, start = slot.sample.start, pan = slot.pan << 7; const bool twelve = slot.sample.format & 4;
    uint32_t offset = slot.offset, level = slot.total_level; int32_t prev = slot.prev_sample; const uint32_t dest = slot.dest_total_level; uint32_t have = ~0u; int32_t csample = 0; int32_t gl = 0, gr = 0; uint32_t vol = ~0u;
    const bool whole = !twelve && start < 0x100000 && start + slot.sample.end < 0x100000 && start + slot.sample.end < rom_size_; const uint8_t *const p = rom_ + (whole ? start : 0);
    Envelope &e = slot.env; int32_t gain = 0, evol = e.volume; bool fresh = true;
    for (int i = 0; i < n; ++i) {
        const uint32_t v = level >> TL_SHIFT; if (v != vol) vol = v, gl = left_pan_table_[v | pan], gr = right_pan_table_[v | pan];
        const uint32_t spos = offset >> TL_SHIFT; const int32_t fpart = int32_t(offset & ((1 << TL_SHIFT) - 1));
        if (spos != have) {
            have = spos;
            if (whole) csample = int16_t(p[spos] << 8);
            else if (!twelve) csample = int16_t(read_byte(start + spos) << 8);
            else { const uint32_t adr = start + (spos >> 1) * 3; csample = !(spos & 1) ? int16_t(read_byte(adr) << 8 | ((read_byte(adr + 1) & 0xf) << 4)) : int16_t((read_byte(adr + 2) << 8) | (read_byte(adr + 1) & 0xf0)); }
        }
        int32_t sample = (csample * fpart + prev * ((1 << TL_SHIFT) - fpart)) >> TL_SHIFT; uint32_t step = slot.step;
        if (!PLAIN && slot.vibrato) { step = step * uint32_t(lfo_step(slot.pitch_lfo)); step >>= TL_SHIFT; }
        offset += step; if (spos ^ (offset >> TL_SHIFT)) prev = csample;
        if (offset >= end) offset -= back, have = ~0u;
        if (v != dest) level += uint32_t(slot.total_level_step);
        if (!PLAIN && slot.tremolo) { sample = sample * lfo_step(slot.amplitude_lfo); sample >>= TL_SHIFT; }
        if (e.state == State::Decay2 && !e.reverb) {               // most voices, most of the time: held, or falling slowly
            if (fresh || e.decay2_rate) { evol = e.volume - e.decay2_rate; if (evol <= 0) evol = 0; e.volume = evol; gain = linear_to_exp_volume_[evol >> EG_SHIFT]; fresh = false; }
        } else gain = envelope_generator_update(slot), fresh = true;
        sample = (sample * gain) >> 10; sum[2 * i] += (gl * sample) >> TL_SHIFT; sum[2 * i + 1] += (gr * sample) >> TL_SHIFT;
        if (!slot.playing) break;
    }
    slot.offset = offset, slot.total_level = level, slot.prev_sample = prev;
}
// what a voice has sounded since the last mix: each goes on by itself, and a write of the program's needs only its own voice brought up to date (the program writes some 180 times a picture)
struct Ahead { const MultiPcm *of = nullptr; int32_t sums[2][2 * MultiPcm::ROOM] = {}; int done[32] = {}; bool any[2] = {}; };
static Ahead &ahead(const MultiPcm *p) { static Ahead a[2]; for (Ahead &x : a) if (x.of == p) return x; for (Ahead &x : a) if (!x.of) { x.of = p; return x; } std::abort(); }
void MultiPcm::catch_up(int k, int to) {
    Ahead &a = ahead(this); Slot &s = slots_[k]; const int from = a.done[k], n = to - from; if (n <= 0) return; a.done[k] = to; if (!s.playing) return;
    int32_t *o = a.sums[s.effect] + 2 * from; a.any[s.effect] = true;
    if (s.vibrato || s.tremolo) voice<false>(s, o, n); else voice<true>(s, o, n);
}
void MultiPcm::catch_up_all(int to) { for (int k = 0; k < kVoices; k++) catch_up(k, to); }
void MultiPcm::catch_up_selected(int to) { if (cur_slot_ < uint32_t(kVoices)) catch_up(int(cur_slot_), to); }
void MultiPcm::generate(float *left, float *right, int n) {
    catch_up_all(n); Ahead &a = ahead(this); std::memset(a.done, 0, sizeof a.done);
    const bool even = music_ == 1.0f && effects_ == 1.0f;
    for (int i = 0; i < n; ++i) {
        const int32_t *m = &a.sums[0][2 * i], *f = &a.sums[1][2 * i];
        const int32_t l = even ? m[0] + f[0] : int32_t(std::lround(float(m[0]) * music_ + float(f[0]) * effects_)), r = even ? m[1] + f[1] : int32_t(std::lround(float(m[1]) * music_ + float(f[1]) * effects_));
        left[i] = float(l) * (1 / 32768.0f), right[i] = float(r) * (1 / 32768.0f);      // (not cut at 16 bits here: limiter.h, in the sound board)
    }
    for (int c = 0; c < 2; c++) if (a.any[c]) std::memset(a.sums[c], 0, 8 * n), a.any[c] = false;
}

'''
s=s[:i]+old+new+s[j:]; s=s.replace('#include "runtime/multipcm.h"','#include "multipcm.h"',1)
if '#include <cstring>' not in s: s=s.replace('#include "multipcm.h"','#include "multipcm.h"\n#include <cstring>\n#include <cstdio>\n#include <cstdlib>\n#include <vector>',1)
open(O+'/multipcm.cpp','w').write(s)
os.makedirs(O+'/runtime',exist_ok=True)
ed(R+'/src/runtime/multipcm.h',O+'/runtime/multipcm.h',('    void generate(float *left, float *right, int n);','    void generate(float *left, float *right, int n);\n    void generate_ref(float *left, float *right, int n);\n    static constexpr int ROOM = 1024;\n    void catch_up_all(int to);\n    void catch_up_selected(int to);'),('    uint8_t read_byte(uint32_t addr) const;','    uint8_t read_byte(uint32_t addr) const;\n    void catch_up(int voice, int to);\n    template <bool PLAIN> void voice(Slot &slot, int32_t *sum, int n);'))
shutil.copy(O+'/runtime/multipcm.h',O+'/multipcm.h')
T='struct SndTime { double &t; timespec a; explicit SndTime(double &x) : t(x) { clock_gettime(CLOCK_THREAD_CPUTIME_ID, &a); } ~SndTime() { timespec b; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &b); t += (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6; } };\n'
ed(R+'/src/runtime/sound_board.cpp',O+'/sound_board.cpp',('namespace snd {\n','#include <ctime>\n#include <deque>\n#include "limiter.h"\ndouble snd_ms[2]; long snd_calls[2]; std::deque<std::pair<uint64_t, uint8_t>> snd_line;      // the bytes on their way (parts.cpp keeps them in a state)\nnamespace snd {\n'+T),
 ('sched_.at(at, [this, b] { rx_arrive(b); });','snd_line.push_back({at, b});\n        sched_.at(at, [this, b] { snd_line.pop_front(); rx_arrive(b); });'),
 ('    ymfm::ym3438::output_data out[kChunk];','    if (fm_done_ >= due) return;\n    SndTime tm(snd_ms[0]); snd_calls[0]++;\n    static ymfm::ym3438::output_data out[kChunk];'),
 ('''const uint64_t due = count * kPcmClock / (224 * kIps);
    constexpr int kChunk = 256;
    float l1[kChunk], r1[kChunk], l2[kChunk], r2[kChunk];''','''const uint64_t due = count * kPcmClock / (224 * kIps);
    constexpr int kChunk = MultiPcm::ROOM;
    if (pcm_done_ >= due) return;
    SndTime tm(snd_ms[1]); snd_calls[1]++;
    static float l1[kChunk], r1[kChunk], l2[kChunk], r2[kChunk];'''),
 ('        pcm2_.generate(l2, r2, n);\n','        pcm2_.generate(l2, r2, n);\n        static rt::Limiter quiet[2]; quiet[0].run(l1, r1, n), quiet[1].run(l2, r2, n);\n'),
 ('''        render_pcm_to(sched_.count);
        const unsigned chip = addr >= 0xc60001, offset = (addr & 7) >> 1;
        MultiPcm &pcm = chip ? pcm2_ : pcm1_;
''','''        const unsigned chip = addr >= 0xc60001, offset = (addr & 7) >> 1;
        MultiPcm &pcm = chip ? pcm2_ : pcm1_;
        if (offset == 0) {                 // only a write of data changes a voice, and only the chosen one
            const uint64_t due = sched_.count * kPcmClock / (224 * kIps);
            if (due > pcm_done_ + MultiPcm::ROOM) render_pcm_to(sched_.count);
            else if (due > pcm_done_) pcm.catch_up_selected(int(due - pcm_done_));
        }
'''))
# asleep: let go, at full silence, no SSG-EG, the feedback settled: a clock would change nothing but the phase, which a new note sets to 0. Kept in the upper half of m_active_channels
ed(R+'/extern/ymfm/src/ymfm_fm.ipp',O+'/ymfm/ymfm_fm.ipp',('''		if (bitfield(chanmask, chnum))
			m_channel[chnum]->clock(m_env_counter, lfo_raw_pm);
''','''		if (bitfield(chanmask & ~(m_active_channels >> 16), chnum))
			m_channel[chnum]->clock(m_env_counter, lfo_raw_pm);
'''),('''					m_active_channels |= 1 << chnum;
''','''					m_active_channels |= 1 << chnum;
				else if (m_channel[chnum]->asleep())
					m_active_channels |= 0x10000 << chnum;
'''))
ed(R+'/extern/ymfm/src/ymfm_fm.h',O+'/ymfm/ymfm_fm.h',('''	// prepare prior to clocking
	bool prepare();

	// master clocking function
	void clock(uint32_t env_counter, int32_t lfo_raw_pm);

	// return the current phase value''','''	// prepare prior to clocking
	bool prepare();
	bool asleep() const { return m_env_state == EG_RELEASE && m_env_attenuation == 0x3ff && !m_regs.op_ssg_eg_enable(m_opoffs); }

	// master clocking function
	void clock(uint32_t env_counter, int32_t lfo_raw_pm);

	// return the current phase value'''),('''	// prepare prior to clocking
	bool prepare();

	// master clocking function
	void clock(uint32_t env_counter, int32_t lfo_raw_pm);

	// specific 2-operator''','''	// prepare prior to clocking
	bool prepare();
	bool asleep() const { if (m_feedback[0] != m_feedback_in || m_feedback[1] != m_feedback_in) return false; for (auto *o : m_op) if (o && !o->asleep()) return false; return true; }

	// master clocking function
	void clock(uint32_t env_counter, int32_t lfo_raw_pm);

	// specific 2-operator'''))
# parts.cpp (save states) works out the operators' numbers once more by this function, which the compiler may otherwise only keep inlined
s=open(R+'/extern/ymfm/src/ymfm_opn.cpp').read(); i=s.rindex('}'); open(O+'/ymfm/ymfm_opn.cpp','w').write(s[:i]+'template void opn_registers_base<true>::cache_operator_data(uint32_t choffs, uint32_t opoffs, opdata_cache &cache);\n\n'+s[i:])
