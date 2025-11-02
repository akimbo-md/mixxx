#include "waveform/renderers/waveformrenderbeat.h"

#include <QPainter>

#include "track/track.h"
#include "util/painterscope.h"
#include "waveform/renderers/waveformwidgetrenderer.h"
#include "widget/wskincolor.h"

class QPaintEvent;

WaveformRenderBeat::WaveformRenderBeat(WaveformWidgetRenderer* waveformWidgetRenderer)
        : WaveformRendererAbstract(waveformWidgetRenderer) {
    m_beats.resize(128);
    m_halfBeats.resize(128);
}

WaveformRenderBeat::~WaveformRenderBeat() {
}

void WaveformRenderBeat::setup(const QDomNode& node, const SkinContext& context) {
    m_beatColor = QColor(context.selectString(node, "BeatColor"));
    m_beatColor = WSkinColor::getCorrectColor(m_beatColor).toRgb();
}

void WaveformRenderBeat::draw(QPainter* painter, QPaintEvent* /*event*/) {
    TrackPointer pTrackInfo = m_waveformRenderer->getTrackInfo();

    if (!pTrackInfo) {
        return;
    }

    mixxx::BeatsPointer trackBeats = pTrackInfo->getBeats();
    if (!trackBeats) {
        return;
    }

    int alpha = m_waveformRenderer->getBeatGridAlpha();
    if (alpha == 0) {
        return;
    }
#ifdef MIXXX_USE_QOPENGL
    // Using alpha transparency with drawLines causes a graphical issue when
    // drawing with QPainter on the QOpenGLWindow: instead of individual lines
    // a large rectangle encompassing all beatlines is drawn.
    m_beatColor.setAlphaF(1.f);
#else
    m_beatColor.setAlphaF(alpha/100.0);
#endif

    const double trackSamples = m_waveformRenderer->getTrackSamples();
    if (trackSamples <= 0) {
        return;
    }

    const float devicePixelRatio = m_waveformRenderer->getDevicePixelRatio();

    const double firstDisplayedPosition =
            m_waveformRenderer->getFirstDisplayedPosition();
    const double lastDisplayedPosition =
            m_waveformRenderer->getLastDisplayedPosition();

    // qDebug() << "trackSamples" << trackSamples
    //          << "firstDisplayedPosition" << firstDisplayedPosition
    //          << "lastDisplayedPosition" << lastDisplayedPosition;

    const auto startPosition = mixxx::audio::FramePos::fromEngineSamplePos(
            firstDisplayedPosition * trackSamples);
    const auto endPosition = mixxx::audio::FramePos::fromEngineSamplePos(
            lastDisplayedPosition * trackSamples);
    auto it = trackBeats->iteratorFrom(startPosition);

    // if no beat do not waste time saving/restoring painter
    if (it == trackBeats->cend() || *it > endPosition) {
        return;
    }

    PainterScope PainterScope(painter);

    painter->setRenderHint(QPainter::Antialiasing);

    QPen beatPen(m_beatColor);
    beatPen.setWidthF(std::max(1.0, scaleFactor()));
    painter->setPen(beatPen);

    const Qt::Orientation orientation = m_waveformRenderer->getOrientation();
    const float rendererWidth = m_waveformRenderer->getWidth();
    const float rendererHeight = m_waveformRenderer->getHeight();

    int beatCount = 0;

    for (; it != trackBeats->cend() && *it <= endPosition; ++it) {
        double beatPosition = it->toEngineSamplePos();
        double xBeatPoint =
                m_waveformRenderer->transformSamplePositionInRendererWorld(beatPosition);

        xBeatPoint = qRound(xBeatPoint * devicePixelRatio) / devicePixelRatio;

        // If we don't have enough space, double the size.
        if (beatCount >= m_beats.size()) {
            m_beats.resize(m_beats.size() * 2);
        }

        if (orientation == Qt::Horizontal) {
            m_beats[beatCount++].setLine(xBeatPoint, 0.0f, xBeatPoint, rendererHeight);
        } else {
            m_beats[beatCount++].setLine(0.0f, xBeatPoint, rendererWidth, xBeatPoint);
        }
    }

    // Make sure to use constData to prevent detaches!
    painter->drawLines(m_beats.constData(), beatCount);

    // Draw half-beat markers if enabled
    if (m_waveformRenderer->getHalfBeatGridEnabled()) {
        // Ensure half-beats array has enough space
        if (beatCount >= m_halfBeats.size()) {
            m_halfBeats.resize(std::max(128, beatCount * 2));
        }
        
        int halfBeatCount = 0;
        auto halfIt = trackBeats->iteratorFrom(startPosition);
        auto prevHalfIt = halfIt;
        
        for (; halfIt != trackBeats->cend() && *halfIt <= endPosition; ++halfIt) {
            if (prevHalfIt != halfIt && prevHalfIt != trackBeats->cend()) {
                // Calculate midpoint between prevHalfIt and halfIt
                double prevPos = prevHalfIt->toEngineSamplePos();
                double currPos = halfIt->toEngineSamplePos();
                double halfBeatPosition = (prevPos + currPos) / 2.0;
                double xHalfBeatPoint = m_waveformRenderer->transformSamplePositionInRendererWorld(halfBeatPosition);
                xHalfBeatPoint = qRound(xHalfBeatPoint * devicePixelRatio) / devicePixelRatio;
                
                // Draw half-beat line at 50% height and 40% opacity
                float halfHeight = rendererHeight * 0.5f;
                float yOffset = rendererHeight * 0.25f;
                
                if (orientation == Qt::Horizontal) {
                    m_halfBeats[halfBeatCount++].setLine(xHalfBeatPoint, yOffset, xHalfBeatPoint, yOffset + halfHeight);
                } else {
                    m_halfBeats[halfBeatCount++].setLine(yOffset, xHalfBeatPoint, yOffset + halfHeight, xHalfBeatPoint);
                }
            }
            prevHalfIt = halfIt;
        }
        
        // Draw half-beats with reduced opacity
        QColor halfBeatColor = m_beatColor;
        halfBeatColor.setAlphaF(m_beatColor.alphaF() * 0.4f); // 40% of full beat opacity
        QPen halfBeatPen(halfBeatColor);
        halfBeatPen.setWidthF(std::max(1.0, scaleFactor()));
        painter->setPen(halfBeatPen);
        painter->drawLines(m_halfBeats.constData(), halfBeatCount);
    }
}
