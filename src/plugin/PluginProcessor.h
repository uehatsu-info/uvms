#pragma once

#include "dsp/BodyResonator.h"

#include <juce_audio_utils/juce_audio_utils.h>

namespace uvms
{

class PluginProcessor final : public juce::AudioProcessor
{
public:
    PluginProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    juce::AudioProcessorValueTreeState parameters;
    juce::Synthesiser synth;
    dsp::BodyResonator body;  // 全ボイス共有の胴
    juce::SmoothedValue<float> outputGain;

    std::atomic<float>* excitationParam = nullptr;
    std::atomic<float>* decayParam = nullptr;
    std::atomic<float>* releaseParam = nullptr;
    std::atomic<float>* dampingParam = nullptr;
    std::atomic<float>* pickPositionParam = nullptr;
    std::atomic<float>* bodyAmountParam = nullptr;
    std::atomic<float>* bodySizeParam = nullptr;
    std::atomic<float>* gainParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};

} // namespace uvms
