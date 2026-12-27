#include "PluginEditor.h"
#include "BinaryData.h"

using namespace darkcreatures;

namespace {
// Panel grid, in pixels. Everything sits on a 4 px base.
constexpr int kScopeH = 104; // display strip under the header
constexpr int kMargin = 24, kHeaderH = 56, kCellW = 64, kCellH = 76, kGroupHeadH = 24, kRowGap = 16, kGroupGap = 20;
constexpr int kRowH = kGroupHeadH + kCellH;

constexpr int kNumRows = 5, kFirstFxRow = 3;
const char* const kRows[kNumRows][6] = {
    {"OSC", "FILTER", "TANGENT", nullptr, nullptr, nullptr},
    {"OPS", "OP 3", "OP 4", nullptr, nullptr, nullptr},
    {"AMP", "MOD", "LFO", "ROAM", "OUT", nullptr},
    {"DRIVE", "CRUSH", "RADIO", "WOBBLE", "NOISE", "PUMP"},
    {"CHORUS", "PHASER", "DELAY", "REVERB", nullptr, nullptr},
};

// Sections that a power button switches along with its own.
bool poweredBy(const char* group, const char* power) {
    const juce::String g(group), p(power);
    return g == p || (p == "OPS" && g.startsWith("OP "));
}

juce::String formatValue(int param, float v) {
    const auto& d = kParams[param];
    const juce::String unit(d.unit);
    if (d.kind == kChoice) return choiceNames(param)[juce::jlimit(0, (int)d.max, juce::roundToInt(v))];
    if (unit == "Hz") {
        if (v >= 1000.0f) return juce::String(v / 1000.0f, 2) + " kHz";
        return (v < 10.0f ? juce::String(v, 2) : v < 100.0f ? juce::String(v, 1) : juce::String(juce::roundToInt(v))) + " Hz";
    }
    if (unit == "s") return v < 1.0f ? juce::String(juce::roundToInt(v * 1000.0f)) + " ms" : juce::String(v, 2) + " s";
    if (unit == "ms") return juce::String(juce::roundToInt(v)) + " ms";
    if (unit == "ct") return juce::String(v, 1) + " ct";
    if (unit == "dB") return juce::String(v, 1) + " dB";
    if (unit == "bit") return juce::String(v, 1) + " bit";
    if (unit == "x") return juce::String(v, 2) + " x";
    if (d.min < 0.0f) return (v > 0.004f ? "+" : "") + juce::String(v, 2);
    return juce::String(v, 2);
}
} // namespace

Theme Theme::dusk() {
    return {juce::Colour(0xff232238), juce::Colour(0xff2b2a44), juce::Colour(0xff7a78a3), juce::Colour(0xff3f3d5e),
            juce::Colour(0xffece8f4), juce::Colour(0xffb3b0cf), juce::Colour(0xfff0b04f)};
}
Theme Theme::overcast() {
    return {juce::Colour(0xffe8e7f0), juce::Colour(0xffdcdbe8), juce::Colour(0xff7d7b99), juce::Colour(0xffc3c1d6),
            juce::Colour(0xff1f1e33), juce::Colour(0xff4f4d69), juce::Colour(0xff8a4f00)};
}

// ---------------------------------------------------------------------------------------------- knob

void KnobCell::LearnSlider::mouseDown(const juce::MouseEvent& e) {
    menuDown = e.mods.isPopupMenu();
    if (menuDown) { if (onContext) onContext(); return; }
    juce::Slider::mouseDown(e);
}
void KnobCell::LearnSlider::mouseDrag(const juce::MouseEvent& e) { if (!menuDown) juce::Slider::mouseDrag(e); }
void KnobCell::LearnSlider::mouseUp(const juce::MouseEvent& e) { if (!menuDown) juce::Slider::mouseUp(e); menuDown = false; }

KnobCell::KnobCell(DarkCreaturesEditor& editor, int paramIndex) : param(paramIndex), owner(editor) {
    const auto& d = kParams[param];
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setTitle(d.name);
    slider.setWantsKeyboardFocus(true);
    slider.getProperties().set("accent", juce::String(d.group) == "TANGENT" || juce::String(d.label).startsWith("T ")); // amber marks every tangent control
    slider.getProperties().set("bipolar", d.min < 0.0f);
    addAndMakeVisible(slider);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(owner.proc.apvts, d.id, slider);
    slider.setDoubleClickReturnValue(true, d.def);
    slider.onValueChange = [this] { repaint(); };
    slider.onContext = [this] { owner.showLearnMenu(param, &slider); };
    slider.addMouseListener(this, false);
}

