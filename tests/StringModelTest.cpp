// StringModel の単体テスト (JUCE 不要)。
// ピッチの正確さ、減衰、ノートオフ後に無音になることを確認する。

#include "dsp/StringModel.h"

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

std::vector<float> render (uvms::dsp::StringModel& string, int numSamples)
{
    std::vector<float> out (static_cast<std::size_t> (numSamples));

    for (auto& sample : out)
        sample = string.processSample();

    return out;
}

double rms (const std::vector<float>& signal, std::size_t start, std::size_t length)
{
    auto sum = 0.0;

    for (std::size_t i = start; i < start + length; ++i)
        sum += static_cast<double> (signal[i]) * static_cast<double> (signal[i]);

    return std::sqrt (sum / static_cast<double> (length));
}

/** 期待値の近傍で、ハン窓をかけたスペクトルのピーク (= 基音の周波数) を探す。 */
double estimateFrequency (const std::vector<float>& signal, double expectedHz)
{
    const auto pi = 3.14159265358979323846;
    const auto n = signal.size();

    auto magnitude = [&] (double hz)
    {
        const auto omega = 2.0 * pi * hz / sampleRate;
        auto re = 0.0, im = 0.0;

        for (std::size_t i = 0; i < n; ++i)
        {
            const auto window = 0.5 - 0.5 * std::cos (2.0 * pi * static_cast<double> (i) / static_cast<double> (n - 1));
            const auto value = window * static_cast<double> (signal[i]);
            re += value * std::cos (omega * static_cast<double> (i));
            im += value * std::sin (omega * static_cast<double> (i));
        }

        return re * re + im * im;
    };

    // 粗い探索 (±4%)
    const auto low = expectedHz * 0.96;
    const auto high = expectedHz * 1.04;
    const auto step = 0.5 * sampleRate / static_cast<double> (n);
    auto best = low;
    auto bestValue = -1.0;

    for (auto hz = low; hz <= high; hz += step)
    {
        const auto value = magnitude (hz);

        if (value > bestValue)
        {
            bestValue = value;
            best = hz;
        }
    }

    // 三分探索で精密化
    auto a = best - step;
    auto b = best + step;

    for (int i = 0; i < 40; ++i)
    {
        const auto m1 = a + (b - a) / 3.0;
        const auto m2 = b - (b - a) / 3.0;

        if (magnitude (m1) < magnitude (m2))
            a = m1;
        else
            b = m2;
    }

    return 0.5 * (a + b);
}

/** ハン窓をかけた信号の、ある周波数での振幅。 */
double magnitudeAt (const std::vector<float>& signal, double hz)
{
    const auto pi = 3.14159265358979323846;
    const auto n = signal.size();
    const auto omega = 2.0 * pi * hz / sampleRate;
    auto re = 0.0, im = 0.0;

    for (std::size_t i = 0; i < n; ++i)
    {
        const auto window = 0.5 - 0.5 * std::cos (2.0 * pi * static_cast<double> (i) / static_cast<double> (n - 1));
        const auto value = window * static_cast<double> (signal[i]);
        re += value * std::cos (omega * static_cast<double> (i));
        im += value * std::sin (omega * static_cast<double> (i));
    }

    return std::sqrt (re * re + im * im);
}

const char* name (uvms::dsp::Excitation excitation)
{
    return excitation == uvms::dsp::Excitation::pluck ? "pluck" : "noise";
}

void testPitch (uvms::dsp::Excitation excitation, double frequencyHz, float damping)
{
    uvms::dsp::StringModel string;
    string.prepare (sampleRate);

    uvms::dsp::StringParams params;
    params.excitation = excitation;
    params.damping = damping;
    string.setParams (params);
    string.pluck (frequencyHz, 0.8f);

    const auto signal = render (string, static_cast<int> (sampleRate));
    const auto measured = estimateFrequency (signal, frequencyHz);
    const auto cents = 1200.0 * std::log2 (measured / frequencyHz);

    char message[160];
    std::snprintf (message, sizeof (message), "%s pitch %.2f Hz, damping %.2f: measured %.3f Hz (%+.2f cents)",
                   name (excitation), frequencyHz, static_cast<double> (damping), measured, cents);
    check (std::abs (cents) < 3.0, message);
}

