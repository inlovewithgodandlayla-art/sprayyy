#pragma once
#include "PluginProcessor.h"
#include "UI.h"

class SprayEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SprayEditor (SprayProcessor&);
    ~SprayEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    juce::RangedAudioParameter& P (const char* id) { return *proc.apvts.getParameter (id); }

    SprayProcessor& proc;

    sp::GunView gun;
    sp::ToggleBar mSat, mPan, mRic, mPitch;
    sp::TriggerButton trig;
    sp::Knob chaosKnob, mixKnob, depthKnob;
    sp::Readout chaosRead, mixRead, depthRead;
    sp::ChoiceRow rateRow, panRateRow, shapeRow, ricRow, fireRow;

    juce::Rectangle<int> headerR, leftR, centerR, rightR, stateR, fireR;
    bool lastFiring = false;
    float lastChaos = 0.f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SprayEditor)
};
