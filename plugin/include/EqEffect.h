#pragma once

#include "ChainEffect.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <cmath>

// The Effects-menu equalizer: a quick three-band tone shaper with optional
// low and high cuts. The six-band EQ behind every block's EQ button remains
// available for finer work. All state lives in this block's TimeEffects
// engine; the same instance is safe on the audio thread and allocates only
// during prepare().
class EqEffect {
public:
  void prepare(double rate) {
    sampleRate = rate >= 8000.0 && rate <= 768000.0 ? rate : 48000.0;
    reset();
  }

  void reset() noexcept {
    for (auto& filter : filters_)
      filter.reset();
  }

  void process(juce::AudioBuffer<float>& buffer, const EffectParams& p) noexcept {
    const int numChannels = juce::jmin(buffer.getNumChannels(), 2);
    const int numSamples = buffer.getNumSamples();
    if (numChannels <= 0 || numSamples <= 0)
      return;

    const float low = gain(p.fxEqLow);
    const float mid = gain(p.fxEqMid);
    const float high = gain(p.fxEqHigh);
    const float midFreq = clamp(p.fxEqFreq, 200.0f, 4000.0f, 800.0f);
    const float midQ = clamp(p.fxEqQ, 0.3f, 4.0f, 1.0f);
    const float lowCut = clamp(p.fxLowCut, 20.0f, 1000.0f, 20.0f);
    const float highCut = clamp(p.fxHighCut, 2000.0f, 20000.0f, 20000.0f);

    const auto run = [&](int index, bool active, const Biquad& coefficients) {
      auto& filter = filters_[static_cast<size_t>(index)];
      if (!active) {
        filter.reset();
        return;
      }
      filter.set(coefficients);
      filter.process(buffer, numChannels, numSamples);
    };

    run(0, std::abs(low) >= 0.05f, shelf(120.0f, low, true));
    run(1, std::abs(mid) >= 0.05f, peak(midFreq, midQ, mid));
    run(2, std::abs(high) >= 0.05f, shelf(5000.0f, high, false));
    run(3, lowCut > 20.05f, highPass(lowCut, 0.70710678f));
    run(4, highCut < 19950.0f, lowPass(highCut, 0.70710678f));
  }

private:
  struct Biquad {
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float z1[2]{}, z2[2]{};

    void reset() noexcept { z1[0] = z1[1] = z2[0] = z2[1] = 0.0f; }
    void set(const Biquad& coefficients) noexcept {
      b0 = coefficients.b0; b1 = coefficients.b1; b2 = coefficients.b2;
      a1 = coefficients.a1; a2 = coefficients.a2;
    }

    void process(juce::AudioBuffer<float>& buffer, int channels, int frames) noexcept {
      for (int ch = 0; ch < channels; ++ch) {
        auto* data = buffer.getWritePointer(ch);
        for (int i = 0; i < frames; ++i) {
          const float x = data[i];
          const float y = b0 * x + z1[static_cast<size_t>(ch)];
          z1[static_cast<size_t>(ch)] = b1 * x - a1 * y + z2[static_cast<size_t>(ch)];
          z2[static_cast<size_t>(ch)] = b2 * x - a2 * y;
          data[i] = y;
        }
      }
    }
  };

  static float gain(float value) { return std::isfinite(value) ? juce::jlimit(-15.0f, 15.0f, value) : 0.0f; }
  static float clamp(float value, float lo, float hi, float fallback) {
    return std::isfinite(value) ? juce::jlimit(lo, hi, value) : fallback;
  }

