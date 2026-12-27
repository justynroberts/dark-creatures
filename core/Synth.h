// Dark Creatures core: the tangent voice and the polyphonic synth around it.
//
// Signal path per voice:  2-op or 4-op FM (with feedback)  +  saw  ->  resonant low-pass
// The whole path is computed in Dual arithmetic, so next to the normal output ("body")
// we get four extra audio streams: the derivative of the output with respect to
// FM index, FM feedback, filter cutoff and filter resonance. Those are the tangents.
#pragma once
#include "Dual.h"
#include "Params.h"
#include <algorithm>
#include <cmath>
#include <atomic>
#include <cstdint>

namespace darkcreatures {

constexpr float kTwoPi = 6.283185307179586f;
constexpr int kMaxVoices = 8;
constexpr int kChunk = 16; // control-rate step in samples

// Per-tangent gain so that a knob setting of 1.0 lands near the body level at typical settings.
// Measured by tools/measure in the test suite.
inline constexpr float kTangentScale[NT] = {0.6f, 0.6f, 2.0f, 4.0f, 0.28f};

inline float softClip(float x) {
    x = std::max(-3.0f, std::min(3.0f, x));
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

struct Rng {
    uint32_t s = 0x1234abcdu;
    float next() { // uniform in [-1, 1)
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return (float)(int32_t)s * (1.0f / 2147483648.0f);
    }
};

class Adsr {
public:
    void set(float a, float d, float s, float r, float sr) {
        aInc = 1.0f / std::max(1.0f, a * sr);
        dCoef = 1.0f - std::exp(-1.0f / std::max(1.0f, 0.25f * d * sr));
        rCoef = 1.0f - std::exp(-1.0f / std::max(1.0f, 0.25f * r * sr));
        sus = s;
    }
    void gate(bool on) { stage = on ? 1 : (stage == 0 ? 0 : 3); }
    void kill() { stage = 0; level = 0.0f; }
    bool active() const { return stage != 0; }
    bool releasing() const { return stage == 3; }
    float tick() {
        switch (stage) {
            case 1: level += aInc; if (level >= 1.0f) { level = 1.0f; stage = 2; } break;
            case 2: level += (sus - level) * dCoef; break;
            case 3: level -= level * rCoef; if (level < 1.0e-4f) { level = 0.0f; stage = 0; } break;
            default: break;
        }
        return level;
    }
    float level = 0.0f;
private:
    int stage = 0; // 0 idle, 1 attack, 2 decay/sustain, 3 release
    float aInc = 0.01f, dCoef = 0.001f, rCoef = 0.001f, sus = 0.5f;
};

// Values shared by all voices for one control chunk.
struct VoiceCtl {
    float mix, ratio, index, feedback, drift;
    float cutoff, k, keyTrack, envCutoff, envIndex;
    float body, tl[NT];
    float wl[NT], wr[NT]; // per-tangent stereo weights (both 1 when roam is off)
    float lfo, lfoCutoff;
    float bend;
    bool ops;       // operators 3 and 4 in play
    int route;
    float r3, r4;   // ratios, detune included
    float l3, l4;   // levels
};

constexpr float kOpIndex = 8.0f; // modulation index of operator 3 or 4 at full level, the same reach as INDEX

class Voice {
public:
    int note = -1;
    float period = 100.0f;  // carrier period in samples, for the display
    bool held = false;      // key is physically down
    bool sustained = false; // kept alive by the pedal
    uint32_t age = 0;

    void prepare(float sampleRate, uint32_t seed) { sr = sampleRate; rng.s = seed | 1u; reset(); }

    void reset() {
        amp.kill(); mod.kill(); env3.kill(); env4.kill();
        m1 = Dual(); m2 = Dual(); ic1 = Dual(); ic2 = Dual();
        note = -1; held = sustained = false; g = 0.0f; idx = 0.0f; first = true;
    }

    void start(int n, float velocity, uint32_t now) {
        const bool wasIdle = !amp.active();
        note = n; vel = velocity; held = true; sustained = false; age = now;
        if (wasIdle) { pc = pm = ps = p3 = p4 = 0.0f; a3 = a4 = 0.0f; env3.kill(); env4.kill(); m1 = Dual(); m2 = Dual(); ic1 = Dual(); ic2 = Dual(); first = true; }
        pan = 0.5f + 0.18f * rng.next();
        amp.gate(true); mod.gate(true); env3.gate(true); env4.gate(true); // 3 and 4 hold through the release, as the amp fades them
    }
    void release() { held = false; sustained = false; amp.gate(false); mod.gate(false); }
    bool active() const { return amp.active(); }
    bool releasing() const { return amp.releasing(); }
    void setEnvs(const float* p) {
        amp.set(p[pAmpA], p[pAmpD], p[pAmpS], p[pAmpR], sr);
        mod.set(p[pModA], p[pModD], p[pModS], p[pModR], sr);
        env3.set(0.001f, p[pOp3Decay], p[pOp3Sustain], 1.0f, sr);
        env4.set(0.001f, p[pOp4Decay], p[pOp4Sustain], 1.0f, sr);
    }

    // Renders n (<= kChunk) samples, adding into L and R.
    // scopeBody / scopeTan receive this voice's body and tangent signals for the display.
    // wrapAt (optional) is set to the sample index where the carrier started a new cycle.
    void render(const VoiceCtl& c, float* L, float* R, int n, float* scopeBody, float* scopeTan, int* wrapAt) {
        // slow random pitch drift, a few cents
        driftTarget += 0.02f * (rng.next() - driftTarget);
        driftVal += 0.05f * (driftTarget - driftVal);
        const float cents = c.drift * 35.0f * driftVal;

        float e = 0.0f;
        for (int i = 0; i < n; ++i) e = mod.tick();

        const float semis = (float)(note - 69) + c.bend + cents * 0.01f;
        const float freq = 440.0f * std::pow(2.0f, semis / 12.0f);
        const float inc = std::min(0.45f, freq / sr);
        period = 1.0f / inc;
        const float incM = std::min(0.45f, inc * c.ratio);

        const float oct = c.keyTrack * (float)(note - 60) / 12.0f + c.envCutoff * 5.0f * e + c.lfoCutoff * 2.0f * c.lfo;
        const float fc = std::max(30.0f, std::min(0.45f * sr, c.cutoff * std::pow(2.0f, oct)));
        const float wT = 3.14159265f * fc / sr;
        const float gT = std::tan(wT);
        const float gsT = wT * (1.0f + gT * gT); // d(g)/d(log cutoff)
        const float idxT = c.index + c.envIndex * e * (0.4f + 0.6f * vel);
        if (first) { g = gT; gs = gsT; idx = idxT; first = false; }
        const float gInc = (gT - g) / (float)n, gsInc = (gsT - gs) / (float)n, idxInc = (idxT - idx) / (float)n;

        // Operators 3 and 4. Neither depends on a tangent knob, so they run as plain floats, but what they
        // feed is still computed in Dual: the tangents follow them through every route.
        const float touch = 0.4f + 0.6f * vel;
        float inc3 = 0, inc4 = 0, a3Inc = 0, a4Inc = 0;
        if (c.ops) {
            float e3 = 0, e4 = 0;
            for (int i = 0; i < n; ++i) { e3 = env3.tick(); e4 = env4.tick(); }
            inc3 = std::min(0.45f, inc * c.r3); inc4 = std::min(0.45f, inc * c.r4);
            const float t3 = c.route == rPairs ? c.l3 * e3 : kOpIndex * c.l3 * e3 * touch; // heard, or a modulator
            a3Inc = (t3 - a3) / (float)n; a4Inc = (kOpIndex * c.l4 * e4 * touch - a4) / (float)n;
        }

        const float gainL = std::sqrt(1.0f - pan) * (0.35f + 0.65f * vel);
        const float gainR = std::sqrt(pan) * (0.35f + 0.65f * vel);

        for (int i = 0; i < n; ++i) {
            g += gInc; gs += gsInc; idx += idxInc;
            const Dual I = Dual::knob(idx, 0);
            const Dual B = Dual::knob(c.feedback, 1);
            const Dual G = Dual::knob(g, 2, gs);      // derivative per unit of log-cutoff
            const Dual K = Dual::knob(c.k, 3, -c.k);  // seed -k: derivative towards more resonance
            const Dual M = Dual::knob(c.mix, 4);      // osc blend: 0 = FM, 1 = saw

            pm += incM; if (pm >= 1.0f) pm -= 1.0f;
            pc += inc;  if (pc >= 1.0f) { pc -= 1.0f; if (wrapAt) *wrapAt = i; }
            ps += inc;  if (ps >= 1.0f) ps -= 1.0f;

            float o3 = 0.0f, o4 = 0.0f;
            if (c.ops) {
                p3 += inc3; if (p3 >= 1.0f) p3 -= 1.0f;
                p4 += inc4; if (p4 >= 1.0f) p4 -= 1.0f;
                a3 += a3Inc; a4 += a4Inc;
                o4 = a4 * std::sin(kTwoPi * p4);
                o3 = a3 * std::sin(kTwoPi * p3 + (c.route == rFan ? 0.0f : o4));
            }
            const bool stack = c.ops && c.route == rStack;
            Dual m = sin(B * ((m1 + m2) * 0.5f) + (stack ? kTwoPi * pm + o3 : kTwoPi * pm));
            for (int j = 0; j < NT; ++j) m.d[j] = std::max(-40.0f, std::min(40.0f, m.d[j]));
            m2 = m1; m1 = m;
            Dual car = sin(I * m + (c.ops && c.route >= rBranch ? kTwoPi * pc + o3 + (c.route == rFan ? o4 : 0.0f) : kTwoPi * pc));
            if (c.ops && c.route == rPairs) car = (car + o3) * (1.0f / std::sqrt(1.0f + a3 * a3)); // two carriers, about as loud as one

            const Dual x = car * (1.0f - M) + M * (0.8f * saw(ps, inc));

            // zero-delay-feedback state variable low-pass
            const Dual den = G * (G + K) + 1.0f;
            const Dual v1 = (ic1 + G * (x - ic2)) / den;
            const Dual v2 = ic2 + G * v1;
            ic1 = v1 * 2.0f - ic1;
            ic2 = v2 * 2.0f - ic2;

            const float body = c.body * v2.v;
            float tanL = 0.0f, tanR = 0.0f;
            for (int j = 0; j < NT; ++j) {
                const float t = c.tl[j] * kTangentScale[j] * v2.d[j];
                tanL += t * c.wl[j];
                tanR += t * c.wr[j];
            }
            const float a = amp.tick();
            L[i] += softClip(body + tanL) * a * gainL;
            R[i] += softClip(body + tanR) * a * gainR;
            scopeBody[i] += body * a;
            scopeTan[i] += 0.5f * (tanL + tanR) * a;
        }
        // keep the recursive states out of denormal territory
        ic1.v += 1.0e-20f; ic2.v += 1.0e-20f;
        if (!amp.active()) { note = -1; held = sustained = false; }
    }

private:
    static float saw(float ph, float dt) { // band-limited (polyBLEP) sawtooth
        float v = 2.0f * ph - 1.0f;
        if (ph < dt) { const float t = ph / dt; v -= t + t - t * t - 1.0f; }
        else if (ph > 1.0f - dt) { const float t = (ph - 1.0f) / dt; v -= t * t + t + t + 1.0f; }
        return v;
    }

    float sr = 44100.0f, vel = 1.0f, pan = 0.5f;
    float p3 = 0, p4 = 0, a3 = 0, a4 = 0; // operators 3 and 4: phase, and level or index
    float pc = 0, pm = 0, ps = 0, g = 0, gs = 0, idx = 0;
    float driftTarget = 0, driftVal = 0;
    bool first = true;
    Dual m1, m2, ic1, ic2;
    Adsr amp, mod, env3, env4;
    Rng rng;
};

class Synth {
public:
    void prepare(double sampleRate) {
        sr = (float)sampleRate;
        for (int i = 0; i < kMaxVoices; ++i) voices[i].prepare(sr, 0x9e3779b9u * (uint32_t)(i + 1));
        smoothCoef = 1.0f - std::exp(-(float)kChunk / (0.012f * sr));
        primed = false; lfoPhase = 0.0f; bend = 0.0f; pedal = false;
        for (int i = 0; i < kScopeSize; ++i) { scopeBody[i].store(0.0f); scopeTan[i].store(0.0f); }
        scopeWrite.store(0); scopeTrig.store(0); scopePeriod.store(0.0f);
    }

    void setParams(const float* params) { for (int i = 0; i < P_COUNT; ++i) p[i] = params[i]; }

    void noteOn(int note, float velocity) {
        Voice* v = nullptr;
        for (auto& x : voices) if (x.note == note && x.active()) { v = &x; break; }
        if (!v) for (auto& x : voices) if (!x.active()) { v = &x; break; }
        if (!v) { // steal: prefer the oldest releasing voice, else the oldest
            for (auto& x : voices) if (x.releasing() && (!v || x.age < v->age)) v = &x;
            if (!v) for (auto& x : voices) if (!v || x.age < v->age) v = &x;
        }
        v->setEnvs(p);
        v->start(note, velocity, ++clock);
    }
    void noteOff(int note) {
        for (auto& x : voices) if (x.note == note && x.held) {
            if (pedal) { x.held = false; x.sustained = true; } else x.release();
        }
    }
    void sustain(bool down) {
        pedal = down;
        if (!down) for (auto& x : voices) if (x.sustained) x.release();
    }
    void pitchBend(float semitones) { bend = semitones; }
    void allNotesOff() { for (auto& x : voices) if (x.active()) x.release(); pedal = false; }
    int activeVoices() const { int n = 0; for (auto& x : voices) if (x.active()) ++n; return n; }

    // ---- display taps: safe to call from the UI thread while audio is running ----
    static constexpr int kScopeSize = 16384, kScopeMax = 4096;

    // Copies about three cycles of the lowest note, starting on a cycle boundary, into body[] and tan[].
    // Returns the number of samples written (at most maxSamples, which must be <= kScopeMax).
    int readScope(float* body, float* tan, int maxSamples) const {
        const uint64_t w = scopeWrite.load(std::memory_order_acquire);
        const double period = (double)scopePeriod.load(std::memory_order_relaxed);
        const uint64_t trig = scopeTrig.load(std::memory_order_relaxed);
        int span = std::min(maxSamples, 1024);
        uint64_t start = w > (uint64_t)span ? w - (uint64_t)span : 0;
        if (period > 2.0 && w > 0) {
            span = std::max(64, std::min(maxSamples, (int)(3.0 * period)));
            // step whole cycles from the last cycle start so the window ends just before the write position
            const double cycles = std::ceil(((double)trig + (double)span - (double)w) / period);
            const double s = (double)trig - cycles * period;
            if (s >= 0.0 && (double)w - s < (double)(kScopeSize - 64)) start = (uint64_t)(s + 0.5);
        }
        for (int i = 0; i < span; ++i) {
            body[i] = scopeBody[(start + (uint64_t)i) & (kScopeSize - 1)].load(std::memory_order_relaxed);
            tan[i] = scopeTan[(start + (uint64_t)i) & (kScopeSize - 1)].load(std::memory_order_relaxed);
        }
        return span;
    }
    // Where each voice tangent currently sits: signed level, and pan from 0 (left) to 1 (right).
    float tangentLevel(int j) const { return viewLevel[j].load(std::memory_order_relaxed); }
    float tangentPan(int j) const { return viewPan[j].load(std::memory_order_relaxed); }

    // Writes n samples of stereo audio (overwrites L and R).
    void render(float* L, float* R, int n) {
        std::fill(L, L + n, 0.0f);
        std::fill(R, R + n, 0.0f);
        for (auto& x : voices) if (x.active()) x.setEnvs(p);
        int done = 0;
        while (done < n) {
            const int len = std::min(kChunk, n - done);
            updateControl(len);
            // The lowest sounding note sets the scope's time base, so chords stay still on screen.
            Voice* trigger = nullptr;
            for (auto& x : voices) if (x.active() && (!trigger || x.note < trigger->note)) trigger = &x;
            float sb[kChunk] = {}, st[kChunk] = {};
            int wrap = -1;
            for (auto& x : voices) if (x.active()) x.render(ctl, L + done, R + done, len, sb, st, &x == trigger ? &wrap : nullptr);
            const uint64_t w = scopeWrite.load(std::memory_order_relaxed);
            for (int i = 0; i < len; ++i) {
                scopeBody[(w + (uint64_t)i) & (kScopeSize - 1)].store(sb[i], std::memory_order_relaxed);
                scopeTan[(w + (uint64_t)i) & (kScopeSize - 1)].store(st[i], std::memory_order_relaxed);
            }
            if (trigger && wrap >= 0) { scopeTrig.store(w + (uint64_t)wrap, std::memory_order_relaxed); scopePeriod.store(trigger->period, std::memory_order_relaxed); }
            scopeWrite.store(w + (uint64_t)len, std::memory_order_release);
            done += len;
        }
    }

private:
    void smooth(float& s, float target) { s = primed ? s + (target - s) * smoothCoef : target; }

    void updateControl(int len) {
        lfoPhase += p[pLfoRate] * (float)len / sr;
        if (lfoPhase >= 1.0f) lfoPhase -= 1.0f;
        ctl.lfo = std::sin(kTwoPi * lfoPhase);

        smooth(ctl.mix, p[pOscMix]);
        smooth(ctl.ratio, p[pFmRatio]);
        smooth(ctl.index, p[pFmIndex]);
        smooth(ctl.feedback, std::min(1.1f, p[pFmFeedback]));
        smooth(ctl.cutoff, p[pCutoff]);
        smooth(ctl.k, 2.0f - 1.95f * std::max(0.0f, std::min(1.0f, p[pReso])));
        smooth(ctl.body, p[pBody]);
        const float tanMod = 1.0f + p[pLfoTangent] * ctl.lfo;
        smooth(tl[0], p[pTIndex]); smooth(tl[1], p[pTFeedback]);
        smooth(tl[2], p[pTCutoff]); smooth(tl[3], p[pTReso]); smooth(tl[4], p[pTBlend]);
        // Roam: every tangent drifts in level and across the stereo field on its own slow clock.
        static const float lvlMult[NT] = {1.0f, 0.73f, 1.31f, 0.57f, 0.87f}, panMult[NT] = {0.41f, 0.89f, 0.61f, 1.13f, 0.52f};
        const float roam = std::max(0.0f, std::min(1.0f, p[pRoamAmt])), step = p[pRoamRate] * (float)len / sr;
        for (int j = 0; j < NT; ++j) {
            roamLvl[j] += step * lvlMult[j]; if (roamLvl[j] >= 1.0f) roamLvl[j] -= 1.0f;
            roamPan[j] += step * panMult[j]; if (roamPan[j] >= 1.0f) roamPan[j] -= 1.0f;
            const float level = 1.0f - roam * (0.5f - 0.5f * std::sin(kTwoPi * roamLvl[j]));
            const float theta = 0.7853982f * (1.0f + roam * std::sin(kTwoPi * roamPan[j]));
            ctl.tl[j] = tl[j] * tanMod * level;
            ctl.wl[j] = 1.4142136f * std::cos(theta);
            ctl.wr[j] = 1.4142136f * std::sin(theta);
            viewLevel[j].store(ctl.tl[j], std::memory_order_relaxed);
            viewPan[j].store(theta / 1.5707963f, std::memory_order_relaxed);
        }
        ctl.drift = p[pDrift]; ctl.keyTrack = p[pKeyTrack];
        ctl.envCutoff = p[pEnvCutoff]; ctl.envIndex = p[pEnvIndex];
        ctl.lfoCutoff = p[pLfoCutoff];
        smooth(ctl.bend, bend);
        ctl.ops = p[pOpsOn] > 0.5f;
        ctl.route = std::max(0, std::min(3, (int)std::lround(p[pOpsRoute])));
        const float detune = std::pow(2.0f, p[pOpsDetune] / 1200.0f);
        ctl.r3 = p[pOp3Ratio] * detune; ctl.r4 = p[pOp4Ratio] * detune;
        smooth(ctl.l3, p[pOp3Level]); smooth(ctl.l4, p[pOp4Level]);
        primed = true;
    }

    float sr = 44100.0f, smoothCoef = 0.1f, lfoPhase = 0.0f, bend = 0.0f;
    float p[P_COUNT] = {};
    float tl[NT] = {};
    float roamLvl[NT] = {0.10f, 0.55f, 0.80f, 0.30f, 0.65f}, roamPan[NT] = {0.00f, 0.50f, 0.25f, 0.75f, 0.40f};
    bool primed = false, pedal = false;
    uint32_t clock = 0;
    std::atomic<float> scopeBody[kScopeSize], scopeTan[kScopeSize];
    std::atomic<uint64_t> scopeWrite{0}, scopeTrig{0};
    std::atomic<float> scopePeriod{0.0f}, viewLevel[NT], viewPan[NT];
    VoiceCtl ctl{};
    Voice voices[kMaxVoices];
};

} // namespace darkcreatures
