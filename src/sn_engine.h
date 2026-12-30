// sn_engine.h - Snipz: three short stereo tape tracks, cut three ways. No allocation outside prepare().
//
//   in -> [record head -> one of 5 takes of 20 s, 16 bit]
//   each track: take -> window (Start, End, Mod) -> varispeed (Speed, band-limited) -> + grains of that -> band-pass -> Level -> Pan
//   tracks summed -> Low Cut -> Age -> Mix with the dry sound (Duck)
//
// A take is never cleared or copied: a capture writes a free take and then points tracks at it (Replica tracks share one).
// Every jump of a playhead (loop seam, window change, new take) is a cross-fade between two read voices.
// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace sn {

constexpr int kTracks = 3, kTakes = 5, kGrains = 32, kChunk = 32, kWob = 2048, kGuard = 64, kRing = 1 << 16;
constexpr float kMaxSec = 20.f, kMinRec = .1f, kMinWin = .05f, kLoopGain = .55f, kAutoSec = 4.f;

inline float clampf(float x, float lo, float hi) { return x < hi ? (x > lo ? x : lo) : hi; }
// straight up to `from`, then bends towards from + room
inline float ceiling(float x, float from, float room) {
    const float a = std::fabs(x);
    if (!(a > from)) return x == x ? x : 0.f;
    const float o = a - from, y = from + room * o / (o + room);
    return x > 0 ? y : -y;
}
inline float levelGain(float lv) { const float g = lv / .8f; return g * std::sqrt(g); }          // 80 % = unity
inline float grainMs(float d) { return 330.f * std::pow(30.f / 330.f, d); }
inline float bandHz(float b) { return 20.f * std::pow(250.f, clampf((b * 100.f - 1.f) / 99.f, 0.f, 1.f)); }

struct TrackSet {
    float start = 0, end = 1, mod = 0, level = .8f, speed = 0, band = 0, res = .3f, pan = 0, grain = 0;
    bool multiply = false;
};
struct Settings {
    TrackSet t[kTracks];
    int lap = 0;
    float out = 1, age = 0, mix = 0, density = .35f, fadeMs = 12, lowCut = 0, duck = 0, barS = 2;
    bool engage = true, sync = false, autoCap = false;
    float slip = 0, peel = 0, bleed = 0, drag = 0, weak = 0, jam = 0, flip = 0;
};
// What happened inside the last process() calls, for the panel.
struct Events { bool started = false, stopped = false, automatic = false; int baked = 0; };   // baked: bit per track whose cut is now in the take

struct Voice { bool on = false; int take = -1; double pos = 0; float g = 0, dir = 1; };
struct Track {
    int take = -1, cur = 0;
    Voice v[2];
    double rate = 1;
    float lv = 1, gl = 1, gr = 1, gr_amt = 0, bandMix = 0, hz = 500, k = 1, kOut = 1;
    float ic1[2] = {0, 0}, ic2[2] = {0, 0}, a1 = 0, a2 = 0, a3 = 0;
    float modS = 0, modE = 0, fromS = 0, fromE = 0, toS = 0, toE = 0; int modN = 0, modLen = 1;
    float slipS = 0;
    int seamN = 1000000, spawn = 0;
    bool held = false;
    float last[2] = {0, 0};                      // post Level, before Pan: what an overdub hears
    double a = 0, b = 0;                         // the window now, in frames
};
struct Grain { bool on = false; int track = 0, n = 0, len = 1; double pos = 0; float rate = 1; };   // pos: a frame of the track's ring

