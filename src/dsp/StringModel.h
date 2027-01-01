#pragma once

#include <cstdint>
#include <vector>

namespace uvms::dsp
{

/** 弦の励振 (弾き方) の種類。 */
enum class Excitation
{
    pluck,  // 弦を三角形に引っ張って離す (指・ピック)
    noise   // ノイズバースト (Karplus-Strong。硬く金属的でチェンバロ風)
};

/** 1 本の弦のパラメータ。 */
struct StringParams
{
    Excitation excitation = Excitation::pluck;
    float decaySeconds   = 4.0f;   // 基音の T60 (発音中)
    float releaseSeconds = 0.15f;  // 基音の T60 (ノートオフ後 = ダンパー)
    float damping        = 0.5f;   // 0..1: 高域の減衰の強さ (大きいほど暗い音)
    float pickPosition   = 0.2f;   // 0..0.5: 弦長に対する撥弦位置
};

/**
    1 本の弦のデジタルウェーブガイド・モデル (拡張 Karplus-Strong)。

    ループ構成:
        遅延線 (整数 N サンプル)
          -> 1 次オールパス (端数遅延 = 正確なピッチ)
          -> 損失フィルタ (2 点 FIR ローパス x ループゲイン)
          -> 遅延線へ戻す

    JUCE には依存しない。オーディオスレッドで呼ぶ関数はメモリ確保をしない。
*/
class StringModel
{
public:
    /** 再生前に一度呼ぶ。ここでのみメモリを確保する。 */
    void prepare (double sampleRate, double lowestFrequencyHz = 20.0);

    void setParams (const StringParams& newParams);

    /** 弦を弾く。velocity は 0..1。 */
    void pluck (double frequencyHz, float velocity);

    /** 発音中のピッチ変更 (ピッチベンドなど)。 */
    void setFrequency (double frequencyHz);

    /** 弦をダンプする (ノートオフ)。 */
    void release();

    /** 即座に無音にする。 */
    void reset();

    float processSample();

    bool isActive() const { return active; }

private:
    void updateLoop();
    void fillNoiseExcitation (int base, int n, float cutoff);
    void fillPluckExcitation (int base, int n, float cutoff);
    float nextNoise();

    double sampleRate = 44100.0;
    double frequency  = 440.0;
    StringParams params;

    std::vector<float> delayLine;
    std::vector<float> scratch;   // 励振信号の作業用
    int writeIndex  = 0;
    int delayLength = 1;          // N

    float allpassCoeff = 0.0f;
    float allpassX1    = 0.0f;
    float allpassY1    = 0.0f;

    float lossMix  = 0.25f;       // s: y = g * ((1 - s) x[n] + s x[n-1])
    float lossX1   = 0.0f;
    float loopGain = 0.99f;       // g

    float envelope      = 0.0f;   // 発音終了判定用
    float envelopeDecay = 0.999f;

    bool active   = false;
    bool released = false;

    std::uint32_t noiseState = 0x12345678u;
};

} // namespace uvms::dsp
