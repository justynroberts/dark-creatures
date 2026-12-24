// Dark Creatures core: the lo-fi effects rack. Stereo in place, no allocation after prepare().
// Order: drive -> crush -> radio -> wobble -> chorus -> phaser -> delay -> reverb -> noise -> pump -> width/volume
#pragma once
#include "Params.h"
#include "Synth.h"
#include <vector>

namespace darkcreatures {

class DelayLine {
public:
    void prepare(int maxSamples) {
        int n = 1; while (n < maxSamples + 8) n <<= 1;
        buf.assign((size_t)n, 0.0f); mask = n - 1; w = 0;
    }
    void write(float x) { buf[(size_t)w] = x; w = (w + 1) & mask; }
    float read(float delay) const { // 4-point Hermite, delay in samples (>= 1)
        const float pos = (float)w - 1.0f - delay;
        const float fl = std::floor(pos);
        const float t = pos - fl;
        const int i = (int)fl;
        const float a = buf[(size_t)((i - 1) & mask)], b = buf[(size_t)(i & mask)];
        const float c = buf[(size_t)((i + 1) & mask)], d = buf[(size_t)((i + 2) & mask)];
        const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * d, c3 = 0.5f * (d - a) + 1.5f * (b - c);
        return ((c3 * t + c2) * t + c1) * t + b;
    }
    // Derivative of read() with respect to the delay, in signal units per sample of delay.
    float slope(float delay) const {
        const float pos = (float)w - 1.0f - delay;
        const float fl = std::floor(pos);
        const float t = pos - fl;
        const int i = (int)fl;
        const float a = buf[(size_t)((i - 1) & mask)], b = buf[(size_t)(i & mask)];
        const float c = buf[(size_t)((i + 1) & mask)], d = buf[(size_t)((i + 2) & mask)];
        const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * d, c3 = 0.5f * (d - a) + 1.5f * (b - c);
        return -((3.0f * c3 * t + 2.0f * c2) * t + c1);
    }
    float tap(int delay) const { return buf[(size_t)((w - 1 - delay) & mask)]; }
private:
    std::vector<float> buf; int mask = 0, w = 0;
};

struct Svf { // zero-delay-feedback state variable filter, 12 dB/oct
    float ic1 = 0, ic2 = 0, g = 0.1f, k = 1.414f;
    void set(float fc, float sr, float damping = 1.414f) {
        g = std::tan(3.14159265f * std::min(fc, 0.45f * sr) / sr); k = damping;
    }
    void step(float x, float& lp, float& bp, float& hp) {
        const float v1 = (ic1 + g * (x - ic2)) / (1.0f + g * (g + k));
        const float v2 = ic2 + g * v1;
        ic1 = 2.0f * v1 - ic1 + 1.0e-20f; ic2 = 2.0f * v2 - ic2 + 1.0e-20f;
        lp = v2; bp = v1; hp = x - k * v1 - v2;
    }
    float low(float x) { float l, b, h; step(x, l, b, h); return l; }
    float high(float x) { float l, b, h; step(x, l, b, h); return h; }
    float band(float x) { float l, b, h; step(x, l, b, h); return b; }
};

// Feedback comb that also carries its own derivative with respect to the feedback amount.
// That derivative is the part of the tail that a longer reverb would add: late energy with no attack.
struct Comb {
    std::vector<float> buf, tbuf; int i = 0; float store = 0, tstore = 0;
    void prepare(int n) { buf.assign((size_t)std::max(1, n), 0.0f); tbuf = buf; i = 0; store = tstore = 0; }
    // gate = 0 stops new energy entering the tangent (used while the reverb is frozen and lossless)
    float process(float x, float fb, float damp, float gate, float& tangent) {
        const float y = buf[(size_t)i];
        tangent = tbuf[(size_t)i];
        store = y * (1.0f - damp) + store * damp + 1.0e-20f;
        tstore = tangent * (1.0f - damp) + tstore * damp + 1.0e-20f;
        buf[(size_t)i] = x + store * fb;
        tbuf[(size_t)i] = tstore * fb + store * gate;
        if (++i >= (int)buf.size()) i = 0;
        return y;
    }
};
struct Allpass {
    std::vector<float> buf; int i = 0;
    void prepare(int n) { buf.assign((size_t)std::max(1, n), 0.0f); i = 0; }
    float process(float x) {
        const float b = buf[(size_t)i];
        buf[(size_t)i] = x + b * 0.5f;
        if (++i >= (int)buf.size()) i = 0;
        return b - x;
    }
};

struct Transport { double bpm = 120.0; double ppq = 0.0; bool playing = false; };

// Gains that put each effect tangent near the level of the effect itself at a knob setting of 1.
inline constexpr float kDriveTanScale = 2.0f, kWobbleTanScale = 0.2f, kReverbTanScale = 2.0f;

class FxChain {
public:
    void prepare(double sampleRate) {
        sr = (float)sampleRate;
        for (int c = 0; c < 2; ++c) {
            wob[c].prepare((int)(0.05f * sr)); cho[c].prepare((int)(0.06f * sr)); dly[c].prepare((int)(1.7f * sr));
            shift.prepare((int)(0.1f * sr)); shimHp = Svf(); shimLp = Svf(); shimFb = 0; shimPhase = 0;
            static const int combT[8] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
            static const int apT[4] = {556, 441, 341, 225};
            const float scale = sr / 44100.0f;
            for (int i = 0; i < 8; ++i) comb[c][i].prepare((int)((float)(combT[i] + 23 * c) * scale));
            for (int i = 0; i < 4; ++i) { rap[c][i].prepare((int)((float)(apT[i] + 23 * c) * scale)); rapT[c][i].prepare((int)((float)(apT[i] + 23 * c) * scale)); }
            driveTanLp[c] = 0; wobTanLp[c] = 0;
            driveLp[c] = 0; held[c] = 0; dlyLp[c] = 0;
            for (int i = 0; i < 4; ++i) { phX[c][i] = 0; phY[c][i] = 0; }
            lowCut[c] = Svf(); highCut[c] = Svf(); crk[c] = Svf(); hissLp[c] = 0;
        }
        crushPhase = 0; wowPh = 0; flutPh1 = 0; flutPh2 = 0; choPh = 0; phPh = 0; pumpPh = 0; pumpGain = 1;
        wowRnd = wowRndT = 0; primed = false; delaySm = 0.38f * sr;
        coef = 1.0f - std::exp(-(float)kChunk / (0.02f * sr));
    }

