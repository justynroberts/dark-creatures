// Core tests: no JUCE needed.  g++ -O2 -std=c++17 -I core tests/core_tests.cpp -o core_tests && ./core_tests
#include "Fx.h"
#include "Presets.h"
#include <cstring>
#include "Synth.h"
#include <chrono>
#include <cstdio>
#include <vector>

using namespace darkcreatures;

static void defaults(float* p) { for (int i = 0; i < P_COUNT; ++i) p[i] = kParams[i].def; }

static std::vector<float> renderVoice(const float* p, int note, int n) {
    Synth s; s.prepare(48000.0); s.setParams(p); s.noteOn(note, 0.8f);
    std::vector<float> L((size_t)n), R((size_t)n);
    for (int done = 0; done < n; done += 256) s.render(L.data() + done, R.data() + done, std::min(256, n - done));
    for (int i = 0; i < n; ++i) L[(size_t)i] += R[(size_t)i];
    return L;
}

static double rms(const std::vector<float>& x) { double a = 0; for (float v : x) a += (double)v * v; return std::sqrt(a / (double)x.size()); }

int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL: "); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

// 1. Each tangent stream must equal the finite-difference derivative of the body.
static void testTangents() {
    const int n = 24000; const float lvl = 0.03f; // small level keeps the soft clipper linear
    const char* names[NT] = {"index", "feedback", "cutoff", "resonance", "blend"};
    for (int note : {40, 57, 72}) for (int j = 0; j < NT; ++j) {
        float p[P_COUNT]; defaults(p);
        p[pDrift] = 0; p[pBody] = lvl; p[pTCutoff] = 0; p[pOscMix] = 0.4f; p[pFmFeedback] = 0.6f; p[pReso] = 0.6f;
        float q[P_COUNT]; for (int i = 0; i < P_COUNT; ++i) q[i] = p[i];
        const float eps = 2.0e-3f;
        if (j == 0) q[pFmIndex] += eps;
        if (j == 1) q[pFmFeedback] += eps;
        if (j == 2) q[pCutoff] *= std::exp(eps);
        if (j == 3) { const float k = 2.0f - 1.95f * p[pReso]; q[pReso] = (2.0f - k * std::exp(-eps)) / 1.95f; }
        if (j == 4) q[pOscMix] += eps;
        auto a = renderVoice(p, note, n), b = renderVoice(q, note, n);
        float t[P_COUNT]; for (int i = 0; i < P_COUNT; ++i) t[i] = p[i];
        t[pBody] = 0; t[pTIndex + j] = lvl;
        auto tan = renderVoice(t, note, n);
        std::vector<float> diff((size_t)n);
        for (int i = 0; i < n; ++i) diff[(size_t)i] = (b[(size_t)i] - a[(size_t)i]) / eps * kTangentScale[j] - tan[(size_t)i];
        const double err = rms(diff) / (rms(tan) + 1e-12);
        std::printf("tangent %-9s note %d: mismatch %.4f  (tangent/body rms %.2f)\n", names[j], note, err, rms(tan) / rms(a));
        CHECK(err < 0.03, "tangent %s note %d mismatch %.4f", names[j], note, err);
    }
}

// 2. Nothing may blow up anywhere in the parameter space.
static void testStability() {
    Rng r; r.s = 77;
    float worst = 0;
    for (int trial = 0; trial < 150; ++trial) {
        float p[P_COUNT];
        for (int i = 0; i < P_COUNT; ++i) {
            const float u = 0.5f + 0.5f * r.next();
            p[i] = (kParams[i].kind == kToggle || kParams[i].kind == kSwitch) ? (u > 0.4f ? 1.0f : 0.0f) : kParams[i].min + u * (kParams[i].max - kParams[i].min);
            if (trial % 3 == 0 && kParams[i].kind == kKnob) p[i] = u > 0.5f ? kParams[i].max : kParams[i].min; // corners
        }
        Synth s; FxChain fx; s.prepare(44100.0); fx.prepare(44100.0); s.setParams(p); fx.setParams(p);
        std::vector<float> L(512), R(512);
        for (int blk = 0; blk < 80; ++blk) {
            if (blk % 9 == 0) s.noteOn(24 + (int)(40.0f * (0.5f + 0.5f * r.next())), 0.2f + 0.4f * (1.0f + r.next()));
            if (blk % 14 == 0) s.allNotesOff();
            s.render(L.data(), R.data(), 512); fx.beginBlock(); fx.process(L.data(), R.data(), 512);
            for (int i = 0; i < 512; ++i) {
                CHECK(std::isfinite(L[(size_t)i]) && std::isfinite(R[(size_t)i]), "non-finite output in trial %d", trial);
                worst = std::max(worst, std::max(std::fabs(L[(size_t)i]), std::fabs(R[(size_t)i])));
            }
        }
    }
    std::printf("stability: 150 random patches, peak output %.3f\n", worst);
    CHECK(worst <= 1.0001f, "output exceeded full scale: %.3f", worst);
}

