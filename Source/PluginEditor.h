#pragma once
#include "PluginProcessor.h"

namespace ui {
namespace col { const juce::Colour bg { 0xff0e0f12 }, panel { 0xff16181d }, line { 0xff2a2d35 }, text { 0xffe8e6e1 }, dim { 0xff9a9ca3 }, ring { 0xff4a4e58 }, kick { 0xfff2a65a }, bass { 0xff5bb8f0 }, fault { 0xffff5d73 }; }

struct Look final : juce::LookAndFeel_V4
{
    Look();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::FontOptions (14.0f); }
    juce::Font getPopupMenuFont() override { return juce::FontOptions (14.0f); }
};
struct Dial final : juce::Component
{
    Dial (NightrootProcessor&, const char* id, bool big, juce::Colour);
    void resized() override; void paint (juce::Graphics&) override;
    struct S final : juce::Slider { using Slider::Slider; void mouseDoubleClick (const juce::MouseEvent&) override { if (onType && ! isSwitch()) onType(); } std::function<void()> onType;
        bool isSwitch() const { return getInterval() == 1 && getMaximum() - getMinimum() == 1; }
        void mouseUp (const juce::MouseEvent& e) override { Slider::mouseUp (e); if (isSwitch() && ! e.mouseWasDraggedSinceMouseDown()) setValue (getMinimum() + getMaximum() - getValue(), juce::sendNotificationSync); } } slider;
    juce::String name; bool big; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};
struct Toggle final : juce::TextButton                                // two-item choice parameter as a button
{
    Toggle (NightrootProcessor&, const char* id, const juce::String& text, juce::Colour);
    juce::ParameterAttachment att;
};
struct Scope final : juce::Component
{
    explicit Scope (NightrootProcessor& q) : p (q) { setTitle ("Kick and bass, one beat"); }
    void paint (juce::Graphics&) override; juce::String status() const; NightrootProcessor& p; scope::Frame frame; bool live = false;
};
struct Steps final : juce::Component, juce::SettableTooltipClient
{
    explicit Steps (NightrootProcessor& q) : p (q) { setTitle ("Pattern"); setTooltip ("Click a step: full note, soft note, ghost, rest. Right-click for pitch, slide, chance, hold and beat grid. K is the kick."); }
    void paint (juce::Graphics&) override; void mouseDown (const juce::MouseEvent&) override; void mouseMove (const juce::MouseEvent&) override; void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    struct Cell { int beat, idx; float x, w; char c; int len; juce::String mod; };
    std::vector<Cell> cells() const; void write (const std::vector<juce::StringArray>&, int bar); juce::StringArray bars() const;
    void put (const Cell&, char); void edit (const Cell&, std::function<void (juce::StringArray&, juce::StringArray&, int)>); int cellAt (float x) const; int slot() const { return (int) p.value ("seq_slot"); }
    NightrootProcessor& p; int hover = -1, bar = 0; float playhead = -1;
};
struct MidiDrag final : juce::Component, juce::SettableTooltipClient
{
    explicit MidiDrag (NightrootProcessor& q) : p (q) { setTitle ("Drag MIDI"); setTooltip ("Drag into your DAW: 8 bars as two MIDI tracks, variations included."); setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void paint (juce::Graphics&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override { busy = false; } NightrootProcessor& p; bool busy = false;
};
struct AlgoPicker final : juce::Component, juce::SettableTooltipClient       // the eleven operator routings
{
    AlgoPicker (NightrootProcessor&, const char* id, juce::Colour);
    void paint (juce::Graphics&) override; void mouseDown (const juce::MouseEvent&) override;
    int algo = 0, op = -1; juce::Colour accent; juce::ParameterAttachment att;
};
struct FmPanel                                                        // one module's operators: routings on top, one page of dials below
{
    std::unique_ptr<AlgoPicker> picker; juce::TextButton page[6]; std::vector<std::unique_ptr<Dial>> dials[6]; int shown = 0; const char* prefix = "";
};
struct ShapeTiles final : juce::Component, juce::SettableTooltipClient       // Sound, Filter, Amp, Pitch: each tile draws its own curve and opens its page
{
    ShapeTiles (NightrootProcessor&, int module, juce::Colour); void paint (juce::Graphics&) override; void mouseDown (const juce::MouseEvent&) override; void refresh();
    juce::Rectangle<float> tile (int) const; std::function<void (int)> onPage; NightrootProcessor& p; int module, shown = 0; juce::Colour accent; std::array<float, nrsh::kShared> v {}; float len = 90;
};
} // namespace ui

class NightrootEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit NightrootEditor (NightrootProcessor&); ~NightrootEditor() override;
    void paint (juce::Graphics&) override; void resized() override;
    void showTab (int); void showFmPage (int module, int page); void showShapePage (int module, int page);
    void refreshNow() { timerCallback(); }
private:
    void timerCallback() override; void refreshPreset();
    NightrootProcessor& proc; ui::Look look; juce::Component page; juce::TooltipWindow tips { this, 600 };
    juce::ComboBox presets, root; juce::TextButton prev { "<" }, next { ">" }, dice { "Dice" }; std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> rootAtt;
    ui::Toggle preview, fill, kMute, bMute, lock, mono; ui::Scope scope; ui::Steps steps; ui::MidiDrag midi;
    juce::TextButton slots[4], tabs[8]; juce::ParameterAttachment slotAtt; std::vector<std::unique_ptr<ui::Dial>> front, drawer[8]; ui::FmPanel fm[2]; std::unique_ptr<ui::ShapeTiles> tiles[2]; std::vector<std::unique_ptr<ui::Dial>> shape[2][3]; ui::Toggle split; juce::Label fmHint, outHint; int tab = 0, shown = -1;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NightrootEditor)
};