// ---- reading faster than the tape was written ---------------------------------------------------------------------------
// A take read at speed r would fold everything above half the sample rate / r back down. So it is read through a
// windowed sinc that ends exactly there: one table per semitone up (0..12), 257 phases, 40 to 80 taps (Kaiser 6,
// about 60 dB). Nothing is stored twice. At speed 0 the playhead sits on whole frames and copies them.
typedef float V4 __attribute__((vector_size(16)));
typedef int16_t S8 __attribute__((vector_size(16)));
constexpr int kSteps = 13, kPhases = 256, kGrainK = kSteps, kGrainTaps = 32;
struct Kernels {
    int taps[kSteps + 1];
    std::vector<float> h[kSteps + 1];          // the last one reads the grains' ring (speed scatter only)
    Kernels() {
        auto bessel = [](double x) { double t = 1, sum = 1; for (int k = 1; k < 32; k++) { t *= x * x / (4.0 * k * k); sum += t; } return sum; };
        for (int k = 0; k <= kSteps; k++) {
            const bool grain = k == kGrainK;
            const double r = grain ? 1.0 : std::pow(2.0, k / 12.0), c = (grain ? .88 : .91) / r;
            const int n = grain ? kGrainTaps : 4 * int(std::ceil(40 * r / 4 - 1e-9));
            taps[k] = n;
            h[k].assign(size_t(n) * (kPhases + 1), 0.f);
            for (int p = 0; p <= kPhases; p++) {
                float* row = h[k].data() + size_t(p) * size_t(n);
                double sum = 0;
                for (int i = 0; i < n; i++) {
                    const double t = i - (n / 2 - 1) - double(p) / kPhases, w = t / (n / 2.0), x = 3.141592653589793 * c * t;
                    const double v = w * w >= 1 ? 0 : (std::fabs(x) < 1e-9 ? 1 : std::sin(x) / x) * bessel(6.0 * std::sqrt(1 - w * w));
                    row[i] = float(v);
                    sum += v;
                }
                for (int i = 0; i < n; i++) row[i] = float(row[i] / sum);
            }
        }
    }
    static int step(double rate) {
        if (rate <= 1.0005) return 0;
        const int k = int(std::ceil(12.0 * std::log2(rate) - .02));
        return k < 1 ? 1 : k >= kSteps ? kSteps - 1 : k;
    }
};
inline const Kernels& kernels() { static const Kernels k; return k; }

// frac-blended dot product of interleaved stereo samples (int16 or float) with one kernel; n is a multiple of 4
inline V4 load8a(const float* p) { V4 v; std::memcpy(&v, p, sizeof v); return v; }
inline void load8(const int16_t* p, V4& a, V4& b) {
    S8 v; std::memcpy(&v, p, sizeof v);
    a = __builtin_convertvector(__builtin_shufflevector(v, v, 0, 1, 2, 3), V4);
    b = __builtin_convertvector(__builtin_shufflevector(v, v, 4, 5, 6, 7), V4);
}
inline void load8(const float* p, V4& a, V4& b) { a = load8a(p); b = load8a(p + 4); }
template <class T>
inline void dot(const T* d, const float* h0, int n, float mix, float& l, float& r) {
    const float* h1 = h0 + n;
    V4 sum = {0, 0, 0, 0};
    for (int i = 0; i < n; i += 4) {
        V4 c = load8a(h0 + i);
        c += (load8a(h1 + i) - c) * mix;
        V4 a, b;
        load8(d + 2 * i, a, b);
        sum += a * __builtin_shufflevector(c, c, 0, 0, 1, 1) + b * __builtin_shufflevector(c, c, 2, 2, 3, 3);
    }
    l = sum[0] + sum[2]; r = sum[1] + sum[3];
}

struct Rng {
    uint32_t s = 0x9e3779b9u;
    float u() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float(s >> 8) * (1.f / 16777216.f); }
    float b() { return u() * 2.f - 1.f; }
};

class Engine {
public:
    Events ev;