void KnobCell::resized() { slider.setBounds((getWidth() - 40) / 2, 18, 40, 40); }

juce::String KnobCell::valueText() const { return formatValue(param, (float)slider.getValue()); }

void KnobCell::mouseEnter(const juce::MouseEvent&) { owner.setHover(param); }
void KnobCell::mouseExit(const juce::MouseEvent&) { owner.setHover(-1); }

void KnobCell::paint(juce::Graphics& g) {
    const auto& t = owner.theme;
    const bool learning = owner.proc.learningParam() == param;
    g.setFont(owner.legendFont());
    g.setColour(t.muted);
    g.drawText(kParams[param].label, 0, 0, getWidth(), 16, juce::Justification::centred, false);
    g.setFont(owner.valueFont());
    g.setColour(learning ? t.accent : t.text);
    g.drawText(learning ? juce::String("MOVE A CC") : valueText(), 0, 59, getWidth(), 16, juce::Justification::centred, false);
}

// --------------------------------------------------------------------------------------- power button

PowerButton::PowerButton(DarkCreaturesEditor& editor, int paramIndex) : juce::Button(kParams[paramIndex].name), param(paramIndex), owner(editor) {
    setClickingTogglesState(true);
    setTitle(kParams[param].name);
    setWantsKeyboardFocus(true);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(owner.proc.apvts, kParams[param].id, *this);
}

void PowerButton::mouseDown(const juce::MouseEvent& e) {
    if (e.mods.isPopupMenu()) { owner.showLearnMenu(param, this); return; }
    juce::Button::mouseDown(e);
}
void PowerButton::mouseEnter(const juce::MouseEvent& e) { owner.setHover(param); juce::Button::mouseEnter(e); }

void PowerButton::paintButton(juce::Graphics& g, bool highlighted, bool down) {
    const auto& t = owner.theme;
    const bool on = getToggleState();
    const auto colour = on ? t.text : t.muted.withAlpha(highlighted ? 1.0f : 0.75f);
    auto area = getLocalBounds().toFloat();
    owner.drawIcon(g, BinaryData::power_svg, BinaryData::power_svgSize, area.removeFromLeft(16.0f).withSizeKeepingCentre(16.0f, 16.0f).translated(0.0f, down ? 1.0f : 0.0f), colour);
    g.setFont(owner.headFont());
    g.setColour(colour);
    g.drawText(kParams[param].label, area.withTrimmedLeft(6.0f), juce::Justification::centredLeft, false);
    if (hasKeyboardFocus(false)) {
        g.setColour(t.accent);
        g.drawRect(getLocalBounds().toFloat(), 2.0f);
    }
}

// --------------------------------------------------------------------------------------- latch switch

SwitchCell::SwitchCell(DarkCreaturesEditor& editor, int paramIndex) : button(editor, paramIndex), param(paramIndex), owner(editor) {
    button.setClickingTogglesState(true);
    button.setTitle(kParams[param].name);
    button.setWantsKeyboardFocus(true);
    addAndMakeVisible(button);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(owner.proc.apvts, kParams[param].id, button);
}

void SwitchCell::resized() { button.setBounds((getWidth() - 44) / 2, 26, 44, 24); }

void SwitchCell::paint(juce::Graphics& g) {
    const bool learning = owner.proc.learningParam() == param;
    g.setFont(owner.legendFont());
    g.setColour(learning ? owner.theme.accent : owner.theme.muted);
    g.drawText(learning ? juce::String("MOVE A CC") : juce::String(kParams[param].label), 0, 0, getWidth(), 16, juce::Justification::centred, false);
}

void SwitchCell::Latch::mouseDown(const juce::MouseEvent& e) {
    if (e.mods.isPopupMenu()) { owner.showLearnMenu(param, this); return; }
    juce::Button::mouseDown(e);
}
void SwitchCell::Latch::mouseEnter(const juce::MouseEvent& e) { owner.setHover(param); juce::Button::mouseEnter(e); }

void SwitchCell::Latch::paintButton(juce::Graphics& g, bool highlighted, bool down) {
    const auto& t = owner.theme;
    const bool on = getToggleState();
    const auto area = getLocalBounds().toFloat().reduced(1.0f).translated(0.0f, down ? 1.0f : 0.0f);
    if (on) { g.setColour(t.text); g.fillRect(area); }
    else { g.setColour(highlighted ? t.text : t.line); g.drawRect(area, 1.5f); }
    g.setFont(owner.legendFont());
    g.setColour(on ? t.bg : t.muted);
    g.drawText(on ? "ON" : "OFF", area, juce::Justification::centred, false);
    if (hasKeyboardFocus(false)) { g.setColour(t.accent); g.drawRect(getLocalBounds().toFloat(), 2.0f); }
}

