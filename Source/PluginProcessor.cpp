#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

AudioProcessorValueTreeState::ParameterLayout SprayProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;

    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "chaos", 1 }, "Chaos",     NormalisableRange<float> (0.f, 1.f), 0.5f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 },   "Mix",       NormalisableRange<float> (0.f, 1.f), 1.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "depth", 1 }, "Pan Depth", NormalisableRange<float> (0.f, 1.f), 0.7f));

    l.add (std::make_unique<AudioParameterBool> (ParameterID { "trigger", 1 },    "Trigger",    false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "saturation", 1 }, "Saturation", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "autopan", 1 },    "Auto Pan",   false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "ricochet", 1 },   "Ricochet",   false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "pitchdrop", 1 },  "Pitch Drop", false));

    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "firemode", 1 }, "Fire Mode",     StringArray { "Automatic", "Rapid", "Random", "Full Spin" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "rate", 1 },     "Trigger Rate",  StringArray { "1/4", "1/8", "1/16", "1/32", "1/64" }, 3));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "panrate", 1 },  "Auto Pan Rate", StringArray { "1/1", "1/2", "1/4", "1/8", "1/16" }, 2));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "panshape", 1 }, "Pan Shape",     StringArray { "Smooth", "Hard" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "rictime", 1 },  "Ricochet Time", StringArray { "1/32", "1/16", "1/8", "1/4" }, 2));
    return l;
}

SprayProcessor::SprayProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "SPRAY_STATE", createLayout())
{
    pChaos    = apvts.getRawParameterValue ("chaos");
    pMix      = apvts.getRawParameterValue ("mix");
    pDepth    = apvts.getRawParameterValue ("depth");
    pTrigger  = apvts.getRawParameterValue ("trigger");
    pSat      = apvts.getRawParameterValue ("saturation");
    pPan      = apvts.getRawParameterValue ("autopan");
    pRic      = apvts.getRawParameterValue ("ricochet");
    pPitch    = apvts.getRawParameterValue ("pitchdrop");
    pRate     = apvts.getRawParameterValue ("rate");
    pPanRate  = apvts.getRawParameterValue ("panrate");
    pShape    = apvts.getRawParameterValue ("panshape");
    pRicTime  = apvts.getRawParameterValue ("rictime");
    pFireMode = apvts.getRawParameterValue ("firemode");
    noteEvents.reserve (512);
}

bool SprayProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == AudioChannelSet::stereo()
        && layouts.getMainInputChannelSet() == layouts.getMainOutputChannelSet();
}

void SprayProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
}

void SprayProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    if (buffer.getNumChannels() < 2) return;

    spray::Params p;
    p.chaos      = pChaos->load();
    p.mix        = pMix->load();
    p.depth      = pDepth->load();
    p.saturation = pSat->load()   > 0.5f;
    p.autoPan    = pPan->load()   > 0.5f;
    p.ricochet   = pRic->load()   > 0.5f;
    p.pitchDrop  = pPitch->load() > 0.5f;
    p.rate       = (int) pRate->load();
    p.panRate    = (int) pPanRate->load();
    p.panShape   = (int) pShape->load();
    p.ricTime    = (int) pRicTime->load();
    p.fireMode   = (int) pFireMode->load();

    double bpm = 120.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm())
                bpm = *b;
    p.bpm = bpm;

    // MIDI notes -> sample-accurate trigger events
    noteEvents.clear();
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn())                                 noteEvents.push_back ({ meta.samplePosition,  1 });
        else if (m.isNoteOff())                           noteEvents.push_back ({ meta.samplePosition, -1 });
        else if (m.isAllNotesOff() || m.isAllSoundOff())  noteEvents.push_back ({ meta.samplePosition,  0 });
    }

    engine.processBlock (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples(),
                         noteEvents.data(), (int) noteEvents.size(), pTrigger->load() > 0.5f, p);
}

AudioProcessorEditor* SprayProcessor::createEditor() { return new SprayEditor (*this); }

void SprayProcessor::getStateInformation (MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void SprayProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (ValueTree::fromXml (*xml));
    if (auto* t = apvts.getParameter ("trigger")) t->setValueNotifyingHost (0.f);
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SprayProcessor(); }