// 3. Voices must end, so the synth goes silent after release.
static void testSilence() {
    float p[P_COUNT]; defaults(p);
    for (int i = 0; i < P_COUNT; ++i) if (kParams[i].kind != kKnob && kParams[i].kind != kChoice) p[i] = 0;
    Synth s; s.prepare(44100.0); s.setParams(p);
    std::vector<float> L(512), R(512);
    for (int n = 48; n < 56; ++n) s.noteOn(n, 1.0f);
    s.render(L.data(), R.data(), 512);
    CHECK(s.activeVoices() == 8, "expected 8 voices, got %d", s.activeVoices());
    s.noteOn(70, 1.0f);
    CHECK(s.activeVoices() == 8, "voice stealing broke polyphony: %d", s.activeVoices());
    s.allNotesOff();
    for (int blk = 0; blk < 44100 * 6 / 512; ++blk) s.render(L.data(), R.data(), 512);
    CHECK(s.activeVoices() == 0, "voices still active after release: %d", s.activeVoices());
    std::printf("silence: voices free after release\n");
}

// 4. CPU headroom.
static void testSpeed() {
    float p[P_COUNT]; defaults(p);
    for (int i = 0; i < P_COUNT; ++i) if (kParams[i].kind == kToggle) p[i] = 1;
    p[pReverbShimmer] = 1; p[pRoamAmt] = 1;
    Synth s; FxChain fx; s.prepare(48000.0); fx.prepare(48000.0); s.setParams(p); fx.setParams(p);
    for (int n = 48; n < 56; ++n) s.noteOn(n, 0.9f);
    std::vector<float> L(512), R(512);
    const auto t0 = std::chrono::steady_clock::now();
    const int blocks = 48000 * 10 / 512;
    for (int b = 0; b < blocks; ++b) { s.render(L.data(), R.data(), 512); fx.beginBlock(); fx.process(L.data(), R.data(), 512); }
    const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("speed: 8 voices + every effect, 10 s of audio in %.2f s (%.1f%% of one core)\n", sec, sec * 10.0);
    CHECK(sec < 5.0, "too slow: %.2f s for 10 s of audio", sec);
}

// 5. Every factory patch must make a sensible amount of sound.
static void testPatches() {
    CHECK(kPresets.size() >= 40, "expected at least 40 factory patches, got %d", (int)kPresets.size());
    for (const auto& pr : kPresets) {
        float p[P_COUNT]; defaults(p);
        for (const auto& v : pr.values) {
            CHECK(v.value >= kParams[v.param].min && v.value <= kParams[v.param].max, "patch %s: %s out of range", pr.name, kParams[v.param].id);
            p[v.param] = v.value;
        }
        Synth s; FxChain fx; s.prepare(44100.0); fx.prepare(44100.0); s.setParams(p); fx.setParams(p);
        if (!std::strcmp(pr.category, "Bass")) s.noteOn(36, 0.8f);
        else if (!std::strcmp(pr.category, "Leads")) s.noteOn(72, 0.8f);
        else for (int n : {48, 55, 60, 64}) s.noteOn(n, 0.8f);
        std::vector<float> L(256), R(256); double sum = 0; float peak = 0; bool finite = true;
        const bool slow = !std::strcmp(pr.category, "Soundscapes");
        const int blocks = 44100 * (slow ? 14 : 3) / 256, from = slow ? 44100 * 9 / 256 : 0;
        for (int b = 0; b < blocks; ++b) {
            s.render(L.data(), R.data(), 256); fx.beginBlock(); fx.process(L.data(), R.data(), 256);
            for (int i = 0; i < 256; ++i) {
                finite = finite && std::isfinite(L[(size_t)i]) && std::isfinite(R[(size_t)i]);
                peak = std::max(peak, std::max(std::fabs(L[(size_t)i]), std::fabs(R[(size_t)i])));
                if (b >= from) sum += 0.5 * ((double)L[(size_t)i] * L[(size_t)i] + (double)R[(size_t)i] * R[(size_t)i]);
            }
        }
        const double level = std::sqrt(sum / ((blocks - from) * 256.0));
        CHECK(finite && peak <= 0.95f && level > (slow ? 0.04 : 0.05) && level < (slow ? 0.2 : 0.16), "patch %s: peak %.2f rms %.3f", pr.name, peak, level);
    }
    std::printf("patches: %d factory patches render at a matched level\n", (int)kPresets.size());
}

