#include "Editor.h"
#include "Library.h"
#include "Presets.h"
#include <map>
using namespace df;

namespace
{
const juce::Colour backdrop (0xff0c101b), ink (0xff0e121e), card (0xff181e2d), edge (0xff272f43), text (0xffe8edf5),
                   dim (0xff8791a8), accent (0xff6fe0e6), warm (0xfff0a868);
const juce::Colour layerColours[] = { accent, juce::Colour (0xffa78bfa), juce::Colour (0xff5fdc8c),
                                      juce::Colour (0xfff5c22b), juce::Colour (0xfff472b6) };
constexpr int W = 1120, H = 860;
struct Section { const char* title; int x, y, w, h; };
const Section sections[] = {
    { "SOURCE",        12, 116, 720, 190 }, { "FILTER",       740, 116, 180, 190 }, { "KEYS + MIDI", 928, 116, 180, 190 },
    { "AMP ENVELOPE",  12, 314, 296, 104 }, { "MOD ENVELOPE",  12, 426, 296, 104 },
    { "LFO 1",         12, 538, 296, 104 }, { "LFO 2",         12, 650, 296, 104 },
    { "MODULATION MATRIX", 316, 314, 792, 440 } };
constexpr int gridX = 420, gridY = 376, cellW = 84, cellH = 46;

// a line with a soft halo round it
void glow (juce::Graphics& g, const juce::Path& path, juce::Colour colour, float width)
{
    const juce::PathStrokeType::JointStyle joint = juce::PathStrokeType::curved;
    const auto cap = juce::PathStrokeType::rounded;
    g.setColour (colour.withAlpha (0.10f)); g.strokePath (path, juce::PathStrokeType (width * 4.0f, joint, cap));
    g.setColour (colour.withAlpha (0.22f)); g.strokePath (path, juce::PathStrokeType (width * 2.2f, joint, cap));
    g.setColour (colour);                   g.strokePath (path, juce::PathStrokeType (width, joint, cap));
}

// the shading between a line and a baseline
void shade (juce::Graphics& g, const juce::Path& line, float left, float right, float base)
{
    auto area = line;
    area.lineTo (right, base); area.lineTo (left, base); area.closeSubPath();
    g.setColour (accent.withAlpha (0.14f)); g.fillPath (area);
}

void well (juce::Graphics& g, juce::Rectangle<float> r, float corner)
{
    g.setColour (ink);  g.fillRoundedRectangle (r, corner);
    g.setColour (edge); g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);
}
}

Look::Look()
{
    setColour (juce::Label::textColourId, text);
    setColour (juce::Label::textWhenEditingColourId, text);
    setColour (juce::Label::backgroundWhenEditingColourId, ink);
    setColour (juce::Label::outlineWhenEditingColourId, accent);
    setColour (juce::TextEditor::highlightColourId, edge);
    setColour (juce::TextEditor::highlightedTextColourId, text);
    setColour (juce::CaretComponent::caretColourId, accent);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::PopupMenu::backgroundColourId, card);
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, edge);
    setColour (juce::PopupMenu::highlightedTextColourId, accent);
    setColour (juce::BubbleComponent::backgroundColourId, card);
    setColour (juce::BubbleComponent::outlineColourId, edge);
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::Slider::trackColourId, accent);
    setColour (juce::TextButton::textColourOffId, dim);
    setColour (juce::TextButton::textColourOnId, text);
}

void Look::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&)
{
    well (g, { 0, 0, (float) w, (float) h }, 7);
    juce::Path p;
    p.startNewSubPath (w - 14.0f, h * 0.42f); p.lineTo (w - 10.0f, h * 0.60f); p.lineTo (w - 6.0f, h * 0.42f);
    g.setColour (dim); g.strokePath (p, juce::PathStrokeType (1.5f));
}

void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&)
{
    const float r = (float) juce::jmin (w, h) * 0.5f - 3.0f, cx = x + w * 0.5f, cy = y + h * 0.5f;
    const float angle = a0 + pos * (a1 - a0), body = r - 4.0f;
    g.setGradientFill ({ juce::Colour (0xff2c3449), cx, cy - body, juce::Colour (0xff131826), cx, cy + body, false });
    g.fillEllipse (cx - body, cy - body, body * 2, body * 2);
    juce::Path back, front;
    back.addCentredArc (cx, cy, r, r, 0, a0, a1, true);
    front.addCentredArc (cx, cy, r, r, 0, a0, angle, true);
    g.setColour (edge); g.strokePath (back, juce::PathStrokeType (3.0f));
    glow (g, front, accent, 2.6f);
    const float sx = std::sin (angle), sy = -std::cos (angle);
    g.setColour (text);
    g.drawLine (cx + sx * body * 0.25f, cy + sy * body * 0.25f, cx + sx * (body - 2), cy + sy * (body - 2), 2.0f);
}

