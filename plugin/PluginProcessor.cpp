#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace dusky;

juce::AudioProcessorValueTreeState::ParameterLayout DuskyProcessor::createLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (int i = 0; i < P_COUNT; ++i) {
        const auto& d = kParams[i];
        const juce::ParameterID pid{d.id, 1};
        switch (d.kind) {
            case kToggle:
                layout.add(std::make_unique<juce::AudioParameterBool>(pid, d.name, d.def > 0.5f));
                break;
            case kChoice:
                layout.add(std::make_unique<juce::AudioParameterChoice>(
                    pid, d.name, juce::StringArray{kPumpDivNames[0], kPumpDivNames[1], kPumpDivNames[2]}, (int)d.def));
                break;
            case kKnob: {
                juce::NormalisableRange<float> range(d.min, d.max);
                if (d.mid > 0.0f) range.setSkewForCentre(d.mid);
                layout.add(std::make_unique<juce::AudioParameterFloat>(
                    pid, d.name, range, d.def, juce::AudioParameterFloatAttributes().withLabel(d.unit)));
                break;
            }
        }
    }
    return layout;
}

DuskyProcessor::DuskyProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "DUSKY", createLayout()) {
    for (int i = 0; i < P_COUNT; ++i) {
        raw[(size_t)i] = apvts.getRawParameterValue(kParams[i].id);
        params[(size_t)i] = apvts.getParameter(kParams[i].id);
    }
    resetMidiMap();
    startTimerHz(60);
}

DuskyProcessor::~DuskyProcessor() { stopTimer(); }

void DuskyProcessor::resetMidiMap() {
    for (auto& c : ccMap) c.store(-1);
    for (int i = 0; i < P_COUNT; ++i)
        if (kParams[i].cc >= 0) ccMap[(size_t)kParams[i].cc].store(i);
}

int DuskyProcessor::ccForParam(int param) const {
    for (int cc = 0; cc < 128; ++cc)
        if (ccMap[(size_t)cc].load() == param) return cc;
    return -1;
}

void DuskyProcessor::forgetParam(int param) {
    for (auto& c : ccMap)
        if (c.load() == param) c.store(-1);
}

void DuskyProcessor::prepareToPlay(double sampleRate, int) {
    synth.prepare(sampleRate);
    fx.prepare(sampleRate);
}

bool DuskyProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void DuskyProcessor::handleMidi(const juce::MidiMessage& m) {
    if (m.isNoteOn()) synth.noteOn(m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff()) synth.noteOff(m.getNoteNumber());
    else if (m.isPitchWheel()) synth.pitchBend(((float)m.getPitchWheelValue() - 8192.0f) / 8192.0f * 2.0f);
    else if (m.isAllNotesOff() || m.isAllSoundOff()) synth.allNotesOff();
    else if (m.isController()) {
        const int cc = m.getControllerNumber();
        if (cc == 64) { synth.sustain(m.getControllerValue() >= 64); return; }
        if (cc < 0 || cc > 119) return; // 120+ are channel mode messages

        const int learning = learnParam.load();
        if (learning >= 0) {
            for (auto& c : ccMap) if (c.load() == learning) c.store(-1);
            ccMap[(size_t)cc].store(learning);
            learnParam.store(-1);
        }
        const int target = ccMap[(size_t)cc].load();
        if (target < 0) return;

        const auto scope = fifo.write(1);
        if (scope.blockSize1 > 0) {
            queueParam[(size_t)scope.startIndex1] = target;
            queueValue[(size_t)scope.startIndex1] = (float)m.getControllerValue() / 127.0f;
        }
    }
}

void DuskyProcessor::timerCallback() {
    // Apply queued CC moves as ordinary parameter changes, so the host and the editor both see them.
    const auto scope = fifo.read(fifo.getNumReady());
    auto apply = [this](int start, int count) {
        for (int i = start; i < start + count; ++i) {
            const int p = queueParam[(size_t)i];
            if (p < 0 || p >= P_COUNT) continue;
            float v = queueValue[(size_t)i];
            if (kParams[p].kind == kToggle) v = v >= 0.5f ? 1.0f : 0.0f;
            params[(size_t)p]->setValueNotifyingHost(v);
        }
    };
    apply(scope.startIndex1, scope.blockSize1);
    apply(scope.startIndex2, scope.blockSize2);
}

void DuskyProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n == 0) { buffer.clear(); return; }

    float p[P_COUNT];
    for (int i = 0; i < P_COUNT; ++i) p[i] = raw[(size_t)i]->load();
    synth.setParams(p);
    fx.setParams(p);

    Transport tr;
    if (auto* head = getPlayHead())
        if (const auto pos = head->getPosition()) {
            if (const auto bpm = pos->getBpm()) tr.bpm = *bpm;
            if (const auto ppq = pos->getPpqPosition()) tr.ppq = *ppq;
            tr.playing = pos->getIsPlaying();
        }
    fx.setTransport(tr);

    float* L = buffer.getWritePointer(0);
    float* R = buffer.getWritePointer(1);
    int cursor = 0;
    for (const auto meta : midi) {
        const int at = juce::jlimit(0, n, meta.samplePosition);
        if (at > cursor) { synth.render(L + cursor, R + cursor, at - cursor); cursor = at; }
        handleMidi(meta.getMessage());
    }
    if (n > cursor) synth.render(L + cursor, R + cursor, n - cursor);
    for (int ch = 2; ch < buffer.getNumChannels(); ++ch) buffer.clear(ch, 0, n);

    fx.beginBlock();
    fx.process(L, R, n);
    voicesActive.store(synth.activeVoices());
}

void DuskyProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState();
    state.setProperty("darkTheme", darkTheme.load(), nullptr);
    juce::ValueTree map("MIDIMAP");
    for (int cc = 0; cc < 128; ++cc) {
        const int p = ccMap[(size_t)cc].load();
        if (p >= 0) map.setProperty("cc" + juce::String(cc), kParams[p].id, nullptr);
    }
    state.removeChild(state.getChildWithName("MIDIMAP"), nullptr);
    state.appendChild(map, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destData);
}

void DuskyProcessor::setStateInformation(const void* data, int sizeInBytes) {
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr || !xml->hasTagName(apvts.state.getType())) return;
    auto state = juce::ValueTree::fromXml(*xml);
    darkTheme.store((bool)state.getProperty("darkTheme", true));
    const auto map = state.getChildWithName("MIDIMAP");
    if (map.isValid()) {
        for (auto& c : ccMap) c.store(-1);
        for (int cc = 0; cc < 128; ++cc) {
            const auto id = map.getProperty("cc" + juce::String(cc)).toString();
            if (id.isEmpty()) continue;
            for (int i = 0; i < P_COUNT; ++i)
                if (id == kParams[i].id) ccMap[(size_t)cc].store(i);
        }
    }
    apvts.replaceState(state);
}

juce::AudioProcessorEditor* DuskyProcessor::createEditor() { return new DuskyEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DuskyProcessor(); }
