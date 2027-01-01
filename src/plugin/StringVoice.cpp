#include "plugin/StringVoice.h"

#include <cmath>

namespace uvms
{

namespace
{
    constexpr double pitchBendRangeSemitones = 2.0;

    double wheelToSemitones (int wheelValue)
    {
        return pitchBendRangeSemitones * (static_cast<double> (wheelValue) - 8192.0) / 8192.0;
    }
}

StringVoice::StringVoice (int numStrings)
    : strings (static_cast<std::size_t> (juce::jmax (1, numStrings)))
{
}

void StringVoice::prepare (double sampleRate)
{
    for (auto& string : strings)
        string.prepare (sampleRate);
}

void StringVoice::setParams (const dsp::StringParams& params)
{
    for (auto& string : strings)
        string.setParams (params);
}

bool StringVoice::canPlaySound (juce::SynthesiserSound* sound)
{
    return dynamic_cast<StringSound*> (sound) != nullptr;
}

double StringVoice::currentFrequency() const
{
    return 440.0 * std::pow (2.0, (static_cast<double> (noteNumber) - 69.0 + pitchBendSemitones) / 12.0);
}

void StringVoice::startNote (int midiNoteNumber, float velocity, juce::SynthesiserSound*, int currentPitchWheelPosition)
{
    noteNumber = midiNoteNumber;
    pitchBendSemitones = wheelToSemitones (currentPitchWheelPosition);

    const auto frequency = currentFrequency();

    for (auto& string : strings)
        string.pluck (frequency, velocity);
}

void StringVoice::stopNote (float, bool allowTailOff)
{
    if (allowTailOff)
    {
        for (auto& string : strings)
            string.release();
    }
    else
    {
        for (auto& string : strings)
            string.reset();

        clearCurrentNote();
    }
}

void StringVoice::pitchWheelMoved (int newPitchWheelValue)
{
    pitchBendSemitones = wheelToSemitones (newPitchWheelValue);

    const auto frequency = currentFrequency();

    for (auto& string : strings)
        string.setFrequency (frequency);
}

void StringVoice::renderNextBlock (juce::AudioBuffer<float>& buffer, int startSample, int numSamples)
{
    if (! isVoiceActive())
        return;

    const auto numChannels = buffer.getNumChannels();
    auto anyActive = false;

    for (int i = 0; i < numSamples; ++i)
    {
        auto sample = 0.0f;

        for (auto& string : strings)
            sample += string.processSample();

        for (int channel = 0; channel < numChannels; ++channel)
            buffer.addSample (channel, startSample + i, sample);
    }

    for (auto& string : strings)
        anyActive = anyActive || string.isActive();

    if (! anyActive)
        clearCurrentNote();
}

} // namespace uvms