void Look::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                             juce::Slider::SliderStyle style, juce::Slider& s)
{
    if (style != juce::Slider::LinearBarVertical)     // faders
    {
        const float cy = y + h * 0.5f;
        g.setColour (ink); g.fillRoundedRectangle ((float) x, cy - 2, (float) w, 4, 2);
        if (! (bool) s.getProperties()["noFill"])
        {
            juce::Path filled; filled.startNewSubPath ((float) x, cy); filled.lineTo (pos, cy);
            glow (g, filled, s.findColour (juce::Slider::trackColourId), 3.5f);
        }
        g.setColour (text); g.fillEllipse (pos - 6, cy - 6, 12, 12);
        g.setColour (edge); g.drawEllipse (pos - 6, cy - 6, 12, 12, 1.5f);
        return;
    }
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);    // matrix cell
    well (g, r, 6);
    const float v = (float) s.getValue() / 100.0f, mid = r.getCentreY();
    if (std::abs (v) > 0.004f)
    {
        const auto colour = v > 0 ? accent : warm;
        const float level = mid - v * (r.getHeight() * 0.5f - 2.0f);
        g.setColour (colour.withAlpha (0.18f));
        g.fillRect (r.getX() + 2, std::min (mid, level), r.getWidth() - 4, std::abs (mid - level));
        juce::Path line; line.startNewSubPath (r.getX() + 3, level); line.lineTo (r.getRight() - 3, level);
        glow (g, line, colour, 1.8f);
        g.setColour (text); g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText ((v > 0 ? "+" : "") + juce::String (juce::roundToInt (v * 100)), r, juce::Justification::centred);
    }
    else { g.setColour (edge.brighter (0.3f)); g.fillEllipse (r.getCentreX() - 2, mid - 2, 4, 4); }
    if (s.isMouseOverOrDragging()) { g.setColour (accent); g.drawRoundedRectangle (r.reduced (0.5f), 6, 1); }
}

void Look::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    const bool on = b.getToggleState();
    const juce::Rectangle<float> pill (1.0f, b.getHeight() * 0.5f - 7.5f, 28.0f, 15.0f);
    g.setColour (on ? accent.withAlpha (0.35f) : ink); g.fillRoundedRectangle (pill, 7.5f);
    g.setColour (on || over ? accent : edge);          g.drawRoundedRectangle (pill, 7.5f, 1.0f);
    g.setColour (on ? accent : dim);
    g.fillEllipse (on ? pill.getRight() - 12.5f : pill.getX() + 2.5f, pill.getY() + 2.5f, 10.0f, 10.0f);
    g.setColour (on ? text : dim); g.setFont (juce::FontOptions (13.0f));
    g.drawText (b.getButtonText(), 33, 0, b.getWidth() - 33, b.getHeight(), juce::Justification::centredLeft);
}

void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    g.setColour (on ? accent.withAlpha (0.20f) : down ? edge : ink); g.fillRoundedRectangle (r, 7);
    g.setColour (on || over ? accent.withAlpha (0.7f) : edge);       g.drawRoundedRectangle (r, 7, 1.0f);
}

void Keys::drawWhiteNote (int note, juce::Graphics& g, juce::Rectangle<float> area, bool down, bool over, juce::Colour, juce::Colour)
{
    const auto top = down ? accent : juce::Colour (over ? 0xfff2f5fa : 0xffe2e6ef);
    g.setGradientFill ({ top, 0, area.getY(), down ? accent.darker (0.2f) : juce::Colour (0xffc8cedb), 0, area.getBottom(), false });
    g.fillRect (area);
    g.setColour (juce::Colour (0xff3a4256)); g.fillRect (area.withWidth (1.0f));
    g.setColour (juce::Colour (0xff6b7489)); g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText (getWhiteNoteText (note), area.withTrimmedBottom (4), juce::Justification::centredBottom);
}

void Keys::drawBlackNote (int, juce::Graphics& g, juce::Rectangle<float> area, bool down, bool over, juce::Colour)
{
    juce::Path key;
    key.addRoundedRectangle (area.getX(), area.getY(), area.getWidth(), area.getHeight(), 3, 3, false, false, true, true);
    const auto top = down ? accent.darker (0.3f) : juce::Colour (over ? 0xff303850 : 0xff222840);
    g.setGradientFill ({ top, 0, area.getY(), down ? accent.darker (0.9f) : juce::Colour (0xff0c0f19), 0, area.getBottom(), false });
    g.fillPath (key);
}

void Preview::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    well (g, r, 5);
    draw (g, r.reduced (5, 3));
}

