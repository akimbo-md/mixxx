#include "analyzer/feature/envelopecache.h"

#include <cmath>

namespace {
inline void designBandpass(EnvelopeCache::Biquad* biq, double sr, double f0, double q) {
    const double w0 = 2.0 * M_PI * f0 / sr;
    const double alpha = std::sin(w0) / (2.0 * q);
    const double cosw0 = std::cos(w0);
    const double b0 = alpha;
    const double b1 = 0.0;
    const double b2 = -alpha;
    const double a0 = 1.0 + alpha;
    const double a1 = -2.0 * cosw0;
    const double a2 = 1.0 - alpha;
    biq->b0 = static_cast<float>(b0 / a0);
    biq->b1 = static_cast<float>(b1 / a0);
    biq->b2 = static_cast<float>(b2 / a0);
    biq->a1 = static_cast<float>(a1 / a0);
    biq->a2 = static_cast<float>(a2 / a0);
    biq->clear();
}
}

EnvelopeCache::EnvelopeCache(int hopSizeSamples)
        : m_hopSize(hopSizeSamples) {
    m_envLow.setAttackRelease(0.2f, 0.05f);
    m_envMidHi.setAttackRelease(0.2f, 0.05f);
}

void EnvelopeCache::reset() {
    m_low.clear();
    m_midhi.clear();
    m_decimCounter = 0;
    m_initialized = false;
    m_lastSampleRate = 0.0;
    m_bpLow.clear();
    m_bpMidHi.clear();
    m_envLow.reset();
    m_envMidHi.reset();
}

void EnvelopeCache::setupFilters(double sampleRate) {
    if (m_initialized && m_lastSampleRate == sampleRate) {
        return;
    }
    m_initialized = true;
    m_lastSampleRate = sampleRate;
    // Low band ~30-150 Hz, pick center 80 Hz, Q ~ 0.707
    designBandpass(&m_bpLow, sampleRate, 80.0, 0.707);
    // Mid/High band ~700-4000 Hz, center ~1600 Hz, Q ~ 0.707
    designBandpass(&m_bpMidHi, sampleRate, 1600.0, 0.707);
}

void EnvelopeCache::append(float sample) {
    // We need sample rate to design filters; use last known SR from previous appends.
    // Caller should ensure first call happens after setupFilters via lowAt/midhiAt usage with known SR,
    // but to be robust we assume a common SR like 48000 if unset until first sampling call sets it.
    if (!m_initialized) {
        setupFilters(48000.0);
    }

    const float yLow = m_bpLow.process(sample);
    const float yMidHi = m_bpMidHi.process(sample);
    const float eLow = m_envLow.process(yLow);
    const float eMidHi = m_envMidHi.process(yMidHi);

    if (++m_decimCounter >= m_hopSize) {
        m_decimCounter = 0;
        m_low.push_back(eLow);
        m_midhi.push_back(eMidHi);
    }
}

static inline double lerp(double a, double b, double t) {
    return a + (b - a) * t;
}

static inline double sampleSeries(const std::vector<float>& series, double index) {
    if (series.empty()) return 0.0;
    if (index <= 0.0) return series.front();
    const double maxIdx = static_cast<double>(series.size() - 1);
    if (index >= maxIdx) return series.back();
    const auto i0 = static_cast<int>(std::floor(index));
    const auto i1 = i0 + 1;
    const double frac = index - static_cast<double>(i0);
    return lerp(series[i0], series[i1], frac);
}

double EnvelopeCache::lowAt(double tSec, double sampleRate) const {
    const double idx = (tSec * sampleRate) / static_cast<double>(m_hopSize);
    return sampleSeries(m_low, idx);
}

double EnvelopeCache::midhiAt(double tSec, double sampleRate) const {
    const double idx = (tSec * sampleRate) / static_cast<double>(m_hopSize);
    return sampleSeries(m_midhi, idx);
}

float EnvelopeCache::meanLow(int i0, int i1) const {
    // clamped
    int N = static_cast<int>(m_low.size());
    if (N == 0 || i0 >= i1) return 0.f;
    i0 = std::max(0, i0);
    i1 = std::min(N, i1);
    float sum = 0.f;
    for (int i = i0; i < i1; ++i) sum += m_low[i];
    return sum / float(i1 - i0);
}

float EnvelopeCache::varLow(int i0, int i1) const {
    int N = static_cast<int>(m_low.size());
    if (N == 0 || i0 >= i1) return 0.f;
    i0 = std::max(0, i0);
    i1 = std::min(N, i1);
    float mean = meanLow(i0, i1);
    float sum2 = 0.f;
    for (int i = i0; i < i1; ++i) sum2 += (m_low[i]-mean)*(m_low[i]-mean);
    return sum2 / float(i1 - i0);
}
