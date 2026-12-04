#pragma once
// SPRAY vocal-stutter engine. Pure C++ (no JUCE) so it can be unit-tested offline.
// The ONLY audio this engine ever outputs is derived from the incoming vocal.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace spray
{
struct Params
{
    float chaos = 0.5f, mix = 1.0f, depth = 0.7f;
    bool  saturation = false, autoPan = false, ricochet = false, pitchDrop = false;
    int   rate = 3;       // 0..4  = 1/4 1/8 1/16 1/32 1/64
    int   panRate = 2;    // 0..4  = 1/1 1/2 1/4 1/8 1/16
    int   panShape = 0;   // 0 smooth, 1 hard
    int   ricTime = 2;    // 0..3  = 1/32 1/16 1/8 1/4
    int   fireMode = 0;   // 0 automatic, 1 rapid, 2 random, 3 full spin
    double bpm = 120.0;
};

struct NoteEvent { int pos; int type; };   // type: +1 note on, -1 note off, 0 all notes off

class Engine
{
public:
    // ---- read by the GUI (visual feedback only) ----
    std::atomic<int>   hitCount  { 0 };    // +1 for every vocal retrigger
    std::atomic<float> intensity { 0.f };  // full-spin ramp 0..1
    std::atomic<bool>  firing    { false };

    // ---- test hooks (null in the plugin) ----
    std::vector<long long>* hitLog = nullptr;   // sample index of each retrigger
    std::vector<double>*    lenLog = nullptr;   // step length of each retrigger
    std::vector<char>*      revLog = nullptr;   // 1 if that slice plays reversed
    long long sampleCounter = 0;
    void setSeed (uint32_t s) { rngState = s ? s : 1u; }

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        ringSize = (int) (sr * 4.0);
        dlySize  = (int) (sr * 3.0) + 8;
        ringL.assign ((size_t) ringSize, 0.f); ringR.assign ((size_t) ringSize, 0.f);
        for (auto& v : voice) { v.L.assign ((size_t) ringSize, 0.f); v.R.assign ((size_t) ringSize, 0.f); }
        dlyL.assign ((size_t) dlySize, 0.f); dlyR.assign ((size_t) dlySize, 0.f);
        gateCoef = 1.0f - std::exp (-1.0f / (0.003f * (float) sr));
        mixCoef  = 1.0f - std::exp (-1.0f / (0.005f * (float) sr));
        xf = 32;
        events.reserve (512);
        reset();
    }

    void reset()
    {
        std::fill (ringL.begin(), ringL.end(), 0.f); std::fill (ringR.begin(), ringR.end(), 0.f);
        std::fill (dlyL.begin(), dlyL.end(), 0.f);   std::fill (dlyR.begin(), dlyR.end(), 0.f);
        for (auto& v : voice) { v.active = false; v.len = 0; }
        ringPos = 0; dlyPos = 0; cur = 0;
        stepPhase = 0.0; stepLenD = 1.0; stepIndex = 0; firingTime = 0.0;
        firingGain = 0.f; wasFiring = false; midiHeld = 0; panPhase = 0.0;
        mixInit = dInit = false; sampleCounter = 0;
        firing.store (false); intensity.store (0.f);
    }

    // Full block entry point: handles MIDI note events sample-accurately.
    void processBlock (float* l, float* r, int n, const NoteEvent* ev, int numEv, bool triggerParam, const Params& p)
    {
        int pos = 0;
        for (int e = 0; e < numEv; ++e)
        {
            const int at = std::min (std::max (ev[e].pos, pos), n);
            if (at > pos) { process (l + pos, r + pos, at - pos, triggerParam || midiHeld > 0, p); pos = at; }
            if (ev[e].type > 0)      ++midiHeld;
            else if (ev[e].type < 0) midiHeld = std::max (0, midiHeld - 1);
            else                     midiHeld = 0;
        }
        if (n > pos) process (l + pos, r + pos, n - pos, triggerParam || midiHeld > 0, p);
        firing.store (triggerParam || midiHeld > 0);
    }

    // Process a run of samples with a constant firing state.
    void process (float* l, float* r, int n, bool fire, const Params& p)
    {
        if (ringSize == 0) return;

        static const double panDen[] = { 1, 2, 4, 8, 16 };
        static const double ricDen[] = { 32, 16, 8, 4 };
        const double bpm   = std::min (400.0, std::max (20.0, p.bpm));
        const double beatS = 60.0 / bpm * sr;
        const double panFreq = (bpm / 60.0) / (4.0 / panDen[clampi (p.panRate, 0, 4)]);
        const double dTarget = std::min ((double) (dlySize - 3), std::max (1.0, beatS * 4.0 / ricDen[clampi (p.ricTime, 0, 3)]));
        const float  fb    = std::min (0.72f, 0.35f + 0.3f * p.chaos);
        const float  drive = 3.0f + 8.0f * p.chaos;
        const bool   hard  = p.panShape == 1;
        if (! mixInit) { mixCur = p.mix; mixInit = true; }
        if (! dInit)   { dCur = dTarget; dInit = true; }

        for (int i = 0; i < n; ++i)
        {
            const float inL = l[i], inR = r[i];

            ringL[(size_t) ringPos] = inL;
            ringR[(size_t) ringPos] = inR;
            ringPos = (ringPos + 1) % ringSize;

            firingGain += ((fire ? 1.0f : 0.0f) - firingGain) * gateCoef;
            if (! fire && firingGain < 1.0e-4f) firingGain = 0.f;   // exact dry when idle

            if (fire)
            {
                if (! wasFiring)
                {
                    stepPhase = 0.0; stepIndex = 0; firingTime = 0.0;
                    beginStep (p, beatS);
                }
                else if (stepPhase >= stepLenD)
                {
                    stepPhase -= stepLenD; ++stepIndex;
                    beginStep (p, beatS);
                }
                stepPhase += 1.0;
                firingTime += 1.0 / sr;
            }
            else if (wasFiring)
                intensity.store (0.f);
            wasFiring = fire;

            // ---- stutter voices (slices of the incoming vocal) ----
            float wetL = 0.f, wetR = 0.f;
            if (firingGain > 0.f)
                for (auto& v : voice)
                    if (v.active) { float a, b; v.read (a, b, xf); wetL += a; wetR += b; }

            // ---- SATURATION (on the vocal) ----
            if (p.saturation)
            {
                wetL = std::tanh (wetL * drive) * 0.8f;
                wetR = std::tanh (wetR * drive) * 0.8f;
            }

            // ---- RICOCHET: ping-pong echoes of the chopped vocal ----
            float echoL = 0.f, echoR = 0.f;
            if (p.ricochet)
            {
                dCur += (dTarget - dCur) * 0.0008;
                double rp = (double) dlyPos - dCur;
                while (rp < 0.0) rp += (double) dlySize;
                const int i0 = (int) rp, i1 = (i0 + 1) % dlySize;
                const float fr = (float) (rp - (double) i0);
                echoL = dlyL[(size_t) i0] + (dlyL[(size_t) i1] - dlyL[(size_t) i0]) * fr;
                echoR = dlyR[(size_t) i0] + (dlyR[(size_t) i1] - dlyR[(size_t) i0]) * fr;
                dlyL[(size_t) dlyPos] = (wetL + wetR) * 0.5f * firingGain + echoR * fb;
                dlyR[(size_t) dlyPos] = echoL * fb;
            }
            else
            {
                dlyL[(size_t) dlyPos] = 0.f;
                dlyR[(size_t) dlyPos] = 0.f;
            }
            dlyPos = (dlyPos + 1) % dlySize;

            // ---- AUTO PAN (tempo-synced) ----
            if (p.autoPan)
            {
                panPhase += panFreq / sr;
                if (panPhase >= 1.0) panPhase -= 1.0;
                float lfo = (float) std::sin (6.283185307179586 * panPhase);
                if (hard) lfo = std::tanh (lfo * 6.f);
                const float ang = (lfo * p.depth + 1.f) * 0.7853981634f;
                wetL *= std::cos (ang) * 1.41421356f;
                wetR *= std::sin (ang) * 1.41421356f;
            }

            // ---- MIX ----
            mixCur += (p.mix - mixCur) * mixCoef;
            const float m  = mixCur;
            const float wm = m * firingGain;
            l[i] = inL * (1.f - wm) + wetL * wm + echoL * 0.7f * m;
            r[i] = inR * (1.f - wm) + wetR * wm + echoR * 0.7f * m;
            ++sampleCounter;
        }
    }

    int statReverse = 0, statRecapture = 0;

private:
    struct Voice
    {
        std::vector<float> L, R;
        int len = 0, age = 0, fadeOut = -1;
        double pos = 0.0, inc = 1.0;
        bool rev = false, active = false;

        void read (float& oL, float& oR, int xf)
        {
            if (pos < 0.0 || pos >= (double) (len - 1)) { active = false; oL = oR = 0.f; return; }
            const int i0 = (int) pos;
            const float fr = (float) (pos - (double) i0);
            const float a = L[(size_t) i0] + (L[(size_t) i0 + 1] - L[(size_t) i0]) * fr;
            const float b = R[(size_t) i0] + (R[(size_t) i0 + 1] - R[(size_t) i0]) * fr;
            const float fx = (float) xf;
            float g = std::min (1.f, (float) age / fx);
            if (fadeOut >= 0) g *= (float) fadeOut / fx;
            const double toEnd = rev ? pos : (double) (len - 1) - pos;
            g *= std::min (1.f, (float) toEnd / fx);
            oL = a * g; oR = b * g;
            pos += rev ? -inc : inc;
            ++age;
            if (fadeOut >= 0 && --fadeOut < 0) active = false;
        }
    };

    static int clampi (int v, int lo, int hi) { return std::min (hi, std::max (lo, v)); }

    float rnd()
    {
        rngState ^= rngState << 13; rngState ^= rngState >> 17; rngState ^= rngState << 5;
        return (float) (rngState & 0xFFFFFF) / 16777216.0f;
    }

    // Starts a new vocal chop. Called once per retrigger, at the exact sample.
    void beginStep (const Params& p, double beatS)
    {
        static const double rateDen[] = { 4, 8, 16, 32, 64 };
        const double base    = beatS * 4.0 / rateDen[clampi (p.rate, 0, 4)];
        const double minStep = std::max (128.0, 0.003 * sr);
        const double maxStep = std::min (2.0 * beatS, (double) (ringSize - 2));
        const float  chaos   = p.chaos;
        const float  inten   = p.fireMode == 3 ? (float) std::min (1.0, firingTime / 2.5) : 0.f;

        double len = base; int recapEvery = 4; float extraRecap = chaos * 0.3f, revProb = chaos * 0.25f, randSemis = 0.f;
        switch (clampi (p.fireMode, 0, 3))
        {
            case 0: // AUTOMATIC: steady, tempo-locked
                break;
            case 1: // RAPID: half-length slices, tight
                len = base * 0.5; recapEvery = 2; revProb = chaos * 0.2f;
                len *= 1.0 + (double) ((rnd() * 2.f - 1.f) * chaos * 0.1f);
                break;
            case 2: // RANDOM: musical subdivisions picked at random
            {
                static const double mult[] = { 0.5, 2.0 / 3.0, 1.0, 1.0, 4.0 / 3.0, 2.0 };
                len = base * mult[(int) (rnd() * 6.f) % 6];
                recapEvery = 2; extraRecap = 0.25f + chaos * 0.3f; revProb = 0.2f + chaos * 0.4f;
                break;
            }
            case 3: // FULL SPIN: gets shorter, more reversed and more pitch-varied the longer it fires
                len = base * (1.0 - 0.75 * (double) inten);
                len *= 1.0 + (double) ((rnd() * 2.f - 1.f) * chaos * 0.1f);
                recapEvery = 2; revProb = 0.1f + 0.5f * inten + 0.2f * chaos;
                randSemis = (rnd() * 2.f - 1.f) * inten * 7.f;
                break;
        }
        stepLenD = std::min (maxStep, std::max (minStep, len));
        intensity.store (inten);

        Voice& old = voice[cur];
        const int nIdx = cur ^ 1;
        Voice& nv = voice[nIdx];
        if (old.active && old.fadeOut < 0) old.fadeOut = xf;

        const bool recapture = old.len == 0 || (stepIndex % recapEvery == 0) || rnd() < extraRecap;
        if (recapture)
        {
            ++statRecapture;
            const int sl = clampi ((int) std::lround (stepLenD), 16, ringSize - 2);
            const int back = std::min (ringSize - 1, sl + (int) (rnd() * chaos * (float) sl * 2.f));
            int start = ringPos - back; if (start < 0) start += ringSize;
            for (int i = 0; i < sl; ++i)
            {
                const int idx = (start + i) % ringSize;
                nv.L[(size_t) i] = ringL[(size_t) idx];
                nv.R[(size_t) i] = ringR[(size_t) idx];
            }
            nv.len = sl;
        }
        else
        {
            std::copy (old.L.begin(), old.L.begin() + old.len, nv.L.begin());
            std::copy (old.R.begin(), old.R.begin() + old.len, nv.R.begin());
            nv.len = old.len;
        }

        nv.rev = rnd() < revProb;
        if (nv.rev) ++statReverse;

        float semis = randSemis;
        if (p.pitchDrop) semis += std::min (24.f, (float) stepIndex * (1.2f + 1.3f * chaos));
        nv.inc = std::min (2.5, std::max (0.25, std::pow (2.0, -(double) semis / 12.0)));
        nv.pos = nv.rev ? (double) (nv.len - 1) : 0.0;
        nv.age = 0; nv.fadeOut = -1; nv.active = true;
        cur = nIdx;

        hitCount.fetch_add (1);
        if (hitLog) hitLog->push_back (sampleCounter);
        if (lenLog) lenLog->push_back (stepLenD);
        if (revLog) revLog->push_back (nv.rev ? 1 : 0);
    }

    double sr = 44100.0;
    std::vector<float> ringL, ringR, dlyL, dlyR;
    int ringSize = 0, ringPos = 0, dlySize = 0, dlyPos = 0, xf = 32;
    Voice voice[2];
    int cur = 0, stepIndex = 0, midiHeld = 0;
    double stepPhase = 0.0, stepLenD = 1.0, firingTime = 0.0, panPhase = 0.0, dCur = 1.0;
    float firingGain = 0.f, gateCoef = 0.01f, mixCoef = 0.01f, mixCur = 1.f;
    bool wasFiring = false, mixInit = false, dInit = false;
    uint32_t rngState = 0x1234567u;
    std::vector<NoteEvent> events;
};
} // namespace spray