// 6. Shimmer must bloom and then die away; freeze must hold the tail without growing or fading.
static double tailLevel(Synth& s, FxChain& fx, double seconds) {
    std::vector<float> L(256), R(256); double sum = 0; const int blocks = (int)(44100.0 * seconds / 256.0);
    for (int b = 0; b < blocks; ++b) {
        s.render(L.data(), R.data(), 256); fx.beginBlock(); fx.process(L.data(), R.data(), 256);
        if (b >= blocks - 172) for (int i = 0; i < 256; ++i) sum += (double)L[(size_t)i] * L[(size_t)i]; // last second
    }
    return std::sqrt(sum / (172.0 * 256.0));
}

static void testShimmerAndFreeze() {
    for (float size : {0.3f, 0.55f, 0.7f, 0.85f, 1.0f}) {
        float p[P_COUNT]; defaults(p);
        p[pReverbOn] = 1; p[pReverbSize] = size; p[pReverbShimmer] = 1.0f; p[pReverbMix] = 1.0f; p[pReverbDamp] = 0.0f; p[pAmpR] = 0.05f;
        Synth s; FxChain fx; s.prepare(44100.0); fx.prepare(44100.0); s.setParams(p); fx.setParams(p);
        for (int n : {48, 55, 60, 64}) s.noteOn(n, 1.0f);
        tailLevel(s, fx, 2.0); s.allNotesOff();
        const double early = tailLevel(s, fx, 3.0), late = tailLevel(s, fx, 40.0);
        std::printf("shimmer size %.1f: tail %.4f after 3 s, %.5f after 43 s\n", size, early, late);
        CHECK(std::isfinite(late) && late < 0.5 * early, "shimmer tail does not decay at size %.1f (%.4f -> %.4f)", size, early, late);
    }
    // Shimmer must actually add the octave: play a plain 220 Hz tone and look for 440 Hz in the tail.
    double octave[2] = {0, 0};
    for (int pass = 0; pass < 2; ++pass) {
        float q[P_COUNT]; defaults(q);
        for (int i = 0; i < P_COUNT; ++i) if (kParams[i].kind == kToggle) q[i] = 0;
        q[pReverbOn] = 1; q[pReverbSize] = 0.8f; q[pReverbMix] = 1.0f; q[pReverbShimmer] = (float)pass; q[pAmpR] = 0.05f;
        q[pOscMix] = 0; q[pFmIndex] = 0; q[pEnvIndex] = 0; q[pFmFeedback] = 0; q[pTCutoff] = 0; q[pDrift] = 0; q[pCutoff] = 16000; q[pAmpS] = 1;
        Synth s2; FxChain fx2; s2.prepare(44100.0); fx2.prepare(44100.0); s2.setParams(q); fx2.setParams(q);
        s2.noteOn(57, 1.0f); tailLevel(s2, fx2, 3.0); s2.allNotesOff(); tailLevel(s2, fx2, 0.5);
        std::vector<float> L(44100), R(44100); s2.render(L.data(), R.data(), 44100); fx2.beginBlock(); fx2.process(L.data(), R.data(), 44100);
        double re = 0, im = 0, re1 = 0, im1 = 0;
        for (int i = 0; i < 44100; ++i) {
            const double w = 2.0 * 3.141592653589793 * 440.0 * i / 44100.0;
            re += L[(size_t)i] * std::cos(w); im += L[(size_t)i] * std::sin(w);
            re1 += L[(size_t)i] * std::cos(0.5 * w); im1 += L[(size_t)i] * std::sin(0.5 * w);
        }
        octave[pass] = std::sqrt(re * re + im * im) / 44100.0;
        if (pass == 1) std::printf("shimmer: octave sits at %.0f%% of the fundamental in the tail\n", 100.0 * std::sqrt(re * re + im * im) / std::sqrt(re1 * re1 + im1 * im1));
    }
    std::printf("shimmer: 440 Hz in the tail of a 220 Hz note, off %.6f, on %.6f\n", octave[0], octave[1]);
    CHECK(octave[1] > 5.0 * octave[0] && octave[1] > 1.0e-4, "shimmer adds no octave (%.6f vs %.6f)", octave[1], octave[0]);

    float p[P_COUNT]; defaults(p);
    p[pReverbOn] = 1; p[pReverbSize] = 0.6f; p[pReverbMix] = 1.0f; p[pAmpR] = 0.05f; p[pWobbleOn] = 0; p[pReverbTan] = 1.0f;
    Synth s; FxChain fx; s.prepare(44100.0); fx.prepare(44100.0); s.setParams(p); fx.setParams(p);
    for (int n : {48, 55, 60, 64}) s.noteOn(n, 1.0f);
    tailLevel(s, fx, 2.0);
    p[pReverbFreeze] = 1; s.setParams(p); fx.setParams(p);
    tailLevel(s, fx, 0.5); s.allNotesOff();
    const double held = tailLevel(s, fx, 3.0), later = tailLevel(s, fx, 60.0);
    std::printf("freeze: %.4f after 3 s, %.4f after a further minute\n", held, later);
    CHECK(held > 0.01 && later > 0.7 * held && later < 1.3 * held, "freeze does not hold the tail (%.4f -> %.4f)", held, later);
    p[pReverbFreeze] = 0; s.setParams(p); fx.setParams(p);
    const double released = tailLevel(s, fx, 30.0);
    CHECK(released < 0.1 * held, "tail does not fade after freeze is released (%.4f)", released);

    // With roam off, left and right tangent weights must be equal (so nothing changed for existing patches).
    defaults(p); p[pRoamAmt] = 0; p[pTCutoff] = 1.0f;
    for (int i = 0; i < P_COUNT; ++i) if (kParams[i].kind == kToggle) p[i] = 0;
    Synth a; a.prepare(44100.0); a.setParams(p); a.noteOn(60, 0.8f);
    p[pRoamAmt] = 1.0f; p[pRoamRate] = 1.0f;
    Synth b; b.prepare(44100.0); b.setParams(p); b.noteOn(60, 0.8f);
    std::vector<float> L(4096), R(4096), L2(4096), R2(4096); double ratioOff = 0, ratioOn = 0;
    for (int blk = 0; blk < 40; ++blk) {
        a.render(L.data(), R.data(), 4096); b.render(L2.data(), R2.data(), 4096);
        double l = 0, r = 0, l2 = 0, r2 = 0;
        for (int i = 0; i < 4096; ++i) { l += L[(size_t)i] * L[(size_t)i]; r += R[(size_t)i] * R[(size_t)i]; l2 += L2[(size_t)i] * L2[(size_t)i]; r2 += R2[(size_t)i] * R2[(size_t)i]; }
        if (blk == 0) ratioOff = l / r;
        CHECK(std::fabs(l / r - ratioOff) < 0.02 * ratioOff, "stereo balance moved with roam off");
        ratioOn = std::max(ratioOn, std::fabs(std::log(l2 / r2) - std::log(ratioOff)));
    }
    CHECK(ratioOn > 0.2, "roam does not move the tangents across the stereo field (%.3f)", ratioOn);
    std::printf("roam: stereo balance fixed when off, moving when on\n");
}