  Biquad shelf(float frequency, float db, bool low) const noexcept {
    const double A = std::pow(10.0, static_cast<double>(db) / 40.0);
    const double omega = 2.0 * juce::MathConstants<double>::pi *
                         juce::jlimit(20.0, juce::jmin(20000.0, sampleRate * 0.49),
                                      static_cast<double>(frequency)) / sampleRate;
    const double sn = std::sin(omega), cs = std::cos(omega);
    const double alpha = sn / (2.0 * 0.70710678);
    const double sqrtA = std::sqrt(A);
    double b0, b1, b2, a0, a1, a2;
    if (low) {
      b0 = A * ((A + 1.0) - (A - 1.0) * cs + 2.0 * sqrtA * alpha);
      b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * cs);
      b2 = A * ((A + 1.0) - (A - 1.0) * cs - 2.0 * sqrtA * alpha);
      a0 = (A + 1.0) + (A - 1.0) * cs + 2.0 * sqrtA * alpha;
      a1 = -2.0 * ((A - 1.0) + (A + 1.0) * cs);
      a2 = (A + 1.0) + (A - 1.0) * cs - 2.0 * sqrtA * alpha;
    } else {
      b0 = A * ((A + 1.0) + (A - 1.0) * cs + 2.0 * sqrtA * alpha);
      b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cs);
      b2 = A * ((A + 1.0) + (A - 1.0) * cs - 2.0 * sqrtA * alpha);
      a0 = (A + 1.0) - (A - 1.0) * cs + 2.0 * sqrtA * alpha;
      a1 = 2.0 * ((A - 1.0) - (A + 1.0) * cs);
      a2 = (A + 1.0) - (A - 1.0) * cs - 2.0 * sqrtA * alpha;
    }
    return normalized(b0, b1, b2, a0, a1, a2);
  }

  Biquad peak(float frequency, float q, float db) const noexcept {
    const double A = std::pow(10.0, static_cast<double>(db) / 40.0);
    const double omega = 2.0 * juce::MathConstants<double>::pi *
                         juce::jlimit(20.0, juce::jmin(20000.0, sampleRate * 0.49),
                                      static_cast<double>(frequency)) / sampleRate;
    const double sn = std::sin(omega), cs = std::cos(omega);
    const double alpha = sn / (2.0 * static_cast<double>(q));
    return normalized(1.0 + alpha * A, -2.0 * cs, 1.0 - alpha * A,
                      1.0 + alpha / A, -2.0 * cs, 1.0 - alpha / A);
  }

  Biquad highPass(float frequency, float q) const noexcept {
    const double omega = 2.0 * juce::MathConstants<double>::pi *
                         juce::jlimit(20.0, juce::jmin(20000.0, sampleRate * 0.49),
                                      static_cast<double>(frequency)) / sampleRate;
    const double cs = std::cos(omega), sn = std::sin(omega);
    const double alpha = sn / (2.0 * static_cast<double>(q));
    return normalized((1.0 + cs) * 0.5, -(1.0 + cs), (1.0 + cs) * 0.5,
                      1.0 + alpha, -2.0 * cs, 1.0 - alpha);
  }

  Biquad lowPass(float frequency, float q) const noexcept {
    const double omega = 2.0 * juce::MathConstants<double>::pi *
                         juce::jlimit(20.0, juce::jmin(20000.0, sampleRate * 0.49),
                                      static_cast<double>(frequency)) / sampleRate;
    const double cs = std::cos(omega), sn = std::sin(omega);
    const double alpha = sn / (2.0 * static_cast<double>(q));
    return normalized((1.0 - cs) * 0.5, 1.0 - cs, (1.0 - cs) * 0.5,
                      1.0 + alpha, -2.0 * cs, 1.0 - alpha);
  }

  static Biquad normalized(double b0, double b1, double b2, double a0, double a1, double a2) noexcept {
    Biquad out;
    const double inv = 1.0 / a0;
    out.b0 = static_cast<float>(b0 * inv);
    out.b1 = static_cast<float>(b1 * inv);
    out.b2 = static_cast<float>(b2 * inv);
    out.a1 = static_cast<float>(a1 * inv);
    out.a2 = static_cast<float>(a2 * inv);
    return out;
  }

  std::array<Biquad, 5> filters_{};
  double sampleRate = 48000.0;
};
