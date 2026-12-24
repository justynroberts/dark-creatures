// Renders every factory patch and prints "name<TAB>peak<TAB>rms". Used by make_presets.py --calibrate.
#include "Fx.h"
#include "Presets.h"
#include "Synth.h"
#include <cstdio>
#include <cstring>
#include <vector>
using namespace darkcreatures;

int main() {
    for (const auto& pr : kPresets) {
        float p[P_COUNT]; for (int i = 0; i < P_COUNT; ++i) p[i] = kParams[i].def;
        for (const auto& v : pr.values) p[v.param] = v.value;
        Synth s; FxChain fx; s.prepare(44100.0); fx.prepare(44100.0); s.setParams(p); fx.setParams(p);
        const bool bass = !std::strcmp(pr.category, "Bass"), lead = !std::strcmp(pr.category, "Leads");
        if (bass) s.noteOn(36, 0.8f); else if (lead) s.noteOn(72, 0.8f); else for (int n : {48, 55, 60, 64}) s.noteOn(n, 0.8f);
        const bool slow = !std::strcmp(pr.category, "Soundscapes"); // long attacks: measure once the sound has arrived
        const int block = 256, hold = 44100 * (slow ? 14 : 3) / block, from = slow ? 44100 * 9 / block : 0, total = hold + 44100 * (slow ? 6 : 2) / block;
        std::vector<float> L(block), R(block); double sum = 0; float peak = 0; long count = 0; bool bad = false;
        for (int b = 0; b < total; ++b) {
            if (b == hold) s.allNotesOff();
            s.render(L.data(), R.data(), block); fx.beginBlock(); fx.process(L.data(), R.data(), block);
            for (int i = 0; i < block; ++i) {
                if (!std::isfinite(L[i]) || !std::isfinite(R[i])) bad = true;
                peak = std::max(peak, std::max(std::fabs(L[i]), std::fabs(R[i])));
                if (b >= from && b < hold) { sum += 0.5 * ((double)L[i] * L[i] + (double)R[i] * R[i]); ++count; }
            }
        }
        std::printf("%s\t%.4f\t%.5f\n", pr.name, bad ? 99.0f : peak, std::sqrt(sum / (double)count));
    }
    return 0;
}
