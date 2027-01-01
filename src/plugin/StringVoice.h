#pragma once

#include "dsp/StringModel.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <vector>

namespace uvms
{

/** すべてのノートに反応するサウンド。 */
struct StringSound final : juce::SynthesiserSound
{
    bool appliesToNote (int) override { return true; }
    bool appliesToChannel (int) override { return true; }
};

/**
    1 ボイス = 1 ノート。内部に弦モデルを複数本持てる構造にしてある。
    現状は 1 本。複弦 (コース) や共鳴弦は strings を増やして対応する。
*/
class StringVoice final : public juce::SynthesiserVoice
{
public:
    explicit StringVoice (int numStrings = 1);

    void prepare (double sampleRate);
    void setParams (const dsp::StringParams& params);

    bool canPlaySound (juce::SynthesiserSound*) override;
    void startNote (int midiNoteNumber, float velocity, juce::SynthesiserSound*, int currentPitchWheelPosition) override;
    void stopNote (float velocity, bool allowTailOff) override;
    void pitchWheelMoved (int newPitchWheelValue) override;
    void controllerMoved (int, int) override {}
    void renderNextBlock (juce::AudioBuffer<float>&, int startSample, int numSamples) override;

private:
    double currentFrequency() const;

    std::vector<dsp::StringModel> strings;
    int noteNumber = 60;
    double pitchBendSemitones = 0.0;
};

} // namespace uvms
