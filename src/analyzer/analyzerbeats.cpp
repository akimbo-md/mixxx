#include "analyzer/analyzerbeats.h"

#include <QHash>
#include <QString>
#include <QVector>
#include <QtDebug>

#include <cmath>

#include "analyzer/analyzertrack.h"
#include "analyzer/constants.h"
#include "analyzer/plugins/analyzerqueenmarybeats.h"
#include "analyzer/plugins/analyzersoundtouchbeats.h"
#include "library/rekordbox/rekordboxconstants.h"
#include "track/beatfactory.h"
#include "track/track.h"
#include "analyzer/beatphasecorrector.h"
#include "analyzer/feature/sectionscorer.h"

// static
QList<mixxx::AnalyzerPluginInfo> AnalyzerBeats::availablePlugins() {
    QList<mixxx::AnalyzerPluginInfo> plugins;
    // First one below is the default
    plugins.append(mixxx::AnalyzerQueenMaryBeats::pluginInfo());
    plugins.append(mixxx::AnalyzerSoundTouchBeats::pluginInfo());
    return plugins;
}

// static
mixxx::AnalyzerPluginInfo AnalyzerBeats::defaultPlugin() {
    const auto plugins = availablePlugins();
    DEBUG_ASSERT(!plugins.isEmpty());
    return plugins.at(0);
}

AnalyzerBeats::AnalyzerBeats(UserSettingsPointer pConfig, bool enforceBpmDetection)
        : m_bpmSettings(pConfig),
          m_enforceBpmDetection(enforceBpmDetection),
          m_bPreferencesReanalyzeOldBpm(false),
          m_bPreferencesReanalyzeImported(false),
          m_bPreferencesFixedTempo(true),
          m_bPreferencesFastAnalysis(false),
          m_maxFramesToProcess(0),
          m_currentFrame(0) {
}

bool AnalyzerBeats::initialize(const AnalyzerTrack& track,
        mixxx::audio::SampleRate sampleRate,
        mixxx::audio::ChannelCount channelCount,
        SINT frameLength) {
    if (frameLength <= 0) {
        return false;
    }

    bool bPreferencesBeatDetectionEnabled =
            m_enforceBpmDetection || m_bpmSettings.getBpmDetectionEnabled();
    if (!bPreferencesBeatDetectionEnabled) {
        qDebug() << "Beat calculation is deactivated";
        return false;
    }

    bool bpmLock = track.getTrack()->isBpmLocked();
    if (bpmLock) {
        qDebug() << "Track is BpmLocked: Beat calculation will not start";
        return false;
    }

    m_bPreferencesFixedTempo = track.getOptions().useFixedTempo.value_or(
            m_bpmSettings.getFixedTempoAssumption());
    m_bPreferencesReanalyzeOldBpm = m_bpmSettings.getReanalyzeWhenSettingsChange();
    m_bPreferencesReanalyzeImported = m_bpmSettings.getReanalyzeImported();
    m_bPreferencesFastAnalysis = m_bpmSettings.getFastAnalysis();

    const auto plugins = availablePlugins();
    if (!plugins.isEmpty()) {
        m_pluginId = defaultPlugin().id();
        QString pluginId = m_bpmSettings.getBeatPluginId();
        for (const auto& info : plugins) {
            if (info.id() == pluginId) {
                m_pluginId = pluginId; // configured Plug-In available
                break;
            }
        }
    }

    qDebug() << "AnalyzerBeats preference settings:"
             << "\nPlugin:" << m_pluginId
             << "\nFixed tempo assumption:" << m_bPreferencesFixedTempo
             << "\nRe-analyze when settings change:" << m_bPreferencesReanalyzeOldBpm
             << "\nRe-analyze imported from other software:" << m_bPreferencesReanalyzeImported
             << "\nFast analysis:" << m_bPreferencesFastAnalysis;

    m_sampleRate = sampleRate;
    m_channelCount = channelCount;
    // In fast analysis mode, skip processing after
    // kFastAnalysisSecondsToAnalyze seconds are analyzed.
    if (m_bPreferencesFastAnalysis) {
        m_maxFramesToProcess =
                mixxx::kFastAnalysisSecondsToAnalyze * m_sampleRate;
    } else {
        m_maxFramesToProcess = frameLength;
    }
    m_currentFrame = 0;

    // Initialize envelope cache iff downbeat phase correction is enabled
#if MIXXX_DOWNBEAT_PHASE_CORRECTION
    if (m_bpmSettings.getDownbeatPhaseCorrectionEnabled()) {
        m_pEnvelopeCache = std::make_unique<EnvelopeCache>();
    } else {
        m_pEnvelopeCache.reset();
    }
#endif

    // if we can load a stored track don't reanalyze it
    bool bShouldAnalyze = shouldAnalyze(track.getTrack());

    DEBUG_ASSERT(!m_pPlugin);
    if (bShouldAnalyze) {
        if (m_pluginId == mixxx::AnalyzerQueenMaryBeats::pluginInfo().id()) {
            m_pPlugin = std::make_unique<mixxx::AnalyzerQueenMaryBeats>();
        } else if (m_pluginId == mixxx::AnalyzerSoundTouchBeats::pluginInfo().id()) {
            m_pPlugin = std::make_unique<mixxx::AnalyzerSoundTouchBeats>();
        } else {
            // This must not happen, because we have already verified above
            // that the PlugInId is valid
            DEBUG_ASSERT(false);
        }

        if (m_pPlugin) {
            if (m_pPlugin->initialize(m_sampleRate)) {
                qDebug() << "Beat calculation started with plugin" << m_pluginId;
            } else {
                qDebug() << "Beat calculation will not start.";
                m_pPlugin.reset();
                bShouldAnalyze = false;
            }
        } else {
            bShouldAnalyze = false;
        }
    }
    return bShouldAnalyze;
}

