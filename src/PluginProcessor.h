#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "SubSynth.h"

class AbissalProcessor : public juce::AudioProcessor
{
public:
    AbissalProcessor();

    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    void reset() override { synth.reset(); }
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Abissal"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 5.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    void loadPreset(int index);
    void randomise();
    int getPresetIndex() const;          // -1 = som sorteado

    static constexpr int scopeSize = 8192;
    std::array<std::atomic<float>, scopeSize> scope {};
    std::atomic<int> scopePos { 0 };
    std::atomic<float> peak { 0.0f };

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboard;

private:
    void setValue(const juce::String& id, float value);
    sub::Params readParams() const;
    void updateLfo();
    void handleMidi(const juce::MidiMessage&);

    static constexpr int osFactor = 4;
    sub::Synth synth;
    juce::dsp::Oversampling<float> oversampling { 1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true };
    juce::AudioBuffer<float> mono;
    double rate = 44100;
    struct Raw { std::atomic<float> *wave1, *oct1, *level1, *wave2, *oct2, *level2, *detune, *fm, *clean, *pitchAmt,
        *pitchDecay, *click, *glide, *legato, *driveType, *drive, *cutoff, *reso, *envAmt, *envDecay, *lfoRate,
        *lfoShape, *lfoDest, *lfoDepth, *attack, *decay, *sustain, *release, *velSens, *gain; } r {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AbissalProcessor)
};