void WaveView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    well (g, r, 8);
    const auto area = r.reduced (8, 12);
    auto value = [this] (const juce::String& id) { return proc.state.getRawParameterValue (prefix (index) + id)->load(); };

    if (isSample (index))
    {
        const int generator = (int) value ("generator");
        const auto recording = proc.layer (index).sample.get();
        if (generator != 0 || recording == nullptr)
        {
            g.setColour (dim); g.setFont (14.0f);
            g.drawText (generator != 0 ? generatorNames[generator] + " noise" : juce::String ("Drop an audio file here, or use Load file"),
                        r, juce::Justification::centred);
            return;
        }
        const float start = value ("harmonic") * 0.9f;
        const float step = area.getWidth() / 256.0f;
        for (int i = 0; i < 256; ++i)
        {
            const float half = std::max (0.5f, std::min (1.0f, recording->peaks[(size_t) i]) * area.getHeight() * 0.5f);
            g.setColour ((float) i / 256.0f < start ? edge : accent);
            g.fillRect (area.getX() + step * (float) i, area.getCentreY() - half, std::max (1.0f, step - 0.5f), half * 2);
        }
        return;
    }

    if (isGrain (index))
    {
        auto& layer = proc.layer (index);
        const auto recording = layer.sample.get();
        if (recording == nullptr) return;
        const float step = area.getWidth() / 256.0f;
        g.setColour (accent.withAlpha (0.35f));
        for (int i = 0; i < 256; ++i)
        {
            const float half = std::max (0.5f, std::min (1.0f, recording->peaks[(size_t) i]) * area.getHeight() * 0.5f);
            g.fillRect (area.getX() + step * (float) i, area.getCentreY() - half, std::max (1.0f, step - 0.5f), half * 2);
        }
        const bool live = layer.sounding.load();
        const float head = live ? layer.shownPosition.load() : value ("harmonic");
        g.setColour (warm);
        g.fillRect (area.getX() + area.getWidth() * head - 1.0f, area.getY(), 2.0f, area.getHeight());
        if (live)
            for (size_t i = 0; i < layer.grainDots.size(); ++i)
            {
                const float at = layer.grainDots[i].load();
                if (at < 0) continue;
                const float y = area.getY() + area.getHeight() * (float) ((i * 37) % kGrains) / (float) kGrains;
                g.setColour (text);
                g.fillEllipse (area.getX() + area.getWidth() * at - 2.5f, y - 2.5f, 5.0f, 5.0f);
            }
        return;
    }

    const int wave = (int) value ("wave");
    const auto loaded = proc.layer (index).wave.get();
    const float pos = proc.layer (index).sounding.load() ? proc.layer (index).shownPosition.load() : value ("harmonic");
    juce::Path path;
    for (int i = 0; i <= 256; ++i)
    {
        const double ph = (i % 256) / 256.0;
        const float s = loaded != nullptr ? loaded->read (pos, ph, 1.0 / 256.0) : Wavetables::get().read (wave, pos, ph, 1.0 / 256.0);
        const float y = area.getCentreY() - s * area.getHeight() * 0.48f;
        const float x = area.getX() + area.getWidth() * (float) i / 256.0f;
        if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
    }
    g.setColour (edge.withAlpha (0.7f));
    for (int i = 1; i < 4; ++i) g.fillRect (area.getX() + area.getWidth() * (float) i / 4.0f, r.getY() + 4, 1.0f, r.getHeight() - 8);
    g.fillRect (area.getX(), area.getCentreY(), area.getWidth(), 1.0f);
    shade (g, path, area.getX(), area.getRight(), area.getCentreY());
    glow (g, path, accent, 2.2f);
}

LayerPanel::Knob& LayerPanel::knob (const juce::String& id, const juce::String& name, int x, int y)
{
    auto* k = knobs.add (new Knob());
    k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    k->slider.setPopupDisplayEnabled (true, true, this);
    k->link = std::make_unique<SA> (proc.state, prefix (index) + id, k->slider);
    k->slider.setNumDecimalPlacesToDisplay (2);
    k->slider.setBounds (x, y, 62, 48);
    if (id == "scan") k->slider.setDoubleClickReturnValue (true, 0.0);    // stopped
    k->label.control (k->slider);
    k->label.setText (name, juce::dontSendNotification);
    k->label.setFont (juce::FontOptions (12.0f));
    k->label.setJustificationType (juce::Justification::centred);
    k->label.setBounds (x - 6, y + 46, 74, 16);
    addAndMakeVisible (k->slider); addAndMakeVisible (k->label);
    return *k;
}

LayerPanel::Choice& LayerPanel::choice (const juce::String& id, int x, int y, int w)
{
    auto* c = choices.add (new Choice());
    auto* param = dynamic_cast<juce::AudioParameterChoice*> (proc.state.getParameter (prefix (index) + id));
    c->box.addItemList (param->choices, 1);
    c->link = std::make_unique<CA> (proc.state, prefix (index) + id, c->box);
    c->box.setBounds (x, y, w, 24);
    addAndMakeVisible (c->box);
    return *c;
}

