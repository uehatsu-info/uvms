#include "dsp/StringModel.h"

#include <algorithm>
#include <cmath>

namespace uvms::dsp
{

namespace
{
    constexpr float silenceThreshold = 1.0e-5f;
    constexpr double pi = 3.14159265358979323846;
}

void StringModel::prepare (double newSampleRate, double lowestFrequencyHz)
{
    sampleRate = newSampleRate;

    const auto maxDelay = static_cast<std::size_t> (std::ceil (sampleRate / lowestFrequencyHz)) + 4;
    delayLine.assign (maxDelay, 0.0f);
    scratch.assign (maxDelay, 0.0f);

    // 約 50 ms で追従するピーク・エンベロープ
    envelopeDecay = static_cast<float> (std::exp (-1.0 / (0.05 * sampleRate)));

    reset();
}

void StringModel::setParams (const StringParams& newParams)
{
    params.excitation     = newParams.excitation;
    params.decaySeconds   = std::max (0.01f, newParams.decaySeconds);
    params.releaseSeconds = std::max (0.005f, newParams.releaseSeconds);
    params.damping        = std::clamp (newParams.damping, 0.0f, 1.0f);
    params.pickPosition   = std::clamp (newParams.pickPosition, 0.0f, 0.5f);

    if (active)
        updateLoop();
}

void StringModel::reset()
{
    std::fill (delayLine.begin(), delayLine.end(), 0.0f);
    writeIndex = 0;
    allpassX1 = allpassY1 = 0.0f;
    lossX1 = 0.0f;
    envelope = 0.0f;
    active = false;
    released = false;
}

void StringModel::updateLoop()
{
    const auto maxLength = static_cast<int> (delayLine.size()) - 1;

    // 損失フィルタ: s = 0 で全帯域通過、s = 0.5 で 2 点平均 (最も暗い)
    lossMix = 0.5f * params.damping;

    // ループ全体の遅延 = 周期。位相遅延はすべて基音の周波数で評価する
    // (低域近似だと高音でピッチがずれる)。
    const auto period = sampleRate / frequency;
    const auto omega = 2.0 * pi / period;
    const auto s = static_cast<double> (lossMix);
    const auto lossDelay = std::atan2 (s * std::sin (omega), (1.0 - s) + s * std::cos (omega)) / omega;
    const auto target = std::clamp (period - lossDelay, 1.5, static_cast<double> (maxLength));

    // 整数部 N と、オールパスが受け持つ端数 d (0.5 <= d < 1.5)
    delayLength = std::clamp (static_cast<int> (std::floor (target - 0.5)), 1, maxLength);
    const auto fraction = target - static_cast<double> (delayLength);

    // 基音で位相遅延がちょうど d になる係数 (Jaffe & Smith)
    allpassCoeff = static_cast<float> (std::sin ((1.0 - fraction) * omega * 0.5)
                                       / std::sin ((1.0 + fraction) * omega * 0.5));

    // 基音が T60 秒で -60 dB になるループゲイン
    const auto t60 = static_cast<double> (released ? std::min (params.releaseSeconds, params.decaySeconds)
                                                   : params.decaySeconds);
    loopGain = static_cast<float> (std::min (0.99999, std::pow (10.0, -3.0 / (t60 * frequency))));
}

void StringModel::setFrequency (double frequencyHz)
{
    frequency = std::max (1.0, frequencyHz);

    if (active)
        updateLoop();
}

float StringModel::nextNoise()
{
    // xorshift32 -> [-1, 1)
    noiseState ^= noiseState << 13;
    noiseState ^= noiseState >> 17;
    noiseState ^= noiseState << 5;
    return static_cast<float> (noiseState) * (2.0f / 4294967296.0f) - 1.0f;
}

void StringModel::pluck (double frequencyHz, float velocity)
{
    if (delayLine.empty())
        return;

    velocity = std::clamp (velocity, 0.0f, 1.0f);

    reset();
    frequency = std::max (1.0, frequencyHz);
    active = true;
    updateLoop();

    const auto n = delayLength;

    // 強く弾くほど高域が多い (ベロシティ -> 明るさ)
    const auto cutoff = 0.05f + 0.95f * velocity * velocity;
    const auto size = static_cast<int> (delayLine.size());
    const auto base = (writeIndex - n + size) % size;

    if (params.excitation == Excitation::noise)
        fillNoiseExcitation (base, n, cutoff);
    else
        fillPluckExcitation (base, n, cutoff);

    // DC 除去と正規化
    auto mean = 0.0f;

    for (int i = 0; i < n; ++i)
        mean += delayLine[static_cast<std::size_t> ((base + i) % size)];

    mean /= static_cast<float> (n);

    auto peak = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        const auto index = static_cast<std::size_t> ((base + i) % static_cast<int> (delayLine.size()));
        delayLine[index] -= mean;
        peak = std::max (peak, std::abs (delayLine[index]));
    }

