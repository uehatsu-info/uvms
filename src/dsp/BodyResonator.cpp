#include "dsp/BodyResonator.h"

#include <algorithm>
#include <cmath>

namespace uvms::dsp
{

namespace
{
    constexpr double pi = 3.14159265358979323846;

    struct ModeSpec
    {
        double frequencyHz;
        double q;
        float gain;
    };

    // アコースティックギター程度の胴を想定したモード (size = 1 のとき)。
    // 最初の 2 つが空気共鳴 (ヘルムホルツ) と表板の主共鳴で、胴らしさの大半を担う。
    constexpr ModeSpec modeSpecs[] = {
        {   98.0, 18.0, 2.5f },
        {  204.0, 25.0, 3.0f },
        {  290.0, 20.0, 1.5f },
        {  385.0, 25.0, 1.8f },
        {  510.0, 30.0, 1.2f },
        {  640.0, 30.0, 1.0f },
        {  820.0, 35.0, 0.8f },
        { 1100.0, 35.0, 0.6f },
        { 1500.0, 40.0, 0.5f },
        { 2300.0, 40.0, 0.4f },
    };
}

void BodyResonator::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;

    // 約 20 ms で追従
    smoothingCoeff = static_cast<float> (1.0 - std::exp (-1.0 / (0.02 * sampleRate)));
    smoothedAmount = params.amount;

    updateCoefficients();
    reset();
}

void BodyResonator::setParams (const BodyParams& newParams)
{
    const auto newSize = std::clamp (newParams.size, 0.25f, 4.0f);
    const auto sizeChanged = std::abs (newSize - params.size) > 1.0e-4f;

    params.amount = std::clamp (newParams.amount, 0.0f, 1.0f);
    params.size = newSize;

    if (sizeChanged)
        updateCoefficients();
}

void BodyResonator::reset()
{
    for (auto& mode : modes)
        mode.z1 = mode.z2 = 0.0f;
}

void BodyResonator::updateCoefficients()
{
    for (int i = 0; i < numModes; ++i)
    {
        const auto& spec = modeSpecs[i];
        auto& mode = modes[static_cast<std::size_t> (i)];
        const auto frequency = spec.frequencyHz / static_cast<double> (params.size);

        if (frequency >= 0.45 * sampleRate)
        {
            // ナイキスト付近のモードは無効化
            mode.b0 = mode.a1 = mode.a2 = mode.gain = 0.0f;
            continue;
        }

        // ピークゲイン 0 dB のバンドパス (RBJ)
        const auto omega = 2.0 * pi * frequency / sampleRate;
        const auto alpha = std::sin (omega) / (2.0 * spec.q);
        const auto a0 = 1.0 + alpha;

        mode.b0 = static_cast<float> (alpha / a0);
        mode.a1 = static_cast<float> (-2.0 * std::cos (omega) / a0);
        mode.a2 = static_cast<float> ((1.0 - alpha) / a0);
        mode.gain = spec.gain;
    }
}

float BodyResonator::processSample (float input)
{
    smoothedAmount += smoothingCoeff * (params.amount - smoothedAmount);

    auto resonance = 0.0f;

    for (auto& mode : modes)
    {
        // 転置型直接形 II (b1 = 0, b2 = -b0)
        const auto output = mode.b0 * input + mode.z1;
        mode.z1 = mode.z2 - mode.a1 * output;
        mode.z2 = -mode.b0 * input - mode.a2 * output;
        resonance += mode.gain * output;
    }

    return input + smoothedAmount * resonance;
}

void BodyResonator::process (float* samples, int numSamples)
{
    for (int i = 0; i < numSamples; ++i)
        samples[i] = processSample (samples[i]);
}

} // namespace uvms::dsp
