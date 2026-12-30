// Snipz - three short tape tracks of the same moment, cut three ways. The sound is made in sn_engine.h; this file is the
// front panel: parameters, the Lap switch, the buttons, programs and the clock.
//
// input -> [Capture: up to 20 s] -> track 1 / 2 / 3 (window, speed, grains, band-pass, level, pan) -> Age -> Mix
//
// The panel's face and deck show ONE track (Lap): Start, End, Mod, Loop Level, Speed, Band, Res, Pan, Grain, Mode. The other
// pages show all three. parameterChanged() keeps the two views the same, at once, whichever side is turned.
//
// Recordings are not saved with the project. MIT, (c) 2026 GreasyCratez.
#include "mpc_plugin.h"
#include "gc_preset_report.h"
#include "sn_engine.h"

#include <atomic>
#include <cstdio>
#include <initializer_list>
#include <utility>

namespace {
// Order and ids are permanent once released.
enum P { pLevel, pStart, pEnd, pMod, pLoopLevel, pAge, pMix, pLap, pCapture, pOn,
         pSpeed, pBand, pRes, pPan, pGrain, pMode, pDensity, pAuto, pSync, pFade, pLowCut, pDuck, pErase, pEraseAll,
         pTracks, bSlip = pTracks + 30, bPeel, bBleed, bDrag, bWeak, bJam, bFlip, bBend, kCount };
// The ten things each track has, in the order they sit in the parameter list from pTracks on.
enum F { fStart, fEnd, fMod, fLevel, fSpeed, fBand, fRes, fPan, fGrain, fMode, kFields };
const int kFace[kFields] = {pStart, pEnd, pMod, pLoopLevel, pSpeed, pBand, pRes, pPan, pGrain, pMode};
inline int trackParam(int t, int f) { return pTracks + t * kFields + f; }
}

class Snipz : public mpc::Plugin
{
    static mpc::PluginInfo infoForHost()
    {
        mpc::PluginInfo i;
        i.name = "Snipz"; i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('S', 'n', 'p', 'z');
        i.version = 1000; i.isInstrument = false;
        i.numInputs = i.numOutputs = 2; i.tailSamples = 44100 * 20;
        return i;
    }

public:
    sn::Engine engine;                     // public: the tests look at what it did

