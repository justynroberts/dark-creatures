#pragma once
#include "PluginProcessor.h"

// Panel colours. Two designed themes: "dusk" (dark indigo) and "overcast" (pale lavender-grey).
struct Theme {
    juce::Colour bg, surface, line, hairline, text, muted, accent;
    static Theme dusk();
    static Theme overcast();
};

class DarkCreaturesEditor;

// One knob with its legend above and its value below.
class KnobCell : public juce::Component {
public:
    KnobCell(DarkCreaturesEditor& editor, int paramIndex);
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseEnter(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    juce::String valueText() const;

    struct LearnSlider : public juce::Slider {
        std::function<void()> onContext;
        bool menuDown = false;
        void mouseDown(const juce::MouseEvent& e) override;
        void mouseDrag(const juce::MouseEvent& e) override;
        void mouseUp(const juce::MouseEvent& e) override;
    };

    LearnSlider slider;
    const int param;

private:
    DarkCreaturesEditor& owner;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// Effect on/off switch drawn as a power icon plus the section name.
class PowerButton : public juce::Button {
public:
    PowerButton(DarkCreaturesEditor& editor, int paramIndex);
    void paintButton(juce::Graphics&, bool highlighted, bool down) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseEnter(const juce::MouseEvent&) override;
    const int param;

private:
    DarkCreaturesEditor& owner;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
};

// A latching switch inside a section (reverb freeze), with its legend above.
class SwitchCell : public juce::Component {
public:
    SwitchCell(DarkCreaturesEditor& editor, int paramIndex);
    void paint(juce::Graphics&) override;
    void resized() override;

    struct Latch : public juce::Button {
        Latch(DarkCreaturesEditor& e, int p) : juce::Button({}), owner(e), param(p) {}
        void paintButton(juce::Graphics&, bool highlighted, bool down) override;
        void mouseDown(const juce::MouseEvent& e) override;
        void mouseEnter(const juce::MouseEvent& e) override;
        DarkCreaturesEditor& owner;
        const int param;
    };

    Latch button;
    const int param;

private:
    DarkCreaturesEditor& owner;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
};

// Small flat button: an icon, or the current patch name.
class HeaderButton : public juce::Button {
public:
    HeaderButton(DarkCreaturesEditor& editor, const juce::String& title, const char* svg, int svgSize);
    void paintButton(juce::Graphics&, bool highlighted, bool down) override;
    juce::String text;

private:
    DarkCreaturesEditor& owner;
    const char* icon;
    int iconSize;
};

class PanelLook : public juce::LookAndFeel_V4 {
public:
    explicit PanelLook(DarkCreaturesEditor& e) : owner(e) {}
    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float pos, float startAngle, float endAngle, juce::Slider&) override;
    juce::Font getPopupMenuFont() override;
    juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;

private:
    DarkCreaturesEditor& owner;
};

// Display strip: a two-trace scope (body and tangents, locked to the lowest note) and the tangent field
// (where each voice tangent sits between left and right, and how loud it is).
class ScopeView : public juce::Component, private juce::Timer {
public:
    explicit ScopeView(DarkCreaturesEditor& editor);
    void paint(juce::Graphics&) override;

private:
    void timerCallback() override;
    DarkCreaturesEditor& owner;
    float body[darkcreatures::Synth::kScopeMax] = {}, tan[darkcreatures::Synth::kScopeMax] = {};
    float level[darkcreatures::NT] = {}, pan[darkcreatures::NT] = {};
    int count = 0;
    float gain = 1.0f;
};

class DarkCreaturesEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit DarkCreaturesEditor(DarkCreaturesProcessor&);
    ~DarkCreaturesEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    juce::Font legendFont() const;
    juce::Font valueFont() const;
    juce::Font headFont() const;
    juce::Font markFont() const;
    void drawIcon(juce::Graphics&, const char* svg, int svgSize, juce::Rectangle<float> area, juce::Colour) const;

    void showLearnMenu(int param, juce::Component* target);
    void setHover(int param);
    void applyTheme();
    void showPatchMenu();
    juce::String valueTextFor(int param) const;
    juce::Component* cellFor(int param) const;

    DarkCreaturesProcessor& proc;
    Theme theme;

private:
    void timerCallback() override;
    void layoutPanel();
    void drawRoute(juce::Graphics&, juce::Rectangle<int>) const;

    struct Group { juce::String name; juce::Rectangle<int> header; int width = 0; bool accent = false; bool hasToggle = false; };

    PanelLook look{*this};
    juce::Typeface::Ptr medium, semibold;
    juce::OwnedArray<KnobCell> cells;
    juce::OwnedArray<PowerButton> powers;
    juce::OwnedArray<SwitchCell> switches;
    juce::Array<Group> groups;
    juce::TextButton lightButton{"LIGHT"}, darkButton{"DARK"};
    std::unique_ptr<ScopeView> scope;
    std::unique_ptr<HeaderButton> prevPatch, nextPatch, patchButton;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> fxZone, routeArea;
    int shownRoute = -1;
    int hover = -1, shownLearn = -2, shownCc = -2, shownVoices = -1;
    juce::String shownValue;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DarkCreaturesEditor)
};