LayerPanel::LayerPanel (DriftfieldProcessor& pr, int layerIndex)
    : proc (pr), index (layerIndex), view (pr, layerIndex)
{
    const auto pre = prefix (index);
    addAndMakeVisible (view);

    if (isGrain (index))
    {
        view.setBounds (24, 138, 330, 106);
        addAndMakeVisible (load); load.setBounds (24, 250, 96, 24);
        addAndMakeVisible (builtIn); builtIn.setBounds (126, 250, 72, 24);
        addAndMakeVisible (track); track.setBounds (206, 250, 108, 24);
        trackLink = std::make_unique<BA> (proc.state, pre + "track", track);
        addAndMakeVisible (freeze); freeze.setBounds (318, 250, 80, 24);
        freezeLink = std::make_unique<BA> (proc.state, pre + "freeze", freeze);
        choice ("octave", 24, 278, 70); choice ("scale", 100, 278, 100); choice ("grainSync", 206, 278, 96);
        addAndMakeVisible (fileName); fileName.setBounds (308, 278, 420, 24);
        fileName.setFont (juce::FontOptions (13.0f));
        const char* top[6][2] = { { "harmonic", "Position" }, { "scan", "Scan" }, { "spray", "Spray" },
                                  { "size", "Size" }, { "density", "Density" }, { "jitter", "Jitter" } };
        const char* bottom[4][2] = { { "scatter", "Scatter" }, { "reverse", "Reverse" }, { "shape", "Shape" }, { "spread", "Spread" } };
        for (int i = 0; i < 6; ++i) knob (top[i][0], top[i][1], 368 + i * 60, 132);
        for (int i = 0; i < 4; ++i) knob (bottom[i][0], bottom[i][1], 428 + i * 60, 196);
        load.onClick = [this] { chooseFile(); };
        builtIn.onClick = [this] { proc.useBuiltInGrain(); };
        startTimerHz (4);
        timerCallback();
    }
    else if (isSample (index))
    {
        view.setBounds (24, 144, 628, 120);
        choice ("generator", 24, 272, 100); choice ("octave", 132, 272, 82);
        addAndMakeVisible (load); load.setBounds (222, 272, 100, 24);
        addAndMakeVisible (track); track.setBounds (330, 272, 120, 24);
        trackLink = std::make_unique<BA> (proc.state, pre + "track", track);
        addAndMakeVisible (fileName); fileName.setBounds (452, 272, 272, 24);
        fileName.setFont (juce::FontOptions (13.0f));
        knob ("harmonic", "Start", 662, 172);
        load.onClick = [this] { chooseFile(); };
        startTimerHz (4);
        timerCallback();
    }
    else
    {
        view.setBounds (24, 144, 440, 120);
        choice ("octave", 182, 272, 82);
        knob ("harmonic", "Harmonic", 492, 172); knob ("detune", "Detune", 572, 172); knob ("mirror", "Mirror", 652, 172);
        addWaveControls();
    }

    addPreviews();
    knob ("cutoff", "Cutoff", 758, 188);
    auto& resoKnob = knob ("reso", "Resonance", 840, 188);
    auto& type = choice ("filterType", 750, 272, 94).box;
    auto& slope = choice ("filterSlope", 848, 272, 62).box;
    auto showWhatApplies = [&type, &slope, &resoKnob]
    {
        const bool band = type.getSelectedItemIndex() == Filter::bandPass;
        slope.setItemEnabled (4, ! band);                                      // no 48 dB band-pass
        if (band && slope.getSelectedItemIndex() == 3) slope.setSelectedItemIndex (2);
        const bool resonant = band || slope.getSelectedItemIndex() > 0;       // 6 dB low/high-pass has none
        resoKnob.slider.setEnabled (resonant);
        resoKnob.slider.setAlpha (resonant ? 1.0f : 0.35f);
    };
    type.onChange = slope.onChange = showWhatApplies;
    showWhatApplies();

    const char* labels[3] = { "Lowest key", "Highest key", "Channel" };
    const char* ids[3] = { "low", "high", "channel" };
    for (int i = 0; i < 3; ++i)
    {
        choice (ids[i], 1020, 144 + i * 32, 76);
        auto* l = knobs.add (new Knob());    // label only
        l->label.setText (labels[i], juce::dontSendNotification);
        l->label.setFont (juce::FontOptions (12.0f));
        l->label.setBounds (936, 144 + i * 32, 84, 24);
        addAndMakeVisible (l->label);
    }
    addAndMakeVisible (hold); hold.setBounds (936, 268, 120, 24);
    holdLink = std::make_unique<BA> (proc.state, pre + "hold", hold);

    const char* env[2] = { "amp", "mod" };
    for (int e = 0; e < 2; ++e)
    {
        const int y = 342 + e * 112;
        knob (juce::String (env[e]) + "A", "Attack", 26, y);  knob (juce::String (env[e]) + "D", "Decay", 94, y);
        knob (juce::String (env[e]) + "S", "Sustain", 162, y); knob (juce::String (env[e]) + "R", "Release", 230, y);
    }
    for (int i = 0; i < 2; ++i)
    {
        const int y = 566 + i * 112;
        const auto id = "lfo" + juce::String (i + 1);
        knob (id + "Rate", "Rate", 26, y);
        choice (id + "Shape", 100, y + 14, 98); choice (id + "Sync", 204, y + 14, 92);
    }

    for (int d = 0; d < kDests - kFixed; ++d)
        choice (assignId (d), gridX + (kFixed + d) * cellW + 2, gridY - 30, cellW - 4);

    for (int s = 0; s < kSources; ++s)
        for (int d = 0; d < kDests; ++d)
        {
            auto& c = cells[s][d];
            c.setSliderStyle (juce::Slider::LinearBarVertical);
            c.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            c.setSliderSnapsToMousePosition (false);
            c.setMouseDragSensitivity (200);
            cellLinks[s][d] = std::make_unique<SA> (proc.state, pre + amountId (s, d), c);
            c.setDoubleClickReturnValue (true, 0.0);
            c.setBounds (gridX + d * cellW + 4, gridY + s * cellH + 4, cellW - 8, cellH - 8);
            addAndMakeVisible (c);
        }
}

