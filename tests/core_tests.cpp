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
    const char* names[NT] = {"index", "feedback", "cutoff", "resonance"};
    for (int note : {40, 57, 72}) for (int j = 0; j < NT; ++j) {
        float p[P_COUNT]; defaults(p);
        p[pDrift] = 0; p[pBody] = lvl; p[pTCutoff] = 0; p[pOscMix] = 0.4f; p[pFmFeedback] = 0.6f; p[pReso] = 0.6f;
        float q[P_COUNT]; for (int i = 0; i < P_COUNT; ++i) q[i] = p[i];
        const float eps = 2.0e-3f;
        if (j == 0) q[pFmIndex] += eps;
        if (j == 1) q[pFmFeedback] += eps;
        if (j == 2) q[pCutoff] *= std::exp(eps);
        if (j == 3) { const float k = 2.0f - 1.95f * p[pReso]; q[pReso] = (2.0f - k * std::exp(-eps)) / 1.95f; }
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
            p[i] = kParams[i].kind == kToggle ? (u > 0.4f ? 1.0f : 0.0f) : kParams[i].min + u * (kParams[i].max - kParams[i].min);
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
    for (int i = 0; i < P_COUNT; ++i) if (kParams[i].kind == kToggle) p[i] = 0;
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
        const int blocks = 44100 * 3 / 256;
        for (int b = 0; b < blocks; ++b) {
            s.render(L.data(), R.data(), 256); fx.beginBlock(); fx.process(L.data(), R.data(), 256);
            for (int i = 0; i < 256; ++i) {
                finite = finite && std::isfinite(L[(size_t)i]) && std::isfinite(R[(size_t)i]);
                peak = std::max(peak, std::max(std::fabs(L[(size_t)i]), std::fabs(R[(size_t)i])));
                sum += 0.5 * ((double)L[(size_t)i] * L[(size_t)i] + (double)R[(size_t)i] * R[(size_t)i]);
            }
        }
        const double level = std::sqrt(sum / (blocks * 256.0));
        CHECK(finite && peak <= 0.95f && level > 0.05 && level < 0.16, "patch %s: peak %.2f rms %.3f", pr.name, peak, level);
    }
    std::printf("patches: %d factory patches render at a matched level\n", (int)kPresets.size());
}

int main() {
    testPatches();
    testTangents(); testStability(); testSilence(); testSpeed();
    std::printf(failures ? "\n%d FAILURES\n" : "\nall core tests passed\n", failures);
    return failures ? 1 : 0;
}