// ------------------------------------------------------------------------------------- header button

HeaderButton::HeaderButton(DarkCreaturesEditor& editor, const juce::String& title, const char* svg, int svgSize)
    : juce::Button(title), owner(editor), icon(svg), iconSize(svgSize) {
    setTitle(title);
    setWantsKeyboardFocus(true);
}

void HeaderButton::paintButton(juce::Graphics& g, bool highlighted, bool down) {
    const auto& t = owner.theme;
    auto area = getLocalBounds().toFloat();
    if (highlighted || down) { g.setColour(t.surface); g.fillRect(area); }
    if (icon != nullptr) {
        owner.drawIcon(g, icon, iconSize, area.withSizeKeepingCentre(16.0f, 16.0f), highlighted ? t.text : t.muted);
    } else {
        g.setColour(t.text);
        g.setFont(owner.valueFont());
        g.drawText(text, area.reduced(8.0f, 0.0f), juce::Justification::centredLeft, true);
        g.setColour(t.line);
        g.fillRect(area.removeFromBottom(1.0f));
    }
    if (hasKeyboardFocus(false)) { g.setColour(t.accent); g.drawRect(getLocalBounds().toFloat(), 2.0f); }
}

// ------------------------------------------------------------------------------------------ look

void PanelLook::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float startAngle, float endAngle, juce::Slider& s) {
    const auto& t = owner.theme;
    const auto bounds = juce::Rectangle<float>((float)x, (float)y, (float)w, (float)h).reduced(3.0f);
    const auto centre = bounds.getCentre();
    const float radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float angle = startAngle + pos * (endAngle - startAngle);
    const bool accent = (bool)s.getProperties()["accent"], bipolar = (bool)s.getProperties()["bipolar"];
    const bool hot = s.isMouseOverOrDragging() || s.hasKeyboardFocus(false);

    // track
    juce::Path track;
    track.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, startAngle, endAngle, true);
    g.setColour(t.line.withAlpha(0.55f));
    g.strokePath(track, juce::PathStrokeType(1.5f));

    // value arc: from the left stop, or from twelve o'clock for bipolar controls
    const float from = bipolar ? 0.5f * (startAngle + endAngle) : startAngle;
    juce::Path value;
    value.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, juce::jmin(from, angle), juce::jmax(from, angle), true);
    g.setColour(accent ? t.accent : t.text);
    g.strokePath(value, juce::PathStrokeType(2.5f));

    // pointer
    const juce::Point<float> tip(centre.x + (radius - 2.0f) * std::sin(angle), centre.y - (radius - 2.0f) * std::cos(angle));
    const juce::Point<float> tail(centre.x + radius * 0.35f * std::sin(angle), centre.y - radius * 0.35f * std::cos(angle));
    g.setColour(hot ? t.text : t.text.withAlpha(0.85f));
    g.drawLine(juce::Line<float>(tail, tip), 2.0f);

    if (bipolar) { // centre detent tick
        g.setColour(t.line);
        g.drawLine(centre.x, bounds.getY() - 3.0f, centre.x, bounds.getY() + 1.0f, 1.5f);
    }
    if (s.hasKeyboardFocus(false)) {
        g.setColour(t.accent);
        g.drawEllipse(bounds.expanded(2.0f), 2.0f);
    }
}

juce::Font PanelLook::getPopupMenuFont() { return owner.valueFont(); }
juce::Font PanelLook::getTextButtonFont(juce::TextButton&, int) { return owner.legendFont(); }

void PanelLook::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool) {
    const auto& t = owner.theme;
    g.setColour(b.getToggleState() ? t.text : (highlighted ? t.surface : t.bg));
    g.fillRect(b.getLocalBounds());
    if (b.hasKeyboardFocus(false)) {
        g.setColour(t.accent);
        g.drawRect(b.getLocalBounds(), 2);
    }
}

// ------------------------------------------------------------------------------------------ scope

ScopeView::ScopeView(DarkCreaturesEditor& editor) : owner(editor) {
    setTitle("Oscilloscope and tangent field");
    setInterceptsMouseClicks(false, false);
    startTimerHz(30);
}

