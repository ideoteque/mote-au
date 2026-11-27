#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

static juce::StringArray engineNames() { return { "Mosaic", "Haze", "Pattern", "Glide", "Tunnel", "Strum", "Arp" }; }

APVTS::ParameterLayout MoteProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> ps;
    auto pct = [] (const String& id, const String& name, float def)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.f, 1.f), def,
            AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100)) + "%"; }));
    };
    ps.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "engine", 1 }, "Engine", engineNames(), 0));
    ps.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "variation", 1 }, "Variation", StringArray { "A", "B", "C", "D" }, 0));
    ps.push_back (pct ("activity", "Activity", .5f));
    ps.push_back (pct ("repeats", "Repeats", .4f));
    ps.push_back (pct ("shape", "Shape", .5f));
    ps.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "filter", 1 }, "Filter", NormalisableRange<float> (0.f, 1.f), 1.f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
        {
            if (v >= .985f) return String ("Open");
            const float f = 80.f * std::pow (2.f, v * 8.2f);
            return f >= 1000.f ? String (f / 1000.f, 1) + " kHz" : String (roundToInt (f)) + " Hz";
        })));
    ps.push_back (pct ("resonance", "Resonance", .2f));
    ps.push_back (pct ("mix", "Mix", .5f));
    ps.push_back (pct ("fxlevel", "FX Level", .62f));
    ps.push_back (pct ("space", "Space", .3f));
    ps.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "revtime", 1 }, "Reverb Time", NormalisableRange<float> (0.f, 1.f), .55f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (.3f * std::pow (60.f, v), 1) + " s"; })));
    ps.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "revmode", 1 }, "Reverb Mode", StringArray { "Room", "Dark", "Hall", "Ambient" }, 3));
    ps.push_back (std::make_unique<AudioParameterBool> (ParameterID { "sync", 1 }, "Sync to Logic Tempo", true));
    ps.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "bpm", 1 }, "Tempo", NormalisableRange<float> (40.f, 240.f, 1.f), 90.f,
        AudioParameterFloatAttributes().withLabel ("bpm")));
    ps.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "subdiv", 1 }, "Subdivision", StringArray { "1/4", "1/2", "Tap", "2x", "4x", "8x" }, 2));
    ps.push_back (pct ("moddepth", "Mod Depth", 0.f));
    ps.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "modrate", 1 }, "Mod Rate", NormalisableRange<float> (0.f, 1.f), .3f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (.05f * std::pow (160.f, v), 2) + " Hz"; })));
    ps.push_back (std::make_unique<AudioParameterBool> (ParameterID { "hold", 1 }, "Hold", false));
    ps.push_back (std::make_unique<AudioParameterBool> (ParameterID { "reverse", 1 }, "Reverse", false));
    ps.push_back (std::make_unique<AudioParameterBool> (ParameterID { "fxbypass", 1 }, "FX Bypass (trails)", false));
    ps.push_back (pct ("looplevel", "Loop Level", .8f));
    ps.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "loopspeed", 1 }, "Loop Speed", StringArray { "1/4", "1/2", "1", "2", "4" }, 2));
    ps.push_back (std::make_unique<AudioParameterBool> (ParameterID { "loopreverse", 1 }, "Loop Reverse", false));
    ps.push_back (std::make_unique<AudioParameterBool> (ParameterID { "looprec", 1 }, "Loop Rec/Play/Dub", false));
    ps.push_back (std::make_unique<AudioParameterBool> (ParameterID { "loopstop", 1 }, "Loop Stop", false));
    ps.push_back (std::make_unique<AudioParameterBool> (ParameterID { "looperase", 1 }, "Loop Erase", false));
    return { ps.begin(), ps.end() };
}

MoteProcessor::MoteProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MOTE", createLayout())
{
}

bool MoteProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo()) return false;
    return in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono();
}

void MoteProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate);
    scratch.setSize (2, std::max (1, samplesPerBlock));
    triggersPrimed = false;
}

void MoteProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0) return;

    auto f = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    auto& p = engine.p;
    p.eng = (int) f ("engine");
    p.v = (int) f ("variation");
    p.act = f ("activity"); p.rep = f ("repeats"); p.shape = f ("shape");
    p.filt = f ("filter"); p.res = f ("resonance"); p.mix = f ("mix"); p.vol = f ("fxlevel");
    p.space = f ("space"); p.rt = f ("revtime"); p.rm = (int) f ("revmode");
    p.sub = (int) f ("subdiv"); p.md = f ("moddepth"); p.mr = f ("modrate");
    p.hold = f ("hold") > .5f; p.rev = f ("reverse") > .5f; p.byp = f ("fxbypass") > .5f;
    p.ll = f ("looplevel"); p.lsp = (int) f ("loopspeed"); p.lrev = f ("loopreverse") > .5f;

    float bpm = f ("bpm");
    if (f ("sync") > .5f)
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                if (auto b = pos->getBpm()) { bpm = (float) *b; hostBpm.store (bpm); }
    p.bpm = juce::jlimit (20.f, 300.f, bpm);

    // Looper buttons: every change of a trigger parameter counts as one press.
    const bool rec = f ("looprec") > .5f, stop = f ("loopstop") > .5f, erase = f ("looperase") > .5f;
    if (triggersPrimed) {
        if (rec != lastRec) engine.cmd (MoteEngine::CmdRecPlay);
        if (stop != lastStop) engine.cmd (MoteEngine::CmdStop);
        if (erase != lastErase) engine.cmd (MoteEngine::CmdErase);
    }
    lastRec = rec; lastStop = stop; lastErase = erase; triggersPrimed = true;

    if (scratch.getNumSamples() < n) scratch.setSize (2, n, false, false, true);
    const int inCh = getTotalNumInputChannels();
    const float* inL = buffer.getReadPointer (0);
    const float* inR = inCh > 1 ? buffer.getReadPointer (1) : inL;
    float* oL = scratch.getWritePointer (0);
    float* oR = scratch.getWritePointer (1);
    engine.process (inL, inR, oL, oR, n);
    buffer.copyFrom (0, 0, scratch, 0, 0, n);
    if (buffer.getNumChannels() > 1) buffer.copyFrom (1, 0, scratch, 1, 0, n);
    loopState.store (engine.loopState());
}

void MoteProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, destData);
}

void MoteProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* MoteProcessor::createEditor() { return new MoteEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MoteProcessor(); }
