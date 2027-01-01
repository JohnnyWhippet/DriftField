#pragma once
#include "Processor.h"

struct Look : juce::LookAndFeel_V4
{
    Look();
    juce::Font getComboBoxFont (juce::ComboBox& b) override { return juce::FontOptions (b.getWidth() < 90 ? 12.0f : 14.0f); }
    void positionComboBoxText (juce::ComboBox& b, juce::Label& l) override
    {
        l.setBounds (1, 1, b.getWidth() - (b.getWidth() < 90 ? 16 : 26), b.getHeight() - 2);
        l.setFont (getComboBoxFont (b));
        l.setBorderSize ({ 1, 3, 1, 0 });
        l.setMinimumHorizontalScale (0.9f);
    }
    void drawComboBox (juce::Graphics&, int w, int h, bool, int, int, int, int, juce::ComboBox&) override;
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float pos, float a0, float a1, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
};

// A parameter's name. Clicking it lets the value be typed in instead (digits, point and minus only).
class NameLabel : public juce::Label
{
public:
    void control (juce::Slider& s) { slider = &s; setEditable (true, false, false); }
private:
    void editorShown (juce::TextEditor* editor) override
    {
        name = getText();
        shown = juce::String (slider->getValue(), 3);
        editor->setInputRestrictions (10, "0123456789.-");
        editor->setJustification (juce::Justification::centred);
        editor->setText (shown, false);
        editor->selectAll();
    }
    void textWasEdited() override
    {
        const auto typed = getText();
        setText (name, juce::dontSendNotification);
        if (typed == shown || ! typed.containsAnyOf ("0123456789")) return;    // unchanged or not a number
        const juce::Slider::ScopedDragNotification gesture (*slider);        // so Reaper can record it
        slider->setValue (typed.getDoubleValue(), juce::sendNotificationSync);
    }
    juce::Slider* slider = nullptr;
    juce::String name, shown;
};

// the on-screen keyboard, drawn to match the panel
struct Keys : juce::MidiKeyboardComponent
{
    explicit Keys (juce::MidiKeyboardState& s) : MidiKeyboardComponent (s, horizontalKeyboard) {}
    void drawWhiteNote (int, juce::Graphics&, juce::Rectangle<float>, bool down, bool over, juce::Colour, juce::Colour) override;
    void drawBlackNote (int, juce::Graphics&, juce::Rectangle<float>, bool down, bool over, juce::Colour) override;
};

// a small picture of an envelope, LFO or filter; redraws when the settings behind it change
class Preview : public juce::Component, private juce::Timer
{
public:
    Preview (std::function<float()> settings, std::function<void (juce::Graphics&, juce::Rectangle<float>)> drawer)
        : key (std::move (settings)), draw (std::move (drawer)) { setInterceptsMouseClicks (false, false); startTimerHz (15); }
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override { const float now = key(); if (now != last) { last = now; repaint(); } }
    std::function<float()> key;
    std::function<void (juce::Graphics&, juce::Rectangle<float>)> draw;
    float last = 0;
};

// the moving wave on synth layers, the recording's outline on the sample layer
class WaveView : public juce::Component, private juce::Timer
{
public:
    WaveView (DriftfieldProcessor& pr, int layerIndex) : proc (pr), index (layerIndex) { startTimerHz (30); }
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override { if (isShowing()) repaint(); }
    DriftfieldProcessor& proc;
    int index;
};

// the synth layers' wave menu, refilled each time it opens so it always matches the library folder
struct WaveMenu : juce::ComboBox
{
    std::function<void()> fill;
    void showPopup() override { if (fill) fill(); ComboBox::showPopup(); }
};

// every control belonging to one layer
class LayerPanel : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    LayerPanel (DriftfieldProcessor&, int layerIndex);
    void paint (juce::Graphics&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& files, int, int) override;
private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    struct Knob { juce::Slider slider; NameLabel label; std::unique_ptr<SA> link; };
    struct Choice { juce::ComboBox box; std::unique_ptr<CA> link; };

    Knob& knob (const juce::String& id, const juce::String& text, int x, int y);
    Choice& choice (const juce::String& id, int x, int y, int w);
    void timerCallback() override;

    DriftfieldProcessor& proc;
    int index;
    WaveView view;
    juce::ToggleButton hold { "Note Hold" }, track { "Follow Keys" }, freeze { "Freeze" };
    juce::TextButton builtIn { "Built-in" };
    juce::TextButton load { "Load file..." };
    juce::Label fileName;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<BA> holdLink, trackLink, freezeLink;
    void chooseFile();
    void open (const juce::File&);
    WaveMenu waveMenu;
    juce::TextButton import { "Import..." }, remove { "Delete..." };
    std::unique_ptr<juce::ParameterAttachment> waveLink;
    juce::Array<juce::File> listed;    // what the menu's library items stand for
    juce::String note;                 // the result of the last import or delete
    void addWaveControls();
    void fillWaveMenu();
    void showWave();
    void chooseImport (bool folder);
    void importFiles (const juce::Array<juce::File>&);
    void chooseDelete();
    void confirmDelete (const juce::File&, const juce::String& what);
    juce::File wavePath() const;
    juce::OwnedArray<Knob> knobs;
    juce::OwnedArray<Choice> choices;
    juce::OwnedArray<Preview> previews;
    void addPreviews();
    juce::Slider cells[df::kSources][df::kDests];
    std::unique_ptr<SA> cellLinks[df::kSources][df::kDests];
};

// name, on/off, level and pan for one layer, always visible
class LayerStrip : public juce::Component
{
public:
    LayerStrip (DriftfieldProcessor&, int layerIndex);
    void paint (juce::Graphics&) override;
    void setSelected (bool);
    juce::TextButton name;
private:
    juce::ToggleButton on { "On" };
    juce::Slider level, pan;
    NameLabel panName;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onLink;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> levelLink, panLink;
};

// previous, menu, next, save and delete along the top
class PresetBar : public juce::Component, private juce::Timer
{
public:
    explicit PresetBar (DriftfieldProcessor&);
    void resized() override;
private:
    void timerCallback() override { if (! menu.isPopupActive()) show(); }
    void fill();
    void show();
    void pick (int id);
    void step (int by);
    void save();
    void confirmDelete();
    DriftfieldProcessor& proc;
    WaveMenu menu;
    juce::TextButton previous { "<" }, next { ">" }, saveAs { "Save..." }, remove { "Delete" };
    juce::Array<juce::File> listed;
    juce::String problem;
    std::unique_ptr<juce::FileChooser> chooser;
};

class Panel : public juce::Component
{
public:
    explicit Panel (DriftfieldProcessor&);
    ~Panel() override;
    void paint (juce::Graphics&) override;
    void show (int layer);
private:
    Look look;
    PresetBar presetBar;
    juce::OwnedArray<LayerStrip> strips;
    juce::OwnedArray<LayerPanel> pages;
    Keys keys;
    juce::Slider volume;
    NameLabel volumeName;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> volumeLink;
};

class DriftfieldEditor : public juce::AudioProcessorEditor
{
public:
    explicit DriftfieldEditor (DriftfieldProcessor&);
    void resized() override;
    void showLayer (int i) { panel.show (i); }
private:
    Panel panel;
};
