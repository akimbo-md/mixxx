#include "analyzer/feature/sectionscorer.h"
#include <algorithm>
#include <cmath>
#include <numeric>

SectionScorer::SectionScorer(
    const EnvelopeCache& cache,
    double sampleRate,
    double bpm,
    float wPeriodicity,
    float wSNR,
    float confThresh)
    : m_cache(cache),
      m_sampleRate(sampleRate),
      m_bpm(bpm),
      m_wPeriodicity(wPeriodicity),
      m_wSNR(wSNR),
      m_confThresh(confThresh) {
    m_winBeats = 8;
    m_hopSeconds = double(m_cache.hopSize()) / sampleRate;
    computeMaskAndSpans();
}

// Simple autocorrelation for period Tb
static float autocorr(const std::vector<float>& x, int i0, int win, int lag) {
    int N = static_cast<int>(x.size());
    int i1 = std::min(N, i0 + win);
    float sum = 0.f, sum2 = 0.f;
    int n = 0;
    for (int i = i0; i + lag < i1; ++i) {
        sum += x[i] * x[i + lag];
        sum2 += x[i] * x[i];
        ++n;
    }
    if (n == 0 || sum2 == 0) return 0.f;
    return sum / (sum2 + 1e-6f);
}

void SectionScorer::computeMaskAndSpans() {
    const auto& low = m_cache.low();
    const auto& midhi = m_cache.midhi();
    int N = int(low.size());
    if (N == 0 || N != int(midhi.size())) return;

    double Tb = 60.0 / m_bpm;
    int win = std::max(8, int(m_winBeats * Tb / m_hopSeconds)); // 8 beats
    int lagBeats = 1;
    int lag = std::max(1, int(lagBeats * Tb / m_hopSeconds));

    m_confMask.resize(N, 0.f);
    std::vector<float> periodicity(N, 0.f), snr(N, 0.f);

    // Rolling window
    for (int i = 0; i < N - win; ++i) {
        // Periodicity: autocorr at lag Tb
        periodicity[i+win/2] = autocorr(low, i, win, lag);

        // SNR proxy: mean(low) / (mean(low)+mean(midhi))
        float sumL=0.f, sumH=0.f;
        for (int j = i; j < i+win; ++j) {
            sumL += low[j];
            sumH += midhi[j];
        }
        float meanL = sumL / win;
        float meanH = sumH / win;
        snr[i+win/2] = meanL / (meanL + meanH + 1e-6f);

        // Weighted confidence, clamped
        float conf = m_wPeriodicity * periodicity[i+win/2] + m_wSNR * snr[i+win/2];
        m_confMask[i+win/2] = std::clamp(conf, 0.f, 1.f);
    }

    // Merge spans where conf >= threshold and length >= minSpan
    m_spans.clear();
    const int minSpan = std::max(8, int(m_winBeats * Tb / m_hopSeconds));
    int inSpan = -1;
    for (int i = 0; i < N; ++i) {
        if (m_confMask[i] >= m_confThresh) {
            if (inSpan < 0) inSpan = i;
        } else {
            if (inSpan >= 0 && i - inSpan >= minSpan) {
                m_spans.push_back({inSpan, i, *std::max_element(m_confMask.begin()+inSpan, m_confMask.begin()+i)});
            }
            inSpan = -1;
        }
    }
    // trailing
    if (inSpan >= 0 && N - inSpan >= minSpan) {
        m_spans.push_back({inSpan, N, *std::max_element(m_confMask.begin()+inSpan, m_confMask.end())});
    }
}