    void prepare(float sampleRate) {
        sr = sampleRate;
        cap = int(kMaxSec * sr);
        kernels();
        for (auto& t : takes) { t.d.assign(size_t(cap + 2 * kGuard) * 2, 0); t.len = 0; }
        for (auto& r : ring) r.assign(size_t(kRing) * 2 + 16, 0.f);
        for (auto& w : wob) w.assign(kWob, 0.f);
        clearAll();
        quiet();
    }
    void quiet() {                                // filter and follower states only; the takes stay
        for (auto& t : tr) for (int c = 0; c < 2; c++) t.ic1[c] = t.ic2[c] = 0;
        for (auto& w : wob) std::fill(w.begin(), w.end(), 0.f);
        for (auto& r : ring) std::fill(r.begin(), r.end(), 0.f);
        for (auto& g : gr) g.on = false;
        for (int c = 0; c < 2; c++) hp[c] = lp1[c] = lp2[c] = 0;
        env = 0; crk = 0; hissLp = 0;
    }
    void arm() { armed = true; }
    bool recording() const { return rec.on; }
    bool stopping() const { return rec.on && rec.target >= 0; }
    float seconds(int track) const { return tr[track].take < 0 ? 0.f : float(takes[tr[track].take].len) / sr; }
    int takeOf(int track) const { return tr[track].take; }
    float recordedSeconds() const { return rec.on ? float(rec.pos) / sr : 0.f; }
    size_t bytes() const { size_t n = 0; for (auto& t : takes) n += t.d.size() * sizeof(int16_t); for (auto& w : wob) n += w.size() * sizeof(float); for (auto& r : ring) n += r.size() * sizeof(float); return n; }
    int16_t sample(int track, int frame, int ch) const { return tr[track].take < 0 ? 0 : takes[tr[track].take].d[size_t(frame + kGuard) * 2 + size_t(ch)]; }

    void capture(const Settings& s) {             // one press: start, or stop
        if (rec.on) { stop(s); return; }
        start(s, false);
    }
    void erase(int track) {
        Track& t = tr[track];
        if (rec.on && rec.track == track && s_multi) { rec.on = false; ev.stopped = true; }
        t.take = -1;                              // the voices keep their take while they fade out
        armed = false;
    }
    void eraseAll() {
        if (rec.on) { rec.on = false; ev.stopped = true; }
        for (auto& t : tr) t.take = -1;
        armed = false;
    }

    void process(const Settings& s, const float* inL, const float* inR, float* outL, float* outR, int n) {
        for (int at = 0; at < n; at += kChunk) block(s, inL + at, inR + at, outL + at, outR + at, std::min(kChunk, n - at));
    }

private:
    struct Take { std::vector<int16_t> d; int len = 0; };
    struct Rec { bool on = false, overdub = false, automatic = false; int take = 0, track = 0, pos = 0, target = -1; };

    float sr = 44100;
    int cap = 0;
    Take takes[kTakes];
    Track tr[kTracks];
    Grain gr[kGrains];
    Rec rec;
    bool armed = true, s_multi = false;
    Rng rng, brng;
    std::vector<float> wob[2], ring[kTracks];
    int ringW = 0;
    int wobW = 0;
    double ph1 = 0, ph2 = 0, dragPh = 0;
    float dryG = 1, wetG = 1, eng = 1, outG = 1, age = 0, env = 0, crk = 0, hissLp = 0, has = 0;
    float hp[2] = {0, 0}, lp1[2] = {0, 0}, lp2[2] = {0, 0};

