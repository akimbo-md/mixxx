#include "analyzer/beatphasecorrector.h"
#include "analyzer/feature/sectionscorer.h"
#include <QtDebug>
#include <algorithm>
#include <numeric>
#include <cmath>
#include <optional>

#if MIXXX_DOWNBEAT_PHASE_CORRECTION

constexpr double kDeltaTempoAccept = 0.02;
constexpr double kIntroBias = 0.05;
constexpr int    kIntroMaxSeconds = 45;
constexpr int    kKickTplMs = 80;
constexpr double kAlphaKick = 0.4;
constexpr double kBetaBar  = 0.2;
constexpr double kGammaFirstKick = 0.7;  // Heavy weight for first kick alignment
constexpr double kFirstKickIntroSeconds = 15.0;  // Scan first 15 seconds for kick
constexpr double kFirstKickThresholdPercentile = 0.80;  // 80th percentile threshold for intro
constexpr double kFirstKickFullTrackPercentile = 0.70;  // 70th percentile threshold for full track fallback
constexpr double kFirstKickAlignmentTolerance = 0.35;  // ±0.35 beats tolerance (increased from 0.25)
constexpr double kTempoScales[] = {0.995, 1.0, 1.005};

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
    SectionScorer scorer(env, sampleRate.value(), bpm);
    return Run(env, scorer, beats, bpm, sampleRate, prefs, std::nullopt);
}

static void makeKickTemplate(std::vector<float>& tpl, double srHop, double ms) {
    int n = std::max(4, int((ms/1000.0) / srHop));
    tpl.resize(n, 0.f);
    double alpha = 0.97, freq = 55.0;
    for (int i = 0; i < n; ++i)
        tpl[i] = float(std::sin(2.0*M_PI*freq*i*srHop) * std::pow(alpha, i));
    float peak = 0.f; for (auto x:tpl) peak = std::max(peak, std::fabs(x));
    if (peak > 0.f) for (auto& x:tpl) x /= peak;
}
static float templateCorr(const std::vector<float>& low, int i0, const std::vector<float>& tpl) {
    float dot=0.f, normA=0.f, normB=0.f;
    int n = int(tpl.size());
    int lim = std::min(int(low.size())-i0,n);
    if (lim < n/2) return 0.f;
    for (int i = 0; i < lim; ++i) {
        dot += tpl[i]*low[i0+i];
        normA += tpl[i]*tpl[i];
        normB += low[i0+i]*low[i0+i];
    }
    return (normA>0&&normB>0) ? dot/std::sqrt(normA*normB) : 0.f;
}