bool AnalyzerBeats::shouldAnalyze(TrackPointer pTrack) const {
    bool bpmLock = pTrack->isBpmLocked();
    if (bpmLock) {
        qDebug() << "Track is BpmLocked: Beat calculation will not start";
        return false;
    }

    QString pluginID = m_bpmSettings.getBeatPluginId();
    if (pluginID.isEmpty()) {
        pluginID = defaultPlugin().id();
    }

    // If the track already has a Beats object then we need to decide whether to
    // analyze this track or not.
    const mixxx::BeatsPointer pBeats = pTrack->getBeats();
    if (!pBeats) {
        return true;
    }
    if (!pBeats->getBpmInRange(mixxx::audio::kStartFramePos,
                       mixxx::audio::FramePos{
                               pTrack->getDuration() * pBeats->getSampleRate()})
                    .isValid()) {
        // Tracks with an invalid bpm <= 0 should be re-analyzed,
        // independent of the preference settings. We expect that
        // all tracks have a bpm > 0 when analyzed. Users that want
        // to keep their zero bpm tracks could lock them to prevent
        // this re-analysis (see the check above).
        qDebug() << "Re-analyzing track with invalid BPM despite preference settings.";
        return true;
    }

    QString subVersion = pBeats->getSubVersion();
    if (subVersion == mixxx::rekordboxconstants::beatsSubversion) {
        return m_bPreferencesReanalyzeImported;
    }

    if (subVersion.isEmpty() && pBeats->firstBeat() <= mixxx::audio::kStartFramePos &&
            m_pluginId != mixxx::AnalyzerSoundTouchBeats::pluginInfo().id()) {
        // This happens if the beat grid was created from the metadata BPM value.
        qDebug() << "First beat is 0 for grid so analyzing track to find first beat.";
        return true;
    }

    QString version = pBeats->getVersion();
    QHash<QString, QString> extraVersionInfo = getExtraVersionInfo(
            pluginID,
            m_bPreferencesFastAnalysis);
    QString newVersion = BeatFactory::getPreferredVersion(
            m_bPreferencesFixedTempo);
    QString newSubVersion = BeatFactory::getPreferredSubVersion(
            extraVersionInfo);

    if (version == newVersion && subVersion == newSubVersion) {
        // If the version and settings have not changed then if the world is
        // sane, re-analyzing will do nothing.
        return false;
    }
    // Beat grid exists but version and settings differ
    if (!m_bPreferencesReanalyzeOldBpm) {
        qDebug() << "Beat calculation skips analyzing because the track has"
                << "a BPM computed by a previous Mixxx version and user"
                << "preferences indicate we should not change it.";
        return false;
    }

    return true;
}