    const auto amplitude = 0.1f + 0.9f * velocity;
    const auto scale = peak > 0.0f ? amplitude / peak : 0.0f;

    for (int i = 0; i < n; ++i)
    {
        const auto index = static_cast<std::size_t> ((base + i) % static_cast<int> (delayLine.size()));
        delayLine[index] *= scale;
    }

    envelope = amplitude;
}

void StringModel::fillNoiseExcitation (int base, int n, float cutoff)
{
    const auto size = static_cast<int> (delayLine.size());

    // 1) ローパスをかけたノイズバースト
    auto lowpassState = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        lowpassState += cutoff * (nextNoise() - lowpassState);
        scratch[static_cast<std::size_t> (i)] = lowpassState;
    }

    // 2) 撥弦位置のコムフィルタ: 位置 p で弾くと 1/p 倍音ごとに節ができる。
    const auto pickOffset = static_cast<int> (std::lround (params.pickPosition * static_cast<float> (n)));

    for (int i = 0; i < n; ++i)
    {
        auto value = scratch[static_cast<std::size_t> (i)];

        if (pickOffset > 0)
            value -= scratch[static_cast<std::size_t> ((i - pickOffset + n) % n)];

        delayLine[static_cast<std::size_t> ((base + i) % size)] = value;
    }
}

void StringModel::fillPluckExcitation (int base, int n, float cutoff)
{
    const auto size = static_cast<int> (delayLine.size());

    // 弦を位置 p で三角形に引っ張って離すと、弦の傾き (= ブリッジにかかる力) は
    // 1 周期のうち p の区間だけ +1/p、残りが -1/(1-p) の矩形パルス波になる。
    // 倍音の強さは sin (n pi p) / n。
    // パルスの端は 1 サンプル内の被覆率で表すので、撥弦位置は連続的に変えられる。
    const auto p = std::clamp (params.pickPosition, 0.005f, 0.5f);
    const auto width = p * static_cast<float> (n);
    const auto high = 1.0f / p;
    const auto low = -1.0f / (1.0f - p);

    for (int i = 0; i < n; ++i)
    {
        const auto coverage = std::clamp (width - static_cast<float> (i), 0.0f, 1.0f);
        scratch[static_cast<std::size_t> (i)] = low + coverage * (high - low);
    }

    // 指やピックの柔らかさ = 角の丸まり。周期波形なのでローパスは 2 周かけ、
    // 1 周目で内部状態を定常にしてから 2 周目を書き込む。
    auto lowpassState = 0.0f;

    for (int i = 0; i < n; ++i)
        lowpassState += cutoff * (scratch[static_cast<std::size_t> (i)] - lowpassState);

    for (int i = 0; i < n; ++i)
    {
        lowpassState += cutoff * (scratch[static_cast<std::size_t> (i)] - lowpassState);
        delayLine[static_cast<std::size_t> ((base + i) % size)] = lowpassState;
    }
}

void StringModel::release()
{
    if (! active || released)
        return;

    released = true;
    updateLoop();
}

float StringModel::processSample()
{
    if (! active)
        return 0.0f;

    const auto size = static_cast<int> (delayLine.size());
    auto readIndex = writeIndex - delayLength;

    if (readIndex < 0)
        readIndex += size;

    const auto delayed = delayLine[static_cast<std::size_t> (readIndex)];

    // 端数遅延 (1 次オールパス)
    const auto allpassOut = allpassCoeff * delayed + allpassX1 - allpassCoeff * allpassY1;
    allpassX1 = delayed;
    allpassY1 = allpassOut;

    // 損失フィルタ
    const auto output = loopGain * ((1.0f - lossMix) * allpassOut + lossMix * lossX1);
    lossX1 = allpassOut;

    delayLine[static_cast<std::size_t> (writeIndex)] = output;

    if (++writeIndex >= size)
        writeIndex = 0;

    envelope = std::max (std::abs (output), envelope * envelopeDecay);

    if (envelope < silenceThreshold)
        reset();

    return output;
}

} // namespace uvms::dsp
