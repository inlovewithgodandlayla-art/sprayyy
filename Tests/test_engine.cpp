// Offline tests of the SPRAY DSP engine (no JUCE needed).
// Build:  g++ -std=c++17 -O2 -I../Source test_engine.cpp -o test_engine && ./test_engine
#include "SprayEngine.h"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

using namespace spray;
using Buf = std::vector<float>;
static const double SR = 44100.0;
static int failures = 0, checks = 0;

#define CHECK(name, cond, ...) do { ++checks; bool ok_ = (cond); \
    std::printf("  [%s] %s", ok_ ? "PASS" : "FAIL", name); std::printf(" " __VA_ARGS__); std::printf("\n"); \
    if (!ok_) ++failures; } while (0)

struct Stereo { Buf L, R; };
struct Ev { long long at; bool on; };   // trigger on/off at sample

static Stereo vocal (double sec)
{
    const int n = (int) (sec * SR); Stereo s { Buf ((size_t) n), Buf ((size_t) n) };
    double ph = 0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / SR;
        const double f0 = 130.0 + 70.0 * std::sin (6.2831853 * 0.35 * t) + 15.0 * std::sin (6.2831853 * 2.3 * t);
        ph += 6.2831853 * f0 / SR;
        double v = 0; for (int h = 1; h <= 6; ++h) v += std::sin (ph * h + 0.3 * h) / h;
        const double e = std::pow (std::sin (6.2831853 * 3.1 * t) * 0.5 + 0.5, 1.5) * 0.85 + 0.15;
        s.L[(size_t) i] = (float) (0.35 * v * e);
        s.R[(size_t) i] = (float) (0.28 * v * e);
    }
    return s;
}
static Stereo tone (double sec, double f, double amp)
{
    const int n = (int) (sec * SR); Stereo s { Buf ((size_t) n), Buf ((size_t) n) };
    for (int i = 0; i < n; ++i) s.L[(size_t) i] = s.R[(size_t) i] = (float) (amp * std::sin (6.2831853 * f * i / SR));
    return s;
}

// Render through the engine, splitting the block exactly at trigger events.
static Stereo render (Engine& e, const Stereo& in, const Params& p, std::vector<Ev> evs)
{
    Stereo out = in;
    const long long n = (long long) in.L.size();
    long long pos = 0; bool state = false; size_t k = 0;
    while (pos < n)
    {
        while (k < evs.size() && evs[k].at <= pos) { state = evs[k].on; ++k; }
        long long end = (k < evs.size()) ? std::min<long long> (evs[k].at, n) : n;
        end = std::min (end, pos + 512);
        e.processBlock (out.L.data() + pos, out.R.data() + pos, (int) (end - pos), nullptr, 0, state, p);
        pos = end;
    }
    return out;
}
static std::vector<Ev> fireFrom (double a, double b) { return { { (long long) (a * SR), true }, { (long long) (b * SR), false } }; }

static double rms (const Buf& x, long long a, long long b)
{ double s = 0; for (long long i = a; i < b; ++i) s += (double) x[(size_t) i] * x[(size_t) i]; return std::sqrt (s / (double) (b - a)); }
static double corr (const Buf& x, long long a, const Buf& y, long long b, long long len)
{
    double sxy = 0, sxx = 0, syy = 0;
    for (long long i = 0; i < len; ++i) { double u = x[(size_t) (a + i)], v = y[(size_t) (b + i)]; sxy += u * v; sxx += u * u; syy += v * v; }
    return sxy / (std::sqrt (sxx * syy) + 1e-30);
}
static double maxDelta (const Buf& x, long long a, long long b)
{ double m = 0; for (long long i = a + 1; i < b; ++i) m = std::max (m, (double) std::fabs (x[(size_t) i] - x[(size_t) i - 1])); return m; }
static double freqOf (const Buf& x, long long a, long long b)   // interpolated rising zero crossings
{
    double first = -1, last = -1; int cnt = 0;
    for (long long i = a + 1; i < b; ++i)
        if (x[(size_t) i - 1] < 0 && x[(size_t) i] >= 0)
        { double t = (double) i - 1 + (0 - x[(size_t) i - 1]) / (double) (x[(size_t) i] - x[(size_t) i - 1]); if (first < 0) first = t; last = t; ++cnt; }
    return cnt > 1 ? (cnt - 1) * SR / (last - first) : 0.0;
}
static double goertzel (const Buf& x, long long a, long long b, double f)
{
    double w = 6.2831853 * f / SR, c = 2 * std::cos (w), s1 = 0, s2 = 0;
    for (long long i = a; i < b; ++i) { double s0 = x[(size_t) i] + c * s1 - s2; s2 = s1; s1 = s0; }
    return std::sqrt (s1 * s1 + s2 * s2 - c * s1 * s2) / (double) (b - a);
}
static Engine* make (uint32_t seed = 7) { auto* e = new Engine(); e->prepare (SR); e->setSeed (seed); return e; }

