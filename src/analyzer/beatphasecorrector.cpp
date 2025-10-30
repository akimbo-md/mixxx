#include "analyzer/beatphasecorrector.h"
#include "analyzer/feature/sectionscorer.h"
#include <QtDebug>
#include <algorithm>
#include <numeric>
#include <cmath>

#if MIXXX_DOWNBEAT_PHASE_CORRECTION

constexpr double kDeltaTempoAccept = 0.02;
constexpr double kIntroBias = 0.05;
constexpr int    kIntroMaxSeconds = 45;
constexpr int    kKickTplMs = 80;
constexpr double kAlphaKick = 0.4;
constexpr double kBetaBar  = 0.2;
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
                if ((k%2)==0 && iEnvPhi+int(tpl.size())<Nenv)
                    kickVote[s][pj] += c * templateCorr(low, iEnvPhi, tpl);
            }
        }
        // bar pattern over windows of 8 beats
        for (int pj = 0; pj < nPhi; ++pj) {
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
            barCorr[s][pj] = (barN>0) ? barSum/barN : 0.0;
        }
        for (int pj = 0; pj < nPhi; ++pj) {
            score[s][pj] /= std::max(1.0, confUsed[s]);
            kickVote[s][pj] /= std::max(1.0, confUsed[s]);
            score[s][pj] = score[s][pj] + kAlphaKick*kickVote[s][pj] + kBetaBar*barCorr[s][pj];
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

    qDebug() << "PhaseV3 bpm=" << bpm << "beats=" << nBeats
        << "scales" << kTempoScales[0] << ":" << score[0][phiBest]
        << kTempoScales[1] <<":"<<score[1][phiBest]
        << kTempoScales[2]<<":"<<score[2][phiBest]
        << "phiBest" << out.phaseBeats
        << "conf" << out.confidence
        << "kick" << kickVote[scaleBest][phiBest]
        << "bar" << barCorr[scaleBest][phiBest];
    return out;
}

#endif


