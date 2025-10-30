#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <optional>

#include "analyzer/beatphasecorrector.h"
#include "analyzer/feature/envelopecache.h"
#include "analyzer/feature/sectionscorer.h"
#include "track/beats.h"
#include "audio/types.h"

static void print_usage(const char* argv0) {
    std::fprintf(stderr, "usage: %s [--bpm=FLOAT] <path> [<path> ...>\n", argv0);
}

int main(int argc, char** argv) {
#ifndef MIXXX_DEV_TOOLS
    std::fprintf(stderr, "phase_eval built without MIXXX_DEV_TOOLS\n");
    return 1;
#else
    double optBpm = 0.0;
    std::vector<std::string> paths;
    for (int i = 1; i < argc; ++i) {
        if (std::strncmp(argv[i], "--bpm=", 6) == 0) {
            optBpm = std::atof(argv[i]+6);
        } else if (argv[i][0] == '-') {
            print_usage(argv[0]);
            return 1;
        } else {
            paths.emplace_back(argv[i]);
        }
    }
    if (paths.empty()) {
        print_usage(argv[0]);
        return 1;
    }

    // CSV header
    std::printf("path,bpm,nBeats,phi_best,improve,scale_best\n");

    const auto sr = mixxx::audio::SampleRate(48000);
    for (const auto& p : paths) {
        double bpm = optBpm > 0.0 ? optBpm : 128.0; // fallback
        // dummy envelope: zero (skips improvement)
        EnvelopeCache env(256);
        // Construct a simple synthetic envelope to allow scoring
        double Tb = 60.0 / bpm;
        int nBeats = 128;
        int nSamp = int(nBeats*Tb*sr.value());
        for (int i = 0; i < nSamp; ++i) {
            double t = double(i)/sr.value();
            float s = (std::fmod(t/Tb,1.0) < 0.02) ? 1.0f : 0.0f; // kicks
            env.append(s);
        }
        SectionScorer scorer(env, sr.value(), bpm);
        auto beats = mixxx::Beats::fromConstTempo(sr, mixxx::audio::FramePos(0), mixxx::Bpm(bpm));
        BeatPhasePrefs prefs; prefs.threshold = 0.05;
        auto res = BeatPhaseCorrector::Run(env, scorer, beats, bpm, sr, prefs);
        std::printf("%s,%.2f,%d,%.2f,%.3f,%.3f\n",
                    p.c_str(), bpm, nBeats, res.phaseBeats, res.confidence, res.scale);
    }
    return 0;
#endif
}