    void setParams(const float* params) { for (int i = 0; i < P_COUNT; ++i) t[i] = params[i]; }
    void setTransport(const Transport& tr) { transport = tr; }

    void process(float* L, float* R, int n) {
        int done = 0;
        while (done < n) {
            const int len = std::min(kChunk, n - done);
            for (int i = 0; i < P_COUNT; ++i) s[i] = primed ? s[i] + (t[i] - s[i]) * coef : t[i];
            primed = true;
            chunk(L + done, R + done, len);
            done += len;
        }
    }

private:
    static float expMap(float x, float lo, float hi) { return lo * std::pow(hi / lo, x); }
    bool on(int id) const { return s[id] > 1.0e-3f; }

    void chunk(float* L, float* R, int n) {
        float* ch[2] = {L, R};

        if (on(pDriveOn)) {
            const float mixAmt = s[pDriveOn], gain = 1.0f + s[pDriveAmt] * s[pDriveAmt] * 30.0f;
            const float comp = 0.3f / std::tanh(0.3f * gain);
            const float a = 1.0f - std::exp(-kTwoPi * expMap(s[pDriveTone], 700.0f, 18000.0f) / sr);
            // Drive tangent: derivative of the driven signal per unit of log-gain. It is what more drive would add.
            const float th = std::tanh(0.3f * gain), dcomp = -0.09f * (1.0f - th * th) / (th * th);
            const float tanAmt = s[pDriveTan] * kDriveTanScale;
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) {
                const float x = ch[c][i];
                const float sat = std::tanh(x * gain);
                driveLp[c] += a * (sat * comp - driveLp[c]) + 1.0e-20f;
                driveTanLp[c] += a * (gain * (x * (1.0f - sat * sat) * comp + sat * dcomp) - driveTanLp[c]) + 1.0e-20f;
                ch[c][i] = x + mixAmt * (driveLp[c] + tanAmt * driveTanLp[c] - x);
            }
        }

