#include "PluginEditor.h"

namespace col
{
    const juce::Colour body (0xff2646b6), body2 (0xff1a338f), silk (0xfff4f1e9), led (0xffff6b4a), ink (0xff13246b), dim (0x33ffffff);
}

static const char* engineDesc[7][4] = {
    { "Micro-loops at 1x and 2x: an octave-up shimmer", "Loops at 1x and 1/2x: an octave-down shadow", "Every loop at 2x", "Stacked at 1/2x, 1x, 2x and 4x" },
    { "Long stretched grains, close together", "Dense short grains, widely scattered", "Grains at 1x and 2x", "Grains at 1x and 1/2x" },
    { "Linear repeats, the classic delay", "Dotted steps", "Syncopated cluster", "Triplet swing" },
    { "Glides between 1/2x and 1x", "Glides between 2x and 1/2x", "Glides between 1x and 2x", "Two loops gliding in opposite directions" },
    { "Drone loop that stretches and compresses", "Sub-octave drone with a slow filter sweep", "Drone through a resonant band-pass", "Each new note squeezes the loop, then it relaxes" },
    { "Repeats your latest note", "Two copies of the latest note, phasing", "Cascades through your recent notes", "Cascade plus double-speed grains" },
    { "Arpeggio from your recent notes", "Steps at varied speeds for pitch jumps", "A random filter on each step", "Bit-crushed steps" } };
static const char* engineName[7] = { "Mosaic", "Haze", "Pattern", "Glide", "Tunnel", "Strum", "Arp" };
static const int engineOrder[7] = { 0, 3, 1, 4, 5, 6, 2 };

MoteLook::MoteLook()
{
    setColour (juce::Label::textColourId, col::silk);
    setColour (juce::ComboBox::backgroundColourId, juce::Colour (0x33000000));
    setColour (juce::ComboBox::textColourId, col::silk);
    setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::arrowColourId, col::silk);
    setColour (juce::PopupMenu::backgroundColourId, col::body2);
    setColour (juce::PopupMenu::textColourId, col::silk);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, col::led);
    setColour (juce::TextButton::textColourOffId, col::silk);
    setColour (juce::TextButton::textColourOnId, col::ink);
}

void MoteLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&)
{
    const float r = juce::jmin (w, h) * .5f - 4.f, cx = x + w * .5f, cy = y + h * .5f;
    juce::Path track; track.addCentredArc (cx, cy, r, r, 0, a0, a1, true);
    g.setColour (col::dim); g.strokePath (track, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const float a = a0 + pos * (a1 - a0);
    juce::Path val; val.addCentredArc (cx, cy, r, r, 0, a0, a, true);
    g.setColour (col::led); g.strokePath (val, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const float cr = r * .68f;
    g.setColour (col::silk); g.fillEllipse (cx - cr, cy - cr, cr * 2, cr * 2);
    juce::Path ptr; ptr.addRoundedRectangle (-1.6f, -cr * .92f, 3.2f, cr * .62f, 1.6f);
    g.setColour (col::ink); g.fillPath (ptr, juce::AffineTransform::rotation (a).translated (cx, cy));
}

void MoteLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.5f);
    const bool on = b.getToggleState();
    g.setColour (on ? col::silk : juce::Colour (down ? 0x55000000 : over ? 0x44000000 : 0x2a000000));
    g.fillRoundedRectangle (r, 9.f);
}

void MoteLook::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (2.f);
    juce::ColourGradient grad (juce::Colour (0xffe9edf6), 0, r.getY(), juce::Colour (0xffb9c1d6), 0, r.getBottom(), false);
    g.setGradientFill (grad); g.fillRoundedRectangle (r, 11.f);
    if (over) { g.setColour (juce::Colour (0x14000000)); g.fillRoundedRectangle (r, 11.f); }
    const float d = 9.f; auto led = juce::Rectangle<float> (r.getX() + 12.f, r.getCentreY() - d * .5f, d, d);
    if (b.getToggleState()) { g.setColour (col::led.withAlpha (.35f)); g.fillEllipse (led.expanded (4.f)); g.setColour (col::led); }
    else g.setColour (juce::Colour (0xff56607e));
    g.fillEllipse (led);
    g.setColour (col::ink); g.setFont (juce::FontOptions (14.f, juce::Font::bold));
    g.drawText (b.getButtonText(), r.withTrimmedLeft (28.f), juce::Justification::centredLeft);
}

