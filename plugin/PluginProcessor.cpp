#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace darkcreatures;

juce::AudioProcessorValueTreeState::ParameterLayout DarkCreaturesProcessor::createLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (int i = 0; i < P_COUNT; ++i) {
        const auto& d = kParams[i];
        const juce::ParameterID pid{d.id, i >= pOpsOn ? 2 : 1}; // the version a parameter arrived in, which Audio Units order by
        switch (d.kind) {
            case kToggle:
            case kSwitch:
                layout.add(std::make_unique<juce::AudioParameterBool>(pid, d.name, d.def > 0.5f));
                break;
            case kChoice:
                layout.add(std::make_unique<juce::AudioParameterChoice>(
                    pid, d.name, juce::StringArray(choiceNames(i), (int)d.max + 1), (int)d.def));
                break;
            case kKnob: {
                juce::NormalisableRange<float> range(d.min, d.max, d.step);
                if (d.mid > 0.0f) range.setSkewForCentre(d.mid);
                layout.add(std::make_unique<juce::AudioParameterFloat>(
                    pid, d.name, range, d.def, juce::AudioParameterFloatAttributes().withLabel(d.unit)));
                break;
            }
        }
    }
    return layout;
}

DarkCreaturesProcessor::DarkCreaturesProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "DARKCREATURES", createLayout()) {
    for (int i = 0; i < P_COUNT; ++i) {
        raw[(size_t)i] = apvts.getRawParameterValue(kParams[i].id);
        params[(size_t)i] = apvts.getParameter(kParams[i].id);
    }
    resetMidiMap();
    startTimerHz(60);
}

DarkCreaturesProcessor::~DarkCreaturesProcessor() { stopTimer(); }

void DarkCreaturesProcessor::resetMidiMap() {
    for (auto& c : ccMap) c.store(-1);
    for (int i = 0; i < P_COUNT; ++i)
        if (kParams[i].cc >= 0) ccMap[(size_t)kParams[i].cc].store(i);
}

int DarkCreaturesProcessor::ccForParam(int param) const {
    for (int cc = 0; cc < 128; ++cc)
        if (ccMap[(size_t)cc].load() == param) return cc;
    return -1;
}

void DarkCreaturesProcessor::forgetParam(int param) {
    for (auto& c : ccMap)
        if (c.load() == param) c.store(-1);
}

void DarkCreaturesProcessor::prepareToPlay(double sampleRate, int) {
    synth.prepare(sampleRate);
    fx.prepare(sampleRate);
}

bool DarkCreaturesProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void DarkCreaturesProcessor::handleMidi(const juce::MidiMessage& m) {
    if (m.isNoteOn()) synth.noteOn(m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff()) synth.noteOff(m.getNoteNumber());
    else if (m.isPitchWheel()) synth.pitchBend(((float)m.getPitchWheelValue() - 8192.0f) / 8192.0f * 2.0f);
    else if (m.isAllNotesOff() || m.isAllSoundOff()) synth.allNotesOff();
    else if (m.isProgramChange()) {
        const auto scope = fifo.write(1);
        if (scope.blockSize1 > 0) {
            queueParam[(size_t)scope.startIndex1] = kProgramChange - m.getProgramChangeNumber();
            queueValue[(size_t)scope.startIndex1] = 0.0f;
        }
    }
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

void DarkCreaturesProcessor::timerCallback() {
    // Apply queued CC moves as ordinary parameter changes, so the host and the editor both see them.
    const auto scope = fifo.read(fifo.getNumReady());
    auto apply = [this](int start, int count) {
        for (int i = start; i < start + count; ++i) {
            const int p = queueParam[(size_t)i];
            if (p <= kProgramChange) { loadFactoryPatch((kProgramChange - p) % (int)kPresets.size()); continue; }
            if (p < 0 || p >= P_COUNT) continue;
            float v = queueValue[(size_t)i];
            if (kParams[p].kind == kToggle || kParams[p].kind == kSwitch) v = v >= 0.5f ? 1.0f : 0.0f;
            params[(size_t)p]->setValueNotifyingHost(v);
        }
    };
    apply(scope.startIndex1, scope.blockSize1);
    apply(scope.startIndex2, scope.blockSize2);
}

void DarkCreaturesProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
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

void DarkCreaturesProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState();
    state.setProperty("darkTheme", darkTheme.load(), nullptr);
    state.setProperty("patchName", currentPatchName, nullptr);
    state.setProperty("patchFactory", currentFactory, nullptr);
    juce::ValueTree map("MIDIMAP");
    for (int cc = 0; cc < 128; ++cc) {
        const int p = ccMap[(size_t)cc].load();
        if (p >= 0) map.setProperty("cc" + juce::String(cc), kParams[p].id, nullptr);
    }
    state.removeChild(state.getChildWithName("MIDIMAP"), nullptr);
    state.appendChild(map, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destData);
}

