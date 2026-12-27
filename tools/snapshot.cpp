// Renders the plugin panel to PNG files without a DAW: plays a patch, then snapshots the editor in both themes.
// Usage: darkcreatures_snapshot <output folder> [patch name]
#include "PluginProcessor.h"
#include "../tests/pump.h"
#include <cstdio>

using namespace darkcreatures;

static void save(juce::AudioProcessorEditor& editor, const juce::File& file) {
    const auto image = editor.createComponentSnapshot(editor.getLocalBounds(), true, 1.0f);
    file.deleteFile();
    juce::FileOutputStream out(file);
    juce::PNGImageFormat().writeImageToStream(image, out);
    std::printf("wrote %s (%d x %d)\n", file.getFullPathName().toRawUTF8(), image.getWidth(), image.getHeight());
}

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File folder = juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : ".");
    const juce::String wanted = argc > 2 ? argv[2] : "Eight Tangents";

    auto proc = std::make_unique<DarkCreaturesProcessor>();
    proc->setPlayConfigDetails(0, 2, 44100.0, 512);
    proc->prepareToPlay(44100.0, 512);
    for (int i = 0; i < (int)kPresets.size(); ++i) if (wanted == kPresets[(size_t)i].name) proc->loadFactoryPatch(i);

    // hold a chord for a few seconds so the scope and the tangent field have something to show
    juce::AudioBuffer<float> buffer(2, 512);
    juce::MidiBuffer midi;
    for (int n : {45, 57, 64, 69}) midi.addEvent(juce::MidiMessage::noteOn(1, n, 0.8f), 0);
    for (int b = 0; b < 400; ++b) { buffer.clear(); proc->processBlock(buffer, midi); midi.clear(); }

    std::atomic<bool> done{false};
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    auto shoot = [&](bool dark, const char* name, std::function<void()> next) {
        proc->darkTheme.store(dark);
        editor.reset(proc->createEditor());
        juce::Timer::callAfterDelay(500, [&, name, next] { save(*editor, folder.getChildFile(name)); next(); });
    };
    shoot(true, "dark-creatures-dusk.png", [&] {
        shoot(false, "dark-creatures-overcast.png", [&] { editor.reset(); done = true;
#if !JUCE_MAC
            juce::MessageManager::getInstance()->stopDispatchLoop();
#endif
        });
    });
    const bool ok = pumpUntil(done, 20000);
    proc.reset();
    return ok ? 0 : 1;
}