// 7. Effect tangents must equal the finite-difference derivative of their effect.
static std::vector<float> runFx(const float* p, const float* freqs, int nf, int n) {
    FxChain fx; fx.prepare(44100.0); fx.setParams(p);
    std::vector<float> L((size_t)n), R((size_t)n);
    for (int i = 0; i < n; ++i) {
        float v = 0; for (int k = 0; k < nf; ++k) v += 0.12f * std::sin(6.2831853f * freqs[k] * (float)i / 44100.0f + (float)k);
        L[(size_t)i] = R[(size_t)i] = v;
    }
    for (int done = 0; done < n; done += 256) { fx.beginBlock(); fx.process(L.data() + done, R.data() + done, std::min(256, n - done)); }
    return L;
}

static void testFxTangents() {
    const int n = 44100;
    float base[P_COUNT]; defaults(base);
    for (int i = 0; i < P_COUNT; ++i) if (kParams[i].kind != kKnob && kParams[i].kind != kChoice) base[i] = 0;
    base[pVolume] = -20.0f; // keeps the output clipper linear

    { // drive: perturb log-gain
        const float f[3] = {110.0f, 277.0f, 523.0f};
        float p[P_COUNT], q[P_COUNT], t[P_COUNT];
        for (int i = 0; i < P_COUNT; ++i) p[i] = q[i] = t[i] = base[i];
        p[pDriveOn] = q[pDriveOn] = t[pDriveOn] = 1; p[pDriveAmt] = t[pDriveAmt] = 0.5f;
        const float eps = 2.0e-3f, gain = 1.0f + 0.25f * 30.0f;
        q[pDriveAmt] = std::sqrt((gain * std::exp(eps) - 1.0f) / 30.0f);
        t[pDriveTan] = 1.0f;
        auto a = runFx(p, f, 3, n), b = runFx(q, f, 3, n), c = runFx(t, f, 3, n);
        std::vector<float> diff((size_t)n), tan((size_t)n);
        for (int i = 0; i < n; ++i) { tan[(size_t)i] = c[(size_t)i] - a[(size_t)i]; diff[(size_t)i] = (b[(size_t)i] - a[(size_t)i]) / eps * kDriveTanScale - tan[(size_t)i]; }
        std::printf("fx tangent drive:  mismatch %.4f  (tangent/effect rms %.2f)\n", rms(diff) / rms(tan), rms(tan) / rms(a));
        CHECK(rms(diff) / rms(tan) < 0.03, "drive tangent mismatch %.4f", rms(diff) / rms(tan));
    }
    { // wobble: perturb depth (the tangent is low-passed at 6 kHz, so test with low tones)
        const float f[2] = {150.0f, 300.0f};
        float p[P_COUNT], q[P_COUNT], t[P_COUNT];
        for (int i = 0; i < P_COUNT; ++i) p[i] = q[i] = t[i] = base[i];
        p[pWobbleOn] = q[pWobbleOn] = t[pWobbleOn] = 1; p[pWobbleDepth] = t[pWobbleDepth] = 0.4f;
        const float eps = 2.0e-3f; q[pWobbleDepth] = 0.4f + eps; t[pWobbleTan] = 1.0f;
        auto a = runFx(p, f, 2, n), b = runFx(q, f, 2, n), c = runFx(t, f, 2, n);
        std::vector<float> diff((size_t)n), tan((size_t)n);
        for (int i = 0; i < n; ++i) { tan[(size_t)i] = c[(size_t)i] - a[(size_t)i]; diff[(size_t)i] = (b[(size_t)i] - a[(size_t)i]) / eps * kWobbleTanScale - tan[(size_t)i]; }
        std::printf("fx tangent wobble: mismatch %.4f  (tangent/effect rms %.2f)\n", rms(diff) / rms(tan), rms(tan) / rms(a));
        CHECK(rms(diff) / rms(tan) < 0.1, "wobble tangent mismatch %.4f", rms(diff) / rms(tan));
    }
    { // reverb size: the network's tangent against a slightly longer decay time
        auto coefs = [](FdnReverb& r, float rt) {
            FdnReverb::Coefs c; const float alpha = 6.9078f / (rt * 44100.0f);
            for (int k = 0; k < FdnReverb::N; ++k) { const float len = (float)r.lineLength(k); c.g[k] = std::exp(-alpha * len); c.seed[k] = alpha * len * c.g[k]; }
            c.damp = 0.5f; c.mod = 6.0f; c.inGain = 1.0f; return c;
        };
        FdnReverb a, b; a.prepare(44100.0f); b.prepare(44100.0f); Rng r; r.s = 5;
        const float eps = 2.0e-3f; const auto ca = coefs(a, 2.0f), cb = coefs(b, 2.0f * std::exp(eps));
        std::vector<float> diff(88200), tan(88200);
        for (int i = 0; i < 88200; ++i) {
            const float x = i < 4000 ? r.next() : 0.0f; float oa[4], ob[4];
            a.process(x, x, ca, oa); b.process(x, x, cb, ob);
            tan[(size_t)i] = oa[2]; diff[(size_t)i] = (ob[0] - oa[0]) / eps - oa[2];
        }
        std::printf("fx tangent size:   mismatch %.4f\n", rms(diff) / rms(tan));
        CHECK(rms(diff) / rms(tan) < 0.02, "reverb size tangent mismatch %.4f", rms(diff) / rms(tan));

        const float f[3] = {220.0f, 330.0f, 495.0f};
        float p[P_COUNT], t[P_COUNT];
        for (int i = 0; i < P_COUNT; ++i) p[i] = t[i] = base[i];
        p[pReverbOn] = t[pReverbOn] = 1; p[pReverbMix] = t[pReverbMix] = 1.0f; p[pReverbSize] = t[pReverbSize] = 0.7f; t[pReverbTan] = 1.0f;
        auto w = runFx(p, f, 3, n * 3), c = runFx(t, f, 3, n * 3);
        std::vector<float> d2(w.size()); for (size_t i = 0; i < w.size(); ++i) d2[i] = c[i] - w[i];
        std::printf("fx tangent size:   tangent/effect rms %.2f\n", rms(d2) / rms(w));
    }
}

