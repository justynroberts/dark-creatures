// Offline patch tour: plays a short phrase through a selection of factory patches and writes one WAV.
// Usage: darkcreatures_render_tour out.wav [--long] [patch name ...]   (no names = a default selection)
// --ab plays each patch twice: first with the blend, drive, wobble and reverb-size tangents at zero, then as designed.
// --long holds one wide chord for 16 s and lets it ring for 8 s more, for slow soundscape patches.
#include "Fx.h"
#include "Presets.h"
#include "Synth.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using namespace darkcreatures;

int main(int argc, char** argv) {
    const char* path = argc > 1 ? argv[1] : "dark-creatures-patch-tour.wav";
    std::vector<std::string> names;
    bool longMode = false, ab = false;
    for (int i = 2; i < argc; ++i) { if (!std::strcmp(argv[i], "--long")) longMode = true; else if (!std::strcmp(argv[i], "--ab")) ab = true; else names.push_back(argv[i]); }
    if (names.empty()) names = {"Dust Keys", "Attic Piano", "Glass Tangent", "Dusk Pad", "Tangent Choir", "Tape Bass",
                                "Rubber Tangent", "Cassette Lead", "Kalimba Tape", "Pluck Tangent", "Broken Radio", "Ghost Signal"};
    const int sr = 44100, block = 64, slot = sr * (longMode ? 24 : 4);
    std::vector<int16_t> out;
    for (const auto& name : names) for (int pass = ab ? 0 : 1; pass < 2; ++pass) {
        const Preset* pr = nullptr;
        for (const auto& c : kPresets) if (name == c.name) pr = &c;
        if (!pr) { std::printf("unknown patch: %s\n", name.c_str()); return 1; }
        float p[P_COUNT]; for (int i = 0; i < P_COUNT; ++i) p[i] = kParams[i].def;
        for (const auto& v : pr->values) p[v.param] = v.value;
        if (pass == 0) p[pTBlend] = p[pDriveTan] = p[pWobbleTan] = p[pReverbTan] = 0.0f;
        Synth s; FxChain fx; s.prepare(sr); fx.prepare(sr); s.setParams(p); fx.setParams(p);
        const bool bass = !std::strcmp(pr->category, "Bass"), mono = bass || !std::strcmp(pr->category, "Leads");
        const bool pluck = !std::strcmp(pr->category, "Plucks") || !std::strcmp(pr->category, "Keys");
        const int line[8] = {0, 3, 7, 10, 12, 10, 7, 3}, chordA[4] = {53, 57, 60, 64}, chordB[4] = {50, 53, 57, 60};
        float L[block], R[block];
        for (int pos = 0; pos < slot; pos += block) {
            const int step = pos / (sr / 4), prev = (pos - block) / (sr / 4);
            if (longMode) {
                if (pos == 0) for (int n : {41, 53, 57, 60, 64}) s.noteOn(n, 0.7f);
                if (pos / block == sr * 16 / block) s.allNotesOff();
            } else if (pos == 0 || step != prev) {
                if (mono && step < 11) { s.allNotesOff(); s.noteOn((bass ? 33 : 69) + line[step % 8], 0.8f); }
                else if (pluck && step < 11) { s.noteOn((step < 6 ? chordA : chordB)[step % 4] + (step % 8 >= 4 ? 12 : 0), 0.75f); if (step > 1) s.noteOff((step < 8 ? chordA : chordB)[(step - 2) % 4]); }
                else if (!mono && !pluck && (step == 0 || step == 6)) { s.allNotesOff(); for (int n : (step == 0 ? chordA : chordB)) s.noteOn(n, 0.75f); }
                if (step == 11) s.allNotesOff();
            }
            Transport tr; tr.bpm = 120; tr.ppq = (double)pos / sr * 2.0; tr.playing = true; fx.setTransport(tr);
            s.render(L, R, block); fx.beginBlock(); fx.process(L, R, block);
            const float fade = pos > slot - sr / 10 ? (float)(slot - pos) / (float)(sr / 10) : 1.0f;
            for (int i = 0; i < block; ++i) { out.push_back((int16_t)(L[i] * fade * 32000.0f)); out.push_back((int16_t)(R[i] * fade * 32000.0f)); }
        }
        std::printf("%s%s\n", pr->name, ab ? (pass == 0 ? " (new tangents off)" : " (as designed)") : "");
    }
    FILE* f = std::fopen(path, "wb"); if (!f) return 1;
    const uint32_t bytes = (uint32_t)out.size() * 2, rate = (uint32_t)sr, byteRate = rate * 4, riff = 36 + bytes, fmtLen = 16;
    const uint16_t pcm = 1, chn = 2, align = 4, bits = 16;
    std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f); std::fwrite(&fmtLen, 4, 1, f);
    std::fwrite(&pcm, 2, 1, f); std::fwrite(&chn, 2, 1, f); std::fwrite(&rate, 4, 1, f); std::fwrite(&byteRate, 4, 1, f);
    std::fwrite(&align, 2, 1, f); std::fwrite(&bits, 2, 1, f); std::fwrite("data", 1, 4, f); std::fwrite(&bytes, 4, 1, f);
    std::fwrite(out.data(), 2, out.size(), f); std::fclose(f);
    return 0;
}