void ScopeView::timerCallback() {
    const auto& synth = owner.proc.engine();
    count = synth.readScope(body, tan, Synth::kScopeMax);
    float peak = 0.02f;
    for (int i = 0; i < count; ++i) peak = juce::jmax(peak, std::abs(body[i]), std::abs(tan[i]));
    gain += 0.25f * (0.9f / peak - gain); // settle on a scale instead of jumping every frame
    for (int j = 0; j < NT; ++j) { level[j] = synth.tangentLevel(j); pan[j] = synth.tangentPan(j); }
    repaint();
}

void ScopeView::paint(juce::Graphics& g) {
    const auto& t = owner.theme;
    auto area = getLocalBounds().toFloat();
    auto field = area.removeFromRight(300.0f);
    area.removeFromRight(40.0f);

    // ---- scope: body in the text colour, the sum of the tangents in amber
    const float mid = area.getCentreY(), half = area.getHeight() * 0.5f - 12.0f;
    g.setColour(t.hairline);
    g.fillRect(area.getX(), mid, area.getWidth(), 1.0f);
    for (int k = 0; k <= 3; ++k) { // one tick per cycle of the lowest note
        const float x = area.getX() + area.getWidth() * (float)k / 3.0f;
        g.fillRect(juce::jmin(x, area.getRight() - 1.0f), mid - 4.0f, 1.0f, 9.0f);
    }
    if (count > 1) {
        juce::Path pb, pt;
        const float step = area.getWidth() / (float)(count - 1);
        for (int i = 0; i < count; ++i) {
            const float x = area.getX() + step * (float)i;
            const float yb = mid - juce::jlimit(-1.0f, 1.0f, body[i] * gain) * half;
            const float yt = mid - juce::jlimit(-1.0f, 1.0f, tan[i] * gain) * half;
            if (i == 0) { pb.startNewSubPath(x, yb); pt.startNewSubPath(x, yt); } else { pb.lineTo(x, yb); pt.lineTo(x, yt); }
        }
        g.setColour(t.text);
        g.strokePath(pb, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved));
        g.setColour(t.accent);
        g.strokePath(pt, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved));
    }
    g.setFont(owner.legendFont());
    g.setColour(t.text);
    g.drawText("BODY", (int)area.getX() + 4, 0, 40, 14, juce::Justification::centredLeft, false);
    g.setColour(t.accent);
    g.drawText("TANGENTS", (int)area.getX() + 48, 0, 70, 14, juce::Justification::centredLeft, false);

    // ---- tangent field: one bar per voice tangent, placed by pan, sized by level (hollow when negative)
    static const char* const letters[NT] = {"I", "F", "C", "R", "B"};
    const float base = field.getBottom() - 16.0f, top = field.getY() + 28.0f, inner = field.getWidth() - 40.0f;
    g.setColour(t.muted);
    g.drawText("TANGENT FIELD", (int)field.getX(), 0, 120, 14, juce::Justification::centredLeft, false);
    g.drawText("L", (int)field.getX(), (int)base - 6, 12, 14, juce::Justification::centredLeft, false);
    g.drawText("R", (int)field.getRight() - 12, (int)base - 6, 12, 14, juce::Justification::centredRight, false);
    g.setColour(t.hairline);
    g.fillRect(field.getX() + 16.0f, base, field.getWidth() - 32.0f, 1.0f);
    g.fillRect(field.getCentreX(), base - 3.0f, 1.0f, 7.0f);
    for (int j = 0; j < NT; ++j) {
        const float mag = juce::jmin(1.0f, std::abs(level[j])); // full height at a tangent level of 1
        const float x = field.getX() + 20.0f + inner * juce::jlimit(0.0f, 1.0f, pan[j]) + (float)(j - 2) * 7.0f;
        const float h = juce::jmax(2.0f, mag * (base - top));
        const juce::Rectangle<float> bar(x - 2.0f, base - h, 4.0f, h);
        g.setColour(mag > 0.005f ? t.accent : t.line);
        if (level[j] < 0.0f) g.drawRect(bar, 1.0f); else g.fillRect(bar);
        g.setColour(t.muted);
        g.drawText(letters[j], (int)x - 6, (int)(base - h) - 14, 12, 12, juce::Justification::centred, false);
    }
}

// ----------------------------------------------------------------------------------------- editor