    Snipz() : mpc::Plugin(infoForHost())
    {
        addParam(mpc::floatParam("level", "Output", -24, 12, 0, "", 1));             // harmless when the host nudges it
        addParam(mpc::floatParam("start", "Start", 0, 100, 0, "", 1));
        addParam(mpc::floatParam("end", "End", 0, 100, 100, "", 1));
        addParam(mpc::intParam("mod", "Mod", -100, 100, 0, ""));
        addParam(mpc::intParam("loop", "Loop Level", 0, 100, 80, ""));
        addParam(mpc::intParam("age", "Age", -100, 100, 0, ""));
        addParam(mpc::intParam("mix", "Mix", -100, 100, 0, ""));
        addParam(mpc::choiceParam("lap", "Lap", {"Track 1", "Track 2", "Track 3"}, 0));
        addParam(mpc::boolParam("capture", "Capture", false));
        addParam(mpc::boolParam("on", "Engage", true));
        addParam(mpc::intParam("speed", "Speed", -12, 12, 0, ""));
        addParam(mpc::intParam("band", "Band", 0, 100, 0, ""));
        addParam(mpc::intParam("res", "Res", 0, 100, 30, ""));
        addParam(mpc::intParam("pan", "Pan", -100, 100, 0, ""));
        addParam(mpc::intParam("grain", "Grain", 0, 100, 0, ""));
        addParam(mpc::choiceParam("mode", "Mode", {"Replica", "Multiply"}, 0));
        addParam(mpc::intParam("density", "Density", 0, 100, 35, ""));
        addParam(mpc::boolParam("auto", "Auto", true));
        addParam(mpc::boolParam("sync", "Sync", false));
        addParam(mpc::logParam("fade", "Fade", 2, 200, 12, "", 0));
        addParam(mpc::intParam("lowcut", "Low Cut", 0, 100, 0, ""));
        addParam(mpc::intParam("duck", "Duck", 0, 100, 0, ""));
        addParam(mpc::boolParam("erase", "Erase Track", false));
        addParam(mpc::boolParam("erase_all", "Erase All", false));
        static const char* const kIds[kFields] = {"start", "end", "mod", "level", "speed", "band", "res", "pan", "grain", "mode"};
        static const char* const kNames[kFields] = {"Start", "End", "Mod", "Level", "Speed", "Band", "Res", "Pan", "Grain", "Mode"};
        for (int t = 0; t < sn::kTracks; t++)
        {
            char id[16], name[20];
            for (int f = 0; f < kFields; f++)
            {
                std::snprintf(id, sizeof id, "t%d_%s", t + 1, kIds[f]);
                std::snprintf(name, sizeof name, "T%d %s", t + 1, kNames[f]);
                if (f == fStart) addParam(mpc::floatParam(id, name, 0, 100, 0, "", 1));
                else if (f == fEnd) addParam(mpc::floatParam(id, name, 0, 100, 100, "", 1));
                else if (f == fMod || f == fPan) addParam(mpc::intParam(id, name, -100, 100, 0, ""));
                else if (f == fLevel) addParam(mpc::intParam(id, name, 0, 100, 80, ""));
                else if (f == fSpeed) addParam(mpc::intParam(id, name, -12, 12, 0, ""));
                else if (f == fRes) addParam(mpc::intParam(id, name, 0, 100, 30, ""));
                else if (f == fMode) addParam(mpc::choiceParam(id, name, {"Replica", "Multiply"}, 0));
                else addParam(mpc::intParam(id, name, 0, 100, 0, ""));
            }
        }
        static const char* const kBentId[7] = {"b_slip", "b_peel", "b_bleed", "b_drag", "b_weak", "b_jam", "b_flip"};
        static const char* const kBent[7] = {"Slip", "Peel", "Bleed", "Drag", "Weak Erase", "Jam", "Flip"};
        for (int k = 0; k < 7; k++) addParam(mpc::intParam(kBentId[k], kBent[k], 0, 100, 0, ""));
        addParam(mpc::boolParam("b_bend", "Bend", false));
        programs();
        setProgram(0);                       // the loaded state is Init
        dirty_.store(0);
    }

    void prepare(double rate, int) override
    {
        const float r = float(rate > 0 ? rate : 44100);
        if (r != rate_) { rate_ = r; engine.prepare(r); }        // a resume at the same rate keeps the tapes
    }
    void reset() override { engine.quiet(); resync_.store(true, std::memory_order_release); }

    // Keeps the chosen track and its own parameters equal. Called from whichever thread set a value: stores only.
    void parameterChanged(int i, float) override
    {
        if (i == pLap) { showTrack(); return; }
        if (i >= pTracks && i < bSlip)
        {
            const int t = (i - pTracks) / kFields, f = (i - pTracks) % kFields;
            if (t == getInt(pLap)) mirror(i, kFace[f]);
            return;
        }
        for (int f = 0; f < kFields; f++)
            if (i == kFace[f]) { mirror(i, trackParam(getInt(pLap), f)); return; }
    }

