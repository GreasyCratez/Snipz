// Snipz, measured through the plugin. Every "ok"/"FAIL" line is a limit; the numbers go into docs/DESIGN.md.
#define SNIPZ_NO_ENTRY
#include "../src/Snipz.cpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>

static int fails = 0;
static void check(bool ok, const char* what) { std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; }
static const float kSr = 44100;
static uint32_t rs = 7;
static float noise() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return float(int32_t(rs)) * 4.6566129e-10f; }
using Src = std::function<float(int)>;
static Src sine(float hz, float a = .3f) { return [=](int i) { return a * float(std::sin(6.283185307179586 * hz * i / kSr)); }; }
static Src hiss(float a = .2f) { return [=](int) { return a * noise(); }; }
static Src quiet() { return [](int) { return 0.f; }; }

struct Rig {
    std::unique_ptr<Snipz> p{new Snipz};
    std::vector<float> l, r;
    int t = 0;
    float bpm = 120;
    explicit Rig(bool autoCap = false, float sr = kSr) { p->prepare(sr, 512); if (!autoCap) p->set(pAuto, 0); run(.01f, quiet(), false); }
    void run(float sec, const Src& src, bool keep = true, int block = 128) {
        std::vector<float> a((size_t)block), b((size_t)block);
        for (int left = int(sec * kSr + .5f); left > 0; left -= block) {
            const int n = std::min(block, left);
            for (int i = 0; i < n; i++) a[(size_t)i] = b[(size_t)i] = src(t++);
            const float* in[] = {a.data(), b.data()};
            float* out[] = {a.data(), b.data()};
            mpc::ProcessContext c;
            c.inputs = in; c.outputs = out; c.numInputs = c.numOutputs = 2; c.numFrames = n; c.sampleRate = kSr;
            c.transport.valid = c.transport.tempoValid = true; c.transport.bpm = bpm;
            p->process(c);
            if (keep) { l.insert(l.end(), a.begin(), a.begin() + n); r.insert(r.end(), b.begin(), b.begin() + n); }
        }
    }
    void tap(int param) { p->set(param, p->getBool(param) ? 0.f : 1.f); run(128 / kSr, quiet(), false); }
    void grab(float sec, const Src& src) {                      // press, play, press
        p->set(pCapture, 1); run(sec, src, false);
        if (p->engine.recording()) { p->set(pCapture, 0); run(128 / kSr, quiet(), false); }
    }
    void clear() { l.clear(); r.clear(); }
};
static float rms(const std::vector<float>& v, size_t a = 0, size_t b = 0) { if (!b) b = v.size(); double s = 0; for (size_t i = a; i < b; i++) s += double(v[i]) * v[i]; return float(std::sqrt(s / double(b - a + 1e-9))); }
static float peak(const std::vector<float>& v) { float p = 0; for (float x : v) p = std::max(p, std::fabs(x)); return p; }
static float db(float x) { return 20 * std::log10(x + 1e-9f); }
// lone steps: the second difference against the median of its neighbourhood (handbook, "Click tests that can see clicks")
static int steps(const std::vector<float>& v, float* worst = nullptr) {
    std::vector<float> d(v.size(), 0.f);
    for (size_t i = 1; i + 1 < v.size(); i++) d[i] = std::fabs(v[i + 1] - 2 * v[i] + v[i - 1]);
    int k = 0; float w = 0;
    for (size_t i = 220; i + 220 < d.size(); i++) {
        if (d[i] <= .0015f) continue;
        std::vector<float> m(d.begin() + long(i) - 220, d.begin() + long(i) + 220);
        std::nth_element(m.begin(), m.begin() + 220, m.end());
        const float ratio = d[i] / (m[220] + 1e-6f);
        if (ratio > 6) { if (getenv("DBG") && k < 4) std::printf("      at %zu: d2 %.5f ratio %.1f\n", i, d[i], ratio); k++; w = std::max(w, ratio); i += 220; }
    }
    if (worst) *worst = w;
    return k;
}
static double freq(const std::vector<float>& v) {
    double first = -1, last = -1; int n = 0;
    for (size_t i = 1; i < v.size(); i++) if (v[i - 1] <= 0 && v[i] > 0) { const double x = double(i) - 1 + v[i - 1] / (v[i - 1] - v[i]); if (first < 0) first = x; else n++; last = x; }
    return n > 0 ? n * double(kSr) / (last - first) : 0;
}
// loops only, one track heard
static void solo(Rig& g, int track) { g.p->set(pMix, 100); for (int k = 0; k < 3; k++) { g.p->set(trackParam(k, fLevel), k == track ? 80.f : 0.f); g.p->set(trackParam(k, fPan), 0); } }