bool AnalyzerBeats::processSamples(const CSAMPLE* pIn, SINT count) {
    VERIFY_OR_DEBUG_ASSERT(m_pPlugin) {
        return false;
    }

    SINT numFrames = count / m_channelCount;
    const CSAMPLE* pBeatInput = pIn;
    CSAMPLE* pDrumChannel = nullptr;

    if (m_channelCount == mixxx::audio::ChannelCount::stem()) {
        // We have an 8 channel soundsource. The only implemented soundsource with
        // 8ch is the NI STEM file format.
        // TODO: If we add other soundsources with 8ch, we need to rework this condition.
        //
        // For NI STEM we mix all the stems together except the first one,
        // which contains drums or beats by convention.
        count = numFrames * mixxx::audio::ChannelCount::stereo();
        pDrumChannel = SampleUtil::alloc(count);

        VERIFY_OR_DEBUG_ASSERT(pDrumChannel) {
            return false;
        }

        if (m_bpmSettings.getStemStrategy() == BeatDetectionSettings::StemStrategy::Enforced) {
            SampleUtil::copyOneStereoFromMulti(pDrumChannel, pIn, numFrames, m_channelCount, 0);
        } else {
            SampleUtil::mixMultichannelToStereo(pDrumChannel, pIn, numFrames, m_channelCount);
        }

        pBeatInput = pDrumChannel;
    } else if (m_channelCount > mixxx::audio::ChannelCount::stereo()) {
        DEBUG_ASSERT(!"Unsupported channel count");
        return false;
    }

    m_currentFrame += numFrames;
    if (m_currentFrame > m_maxFramesToProcess) {
        return true; // silently ignore all remaining samples
    }

    bool ret = m_pPlugin->processSamples(pBeatInput, count);
#if MIXXX_DOWNBEAT_PHASE_CORRECTION
    if (m_pEnvelopeCache && m_channelCount == mixxx::audio::ChannelCount::stereo()) {
        const SINT numFramesLocal = count / m_channelCount;
        for (SINT i = 0; i < numFramesLocal; ++i) {
            const float mono = 0.5f * (pBeatInput[i * 2] + pBeatInput[i * 2 + 1]);
            m_pEnvelopeCache->append(mono);
        }
    }
#endif
    if (pDrumChannel) {
        SampleUtil::free(pDrumChannel);
    }
    return ret;
}

void AnalyzerBeats::cleanup() {
    m_pPlugin.reset();
}