DarkCreaturesEditor::DarkCreaturesEditor(DarkCreaturesProcessor& p) : juce::AudioProcessorEditor(&p), proc(p) {
    medium = juce::Typeface::createSystemTypefaceFor(BinaryData::BarlowCondensedMedium_ttf, BinaryData::BarlowCondensedMedium_ttfSize);
    semibold = juce::Typeface::createSystemTypefaceFor(BinaryData::BarlowCondensedSemiBold_ttf, BinaryData::BarlowCondensedSemiBold_ttfSize);
    setLookAndFeel(&look);

    for (int i = 0; i < P_COUNT; ++i) {
        if (kParams[i].kind == kToggle) addAndMakeVisible(powers.add(new PowerButton(*this, i)));
        else if (kParams[i].kind == kSwitch) addAndMakeVisible(switches.add(new SwitchCell(*this, i)));
        else addAndMakeVisible(cells.add(new KnobCell(*this, i)));
    }

    prevPatch = std::make_unique<HeaderButton>(*this, "Previous patch", BinaryData::caretleft_svg, BinaryData::caretleft_svgSize);
    nextPatch = std::make_unique<HeaderButton>(*this, "Next patch", BinaryData::caretright_svg, BinaryData::caretright_svgSize);
    patchButton = std::make_unique<HeaderButton>(*this, "Choose patch", nullptr, 0);
    prevPatch->onClick = [this] { proc.stepPatch(-1); };
    nextPatch->onClick = [this] { proc.stepPatch(1); };
    patchButton->onClick = [this] { showPatchMenu(); };
    for (auto* b : {prevPatch.get(), nextPatch.get(), patchButton.get()}) addAndMakeVisible(b);

    for (auto* b : {&lightButton, &darkButton}) {
        b->setClickingTogglesState(true);
        b->setRadioGroupId(1);
        addAndMakeVisible(b);
    }
    lightButton.setConnectedEdges(juce::Button::ConnectedOnRight);
    darkButton.setConnectedEdges(juce::Button::ConnectedOnLeft);
    lightButton.setTitle("Light theme");
    darkButton.setTitle("Dark theme");
    (proc.darkTheme.load() ? darkButton : lightButton).setToggleState(true, juce::dontSendNotification);
    lightButton.onClick = [this] { if (lightButton.getToggleState()) { proc.darkTheme.store(false); applyTheme(); } };
    darkButton.onClick = [this] { if (darkButton.getToggleState()) { proc.darkTheme.store(true); applyTheme(); } };

    applyTheme();
    timerCallback();
    setResizable(false, false);
    scope = std::make_unique<ScopeView>(*this);
    addAndMakeVisible(*scope);
    setSize(kMargin * 2 + 16 * kCellW + 2 * kGroupGap, kHeaderH + kScopeH + kNumRows * kRowH + (kNumRows - 1) * kRowGap + 20 + kMargin);
    startTimerHz(15);
}

DarkCreaturesEditor::~DarkCreaturesEditor() { stopTimer(); setLookAndFeel(nullptr); }

juce::Font DarkCreaturesEditor::legendFont() const { return juce::Font(juce::FontOptions(medium).withHeight(14.0f)).withExtraKerningFactor(0.06f); }
juce::Font DarkCreaturesEditor::valueFont() const { return juce::Font(juce::FontOptions(medium).withHeight(16.0f)); }
juce::Font DarkCreaturesEditor::headFont() const { return juce::Font(juce::FontOptions(semibold).withHeight(16.0f)).withExtraKerningFactor(0.08f); }
juce::Font DarkCreaturesEditor::markFont() const { return juce::Font(juce::FontOptions(semibold).withHeight(32.0f)).withExtraKerningFactor(0.04f); }

void DarkCreaturesEditor::drawIcon(juce::Graphics& g, const char* svg, int svgSize, juce::Rectangle<float> area, juce::Colour c) const {
    // Phosphor icons use fill="currentColor": substitute the theme colour before parsing.
    const auto text = juce::String::fromUTF8(svg, svgSize).replace("currentColor", "#" + c.toDisplayString(false));
    if (auto xml = juce::XmlDocument::parse(text))
        if (auto drawable = juce::Drawable::createFromSVG(*xml))
            drawable->drawWithin(g, area, juce::RectanglePlacement::centred, c.getFloatAlpha());
}

void DarkCreaturesEditor::applyTheme() {
    theme = proc.darkTheme.load() ? Theme::dusk() : Theme::overcast();
    look.setColour(juce::PopupMenu::backgroundColourId, theme.surface);
    look.setColour(juce::PopupMenu::textColourId, theme.text);
    look.setColour(juce::PopupMenu::headerTextColourId, theme.muted);
    look.setColour(juce::PopupMenu::highlightedBackgroundColourId, theme.accent);
    look.setColour(juce::PopupMenu::highlightedTextColourId, theme.bg);
    look.setColour(juce::TextButton::buttonColourId, theme.bg);
    look.setColour(juce::TextButton::buttonOnColourId, theme.text);
    look.setColour(juce::TextButton::textColourOffId, theme.muted);
    look.setColour(juce::TextButton::textColourOnId, theme.bg);
    look.setColour(juce::ComboBox::outlineColourId, theme.line);
    sendLookAndFeelChange();
    repaint();
}