        if (on(pCrushOn)) {
            const float mixAmt = s[pCrushOn], levels = std::pow(2.0f, s[pCrushBits] - 1.0f);
            const float step = std::min(1.0f, s[pCrushRate] / sr);
            for (int i = 0; i < n; ++i) {
                crushPhase += step;
                if (crushPhase >= 1.0f) {
                    crushPhase -= 1.0f;
                    for (int c = 0; c < 2; ++c) held[c] = std::round(ch[c][i] * levels) / levels;
                }
                for (int c = 0; c < 2; ++c) ch[c][i] += mixAmt * (held[c] - ch[c][i]);
            }
        }

        if (on(pToneOn)) {
            const float mixAmt = s[pToneOn];
            for (int c = 0; c < 2; ++c) {
                lowCut[c].set(s[pToneLow], sr); highCut[c].set(s[pToneHigh], sr);
                for (int i = 0; i < n; ++i) {
                    const float x = ch[c][i];
                    ch[c][i] = x + mixAmt * (highCut[c].low(lowCut[c].high(x)) - x);
                }
            }
        }

        if (on(pWobbleOn)) {
            const float mixAmt = s[pWobbleOn], depth = s[pWobbleDepth], fl = s[pWobbleFlutter];
            const float ms = 0.001f * sr, wowInc = s[pWobbleRate] / sr;
            // Wobble tangent: derivative of the wobbled signal with respect to DEPTH (the motion without the pitch drift).
            const float tanAmt = s[pWobbleTan] * kWobbleTanScale, tanA = 1.0f - std::exp(-kTwoPi * 6000.0f / sr);
            for (int i = 0; i < n; ++i) {
                wowPh += wowInc; if (wowPh >= 1.0f) wowPh -= 1.0f;
                flutPh1 += 7.3f / sr; if (flutPh1 >= 1.0f) flutPh1 -= 1.0f;
                flutPh2 += 11.9f / sr; if (flutPh2 >= 1.0f) flutPh2 -= 1.0f;
                wowRndT += (rng.next() - wowRndT) * (4.0f / sr);
                wowRnd += (wowRndT * 30.0f - wowRnd) * (6.0f / sr);
                const float flutter = fl * (0.22f * std::sin(kTwoPi * flutPh1) + 0.1f * std::sin(kTwoPi * flutPh2));
                for (int c = 0; c < 2; ++c) {
                    const float shape = 2.6f * std::sin(kTwoPi * wowPh + 0.35f * (float)c) + 0.9f * std::max(-1.0f, std::min(1.0f, wowRnd));
                    const float wow = depth * shape, d = (8.0f + wow + flutter) * ms;
                    const float x = ch[c][i];
                    wob[c].write(x);
                    wobTanLp[c] += tanA * (wob[c].slope(d) * shape * ms - wobTanLp[c]) + 1.0e-20f;
                    ch[c][i] = x + mixAmt * (wob[c].read(d) + tanAmt * wobTanLp[c] - x);
                }
            }
        }

        if (on(pChorusOn)) {
            const float mixAmt = s[pChorusOn] * s[pChorusMix], depth = s[pChorusDepth] * 4.5f, ms = 0.001f * sr;
            const float inc = s[pChorusRate] / sr;
            for (int i = 0; i < n; ++i) {
                choPh += inc; if (choPh >= 1.0f) choPh -= 1.0f;
                for (int c = 0; c < 2; ++c) {
                    const float lfo = std::sin(kTwoPi * choPh + 1.5708f * (float)c);
                    cho[c].write(ch[c][i]);
                    ch[c][i] += mixAmt * (cho[c].read((13.0f + 2.0f * (float)c + depth * lfo) * ms) - 0.3f * ch[c][i]);
                }
            }
        }

