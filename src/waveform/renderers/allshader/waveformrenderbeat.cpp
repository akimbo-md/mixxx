#include "waveform/renderers/allshader/waveformrenderbeat.h"

#include <QDomNode>

#include "moc_waveformrenderbeat.cpp"
#include "rendergraph/geometry.h"
#include "rendergraph/material/unicolormaterial.h"
#include "rendergraph/vertexupdaters/vertexupdater.h"
#include "skin/legacy/skincontext.h"
#include "track/track.h"
#include "waveform/renderers/waveformwidgetrenderer.h"
#include "widget/wskincolor.h"

using namespace rendergraph;

namespace allshader {

WaveformRenderBeat::WaveformRenderBeat(WaveformWidgetRenderer* waveformWidget,
        ::WaveformRendererAbstract::PositionSource type)
        : ::WaveformRendererAbstract(waveformWidget),
          m_isSlipRenderer(type == ::WaveformRendererAbstract::Slip) {
    initForRectangles<UniColorMaterial>(0);
    setUsePreprocess(true);
}

void WaveformRenderBeat::setup(const QDomNode& node, const SkinContext& skinContext) {
    m_color = QColor(skinContext.selectString(node, QStringLiteral("BeatColor")));
    m_color = WSkinColor::getCorrectColor(m_color).toRgb();
}

void WaveformRenderBeat::draw(QPainter* painter, QPaintEvent* event) {
    Q_UNUSED(painter);
    Q_UNUSED(event);
    DEBUG_ASSERT(false);
}

void WaveformRenderBeat::preprocess() {
    if (!preprocessInner()) {
        geometry().allocate(0);
        markDirtyGeometry();
    }
}

bool WaveformRenderBeat::preprocessInner() {
    const TrackPointer trackInfo = m_waveformRenderer->getTrackInfo();

    if (!trackInfo || (m_isSlipRenderer && !m_waveformRenderer->isSlipActive())) {
        return false;
    }

    auto positionType = m_isSlipRenderer ? ::WaveformRendererAbstract::Slip
                                         : ::WaveformRendererAbstract::Play;

    mixxx::BeatsPointer trackBeats = trackInfo->getBeats();
    if (!trackBeats) {
        return false;
    }

#ifndef __SCENEGRAPH__
    int alpha = m_waveformRenderer->getBeatGridAlpha();
    if (alpha == 0) {
        return false;
    }
    m_color.setAlphaF(alpha / 100.0f);
#endif

    if (!m_color.alpha()) {
        // Don't render the beatgrid lines is there are fully transparent
        return true;
    }

    const float devicePixelRatio = m_waveformRenderer->getDevicePixelRatio();

    const double trackSamples = m_waveformRenderer->getTrackSamples();
    if (trackSamples <= 0.0) {
        return false;
    }

    const double firstDisplayedPosition =
            m_waveformRenderer->getFirstDisplayedPosition(positionType);
    const double lastDisplayedPosition =
            m_waveformRenderer->getLastDisplayedPosition(positionType);

    const auto startPosition = mixxx::audio::FramePos::fromEngineSamplePos(
            firstDisplayedPosition * trackSamples);
    const auto endPosition = mixxx::audio::FramePos::fromEngineSamplePos(
            lastDisplayedPosition * trackSamples);

    if (!startPosition.isValid() || !endPosition.isValid()) {
        return false;
    }

    const float rendererBreadth = m_waveformRenderer->getBreadth();

    const int numVerticesPerLine = 6; // 2 triangles

    // Count the number of beats in the range to reserve space in the m_vertices vector.
    // Note that we could also use
    //   int numBearsInRange = trackBeats->numBeatsInRange(startPosition, endPosition);
    // for this, but there have been reports of that method failing with a DEBUG_ASSERT.
    int numBeatsInRange = 0;
    for (auto it = trackBeats->iteratorFrom(startPosition);
            it != trackBeats->cend() && *it <= endPosition;
            ++it) {
        numBeatsInRange++;
    }

    // Count half-beat markers if enabled
    int numHalfBeatsInRange = 0;
    if (m_waveformRenderer->getHalfBeatGridEnabled()) {
        auto prevHalfIt = trackBeats->iteratorFrom(startPosition);
        auto halfIt = prevHalfIt;
        if (halfIt != trackBeats->cend()) {
            ++halfIt; // Start from second beat
        }
        for (; halfIt != trackBeats->cend() && *halfIt <= endPosition; ++halfIt, ++prevHalfIt) {
            numHalfBeatsInRange++;
        }
    }

    const int reservedTotal = numBeatsInRange * numVerticesPerLine + numHalfBeatsInRange * numVerticesPerLine;
    geometry().allocate(reservedTotal);

    VertexUpdater vertexUpdater{geometry().vertexDataAs<Geometry::Point2D>()};

    for (auto it = trackBeats->iteratorFrom(startPosition);
            it != trackBeats->cend() && *it <= endPosition;
            ++it) {
        double beatPosition = it->toEngineSamplePos();
        double xBeatPoint =
                m_waveformRenderer->transformSamplePositionInRendererWorld(
                        beatPosition, positionType);

        xBeatPoint = qRound(xBeatPoint * devicePixelRatio) / devicePixelRatio;

        const float x1 = static_cast<float>(xBeatPoint);
        const float x2 = x1 + 1.f;

        vertexUpdater.addRectangle({x1, 0.f},
                {x2, m_isSlipRenderer ? rendererBreadth / 2 : rendererBreadth});
    }

    // Draw half-beat markers if enabled
    if (m_waveformRenderer->getHalfBeatGridEnabled()) {
        auto prevHalfIt = trackBeats->iteratorFrom(startPosition);
        auto halfIt = prevHalfIt;
        if (halfIt != trackBeats->cend()) {
            ++halfIt; // Start from second beat
        }
        for (; halfIt != trackBeats->cend() && *halfIt <= endPosition; ++halfIt, ++prevHalfIt) {
            double prevBeatPos = prevHalfIt->toEngineSamplePos();
            double currBeatPos = halfIt->toEngineSamplePos();
            double halfBeatPos = (prevBeatPos + currBeatPos) / 2.0;
            double xHalfBeatPoint = m_waveformRenderer->transformSamplePositionInRendererWorld(
                    halfBeatPos, positionType);
            xHalfBeatPoint = qRound(xHalfBeatPoint * devicePixelRatio) / devicePixelRatio;

            const float x1 = static_cast<float>(xHalfBeatPoint);
            const float x2 = x1 + 1.f;

            // Create half-beat line at 50% height
            float halfHeight = m_isSlipRenderer ? rendererBreadth / 4 : rendererBreadth / 2;
            float yOffset = rendererBreadth / 4;
            vertexUpdater.addRectangle({x1, yOffset}, {x2, yOffset + halfHeight});
        }
    }

    markDirtyGeometry();

    DEBUG_ASSERT(reservedTotal == vertexUpdater.index());

    material().setUniform(1, m_color);
    markDirtyMaterial();

    return true;
}

} // namespace allshader