void DarkCreaturesEditor::showLearnMenu(int param, juce::Component* target) {
    juce::PopupMenu m;
    m.setLookAndFeel(&look);
    const int cc = proc.ccForParam(param);
    m.addSectionHeader(kParams[param].name);
    m.addItem(1, proc.learningParam() == param ? "Stop learning" : "Learn MIDI CC");
    m.addItem(2, cc >= 0 ? "Forget CC " + juce::String(cc) : "Forget CC", cc >= 0);
    m.addSeparator();
    m.addItem(3, "Restore factory MIDI map");
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(target), [this, param](int choice) {
        if (choice == 1) { if (proc.learningParam() == param) proc.cancelLearn(); else proc.beginLearn(param); }
        if (choice == 2) proc.forgetParam(param);
        if (choice == 3) proc.resetMidiMap();
        repaint();
    });
}

void DarkCreaturesEditor::showPatchMenu() {
    juce::PopupMenu m;
    m.setLookAndFeel(&look);
    juce::StringArray categories;
    for (const auto& pr : kPresets) categories.addIfNotAlreadyThere(pr.category);
    for (const auto& cat : categories) {
        juce::PopupMenu sub;
        for (int i = 0; i < (int)kPresets.size(); ++i)
            if (cat == kPresets[(size_t)i].category) sub.addItem(1 + i, kPresets[(size_t)i].name, true, proc.factoryIndex() == i);
        m.addSubMenu(cat, sub);
    }
    const auto folder = DarkCreaturesProcessor::userPatchFolder();
    const auto files = folder.findChildFiles(juce::File::findFiles, false, "*.dcpatch");
    juce::PopupMenu user;
    for (int i = 0; i < files.size(); ++i)
        user.addItem(1000 + i, files[i].getFileNameWithoutExtension(), true, proc.factoryIndex() < 0 && proc.patchName() == files[i].getFileNameWithoutExtension());
    m.addSubMenu("Your patches", user, files.size() > 0);
    m.addSeparator();
    m.addItem(2000, "Save patch as...");
    m.addItem(2001, "Show patch folder");
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(patchButton.get()), [this, files, folder](int choice) {
        if (choice >= 1 && choice < 1000) proc.loadFactoryPatch(choice - 1);
        else if (choice >= 1000 && choice < 2000) proc.loadPatchFile(files[choice - 1000]);
        else if (choice == 2001) { folder.createDirectory(); folder.revealToUser(); }
        else if (choice == 2000) {
            folder.createDirectory();
            chooser = std::make_unique<juce::FileChooser>("Save patch", folder.getChildFile(proc.patchName() + ".dcpatch"), "*.dcpatch");
            chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                                 [this](const juce::FileChooser& fc) {
                                     const auto f = fc.getResult();
                                     if (f != juce::File()) proc.savePatchFile(f.withFileExtension("dcpatch"));
                                 });
        }
    });
}

juce::Component* DarkCreaturesEditor::cellFor(int param) const {
    for (auto* c : cells) if (c->param == param) return c;
    for (auto* c : switches) if (c->param == param) return c;
    return nullptr;
}

juce::String DarkCreaturesEditor::valueTextFor(int param) const {
    for (auto* c : cells) if (c->param == param) return c->valueText();
    for (auto* c : switches) if (c->param == param) return c->button.getToggleState() ? "ON" : "OFF";
    for (auto* b : powers) if (b->param == param) return b->getToggleState() ? "ON" : "OFF";
    return {};
}

void DarkCreaturesEditor::setHover(int param) { if (hover != param) { hover = param; repaint(0, 0, getWidth(), kHeaderH); } }