        if (on(pPhaserOn)) {
            const float mixAmt = 0.5f * s[pPhaserOn] * s[pPhaserMix];
            phPh += s[pPhaserRate] * (float)n / sr; if (phPh >= 1.0f) phPh -= 1.0f;
            for (int c = 0; c < 2; ++c) {
                const float lfo = 0.5f + 0.5f * std::sin(kTwoPi * phPh + 0.9f * (float)c);
                const float f = expMap(0.5f + s[pPhaserDepth] * (lfo - 0.5f), 250.0f, 3600.0f);
                const float tn = std::tan(3.14159265f * f / sr), a = (tn - 1.0f) / (tn + 1.0f);
                for (int i = 0; i < n; ++i) {
                    const float x = ch[c][i];
                    float y = x + 0.35f * phY[c][3];
                    for (int st = 0; st < 4; ++st) {
                        const float o = a * y + phX[c][st] - a * phY[c][st] + 1.0e-20f;
                        phX[c][st] = y; phY[c][st] = o; y = o;
                    }
                    ch[c][i] = x + mixAmt * (y - x);
                }
            }
        }

        if (on(pDelayOn)) {
            const float mixAmt = s[pDelayOn] * s[pDelayMix], fb = s[pDelayFeedback];
            const float target = s[pDelayTime] * 0.001f * sr, a = 1.0f - std::exp(-kTwoPi * 4200.0f / sr);
            for (int i = 0; i < n; ++i) {
                delaySm += (target - delaySm) * (3.0f / sr); // slow glide: tape-style pitch bend on time changes
                for (int c = 0; c < 2; ++c) {
                    const float wet = dly[c].read(std::max(4.0f, delaySm * (1.0f + 0.03f * (float)c)));
                    dlyLp[c] += a * (wet - dlyLp[c]) + 1.0e-20f;
                    dly[c].write(ch[c][i] + softClip(dlyLp[c] * fb));
                    ch[c][i] += mixAmt * wet;
                }
            }
        } else {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) dly[c].write(0.0f);
        }

        if (on(pReverbOn)) {
            const float mixAmt = s[pReverbOn] * s[pReverbMix];
            const float size = s[pReverbSize], size3 = size * size * size;
            const float frozen = std::max(0.0f, std::min(1.0f, s[pReverbFreeze]));
            // Freeze: close the input and make the loop lossless, so the current tail holds for as long as you like.
            const float fbOpen = 0.7f + 0.28f * size + 0.012f * size3 * size3;
            const float fb = fbOpen + (1.0f - fbOpen) * frozen;
            const float damp = (0.05f + 0.45f * s[pReverbDamp]) * (1.0f - frozen);
            const float inGain = 1.0f - frozen;
            // a longer tail stores more energy: trim the wet level so turning SIZE up does not also turn the volume up
            const float wetGain = 3.0f * std::sqrt(1.0f - fbOpen * fbOpen) / 0.52f;
            // Size tangent: scaled by the loop's loss so it reads as "per relative change in tail length".
            const float tanAmt = s[pReverbTan] * kReverbTanScale * (1.0f - fbOpen);
            // Shimmer: the tail is pitched up an octave and fed back in. The gain tracks the reverb's own gain
            // (which grows with size) so the loop stays below unity everywhere.
            const float shim = s[pReverbShimmer] * 0.3f * std::sqrt(1.0f - fbOpen * fbOpen);
            const float window = 0.09f * sr, phaseInc = 1.0f / window;
            shimHp.set(280.0f, sr); shimLp.set(5200.0f, sr);
            for (int i = 0; i < n; ++i) {
                const float in = ((L[i] + R[i]) * 0.015f + shimFb) * inGain;
                float wet = 0.0f;
                for (int c = 0; c < 2; ++c) {
                    float acc = 0.0f, tacc = 0.0f, tn = 0.0f;
                    for (int k = 0; k < 8; ++k) { acc += comb[c][k].process(in, fb, damp, inGain, tn); tacc += tn; }
                    for (int k = 0; k < 4; ++k) { acc = rap[c][k].process(acc); tacc = rapT[c][k].process(tacc); }
                    ch[c][i] = ch[c][i] * (1.0f - 0.35f * mixAmt) + wetGain * mixAmt * (acc + tanAmt * tacc);
                    wet += 0.5f * acc;
                }
                // octave-up shifter: two read heads sweeping a short delay, crossfaded with Hann windows
                shift.write(wet);
                shimPhase += phaseInc; if (shimPhase >= 1.0f) shimPhase -= 1.0f;
                const float ph2 = shimPhase < 0.5f ? shimPhase + 0.5f : shimPhase - 0.5f;
                const float up = shift.read(1.0f + window * (1.0f - shimPhase)) * (0.5f - 0.5f * std::cos(kTwoPi * shimPhase))
                               + shift.read(1.0f + window * (1.0f - ph2)) * (0.5f - 0.5f * std::cos(kTwoPi * ph2));
                shimFb = 0.05f * softClip(20.0f * shim * shimLp.low(shimHp.high(up)));
            }
        }

