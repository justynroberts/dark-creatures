// Drives the real DuskyProcessor without a DAW: notes, CC control, MIDI learn, state round trip.
#include "PluginProcessor.h"
#include <cstdio>

using namespace dusky;

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { ++failures; std::printf("FAIL: %s\n", msg); } else std::printf("ok:   %s\n", msg); } while (0)

static float run(DuskyProcessor& p, juce::MidiBuffer& midi, int blocks = 20) {
    juce::AudioBuffer<float> buf(2, 512);
    double sum = 0;
    for (int b = 0; b < blocks; ++b) {
        buf.clear();
        p.processBlock(buf, midi);
        midi.clear();
        sum += buf.getRMSLevel(0, 0, 512) + buf.getRMSLevel(1, 0, 512);
    }
    return (float)(sum / blocks);
}

static float value(DuskyProcessor& p, int param) { return p.apvts.getRawParameterValue(kParams[param].id)->load(); }

int main() {
    juce::ScopedJuceInitialiser_GUI init;
    auto proc = std::make_unique<DuskyProcessor>();
    proc->setPlayConfigDetails(0, 2, 48000.0, 512);
    proc->prepareToPlay(48000.0, 512);

    juce::MidiBuffer midi;
    CHECK(run(*proc, midi) < 1.0e-4f, "silent with no notes (noise is off by default)");
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.8f), 10);
    CHECK(run(*proc, midi) > 1.0e-3f, "a MIDI note produces sound");

    midi.addEvent(juce::MidiMessage::controllerEvent(1, 74, 0), 0);            // factory map: CC74 -> cutoff
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 7, 127), 6);           // factory map: CC7 -> volume
    run(*proc, midi, 2);
    proc->beginLearn(pReverbMix);                                              // learn takes the next CC that arrives
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 20, 127), 5);
    run(*proc, midi, 2);

    // CC changes are applied on the message thread: let it run briefly, then finish the checks.
    juce::Timer::callAfterDelay(300, [&proc] {
        CHECK(value(*proc, pCutoff) < 41.0f, "CC 74 moved the cutoff to its minimum");
        CHECK(value(*proc, pVolume) > 5.9f, "CC 7 moved the volume to its maximum");
        CHECK(proc->learningParam() == -1 && proc->ccForParam(pReverbMix) == 20, "MIDI learn bound CC 20 to reverb mix");
        CHECK(value(*proc, pReverbMix) > 0.99f, "the learned CC drives reverb mix");
        proc->forgetParam(pVolume);
        CHECK(proc->ccForParam(pVolume) == -1, "forget removes a mapping");

        juce::MemoryBlock state;
        proc->getStateInformation(state);
        DuskyProcessor other;
        other.setStateInformation(state.getData(), (int)state.getSize());
        CHECK(other.ccForParam(pReverbMix) == 20 && other.ccForParam(pVolume) == -1 && other.ccForParam(pCutoff) == 74, "MIDI map survives save and reload");
        CHECK(value(other, pCutoff) < 41.0f && value(other, pReverbMix) > 0.99f, "parameter values survive save and reload");
        juce::MessageManager::getInstance()->stopDispatchLoop();
    });
    juce::MessageManager::getInstance()->runDispatchLoop();
    proc.reset();
    std::printf(failures ? "\n%d FAILURES\n" : "\nall plugin tests passed\n", failures);
    return failures ? 1 : 0;
}
