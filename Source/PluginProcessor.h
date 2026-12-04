#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "SprayEngine.h"

class SprayProcessor : public juce::AudioProcessor
{
public:
    SprayProcessor();
    ~SprayProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SPRAY"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::AudioProcessorValueTreeState apvts;

    // The DSP engine. The GUI only READS its counters to animate the gun (visual only).
    spray::Engine engine;

private:
    std::atomic<float> *pChaos, *pMix, *pDepth, *pTrigger, *pSat, *pPan, *pRic, *pPitch,
                       *pRate, *pPanRate, *pShape, *pRicTime, *pFireMode;
    std::vector<spray::NoteEvent> noteEvents;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SprayProcessor)
};