    void clearAll() {
        rec = Rec();
        for (auto& t : tr) t = Track();
        for (auto& g : gr) g.on = false;
        armed = true;
    }
    int freeTake() const {
        int fallback = 0;
        for (int i = 0; i < kTakes; i++) {
            bool held = false, heard = false;
            for (const auto& t : tr) { held |= t.take == i; for (const auto& v : t.v) heard |= v.on && v.take == i; }
            if (held) continue;
            if (!heard) return i;
            fallback = i;
        }
        return fallback;
    }
    void start(const Settings& s, bool automatic) {
        rec.on = true;
        rec.automatic = automatic;
        rec.track = s.lap;
        rec.overdub = !automatic && s.t[s.lap].multiply && tr[s.lap].take >= 0;
        rec.take = freeTake();
        rec.pos = 0;
        rec.target = -1;
        ev.automatic = automatic;
        s_multi = s.t[s.lap].multiply;
        if (automatic) {
            int len = int(kAutoSec * sr);
            if (s.sync) len = barsFor(s, len);
            rec.target = std::min(cap, len);
        }
        armed = false;
        ev.started = true;
    }
    int barsFor(const Settings& s, int len) const {
        const int bar = int(s.barS * sr);
        if (bar <= 0 || bar > cap) return len;
        const int bars = std::max(1, std::min(cap / bar, int(double(len) / bar + .5)));
        return bars * bar;
    }
    void stop(const Settings& s) {
        int len = std::max(rec.pos, int(kMinRec * sr));
        if (s.sync) len = barsFor(s, len);
        len = std::min(len, cap);
        if (len <= rec.pos) commit(s, len);
        else rec.target = len;
    }
    void commit(const Settings& s, int len) {
        Take& k = takes[rec.take];
        const int tail = std::min(len, 128);
        for (int i = 0; i < tail; i++)
            for (int c = 0; c < 2; c++) {
                int16_t& x = k.d[size_t(kGuard + len - tail + i) * 2 + size_t(c)];
                x = int16_t(float(x) * float(tail - 1 - i) / float(tail));
            }
        k.len = len;
        std::memset(k.d.data() + size_t(kGuard + len) * 2, 0, size_t(kGuard) * 2 * sizeof(int16_t));   // the reader looks past the end
        const bool only = s.t[rec.track].multiply;
        for (int i = 0; i < kTracks; i++) {
            const bool mine = only ? i == rec.track : !s.t[i].multiply;
            if (!mine) continue;
            tr[i].take = rec.take;
            jump(tr[i], 0);                        // the new take from its beginning
            tr[i].a = 0;
            tr[i].b = len;
        }
        if (rec.overdub) ev.baked |= 1 << rec.track;
        rec.on = false;
        ev.stopped = true;
    }

    void jump(Track& t, double pos, float dir = 1) {
        Voice& other = t.v[t.cur ^ 1];
        other.on = true; other.take = t.take; other.pos = std::floor(pos); other.g = 0; other.dir = dir;
        t.cur ^= 1;
    }

    // Silent outside the take, eased in over its first and last samples.
    static void read(const Take& k, double pos, int step, float& l, float& r) {
        const int i = int(pos);
        if (pos < 0 || i >= k.len - 1) { l = r = 0; return; }
        const float f = float(pos - i);
        const int16_t* d = k.d.data() + size_t(kGuard + i) * 2;
        if (step == 0 && f == 0) { l = d[0]; r = d[1]; }                      // speed 0: the take as it is
        else {
            const Kernels& K = kernels();
            const int n = K.taps[step], p = int(f * kPhases);
            dot(d - (n / 2 - 1) * 2, K.h[step].data() + size_t(p) * size_t(n), n, f * kPhases - float(p), l, r);
        }
        const float edge = std::min(1.f, float(std::min(pos, double(k.len - 1) - pos)) * (1.f / 48.f)) * (1.f / 32767.f);
        l *= edge; r *= edge;
    }

    void modulate(Track& t, const TrackSet& p, int index, int n) {
        const float m = std::fabs(p.mod);
        if (m < .005f) { t.modS = t.modE = 0; t.modN = 0; t.fromS = t.fromE = t.toS = t.toE = 0; return; }
        static const float kPeriod[kTracks] = {.61f, .83f, 1.07f};             // never in step
        t.modN -= n;
        if (t.modN <= 0) {
            t.modLen = int(kPeriod[index] * sr * (p.mod > 0 ? 2.f : 1.f));
            t.modN = t.modLen;
            t.fromS = t.toS; t.fromE = t.toE;
            t.toS = rng.b(); t.toE = rng.b();
        }
        float x = 1.f - float(t.modN) / float(t.modLen);
        x = p.mod > 0 ? x * x * (3 - 2 * x) : 1.f;                             // right glides, left jumps
        t.modS = (t.fromS + (t.toS - t.fromS) * x) * m * .4f;
        t.modE = (t.fromE + (t.toE - t.fromE) * x) * m * .4f;
    }