void LayerPanel::addPreviews()
{
    auto value = [this] (const juce::String& id) { return proc.state.getRawParameterValue (prefix (index) + id)->load(); };
    auto add = [this] (juce::Rectangle<int> bounds, std::function<float()> key,
                       std::function<void (juce::Graphics&, juce::Rectangle<float>)> draw)
    {
        auto* p = previews.add (new Preview (std::move (key), std::move (draw)));
        p->setBounds (bounds);
        addAndMakeVisible (p);
    };

    for (int e = 0; e < 2; ++e)
    {
        const juce::String id = e == 0 ? "amp" : "mod";
        add ({ 196, 319 + e * 112, 104, 20 },
             [value, id] { return value (id + "A") + value (id + "D") * 31 + value (id + "S") * 977 + value (id + "R") * 7919; },
             [value, id] (juce::Graphics& g, juce::Rectangle<float> a)
             {
                 // square roots, so short stages can still be seen next to long ones
                 const float at = std::sqrt (value (id + "A")), de = std::sqrt (value (id + "D")),
                             re = std::sqrt (value (id + "R")), level = value (id + "S");
                 const float unit = a.getWidth() / (at + de + re + 1.5f);
                 const float y = a.getBottom() - level * a.getHeight();
                 juce::Path p;
                 p.startNewSubPath (a.getX(), a.getBottom());
                 p.lineTo (a.getX() + at * unit, a.getY());
                 p.quadraticTo (a.getX() + (at + de * 0.3f) * unit, y, a.getX() + (at + de) * unit, y);
                 const float off = a.getX() + (at + de + 1.5f) * unit;    // where the key is let go
                 p.lineTo (off, y);
                 p.quadraticTo (off + re * unit * 0.3f, a.getBottom(), a.getRight(), a.getBottom());
                 shade (g, p, a.getX(), a.getRight(), a.getBottom());
                 g.setColour (accent); g.strokePath (p, juce::PathStrokeType (1.3f));
             });
    }

    for (int i = 0; i < 2; ++i)
    {
        const juce::String id = "lfo" + juce::String (i + 1) + "Shape";
        add ({ 196, 543 + i * 112, 104, 20 },
             [value, id] { return value (id) + 1.0f; },
             [value, id] (juce::Graphics& g, juce::Rectangle<float> a)
             {
                 Lfo lfo;
                 lfo.reset (7);
                 const int shape = (int) value (id);
                 const double cycles = shape == 4 ? 5.0 : 2.0;    // drift needs longer to show its wander
                 juce::Path p;
                 for (int x = 0; x <= 96; ++x)
                 {
                     const float v = lfo.tick (shape, cycles, x == 0 ? 0.0 : 1.0 / 96.0);
                     const float px = a.getX() + a.getWidth() * (float) x / 96.0f, py = a.getCentreY() - v * a.getHeight() * 0.45f;
                     if (x == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
                 }
                 g.setColour (accent); g.strokePath (p, juce::PathStrokeType (1.3f));
             });
    }

    // the filter's response, measured by running a click through the filter itself
    add ({ 750, 137, 160, 46 },
         [value] { return value ("cutoff") + value ("reso") * 100003 + value ("filterType") * 7 + value ("filterSlope") * 131; },
         [value] (juce::Graphics& g, juce::Rectangle<float> a)
         {
             constexpr double rate = 48000;
             constexpr int length = 4096, points = 76;
             Filter filter;
             filter.set ((int) value ("filterType"), (int) value ("filterSlope"), value ("cutoff"), value ("reso"), rate);
             std::vector<float> click ((size_t) length);
             for (int n = 0; n < length; ++n) click[(size_t) n] = filter.tick (n == 0 ? 1.0f : 0.0f);
             juce::Path p;
             for (int i = 0; i <= points; ++i)
             {
                 const double hz = 30.0 * std::pow (600.0, (double) i / points), w = kTwoPi * hz / rate;    // 30 Hz to 18 kHz
                 double re = 0, im = 0, c = 1, s = 0;
                 const double cw = std::cos (w), sw = std::sin (w);
                 for (int n = 0; n < length; ++n)
                 {
                     re += click[(size_t) n] * c; im += click[(size_t) n] * s;
                     const double next = c * cw - s * sw; s = s * cw + c * sw; c = next;
                 }
                 const float db = juce::jlimit (-36.0f, 22.0f, (float) juce::Decibels::gainToDecibels (std::sqrt (re * re + im * im), -100.0));
                 const float px = a.getX() + a.getWidth() * (float) i / points, py = juce::jmap (db, -36.0f, 22.0f, a.getBottom(), a.getY());
                 if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
             }
             shade (g, p, a.getX(), a.getRight(), a.getBottom());
             glow (g, p, accent, 1.6f);
         });
}

void LayerPanel::chooseFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Load a recording", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    const juce::Component::SafePointer<LayerPanel> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe] (const juce::FileChooser& fc)
                          {
                              if (safe != nullptr && fc.getResult().existsAsFile()) safe->open (fc.getResult());
                          });
}

void LayerPanel::open (const juce::File& file) { proc.loadSample (index, file); }