MoteEditor::MoteEditor (MoteProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&look);
    auto& vts = proc.apvts;

    title.setText ("Mote", juce::dontSendNotification);
    title.setFont (juce::FontOptions (26.f, juce::Font::bold));
    addAndMakeVisible (title);

    for (int k = 0; k < 7; ++k) {
        const int e = engineOrder[k];
        auto* b = engineButtons.add (new juce::TextButton (engineName[e]));
        b->setClickingTogglesState (false);
        b->onClick = [this, e] { setChoice ("engine", e); };
        addAndMakeVisible (b);
    }
    for (int v = 0; v < 4; ++v) {
        auto* b = variationButtons.add (new juce::TextButton (juce::String::charToString ((juce::juce_wchar) ('A' + v))));
        b->onClick = [this, v] { setChoice ("variation", v); };
        addAndMakeVisible (b);
    }

    auto makeKnobs = [&] (std::vector<Knob>& dst, std::initializer_list<std::pair<const char*, const char*>> defs)
    {
        for (auto& d : defs) {
            Knob k;
            k.s = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
            k.s->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 16);
            k.s->setColour (juce::Slider::textBoxTextColourId, col::silk.withAlpha (.8f));
            k.s->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            k.l = std::make_unique<juce::Label> (juce::String(), d.second);
            k.l->setJustificationType (juce::Justification::centred);
            k.l->setFont (juce::FontOptions (13.5f, juce::Font::bold));
            k.a = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (vts, d.first, *k.s);
            addAndMakeVisible (*k.s); addAndMakeVisible (*k.l);
            dst.push_back (std::move (k));
        }
    };
    makeKnobs (mainKnobs, { { "activity", "Activity" }, { "repeats", "Repeats" }, { "shape", "Shape" }, { "filter", "Filter" },
                            { "mix", "Mix" }, { "bpm", "Time" }, { "space", "Space" } });
    makeKnobs (altKnobs, { { "resonance", "Resonance" }, { "fxlevel", "FX level" }, { "moddepth", "Mod depth" }, { "modrate", "Mod rate" },
                           { "revtime", "Reverb time" }, { "looplevel", "Loop level" } });

    auto combo = [&] (juce::ComboBox& c, std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>& att, const char* id)
    {
        if (auto* prm = dynamic_cast<juce::AudioParameterChoice*> (vts.getParameter (id))) c.addItemList (prm->choices, 1);
        att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (vts, id, c);
        addAndMakeVisible (c);
    };
    combo (subdiv, subdivAtt, "subdiv"); combo (revmode, revmodeAtt, "revmode"); combo (loopspeed, loopspeedAtt, "loopspeed");

    for (auto& t : std::initializer_list<std::pair<const char*, const char*>> { { "hold", "Hold" }, { "reverse", "Reverse" }, { "fxbypass", "Bypass" },
                                                                               { "sync", "Sync" }, { "loopreverse", "Loop rev" } }) {
        auto* b = toggles.add (new juce::ToggleButton (t.second));
        toggleAtt.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (vts, t.first, *b));
        addAndMakeVisible (b);
    }

    recBtn.onClick = [this] { pressTrigger ("looprec"); };
    stopBtn.onClick = [this] { pressTrigger ("loopstop"); };
    eraseBtn.onClick = [this] { pressTrigger ("looperase"); };
    addAndMakeVisible (recBtn); addAndMakeVisible (stopBtn); addAndMakeVisible (eraseBtn);

    desc.setFont (juce::FontOptions (13.5f)); desc.setColour (juce::Label::textColourId, col::silk.withAlpha (.85f));
    addAndMakeVisible (desc);
    loopLabel.setFont (juce::FontOptions (13.5f)); loopLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (loopLabel);

    setSize (820, 486);
    timerCallback();
    startTimerHz (15);
}

MoteEditor::~MoteEditor() { stopTimer(); setLookAndFeel (nullptr); }

void MoteEditor::setChoice (const char* id, int index)
{
    if (auto* prm = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (id))) {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) index));
        prm->endChangeGesture();
    }
}

void MoteEditor::pressTrigger (const char* id)
{
    if (auto* prm = proc.apvts.getParameter (id)) {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->getValue() > .5f ? 0.f : 1.f);
        prm->endChangeGesture();
    }
}