void DarkCreaturesProcessor::setStateInformation(const void* data, int sizeInBytes) {
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr || !xml->hasTagName(apvts.state.getType())) return;
    auto state = juce::ValueTree::fromXml(*xml);
    darkTheme.store((bool)state.getProperty("darkTheme", true));
    currentPatchName = state.getProperty("patchName", "Init").toString();
    currentFactory = (int)state.getProperty("patchFactory", -1);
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

// ------------------------------------------------------------------------------------------ patches

void DarkCreaturesProcessor::loadFactoryPatch(int index) {
    index = juce::jlimit(0, (int)kPresets.size() - 1, index);
    float v[P_COUNT];
    for (int i = 0; i < P_COUNT; ++i) v[i] = kParams[i].def;
    for (const auto& pv : kPresets[(size_t)index].values) v[pv.param] = pv.value;
    for (int i = 0; i < P_COUNT; ++i) params[(size_t)i]->setValueNotifyingHost(params[(size_t)i]->convertTo0to1(v[i]));
    currentFactory = index;
    currentPatchName = kPresets[(size_t)index].name;
}

void DarkCreaturesProcessor::stepPatch(int delta) {
    const int n = (int)kPresets.size();
    const int from = currentFactory >= 0 ? currentFactory : (delta > 0 ? -1 : 0);
    loadFactoryPatch(((from + delta) % n + n) % n);
}

juce::File DarkCreaturesProcessor::userPatchFolder() {
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Fintonlabs").getChildFile("Dark Creatures Patches");
}

bool DarkCreaturesProcessor::savePatchFile(const juce::File& file) {
    juce::XmlElement xml("DARKCREATURESPATCH");
    xml.setAttribute("name", file.getFileNameWithoutExtension());
    for (int i = 0; i < P_COUNT; ++i) {
        auto* e = xml.createNewChildElement("P");
        e->setAttribute("id", kParams[i].id);
        e->setAttribute("v", (double)raw[(size_t)i]->load());
    }
    if (!file.getParentDirectory().createDirectory().wasOk() || !xml.writeTo(file)) return false;
    currentPatchName = file.getFileNameWithoutExtension();
    currentFactory = -1;
    return true;
}

bool DarkCreaturesProcessor::loadPatchFile(const juce::File& file) {
    const auto xml = juce::XmlDocument::parse(file);
    if (xml == nullptr || !xml->hasTagName("DARKCREATURESPATCH")) return false;
    float v[P_COUNT];
    for (int i = 0; i < P_COUNT; ++i) v[i] = kParams[i].def; // anything the file lacks stays at its default
    for (auto* e : xml->getChildWithTagNameIterator("P"))
        for (int i = 0; i < P_COUNT; ++i)
            if (e->getStringAttribute("id") == kParams[i].id) v[i] = (float)e->getDoubleAttribute("v", kParams[i].def);
    for (int i = 0; i < P_COUNT; ++i) params[(size_t)i]->setValueNotifyingHost(params[(size_t)i]->convertTo0to1(v[i]));
    currentPatchName = file.getFileNameWithoutExtension();
    currentFactory = -1;
    return true;
}

juce::AudioProcessorEditor* DarkCreaturesProcessor::createEditor() { return new DarkCreaturesEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DarkCreaturesProcessor(); }
