#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Fx.h"
#include "Params.h"
#include "Presets.h"
#include "Synth.h"
#include <array>
#include <atomic>

class DarkCreaturesProcessor : public juce::AudioProcessor, private juce::Timer {
public:
    DarkCreaturesProcessor();
    ~DarkCreaturesProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Dark Creatures"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 60.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Init"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // MIDI learn. Safe to call from the message thread.
    void beginLearn(int param) { learnParam.store(param); }
    void cancelLearn() { learnParam.store(-1); }
    int learningParam() const { return learnParam.load(); }
    int ccForParam(int param) const;
    void forgetParam(int param);
    void resetMidiMap();

    // Patches. Message thread only. MIDI Program Change selects a factory patch.
    void loadFactoryPatch(int index);
    void stepPatch(int delta);
    bool savePatchFile(const juce::File&);
    bool loadPatchFile(const juce::File&);
    static juce::File userPatchFolder();
    juce::String patchName() const { return currentPatchName; }
    int factoryIndex() const { return currentFactory; }

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<bool> darkTheme{true};
    std::atomic<int> voicesActive{0};
    const darkcreatures::Synth& engine() const { return synth; } // display taps only

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void handleMidi(const juce::MidiMessage&);
    void timerCallback() override;

    std::array<std::atomic<float>*, darkcreatures::P_COUNT> raw{};
    std::array<juce::RangedAudioParameter*, darkcreatures::P_COUNT> params{};
    darkcreatures::Synth synth;
    darkcreatures::FxChain fx;

    // CC number -> parameter index (-1 = unmapped)
    std::array<std::atomic<int>, 128> ccMap;
    std::atomic<int> learnParam{-1};

    juce::String currentPatchName{"Init"};
    int currentFactory = 0; // -1 when a user patch is loaded
    static constexpr int kProgramChange = -100; // queue marker: param = kProgramChange - program

    // CC moves travel from the audio thread to the message thread through this queue.
    static constexpr int kQueue = 1024;
    juce::AbstractFifo fifo{kQueue};
    std::array<int, kQueue> queueParam{};
    std::array<float, kQueue> queueValue{};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DarkCreaturesProcessor)
};
