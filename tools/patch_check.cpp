// Renders every factory patch and prints "name<TAB>peak<TAB>rms". Used by make_presets.py --calibrate.
#include "Fx.h"
#include "Presets.h"
#include "Synth.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
using namespace darkcreatures;

int main() {
    std::vector<std::string> lines(kPresets.size());
    std::atomic<size_t> next{0};
    auto work = [&] { for (size_t at; (at = next++) < kPresets.size();) {
        const auto& pr = kPresets[at];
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
        char line[128]; std::snprintf(line, sizeof line, "%s\t%.4f\t%.5f\n", pr.name, bad ? 99.0f : peak, std::sqrt(sum / (double)count));
        lines[at] = line;
    } };
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < std::clamp(std::thread::hardware_concurrency(), 2u, 8u) - 1; ++t) pool.emplace_back(work);
    for (auto& t : pool) t.join();
    for (const auto& l : lines) std::fputs(l.c_str(), stdout);
    return 0;
}