// Find the first strong transient/pulse in the intro section, with full-track fallback
// Uses multi-band energy (low + midhi) for genre-agnostic detection
// Returns time in seconds, or nullopt if no strong transient found
static std::optional<double> findFirstStrongTransient(
        const std::vector<float>& low,
        const std::vector<float>& midhi,
        double hopSeconds,
        double introSeconds = kFirstKickIntroSeconds,
        bool allowFullTrack = true) {
    if (low.empty() || midhi.empty()) return std::nullopt;
    if (low.size() != midhi.size()) return std::nullopt;
    
    constexpr int peakWindow = 2;
    
    // Combine low and midhi into composite energy (genre-agnostic: works for kicks, snares, piano attacks, etc.)
    std::vector<float> combined(low.size());
    for (size_t i = 0; i < low.size(); ++i) {
        // Use weighted combination: prefer stronger band but don't ignore either
        combined[i] = std::max(low[i], midhi[i]) + 0.5f * std::min(low[i], midhi[i]);
    }
    
    // Helper function to find first peak above threshold in a range
    auto findPeakInRange = [&](int scanStart, int scanEnd, float threshold) -> std::optional<int> {
        if (scanEnd - scanStart < peakWindow * 2) return std::nullopt;
        for (int i = scanStart + peakWindow; i < scanEnd - peakWindow; ++i) {
            if (combined[i] < threshold) continue;
            // Check if it's a local peak
            bool isPeak = true;
            for (int j = i - peakWindow; j <= i + peakWindow; ++j) {
                if (j == i) continue;
                if (combined[j] >= combined[i]) {
                    isPeak = false;
                    break;
                }
            }
            if (isPeak) {
                return i;  // Return sample index
            }
        }
        return std::nullopt;
    };
    
    // Try intro scan first (15 seconds, 80th percentile)
    int introMaxSamples = int(introSeconds / hopSeconds);
    int introScanEnd = std::min(int(combined.size()), introMaxSamples);
    if (introScanEnd >= 10) {
        std::vector<float> introValues(combined.begin(), combined.begin() + introScanEnd);
        std::sort(introValues.begin(), introValues.end());
        int percentileIdx = int(introValues.size() * kFirstKickThresholdPercentile);
        if (percentileIdx >= int(introValues.size())) percentileIdx = int(introValues.size()) - 1;
        float threshold = introValues[percentileIdx];
        
        auto peakIdx = findPeakInRange(0, introScanEnd, threshold);
        if (peakIdx.has_value()) {
            return peakIdx.value() * hopSeconds;
        }
    }
    
    // Fallback: scan whole track with lower threshold (70th percentile)
    if (allowFullTrack && int(combined.size()) > introScanEnd) {
        int fullScanEnd = int(combined.size());
        std::vector<float> fullValues(combined.begin(), combined.begin() + fullScanEnd);
        std::sort(fullValues.begin(), fullValues.end());
        int percentileIdx = int(fullValues.size() * kFirstKickFullTrackPercentile);
        if (percentileIdx >= int(fullValues.size())) percentileIdx = int(fullValues.size()) - 1;
        float threshold = fullValues[percentileIdx];
        
        auto peakIdx = findPeakInRange(0, fullScanEnd, threshold);
        if (peakIdx.has_value()) {
            return peakIdx.value() * hopSeconds;
        }
    }
    
    return std::nullopt;
}

