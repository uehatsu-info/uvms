#pragma once

#include <array>

namespace uvms::dsp
{

struct BodyParams
{
    float amount = 0.5f;  // 0..1: 共鳴の量 (0 で素通し)
    float size   = 1.0f;  // 胴の大きさ。大きいほどモードの周波数が下がる (1 = ギター程度)
};

/**
    楽器の胴の共鳴 (モーダル・モデル)。

    胴の固有モードを並列の 2 次共振器 (バンドパス) で表し、入力に足し込む:
        out = in + amount * sum_i (gain_i * bandpass_i (in))

    胴は全弦で共有されるので、ボイスを合算した信号に対して 1 つだけ使う。
    JUCE には依存しない。process 系の関数はメモリ確保をしない。
*/
class BodyResonator
{
public:
    void prepare (double sampleRate);
    void setParams (const BodyParams& newParams);
    void reset();

    float processSample (float input);
    void process (float* samples, int numSamples);

private:
    struct Mode
    {
        float b0 = 0.0f, a1 = 0.0f, a2 = 0.0f;  // バンドパス: b1 = 0, b2 = -b0
        float gain = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;
    };

    void updateCoefficients();

    static constexpr int numModes = 10;

    std::array<Mode, numModes> modes;
    double sampleRate = 44100.0;
    BodyParams params;

    float smoothedAmount = 0.5f;
    float smoothingCoeff = 0.001f;
};

} // namespace uvms::dsp