// 8. The scope must show a steady picture: two reads taken at different moments should line up.
static void testScope() {
    float p[P_COUNT]; defaults(p);
    p[pDrift] = 0; p[pLfoCutoff] = 0; p[pEnvCutoff] = 0; p[pEnvIndex] = 0; p[pAmpS] = 1; p[pFmRatio] = 1; p[pTCutoff] = 0.8f;
    Synth s; s.prepare(44100.0); s.setParams(p);
    for (int n : {45, 57}) s.noteOn(n, 0.8f); // octaves, so the picture should repeat exactly; lowest note is 110 Hz, about 401 samples
    std::vector<float> L(512), R(512), b1(4096), t1(4096), b2(4096), t2(4096);
    for (int i = 0; i < 200; ++i) s.render(L.data(), R.data(), 512);
    const int n1 = s.readScope(b1.data(), t1.data(), 4096);
    for (int i = 0; i < 37; ++i) s.render(L.data(), R.data(), 301); // an awkward amount later
    const int n2 = s.readScope(b2.data(), t2.data(), 4096);
    CHECK(n1 == n2 && n1 > 1100 && n1 < 1300, "scope span should be about three cycles of the lowest note, got %d and %d", n1, n2);
    double ab = 0, aa = 0, bb = 0, tt = 0;
    for (int i = 0; i < std::min(n1, n2); ++i) { ab += b1[(size_t)i] * b2[(size_t)i]; aa += b1[(size_t)i] * b1[(size_t)i]; bb += b2[(size_t)i] * b2[(size_t)i]; tt += t1[(size_t)i] * t1[(size_t)i]; }
    const double corr = ab / std::sqrt(aa * bb + 1e-20);
    std::printf("scope: %d samples per frame, frame-to-frame match %.3f\n", n1, corr);
    CHECK(corr > 0.9, "scope picture is not steady (match %.3f)", corr);
    CHECK(aa > 1e-3 && tt > 1e-4, "scope traces are empty");
    CHECK(std::fabs(s.tangentPan(2) - 0.5f) < 1e-3f && std::fabs(s.tangentLevel(2) - 0.8f) < 0.05f, "tangent field readout is wrong");
}

