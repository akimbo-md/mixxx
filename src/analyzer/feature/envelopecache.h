#pragma once

#include <vector>

#include "audio/types.h"

// Lightweight two-band envelope cache sampled at fixed hop.
// Append mono samples, get decimated low and mid/high envelopes by time.
class EnvelopeCache {
  public:
    explicit EnvelopeCache(int hopSizeSamples = 512);

    void reset();

    // Append one mono sample (float). Performs filtering and decimation.
    void append(float sample);

    // Linear interpolate envelope at time tSec using sampleRate.
    double lowAt(double tSec, double sampleRate) const;
    double midhiAt(double tSec, double sampleRate) const;

    int hopSize() const { return m_hopSize; }
    int size() const { return static_cast<int>(m_low.size()); }
    double hopSeconds(double sampleRate) const { return double(m_hopSize) / sampleRate; }
    const std::vector<float>& low() const { return m_low; }
    const std::vector<float>& midhi() const { return m_midhi; }

    float meanLow(int i0, int i1) const;
    float varLow(int i0, int i1) const;

    struct Biquad {
        float b0{0}, b1{0}, b2{0}, a1{0}, a2{0};
        float z1{0}, z2{0};
        inline float process(float x) {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
        void clear() { z1 = z2 = 0; }
    };

  private:
    void setupFilters(double sampleRate);

    // Envelope follower (1-pole attack/decay)
    struct EnvFollower {
        float env{0};
        float attack{0.5f};
        float release{0.1f};
        inline float process(float x) {
            const float v = std::fabs(x);
            const float coeff = (v > env) ? attack : release;
            env += coeff * (v - env);
            return env;
        }
        void setAttackRelease(float a, float r) { attack = a; release = r; }
        void reset() { env = 0.f; }
    };

    int m_hopSize;
    int m_decimCounter{0};

    // Filters set up on first append when we know SR.
    bool m_initialized{false};
    double m_lastSampleRate{0.0};

    Biquad m_bpLow;    // ~30-150 Hz
    Biquad m_bpMidHi;  // ~700-4000 Hz
    EnvFollower m_envLow;
    EnvFollower m_envMidHi;

    std::vector<float> m_low;
    std::vector<float> m_midhi;
};