void AnalyzerBeats::storeResults(TrackPointer pTrack) {
    VERIFY_OR_DEBUG_ASSERT(m_pPlugin) {
        return;
    }

    if (!m_pPlugin->finalize()) {
        qWarning() << "Beat/BPM analysis failed";
        return;
    }

    mixxx::BeatsPointer pBeats;
    if (m_pPlugin->supportsBeatTracking()) {
        QVector<mixxx::audio::FramePos> beats = m_pPlugin->getBeats();
        QHash<QString, QString> extraVersionInfo = getExtraVersionInfo(
                m_pluginId, m_bPreferencesFastAnalysis);
        pBeats = BeatFactory::makePreferredBeats(
                beats,
                extraVersionInfo,
                m_bPreferencesFixedTempo,
                m_sampleRate);
        qDebug() << "AnalyzerBeats plugin detected" << beats.size()
                 << "beats. Predominant BPM:"
                 << (pBeats ? pBeats->getBpmInRange(
                                      mixxx::audio::kStartFramePos,
                                      mixxx::audio::FramePos{
                                              pTrack->getDuration() *
                                              pBeats->getSampleRate()})
                            : mixxx::Bpm());
    } else {
        mixxx::Bpm bpm = m_pPlugin->getBpm();
        qDebug() << "AnalyzerBeats plugin detected constant BPM: " << bpm;
        pBeats = mixxx::Beats::fromConstTempo(m_sampleRate, mixxx::audio::kStartFramePos, bpm);
    }

#if MIXXX_DOWNBEAT_PHASE_CORRECTION
    if (pBeats) {
        const auto trackEnd = mixxx::audio::FramePos{
                pTrack->getDuration() * pBeats->getSampleRate()};
        const mixxx::Bpm bpm = pBeats->getBpmInRange(mixxx::audio::kStartFramePos, trackEnd);
        if (bpm.isValid()) {
            if (m_pEnvelopeCache) {
                const double bpmVal = pBeats->getBpmInRange(mixxx::audio::kStartFramePos, trackEnd).value();
                const double sampleRate = m_sampleRate.value();
                SectionScorer scorer(*m_pEnvelopeCache, sampleRate, bpmVal);
                const BeatPhasePrefs prefs = m_bpmSettings.toBeatPhasePrefs();
                // find intro candidate span (first 45s, >= 16 beats)
                std::optional<BeatPhaseCorrector::IntroRange> intro;
                const auto& spans = scorer.steadySpans();
                const double hopSec = scorer.hopSeconds();
                const double Tb = 60.0 / bpmVal;
                for (const auto& sp : spans) {
                    double t0 = sp.start * hopSec;
                    double t1 = sp.end   * hopSec;
                    const double beatsLen = (t1 - t0) / Tb;
                    if (t0 <= 45.0 && beatsLen >= 16.0) { intro = BeatPhaseCorrector::IntroRange{t0, std::min(45.0, t1)}; break; }
                }
                const auto result = BeatPhaseCorrector::Run(*m_pEnvelopeCache, scorer, pBeats, bpmVal, m_sampleRate, prefs, intro);
                if (result.applied) {
                    // Apply tempo scale by manually scaling beat markers
                    if (std::abs(result.scale - 1.0) > 1e-4) {
                        const auto markers = pBeats->getMarkers();
                        std::vector<mixxx::BeatMarker> scaledMarkers;
                        scaledMarkers.reserve(markers.size());
                        for (const auto& marker : markers) {
                            // Scale frame position by the tempo scale factor, round to integer
                            const auto scaledPos = mixxx::audio::FramePos(
                                    std::round(marker.position().value() * result.scale));
                            scaledMarkers.emplace_back(scaledPos, marker.beatsTillNextMarker());
                        }
                        const auto scaledLastPos = mixxx::audio::FramePos(
                                std::round(pBeats->getLastMarkerPosition().value() * result.scale));
                        const auto scaledLastBpm = mixxx::Bpm(
                                pBeats->getLastMarkerBpm().value() * result.scale);
                        pBeats = mixxx::Beats::fromBeatMarkers(
                                pBeats->getSampleRate(), scaledMarkers, scaledLastPos, scaledLastBpm,
                                pBeats->getSubVersion());
                    }
                    // Apply phase translation
                    const auto translated = pBeats->tryTranslateBeats(result.phaseBeats);
                    if (translated) {
                        QString sub = (*translated)->getSubVersion();
                        if (!sub.isEmpty() && !sub.endsWith(';')) sub += ";";
                        sub += QString("phase_corrected=1;phase_confidence=%1;phase_phi=%2;phase_scale=%3")
                                        .arg(result.confidence, 0, 'f', 2)
                                        .arg(result.phaseBeats, 0, 'f', 1)
                                        .arg(result.scale, 0, 'f', 3);
                        const auto markers = (*translated)->getMarkers();
                        const auto lastPos = (*translated)->getLastMarkerPosition();
                        const auto lastBpm = (*translated)->getLastMarkerBpm();
                        pBeats = mixxx::Beats::fromBeatMarkers(
                                (*translated)->getSampleRate(), markers, lastPos, lastBpm, sub);
                    } else {
                        // Even if translation fails, update sub-version if scale was applied
                        QString sub = pBeats->getSubVersion();
                        if (!sub.isEmpty() && !sub.endsWith(';')) sub += ";";
                        sub += QString("phase_corrected=1;phase_confidence=%1;phase_phi=%2;phase_scale=%3")
                                        .arg(result.confidence, 0, 'f', 2)
                                        .arg(result.phaseBeats, 0, 'f', 1)
                                        .arg(result.scale, 0, 'f', 3);
                        const auto markers = pBeats->getMarkers();
                        const auto lastPos = pBeats->getLastMarkerPosition();
                        const auto lastBpm = pBeats->getLastMarkerBpm();
                        pBeats = mixxx::Beats::fromBeatMarkers(
                                pBeats->getSampleRate(), markers, lastPos, lastBpm, sub);
                    }
                }
            }
        }
    }
#endif

    pTrack->trySetBeats(pBeats);
}

// static
QHash<QString, QString> AnalyzerBeats::getExtraVersionInfo(
        const QString& pluginId, bool bPreferencesFastAnalysis) {
    QHash<QString, QString> extraVersionInfo;
    extraVersionInfo["vamp_plugin_id"] = pluginId;
    if (bPreferencesFastAnalysis) {
        extraVersionInfo["fast_analysis"] = "1";
    }
    return extraVersionInfo;
}
