// BodyResonator の単体テスト (JUCE 不要)。
// 素通し、共鳴の周波数、サイズによる移動、安定性を確認する。

#include "dsp/BodyResonator.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace
{

constexpr double sampleRate = 48000.0;

int failures = 0;

void check (bool condition, const char* message)
{
    std::printf ("[%s] %s\n", condition ? "PASS" : "FAIL", message);

    if (! condition)
        ++failures;
}

std::vector<float> impulseResponse (float amount, float size, int numSamples)
{
    uvms::dsp::BodyResonator body;
    body.setParams ({ amount, size });
    body.prepare (sampleRate);

    std::vector<float> out (static_cast<std::size_t> (numSamples), 0.0f);
    out[0] = 1.0f;
    body.process (out.data(), numSamples);
    return out;
}

/** インパルス応答から、ある周波数での振幅特性を求める。 */
double magnitudeAt (const std::vector<float>& response, double hz)
{
    const auto omega = 2.0 * 3.14159265358979323846 * hz / sampleRate;
    auto re = 0.0, im = 0.0;

    for (std::size_t i = 0; i < response.size(); ++i)
    {
        re += static_cast<double> (response[i]) * std::cos (omega * static_cast<double> (i));
        im -= static_cast<double> (response[i]) * std::sin (omega * static_cast<double> (i));
    }

    return std::sqrt (re * re + im * im);
}

double energy (const std::vector<float>& signal, std::size_t start, std::size_t end)
{
    auto sum = 0.0;

    for (std::size_t i = start; i < end; ++i)
        sum += static_cast<double> (signal[i]) * static_cast<double> (signal[i]);

    return sum;
}

} // namespace

int main()
{
    const auto length = static_cast<int> (2.0 * sampleRate);

    {
        const auto dry = impulseResponse (0.0f, 1.0f, length);
        check (dry[0] == 1.0f && energy (dry, 1, dry.size()) == 0.0, "amount 0 passes the signal through unchanged");
    }

    {
        const auto wet = impulseResponse (1.0f, 1.0f, length);

        check (energy (wet, 1, 4800) > 1.0e-4, "rings after the impulse");
        check (energy (wet, wet.size() - 4800, wet.size()) < 1.0e-12, "ringing dies out (stable)");

        const auto air = magnitudeAt (wet, 98.0);
        const auto top = magnitudeAt (wet, 204.0);
        const auto between = magnitudeAt (wet, 140.0);
        const auto high = magnitudeAt (wet, 10000.0);

        char message[160];
        std::snprintf (message, sizeof (message),
                       "resonant peaks: 98 Hz %.2f, 204 Hz %.2f vs 140 Hz %.2f", air, top, between);
        check (air > 2.0 * between && top > 2.0 * between, message);

        std::snprintf (message, sizeof (message), "peak gains match the mode table (98 Hz ~3.5, 204 Hz ~4.0)");
        check (std::abs (air - 3.5) < 0.4 && std::abs (top - 4.0) < 0.4, message);

        std::snprintf (message, sizeof (message), "high frequencies pass at unity (10 kHz: %.3f)", high);
        check (std::abs (high - 1.0) < 0.1, message);
    }

    {
        // サイズ 2 倍でモードの周波数が半分になる
        const auto large = impulseResponse (1.0f, 2.0f, length);
        check (magnitudeAt (large, 49.0) > 2.0 * magnitudeAt (large, 70.0), "size 2 moves the air mode to 49 Hz");
    }

    {
        // 高いサンプルレート・極端なサイズでも発散しない
        uvms::dsp::BodyResonator body;
        body.setParams ({ 1.0f, 0.25f });
        body.prepare (22050.0);

        auto peak = 0.0f;
        auto state = 12345u;

        for (int i = 0; i < 44100; ++i)
        {
            state = state * 1664525u + 1013904223u;
            const auto noise = static_cast<float> (state >> 8) / 8388608.0f - 1.0f;
            peak = std::max (peak, std::abs (body.processSample (noise)));
        }

        check (std::isfinite (peak) && peak < 50.0f, "stays bounded with noise input at small size / low sample rate");
    }

    std::printf ("%s (%d failure%s)\n", failures == 0 ? "OK" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