// 9. Operators 3 and 4: silent and free when off, in tune, and followed by every tangent on every route.
static double toneAt(const std::vector<float>& x, size_t from, double hz) {
    double re = 0, im = 0, w = 0; const size_t n = x.size() - from;
    for (size_t i = 0; i < n; ++i) { const double h = 0.5 - 0.5 * std::cos(6.283185307 * (double)i / (double)n), a = 6.283185307 * hz * (double)i / 48000.0; re += h * x[from + i] * std::cos(a); im += h * x[from + i] * std::sin(a); w += h; }
    return 2.0 * std::sqrt(re * re + im * im) / w;
}

static void testOperators() {
    float p[P_COUNT]; defaults(p);
    p[pDrift] = 0; p[pTCutoff] = 0; p[pBody] = 0.05f; p[pOscMix] = 0; p[pAmpS] = 1; p[pAmpA] = 0.001f; p[pCutoff] = 16000; p[pReso] = 0; p[pEnvCutoff] = 0;
    { // off means off, whatever the other knobs say
        float q[P_COUNT]; for (int i = 0; i < P_COUNT; ++i) q[i] = p[i];
        q[pOpsRoute] = 2; q[pOp3Level] = 1; q[pOp4Level] = 1; q[pOp4Ratio] = 7;
        CHECK(renderVoice(p, 45, 12000) == renderVoice(q, 45, 12000), "operators 3 and 4 are heard while off");
    }
    { // plain sines: each route puts the tones where it should. A2 is 110 Hz
        float q[P_COUNT]; for (int i = 0; i < P_COUNT; ++i) q[i] = p[i];
        q[pFmIndex] = q[pEnvIndex] = q[pFmFeedback] = 0; q[pOpsOn] = 1; q[pOpsDetune] = 0; q[pOp3Ratio] = 3; q[pOp3Level] = 1; q[pOp3Sustain] = 1; q[pOp4Level] = 0;
        auto pairs = renderVoice(q, 45, 24000);
        CHECK(std::fabs(toneAt(pairs, 6000, 330) / toneAt(pairs, 6000, 110) - 1.0) < 0.1, "pairs: operator 3 is not heard beside operator 1");
        q[pOpsDetune] = 30; auto sharp = renderVoice(q, 45, 48000);
        CHECK(toneAt(sharp, 0, 330 * std::pow(2.0, 30 / 1200.0)) > 4 * toneAt(sharp, 0, 330), "detune does not move operator 3");
        q[pOpsDetune] = 0; q[pOp3Level] = 0.1f;
        for (int route : {(int)rBranch, (int)rFan}) { q[pOpsRoute] = (float)route; auto x = renderVoice(q, 45, 24000); CHECK(toneAt(x, 6000, 440) > 0.1 * toneAt(x, 6000, 110), "route %s: operator 3 does not modulate operator 1", kRouteNames[route]); }
        q[pOpsRoute] = rStack; auto quiet = renderVoice(q, 45, 24000); // operator 2 is not feeding 1, so nothing above it can be heard
        CHECK(toneAt(quiet, 6000, 440) < 0.01 * toneAt(quiet, 6000, 110), "stack: operator 3 got past operator 2");
        q[pFmIndex] = 1; q[pOp3Level] = 0; auto two = renderVoice(q, 45, 24000); q[pOp3Level] = 0.2f; auto three = renderVoice(q, 45, 24000); q[pOp4Level] = 0.2f; auto four = renderVoice(q, 45, 24000);
        CHECK(two != three && three != four, "stack: an operator has no effect");
    }
    for (int route = 0; route < 4; ++route) for (int j = 0; j < NT; ++j) { // the tangents again, with four operators running
        float a[P_COUNT]; for (int i = 0; i < P_COUNT; ++i) a[i] = p[i];
        a[pBody] = 0.03f; a[pOscMix] = 0.4f; a[pFmFeedback] = 0.6f; a[pReso] = 0.6f; a[pCutoff] = 1800; a[pOpsOn] = 1; a[pOpsRoute] = (float)route; a[pOp3Level] = 0.25f; a[pOp4Level] = 0.2f; a[pOp4Ratio] = 2;
        float b[P_COUNT], t[P_COUNT]; for (int i = 0; i < P_COUNT; ++i) b[i] = t[i] = a[i];
        const float eps = 2.0e-3f;
        if (j == 0) b[pFmIndex] += eps;
        if (j == 1) b[pFmFeedback] += eps;
        if (j == 2) b[pCutoff] *= std::exp(eps);
        if (j == 3) { const float k = 2.0f - 1.95f * a[pReso]; b[pReso] = (2.0f - k * std::exp(-eps)) / 1.95f; }
        if (j == 4) b[pOscMix] += eps;
        t[pBody] = 0; t[pTIndex + j] = 0.03f;
        const auto x = renderVoice(a, 45, 24000), y = renderVoice(b, 45, 24000), tan = renderVoice(t, 45, 24000);
        std::vector<float> diff(x.size()); for (size_t i = 0; i < x.size(); ++i) diff[i] = (y[i] - x[i]) / eps * kTangentScale[j] - tan[i];
        const double err = rms(diff) / (rms(tan) + 1e-12);
        CHECK(err < 0.03, "route %s, tangent %d: mismatch %.4f", kRouteNames[route], j, err);
    }
    std::printf("operators: four routes, in tune, tangents follow\n");
}

int main() {
    testOperators();
    testScope();
    testFxTangents();
    testPatches();
    testShimmerAndFreeze();
    testTangents(); testStability(); testSilence(); testSpeed();
    std::printf(failures ? "\n%d FAILURES\n" : "\nall core tests passed\n", failures);
    return failures ? 1 : 0;
}