void LayerPanel::addWaveControls()
{
    addAndMakeVisible (waveMenu); waveMenu.setBounds (24, 272, 150, 24);
    addAndMakeVisible (import); import.setBounds (272, 272, 86, 24);
    addAndMakeVisible (remove); remove.setBounds (364, 272, 80, 24);
    addAndMakeVisible (fileName); fileName.setBounds (450, 272, 278, 24);
    fileName.setFont (juce::FontOptions (13.0f));

    auto* param = proc.state.getParameter (prefix (index) + "wave");
    waveLink = std::make_unique<juce::ParameterAttachment> (*param, [this] (float) { showWave(); });
    waveMenu.fill = [this] { fillWaveMenu(); showWave(); };
    waveMenu.onChange = [this]
    {
        const int id = waveMenu.getSelectedId();
        if (id <= 0) return;
        note.clear();
        if (id <= kWaves)
        {
            proc.useBuiltInWave (index);
            waveLink->setValueAsCompleteGesture ((float) (id - 1));
        }
        else if (! proc.loadWavetable (index, listed[id - 100]))
            note = "Can't load " + listed[id - 100].getFileName();
        timerCallback();
    };

    import.onClick = [this]
    {
        juce::PopupMenu m;
        const juce::Component::SafePointer<LayerPanel> safe (this);
        m.addItem ("Import files...", [safe] { if (safe != nullptr) safe->chooseImport (false); });
        m.addItem ("Import a folder...", [safe] { if (safe != nullptr) safe->chooseImport (true); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (import));
    };
    remove.onClick = [this] { chooseDelete(); };

    fillWaveMenu();
    startTimerHz (4);
    timerCallback();
}

juce::File LayerPanel::wavePath() const
{
    const auto path = proc.state.state.getProperty (prefix (index) + "wavePath").toString();
    return path.isEmpty() ? juce::File() : juce::File (path);
}

void LayerPanel::fillWaveMenu()
{
    waveMenu.clear (juce::dontSendNotification);
    waveMenu.addSectionHeading ("Built-in");
    for (int i = 0; i < kWaves; ++i) waveMenu.addItem (waveName (i), i + 1);

    listed = library::tables();
    if (listed.isEmpty()) return;
    waveMenu.addSectionHeading ("Imported");
    std::map<juce::String, juce::PopupMenu> groups;
    for (int i = 0; i < listed.size(); ++i)
    {
        const auto folder = listed[i].getParentDirectory();
        const auto name = listed[i].getFileNameWithoutExtension();
        if (folder == library::root()) waveMenu.addItem (name, 100 + i);
        else groups[folder.getRelativePathFrom (library::root())].addItem (100 + i, name);
    }
    for (auto& g : groups) waveMenu.getRootMenu()->addSubMenu (g.first, g.second);
}

// make the menu show what the layer is really playing
void LayerPanel::showWave()
{
    const auto file = wavePath();
    const bool loaded = proc.layer (index).wave.get() != nullptr;
    if (file == juce::File())
        waveMenu.setSelectedId (1 + (int) proc.state.getRawParameterValue (prefix (index) + "wave")->load(), juce::dontSendNotification);
    else if (loaded && listed.contains (file))
        waveMenu.setSelectedId (100 + listed.indexOf (file), juce::dontSendNotification);
    else
        waveMenu.setText ((loaded ? "" : "Missing: ") + file.getFileNameWithoutExtension(), juce::dontSendNotification);
}

void LayerPanel::chooseImport (bool folder)
{
    chooser = std::make_unique<juce::FileChooser> (folder ? "Import a folder of wavetables" : "Import wavetables",
                                                   juce::File(), folder ? juce::String() : juce::String ("*.wav"));
    const juce::Component::SafePointer<LayerPanel> safe (this);
    const int flags = juce::FileBrowserComponent::openMode
                      | (folder ? juce::FileBrowserComponent::canSelectDirectories
                                : juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems);
    chooser->launchAsync (flags, [safe] (const juce::FileChooser& fc)
                          { if (safe != nullptr && ! fc.getResults().isEmpty()) safe->importFiles (fc.getResults()); });
}

void LayerPanel::importFiles (const juce::Array<juce::File>& sources)
{
    juce::MouseCursor::showWaitCursor();
    const auto result = library::import (sources);
    juce::MouseCursor::hideWaitCursor();

    fillWaveMenu();
    if (result.files.size() == 1) proc.loadWavetable (index, result.files[0]);    // one file: play it straight away
    note = result.refused.isEmpty() ? "Imported " + juce::String (result.files.size())
         : result.files.isEmpty() && result.refused.size() == 1 ? result.refused[0]
         : "Imported " + juce::String (result.files.size()) + ", skipped " + juce::String (result.refused.size());
    if (result.files.isEmpty() && result.refused.isEmpty()) note = "No WAV files found";
    timerCallback();
}

void LayerPanel::chooseDelete()
{
    const auto file = wavePath();
    if (! library::contains (file)) return;

    juce::PopupMenu m;
    const juce::Component::SafePointer<LayerPanel> safe (this);
    const auto name = file.getFileNameWithoutExtension();
    m.addItem ("Delete \"" + name + "\"", [safe, file, name] { if (safe != nullptr) safe->confirmDelete (file, "\"" + name + "\""); });
    const auto folder = file.getParentDirectory();
    if (library::contains (folder))
    {
        const int count = folder.getNumberOfChildFiles (juce::File::findFiles, "*.wav");
        const auto what = "the folder \"" + folder.getFileName() + "\" (" + juce::String (count) + " tables)";
        m.addItem ("Delete " + what, [safe, folder, what] { if (safe != nullptr) safe->confirmDelete (folder, what); });
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (remove));
}

void LayerPanel::confirmDelete (const juce::File& target, const juce::String& what)
{
    const juce::Component::SafePointer<LayerPanel> safe (this);
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::WarningIcon)
                                      .withTitle ("Delete from library")
                                      .withMessage ("Move " + what + " to the recycle bin? Projects that use it will play a built-in wave instead.")
                                      .withButton ("Delete").withButton ("Cancel")
                                      .withAssociatedComponent (this),
                                  [safe, target] (int button)
                                  {
                                      if (safe == nullptr || button != 1) return;
                                      safe->note = safe->proc.deleteFromLibrary (target) ? "Deleted" : "Could not delete it";
                                      safe->fillWaveMenu();
                                      safe->timerCallback();
                                  });
}

void LayerPanel::timerCallback()
{
    if (! usesFile (index))
    {
        const auto file = wavePath();
        auto& wave = proc.layer (index).wave;
        if (! waveMenu.isPopupActive()) showWave();
        remove.setEnabled (library::contains (file) && file.existsAsFile());
        juce::String status = note;
        if (status.isEmpty() && file != juce::File())
            status = wave.get() != nullptr ? wave.describe() : wave.describe() + " (using built-in)";
        fileName.setText (status, juce::dontSendNotification);
        return;
    }
    fileName.setText (proc.layer (index).sample.describe(), juce::dontSendNotification);
}

void LayerPanel::filesDropped (const juce::StringArray& files, int, int)
{
    if (files.isEmpty()) return;
    if (usesFile (index)) { open (juce::File (files[0])); return; }
    juce::Array<juce::File> dropped;    // files or folders, imported into the library
    for (const auto& f : files) dropped.add (juce::File (f));
    importFiles (dropped);
}