static bool fileContains (const char* path, const char* word)
{ std::ifstream f (path); std::stringstream ss; ss << f.rdbuf(); return ss.str().find (word) != std::string::npos; }

int main()
{
    const Stereo voc = vocal (8.0);

    std::puts ("TEST 0  No synthesized gun audio can exist");
    {
        for (int fm = 0; fm < 4; ++fm)
        {
            auto e = make(); Params p; p.fireMode = fm; p.saturation = p.autoPan = p.ricochet = p.pitchDrop = true; p.chaos = 1.f;
            Stereo sil { Buf ((size_t) (4 * SR), 0.f), Buf ((size_t) (4 * SR), 0.f) };
            auto o = render (*e, sil, p, fireFrom (0.2, 3.5));
            float mx = 0; for (size_t i = 0; i < o.L.size(); ++i) mx = std::max ({ mx, std::fabs (o.L[i]), std::fabs (o.R[i]) });
            CHECK ("silent input -> silent output (all FX on)", mx == 0.f, "(mode %d, peak %g, hits %d)", fm, mx, e->hitCount.load());
            delete e;
        }
        CHECK ("engine source has no gun/noise generator", !fileContains ("../Source/SprayEngine.h", "thump") && !fileContains ("../Source/SprayEngine.h", "shotPos") && !fileContains ("../Source/SprayEngine.h", "noise"));
        CHECK ("processor source has no gun/noise generator", !fileContains ("../Source/PluginProcessor.cpp", "thump") && !fileContains ("../Source/PluginProcessor.cpp", "shotPos") && !fileContains ("../Source/PluginProcessor.cpp", "noise"));
    }

    std::puts ("TEST 1  Pass-through when idle");
    {
        auto e = make(); Params p; p.saturation = p.autoPan = p.ricochet = p.pitchDrop = true; p.chaos = 0.8f; p.fireMode = 3;
        auto o = render (*e, voc, p, {});
        bool same = o.L == voc.L && o.R == voc.R;
        CHECK ("output is bit-identical to input", same);
        delete e;
    }

    std::puts ("TEST 2  Trigger = chopped vocal (captured from BEFORE the trigger)");
    {
        auto e = make(); Params p; p.chaos = 0.f; p.rate = 2; p.fireMode = 0;   // 1/16 @120 = 5512.5 samples
        std::vector<long long> hits; std::vector<double> lens; e->hitLog = &hits; e->lenLog = &lens;
        auto o = render (*e, voc, p, fireFrom (1.0, 3.0));
        const long long s0 = (long long) SR;
        CHECK ("first retrigger lands exactly on trigger sample", !hits.empty() && hits[0] == s0, "(%lld vs %lld)", hits.empty() ? -1 : hits[0], s0);
        const long long L = 5512;   // slice = last 5513 vocal samples up to & incl. the trigger sample
        double cap = corr (o.L, s0 + 800, voc.L, s0 - L + 800, L - 1600);
        CHECK ("slice 0 equals the vocal heard just before trigger", cap > 0.9999, "(corr %.5f)", cap);
        double c01 = corr (o.L, hits[0] + 800, o.L, hits[1] + 800, L - 1600);
        double c02 = corr (o.L, hits[0] + 800, o.L, hits[2] + 800, L - 1600);
        double c03 = corr (o.L, hits[0] + 800, o.L, hits[3] + 800, L - 1600);
        CHECK ("slices 1-3 repeat slice 0", c01 > 0.9999 && c02 > 0.9999 && c03 > 0.9999, "(%.5f %.5f %.5f)", c01, c02, c03);
        double c04 = corr (o.L, hits[0] + 800, o.L, hits[4] + 800, L - 1600);
        CHECK ("slice 4 is a fresh capture (differs)", c04 < 0.95, "(corr %.3f)", c04);
        double vs = corr (o.L, hits[1] + 200, voc.L, hits[1] + 200, L - 400);
        CHECK ("stutter differs from dry vocal", std::fabs (vs) < 0.9, "(corr with dry %.3f)", vs);
        float pkIn = 0, pkOut = 0; for (size_t i = 0; i < voc.L.size(); ++i) { pkIn = std::max (pkIn, std::fabs (voc.L[i])); pkOut = std::max (pkOut, std::fabs (o.L[i])); }
        CHECK ("output never exceeds input peak (nothing added)", pkOut <= pkIn * 1.001f, "(in %.3f out %.3f)", pkIn, pkOut);
        CHECK ("one hit per step: 16 in 2 s", hits.size() >= 15 && hits.size() <= 17, "(%zu)", hits.size());
        delete e;
    }

    std::puts ("TEST 3  Tempo sync (Automatic)");
    {
        for (double bpm : { 120.0, 140.0 })
            for (int r = 0; r < 5; ++r)
            {
                auto e = make(); Params p; p.chaos = 0.f; p.rate = r; p.bpm = bpm;
                std::vector<long long> hits; e->hitLog = &hits;
                render (*e, voc, p, fireFrom (0.5, 4.5));
                const double den[] = { 4, 8, 16, 32, 64 };
                const double expect = 60.0 / bpm * SR * 4.0 / den[r];
                const double got = (double) (hits.back() - hits.front()) / (double) (hits.size() - 1);
                CHECK ("step length matches host tempo", std::fabs (got - expect) < 1.0, "(bpm %.0f rate idx %d: %.1f vs %.1f)", bpm, r, got, expect);
                delete e;
            }
    }

    std::puts ("TEST 4  Rapid vs Automatic");
    {
        Params p; p.chaos = 0.f; p.rate = 2;
        auto a = make(); auto r = make();
        std::vector<long long> ha, hr; a->hitLog = &ha; r->hitLog = &hr;
        render (*a, voc, p, fireFrom (1.0, 3.0));
        p.fireMode = 1; render (*r, voc, p, fireFrom (1.0, 3.0));
        CHECK ("Rapid retriggers ~2x faster, shorter slices", hr.size() >= ha.size() * 19 / 10, "(auto %zu, rapid %zu hits)", ha.size(), hr.size());
        delete a; delete r;
    }

    std::puts ("TEST 5  Random");
    {
        auto e = make(); Params p; p.chaos = 0.5f; p.rate = 2; p.fireMode = 2;
        std::vector<double> lens; std::vector<char> rev; e->lenLog = &lens; e->revLog = &rev;
        render (*e, voc, p, fireFrom (0.5, 6.5));
        std::vector<int> uniq; for (double l : lens) { int v = (int) std::lround (l); if (std::find (uniq.begin(), uniq.end(), v) == uniq.end()) uniq.push_back (v); }
        const double beat = 0.5 * SR; bool inRange = true; for (double l : lens) if (l < 0.003 * SR || l > 2 * beat + 1) inRange = false;
        int nrev = 0; for (char c : rev) nrev += c;
        CHECK ("slice lengths vary (>=4 distinct)", uniq.size() >= 4, "(%zu distinct over %zu hits)", uniq.size(), lens.size());
        CHECK ("all lengths within musical limits", inRange);
        CHECK ("occasional reversals", nrev > 0 && nrev < (int) rev.size(), "(%d of %zu)", nrev, rev.size());
        delete e;
    }

    std::puts ("TEST 6  Full Spin ramps up");
    {
        double early = 0, late = 0, hEarly = 0, hLate = 0;
        for (uint32_t seed = 1; seed <= 6; ++seed)
        {
            auto e = make (seed * 977); Params p; p.chaos = 0.4f; p.rate = 2; p.fireMode = 3;
            std::vector<long long> hits; std::vector<char> rev; e->hitLog = &hits; e->revLog = &rev;
            render (*e, voc, p, fireFrom (0.5, 7.0));
            const long long t0 = (long long) (0.5 * SR);
            for (size_t i = 0; i < hits.size(); ++i)
            {
                const double t = (double) (hits[i] - t0) / SR;
                if (t < 1.0) { hEarly += 1; early += rev[i]; }
                if (t >= 4.0 && t < 6.0) { hLate += 0.5; late += rev[i]; }
            }
            delete e;
        }
        CHECK ("retrigger rate increases", hLate > hEarly * 1.5, "(hits/s early %.1f, late %.1f)", hEarly / 6, hLate / 6);
        CHECK ("reverse share increases", (late / (2 * hLate)) > (early / hEarly) + 0.1, "(early %.2f, late %.2f)", early / hEarly, late / (2 * hLate));
    }

    std::puts ("TEST 7  Saturation");
    {
        Stereo t = tone (3.0, 200.0, 0.3);
        Params p; p.chaos = 0.5f; p.rate = 1;
        auto a = make(); auto b = make();
        auto clean = render (*a, t, p, fireFrom (0.6, 2.5));
        p.saturation = true; auto dirty = render (*b, t, p, fireFrom (0.6, 2.5));
        const long long A = (long long) (1.2 * SR), B = (long long) (1.7 * SR);
        double h3c = goertzel (clean.L, A, B, 600) / (goertzel (clean.L, A, B, 200) + 1e-9);
        double h3d = goertzel (dirty.L, A, B, 600) / (goertzel (dirty.L, A, B, 200) + 1e-9);
        float pk = 0; for (float v : dirty.L) pk = std::max (pk, std::fabs (v));
        CHECK ("3rd harmonic >= 20 dB higher with Saturation", h3d > h3c * 10.0 && h3d > 0.05, "(clean %.4f, dirty %.4f)", h3c, h3d);
        CHECK ("saturated output stays <= 1.0", pk <= 1.0f, "(peak %.2f)", pk);
        delete a; delete b;
    }

    std::puts ("TEST 8  Auto Pan");
    {
        Stereo t = tone (6.0, 300.0, 0.3);
        Params p; p.chaos = 0.f; p.autoPan = true; p.depth = 1.f; p.panRate = 2; p.rate = 1;   // 1 beat period = 0.5 s
        for (int shape = 0; shape < 2; ++shape)
        {
            auto e = make(); p.panShape = shape;
            auto o = render (*e, t, p, fireFrom (0.5, 5.5));
            double mnR = 1e9, mxR = 0; double prev = 0; std::vector<double> ft;
            for (long long a = (long long) (1.0 * SR); a < (long long) (4.0 * SR); a += 110)
            {
                double ratio = rms (o.L, a, a + 110) / (rms (o.R, a, a + 110) + 1e-9);
                mnR = std::min (mnR, ratio); mxR = std::max (mxR, ratio);
                double lr = std::log (ratio); if (prev != 0 && ((lr > 0) != (prev > 0))) ft.push_back ((double) a / SR); prev = lr;
            }
            double period = ft.size() > 2 ? 2.0 * (ft.back() - ft.front()) / (double) (ft.size() - 1) : 0.0;
            CHECK (shape ? "hard pan swings L<->R" : "smooth pan swings L<->R", mnR < 0.2 && mxR > 5.0, "(L/R ratio %.2f .. %.1f)", mnR, mxR);
            CHECK ("pan period follows tempo (0.5 s)", std::fabs (period - 0.5) < 0.01, "(%.3f s)", period);
            delete e;
        }
        auto e = make(); p.panShape = 0; p.panRate = 0;
        auto o = render (*e, t, p, fireFrom (0.5, 5.5));
        double prev2 = 0; std::vector<double> ft2;
        for (long long a = (long long) (1.0 * SR); a < (long long) (5.0 * SR); a += 110)
        { double lr = std::log (rms (o.L, a, a + 110) / (rms (o.R, a, a + 110) + 1e-9)); if (prev2 != 0 && ((lr > 0) != (prev2 > 0))) ft2.push_back ((double) a / SR); prev2 = lr; }
        double per2 = ft2.size() > 2 ? 2.0 * (ft2.back() - ft2.front()) / (double) (ft2.size() - 1) : 0.0;
        CHECK ("Pan Rate 1/1 -> period 2 s", std::fabs (per2 - 2.0) < 0.05, "(%.3f s)", per2);
        delete e;
        p.panRate = 2; p.depth = 0.3f; auto e2 = make();
        auto o2 = render (*e2, t, p, fireFrom (0.5, 5.5));
        double mn = 1e9, mx = 0; for (long long a = (long long) SR; a < (long long) (4 * SR); a += 441) { double r = rms (o2.L, a, a + 441) / rms (o2.R, a, a + 441); mn = std::min (mn, r); mx = std::max (mx, r); }
        CHECK ("lower Depth = narrower swing", mn > 0.4 && mx < 2.5, "(%.2f .. %.2f)", mn, mx);
        delete e2;
    }

    std::puts ("TEST 9  Ricochet");
    {
        Stereo in { Buf ((size_t) (3 * SR), 0.f), Buf ((size_t) (3 * SR), 0.f) };
        for (int i = 0; i < (int) (0.005 * SR); ++i) { float v = 0.5f * (float) std::sin (6.2831853 * 1000.0 * i / SR); in.L[(size_t) ((0.495 * SR) + i)] = v; in.R[(size_t) ((0.495 * SR) + i)] = v; }
        Params p; p.chaos = 0.f; p.rate = 4; p.ricochet = true; p.ricTime = 2; p.fireMode = 0;   // delay 1/8 = 0.25 s
        auto e = make(); auto o = render (*e, in, p, fireFrom (0.5, 0.56));
        auto win = [&] (const Buf& b, double t0) { return rms (b, (long long) ((t0 - 0.004) * SR), (long long) ((t0 + 0.012) * SR)); };
        const double t1 = 0.526 + 0.25, t2 = t1 + 0.25, t3 = t2 + 0.25;
        double L1 = win (o.L, t1), R1 = win (o.R, t1), L2 = win (o.L, t2), R2 = win (o.R, t2), L3 = win (o.L, t3);
        CHECK ("1st echo on L at +0.25 s", L1 > 0.01 && L1 > R1 * 8, "(L %.4f R %.4f)", L1, R1);
        CHECK ("2nd echo bounces to R at +0.50 s", R2 > 0.004 && R2 > L2 * 8, "(L %.4f R %.4f)", L2, R2);
        CHECK ("3rd echo back on L, echoes decay", L3 > 0.0015 && L1 > R2 && R2 > L3, "(%.4f > %.4f > %.4f)", L1, R2, L3);
        Params q = p; q.ricTime = 3; auto e2 = make(); auto o2 = render (*e2, in, q, fireFrom (0.5, 0.56));
        double L1b = win (o2.L, 0.526 + 0.5);
        CHECK ("Ricochet Time 1/4 moves the echo to +0.50 s", L1b > 0.01 && win (o2.L, 0.526 + 0.25) < L1b * 0.1, "(%.4f)", L1b);
        q = p; q.ricochet = false; auto e3 = make(); auto o3 = render (*e3, in, q, fireFrom (0.5, 0.56));
        CHECK ("echoes absent with Ricochet off", win (o3.L, t1) < 1e-6 && win (o3.R, t1) < 1e-6);
        delete e; delete e2; delete e3;
    }

    std::puts ("TEST 10 Pitch Drop");
    {
        Stereo t = tone (5.0, 200.0, 0.3);
        Params p; p.chaos = 0.f; p.rate = 1; p.pitchDrop = true;    // 1/8 = 0.25 s steps, -1.2 semitone per step
        auto e = make(); std::vector<long long> hits; e->hitLog = &hits;
        auto o = render (*e, t, p, fireFrom (0.6, 3.0));
        double prev = 1e9; bool mono = true, close = true;
        for (int k = 0; k < 8; ++k)
        {
            const double f = freqOf (o.L, hits[(size_t) k] + 300, hits[(size_t) k + 1] - 300);
            const double expect = 200.0 * std::pow (2.0, -1.2 * k / 12.0);
            if (f >= prev) mono = false;
            if (std::fabs (f / expect - 1.0) > 0.02) close = false;
            std::printf ("      step %d: %.1f Hz (expected %.1f)\n", k, f, expect); prev = f;
        }
        CHECK ("each repeated slice is lower than the last", mono);
        CHECK ("descent matches ~1.2 semitones per step", close);
        Params q = p; q.pitchDrop = false; auto e2 = make(); std::vector<long long> h2; e2->hitLog = &h2;
        auto o2 = render (*e2, t, q, fireFrom (0.6, 3.0));
        double f0 = freqOf (o2.L, h2[5] + 300, h2[6] - 300);
        CHECK ("pitch unchanged with Pitch Drop off", std::fabs (f0 - 200.0) < 1.0, "(%.1f Hz)", f0);
        delete e; delete e2;
    }

    std::puts ("TEST 11 Chaos");
    {
        auto a = make(); auto b = make(); Params p; p.rate = 2; p.chaos = 0.f;
        auto o0 = render (*a, voc, p, fireFrom (1.0, 7.0));
        p.chaos = 1.f; auto o1 = render (*b, voc, p, fireFrom (1.0, 7.0));
        double d = 0, r0 = rms (o0.L, 44100, 300000); for (size_t i = 44100; i < 300000; ++i) d += std::pow (o0.L[i] - o1.L[i], 2); d = std::sqrt (d / 255900.0);
        CHECK ("chaos 0 never reverses, chaos 1 does", a->statReverse == 0 && b->statReverse > 3, "(rev %d vs %d)", a->statReverse, b->statReverse);
        CHECK ("chaos 1 recaptures more often", b->statRecapture > a->statRecapture, "(%d vs %d)", a->statRecapture, b->statRecapture);
        CHECK ("audible difference between chaos 0 and 1", d > 0.2 * r0, "(diff rms %.3f vs signal %.3f)", d, r0);
        delete a; delete b;
    }

    std::puts ("TEST 12 Mix");
    {
        Params p; p.chaos = 0.3f; p.rate = 2;
        Buf res[3]; const float mixes[3] = { 0.f, 0.5f, 1.f }; Stereo outs[3];
        for (int i = 0; i < 3; ++i) { auto e = make(); p.mix = mixes[i]; outs[i] = render (*e, voc, p, fireFrom (1.0, 3.0)); delete e; }
        CHECK ("0% = original vocal exactly", outs[0].L == voc.L && outs[0].R == voc.R);
        double err = 0, ref = 0;
        for (long long i = (long long) (1.2 * SR); i < (long long) (2.8 * SR); ++i)
        { double mid = 0.5 * (outs[0].L[(size_t) i] + outs[2].L[(size_t) i]); err += std::pow (outs[1].L[(size_t) i] - mid, 2); ref += mid * mid; }
        CHECK ("50% is the true halfway blend", std::sqrt (err / ref) < 0.01, "(rel err %.4f)", std::sqrt (err / ref));
        CHECK ("100% is fully processed", corr (outs[2].L, 100000, voc.L, 100000, 20000) < 0.9);
    }

    std::puts ("TEST 13/14 MIDI + trigger parameter / automation (sample-accurate)");
    {
        auto e = make(); Params p; p.chaos = 0.f; p.rate = 2;
        std::vector<long long> hits; e->hitLog = &hits;
        Stereo o = voc; const int N = 512;
        long long off = 0; int blk = 0; bool trig = false;
        for (; off + N <= (long long) o.L.size() && off < (long long) (4 * SR); off += N, ++blk)
        {
            std::vector<NoteEvent> ev;
            if (off <= 20000 && 20000 < off + N)  ev.push_back ({ (int) (20000 - off), 1 });
            if (off <= 60000 && 60000 < off + N)  ev.push_back ({ (int) (60000 - off), -1 });
            if (off >= 100000 && off < 100000 + N) trig = true;       // automation lane switches the Trigger param on
            if (off >= 140000) trig = false;                          // ...and off
            e->processBlock (o.L.data() + off, o.R.data() + off, N, ev.data(), (int) ev.size(), trig, p);
        }
        bool noteOnExact = false, autoStarts = false; int hitsInNote = 0, hitsGap = 0;
        for (long long h : hits)
        {
            if (h == 20000) noteOnExact = true;
            if (h >= 20000 && h < 60000) ++hitsInNote;
            if (h >= 60000 && h < 100000) ++hitsGap;
            if (h >= 100000 && h < 100000 + N) autoStarts = true;
        }
        CHECK ("MIDI note-on retriggers on the exact sample", noteOnExact);
        CHECK ("hits repeat while the note is held", hitsInNote >= 6, "(%d)", hitsInNote);
        CHECK ("note-off stops chopping", hitsGap == 0, "(%d hits after release)", hitsGap);
        CHECK ("Trigger parameter (automation) starts chopping", autoStarts);
        delete e;
    }

    std::puts ("TEST 15 Release");
    {
        for (int mode = 0; mode < 4; ++mode)
        {
            auto e = make (3 + mode); Params p; p.fireMode = mode; p.saturation = true; p.chaos = 0.6f; p.rate = 2;
            const double rel = 3.0;
            auto o = render (*e, voc, p, fireFrom (1.0, rel));
            const long long r0 = (long long) (rel * SR);
            double mdIn = maxDelta (voc.L, 0, (long long) voc.L.size());
            double mdRel = maxDelta (o.L, r0 - 300, r0 + 1500);
            double back = 0; for (long long i = r0 + (long long) (0.1 * SR); i < (long long) (8 * SR); ++i) back = std::max (back, (double) std::fabs (o.L[(size_t) i] - voc.L[(size_t) i]));
            CHECK ("no click at release", mdRel < 2.0 * mdIn + 0.02, "(mode %d: max step %.3f vs vocal's own %.3f)", mode, mdRel, mdIn);
            CHECK ("exact original vocal after release", back == 0.0, "(max diff %g)", back);
            delete e;
        }
        auto e = make(); Params p; p.rate = 2; p.chaos = 0.5f;
        auto o = render (*e, voc, p, fireFrom (1.0, 3.0));
        double mdOn = maxDelta (o.L, (long long) (1.0 * SR) - 300, (long long) (1.0 * SR) + 1500), mdIn = maxDelta (voc.L, 0, (long long) voc.L.size());
        CHECK ("no click at trigger press", mdOn < 2.0 * mdIn + 0.02, "(%.3f vs %.3f)", mdOn, mdIn);
        double worst = 0; for (size_t i = 1; i < o.L.size(); ++i) worst = std::max (worst, (double) std::fabs (o.L[i] - o.L[i - 1]));
        CHECK ("no clicks anywhere (slice joins crossfaded)", worst < 2.0 * mdIn + 0.05, "(worst step %.3f vs vocal %.3f)", worst, mdIn);
        delete e;
    }

    std::puts ("TEST 16 Mode switching never drops audio / CPU");
    {
        auto e = make(); Params p; p.chaos = 0.5f; p.saturation = p.autoPan = p.ricochet = p.pitchDrop = true;
        Stereo o = voc; bool finite = true; float pk = 0;
        for (long long off = 0; off + 256 <= (long long) o.L.size(); off += 256)
        {
            p.fireMode = (int) ((off / 20000) % 4); p.rate = (int) ((off / 15000) % 5); p.panRate = (int) ((off / 9000) % 5); p.ricTime = (int) ((off / 11000) % 4);
            p.bpm = 90 + (double) ((off / 7000) % 80);
            e->processBlock (o.L.data() + off, o.R.data() + off, 256, nullptr, 0, true, p);
        }
        for (size_t i = 0; i < o.L.size(); ++i) { if (!std::isfinite (o.L[i]) || !std::isfinite (o.R[i])) finite = false; pk = std::max ({ pk, std::fabs (o.L[i]), std::fabs (o.R[i]) }); }
        CHECK ("no NaN/inf while changing every control mid-stream", finite, "(peak %.2f)", pk);
        Stereo big = vocal (10.0); Params q; q.saturation = q.autoPan = q.ricochet = q.pitchDrop = true; q.fireMode = 3; q.rate = 4;
        auto e2 = make(); auto t0 = std::chrono::steady_clock::now();
        for (long long off = 0; off + 256 <= (long long) big.L.size(); off += 256) e2->processBlock (big.L.data() + off, big.R.data() + off, 256, nullptr, 0, true, q);
        double sec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        CHECK ("CPU: 10 s of worst-case audio in well under real time", sec < 1.0, "(%.3f s -> %.1f%% of one core)", sec, sec * 10.0);
        delete e; delete e2;
    }

    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