/** pluck 励振の倍音構成: 強さは sin (n pi p) / n に比例し、n = 1/p の倍数で消える。 */
void testPluckSpectrum()
{
    const auto frequencyHz = 110.0;

    auto harmonics = [&] (float pickPosition)
    {
        uvms::dsp::StringModel string;
        string.prepare (sampleRate);

        uvms::dsp::StringParams params;
        params.excitation = uvms::dsp::Excitation::pluck;
        params.damping = 0.0f;
        params.decaySeconds = 20.0f;
        params.pickPosition = pickPosition;
        string.setParams (params);
        string.pluck (frequencyHz, 1.0f);

        const auto signal = render (string, static_cast<int> (sampleRate / 2));
        std::vector<double> result (9, 0.0);

        for (std::size_t k = 1; k < result.size(); ++k)
            result[k] = magnitudeAt (signal, frequencyHz * static_cast<double> (k));

        return result;
    };

    char message[200];

    {
        const auto h = harmonics (0.25f);
        std::snprintf (message, sizeof (message),
                       "pluck at 1/4: harmonics 4 and 8 vanish (h3 %.1f, h4 %.1f, h5 %.1f, h8 %.1f)", h[3], h[4], h[5], h[8]);
        check (h[4] < 0.05 * h[3] && h[4] < 0.05 * h[5] && h[8] < 0.05 * h[7], message);

        // sin (2 pi / 4) / 2 / sin (pi / 4) = 0.707
        std::snprintf (message, sizeof (message), "pluck at 1/4: h2 / h1 = %.3f (expected 0.707)", h[2] / h[1]);
        check (std::abs (h[2] / h[1] - 0.707) < 0.05, message);
    }

    {
        const auto h = harmonics (0.5f);
        std::snprintf (message, sizeof (message),
                       "pluck at 1/2: even harmonics vanish (h1 %.1f, h2 %.1f, h3 %.1f, h4 %.1f)", h[1], h[2], h[3], h[4]);
        check (h[2] < 0.05 * h[1] && h[4] < 0.05 * h[3], message);
    }

    {
        // 撥弦位置は連続的に効く (サンプル単位に丸められない)
        const auto a = harmonics (0.100f);
        const auto b = harmonics (0.101f);
        std::snprintf (message, sizeof (message),
                       "pick position is continuous (h8 / h1 at 0.100: %.4f, at 0.101: %.4f)", a[8] / a[1], b[8] / b[1]);
        check (std::abs (a[8] / a[1] - b[8] / b[1]) > 1.0e-3, message);
    }
}

void testVelocityBrightness (uvms::dsp::Excitation excitation)
{
    auto brightness = [&] (float velocity)
    {
        uvms::dsp::StringModel string;
        string.prepare (sampleRate);

        uvms::dsp::StringParams params;
        params.excitation = excitation;
        string.setParams (params);
        string.pluck (110.0, velocity);

        const auto signal = render (string, 9600);
        // 13 倍音: 既定の撥弦位置 0.2 で消えない (5 の倍数でない) 高次倍音
        return magnitudeAt (signal, 110.0 * 13.0) / magnitudeAt (signal, 110.0);
    };

    const auto soft = brightness (0.2f);
    const auto hard = brightness (1.0f);

    char message[160];
    std::snprintf (message, sizeof (message), "%s: harder = brighter (h13 / h1 soft %.4f, hard %.4f)",
                   name (excitation), soft, hard);
    check (hard > 2.0 * soft, message);
}

void testDecayAndRelease (uvms::dsp::Excitation excitation)
{
    uvms::dsp::StringModel string;
    string.prepare (sampleRate);

    uvms::dsp::StringParams defaults;
    defaults.excitation = excitation;
    string.setParams (defaults);

    std::printf ("-- decay and release (%s)\n", name (excitation));

    check (! string.isActive(), "idle before pluck");
    check (string.processSample() == 0.0f, "silent before pluck");

    string.pluck (220.0, 1.0f);
    check (string.isActive(), "active after pluck");

    const auto held = render (string, static_cast<int> (sampleRate));
    const auto early = rms (held, 0, 4800);
    const auto late = rms (held, held.size() - 4800, 4800);

    check (early > 0.01, "produces sound");
    check (late < early, "decays while held");
    check (late > 0.0, "still ringing after 1 s with 4 s decay");

    auto peak = 0.0f;

    for (auto sample : held)
        peak = std::max (peak, std::abs (sample));

    check (peak <= 1.0f, "output stays within [-1, 1]");

    string.release();
    const auto tail = render (string, static_cast<int> (sampleRate));

    check (rms (tail, 0, 2400) < late * 1.01, "release does not get louder");
    check (! string.isActive(), "inactive within 1 s of release");
    check (tail.back() == 0.0f, "silent after release");
}

} // namespace

int main()
{
    using uvms::dsp::Excitation;

    for (auto excitation : { Excitation::pluck, Excitation::noise })
        for (auto frequency : { 41.2, 82.41, 220.0, 440.0, 1760.0, 4186.0 })
            for (auto damping : { 0.0f, 0.5f, 1.0f })
                testPitch (excitation, frequency, damping);

    testPluckSpectrum();

    for (auto excitation : { Excitation::pluck, Excitation::noise })
    {
        testVelocityBrightness (excitation);
        testDecayAndRelease (excitation);
    }

    std::printf ("%s (%d failure%s)\n", failures == 0 ? "OK" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
