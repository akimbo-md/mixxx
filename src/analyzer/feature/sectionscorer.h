#pragma once
#include <vector>
#include "analyzer/feature/envelopecache.h"

class SectionScorer {
public:
    struct Span {
        int start; // inclusive
        int end;   // exclusive
        float conf;
    };

    // Build from cache, sample rate, bpm (required for beat window), optional weights
    SectionScorer(
        const EnvelopeCache& cache,
        double sampleRate,
        double bpm,
        float wPeriodicity = 0.6f,
        float wSNR = 0.4f,
        float confThresh = 0.6f);

    // Confidence mask [0..N-1], one per envelope point
    const std::vector<float>& confidence() const { return m_confMask; }
    // Steady section list: (start,end) indices where confidence >= threshold and long enough
    const std::vector<Span>& steadySpans() const { return m_spans; }

    // Utility
    int windowBeats() const { return m_winBeats; }
    double hopSeconds() const { return m_hopSeconds; }
    double trackBpm() const { return m_bpm; }

private:
    void computeMaskAndSpans();

    const EnvelopeCache& m_cache;
    double m_sampleRate;
    double m_bpm;
    float m_wPeriodicity, m_wSNR, m_confThresh;
    int m_winBeats;
    double m_hopSeconds;
    std::vector<float> m_confMask;
    std::vector<Span> m_spans;
};