    bool formatValue(int i, float v, std::string& out) override
    {
        char s[32];
        const int n = int(std::floor(v + .5f));
        int f = -1;
        if (i >= pTracks && i < bSlip) f = (i - pTracks) % kFields;
        for (int k = 0; k < kFields; k++) if (i == kFace[k]) f = k;
        if (f == fMode) return false;
        if (i == pLevel) std::snprintf(s, sizeof s, v > .04f ? "+%.1f dB" : v < -.04f ? "%.1f dB" : "0.0 dB", double(v));
        else if (f == fStart || f == fEnd) std::snprintf(s, sizeof s, "%.1f %%", double(v));
        else if (f == fMod)
        {
            if (n == 0) std::snprintf(s, sizeof s, "Still"); else std::snprintf(s, sizeof s, n < 0 ? "Jump %d" : "Glide %d", std::abs(n));
        }
        else if (f == fSpeed) std::snprintf(s, sizeof s, n ? "%+d st" : "0 st", n);
        else if (f == fBand)
        {
            if (n == 0) std::snprintf(s, sizeof s, "Off");
            else if (sn::bandHz(v * .01f) < 1000) std::snprintf(s, sizeof s, "%.0f Hz", double(sn::bandHz(v * .01f)));
            else std::snprintf(s, sizeof s, "%.1f kHz", double(sn::bandHz(v * .01f)) * .001);
        }
        else if (f == fPan)
        {
            if (n == 0) std::snprintf(s, sizeof s, "C"); else std::snprintf(s, sizeof s, n < 0 ? "L %d" : "R %d", std::abs(n));
        }
        else if (i == pAge)
        {
            if (n == 0) std::snprintf(s, sizeof s, "New"); else std::snprintf(s, sizeof s, n < 0 ? "Worn %d" : "Dusty %d", std::abs(n));
        }
        else if (i == pMix)
        {
            if (n == 0) std::snprintf(s, sizeof s, "Both");
            else if (n >= 100) std::snprintf(s, sizeof s, "Loops");
            else if (n <= -100) std::snprintf(s, sizeof s, "Dry");
            else std::snprintf(s, sizeof s, n < 0 ? "Dry +%d" : "Loop +%d", std::abs(n));
        }
        else if (i == pDensity) std::snprintf(s, sizeof s, "%.0f ms", double(sn::grainMs(v * .01f)));
        else if (i == pFade) std::snprintf(s, sizeof s, "%d ms", n);
        else if (i == pLap || i == pCapture || i == pOn || i == pAuto || i == pSync || i == pErase || i == pEraseAll || i == bBend) return false;
        else std::snprintf(s, sizeof s, "%d %%", n);
        out = s;
        return true;
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        if (n <= 0 || ctx.numOutputs < 1 || !ctx.outputs) return;
        float v[kCount];
        for (int i = 0; i < kCount; i++) v[i] = get(i);

        sn::Settings s;
        s.lap = int(v[pLap] + .5f);
        for (int t = 0; t < sn::kTracks; t++)
        {
            const float* q = v + trackParam(t, 0);
            sn::TrackSet& k = s.t[t];
            k.start = q[fStart] * .01f; k.end = q[fEnd] * .01f; k.mod = q[fMod] * .01f; k.level = q[fLevel] * .01f; k.speed = q[fSpeed];
            k.band = q[fBand] * .01f; k.res = q[fRes] * .01f; k.pan = q[fPan] * .01f; k.grain = q[fGrain] * .01f; k.multiply = q[fMode] > .5f;
        }
        const bool tempo = ctx.transport.valid && ctx.transport.tempoValid && ctx.transport.bpm >= 20 && ctx.transport.bpm <= 400;
        s.barS = 240.f / (tempo ? float(ctx.transport.bpm) : 120.f);
        s.out = std::pow(10.f, v[pLevel] * .05f);
        s.age = v[pAge] * .01f; s.mix = v[pMix] * .01f; s.density = v[pDensity] * .01f; s.fadeMs = v[pFade];
        s.lowCut = v[pLowCut] * .01f; s.duck = v[pDuck] * .01f;
        s.engage = v[pOn] > .5f; s.sync = v[pSync] > .5f; s.autoCap = v[pAuto] > .5f;
        if (v[bBend] > .5f)
        {
            s.slip = v[bSlip] * .01f; s.peel = v[bPeel] * .01f; s.bleed = v[bBleed] * .01f; s.drag = v[bDrag] * .01f;
            s.weak = v[bWeak] * .01f; s.jam = v[bJam] * .01f; s.flip = v[bFlip] * .01f;
        }

        // Buttons act on every change of their value. After a load or a preset pick they are only looked at.
        const bool fresh = resync_.exchange(false, std::memory_order_acq_rel);
        const int prog = currentProgram();
        const bool picked = prog != program_;
        program_ = prog;
        const bool cap = v[pCapture] > .5f, er = v[pErase] > .5f, erAll = v[pEraseAll] > .5f, au = v[pAuto] > .5f;
        if (!fresh && !picked)
        {
            if (cap != cap_) engine.capture(s);
            else if (s.lap != lap_ && engine.recording() && !engine.stopping()) engine.capture(s);   // Lap ends a recording
            if (er != er_) engine.erase(s.lap);
            if (erAll != erAll_) engine.eraseAll();
        }
        // A pick or a load is reported by gc_preset_report.h (or the MPC redraws): our own mirror marks are dropped.
        if (fresh || picked) dirty_.store(0, std::memory_order_release);
        if (picked || (au && !au_)) engine.arm();
        int multi = 0;
        for (int k = 0; k < sn::kTracks; k++) multi += s.t[k].multiply ? 1 : 0;
        if (!fresh && !picked && multi == 2 && multi_ < 2) pairUp();
        multi_ = multi;
        cap_ = cap; er_ = er; erAll_ = erAll; au_ = au; lap_ = s.lap;

        // In-place buffers are fine: every frame is read before it is written.
        const float* in[2] = {nullptr, nullptr};
        for (int c = 0; c < 2; c++) if (ctx.inputs && ctx.numInputs > 0) in[c] = ctx.inputs[std::min(c, ctx.numInputs - 1)];
        float zero[64], spare[64];
        for (int at = 0; at < n;)
        {
            const int m = std::min(n - at, 64);
            if (!in[0] || !in[1]) std::fill(zero, zero + m, 0.f);
            engine.process(s, in[0] ? in[0] + at : zero, in[1] ? in[1] + at : zero, ctx.outputs[0] + at,
                           ctx.numOutputs > 1 && ctx.outputs[1] ? ctx.outputs[1] + at : spare, m);
            at += m;
        }
        report();
    }

private:
    // ---- the two views ------------------------------------------------------------------------------------------------
    void mirror(int from, int to)
    {
        const float x = getNormalised(from);
        if (getNormalised(to) == x) return;
        mark(to);
        setNormalised(to, x);                  // calls parameterChanged(to), which finds nothing left to do
    }
    void showTrack() { for (int f = 0; f < kFields; f++) mirror(trackParam(getInt(pLap), f), kFace[f]); }
    void pairUp()                              // a second Multiply track switches all three
    {
        for (int k = 0; k < sn::kTracks; k++)
        {
            const int i = trackParam(k, fMode);
            if (getInt(i) == 1) continue;
            mark(i);
            set(i, 1.f);
        }
    }
    void mark(int i) { dirty_.fetch_or(uint64_t(1) << i, std::memory_order_release); }
    // Audio thread: tell the MPC about values the plugin itself moved, a few a block, only after a user's action.
    void report()
    {
        if (engine.ev.automatic)                   // Auto has done its job: off, so a saved project stays off
        {
            if (au_) { set(pAuto, 0.f); au_ = false; mark(pAuto); }
        }
        if (engine.ev.started || engine.ev.stopped)
        {
            const bool on = engine.recording();
            if (cap_ != on) { set(pCapture, on ? 1.f : 0.f); cap_ = on; mark(pCapture); }
        }
        if (engine.ev.baked)
        {
            for (int t = 0; t < sn::kTracks; t++)
            {
                if (!(engine.ev.baked & (1 << t))) continue;
                const float to[3] = {0.f, 100.f, 0.f};
                const int f[3] = {fStart, fEnd, fSpeed};
                for (int k = 0; k < 3; k++) { mark(trackParam(t, f[k])); set(trackParam(t, f[k]), to[k]); }
            }
        }
        engine.ev = sn::Events();
        uint64_t d = dirty_.load(std::memory_order_acquire);
        for (int sent = 0; d && sent < 8; ++sent)
        {
            const int i = __builtin_ctzll(d);
            dirty_.fetch_and(~(uint64_t(1) << i), std::memory_order_acq_rel);
            d &= d - 1;
            notifyHostParameterChanged(i);
        }
    }