void LayerPanel::paint (juce::Graphics& g)
{
    for (const auto& s : sections)
    {
        const juce::Rectangle<float> r ((float) s.x, (float) s.y, (float) s.w, (float) s.h);
        g.setGradientFill ({ card, 0, r.getY(), card.darker (0.18f), 0, r.getBottom(), false });
        g.fillRoundedRectangle (r, 10);
        g.setColour (edge);   g.drawRoundedRectangle (r.reduced (0.5f), 10, 1.0f);
        g.setColour (accent); g.fillRoundedRectangle (r.getX() + 12, r.getY() + 8, 3.0f, 12.0f, 1.5f);
        g.setColour (dim);  g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (s.title, s.x + 21, s.y + 6, s.w - 30, 16, juce::Justification::centredLeft);
    }
    g.setColour (dim); g.setFont (juce::FontOptions (11.0f));
    g.drawText ("Drag a cell up or down, double-click to clear", 700, 320, 396, 16, juce::Justification::centredRight);
    g.setColour (text); g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    const auto fixed = fixedNames (index);
    for (int d = 0; d < kFixed; ++d)
        g.drawText (fixed[d], gridX + d * cellW, gridY - 30, cellW, 24, juce::Justification::centred);
    g.setColour (dim); g.setFont (juce::FontOptions (13.0f));
    for (int s = 0; s < kSources; ++s)
        g.drawText (sourceNames[s], 328, gridY + s * cellH, gridX - 334, cellH, juce::Justification::centredRight);
}

LayerStrip::LayerStrip (DriftfieldProcessor& pr, int i)
{
    const auto pre = prefix (i);
    name.setButtonText (layerNames[i]);
    addAndMakeVisible (name); name.setBounds (8, 8, 100, 24);
    addAndMakeVisible (on); on.setBounds (112, 8, 52, 24);
    onLink = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (pr.state, pre + "on", on);
    level.setColour (juce::Slider::trackColourId, layerColours[i]);
    pan.getProperties().set ("noFill", true);
    for (auto* s : { &level, &pan })
    {
        s->setSliderStyle (juce::Slider::LinearHorizontal);
        s->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        addAndMakeVisible (*s);
    }
    level.setBounds (4, 36, 144, 20);
    pan.setBounds (150, 36, 58, 20);
    pan.setDoubleClickReturnValue (true, 0.0);
    panName.control (pan);
    panName.setText ("PAN", juce::dontSendNotification);
    panName.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    panName.setColour (juce::Label::textColourId, dim);
    panName.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (panName); panName.setBounds (156, 12, 46, 18);
    levelLink = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (pr.state, pre + "level", level);
    panLink = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (pr.state, pre + "pan", pan);
}

void LayerStrip::setSelected (bool selected)
{
    name.setToggleState (selected, juce::dontSendNotification);
    getProperties().set ("selected", selected);
    repaint();
}

void LayerStrip::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (card); g.fillRoundedRectangle (r, 10);
    const bool selected = getProperties()["selected"];
    g.setColour (selected ? accent : edge); g.drawRoundedRectangle (r.reduced (0.75f), 10, selected ? 1.5f : 1.0f);
}

PresetBar::PresetBar (DriftfieldProcessor& pr) : proc (pr)
{
    for (auto* c : std::initializer_list<juce::Component*> { &previous, &menu, &next, &saveAs, &remove }) addAndMakeVisible (c);
    menu.fill = [this] { fill(); show(); };
    menu.onChange = [this] { if (menu.getSelectedId() > 0) pick (menu.getSelectedId()); };
    previous.onClick = [this] { step (-1); };
    next.onClick = [this] { step (1); };
    saveAs.onClick = [this] { save(); };
    remove.onClick = [this] { confirmDelete(); };
    fill();
    show();
    startTimerHz (4);
}

void PresetBar::resized()
{
    previous.setBounds (0, 0, 28, getHeight()); menu.setBounds (32, 0, 200, getHeight()); next.setBounds (236, 0, 28, getHeight());
    saveAs.setBounds (270, 0, 60, getHeight()); remove.setBounds (336, 0, 60, getHeight());
}

// ids: factory presets from 1, the user's from 1000
void PresetBar::fill()
{
    menu.clear (juce::dontSendNotification);
    menu.addSectionHeading ("Factory");
    const auto& factory = presets::factory();
    for (int i = 0; i < (int) factory.size(); ++i) menu.addItem (factory[(size_t) i].name, i + 1);
    listed = presets::userPresets();
    if (listed.isEmpty()) return;
    menu.addSectionHeading ("Yours");
    for (int i = 0; i < listed.size(); ++i) menu.addItem (listed[i].getFileNameWithoutExtension(), 1000 + i);
}

void PresetBar::show()
{
    const auto file = proc.presetFile();
    remove.setEnabled (file != juce::File() && file.existsAsFile() && file.isAChildOf (presets::root()));
    int id = 0;
    if (file == juce::File())
    {
        const auto& factory = presets::factory();
        for (int i = 0; i < (int) factory.size(); ++i)
            if (proc.presetName() == factory[(size_t) i].name) id = i + 1;
    }
    else if (listed.contains (file)) id = 1000 + listed.indexOf (file);

    if (problem.isNotEmpty()) menu.setText (problem, juce::dontSendNotification);
    else if (id > 0) menu.setSelectedId (id, juce::dontSendNotification);
    else menu.setText (proc.presetName(), juce::dontSendNotification);
}

