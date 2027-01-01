#include "plugin/PluginProcessor.h"

#include "plugin/StringVoice.h"

namespace uvms
{

namespace
{
    constexpr int numVoices = 16;
    constexpr int stringsPerVoice = 1;

    namespace ParamID
    {
        constexpr auto excitation = "excitation";
        constexpr auto decay = "decay";
        constexpr auto release = "release";
        constexpr auto damping = "damping";
        constexpr auto pickPosition = "pickPosition";
        constexpr auto bodyAmount = "bodyAmount";
        constexpr auto bodySize = "bodySize";
        constexpr auto gain = "gain";
    }

    juce::NormalisableRange<float> skewedRange (float start, float end, float centre)
    {
        juce::NormalisableRange<float> range (start, end);
        range.setSkewForCentre (centre);
        return range;
    }
}

PluginProcessor::PluginProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    excitationParam = parameters.getRawParameterValue (ParamID::excitation);
    decayParam = parameters.getRawParameterValue (ParamID::decay);
    releaseParam = parameters.getRawParameterValue (ParamID::release);
    dampingParam = parameters.getRawParameterValue (ParamID::damping);
    pickPositionParam = parameters.getRawParameterValue (ParamID::pickPosition);
    bodyAmountParam = parameters.getRawParameterValue (ParamID::bodyAmount);
    bodySizeParam = parameters.getRawParameterValue (ParamID::bodySize);
    gainParam = parameters.getRawParameterValue (ParamID::gain);

    synth.addSound (new StringSound());

    for (int i = 0; i < numVoices; ++i)
        synth.addVoice (new StringVoice (stringsPerVoice));
}

juce::AudioProcessorValueTreeState::ParameterLayout PluginProcessor::createParameterLayout()
{
    using Float = juce::AudioParameterFloat;
    using Attributes = juce::AudioParameterFloatAttributes;

    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // 並び順は dsp::Excitation と一致させること
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ParamID::excitation, 1 }, "Excitation",
                                                              juce::StringArray { "Pluck", "Noise" }, 0));

    layout.add (std::make_unique<Float> (juce::ParameterID { ParamID::decay, 1 }, "Decay",
                                         skewedRange (0.1f, 20.0f, 3.0f), 4.0f,
                                         Attributes().withLabel ("s")));

    layout.add (std::make_unique<Float> (juce::ParameterID { ParamID::release, 1 }, "Release",
                                         skewedRange (0.01f, 2.0f, 0.2f), 0.15f,
                                         Attributes().withLabel ("s")));

    layout.add (std::make_unique<Float> (juce::ParameterID { ParamID::damping, 1 }, "Damping",
                                         juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f));

    layout.add (std::make_unique<Float> (juce::ParameterID { ParamID::pickPosition, 1 }, "Pick Position",
                                         juce::NormalisableRange<float> (0.02f, 0.5f), 0.2f));

    layout.add (std::make_unique<Float> (juce::ParameterID { ParamID::bodyAmount, 1 }, "Body",
                                         juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f));

    layout.add (std::make_unique<Float> (juce::ParameterID { ParamID::bodySize, 1 }, "Body Size",
                                         skewedRange (0.5f, 2.0f, 1.0f), 1.0f));

    layout.add (std::make_unique<Float> (juce::ParameterID { ParamID::gain, 1 }, "Gain",
                                         juce::NormalisableRange<float> (-36.0f, 6.0f), -6.0f,
                                         Attributes().withLabel ("dB")));

    return layout;
}

void PluginProcessor::prepareToPlay (double sampleRate, int)
{
    synth.setCurrentPlaybackSampleRate (sampleRate);

    for (int i = 0; i < synth.getNumVoices(); ++i)
        if (auto* voice = dynamic_cast<StringVoice*> (synth.getVoice (i)))
            voice->prepare (sampleRate);

    body.setParams ({ bodyAmountParam->load(), bodySizeParam->load() });
    body.prepare (sampleRate);

    outputGain.reset (sampleRate, 0.02);
    outputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (gainParam->load()));
}

bool PluginProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& output = layouts.getMainOutputChannelSet();
    return output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo();
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    buffer.clear();

    dsp::StringParams params;
    params.excitation = excitationParam->load() < 0.5f ? dsp::Excitation::pluck : dsp::Excitation::noise;
    params.decaySeconds = decayParam->load();
    params.releaseSeconds = releaseParam->load();
    params.damping = dampingParam->load();
    params.pickPosition = pickPositionParam->load();

    for (int i = 0; i < synth.getNumVoices(); ++i)
        if (auto* voice = dynamic_cast<StringVoice*> (synth.getVoice (i)))
            voice->setParams (params);

    synth.renderNextBlock (buffer, midiMessages, 0, buffer.getNumSamples());

    // 胴の共鳴。ボイスは全チャンネルに同じ信号を出すので、1 ch だけ処理して複製する。
    if (buffer.getNumChannels() > 0)
    {
        body.setParams ({ bodyAmountParam->load(), bodySizeParam->load() });
        body.process (buffer.getWritePointer (0), buffer.getNumSamples());

        for (int channel = 1; channel < buffer.getNumChannels(); ++channel)
            buffer.copyFrom (channel, 0, buffer, 0, 0, buffer.getNumSamples());
    }

    outputGain.setTargetValue (juce::Decibels::decibelsToGain (gainParam->load()));
    outputGain.applyGain (buffer, buffer.getNumSamples());
}

juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    // PoC の間は自動生成の汎用エディタを使う
    return new juce::GenericAudioProcessorEditor (*this);
}

void PluginProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (const auto xml = parameters.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void PluginProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (const auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (parameters.state.getType()))
            parameters.replaceState (juce::ValueTree::fromXml (*xml));
}

} // namespace uvms

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new uvms::PluginProcessor();
}