void MoteEditor::timerCallback()
{
    const int e = (int) proc.apvts.getRawParameterValue ("engine")->load();
    const int v = (int) proc.apvts.getRawParameterValue ("variation")->load();
    for (int k = 0; k < 7; ++k) engineButtons[k]->setToggleState (engineOrder[k] == e, juce::dontSendNotification);
    for (int k = 0; k < 4; ++k) variationButtons[k]->setToggleState (k == v, juce::dontSendNotification);
    desc.setText (juce::String (engineName[e]) + " " + juce::String::charToString ((juce::juce_wchar) ('A' + v)) + ": " + engineDesc[e][v],
                  juce::dontSendNotification);
    static const char* states[5] = { "Looper empty", "Recording", "Playing", "Overdubbing", "Stopped" };
    static const char* next[5] = { "Record", "Play", "Overdub", "Play", "Play" };
    const int ls = juce::jlimit (0, 4, proc.loopState.load());
    loopLabel.setText (states[ls], juce::dontSendNotification);
    recBtn.setButtonText (next[ls]);
    repaint();
}

void MoteEditor::paint (juce::Graphics& g)
{
    juce::ColourGradient grad (col::body, 0, 0, col::body2, (float) getWidth(), (float) getHeight(), false);
    g.setGradientFill (grad); g.fillAll();
    g.setColour (col::silk.withAlpha (.16f));
    g.drawHorizontalLine (227, 22.f, (float) getWidth() - 22.f);
    g.setColour (col::silk.withAlpha (.7f)); g.setFont (juce::FontOptions (12.5f));
    g.drawText ("Subdivision", 22, 342, 120, 14, juce::Justification::left);
    g.drawText ("Reverb", 162, 342, 120, 14, juce::Justification::left);
    g.drawText ("Loop speed", 302, 342, 120, 14, juce::Justification::left);
    const float tb = proc.hostBpm.load();
    if (tb > 0 && proc.apvts.getRawParameterValue ("sync")->load() > .5f)
        g.drawText ("Logic tempo " + juce::String (tb, 1) + " bpm", getWidth() - 222, 22, 200, 16, juce::Justification::right);
}

void MoteEditor::resized()
{
    auto r = getLocalBounds().reduced (22, 16);
    auto top = r.removeFromTop (34);
    title.setBounds (top.removeFromLeft (90));
    for (auto* b : engineButtons) b->setBounds (top.removeFromLeft (70).reduced (2, 0));
    r.removeFromTop (8);
    auto vrow = r.removeFromTop (30);
    for (auto* b : variationButtons) b->setBounds (vrow.removeFromLeft (40).reduced (2, 0));
    vrow.removeFromLeft (14); desc.setBounds (vrow);
    r.removeFromTop (14);
    auto layoutKnobs = [] (std::vector<Knob>& ks, juce::Rectangle<int> area, int labelH)
    {
        const int cw = area.getWidth() / (int) ks.size();
        for (auto& k : ks) { auto c = area.removeFromLeft (cw); k.l->setBounds (c.removeFromBottom (labelH)); k.s->setBounds (c); }
    };
    layoutKnobs (mainKnobs, r.removeFromTop (118), 18);
    r.removeFromTop (14);
    layoutKnobs (altKnobs, r.removeFromTop (94), 18);
    r.removeFromTop (12);
    auto combos = r.removeFromTop (54).withTrimmedTop (18);
    subdiv.setBounds (combos.removeFromLeft (128).withHeight (32)); combos.removeFromLeft (12);
    revmode.setBounds (combos.removeFromLeft (128).withHeight (32)); combos.removeFromLeft (12);
    loopspeed.setBounds (combos.removeFromLeft (128).withHeight (32)); combos.removeFromLeft (18);
    recBtn.setBounds (combos.removeFromLeft (88).withHeight (32)); combos.removeFromLeft (6);
    stopBtn.setBounds (combos.removeFromLeft (70).withHeight (32)); combos.removeFromLeft (6);
    eraseBtn.setBounds (combos.removeFromLeft (70).withHeight (32));
    loopLabel.setBounds (combos.withHeight (32));
    r.removeFromTop (10);
    auto feet = r.removeFromTop (48);
    const int fw = feet.getWidth() / toggles.size();
    for (auto* t : toggles) t->setBounds (feet.removeFromLeft (fw).reduced (4, 0));
}