void DarkCreaturesEditor::timerCallback() {
    // Repaint only when something shown in the header or a learning cell has changed.
    const int learn = proc.learningParam(), voices = proc.voicesActive.load();
    const int cc = hover >= 0 ? proc.ccForParam(hover) : -1;
    juce::String value;
    if (hover >= 0) value = valueTextFor(hover);
    // dim the knobs of any effect that is switched off
    for (auto* b : powers) {
        const float alpha = b->getToggleState() ? 1.0f : 0.45f;
        for (int i = 0; i < P_COUNT; ++i)
            if (poweredBy(kParams[i].group, kParams[b->param].group))
                if (auto* c = cellFor(i)) if (std::abs(c->getAlpha() - alpha) > 0.01f) c->setAlpha(alpha);
    }
    const int route = proc.apvts.getRawParameterValue(kParams[pOpsOn].id)->load() > 0.5f ? juce::roundToInt(proc.apvts.getRawParameterValue(kParams[pOpsRoute].id)->load()) : 4;
    if (route != shownRoute) { shownRoute = route; repaint(routeArea); }
    if (patchButton->text != proc.patchName()) { patchButton->text = proc.patchName(); patchButton->repaint(); }
    if (learn != shownLearn) { shownLearn = learn; repaint(); }
    else if (cc != shownCc || voices != shownVoices || value != shownValue) repaint(0, 0, getWidth(), kHeaderH);
    shownCc = cc; shownVoices = voices; shownValue = value;
}

void DarkCreaturesEditor::resized() { layoutPanel(); }

void DarkCreaturesEditor::layoutPanel() {
    groups.clear();
    scope->setBounds(kMargin, kHeaderH - 4, getWidth() - 2 * kMargin, kScopeH - 12);
    int y = kHeaderH + kScopeH;
    fxZone = {};
    for (int row = 0; row < kNumRows; ++row) {
        if (row == kFirstFxRow) { y += 20; fxZone = juce::Rectangle<int>(0, y - 12, getWidth(), getHeight() - (y - 12)); }
        int x = kMargin;
        for (int gi = 0; gi < 6 && kRows[row][gi] != nullptr; ++gi) {
            const juce::String name(kRows[row][gi]);
            Group grp; grp.name = name; grp.accent = name == "TANGENT";
            int count = 0;
            for (int i = 0; i < P_COUNT; ++i) if (name == kParams[i].group) if (auto* c = cellFor(i)) {
                c->setBounds(x + count * kCellW, y + kGroupHeadH, kCellW, kCellH);
                ++count;
            }
            grp.width = count * kCellW;
            grp.header = {x, y, grp.width, kGroupHeadH - 6};
            for (auto* b : powers) if (name == kParams[b->param].group) {
                b->setBounds(x + 4, y - 1, grp.width - 12, kGroupHeadH - 6);
                grp.hasToggle = true;
            }
            groups.add(grp);
            x += grp.width + kGroupGap;
        }
        if (row == 1) routeArea = {x + 4, y, getWidth() - kMargin - x - 4, kRowH - 4};
        y += kRowH + kRowGap;
    }
    prevPatch->setBounds(220, 16, 24, 24);
    patchButton->setBounds(248, 16, 180, 24);
    nextPatch->setBounds(432, 16, 24, 24);
    lightButton.setBounds(getWidth() - kMargin - 112, 16, 56, 24);
    darkButton.setBounds(getWidth() - kMargin - 56, 16, 56, 24);
}