    // ---- programs -----------------------------------------------------------------------------------------------------
    struct Cut { float start, end; int mod, level, speed, band, res, pan, grain, multi; };
    static Cut cut(float start = 0, float end = 100, int speed = 0, int pan = 0, int level = 80) { return {start, end, 0, level, speed, 0, 30, pan, 0, 0}; }
    using Set = std::initializer_list<std::pair<int, float>>;
    void prog(const char* name, Cut a, Cut b, Cut c, Set set = {})
    {
        std::vector<float> v((size_t)kCount, 0.f);
        for (int i = 0; i < kCount; i++) v[(size_t)i] = param(i).toPlain(getNormalised(i));
        v[pAuto] = 0;
        const Cut* k[3] = {&a, &b, &c};
        for (int t = 0; t < 3; t++)
        {
            const float q[kFields] = {k[t]->start, k[t]->end, float(k[t]->mod), float(k[t]->level), float(k[t]->speed),
                                      float(k[t]->band), float(k[t]->res), float(k[t]->pan), float(k[t]->grain), float(k[t]->multi)};
            for (int f = 0; f < kFields; f++) v[(size_t)trackParam(t, f)] = q[f];
        }
        for (auto& p : set) v[(size_t)p.first] = p.second;
        for (int f = 0; f < kFields; f++) v[(size_t)kFace[f]] = v[(size_t)trackParam(int(v[pLap]), f)];
        addProgram(name, v);
    }
    static Cut with(Cut c, int mod, int band = 0, int res = 30, int grain = 0, int multi = 0)
    {
        c.mod = mod; c.band = band; c.res = res; c.grain = grain; c.multi = multi;
        return c;
    }
    void programs()
    {
        // Init: captures by itself on the first sound (4 s), so something answers at once.
        prog("Init", cut(0, 100, 0, -35, 47), with(cut(20, 58, 7, 40, 36), 22), with(cut(50, 100, -12, 0, 40), 0, 0, 30, 45), {{pAuto, 1}});
        // three speeds, drifting apart
        prog("Three Of Me", cut(0, 100, 0, 0), cut(0, 92, 7, -60, 62), cut(0, 85, -12, 60, 72));
        prog("Paper Choir", with(cut(0, 100, 12, -50, 58), 30, 0, 30, 70), with(cut(5, 90, 7, 50, 62), 25, 0, 30, 70), with(cut(10, 100, 0, 0, 70), 20, 0, 30, 60), {{pDensity, 20}, {pAge, -20}});
        prog("Slow Scissors", cut(0, 63, 0, -30), cut(31, 100, -5, 30), cut(12, 47, -12, 0, 70), {{pFade, 80}, {pAge, -30}});
        prog("Small Wandering", cut(0, 100, 0, -40, 72), with(cut(40, 48, 0, 45, 70), 60), with(cut(10, 75, -7, 10, 62), 25));
        prog("Octave Stairs", cut(0, 100, -12, 0, 74), cut(0, 50, 0, -55, 66), cut(0, 25, 12, 55, 54));
        prog("Fifth Column", cut(0, 100, -5, -45), cut(8, 96, 2, 0, 62), cut(16, 90, 7, 45, 62), {{pFade, 60}});
        prog("Half Remembered", with(cut(0, 100, -12, -20), 0, 56, 20), with(cut(30, 80, 0, 35, 64), 35, 70, 25), cut(0, 100, 0, 0, 40), {{pAge, -55}, {pMix, 20}});
        prog("Warbled Letter", cut(0, 100, 0, -25), with(cut(0, 100, -2, 25, 70), 15), with(cut(25, 75, 3, 0, 55), 30), {{pAge, -78}});
        prog("Attic Dust", cut(0, 100, -3, -30), cut(15, 70, -12, 30, 66), with(cut(35, 65, 0, 0, 60), -20), {{pAge, 70}});
        prog("Band Saw", with(cut(0, 100, 0, -60), 0, 42, 70), with(cut(0, 100, 0, 0), 0, 63, 72), with(cut(0, 100, 12, 60, 68), 0, 84, 75), {{pFade, 30}});
        prog("Wandering Filter", with(cut(0, 100, 0, -40, 95), 30, 38, 82), with(cut(10, 60, 7, 40, 80), 45, 66, 80), with(cut(0, 100, -12, 0, 80), 0, 24, 40));
        // grains
        prog("Confetti", with(cut(0, 100, 12, -55, 70), -30, 0, 30, 100), with(cut(20, 80, 7, 55, 70), -45, 0, 30, 100), with(cut(0, 100, 0, 0, 80), 0, 0, 30, 100), {{pDensity, 75}});
        prog("Fog Roll", with(cut(0, 100, -12, -35), 40, 0, 30, 100), with(cut(0, 100, -5, 35), 55, 0, 30, 100), with(cut(0, 100, 0, 0, 72), 20, 0, 30, 100), {{pDensity, 0}, {pAge, -25}});
        prog("Half Shredded", cut(0, 100, 0, 0), with(cut(0, 100, 12, -60, 62), 20, 0, 30, 100), with(cut(0, 100, -12, 60, 72), 20, 0, 30, 100), {{pDensity, 55}});
        // rhythm (Sync: captures round to bars)
        prog("Bar Cutter", cut(0, 50, 0, -35), cut(50, 75, 0, 35, 76), cut(75, 100, 12, 0, 54), {{pSync, 1}, {pFade, 4}});
        prog("Eighth Snips", cut(0, 12.5f, 0, 0, 76), cut(50, 62.5f, -12, -45, 74), cut(25, 37.5f, 12, 45, 60), {{pSync, 1}, {pFade, 3}});
        prog("Jump Cuts", with(cut(0, 40, 0, -30), -55), with(cut(30, 70, 0, 30, 74), -70), with(cut(55, 100, -12, 0, 68), -40), {{pSync, 1}, {pFade, 5}});
        prog("Low Loaf", cut(0, 100, -12, 0, 90), with(cut(0, 100, -12, -40, 62), 18), cut(0, 50, 0, 40, 56), {{pLowCut, 0}, {pAge, -40}, {pDuck, 35}});
        prog("High Lace", cut(0, 100, 12, -55, 62), cut(0, 70, 12, 55, 58), with(cut(0, 100, 7, 0, 60), 25, 0, 30, 50), {{pLowCut, 70}, {pFade, 45}});
        prog("Under The Voice", cut(0, 100, 0, -50), cut(0, 66, 7, 50, 66), cut(0, 100, -12, 0, 70), {{pDuck, 75}, {pFade, 100}});
        // piling up (Multiply: capture, then capture again)
        prog("Pile Up", with(cut(0, 100, -5, 0), 0, 0, 30, 0, 1), with(cut(0, 100, 0, -40, 0), 0, 0, 30, 0, 1), with(cut(0, 100, 0, 40, 0), 0, 0, 30, 0, 1), {{pFade, 25}});
        prog("Glue Stick", with(cut(0, 100, 12, -30), 15, 0, 30, 40, 1), with(cut(0, 100, -12, 30), 15, 0, 30, 40, 1), with(cut(0, 100, 7, 0, 60), 0, 0, 30, 0, 1), {{pDensity, 40}, {pAge, -20}});
        prog("Tape Forward", cut(0, 100, 0, -45), cut(0, 75, 7, 45, 64), cut(0, 50, -12, 0, 72), {{pMix, 22}});
        // bent
        prog("Bent: Loose Blades", cut(0, 50, 0, -35), cut(25, 75, 7, 35, 66), cut(50, 100, -12, 0, 70), {{bBend, 1}, {bSlip, 80}, {bFlip, 55}});
        prog("Bent: Peeling Splice", cut(0, 30, 0, -40), cut(20, 45, 0, 40, 72), cut(0, 100, -12, 0, 70), {{bBend, 1}, {bPeel, 90}, {bDrag, 60}});
        prog("Bent: Cross Talk", with(cut(0, 100, 0, -90), 0, 40, 65), with(cut(0, 100, 7, 90, 66), 0, 70, 65), cut(0, 100, -12, 0, 60), {{bBend, 1}, {bBleed, 70}, {bDrag, 35}, {bWeak, 60}});
        prog("Bent: Jammed Teeth", with(cut(0, 100, 0, -30), 0, 0, 30, 100), with(cut(0, 100, 7, 30), 0, 0, 30, 100), with(cut(0, 100, -12, 0), 0, 0, 30, 70), {{bBend, 1}, {bJam, 75}, {bSlip, 30}, {pDensity, 65}});
    }

    float rate_ = 0;
    std::atomic<uint64_t> dirty_{0};
    std::atomic<bool> resync_{true};
    bool cap_ = false, er_ = false, erAll_ = false, au_ = false;
    int program_ = 0, multi_ = 0, lap_ = 0;
};
static_assert(kCount <= 64, "the report mask has 64 bits");
#ifndef SNIPZ_NO_ENTRY
GC_PLUGIN_ENTRY(Snipz)
#endif