void PresetBar::pick (int id)
{
    problem.clear();
    if (id < 1000) proc.loadFactoryPreset (id - 1);
    else if (! proc.loadPreset (listed[id - 1000])) problem = "Can't load " + listed[id - 1000].getFileNameWithoutExtension();
    show();
}

void PresetBar::step (int by)
{
    fill();
    const int factory = (int) presets::factory().size(), total = factory + listed.size();
    const auto file = proc.presetFile();
    int at = 0;
    if (file != juce::File()) at = factory + listed.indexOf (file);
    else for (int i = 0; i < factory; ++i) if (proc.presetName() == presets::factory()[(size_t) i].name) at = i;
    at = (at + by + total) % total;
    pick (at < factory ? at + 1 : 1000 + at - factory);
}

void PresetBar::save()
{
    presets::root().createDirectory();
    const auto current = proc.presetFile();
    const auto start = current != juce::File() ? current : presets::root().getChildFile (juce::String ("My Preset") + presets::extension);
    chooser = std::make_unique<juce::FileChooser> ("Save preset", start, juce::String ("*") + presets::extension);
    const juce::Component::SafePointer<PresetBar> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr || fc.getResult() == juce::File()) return;
                              const auto file = fc.getResult().withFileExtension (presets::extension);
                              safe->problem = safe->proc.savePreset (file) ? juce::String() : "Could not save";
                              safe->fill();
                              safe->show();
                          });
}

void PresetBar::confirmDelete()
{
    const auto file = proc.presetFile();
    const juce::Component::SafePointer<PresetBar> safe (this);
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::WarningIcon)
                                      .withTitle ("Delete preset")
                                      .withMessage ("Move \"" + file.getFileNameWithoutExtension() + "\" to the recycle bin? The sound stays loaded.")
                                      .withButton ("Delete").withButton ("Cancel")
                                      .withAssociatedComponent (this),
                                  [safe, file] (int button)
                                  {
                                      if (safe == nullptr || button != 1) return;
                                      safe->problem = file.moveToTrash() ? juce::String() : "Could not delete";
                                      safe->fill();
                                      safe->show();
                                  });
}

Panel::Panel (DriftfieldProcessor& pr)
    : presetBar (pr), keys (pr.keyboard)
{
    setLookAndFeel (&look);
    for (int i = 0; i < kLayers; ++i)
    {
        auto* page = pages.add (new LayerPanel (pr, i));
        page->setBounds (0, 0, W, 756);
        addChildComponent (page);
    }
    for (int i = 0; i < kLayers; ++i)     // after the pages, so they sit on top
    {
        auto* strip = strips.add (new LayerStrip (pr, i));
        strip->setBounds (12 + i * 221, 48, 212, 60);
        strip->name.onClick = [this, i] { show (i); };
        addAndMakeVisible (strip);
    }

    volume.setSliderStyle (juce::Slider::LinearHorizontal);
    volume.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    volume.setPopupDisplayEnabled (true, true, this);
    volumeLink = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (pr.state, "volume", volume);
    addAndMakeVisible (volume); volume.setBounds (900, 14, 208, 24);
    volumeName.control (volume);
    volumeName.setText ("MASTER", juce::dontSendNotification);
    volumeName.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    volumeName.setColour (juce::Label::textColourId, dim);
    volumeName.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (volumeName); volumeName.setBounds (790, 14, 104, 24);

    addAndMakeVisible (keys);
    keys.setKeyWidth (W / 36.0f);
    keys.setLowestVisibleKey (36);
    keys.setOctaveForMiddleC (4);    // the same numbering as the key range menus
    keys.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);
    keys.setColour (juce::MidiKeyboardComponent::upDownButtonBackgroundColourId, card);
    keys.setColour (juce::MidiKeyboardComponent::upDownButtonArrowColourId, accent);
    keys.setBounds (12, 762, W - 24, H - 768);
    addAndMakeVisible (presetBar); presetBar.setBounds (386, 14, 396, 24);
    setSize (W, H);
    show (0);
}

Panel::~Panel() { setLookAndFeel (nullptr); }

void Panel::show (int layer)
{
    for (int i = 0; i < kLayers; ++i)
    {
        pages[i]->setVisible (i == layer);
        strips[i]->setSelected (i == layer);
    }
}

void Panel::paint (juce::Graphics& g)
{
    g.fillAll (backdrop);
    g.setGradientFill ({ juce::Colour (0xff182a36), 220.0f, 0.0f, backdrop, 700.0f, 420.0f, true });
    g.fillAll();
    g.setColour (text); g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    g.drawText ("DRIFTFIELD", 16, 8, 300, 32, juce::Justification::centredLeft);
    g.setColour (accent); g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText ("AMBIENT LAYER SYNTHESISER", 196, 12, 300, 28, juce::Justification::centredLeft);
}

DriftfieldEditor::DriftfieldEditor (DriftfieldProcessor& pr) : AudioProcessorEditor (pr), panel (pr)
{
    addAndMakeVisible (panel);
    setResizable (true, true);
    setResizeLimits (W * 7 / 10, H * 7 / 10, W * 2, H * 2);
    getConstrainer()->setFixedAspectRatio ((double) W / H);
    setSize (W, H);
}

void DriftfieldEditor::resized()
{
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / W));
}

juce::AudioProcessorEditor* DriftfieldProcessor::createEditor() { return new DriftfieldEditor (*this); }