// The four operators as numbered boxes, signal running left to right into the output line.
void DarkCreaturesEditor::drawRoute(juce::Graphics& g, juce::Rectangle<int> area) const {
    const bool on = proc.apvts.getRawParameterValue(kParams[pOpsOn].id)->load() > 0.5f;
    const int route = on ? juce::jlimit(0, 3, juce::roundToInt(proc.apvts.getRawParameterValue(kParams[pOpsRoute].id)->load())) : 4;
    struct Spot { float col, row; };                    // column 0 to 3, row 0 to 2
    static const Spot spots[5][4] = {                   // operators 1 to 4
        {{3, 0.4f}, {2, 0.4f}, {3, 1.6f}, {2, 1.6f}},   // pairs
        {{3, 1}, {2, 1}, {1, 1}, {0, 1}},               // stack
        {{3, 1}, {2, 0.4f}, {2, 1.6f}, {1, 1.6f}},      // branch
        {{3, 1}, {2, 0}, {2, 1}, {2, 2}},               // fan
        {{3, 1}, {2, 1}, {-1, 0}, {-1, 0}}};            // operators 3 and 4 off
    static const int into[5][4] = {{0, 1, 0, 3}, {0, 1, 2, 3}, {0, 1, 1, 3}, {0, 1, 1, 1}, {0, 1, 0, 0}}; // 0 = the output
    const float box = 22.0f, out = (float)area.getRight() - 20.0f, stepX = 66.0f, top = (float)area.getY() + 4.0f, stepY = ((float)area.getHeight() - 8.0f - box) * 0.5f;
    auto at = [&](int op) { const auto& s = spots[route][op]; return juce::Rectangle<float>(out - 48.0f - box - (3.0f - s.col) * stepX, top + s.row * stepY, box, box); };
    g.setColour(theme.line);
    for (int op = 0; op < 4; ++op) {
        if (spots[route][op].col < 0) continue;
        const auto a = at(op); const int to = into[route][op];
        const juce::Point<float> from(a.getRight(), a.getCentreY()), end = to == 0 ? juce::Point<float>(out, a.getCentreY()) : juce::Point<float>(at(to - 1).getX(), at(to - 1).getCentreY());
        g.drawLine(juce::Line<float>(from, end), 1.5f);
    }
    g.fillRect(out, top, 1.5f, 2.0f * stepY + box);
    const auto two = at(1); // operator 2 feeds itself
    juce::Path loop; loop.startNewSubPath(two.getX() + 5.0f, two.getY()); loop.lineTo(two.getX() + 5.0f, two.getY() - 4.0f); loop.lineTo(two.getX() - 5.0f, two.getY() - 4.0f); loop.lineTo(two.getX() - 5.0f, two.getCentreY()); loop.lineTo(two.getX(), two.getCentreY());
    g.strokePath(loop, juce::PathStrokeType(1.5f));
    g.setFont(valueFont());
    for (int op = 0; op < 4; ++op) {
        if (spots[route][op].col < 0) continue;
        const bool heard = into[route][op] == 0; const auto a = at(op);
        g.setColour(heard ? theme.text : theme.bg); g.fillRect(a);
        g.setColour(heard ? theme.text : theme.line); g.drawRect(a, 1.5f);
        g.setColour(heard ? theme.bg : theme.text); g.drawText(juce::String(op + 1), a, juce::Justification::centred, false);
    }
}

void DarkCreaturesEditor::paint(juce::Graphics& g) {
    g.fillAll(theme.bg);
    g.setColour(theme.surface);
    g.fillRect(fxZone);

    // wordmark and readout strip
    g.setColour(theme.text);
    g.setFont(markFont());
    g.drawText("DARK CREATURES", kMargin, 10, 190, 36, juce::Justification::centredLeft, false);

    const int learn = proc.learningParam();
    const int readoutX = 480;
    g.setFont(valueFont());
    if (learn >= 0) {
        drawIcon(g, BinaryData::plugs_svg, BinaryData::plugs_svgSize, juce::Rectangle<float>((float)readoutX, 20.0f, 16.0f, 16.0f), theme.accent);
        g.setColour(theme.accent);
        g.drawText("LEARNING " + juce::String(kParams[learn].name).toUpperCase() + ": move a control on your MIDI device", readoutX + 24, 18, 400, 20, juce::Justification::centredLeft, true);
    } else if (hover >= 0) {
        const int cc = proc.ccForParam(hover);
        juce::String value;
        value = valueTextFor(hover);
        g.setColour(theme.text);
        g.drawText(juce::String(kParams[hover].name).toUpperCase(), readoutX, 18, 170, 20, juce::Justification::centredLeft, true);
        g.drawText(value, readoutX + 178, 18, 84, 20, juce::Justification::centredLeft, true);
        g.setColour(theme.muted);
        g.drawText(cc >= 0 ? "CC " + juce::String(cc) : juce::String("no CC, right-click to learn"), readoutX + 268, 18, 160, 20, juce::Justification::centredLeft, true);
    } else {
        g.setColour(theme.muted);
        g.drawText(juce::String(proc.voicesActive.load()) + " / " + juce::String(kMaxVoices) + " voices", readoutX, 18, 200, 20, juce::Justification::centredLeft, true);
    }
    g.setColour(theme.hairline);
    g.fillRect(kMargin, kHeaderH - 9, getWidth() - 2 * kMargin, 1);

    // section legends with a rule beneath, like silk-screened panel groupings
    for (const auto& grp : groups) {
        if (!grp.hasToggle) {
            g.setFont(headFont());
            g.setColour(grp.accent ? theme.accent : theme.text);
            g.drawText(grp.name, grp.header.withTrimmedLeft(4), juce::Justification::centredLeft, false);
        }
        g.setColour(grp.accent ? theme.accent : theme.hairline);
        g.fillRect(grp.header.getX() + 4, grp.header.getBottom() + 1, grp.width - 12, grp.accent ? 2 : 1);
    }

    drawRoute(g, routeArea);

    // theme switch outline
    g.setColour(theme.line);
    g.drawRect(lightButton.getBounds().getUnion(darkButton.getBounds()).expanded(1), 1);
}