    void block(const Settings& s, const float* inL, const float* inR, float* outL, float* outR, int n) {
        const float ms = sr * .001f;
        const float fadeN = std::max(2.f, s.fadeMs) * ms;
        const float dryT = s.mix <= 0 ? 1.f : 1.f - s.mix, wetT = s.mix >= 0 ? 1.f : 1.f + s.mix;
        const float grainLen = grainMs(s.density) * ms, overlap = 2.f + 4.f * s.density;
        const float grainGain = 1.5f / std::sqrt(overlap);
        const float kRate = .002f, kG = .004f;
        if (s.drag > 0) dragPh += n * 0.7 / sr; else dragPh = 0;
        float sag = 1.f;
        if (s.drag > 0) { const float w = std::max(0.f, float(std::sin(6.283185307179586 * dragPh))); sag = 1.f - .25f * s.drag * w * w * w; }

        double rateT[kTracks];
        float lvT[kTracks], glT[kTracks], grT[kTracks], amtT[kTracks], bandT[kTracks], fadeB[kTracks];
        for (int i = 0; i < kTracks; i++) {
            Track& t = tr[i];
            const TrackSet& p = s.t[i];
            rateT[i] = std::pow(2.0, double(p.speed) / 12.0) * sag;
            lvT[i] = levelGain(p.level);
            glT[i] = p.pan > 0 ? 1.f - p.pan : 1.f;
            grT[i] = p.pan < 0 ? 1.f + p.pan : 1.f;
            amtT[i] = p.grain;
            bandT[i] = p.band > .004f ? 1.f : 0.f;
            if (bandT[i] > 0) t.hz += (bandHz(p.band) - t.hz) * .06f;
            const float q = .5f * std::pow(24.f, p.res);
            t.k += (1.f / q - t.k) * .06f;
            const float g = std::tan(3.14159265f * std::min(t.hz / sr, .45f));
            t.a1 = 1.f / (1.f + g * (g + t.k)); t.a2 = g * t.a1; t.a3 = g * t.a2;
            modulate(t, p, i, n);

            fadeB[i] = fadeN;
            if (t.take >= 0) {
                const double len = takes[t.take].len;
                double a = clampf(p.start + t.modS + t.slipS, 0.f, 1.f) * len, b = clampf(p.end + t.modE + t.slipS, 0.f, 1.f) * len;
                const double minW = std::min(len, double(kMinWin * sr));
                if (b - a < minW) { b = std::min(len, a + minW); a = b - minW; }
                t.a = a; t.b = b;
                fadeB[i] = float(std::min(double(fadeN), (b - a) / (3.0 * std::max(t.rate, rateT[i]))));
                fadeB[i] = std::max(16.f, fadeB[i]);
                Voice& v = t.v[t.cur];
                if (!v.on) { jump(t, a); }
            }
        }

        for (int f = 0; f < n; f++) {
            const float rawL = inL[f], rawR = inR[f];
            const float xl = std::fabs(rawL) < 32.f ? rawL : 0.f, xr = std::fabs(rawR) < 32.f ? rawR : 0.f;   // no NaN inside
            dryG += (dryT - dryG) * kG; wetG += (wetT - wetG) * kG;
            if (dryG < 1e-6f && dryT == 0) dryG = 0;                  // no tiny leftovers in the output
            if (wetG < 1e-6f && wetT == 0) wetG = 0;
            eng += ((s.engage ? 1.f : 0.f) - eng) * .01f;
            outG += (s.out - outG) * kG;
            const float peak = std::max(std::fabs(xl), std::fabs(xr));
            env += (peak - env) * (peak > env ? .01f : .00025f);
            if (armed && s.autoCap && !rec.on && peak > .01f && tr[0].take < 0 && tr[1].take < 0 && tr[2].take < 0) start(s, true);

            float bus[kTracks][2] = {{0, 0}, {0, 0}, {0, 0}};
            float grains[kTracks][2] = {{0, 0}, {0, 0}, {0, 0}};
            for (auto& g : gr) {
                if (!g.on) continue;
                const float x = float(g.n) / float(g.len), w = 4.f * x * (1.f - x);
                const int i = int(g.pos);
                const float fr = float(g.pos - i);
                const Kernels& K = kernels();
                const int taps = kGrainTaps, p = int(fr * kPhases), from = (i - (taps / 2 - 1)) & (kRing - 1);
                float a, b;
                if (from + taps <= kRing) dot(ring[g.track].data() + size_t(from) * 2, K.h[kGrainK].data() + size_t(p) * size_t(taps), taps, fr * kPhases - float(p), a, b);
                else {                                            // across the end of the ring
                    float tmp[2 * kGrainTaps];
                    for (int j = 0; j < taps; j++) { const int q = (from + j) & (kRing - 1); tmp[2 * j] = ring[g.track][size_t(q) * 2]; tmp[2 * j + 1] = ring[g.track][size_t(q) * 2 + 1]; }
                    dot(tmp, K.h[kGrainK].data() + size_t(p) * size_t(taps), taps, fr * kPhases - float(p), a, b);
                }
                grains[g.track][0] += a * w * w * grainGain;
                grains[g.track][1] += b * w * w * grainGain;
                g.pos += g.rate;
                if (g.pos >= kRing) g.pos -= kRing;
                if (++g.n >= g.len) g.on = false;
            }

            for (int i = 0; i < kTracks; i++) {
                Track& t = tr[i];
                t.rate += (rateT[i] - t.rate) * kRate;
                const bool unity = rateT[i] == 1.0 && std::fabs(t.rate - 1.0) < 1e-4;
                if (unity) t.rate = 1.0;
                const int step_k = Kernels::step(t.rate);
                t.lv += (lvT[i] - t.lv) * kG; t.gl += (glT[i] - t.gl) * kG; t.gr += (grT[i] - t.gr) * kG;
                t.gr_amt += (amtT[i] - t.gr_amt) * kG; t.bandMix += (bandT[i] - t.bandMix) * kG;
                const float step = 1.f / fadeB[i];
                float l = 0, r = 0;
                if (t.take >= 0) {
                    Voice &v = t.v[t.cur], &o = t.v[t.cur ^ 1];
                    if (v.on && !o.on) {
                        const double lead = double(fadeB[i]) * t.rate;
                        const bool out = v.dir > 0 ? (v.pos >= t.b - lead || v.pos < t.a - 2) : (v.pos <= t.a + lead || v.pos > t.b + 2);
                        if (out) {
                            if (s.slip > 0) t.slipS = brng.b() * .3f * s.slip; else t.slipS = 0;
                            const bool back = s.flip > 0 && brng.u() < s.flip;
                            jump(t, back ? std::max(t.a, t.b - 2) : t.a, back ? -1.f : 1.f);
                            t.seamN = 0;
                        }
                    }
                }
                for (int w = 0; w < 2; w++) {
                    Voice& v = t.v[w];
                    if (!v.on) continue;
                    const bool mine = w == t.cur && t.take >= 0;
                    v.g += mine ? step : -step;
                    if (v.g > 1) v.g = 1;
                    if (v.g <= 0 && !mine) { v.on = false; continue; }
                    float a, b;
                    read(takes[v.take], v.pos, step_k, a, b);
                    const float h = v.g * v.g * (3.f - 2.f * v.g), g = h * (1.4f - .4f * h);   // no corner at either end
                    l += a * g; r += b * g;
                    v.pos += t.rate * v.dir;
                    if (unity) {                          // back at speed 0: drift onto whole frames (under 2 cents)
                        const double off = v.pos - std::floor(v.pos + .5);
                        if (off != 0) v.pos -= std::fabs(off) < .001 ? off : (off > 0 ? .001 : -.001);
                    }
                }
                if (s.peel > 0 && t.seamN < int(.12f * sr)) {          // the splice lifts just after the seam
                    const float x = float(t.seamN) / (.12f * sr), dip = 1.f - .95f * s.peel * 4.f * x * (1.f - x);
                    l *= dip; r *= dip;
                }
                if (t.seamN < 1000000) t.seamN++;

                if (!(s.jam > 0 && t.held)) { ring[i][size_t(ringW) * 2] = l; ring[i][size_t(ringW) * 2 + 1] = r; }
                if (t.take >= 0 && t.gr_amt > .001f && --t.spawn <= 0) {
                    t.spawn = std::max(8, int(grainLen / overlap * (1.f + .25f * rng.b())));
                    t.held = s.jam > 0 && brng.u() < s.jam;               // jam: the tape under the grains stops moving
                    for (auto& g : gr) {
                        if (g.on) continue;
                        const float scatter = 1.f + rng.b() * (.002f + .008f * s.density);
                        g.on = true; g.track = i; g.n = 0;
                        g.len = std::max(64, std::min(int(grainLen), kRing / 4)); g.rate = scatter;
                        // far enough back never to meet the write head, and somewhere in the last half second
                        const double nearest = 32 + std::max(0.f, scatter - 1.f) * float(g.len);
                        const double back = nearest + rng.u() * std::min(double(.5f * sr), double(kRing / 2));
                        g.pos = double(ringW) - back;
                        if (g.pos < 0) g.pos += kRing;
                        break;
                    }
                }
                const float dir = 1.f - t.gr_amt;
                l = l * dir + grains[i][0] * t.gr_amt;
                r = r * dir + grains[i][1] * t.gr_amt;
                bus[i][0] = l; bus[i][1] = r;
            }

            ringW = (ringW + 1) & (kRing - 1);

            float wl = 0, wr = 0;
            for (int i = 0; i < kTracks; i++) {
                Track& t = tr[i];
                float x[2] = {bus[i][0], bus[i][1]};
                if (s.bleed > 0) { x[0] += .6f * s.bleed * bus[(i + 1) % 3][0]; x[1] += .6f * s.bleed * bus[(i + 1) % 3][1]; }
                t.kOut += (t.k - t.kOut) * .02f;
                for (int c = 0; c < 2; c++) {
                    const float v3 = x[c] - t.ic2[c], v1 = t.a1 * t.ic1[c] + t.a2 * v3, v2 = t.ic2[c] + t.a2 * t.ic1[c] + t.a3 * v3;
                    t.ic1[c] = 2 * v1 - t.ic1[c]; t.ic2[c] = 2 * v2 - t.ic2[c];
                    x[c] += (v1 * t.kOut - x[c]) * t.bandMix;
                    t.last[c] = x[c] * t.lv;
                }
                const float make = 1.f + t.bandMix * (.5f + 1.4f * (1.f - t.kOut * .5f));   // a narrow band is quiet: heard, not recorded
                wl += (t.last[0] * t.gl + t.last[1] * (1.f - t.gr) * .5f) * make;
                wr += (t.last[1] * t.gr + t.last[0] * (1.f - t.gl) * .5f) * make;
            }

            if (rec.on) {
                Take& k = takes[rec.take];
                float in[2] = {xl * dryG, xr * dryG};
                if (rec.overdub) {
                    const Track& t = tr[rec.track];
                    const float back = 1.f / std::max(1.f, t.lv);          // never louder than unity: no runaway
                    in[0] += t.last[0] * back; in[1] += t.last[1] * back;
                }
                const float ease = std::min(1.f, float(rec.pos + 1) * (1.f / 96.f));
                for (int c = 0; c < 2; c++) {
                    float x = in[c];
                    if (s.weak > 0) x += float(k.d[size_t(kGuard + rec.pos) * 2 + size_t(c)]) * (.7f / 32767.f) * s.weak;
                    x = clampf(ceiling(x, .9f, .1f) * ease, -1.f, 1.f) * 32767.f;
                    k.d[size_t(kGuard + rec.pos) * 2 + size_t(c)] = int16_t(x >= 0 ? x + .5f : x - .5f);
                }
                ++rec.pos;
                if (rec.target >= 0 ? rec.pos >= rec.target : rec.pos >= cap) commit(s, rec.pos);
            }

            wl *= kLoopGain; wr *= kLoopGain;
            float w[2] = {wl, wr};
            if (s.lowCut > 0) {
                const float c = 6.2831853f * (20.f * std::pow(30.f, s.lowCut)) / sr;
                for (int ch = 0; ch < 2; ch++) { hp[ch] += (w[ch] - hp[ch]) * c; w[ch] -= hp[ch]; }
            }
            age += (s.age - age) * .001f;
            const float a = std::fabs(age);
            const bool any = tr[0].take >= 0 || tr[1].take >= 0 || tr[2].take >= 0;
            has += ((any ? 1.f : 0.f) - has) * .0005f;
            wob[0][size_t(wobW)] = w[0]; wob[1][size_t(wobW)] = w[1];
            if (a > .002f) {
                ph1 += .6 / sr; if (ph1 >= 1) ph1 -= 1;
                ph2 += 6.3 / sr; if (ph2 >= 1) ph2 -= 1;
                const float k1 = sr / 44100.f;
                const float d = a * k1 * (190.f + 170.f * float(std::sin(6.283185307179586 * ph1)) + 5.f * float(std::sin(6.283185307179586 * ph2)));
                const float rp = float(wobW) - d + float(kWob);
                const int i0 = int(rp);
                const float fr = rp - float(i0);
                const float cut = std::min(1.f, 6.2831853f * 18000.f * std::pow(.1f, a) / sr);
                for (int ch = 0; ch < 2; ch++) {
                    const float y0 = wob[ch][size_t(i0 & (kWob - 1))], y1 = wob[ch][size_t((i0 + 1) & (kWob - 1))];
                    float x = y0 + (y1 - y0) * fr;
                    lp1[ch] += (x - lp1[ch]) * cut; lp2[ch] += (lp1[ch] - lp2[ch]) * cut;
                    x += (lp2[ch] - x) * std::min(1.f, a * 8.f);
                    w[ch] = x;
                }
                if (age > 0) {
                    const float white = rng.b();
                    hissLp += (white - hissLp) * .25f;
                    const float hiss = (white - hissLp) * .0075f * a * a;
                    if (rng.u() < 14.f * a / sr) crk = rng.b() * .09f * a;
                    crk *= .9f;
                    w[0] += (hiss + crk) * has; w[1] += (hiss + crk * .6f) * has;
                }
            }
            wobW = (wobW + 1) & (kWob - 1);

            const float duck = s.duck > 0 ? 1.f / (1.f + s.duck * 14.f * env) : 1.f;
            // the sum may not pass what the dry sound alone reaches (or 0.9, if that is more)
            const float dl = xl * dryG, dr = xr * dryG;
            const float yl = ceiling(dl + ceiling(w[0], .7f, .28f) * wetG * duck, std::max(.86f, std::fabs(dl)), .1f) * outG;
            const float yr = ceiling(dr + ceiling(w[1], .7f, .28f) * wetG * duck, std::max(.86f, std::fabs(dr)), .1f) * outG;
            if (eng > .9995f) { outL[f] = std::fabs(yl) < 1e-25f ? 0.f : yl; outR[f] = std::fabs(yr) < 1e-25f ? 0.f : yr; }
            else if (eng < .0005f) { outL[f] = std::fabs(rawL) < 1e-30f ? 0.f : rawL; outR[f] = std::fabs(rawR) < 1e-30f ? 0.f : rawR; }
            else { outL[f] = xl + (yl - xl) * eng; outR[f] = xr + (yr - xr) * eng; }
        }
    }
};

}  // namespace sn
