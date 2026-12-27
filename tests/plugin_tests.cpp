// Drives the real DarkCreaturesProcessor without a DAW: notes, CC control, MIDI learn, state round trip.
#include "PluginProcessor.h"
#include "pump.h"
#include <cstdio>

using namespace darkcreatures;

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { ++failures; std::printf("FAIL: %s\n", msg); } else std::printf("ok:   %s\n", msg); } while (0)

static float run(DarkCreaturesProcessor& p, juce::MidiBuffer& midi, int blocks = 20) {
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

static float value(DarkCreaturesProcessor& p, int param) { return p.apvts.getRawParameterValue(kParams[param].id)->load(); }

int main() {
    juce::ScopedJuceInitialiser_GUI init;
    auto proc = std::make_unique<DarkCreaturesProcessor>();
    proc->setPlayConfigDetails(0, 2, 48000.0, 512);
    proc->prepareToPlay(48000.0, 512);

    juce::MidiBuffer midi;
    CHECK(run(*proc, midi) < 1.0e-4f, "silent with no notes (noise is off by default)");
    midi.addEvent(juce::MidiMessage::programChange(1, 9), 0);                  // MIDI Program Change picks factory patch 9
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.8f), 10);
    CHECK(run(*proc, midi) > 1.0e-3f, "a MIDI note produces sound");

    midi.addEvent(juce::MidiMessage::controllerEvent(1, 74, 0), 0);            // factory map: CC74 -> cutoff
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 7, 127), 6);           // factory map: CC7 -> volume
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 66, 127), 7);          // factory map: CC66 -> reverb freeze
    run(*proc, midi, 2);
    proc->beginLearn(pReverbMix);                                              // learn takes the next CC that arrives
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 20, 127), 5);
    run(*proc, midi, 2);

    // CC changes are applied on the message thread: let it run briefly, then finish the checks.
    std::atomic<bool> done{false};
    juce::Timer::callAfterDelay(300, [&proc, &done] {
        CHECK(value(*proc, pCutoff) < 41.0f, "CC 74 moved the cutoff to its minimum");
        CHECK(value(*proc, pVolume) > 5.9f, "CC 7 moved the volume to its maximum");
        CHECK(value(*proc, pReverbFreeze) > 0.5f, "CC 66 switched reverb freeze on");
        CHECK(proc->learningParam() == -1 && proc->ccForParam(pReverbMix) == 20, "MIDI learn bound CC 20 to reverb mix");
        CHECK(value(*proc, pReverbMix) > 0.99f, "the learned CC drives reverb mix");
        CHECK(proc->patchName() == kPresets[9].name, "MIDI Program Change loaded the matching factory patch");
        proc->loadFactoryPatch(12);
        CHECK(proc->patchName() == kPresets[12].name && proc->factoryIndex() == 12, "factory patch loads by index");
        float expected = kParams[pOscMix].def;
        for (const auto& pv : kPresets[12].values) if (pv.param == pOscMix) expected = pv.value;
        CHECK(std::abs(value(*proc, pOscMix) - expected) < 1.0e-3f, "factory patch sets its parameter values");
        proc->stepPatch(1);
        CHECK(proc->factoryIndex() == 13, "next patch steps forward");
        const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("darkcreatures-test.dcpatch");
        CHECK(proc->savePatchFile(file) && proc->factoryIndex() == -1, "a patch saves to a file");
        const float savedMix = value(*proc, pOscMix);
        proc->loadFactoryPatch(0);
        CHECK(proc->loadPatchFile(file) && std::abs(value(*proc, pOscMix) - savedMix) < 1.0e-3f, "a saved patch loads back");
        file.deleteFile();
        proc->forgetParam(pVolume);
        CHECK(proc->ccForParam(pVolume) == -1, "forget removes a mapping");

        juce::MemoryBlock state;
        proc->getStateInformation(state);
        DarkCreaturesProcessor other;
        other.setStateInformation(state.getData(), (int)state.getSize());
        CHECK(other.ccForParam(pReverbMix) == 20 && other.ccForParam(pVolume) == -1 && other.ccForParam(pCutoff) == 74, "MIDI map survives save and reload");
        CHECK(std::abs(value(other, pOscMix) - savedMix) < 1.0e-3f && other.patchName() == proc->patchName(), "parameter values and patch name survive save and reload");

        // a project saved before operators 3 and 4 existed
        proc->loadFactoryPatch(12);
        proc->getStateInformation(state);
        auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), (int)state.getSize());
        std::vector<juce::XmlElement*> gone;
        for (auto* e : xml->getChildIterator())
            for (int i = pOpsOn; i < P_COUNT; ++i) if (e->getStringAttribute("id") == kParams[i].id) gone.push_back(e);
        CHECK((int)gone.size() == P_COUNT - pOpsOn, "the operator settings are saved with the project");
        for (auto* e : gone) xml->removeChildElement(e, true);
        juce::MemoryBlock old;
        juce::AudioProcessor::copyXmlToBinary(*xml, old);
        DarkCreaturesProcessor reopened;
        int solid = 0;
        while (juce::String(kPresets[(size_t)solid].name) != "Solid Ground") ++solid;
        reopened.loadFactoryPatch(solid);
        CHECK(value(reopened, pOpsOn) > 0.5f && std::abs(value(reopened, pOp3Ratio) - 0.5f) < 1.0e-3f && std::abs(value(reopened, pOp4Ratio) - 1.5f) < 1.0e-3f, "a four-operator patch switches them on");
        reopened.setStateInformation(old.getData(), (int)old.getSize());
        CHECK(value(reopened, pOpsOn) < 0.5f && std::abs(value(reopened, pOscMix) - value(*proc, pOscMix)) < 1.0e-3f, "an older project opens with them off");
        reopened.loadFactoryPatch(solid);
        reopened.loadFactoryPatch(0);
        CHECK(value(reopened, pOpsOn) < 0.5f, "a two-operator patch switches them off again");
        done = true;
#if !JUCE_MAC
        juce::MessageManager::getInstance()->stopDispatchLoop();
#endif
    });
    CHECK(pumpUntil(done, 20000), "the checks that wait for the message thread ran");
    proc.reset();
    std::printf(failures ? "\n%d FAILURES\n" : "\nall plugin tests passed\n", failures);
    return failures ? 1 : 0;
}