static void fft(std::vector<double>& re, std::vector<double>& im) {
    const size_t n = re.size();
    for (size_t i = 1, j = 0; i < n; i++) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); } }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double a = -6.283185307179586 / double(len);
        for (size_t i = 0; i < n; i += len) for (size_t k = 0; k < len / 2; k++) {
            const double c = std::cos(a * double(k)), s = std::sin(a * double(k)), ur = re[i + k], ui = im[i + k];
            const double vr = re[i + k + len / 2] * c - im[i + k + len / 2] * s, vi = re[i + k + len / 2] * s + im[i + k + len / 2] * c;
            re[i + k] = ur + vr; im[i + k] = ui + vi; re[i + k + len / 2] = ur - vr; im[i + k + len / 2] = ui - vi;
        }
    }
}
// Power per bin of N Blackman-Harris windowed samples from `at`, scaled so that a full tone of amplitude a sums to a*a/2.
static std::vector<double> spectrum(const std::vector<float>& v, size_t at, size_t N) {
    std::vector<double> re(N), im(N, 0); double w2 = 0;
    for (size_t i = 0; i < N; i++) {
        const double x = 6.283185307179586 * double(i) / double(N);
        const double w = .35875 - .48829 * std::cos(x) + .14128 * std::cos(2 * x) - .01168 * std::cos(3 * x);
        re[i] = v[at + i] * w; w2 += w * w;
    }
    fft(re, im);
    std::vector<double> p(N / 2);
    for (size_t k = 0; k < N / 2; k++) p[k] = 2 * (re[k] * re[k] + im[k] * im[k]) / (double(N) * w2);
    return p;
}
// power away from [lo, hi] Hz (below 30 Hz ignored)
static double away(const std::vector<double>& p, double lo, double hi) {
    double s = 0; const double hz = kSr / 2 / double(p.size());
    for (size_t k = 0; k < p.size(); k++) { const double f = double(k) * hz; if (f > 30 && (f < lo || f > hi)) s += p[k]; }
    return s;
}
static double dB(double power) { return 10 * std::log10(power + 1e-20); }