        if (on(pNoiseOn)) {
            const float amt = s[pNoiseOn], hiss = 0.012f * s[pNoiseHiss] * s[pNoiseHiss];
            const float crackle = s[pNoiseCrackle], prob = crackle * crackle * 14.0f / sr;
            for (int c = 0; c < 2; ++c) {
                crk[c].set(2600.0f + 900.0f * (float)c, sr, 0.5f);
                for (int i = 0; i < n; ++i) {
                    hissLp[c] += 0.45f * (rng.next() - hissLp[c]);
                    float click = 0.0f;
                    if (0.5f + 0.5f * rng.next() < prob) click = (0.3f + 0.7f * std::fabs(rng.next())) * (rng.next() > 0 ? 1.0f : -1.0f);
                    ch[c][i] += amt * (hiss * hissLp[c] + 0.5f * crackle * crk[c].band(click));
                }
            }
        }

        if (on(pPumpOn)) {
            static const float beats[3] = {2.0f, 1.0f, 0.5f};
            const float bpc = beats[std::max(0, std::min(2, (int)(s[pPumpDiv] + 0.5f)))];
            const float depth = s[pPumpOn] * s[pPumpDepth];
            const double inc = transport.bpm / (60.0 * (double)sr * (double)bpc);
            if (transport.playing) pumpPh = std::fmod(transport.ppq + (double)chunkOffset * transport.bpm / (60.0 * (double)sr), (double)bpc) / (double)bpc;
            for (int i = 0; i < n; ++i) {
                pumpPh += inc; if (pumpPh >= 1.0) pumpPh -= 1.0;
                const float target = 1.0f - depth * std::exp(-5.0f * (float)pumpPh);
                pumpGain += (target - pumpGain) * (float)(1.0 - std::exp(-1.0 / (0.004 * (double)sr)));
                L[i] *= pumpGain; R[i] *= pumpGain;
            }
        }
        chunkOffset = transport.playing ? chunkOffset + n : 0;

        const float vol = std::pow(10.0f, s[pVolume] / 20.0f), width = s[pWidth];
        for (int i = 0; i < n; ++i) {
            const float m = 0.5f * (L[i] + R[i]), sd = 0.5f * (L[i] - R[i]) * width;
            L[i] = softClip((m + sd) * vol);
            R[i] = softClip((m - sd) * vol);
        }
    }

public:
    // Call once per audio block before process() so the pump can follow the host position.
    void beginBlock() { chunkOffset = 0; }

private:
    float sr = 44100.0f, coef = 0.1f;
    float t[P_COUNT] = {}, s[P_COUNT] = {};
    bool primed = false;
    Transport transport; int chunkOffset = 0;
    Rng rng;

    float driveLp[2] = {}, held[2] = {}, crushPhase = 0;
    Svf lowCut[2], highCut[2], crk[2];
    DelayLine wob[2], cho[2], dly[2];
    float wowPh = 0, flutPh1 = 0, flutPh2 = 0, wowRnd = 0, wowRndT = 0, choPh = 0, phPh = 0;
    float phX[2][4] = {}, phY[2][4] = {};
    float dlyLp[2] = {}, delaySm = 0, hissLp[2] = {};
    Comb comb[2][8]; Allpass rap[2][4], rapT[2][4];
    float driveTanLp[2] = {}, wobTanLp[2] = {};
    DelayLine shift; Svf shimHp, shimLp; float shimFb = 0, shimPhase = 0;
    double pumpPh = 0; float pumpGain = 1;
};

} // namespace darkcreatures
