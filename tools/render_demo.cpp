// Offline demo: plays a short lo-fi progression through the real engine and writes a WAV.
// Usage: darkcreatures_render_demo out.wav
#include "Fx.h"
#include "Synth.h"
#include <cstdio>
#include <vector>
using namespace darkcreatures;

int main(int argc, char** argv) {
    const char* path = argc > 1 ? argv[1] : "dark-creatures-demo.wav";
    const int sr = 44100; const double bpm = 78.0, beat = 60.0 / bpm;
    float p[P_COUNT]; for (int i = 0; i < P_COUNT; ++i) p[i] = kParams[i].def;
    p[pNoiseOn] = 1; p[pDelayOn] = 1; p[pPumpOn] = 1; p[pPumpDepth] = 0.35f; p[pChorusOn] = 1;

    const int chords[4][4] = {{53, 57, 60, 64}, {52, 55, 59, 62}, {50, 53, 57, 60}, {48, 52, 55, 59}}; // Fmaj7 Em7 Dm7 Cmaj7
    Synth s; FxChain fx; s.prepare(sr); fx.prepare(sr);
    const int bars = 8, block = 64, total = (int)((bars * 4 + 3) * beat * sr);
    std::vector<float> L((size_t)total), R((size_t)total);
    int lastChord = -1;
    for (int pos = 0; pos + block <= total; pos += block) {
        const double beats = (double)pos / sr / beat;
        const int bar = (int)(beats / 4.0);
        const double inBar = beats - bar * 4.0;
        // bars 1-2: body only. Then bring in the tangents one at a time.
        p[pTCutoff] = bar < 2 ? 0.0f : 0.9f;
        p[pTIndex] = bar >= 4 ? 0.8f : 0.0f;
        p[pTReso] = bar >= 6 ? 1.2f : 0.0f;
        p[pBody] = bar >= 6 ? 0.35f : 1.0f;
        if (bar < bars && bar != lastChord && inBar < 0.1) { for (int n : chords[bar % 4]) s.noteOn(n, 0.75f); lastChord = bar; }
        if (bar < bars && inBar > 3.4 && lastChord == bar) { s.allNotesOff(); lastChord = -2 - bar; }
        s.setParams(p); fx.setParams(p);
        Transport tr; tr.bpm = bpm; tr.ppq = beats; tr.playing = true; fx.setTransport(tr);
        s.render(&L[(size_t)pos], &R[(size_t)pos], block); fx.beginBlock(); fx.process(&L[(size_t)pos], &R[(size_t)pos], block);
    }
    FILE* f = std::fopen(path, "wb"); if (!f) return 1;
    const uint32_t bytes = (uint32_t)total * 4, rate = (uint32_t)sr, byteRate = rate * 4, riff = 36 + bytes, fmtLen = 16;
    const uint16_t pcm = 1, chn = 2, align = 4, bits = 16;
    std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f); std::fwrite(&fmtLen, 4, 1, f);
    std::fwrite(&pcm, 2, 1, f); std::fwrite(&chn, 2, 1, f); std::fwrite(&rate, 4, 1, f); std::fwrite(&byteRate, 4, 1, f);
    std::fwrite(&align, 2, 1, f); std::fwrite(&bits, 2, 1, f); std::fwrite("data", 1, 4, f); std::fwrite(&bytes, 4, 1, f);
    float peak = 0;
    for (int i = 0; i < total; ++i) {
        const int16_t l = (int16_t)(L[(size_t)i] * 32000.0f), r = (int16_t)(R[(size_t)i] * 32000.0f);
        peak = std::max(peak, std::max(std::fabs(L[(size_t)i]), std::fabs(R[(size_t)i])));
        std::fwrite(&l, 2, 1, f); std::fwrite(&r, 2, 1, f);
    }
    std::fclose(f);
    std::printf("wrote %s: %.1f s, peak %.2f\n", path, (double)total / sr, peak);
    return 0;
}