static void folding() {
    char m[256];
    std::printf("folding when sped up (dB under the input tone; limit -50)\n");
    const float amp = .3f;
    const double ref = amp * amp / 2;
    for (int grain = 0; grain <= 1; grain++)
        for (int st : {7, 12}) {
            double worst = -200, level = 0;
            for (float hz : {5000.f, 9000.f, 15000.f}) {
                Rig g; g.grab(6, sine(hz, amp)); solo(g, 0); g.p->set(pSpeed, float(st)); g.p->set(pGrain, grain ? 100.f : 0.f);
                g.run(.9f, quiet(), false); g.clear(); g.run(.8f, quiet());
                const std::vector<double> p = spectrum(g.l, 0, 32768);
                const double want = hz * std::pow(2.0, st / 12.0), half = grain ? want * .015 + 120 : 40;
                const double other = dB((want < 22050 ? away(p, want - half, want + half) : away(p, 1e9, 1e9)) / ref / (grain ? 1 : 1));
                worst = std::max(worst, other);
                if (hz == 5000.f) level = dB((away(p, 1e9, 1e9) - away(p, want - half, want + half)) / ref);
            }
            std::snprintf(m, sizeof m, "%s +%d, sines 5 / 9 / 15 kHz: worst %.1f dB (5 kHz tone itself %.1f dB)", grain ? "grains" : "reader", st, worst, level);
            check(worst < -50 && level > -7, m);
        }
    for (int grain = 0; grain <= 1; grain++)
        for (int st : {7, 12}) {
            const double r = std::pow(2.0, st / 12.0), T = 8, f0 = 200, f1 = 20000;
            Rig g; double ph = 0;
            g.grab(float(T), [&](int i) { static int first = -1; if (first < 0 || i < first) first = i; const double t = (i - first) / double(kSr);
                                          ph += 6.283185307179586 * (f0 + (f1 - f0) * t / T) / kSr; return amp * float(std::sin(ph)); });
            solo(g, 0); g.p->set(pSpeed, float(st)); g.p->set(pGrain, grain ? 100.f : 0.f); g.clear(); g.run(float(T / r) - .05f, quiet());
            double worst = -200;
            const size_t N = 4096;
            for (size_t at = size_t(.7f * kSr); at + N < g.l.size(); at += N) {
                const std::vector<double> p = spectrum(g.l, at, N);
                const double rate = (f1 - f0) / T;                       // Hz of the take per second of the take
                const double a = r * (f0 + rate * r * (double(at) / kSr)), b = r * (f0 + rate * r * (double(at + N) / kSr));
                double lo = a - 120, hi = b + 120;
                if (grain) { lo = a - .5 * r * r * rate - a * .015 - 150; hi = b + b * .015 + 150; }   // grains play the last half second
                if (lo > 22050) lo = hi = 1e9;
                worst = std::max(worst, dB(away(p, lo, hi) / ref));
            }
            std::snprintf(m, sizeof m, "%s +%d, sweep 200 Hz - 20 kHz: worst frame %.1f dB", grain ? "grains" : "reader", st, worst);
            check(worst < -50, m);
        }
    {
        // Ten overdubs, each no longer than one pass of the take it reads, so that no loop seam is baked in and what is
        // left beside the tone is folding. From 800 Hz: 1.6, 3.2, 6.4, 12.8 kHz, and from the fifth on nothing may remain.
        Rig g; g.p->set(pMode, 1); g.run(.01f, quiet(), false); g.p->set(pCapture, 1); g.run(19.9f, sine(800, amp), false); g.p->set(pSpeed, 0);
        solo(g, 0); g.p->set(pCapture, 0); g.run(128 / kSr, quiet(), false);
        double worst = -200, fourth = -200;
        for (int k = 1; k <= 10; k++) {
            const float len = g.p->engine.seconds(0);
            g.p->set(pSpeed, 12); g.grab(std::max(.1f, len / 2 - .03f), quiet());
            const int frames = int(g.p->engine.seconds(0) * kSr);
            size_t N = 32768; int from = 2646;                                   // past the speed's glide
            while (N > 1024 && int(N) + from + 200 > frames) N /= 2;
            std::vector<float> take;
            for (size_t i = 0; i < N; i++) take.push_back(g.p->engine.sample(0, int(i) + from, 0) / 32767.f);
            const std::vector<double> p = spectrum(take, 0, N);
            const double want = 800 * std::pow(2.0, k);
            const double other = dB((want < 20000 ? away(p, want * .98 - 150, want * 1.02 + 150) : away(p, 1e9, 1e9)) / ref);
            worst = std::max(worst, other);
            if (k == 4) fourth = dB((away(p, 1e9, 1e9) - away(p, want * .98 - 150, want * 1.02 + 150)) / ref);
            if (getenv("DBG")) std::printf("      bounce %d: %.0f Hz, take %.3f s, away from it %.1f dB\n", k, want, frames / kSr, other);
        }
        std::snprintf(m, sizeof m, "ten overdubs at +12 from 800 Hz: worst %.1f dB; the 12.8 kHz tone of the fourth %.1f dB", worst, fourth);
        check(worst < -50 && fourth > -3, m);
    }
    std::printf("speed 0\n");
    {
        float worst = 0;
        for (float hz : {100.f, 5000.f, 15000.f, 18000.f, 20000.f}) {
            Rig g; g.grab(3, sine(hz, amp)); solo(g, 0); g.p->set(pSpeed, 5); g.run(.3f, quiet(), false); g.p->set(pSpeed, 0); g.run(.5f, quiet(), false);
            g.clear(); g.run(.8f, quiet());
            const std::vector<double> p = spectrum(g.l, 0, 16384);
            const float unity = .55f;                                       // the loop bus
            worst = std::max(worst, float(std::fabs(dB(away(p, 1e9, 1e9) / (ref * unity * unity)))));
        }
        std::snprintf(m, sizeof m, "flat at speed 0, also after a speed change: within %.3f dB up to 20 kHz", worst); check(worst < .1f, m);
    }
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    char m[256];
    std::printf("lengths and buttons\n");
    {
        Rig g; g.grab(3, hiss());
        const float a = g.p->engine.seconds(0), b = g.p->engine.seconds(1), c = g.p->engine.seconds(2);
        std::snprintf(m, sizeof m, "Replica: one press records all three, %.3f %.3f %.3f s of 3.000", a, b, c);
        check(std::fabs(a - 3) < .01f && a == b && b == c && g.p->engine.takeOf(0) == g.p->engine.takeOf(2), m);
        g.p->set(pCapture, 1); g.run(21, hiss(), false);
        std::snprintf(m, sizeof m, "stops itself at %.3f s; the button reads %d", g.p->engine.seconds(0), int(g.p->getBool(pCapture)));
        check(std::fabs(g.p->engine.seconds(0) - 20) < .001f && !g.p->engine.recording() && !g.p->getBool(pCapture), m);
        g.tap(pCapture); check(g.p->engine.recording(), "after the auto stop one tap records again");
        g.run(.5f, hiss(), false); g.tap(pCapture); check(!g.p->engine.recording(), "the next tap stops it");
        g.p->set(pCapture, 1); g.run(21, hiss(), false); g.p->set(pCapture, 1); g.run(.01f, hiss(), false);   // a host that never heard the button go out
        g.tap(pCapture); check(g.p->engine.recording(), "a press that sends only the other value still records");
        g.tap(pCapture);
        g.tap(pCapture); g.tap(pCapture); g.run(.2f, hiss(), false);
        std::snprintf(m, sizeof m, "two presses in a row give the shortest take, %.3f s", g.p->engine.seconds(0));
        check(std::fabs(g.p->engine.seconds(0) - .1f) < .005f, m);
    }
    {
        Rig g; g.bpm = 100; g.p->set(pSync, 1); g.grab(3.1f, hiss()); g.run(3, hiss(), false);
        const float one = g.p->engine.seconds(0);
        g.grab(6.5f, hiss()); g.run(1, hiss(), false);
        std::snprintf(m, sizeof m, "Sync at 100 BPM: 3.1 s gives %.3f, 6.5 s gives %.3f (bar = 2.400)", one, g.p->engine.seconds(0));
        check(std::fabs(one - 2.4f) < .001f && std::fabs(g.p->engine.seconds(0) - 7.2f) < .001f, m);
    }

    std::printf("seams and clicks\n");
    {
        Rig g; g.grab(2.0137f, sine(220)); solo(g, 0);
        g.p->set(pStart, 13); g.p->set(pEnd, 71); g.run(1, quiet(), false); g.clear(); g.run(8, quiet());
        float w; int k = steps(g.l, &w);
        std::snprintf(m, sizeof m, "a window loop, 8 s: %d clicks (worst %.1f), rms %.1f dB", k, w, db(rms(g.l)));
        check(k == 0 && rms(g.l) > .08f, m);
        for (float fade : {2.f, 200.f}) {
            g.p->set(pFade, fade); g.run(1, quiet(), false); g.clear(); g.run(5, quiet());
            std::snprintf(m, sizeof m, "Fade %d ms: %d clicks", int(fade), steps(g.l)); check(steps(g.l) == 0, m);
        }
        g.p->set(pFade, 12); g.clear();
        for (int i = 0; i < 40; i++) { g.p->set(pStart, float((i * 37) % 80)); g.p->set(pEnd, float((i * 53) % 100)); g.run(.17f, quiet()); }
        std::snprintf(m, sizeof m, "40 window jumps: %d clicks", steps(g.l)); check(steps(g.l) == 0, m);
        g.p->set(pStart, 0); g.p->set(pEnd, 100); g.clear();
        for (int i = 0; i < 30; i++) {
            g.p->set(pSpeed, float((i * 7) % 25 - 12)); g.p->set(pLoopLevel, i & 1 ? 40.f : 90.f); g.p->set(pPan, i & 1 ? -60.f : 60.f);
            g.p->set(pBand, i % 3 ? 45.f : 0.f); g.p->set(pRes, float(i * 3)); g.run(.15f, quiet());
        }
        std::snprintf(m, sizeof m, "stepping Speed, Level, Pan, Band, Res: %d clicks", steps(g.l)); check(steps(g.l) == 0, m);
        g.p->set(pSpeed, 0); g.p->set(pBand, 0); g.clear();
        g.p->set(pMod, -100); g.run(4, quiet()); g.p->set(pMod, 100); g.run(4, quiet());
        std::snprintf(m, sizeof m, "Mod both ways: %d clicks", steps(g.l)); check(steps(g.l) == 0, m);
        g.p->set(pMod, 0); g.clear();
        for (int i = 0; i < 12; i++) { g.p->set(pGrain, i & 1 ? 100.f : 0.f); g.run(.2f, quiet()); }
        std::snprintf(m, sizeof m, "Grain in and out: %d clicks", steps(g.l)); check(steps(g.l) == 0, m);
        g.p->set(pGrain, 0); g.clear();
        g.p->set(pCapture, 1); g.run(1.3f, sine(330), true); g.p->set(pCapture, 0); g.run(2, quiet());
        std::snprintf(m, sizeof m, "a new capture while the old take plays: %d clicks", steps(g.l)); check(steps(g.l) == 0, m);
        g.clear(); g.run(.5f, quiet()); g.tap(pErase); g.run(.5f, quiet());
        std::snprintf(m, sizeof m, "Erase Track: %d clicks, then %.0f dB", steps(g.l), db(rms(g.l, g.l.size() - 4000)));
        check(steps(g.l) == 0 && rms(g.l, g.l.size() - 4000) < 1e-4f && g.p->engine.takeOf(0) < 0 && g.p->engine.takeOf(1) >= 0, m);
        g.tap(pEraseAll); check(g.p->engine.takeOf(1) < 0 && g.p->engine.takeOf(2) < 0, "Erase All empties every track");
    }

    std::printf("speed, window\n");
    {
        Rig g; g.grab(3, sine(440)); solo(g, 0);
        float worst = 0;
        for (int st = -12; st <= 12; st++) {
            g.p->set(pSpeed, float(st)); g.run(.4f, quiet(), false); g.p->set(pStart, 0); g.clear();
            g.run(.5f, quiet());
            // measure on a stretch with no seam
            const double want = 440 * std::pow(2.0, st / 12.0);
            std::vector<double> x, per;                                  // the median period: a seam upsets one cycle only
            for (size_t i = 1; i < g.l.size(); i++) if (g.l[i - 1] <= 0 && g.l[i] > 0) x.push_back(double(i) - 1 + g.l[i - 1] / (g.l[i - 1] - g.l[i]));
            for (size_t i = 8; i < x.size(); i++) per.push_back((x[i] - x[i - 8]) / 8);
            std::nth_element(per.begin(), per.begin() + long(per.size() / 2), per.end());
            worst = std::max(worst, float(std::fabs(1200 * std::log2(kSr / per[per.size() / 2] / want))));
        }
        std::snprintf(m, sizeof m, "25 speeds: worst error %.1f cents", worst); check(worst < 3, m);
    }
    {
        Rig g; g.grab(2, hiss()); solo(g, 0); g.p->set(pStart, 50); g.p->set(pEnd, 50); g.p->set(pFade, 2); g.run(1, quiet(), false); g.clear(); g.run(2, quiet());
        // period of the shortest loop, by autocorrelation
        int best = 0; double bv = 0;
        for (int lag = 1000; lag < 4000; lag++) { double s = 0; for (int i = 0; i < 20000; i++) s += double(g.l[(size_t)i]) * g.l[size_t(i + lag)]; if (s > bv) { bv = s; best = lag; } }
        std::snprintf(m, sizeof m, "End at Start: the loop is %.1f ms long (minimum 50 less the 2 ms fade)", best * 1000 / kSr);
        check(best * 1000 / kSr > 45 && best * 1000 / kSr < 52, m);
        g.p->set(pStart, 90); g.p->set(pEnd, 5); g.clear(); g.run(1, quiet()); check(rms(g.l) > .02f, "End before Start still plays");
    }

    std::printf("multiply\n");
    {
        Rig g; g.p->set(pMode, 1); g.run(.01f, quiet(), false);
        check(g.p->getInt(trackParam(1, fMode)) == 0, "one Multiply track leaves the others");
        g.grab(1, sine(220)); check(g.p->engine.takeOf(0) >= 0 && g.p->engine.takeOf(1) < 0, "a Multiply capture records only its own track");
        solo(g, 0); g.run(.3f, quiet(), false); g.clear(); g.run(2, quiet()); const float r0 = rms(g.l);
        g.p->set(pSpeed, 7); g.p->set(pStart, 10); g.p->set(pEnd, 90);
        g.grab(1.2f, quiet()); g.run(.1f, quiet(), false);
        std::snprintf(m, sizeof m, "overdub bakes the cut: speed %d, window %.0f..%.0f, take %.2f s", g.p->getInt(pSpeed), g.p->get(pStart), g.p->get(pEnd), g.p->engine.seconds(0));
        check(g.p->getInt(pSpeed) == 0 && g.p->get(pStart) == 0 && g.p->get(pEnd) == 100 && std::fabs(g.p->engine.seconds(0) - 1.2f) < .01f, m);
        g.clear(); g.run(1, quiet()); std::snprintf(m, sizeof m, "and keeps the new pitch: %.1f Hz of %.1f", freq(std::vector<float>(g.l.begin() + 4000, g.l.begin() + 30000)), 220 * std::pow(2., 7. / 12)); check(std::fabs(freq(std::vector<float>(g.l.begin() + 4000, g.l.begin() + 30000)) - 329.6) < 5, m);
        g.p->set(pLoopLevel, 100); g.p->set(trackParam(0, fLevel), 100);
        float top = 0, last = 0;
        for (int i = 0; i < 20; i++) { g.grab(1.2f, quiet()); g.clear(); g.run(1.2f, quiet()); last = rms(g.l); top = std::max(top, peak(g.l)); }
        std::snprintf(m, sizeof m, "20 overdubs at Level 100: rms %.1f dB (first take %.1f), peak %.2f", db(last), db(r0), top);
        check(last < r0 * 1.8f && last > r0 * .25f && top < .9f, m);
        g.p->set(pLap, 1); g.run(.01f, quiet(), false); g.p->set(pMode, 1); g.run(.01f, quiet(), false);
        check(g.p->getInt(trackParam(0, fMode)) && g.p->getInt(trackParam(1, fMode)) && g.p->getInt(trackParam(2, fMode)), "a second Multiply track switches all three");
        g.p->set(pMode, 0); g.run(.01f, quiet(), false);
        check(!g.p->getInt(trackParam(1, fMode)) && g.p->getInt(trackParam(2, fMode)), "and one can be set back on its own");
    }

    std::printf("mix, age, engage, duck\n");
    {
        Rig g; g.p->set(pAge, 100); g.clear(); g.run(1, sine(1000)); Src s = sine(1000); float d = 0;
        for (size_t i = 0; i < g.l.size(); i++) d = std::max(d, std::fabs(g.l[i] - s(int(i) + g.t - int(g.l.size()))));
        std::snprintf(m, sizeof m, "Age full, nothing recorded: the dry sound is untouched (%.7f)", d); check(d < 1e-6f, m);
        g.p->set(pAge, 0); g.grab(1, sine(500)); g.run(.3f, quiet(), false);
        g.p->set(pMix, -100); g.run(.5f, quiet(), false); g.clear(); g.run(1, quiet()); check(rms(g.l) < 1e-5f, "Mix left: loops out");
        g.p->set(pMix, 100); g.run(.5f, quiet(), false); g.clear(); g.run(1, sine(1000)); const float wetOnly = rms(g.l);
        g.p->set(pMix, 0); g.run(.5f, quiet(), false); g.clear(); g.run(1, sine(1000)); 
        std::snprintf(m, sizeof m, "Mix noon carries both: %.1f dB, right end loops alone %.1f dB", db(rms(g.l)), db(wetOnly)); check(rms(g.l) > wetOnly * 1.1f && wetOnly > .05f, m);
        g.p->set(pOn, 0); g.run(.2f, quiet(), false); g.clear(); const int t0 = g.t; g.run(.5f, sine(700)); Src q = sine(700); d = 0;
        for (size_t i = 0; i < g.l.size(); i++) d = std::max(d, std::fabs(g.l[i] - q(t0 + int(i))));
        check(d == 0, "Engage off is bit exact"); g.p->set(pOn, 1); g.clear(); g.run(.3f, quiet()); check(rms(g.l, 4000) > .05f, "the loops carried on under it");
        g.p->set(pMix, 100); g.p->set(pDuck, 100); g.run(.5f, quiet(), false); g.clear(); g.run(1, quiet()); const float open = rms(g.l);
        g.clear(); g.run(1, hiss(.5f)); const float ducked = rms(g.l, 8000); g.clear(); g.run(2, quiet());
        std::snprintf(m, sizeof m, "Duck: %.1f dB under loud playing, back to %.1f dB after", db(ducked / open), db(rms(g.l, 44100) / open));
        check(ducked < open * .4f && std::fabs(db(rms(g.l, 44100) / open)) < 1.5f, m);
    }
    {
        // loud, then quiet: the loop level must not depend on what plays afterwards
        Rig g; g.grab(2, hiss(.5f)); g.p->set(pMix, 100); g.run(.5f, quiet(), false);
        g.clear(); g.run(2, hiss(.5f)); const float a = rms(g.l); g.clear(); g.run(2, hiss(.005f)); const float b = rms(g.l);
        std::snprintf(m, sizeof m, "loop level after loud / quiet playing: %.1f / %.1f dB", db(a), db(b)); check(std::fabs(db(a / b)) < 1, m);
        g.p->set(pAge, 100); g.run(1, quiet(), false); g.clear(); g.run(2, quiet()); std::snprintf(m, sizeof m, "dusty side on a loop: peak %.2f", peak(g.l)); check(peak(g.l) < 1, m);
    }

    std::printf("the two views\n");
    {
        Rig g; int bad = 0;
        for (int i = 0; i < 3000; i++) {
            const int lap = g.p->getInt(pLap);
            const int f = int(rs % 9); noise();
            if (i % 7 == 0) g.p->setNormalised(pLap, float(rs % 3) / 2);
            else g.p->setNormalised(rs % 2 ? kFace[f] : trackParam(int((rs >> 3) % 3), f), std::fabs(noise()));
            (void)lap;
            for (int k = 0; k < kFields; k++) bad += g.p->getNormalised(kFace[k]) != g.p->getNormalised(trackParam(g.p->getInt(pLap), k));
        }
        std::snprintf(m, sizeof m, "3000 random turns and Lap changes: %d disagreements", bad); check(!bad, m);
        bad = 0;
        for (int pr = 0; pr < g.p->numPrograms(); pr++) {
            g.p->setProgram(pr);
            for (int k = 0; k < kFields; k++) bad += g.p->getNormalised(kFace[k]) != g.p->getNormalised(trackParam(g.p->getInt(pLap), k));
        }
        std::snprintf(m, sizeof m, "after each of %d programs: %d disagreements", g.p->numPrograms(), bad); check(!bad, m);
    }

    std::printf("Init, state, bend, abuse\n");
    {
        Rig g(true); g.run(.5f, quiet(), false); check(!g.p->engine.recording(), "Init waits for a sound");
        g.run(1, sine(300), false); check(g.p->engine.recording() && g.p->getBool(pCapture), "Init captures on the first sound, the lamp lit");
        g.run(4, sine(300), false);
        check(!g.p->getBool(pAuto), "Auto has switched itself off");
        std::snprintf(m, sizeof m, "and plays %.2f s by itself", g.p->engine.seconds(0)); check(!g.p->engine.recording() && !g.p->getBool(pCapture) && std::fabs(g.p->engine.seconds(0) - 4) < .01f, m);
        g.run(.5f, quiet(), false); g.clear(); g.run(1, quiet()); check(rms(g.l) > .03f, "the loops are heard");
        g.tap(pEraseAll); g.run(1, sine(300), false); check(!g.p->engine.recording() && !g.p->getBool(pAuto), "after Erase All it waits for the button");
        const std::vector<uint8_t> st = g.p->internalSaveState();
        Rig b(true); b.p->internalLoadState(st.data(), st.size()); b.p->reset(); b.run(1, sine(300), false);
        check(!b.p->engine.recording() && b.p->engine.takeOf(0) < 0, "a project saved after Auto's capture does not capture again");
        b.p->setProgram(1); b.run(.1f, quiet(), false); b.p->setProgram(0); b.run(.5f, sine(300), false);
        check(b.p->engine.recording(), "picking Init again arms it");
    }
    {
        Rig a; a.p->set(pLap, 2); a.p->set(pSpeed, 5); a.p->set(pCapture, 1); a.run(.5f, hiss(), false);
        const std::vector<uint8_t> st = a.p->internalSaveState();
        Rig b; b.p->internalLoadState(st.data(), st.size()); b.p->reset(); b.clear(); b.run(.5f, sine(900));
        check(!b.p->engine.recording() && b.p->engine.takeOf(0) < 0 && b.p->getInt(trackParam(2, fSpeed)) == 5 && b.p->getInt(pSpeed) == 5 && std::fabs(peak(b.l) - .3f) < .001f,
              "a loaded project keeps the knobs, starts empty, passes audio, records nothing");
    }
    {
        auto render = [](bool knobs) {
            Rig g; if (knobs) for (int i = bSlip; i < bBend; i++) g.p->set(i, 90);
            rs = 7; g.grab(1, hiss()); g.p->set(pGrain, 60); g.p->set(pMod, 50); g.run(3, hiss()); return g.l;
        };
        check(render(false) == render(true), "Bend off: the BENT knobs change nothing, bit for bit");
    }
    {
        Rig g; g.grab(1, [](int i) { return i % 977 == 0 ? NAN : (i % 1777 == 0 ? INFINITY : 8.f * noise()); });
        for (int i = 0; i < kCount; i++) if (i != pOn && i != pCapture && i != pErase && i != pEraseAll && i != pLap) g.p->setNormalised(i, 1);
        g.p->set(pMix, 100); g.p->set(pLevel, 0); g.clear(); g.run(3, [](int i) { return i % 977 == 0 ? NAN : noise(); });
        bool fin = true; for (float x : g.l) fin &= std::isfinite(x);
        g.run(.01f, quiet(), false); g.clear(); g.run(3, quiet()); for (float x : g.l) fin &= std::isfinite(x);
        std::snprintf(m, sizeof m, "everything at full, broken input: finite, peak %.2f", peak(g.l)); check(fin && peak(g.l) < 1.3f, m);
    }

    std::printf("Lap while recording\n");
    {
        Rig g; g.p->set(pCapture, 1); g.run(1, sine(300), false); g.p->set(pLap, 1); g.run(.2f, quiet(), false);
        std::snprintf(m, sizeof m, "a Lap change stops it: take %.3f s, button %d", g.p->engine.seconds(0), int(g.p->getBool(pCapture)));
        check(!g.p->engine.recording() && !g.p->getBool(pCapture) && std::fabs(g.p->engine.seconds(0) - 1) < .01f, m);
    }
    folding();

    std::printf("memory and CPU\n");
    {
        Rig g; const double mb = g.p->engine.bytes() / 1048576.0; Rig h(false, 48000);
        std::snprintf(m, sizeof m, "memory per instance %.1f MB at 44.1 kHz, %.1f MB at 48 kHz (5 takes of 20 s, 16 bit)", mb, h.p->engine.bytes() / 1048576.0); check(h.p->engine.bytes() < 21u << 20, m);
    }
    {
        double best = 1e9;
        for (int run = 0; run < 5; run++) {
            Rig g; g.grab(4, hiss());
            for (int k = 0; k < 3; k++) { g.p->set(trackParam(k, fGrain), 60); g.p->set(trackParam(k, fBand), 50); g.p->set(trackParam(k, fSpeed), 7); g.p->set(trackParam(k, fMod), 60); }
            g.p->set(pDensity, 100); g.p->set(pAge, 80); g.p->set(pDuck, 40); g.p->set(pLowCut, 30); g.p->set(pCapture, 1);
            const auto t0 = std::chrono::steady_clock::now();
            g.run(10, hiss(), false);
            best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 10);
        }
        std::snprintf(m, sizeof m, "3 tracks, grains, +7, Age, recording: %.2f %% of one core (best of 5)", best * 100); check(best < .03, m);
    }
    std::printf("%d failures\n", fails);
    return fails ? 1 : 0;
}