BeatPhaseCorrector::Result BeatPhaseCorrector::Run(
        const EnvelopeCache& env,
        const SectionScorer& scorer,
        const mixxx::BeatsPointer& beats,
        double bpm,
        mixxx::audio::SampleRate sampleRate,
        const BeatPhasePrefs& prefs,
        std::optional<IntroRange> intro)
{
    Result out;
    if (!prefs.enabled || !beats || bpm <= 0.0) return out;
    if (bpm < prefs.bpmMin || bpm > prefs.bpmMax)  return out;

    const double phiCandidates[] = {0.0, 0.5, -0.5, 1.0, -1.0};
    constexpr int nPhi = 5;
    constexpr int nScale = sizeof(kTempoScales)/sizeof(kTempoScales[0]);

    auto& low = env.low();
    auto& midhi = env.midhi();
    auto& confMask = scorer.confidence();
    double hopSec = scorer.hopSeconds();
    int Nenv = int(low.size());
    std::vector<double> times;
    constexpr int kMaxBeats = 256;
    auto it = beats->cfirstmarker();
    for (int i = 0; i < kMaxBeats; ++i) {
        const auto pos = *it;
        if (!pos.isValid()) break;
        times.push_back(pos.value() / sampleRate.value());
        ++it;
    }
    if (times.size() < 8) return out;
    int nBeats = int(times.size());

    // Find first strong transient/pulse in intro (with full-track fallback)
    // Uses multi-band energy for genre-agnostic detection
    const auto firstKickTime = findFirstStrongTransient(low, midhi, hopSec, kFirstKickIntroSeconds, true);
    double firstBeatTime = times[0];  // Original first beat time
    double firstKickScore[nPhi] = {0};  // Alignment scores for each phase
    bool kickOnOffbeat = false;
    
    if (firstKickTime.has_value()) {
        const double kickTime = firstKickTime.value();
        const double Tb = 60.0 / bpm;
        
        // Detect if kick is on offbeat: check if closer to firstBeat+0.5 than firstBeat
        double distToBeat0 = std::abs(kickTime - firstBeatTime) / Tb;
        double distToBeatHalf = std::abs(kickTime - (firstBeatTime + 0.5*Tb)) / Tb;
        // Normalize to [0, 0.5] range for comparison
        distToBeat0 = std::fmod(distToBeat0, 1.0);
        if (distToBeat0 > 0.5) distToBeat0 = 1.0 - distToBeat0;
        distToBeatHalf = std::fmod(distToBeatHalf, 1.0);
        if (distToBeatHalf > 0.5) distToBeatHalf = 1.0 - distToBeatHalf;
        kickOnOffbeat = (distToBeatHalf < distToBeat0);
        
        // For each phase candidate, compute how well aligned the first beat would be
        // We always want the kick to align with a beat position (not offbeat)
        for (int pj = 0; pj < nPhi; ++pj) {
            double firstBeatShifted = firstBeatTime + phiCandidates[pj] * Tb;
            
            // Distance from kick to the shifted first beat, in beats
            // Wrap to [0, 0.5] range to handle periodic nature
            double distanceBeats = std::abs(kickTime - firstBeatShifted) / Tb;
            distanceBeats = std::fmod(distanceBeats, 1.0);
            if (distanceBeats > 0.5) distanceBeats = 1.0 - distanceBeats;
            
            // Score peaks at 1.0 when perfectly aligned, drops to 0 at tolerance
            if (distanceBeats <= kFirstKickAlignmentTolerance) {
                firstKickScore[pj] = 1.0 - (distanceBeats / kFirstKickAlignmentTolerance);
            } else {
                firstKickScore[pj] = 0.0;
            }
        }
    }

    double score[nScale][nPhi] = {{0}};
    double confUsed[nScale]{};
    std::vector<double> seq[nScale][nPhi];
    double kickVote[nScale][nPhi] = {{0}};
    double barCorr[nScale][nPhi] = {{0}};
    for (int s = 0; s < nScale; ++s)
     for (int j = 0; j < nPhi; ++j)
        seq[s][j].resize(nBeats);
    std::vector<float> tpl; makeKickTemplate(tpl, hopSec, kKickTplMs);

    // Micro-tempo voting
    for (int s = 0; s < nScale; ++s) {
        double Tb = (60.0 / bpm) * kTempoScales[s];
        for (int k = 0; k < nBeats; ++k) {
            double t0 = times[k];
            int iEnv = int(std::round(t0 / hopSec));
            float c = (iEnv >= 0 && iEnv < int(confMask.size())) ? confMask[iEnv] : 0.f;
            if (c < 0.05) continue;
            confUsed[s] += c;
            double low0 = (iEnv >= 0 && iEnv < Nenv) ? low[iEnv] : 0.0;
            double mh0 = (iEnv >= 0 && iEnv < Nenv) ? midhi[iEnv] : 0.0;
            double r0 = safeDiv(low0, low0+mh0);
            for (int pj = 0; pj < nPhi; ++pj) {
                double tphi = t0 + phiCandidates[pj]*Tb;
                int iEnvPhi = int(std::round(tphi / hopSec));
                double lowphi = (iEnvPhi >= 0 && iEnvPhi < Nenv) ? low[iEnvPhi] : 0.0;
                double mhphi  = (iEnvPhi >= 0 && iEnvPhi < Nenv) ? midhi[iEnvPhi] : 0.0;
                double rkphi = safeDiv(lowphi, lowphi + mhphi);
                seq[s][pj][k] = rkphi;
                score[s][pj] += c * (rkphi - r0);
                // Apply template correlation to all beats (not just even beats) for genre-agnostic pulse detection
                if (iEnvPhi+int(tpl.size())<Nenv)
                    kickVote[s][pj] += c * templateCorr(low, iEnvPhi, tpl);
            }
        }
        // Bar pattern detection: try multiple time signatures (4/4, 3/4, 6/8) and use best
        // Genre-agnostic: adapts to track's actual time signature
        for (int pj = 0; pj < nPhi; ++pj) {
            double bestBarCorr = 0.0;
            
            // Try 4/4 time (8 beats per 2 bars, check even vs odd beats)
            {
                double barSum = 0; int barN = 0;
                for (int k = 0; k + 8 < nBeats; k += 4) {
                    double even=0, odd=0; int nEven=0, nOdd=0;
                    for (int kk = 0; kk < 8; ++kk) {
                        if (((kk)&1)==0) {even += seq[s][pj][k+kk]; ++nEven;}
                        else {odd += seq[s][pj][k+kk]; ++nOdd;}
                    }
                    if (nEven>0 && nOdd>0) {
                        double local = (even/nEven)-(odd/nOdd);
                        if (local > 0) { barSum += local; ++barN; }
                    }
                }
                double corr44 = (barN>0) ? barSum/barN : 0.0;
                bestBarCorr = std::max(bestBarCorr, corr44);
            }
            
            // Try 3/4 time (6 beats per 2 bars, check first beat of each group of 3)
            if (nBeats >= 6) {
                double barSum = 0; int barN = 0;
                for (int k = 0; k + 6 < nBeats; k += 3) {
                    double firstBeat = 0, otherBeats = 0; int nFirst = 0, nOther = 0;
                    for (int kk = 0; kk < 6; ++kk) {
                        if ((kk % 3) == 0) { firstBeat += seq[s][pj][k+kk]; ++nFirst; }
                        else { otherBeats += seq[s][pj][k+kk]; ++nOther; }
                    }
                    if (nFirst>0 && nOther>0) {
                        double local = (firstBeat/nFirst)-(otherBeats/nOther);
                        if (local > 0) { barSum += local; ++barN; }
                    }
                }
                double corr34 = (barN>0) ? barSum/barN : 0.0;
                bestBarCorr = std::max(bestBarCorr, corr34);
            }
            
            // Try 6/8 time (6 beats per bar, check first and fourth beats)
            if (nBeats >= 6) {
                double barSum = 0; int barN = 0;
                for (int k = 0; k + 6 < nBeats; k += 6) {
                    double strongBeats = 0, weakBeats = 0; int nStrong = 0, nWeak = 0;
                    for (int kk = 0; kk < 6; ++kk) {
                        if (kk == 0 || kk == 3) { strongBeats += seq[s][pj][k+kk]; ++nStrong; }
                        else { weakBeats += seq[s][pj][k+kk]; ++nWeak; }
                    }
                    if (nStrong>0 && nWeak>0) {
                        double local = (strongBeats/nStrong)-(weakBeats/nWeak);
                        if (local > 0) { barSum += local; ++barN; }
                    }
                }
                double corr68 = (barN>0) ? barSum/barN : 0.0;
                bestBarCorr = std::max(bestBarCorr, corr68);
            }
            
            barCorr[s][pj] = bestBarCorr;
        }
        for (int pj = 0; pj < nPhi; ++pj) {
            score[s][pj] /= std::max(1.0, confUsed[s]);
            kickVote[s][pj] /= std::max(1.0, confUsed[s]);
            // Combine: parity + kick template + bar consistency + first kick alignment
            score[s][pj] = score[s][pj] + kAlphaKick*kickVote[s][pj] + kBetaBar*barCorr[s][pj] + kGammaFirstKick*firstKickScore[pj];
        }
    }

    // Intro-only vote (if provided) for biasing
    if (intro) {
        double Tb1 = (60.0 / bpm);
        double tStart = intro->t0;
        double tStop = intro->t1;
        double introScore[nPhi]{};
        double introConf = 0.0;
        for (int k = 0; k < nBeats; ++k) {
            double t0 = times[k]; if (t0 < tStart || t0 > tStop) continue;
            int iEnv = int(std::round(t0 / hopSec));
            float c = (iEnv >= 0 && iEnv < int(confMask.size())) ? confMask[iEnv] : 0.f;
            if (c < 0.05) continue; introConf += c;
            double low0 = (iEnv >= 0 && iEnv < Nenv) ? low[iEnv] : 0.0;
            double mh0 = (iEnv >= 0 && iEnv < Nenv) ? midhi[iEnv] : 0.0;
            double r0 = safeDiv(low0, low0+mh0);
            for (int pj = 0; pj < nPhi; ++pj) {
                double tphi = t0 + phiCandidates[pj]*Tb1;
                int iEnvPhi = int(std::round(tphi / hopSec));
                double lowphi = (iEnvPhi >= 0 && iEnvPhi < Nenv) ? low[iEnvPhi] : 0.0;
                double mhphi  = (iEnvPhi >= 0 && iEnvPhi < Nenv) ? midhi[iEnvPhi] : 0.0;
                double rkphi = safeDiv(lowphi, lowphi + mhphi);
                introScore[pj] += c * (rkphi - r0);
            }
        }
        if (introConf > 0.0) {
            for (int pj = 0; pj < nPhi; ++pj) introScore[pj] /= introConf;
            int introIdx = std::distance(introScore, std::max_element(introScore, introScore+nPhi));
            // nudge global scores by small bias if intro is strongly telling
            double bestIntro = introScore[introIdx];
            double nextIntro = -1e9; for (int pj = 0; pj < nPhi; ++pj) if (pj!=introIdx) nextIntro = std::max(nextIntro, introScore[pj]);
            if (bestIntro > nextIntro + 0.05) {
                for (int s = 0; s < nScale; ++s) score[s][introIdx] += kIntroBias;
            }
        }
    }

    // Find (scale,phi) max
    int scaleBest=0, phiBest=0;
    double scoreBest = score[0][0];
    for (int s = 0; s < nScale; ++s)
     for (int j = 0; j < nPhi; ++j)
       if (score[s][j] > scoreBest) { scoreBest = score[s][j]; scaleBest=s; phiBest=j; }

    double defaultScore = score[1][phiBest];
    double appliedScale = kTempoScales[scaleBest];
    if (appliedScale != 1.0 && (score[scaleBest][phiBest] < defaultScore + kDeltaTempoAccept))
        appliedScale = 1.0;

    out.confidence = score[scaleBest][phiBest];
    out.phaseBeats = phiCandidates[phiBest];
    out.scale = appliedScale;
    out.applied = (std::abs(out.phaseBeats) > 0.001 && out.confidence >= prefs.threshold);

    QString firstKickLog;
    if (firstKickTime.has_value()) {
        QString kickTimeStr = QString::number(firstKickTime.value(), 'f', 2);
        QString alignStr = QString::number(firstKickScore[phiBest], 'f', 2);
        QString offbeatStr = kickOnOffbeat ? ",offbeat" : "";
        QString regionStr = (firstKickTime.value() <= kFirstKickIntroSeconds) ? ",intro" : ",full";
        firstKickLog = QString("firstKick=%1s,align=%2%3%4").arg(kickTimeStr).arg(alignStr).arg(offbeatStr).arg(regionStr);
    } else {
        firstKickLog = "firstKick=none";
    }
    qDebug() << "PhaseV3 bpm=" << bpm << "beats=" << nBeats
        << "scales" << kTempoScales[0] << ":" << score[0][phiBest]
        << kTempoScales[1] <<":"<<score[1][phiBest]
        << kTempoScales[2]<<":"<<score[2][phiBest]
        << "phiBest" << out.phaseBeats
        << "conf" << out.confidence
        << "kick" << kickVote[scaleBest][phiBest]
        << "bar" << barCorr[scaleBest][phiBest]
        << firstKickLog;
    return out;
}

#endif


