#include "analyzer/beatphasecorrector.h"
#include <QtDebug>

#if MIXXX_DOWNBEAT_PHASE_CORRECTION

namespace {
inline double safeDiv(double num, double den) {
    return num / (den + 1e-9);
}
}

BeatPhaseCorrector::Result BeatPhaseCorrector::Run(
        const EnvelopeCache& env,
        const mixxx::BeatsPointer& beats,
        double bpm,
        mixxx::audio::SampleRate sampleRate,
        const BeatPhasePrefs& prefs) {
    BeatPhaseCorrector::Result out;
    if (!prefs.enabled || !beats || bpm <= 0.0) {
        return out;
    }
    if (bpm < prefs.bpmMin || bpm > prefs.bpmMax) {
        return out;
    }

    // Collect beat times
    constexpr int kMaxBeats = 128;
    std::vector<double> times;
    times.reserve(kMaxBeats);
    auto it = beats->cfirstmarker();
    for (int i = 0; i < kMaxBeats; ++i) {
        const auto pos = *it;
        if (!pos.isValid()) break;
        times.push_back(pos.value() / sampleRate.value());
        ++it;
    }
    if (times.size() < 24) {
        return out;
    }

    const double T = 60.0 / bpm;
    const double candidates[] = {0.0, 0.5, -0.5, 1.0, -1.0};

    auto scoreFor = [&](double phiBeats) {
        const double shiftSec = phiBeats * T;
        double sum = 0.0, sumsq = 0.0;
        double evenSum = 0.0, oddSum = 0.0;
        int evenN = 0, oddN = 0;
        for (size_t b = 0; b < times.size(); ++b) {
            const double t = times[b] + shiftSec;
            const double Elow = env.lowAt(t, sampleRate.value());
            const double Emh = env.midhiAt(t, sampleRate.value());
            const double r = safeDiv(Elow, Elow + Emh);
            sum += r;
            sumsq += r * r;
            if ((b & 1) == 0) {
                evenSum += r;
                ++evenN;
            } else {
                oddSum += r;
                ++oddN;
            }
        }
        const double n = static_cast<double>(times.size());
        const double mean = sum / n;
        const double variance = std::max(0.0, sumsq / n - mean * mean);
        const double sdAll = std::sqrt(variance);
        const double meanEven = evenN ? (evenSum / evenN) : 0.0;
        const double meanOdd = oddN ? (oddSum / oddN) : 0.0;
        const double S = std::fabs(meanEven - meanOdd) / (sdAll + 1e-6);
        return S;
    };

    double bestPhi = 0.0;
    double bestScore = scoreFor(0.0);
    for (double phi : candidates) {
        const double s = scoreFor(phi);
        if (s > bestScore) {
            bestScore = s;
            bestPhi = phi;
        }
    }
    const double delta = bestScore - scoreFor(0.0);
    const bool allowedPhi = (std::fabs(bestPhi) == 0.5) || (std::fabs(bestPhi) == 1.0);
    if (allowedPhi && delta >= prefs.threshold) {
        out.applied = true;
        out.phaseBeats = bestPhi;
        out.confidence = bestScore;
        qDebug() << "BeatPhaseCorrector applied phase shift:" << bestPhi << "beats, confidence:" << bestScore;
    }
    return out;
}

#endif


